#include "client/hud.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

#include "sim/level.hpp"

namespace client {

using math::pi;
using math::Vec3;
using render::Color;
using render::Overlay;
using Align = Overlay::Align;
using sim::Phase;

namespace ink {

Color of_player(sim::PlayerId id) {
    const render::Rgb c = player_color(id);
    const auto shown = [](float x) { return std::pow(x, 1.0f / 2.2f) * 0.85f + 0.13f; };
    return {shown(c.r), shown(c.g), shown(c.b), 1.0f};
}

float write(Overlay& overlay, float x, float y, float height, std::string_view words, Color color, Align align) {
    const float off = std::max(1.0f, height / 22.0f);
    overlay.text(x + off, y + off, height, words, {0, 0, 0, color.a * 0.55f}, align);
    overlay.text(x, y + off, height, words, {0, 0, 0, color.a * 0.35f}, align);
    return overlay.text(x, y, height, words, color, align);
}

}  // namespace ink

namespace {

using ink::amber;
using ink::dim;
using ink::faded;
using ink::green;
using ink::red;
using ink::white;
using ink::write;

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
    return text;
}
std::string metres(float distance) { return std::to_string(static_cast<int>(distance + 0.5f)) + " m"; }
int seconds_left(int ticks) { return (ticks + sim::ticks_per_second - 1) / sim::ticks_per_second; }
float flat_distance(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
float ease(float low, float high, float x) {
    const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// In the order of the rules' job_spots.
constexpr std::array breaker_names{"A", "D", "C", "B"};

}  // namespace

// What every part of one picture needs.
struct Hud::Frame {
    Overlay& draw;
    const Input& in;
    const sim::Snapshot& view;
    const sim::Level& level;
    const sim::CharacterState* me = nullptr;
    const sim::PlayerStatus* status = nullptr;
    float u = 1.0f;  // sizes are for a picture 1080 pixels high
    float w = 0.0f;
    float h = 0.0f;
    bool hunting = false;
    Vec3 eye, right, up, ahead;

    Frame(Overlay& overlay, const Input& input) : draw(overlay), in(input), view(input.view), level(sim::levels()[input.view.level]) {
        w = static_cast<float>(input.size.width);
        h = static_cast<float>(input.size.height);
        u = h / 1080.0f;
        for (const sim::CharacterState& c : view.characters) {
            if (c.id == view.self) me = &c;
        }
        for (const sim::PlayerStatus& p : view.team) {
            if (p.id == input.me) status = &p;
        }
        hunting = view.phase == Phase::playing || view.phase == Phase::boss || view.phase == Phase::leaving;
        const render::Camera& camera = input.stage.scene().camera;
        const math::Mat4 turn = math::rotation_y(camera.yaw) * math::rotation_x(camera.pitch) * math::rotation_z(camera.roll);
        eye = camera.position;
        right = math::transform_direction(turn, {1, 0, 0});
        up = math::transform_direction(turn, {0, 1, 0});
        ahead = math::transform_direction(turn, {0, 0, -1});
    }

    struct Spot {
        float x = 0, y = 0;
        float distance = 0;
        bool on_screen = false;
        float angle = 0;  // around the player: 0 ahead, positive to the right
    };
    Spot find(Vec3 point) const {
        const Vec3 to = point - eye;
        const float across = math::dot(to, right);
        const float above = math::dot(to, up);
        const float deep = math::dot(to, ahead);
        Spot s;
        s.distance = math::length(to);
        s.angle = std::atan2(across, deep);
        if (deep > 0.05f) {
            const float scale = h / 2 / std::tan(in.stage.scene().camera.vertical_fov / 2) / deep;
            s.x = w / 2 + across * scale;
            s.y = h / 2 - above * scale;
            s.on_screen = s.x > 40 * u && s.x < w - 40 * u && s.y > 60 * u && s.y < h - 150 * u;
        }
        return s;
    }
    // Things out of view wait at the edge of an oval, in the direction to turn to.
    Spot at_edge(Spot s) const {
        if (!s.on_screen) {
            s.x = w / 2 + std::sin(s.angle) * w * 0.40f;
            s.y = h / 2 - std::cos(s.angle) * h * 0.36f;
        }
        return s;
    }
    std::string name(sim::PlayerId id) const { return upper(in.name_of(id)); }
};

void Hud::notice(const Input& in) {
    const sim::Snapshot& view = in.view;
    time_ += in.seconds;
    phase_age_ += in.seconds;
    if (view.phase != phase_) {
        phase_ = view.phase;
        phase_age_ = 0.0f;
        if (phase_ == Phase::briefing) {
            alarms_.clear();
            lines_.clear();
        }
    }
    hit_ = std::max(0.0f, hit_ - in.seconds);
    kill_ = std::max(0.0f, kill_ - in.seconds);
    warned_ = std::max(0.0f, warned_ - in.seconds);
    for (Alarm& alarm : alarms_) alarm.age += in.seconds;
    std::erase_if(alarms_, [](const Alarm& a) { return a.age > 2.8f; });
    for (Line& line : lines_) line.age += in.seconds;
    while (!lines_.empty() && (lines_.front().age > 6.0f || lines_.size() > 6)) lines_.pop_front();

    const auto say = [&](std::string text, Color color) { lines_.push_back({std::move(text), color, 0.0f}); };
    for (const sim::Event& event : in.events) {
        if (event.kind == sim::EventKind::wound && event.who == in.me) {
            hit_ = 0.16f;
        }
        if (event.kind == sim::EventKind::warning && event.who != in.me) {
            // A second shout about the same monster only moves the marker.
            std::erase_if(alarms_, [&](const Alarm& a) { return math::length(a.position - event.position) < 4.0f; });
            alarms_.push_back({event.position, event.who, 0.0f});
        }
    }
    for (const sim::PlayerStatus& now : view.team) {
        const auto before = std::find_if(team_.begin(), team_.end(), [&](const sim::PlayerStatus& p) { return p.id == now.id; });
        const std::string who = now.id == in.me ? "You" : in.name_of(now.id);
        if (before == team_.end()) {
            if (!team_.empty() && now.id != in.me) say(who + " joined", dim);
            continue;
        }
        if (now.down && !before->down) say(who + (now.id == in.me ? " are down" : " is down"), red);
        if (!now.down && before->down && now.health == 50) say(who + (now.id == in.me ? " are back up" : " is back up"), green);
        if (now.kills > before->kills) {
            if (now.id == in.me) {
                kill_ = 0.7f;
            } else {
                say(who + " killed one", dim);
            }
        }
        if (now.warnings > before->warnings && now.id == in.me) warned_ = 0.9f;
    }
    for (const sim::PlayerStatus& before : team_) {
        if (std::none_of(view.team.begin(), view.team.end(), [&](const sim::PlayerStatus& p) { return p.id == before.id; })) {
            say("Someone left", dim);
        }
    }
    team_ = view.team;
}

// Things in the world that need pointing out.
void Hud::markers(const Frame& f) {
    const float u = f.u;
    Overlay& draw = f.draw;
    const auto point_at = [&](Vec3 where, Color color, const std::string& label, float progress = 0.0f) {
        const Frame::Spot s = f.at_edge(f.find(where));
        // Out of the way of the crosshair.
        const float middle = std::hypot(s.x - f.w / 2, s.y - f.h / 2) / (120 * u);
        color.a *= std::clamp(middle, 0.35f, 1.0f);
        draw.diamond(s.x, s.y, 11 * u, {0, 0, 0, 0.5f * color.a});
        draw.diamond(s.x, s.y, 8 * u, color);
        if (progress > 0.0f) {
            draw.arc(s.x, s.y, 19 * u, 7 * u, {0, 0, 0, 0.45f * color.a});
            draw.arc(s.x, s.y, 19 * u, 4 * u, color, 0.0f, progress);
        }
        write(draw, s.x, s.y + 24 * u, 22 * u, label, color, Align::center);
        write(draw, s.x, s.y + 45 * u, 19 * u, metres(s.distance), faded(white, color.a * 0.8f), Align::center);
    };

    // Names over heads. A mimic wears the name of whoever it copies.
    for (const Label& label : f.in.stage.labels()) {
        const Frame::Spot s = f.find(label.position);
        const Color color = ink::of_player(label.look);
        if (label.down) {
            const auto who = std::find_if(f.view.team.begin(), f.view.team.end(), [&](const sim::PlayerStatus& p) { return p.id == label.look; });
            const float revive = who == f.view.team.end() ? 0.0f : static_cast<float>(who->revive) / 255.0f;
            const Frame::Spot e = f.at_edge(s);
            const float pulse = 0.75f + 0.25f * std::sin(time_ * 6.0f);
            draw.arc(e.x, e.y, 22 * u, 6 * u, {0, 0, 0, 0.5f});
            if (revive > 0.0f) draw.arc(e.x, e.y, 22 * u, 5 * u, green, 0.0f, revive);
            draw.rectangle(e.x - 10 * u, e.y - 3 * u, 20 * u, 6 * u, faded(red, pulse), u);
            draw.rectangle(e.x - 3 * u, e.y - 10 * u, 6 * u, 20 * u, faded(red, pulse), u);
            write(draw, e.x, e.y + 28 * u, 23 * u, "HELP " + f.name(label.look), color, Align::center);
            write(draw, e.x, e.y + 51 * u, 19 * u, metres(e.distance), faded(white, 0.8f), Align::center);
        } else if (s.on_screen) {
            const bool hidden = !sim::clear_line(f.level, f.eye, label.position - Vec3{0, 0.35f, 0});
            const float strength = (hidden ? 0.40f : 0.95f) * (1.0f - 0.5f * ease(18.0f, 45.0f, s.distance));
            write(draw, s.x, s.y - 26 * u, 22 * u, f.name(label.look), faded(color, strength), Align::center);
        }
    }

    // Whom each monster is after.
    for (const sim::MonsterState& m : f.view.monsters) {
        if (m.shadow_only || m.action == sim::MonsterAction::dying || !f.hunting) continue;
        monster_seen_ = true;
        const float top = m.kind == sim::MonsterKind::warden ? 1.75f : m.kind == sim::MonsterKind::crawler ? 0.65f : 1.15f;
        const Frame::Spot s = f.find(m.position + Vec3{0, top, 0});
        if (!s.on_screen || s.distance > 45.0f || !sim::clear_line(f.level, f.eye, m.position)) continue;
        const Color color = ink::of_player(m.target);
        for (const float side : {-1.0f, 1.0f}) {
            draw.line(s.x + side * 9 * u, s.y - 8 * u, s.x, s.y, 4.5f * u, {0, 0, 0, 0.5f});
            draw.line(s.x + side * 9 * u, s.y - 8 * u, s.x, s.y, 3.0f * u, color);
        }
        write(draw, s.x, s.y - 34 * u, 20 * u, "HUNTS " + f.name(m.target), color, Align::center);
    }

    if (f.view.phase == Phase::playing) {
        const bool carrying = f.me && f.me->carrying;
        switch (f.level.job) {
            case sim::JobKind::carry: {
                if (carrying) {
                    point_at(f.level.delivery + Vec3{0, 1.9f, 0}, amber, "GENERATOR");
                    break;
                }
                std::vector<const sim::JobState*> cans;
                for (const sim::JobState& job : f.view.jobs) {
                    if (job.progress < 255 && job.carrier == sim::no_player) cans.push_back(&job);
                }
                std::sort(cans.begin(), cans.end(), [&](const sim::JobState* a, const sim::JobState* b) {
                    return math::length(a->position - f.eye) < math::length(b->position - f.eye);
                });
                for (std::size_t i = 0; i < std::min<std::size_t>(cans.size(), 2); ++i) {
                    point_at(cans[i]->position + Vec3{0, 0.75f, 0}, i == 0 ? amber : faded(amber, 0.55f), "FUEL");
                }
                break;
            }
            case sim::JobKind::hold:
            case sim::JobKind::hold_together:
                for (std::size_t i = 0; i < f.view.jobs.size(); ++i) {
                    const sim::JobState& job = f.view.jobs[i];
                    if (job.progress == 255 || !job.active) continue;
                    const std::string label = f.level.job == sim::JobKind::hold ? "PUMP " + std::to_string(i + 1)
                                                                                : std::string("BREAKER ") + breaker_names[i % breaker_names.size()];
                    point_at(job.position + Vec3{0, 1.5f, 0}, amber, label, static_cast<float>(job.progress) / 255.0f);
                }
                break;
        }
    } else if (f.view.phase == Phase::leaving) {
        point_at(f.level.exit + Vec3{0, 1.6f, 0}, green, "EXIT");
    }
}

// The crosshair and whatever cannot wait.
void Hud::middle(const Frame& f) {
    const float u = f.u;
    const float x = f.w / 2;
    const float y = f.h / 2;
    Overlay& draw = f.draw;
    const bool down = f.status && f.status->down;
    const bool carrying = f.me && f.me->carrying;

    if (!down && f.view.phase != Phase::cleared && f.view.phase != Phase::won && f.view.phase != Phase::failed) {
        const float strength = carrying ? 0.25f : 0.85f;
        draw.rectangle(x - 2.5f * u, y - 2.5f * u, 5 * u, 5 * u, {0, 0, 0, 0.4f * strength}, 2.5f * u);
        draw.rectangle(x - 1.5f * u, y - 1.5f * u, 3 * u, 3 * u, faded(white, strength), 1.5f * u);
        if (!carrying) {
            for (int i = 0; i < 4; ++i) {
                const float a = pi / 2 * static_cast<float>(i);
                const float cx = std::cos(a);
                const float cy = std::sin(a);
                draw.line(x + cx * 11 * u, y + cy * 11 * u, x + cx * 18 * u, y + cy * 18 * u, 3.4f * u, {0, 0, 0, 0.35f});
                draw.line(x + cx * 11 * u, y + cy * 11 * u, x + cx * 18 * u, y + cy * 18 * u, 2.0f * u, faded(white, 0.8f));
            }
        }
    }
    if (hit_ > 0.0f || kill_ > 0.0f) {
        const bool kill = kill_ > 0.0f;
        const float strength = kill ? std::min(1.0f, kill_ * 3) : hit_ / 0.16f;
        const float reach = kill ? 24 * u : 17 * u;
        for (int i = 0; i < 4; ++i) {
            const float a = pi / 4 + pi / 2 * static_cast<float>(i);
            draw.line(x + std::cos(a) * 9 * u, y + std::sin(a) * 9 * u, x + std::cos(a) * reach, y + std::sin(a) * reach, 2.6f * u,
                      faded(kill ? red : white, strength));
        }
    }
    // Where the last blow came from.
    if (const float strength = f.in.stage.struck_strength(); strength > 0.05f) {
        const float turn = -f.in.stage.struck_from() / (2 * pi);
        draw.arc(x, y, 150 * u, 14 * u, faded(red, std::min(1.0f, strength * 1.4f) * 0.85f), turn - 0.05f, 0.10f);
    }

    // The heart of the game: somebody sees what you cannot.
    if (!alarms_.empty() && f.hunting && !down) {
        const Alarm& last = alarms_.back();
        for (const Alarm& alarm : alarms_) {
            const float strength = 1.0f - ease(1.6f, 2.8f, alarm.age);
            const Frame::Spot s = f.at_edge(f.find(alarm.position));
            const float grow = 1.0f + 1.2f * std::exp(-alarm.age * 7.0f);
            draw.arc(s.x, s.y, 30 * u * grow, 9 * u, {0, 0, 0, 0.45f * strength});
            draw.arc(s.x, s.y, 30 * u * grow, 5 * u, faded(red, strength));
            draw.rectangle(s.x - 3 * u, s.y - 14 * u, 6 * u, 17 * u, faded(red, strength), 3 * u);
            draw.rectangle(s.x - 3 * u, s.y + 7 * u, 6 * u, 6 * u, faded(red, strength), 3 * u);
            draw.arc(x, y, 118 * u, 8 * u, faded(red, 0.9f * strength), s.angle / (2 * pi) - 0.035f, 0.07f);
        }
        const float strength = 1.0f - ease(1.6f, 2.8f, last.age);
        const Frame::Spot s = f.find(last.position);
        const float side = std::abs(s.angle);
        const bool above = last.position.y - f.eye.y > 1.2f;
        const char* words = side > 2.0f ? "BEHIND YOU!" : side > 0.75f ? (s.angle > 0 ? "ON YOUR RIGHT!" : "ON YOUR LEFT!") : above ? "ABOVE YOU!" : "IN FRONT OF YOU!";
        const float size = (72 + 26 * std::exp(-last.age * 9.0f)) * u;
        write(draw, x, y - 245 * u - size / 2, size, words, faded(red, strength), Align::center);
        write(draw, x, y - 200 * u, 27 * u, f.name(last.from), faded(ink::of_player(last.from), strength), Align::center);
    }

    if (warned_ > 0.0f) {
        write(draw, x, y + 60 * u, 26 * u, "WARNED", faded(green, std::min(1.0f, warned_ * 2.5f)), Align::center);
    } else if (f.me && f.hunting && !down) {
        // The same test as the server's: pointing at a monster that hunts someone else.
        const sim::MonsterState* spotted = nullptr;
        float best = 0.965f;
        for (const sim::MonsterState& m : f.view.monsters) {
            const Vec3 to = m.position - f.eye;
            const float distance = math::length(to);
            const float centred = math::dot(f.ahead, math::normalize(to)) + 0.5f / (1.0f + distance * distance);
            if (!m.shadow_only && m.target != f.in.me && m.action != sim::MonsterAction::dying && centred > best && sim::clear_line(f.level, f.eye, m.position)) {
                best = centred;
                spotted = &m;
            }
        }
        if (spotted) {
            write(draw, x, y + 60 * u, 26 * u, "RIGHT MOUSE  WARN " + f.name(spotted->target), ink::of_player(spotted->target), Align::center);
        }
    }
}

void Hud::corners(const Frame& f) {
    const float u = f.u;
    Overlay& draw = f.draw;
    const Color shade{0.01f, 0.012f, 0.012f, 0.62f};
    const Color none{0.01f, 0.012f, 0.012f, 0.0f};

    // Top left: what to do.
    draw.fade(0, 34 * u, 620 * u, 122 * u, shade, none);
    const std::string number = "LEVEL " + std::to_string(f.view.level + 1) + " OF " + std::to_string(sim::levels().size());
    write(draw, 46 * u, 42 * u, 22 * u, number + "   " + upper(f.level.name), dim);
    const std::string goal = f.view.phase == Phase::leaving ? "Get to the exit together"
                             : f.view.phase == Phase::boss  ? "Kill the Warden"
                                                            : f.level.goal;
    write(draw, 46 * u, 66 * u, 36 * u, goal, white);
    float x = 46 * u;
    for (std::size_t i = 0; i < f.view.jobs.size(); ++i) {
        const sim::JobState& job = f.view.jobs[i];
        const bool done = job.progress == 255;
        draw.rectangle(x, 116 * u, 64 * u, 10 * u, {0, 0, 0, 0.5f}, 2 * u);
        const float share = done ? 1.0f : static_cast<float>(job.progress) / 255.0f;
        if (share > 0.0f) draw.rectangle(x + 2 * u, 118 * u, 60 * u * share, 6 * u, done ? green : amber, u);
        if (job.carrier != sim::no_player) draw.rectangle(x + 2 * u, 118 * u, 60 * u, 6 * u, faded(ink::of_player(job.carrier), 0.8f), u);
        x += 72 * u;
    }

    // Bottom left: the team, with the player itself last and largest.
    const float bottom = f.h - 48 * u;
    float y = bottom - 74 * u;
    for (auto it = f.view.team.rbegin(); it != f.view.team.rend(); ++it) {
        if (it->id == f.in.me) continue;
        y -= 40 * u;
        draw.fade(0, y - 3 * u, 470 * u, 34 * u, shade, none);
        const Color color = ink::of_player(it->id);
        draw.rectangle(46 * u, y, 6 * u, 28 * u, color, 2 * u);
        write(draw, 64 * u, y + 1 * u, 25 * u, f.name(it->id), it->down ? dim : white);
        if (it->down) {
            const float blink = 0.7f + 0.3f * std::sin(time_ * 6.0f);
            write(draw, 236 * u, y + 1 * u, 25 * u, it->revive > 0 ? "GETTING UP" : "DOWN", faded(it->revive > 0 ? green : red, blink));
        } else {
            draw.rectangle(236 * u, y + 11 * u, 140 * u, 7 * u, {0, 0, 0, 0.55f}, 2 * u);
            const float share = static_cast<float>(it->health) / sim::max_health;
            draw.rectangle(236 * u, y + 11 * u, 140 * u * share, 7 * u, share > 0.35f ? white : red, 2 * u);
        }
    }
    if (f.status) {
        const float share = std::clamp(health_ / sim::max_health, 0.0f, 1.0f);
        const Color color = f.status->down || f.status->health <= 35 ? red : white;
        draw.fade(0, bottom - 66 * u, 520 * u, 74 * u, shade, none);
        draw.rectangle(46 * u, bottom - 58 * u, 6 * u, 58 * u, ink::of_player(f.in.me), 2 * u);
        write(draw, 66 * u, bottom - 64 * u, 66 * u, std::to_string(f.status->health), color);
        write(draw, 186 * u, bottom - 52 * u, 24 * u, f.name(f.in.me), dim);
        draw.rectangle(186 * u, bottom - 19 * u, 260 * u, 10 * u, {0, 0, 0, 0.55f}, 2 * u);
        draw.rectangle(186 * u, bottom - 19 * u, 260 * u * share, 10 * u, color, 2 * u);
    }

    // Bottom right: the weapon, or what is in hand instead.
    const float right = f.w - 46 * u;
    if (f.status && !f.status->down) {
        draw.fade(right - 380 * u, bottom - 66 * u, 380 * u + 46 * u, 74 * u, none, shade);
        if (f.me && f.me->carrying) {
            write(draw, right, bottom - 62 * u, 36 * u, "CARRYING FUEL", amber, Align::right);
            write(draw, right, bottom - 24 * u, 24 * u, "You cannot shoot.  R  put it down", white, Align::right);
        } else if (f.view.reloading) {
            write(draw, right, bottom - 52 * u, 42 * u, "RELOADING", dim, Align::right);
        } else {
            const float small = write(draw, right, bottom - 36 * u, 32 * u, " / " + std::to_string(sim::magazine_size), dim, Align::right);
            write(draw, right - small, bottom - 64 * u, 66 * u, std::to_string(f.view.ammo), f.view.ammo <= 6 ? red : white, Align::right);
        }
    }

    // Top right: what has happened to the others.
    y = 46 * u;
    for (const Line& line : lines_) {
        const float strength = 1.0f - ease(4.5f, 6.0f, line.age);
        write(draw, right, y, 26 * u, line.text, faded(line.color, strength), Align::right);
        y += 34 * u;
    }
}

void Hud::boss_bar(const Frame& f) {
    if (f.view.phase != Phase::boss) {
        return;
    }
    const float u = f.u;
    const float x = f.w / 2;
    const auto boss = std::find_if(f.view.monsters.begin(), f.view.monsters.end(), [](const sim::MonsterState& m) { return m.kind == sim::MonsterKind::warden; });
    write(f.draw, x, 40 * u, 34 * u, "THE WARDEN", white, Align::center);
    f.draw.rectangle(x - 300 * u, 84 * u, 600 * u, 14 * u, {0, 0, 0, 0.6f}, 3 * u);
    if (boss == f.view.monsters.end()) {
        // Whoever it is after knows nothing about it, not even how weak it is.
        const float pulse = 0.65f + 0.35f * std::sin(time_ * 7.0f);
        f.draw.rectangle(x - 297 * u, 87 * u, 594 * u, 8 * u, faded(red, 0.35f * pulse), 2 * u);
        write(f.draw, x, 104 * u, 30 * u, "IT HUNTS YOU", faded(red, pulse), Align::center);
        return;
    }
    f.draw.rectangle(x - 297 * u, 87 * u, 594 * u * static_cast<float>(boss->health) / 255.0f, 8 * u, red, 2 * u);
    write(f.draw, x, 104 * u, 26 * u, boss->action == sim::MonsterAction::stunned ? "STUNNED: SHOOT IT NOW" : "HUNTS " + f.name(boss->target),
          boss->action == sim::MonsterAction::stunned ? amber : ink::of_player(boss->target), Align::center);
}

void Hud::team_table(const Frame& f, float y) {
    const float u = f.u;
    const float left = f.w / 2 - 330 * u;
    const float columns[] = {left + 380 * u, left + 510 * u, left + 640 * u};
    const char* titles[] = {"KILLS", "WARNINGS", "RESCUES"};
    for (int i = 0; i < 3; ++i) write(f.draw, columns[i], y, 22 * u, titles[i], dim, Align::right);
    y += 32 * u;
    for (const sim::PlayerStatus& p : f.view.team) {
        f.draw.rectangle(left - 14 * u, y - 3 * u, 680 * u, 42 * u, {1, 1, 1, p.id == f.in.me ? 0.10f : 0.04f}, 3 * u);
        f.draw.rectangle(left, y + 4 * u, 6 * u, 28 * u, ink::of_player(p.id), 2 * u);
        write(f.draw, left + 20 * u, y + 2 * u, 32 * u, f.name(p.id), white);
        const int numbers[] = {p.kills, p.warnings, p.revives};
        for (int i = 0; i < 3; ++i) write(f.draw, columns[i], y + 2 * u, 32 * u, std::to_string(numbers[i]), white, Align::right);
        y += 48 * u;
    }
}

// Large texts between the fights.
void Hud::banners(const Frame& f) {
    const float u = f.u;
    const float x = f.w / 2;
    Overlay& draw = f.draw;
    const int left = seconds_left(f.view.phase_ticks);
    switch (f.view.phase) {
        case Phase::waiting: {
            draw.rectangle(0, f.h * 0.34f, f.w, 230 * u, {0.01f, 0.012f, 0.012f, 0.72f}, 0, 30 * u);
            write(draw, x, f.h * 0.34f + 40 * u, 64 * u, "WAITING FOR ANOTHER PLAYER", white, Align::center);
            write(draw, x, f.h * 0.34f + 116 * u, 30 * u, "Alone, nobody could tell you what is behind you.", dim, Align::center);
            if (!f.in.invitation.empty()) write(draw, x, f.h * 0.34f + 158 * u, 30 * u, f.in.invitation, amber, Align::center);
            break;
        }
        case Phase::briefing: {
            if (!f.in.playing) break;  // the menu is in the same place
            const float strength = ease(0.0f, 0.6f, phase_age_) * ease(0.0f, 0.8f, static_cast<float>(f.view.phase_ticks) / sim::ticks_per_second);
            draw.fade(0, 0, f.w * 0.80f, f.h, {0.008f, 0.010f, 0.010f, 0.88f * strength}, {0.008f, 0.010f, 0.010f, 0.0f});
            const float l = 120 * u;
            write(draw, l, f.h * 0.24f, 34 * u, "LEVEL " + std::to_string(f.view.level + 1), faded(amber, strength));
            write(draw, l, f.h * 0.24f + 36 * u, 118 * u, upper(f.level.name), faded(white, strength));
            write(draw, l, f.h * 0.24f + 168 * u, 42 * u, f.level.goal, faded(white, strength));
            const char* tell = f.level.tell == sim::Tell::shadow    ? "Yours still throws a shadow. Watch the ground."
                               : f.level.tell == sim::Tell::ripples ? "Yours still moves the water. Watch for ripples."
                                                                    : "Lightning shows yours for a moment.";
            const char* extra = f.view.level == 0   ? "Point at a monster and press the right mouse button to warn whoever it hunts."
                                : f.view.level == 1 ? "Two of the same friend? One of them is not your friend."
                                                    : "Two breakers at the same moment: split up, but not too far.";
            float y = f.h * 0.24f + 262 * u;
            for (const char* line : {"You cannot see the monster that hunts you. Your team can.", tell, extra}) {
                draw.diamond(l + 7 * u, y + 17 * u, 6 * u, faded(amber, strength));
                write(draw, l + 28 * u, y, 32 * u, line, faded(white, 0.92f * strength));
                y += 50 * u;
            }
            if (f.view.level == 0) {
                write(draw, l, y + 26 * u, 25 * u, "WASD move     SPACE jump     LEFT MOUSE fire     RIGHT MOUSE or F warn     R reload", faded(dim, strength));
            }
            if (!f.in.invitation.empty()) write(draw, l, y + 66 * u, 25 * u, f.in.invitation, faded(amber, strength));
            if (left <= 3) write(draw, f.w - 120 * u, f.h * 0.40f, 150 * u, std::to_string(left), faded(white, 0.8f), Align::right);
            break;
        }
        case Phase::leaving: {
            int there = 0;
            int standing = 0;
            for (const sim::CharacterState& c : f.view.characters) {
                const auto real = std::find_if(f.view.team.begin(), f.view.team.end(), [&](const sim::PlayerStatus& p) { return p.id == c.look; });
                if (real == f.view.team.end() || c.down) continue;
                ++standing;
                there += flat_distance(c.position, f.level.exit) < sim::exit_reach;
            }
            write(draw, x, 40 * u, 46 * u, "GET TO THE EXIT", green, Align::center);
            write(draw, x, 88 * u, 28 * u, std::to_string(there) + " of " + std::to_string(standing) + " there", white, Align::center);
            break;
        }
        case Phase::cleared:
        case Phase::failed:
        case Phase::won: {
            const bool lost = f.view.phase == Phase::failed;
            const bool won = f.view.phase == Phase::won;
            const float strength = ease(0.0f, 0.8f, phase_age_);
            draw.rectangle(0, 0, f.w, f.h, {0.008f, 0.010f, 0.010f, 0.80f * strength});
            const float y = f.h * 0.20f;
            write(draw, x, y, 120 * u, lost ? "NOBODY LEFT STANDING" : won ? "YOU ALL MADE IT" : "LEVEL CLEARED", faded(lost ? red : won ? amber : white, strength), Align::center);
            const std::string next = lost  ? "Trying again in " + std::to_string(left)
                                     : won ? "The Warden is dead. A harder round starts in " + std::to_string(left)
                                           : "Next: " + std::string(sim::levels()[std::min<std::size_t>(f.view.level + 1u, sim::levels().size() - 1)].name) + " in " + std::to_string(left);
            write(draw, x, y + 134 * u, 34 * u, next, faded(dim, strength), Align::center);
            if (strength > 0.5f) team_table(f, y + 230 * u);
            break;
        }
        case Phase::playing:
        case Phase::boss:
            break;
    }

    if (f.status && f.status->down && f.hunting) {
        write(draw, x, f.h * 0.62f, 60 * u, "YOU ARE DOWN", red, Align::center);
        if (f.status->revive > 0) {
            draw.rectangle(x - 180 * u, f.h * 0.62f + 76 * u, 360 * u, 12 * u, {0, 0, 0, 0.6f}, 3 * u);
            draw.rectangle(x - 178 * u, f.h * 0.62f + 78 * u, 356 * u * static_cast<float>(f.status->revive) / 255.0f, 8 * u, green, 2 * u);
        } else {
            write(draw, x, f.h * 0.62f + 68 * u, 28 * u, "A teammate standing next to you can get you up.", white, Align::center);
        }
    } else if (f.me && f.view.phase == Phase::playing && f.level.job != sim::JobKind::carry) {
        // At a machine: say what it still needs.
        for (std::size_t i = 0; i < f.view.jobs.size(); ++i) {
            const sim::JobState& job = f.view.jobs[i];
            if (!job.active || job.progress == 255 || flat_distance(job.position, f.me->position) > sim::job_reach) continue;
            const bool together = f.level.job == sim::JobKind::hold_together;
            const std::size_t other = i ^ 1;
            bool alone = false;
            if (together) {
                alone = std::none_of(f.view.characters.begin(), f.view.characters.end(), [&](const sim::CharacterState& c) {
                    return !c.down && flat_distance(c.position, f.view.jobs[other].position) < sim::job_reach;
                });
            }
            write(draw, x, f.h * 0.70f, 32 * u, alone ? std::string("SOMEONE HAS TO STAND AT BREAKER ") + breaker_names[other % breaker_names.size()] : together ? "HOLD IT" : "STAY HERE UNTIL IT RUNS",
                  alone ? red : amber, Align::center);
            draw.rectangle(x - 180 * u, f.h * 0.70f + 44 * u, 360 * u, 12 * u, {0, 0, 0, 0.6f}, 3 * u);
            draw.rectangle(x - 178 * u, f.h * 0.70f + 46 * u, 356 * u * static_cast<float>(job.progress) / 255.0f, 8 * u, amber, 2 * u);
        }
    } else if (f.status && !f.status->down && f.view.pulse > 60 && f.hunting && alarms_.empty() && f.view.level == 0 && f.view.round == 0) {
        write(draw, x, f.h * 0.72f, 30 * u, "SOMETHING IS CLOSE", faded(red, 0.55f + 0.35f * std::sin(time_ * 5.0f)), Align::center);
    }
}

void Hud::draw(Overlay& overlay, const Input& input) {
    notice(input);
    const Frame f(overlay, input);
    if (f.status) {
        health_ += (static_cast<float>(f.status->health) - health_) * (1.0f - std::exp(-9.0f * input.seconds));
    }
    const bool over = f.view.phase == Phase::cleared || f.view.phase == Phase::failed || f.view.phase == Phase::won;
    if (!over && f.view.phase != Phase::briefing) {
        if (input.playing) {
            markers(f);
            middle(f);
        }
        corners(f);
        boss_bar(f);
    } else if (f.view.phase == Phase::briefing && input.playing) {
        middle(f);
    }
    banners(f);
}

void Hud::draw_loading(Overlay& draw, render::Size size, int level, float progress) {
    const float w = static_cast<float>(size.width);
    const float h = static_cast<float>(size.height);
    const float u = h / 1080.0f;
    const sim::Level& place = sim::levels()[static_cast<std::size_t>(level)];
    draw.rectangle(0, 0, w, h, {0.012f, 0.014f, 0.014f, 1.0f});
    write(draw, 120 * u, h * 0.24f, 34 * u, "LEVEL " + std::to_string(level + 1), amber);
    write(draw, 120 * u, h * 0.24f + 36 * u, 118 * u, upper(place.name), white);
    write(draw, 120 * u, h * 0.24f + 168 * u, 42 * u, place.goal, white);
    draw.rectangle(120 * u, h - 120 * u, w - 240 * u, 4 * u, {1, 1, 1, 0.12f}, 2 * u);
    draw.rectangle(120 * u, h - 120 * u, (w - 240 * u) * std::clamp(progress, 0.0f, 1.0f), 4 * u, amber, 2 * u);
}

}  // namespace client
