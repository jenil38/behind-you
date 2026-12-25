#include "client/hud.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "client/plan.hpp"
#include "client_core/kill_cam.hpp"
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

float write(Overlay& overlay, float x, float y, float height, std::string_view words, Color color, Align align, Overlay::Face face) {
    const float off = std::max(1.0f, height / 22.0f);
    overlay.text(x + off, y + off, height, words, {0, 0, 0, color.a * 0.55f}, align, face);
    overlay.text(x, y + off, height, words, {0, 0, 0, color.a * 0.35f}, align, face);
    return overlay.text(x, y, height, words, color, align, face);
}

float title(Overlay& overlay, float x, float y, float height, std::string_view words, Color color, Align align) {
    return write(overlay, x, y, height, words, color, align, Overlay::Face::title);
}

void plate(Overlay& overlay, float x, float y, float width, float height, float u, float strength, bool marked) {
    const float line = std::max(1.0f, 1.5f * u);
    const float shown = std::min(strength * 1.5f, 1.0f);
    overlay.rectangle(x, y, width, height, {0.020f, 0.028f, 0.031f, strength}, 2 * u);
    overlay.outline(x, y, width, height, line, {0.75f, 0.80f, 0.78f, 0.11f * shown}, 2 * u);
    if (marked) {
        const Color color{0.93f, 0.80f, 0.55f, 0.85f * shown};
        const float arm = std::min(18 * u, height * 0.3f);
        const float thick = std::max(1.0f, 2.5f * u);
        overlay.rectangle(x, y, arm, thick, color);
        overlay.rectangle(x, y, thick, arm, color);
        overlay.rectangle(x + width - arm, y + height - thick, arm, thick, color);
        overlay.rectangle(x + width - thick, y + height - arm, thick, arm, color);
    }
}

float ease(float from, float to, float x) {
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

}  // namespace ink

namespace {

using ink::amber;
using ink::dim;
using ink::ease;
using ink::faded;
using ink::green;
using ink::red;
using ink::white;
using ink::plate;
using ink::write;

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
    return text;
}
std::string metres(float distance) { return std::to_string(static_cast<int>(distance + 0.5f)) + " m"; }
int seconds_left(int ticks) { return (ticks + sim::ticks_per_second - 1) / sim::ticks_per_second; }
float flat_distance(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
const char* kind_name(sim::MonsterKind kind) {
    switch (kind) {
        case sim::MonsterKind::crawler: return "CRAWLER";
        case sim::MonsterKind::mimic: return "MIMIC";
        case sim::MonsterKind::warden: return "WARDEN";
        default: return "STALKER";
    }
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
        // Not on top of the map, the team or the weapon.
        const float below = h - s.y;
        if (s.y < 420 * u || below < 330 * u) s.x = std::max(s.x, (s.y < 420 * u ? 460 : 540) * u);
        if (below < 220 * u) s.x = std::min(s.x, w - 480 * u);
        return s;
    }
    std::string name(sim::PlayerId id) const { return upper(in.name_of(id)); }
};

constexpr float ping_seconds = 6.0f;

void Hud::notice(const Input& in) {
    const sim::Snapshot& view = in.view;
    time_ += in.seconds;
    phase_age_ += in.seconds;
    const bool watching = in.kill_cam && in.kill_cam->running();  // the results can wait
    if (view.phase != phase_ && !watching) {
        phase_ = view.phase;
        phase_age_ = 0.0f;
        if (phase_ == Phase::briefing) {
            alarms_.clear();
            pings_.clear();
            lines_.clear();
        }
    }
    hit_ = std::max(0.0f, hit_ - in.seconds);
    kill_ = std::max(0.0f, kill_ - in.seconds);
    warned_ = std::max(0.0f, warned_ - in.seconds);
    for (Alarm& alarm : alarms_) alarm.age += in.seconds;
    std::erase_if(alarms_, [](const Alarm& a) { return a.age > 2.8f; });
    for (Alarm& ping : pings_) ping.age += in.seconds;
    std::erase_if(pings_, [](const Alarm& p) { return p.age > ping_seconds; });
    for (Line& line : lines_) line.age += in.seconds;
    while (!lines_.empty() && (lines_.front().age > 6.0f || lines_.size() > 6)) lines_.pop_front();

    const auto say = [&](std::string text, Color color) { lines_.push_back({std::move(text), color, 0.0f}); };
    for (const sim::Event& event : in.events) {
        if (event.kind == sim::EventKind::wound && event.who == in.me) {
            hit_ = 0.16f;
        }
        if (event.kind == sim::EventKind::ping) {
            std::erase_if(pings_, [&](const Alarm& p) { return p.from == event.who; });
            pings_.push_back({event.position, event.who, 0.0f});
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
    std::vector<std::pair<float, float>> taken;
    for (const Alarm& ping : pings_) {  // everything else makes way for these
        const Frame::Spot at = f.at_edge(f.find(ping.position + Vec3{0, 0.25f, 0}));
        taken.emplace_back(at.x, at.y - 20 * u);
        taken.emplace_back(at.x, at.y + 45 * u);
    }
    const auto point_at = [&](Vec3 where, Color color, const std::string& label, float progress = 0.0f) {
        Frame::Spot s = f.at_edge(f.find(where));
        // Two in the same direction stand above each other.
        for (int tries = 0; tries < 5; ++tries) {
            if (std::none_of(taken.begin(), taken.end(), [&](const auto& t) { return std::abs(t.first - s.x) < 100 * u && std::abs(t.second - s.y) < 66 * u; })) break;
            s.y -= 68 * u;
        }
        taken.emplace_back(s.x, s.y);
        // Out of the way of the crosshair.
        const float middle = std::hypot(s.x - f.w / 2, s.y - f.h / 2) / (120 * u);
        color.a *= std::clamp(middle, 0.35f, 1.0f);
        draw.diamond(s.x, s.y, 11 * u, {0, 0, 0, 0.5f * color.a});
        draw.diamond(s.x, s.y, 8 * u, color);
        if (progress > 0.0f) {
            draw.arc(s.x, s.y, 19 * u, 7 * u, {0, 0, 0, 0.45f * color.a});
            draw.arc(s.x, s.y, 19 * u, 4 * u, color, 0.0f, progress);
        }
        const float width = std::max(draw.text_width(22 * u, label), 44 * u) + 18 * u;
        plate(draw, s.x - width / 2, s.y + 21 * u, width, 46 * u, u, 0.62f * color.a);
        draw.text(s.x, s.y + 21 * u, 22 * u, label, color, Align::center);
        draw.text(s.x, s.y + 42 * u, 19 * u, metres(s.distance), faded(white, color.a), Align::center);
    };

    // Places that teammates marked. Out of view they wait at the edge, where to turn to.
    for (const Alarm& ping : pings_) {
        const Color color = ink::of_player(ping.from);
        const float strength = 1.0f - ease(ping_seconds - 1.0f, ping_seconds, ping.age);
        const Frame::Spot s = f.at_edge(f.find(ping.position + Vec3{0, 0.25f, 0}));
        const float drop = 26 * u * std::exp(-ping.age * 9.0f);  // it falls into place
        const float wave = std::fmod(ping.age, 1.2f) / 1.2f;
        const float y = s.y - drop;
        draw.arc(s.x, s.y, (22 + 30 * wave) * u, 4 * u, faded(color, strength * (1.0f - wave)));
        draw.diamond(s.x, y, 25 * u, {0, 0, 0, 0.75f * strength});
        draw.diamond(s.x, y, 20 * u, faded(color, strength));
        draw.rectangle(s.x - 2.5f * u, y - 10 * u, 5 * u, 12 * u, {0.05f, 0.06f, 0.06f, strength}, 2 * u);
        draw.rectangle(s.x - 2.5f * u, y + 5 * u, 5 * u, 5 * u, {0.05f, 0.06f, 0.06f, strength}, 2 * u);
        const std::string words = "DANGER  " + metres(s.distance);
        const std::string who = ping.from == f.in.me ? "YOU" : f.name(ping.from);
        const float width = std::max(draw.text_width(24 * u, words), draw.text_width(20 * u, who)) + 22 * u;
        plate(draw, s.x - width / 2, s.y + 30 * u, width, 52 * u, u, 0.68f * strength);
        draw.text(s.x, s.y + 31 * u, 24 * u, words, faded(white, strength), Align::center);
        draw.text(s.x, s.y + 56 * u, 20 * u, who, faded(color, strength), Align::center);
    }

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
            const float strength = (hidden ? 0.50f : 1.0f) * (1.0f - 0.4f * ease(25.0f, 60.0f, s.distance));
            const auto who = std::find_if(f.view.team.begin(), f.view.team.end(), [&](const sim::PlayerStatus& p) { return p.id == label.look; });
            const std::string name = f.name(label.look);
            const float height = 25 * u;
            const float width = std::max(draw.text_width(height, name) + 22 * u, 84 * u);
            const float top = s.y - 48 * u;
            plate(draw, s.x - width / 2, top, width, 40 * u, u, 0.62f * strength);
            draw.text(s.x, top + 1 * u, height, name, faded(color, strength), Align::center);
            if (who != f.view.team.end()) {
                const float share = static_cast<float>(who->health) / sim::max_health;
                draw.rectangle(s.x - width / 2 + 8 * u, top + 30 * u, width - 16 * u, 5 * u, {1, 1, 1, 0.20f * strength}, 2 * u);
                draw.rectangle(s.x - width / 2 + 8 * u, top + 30 * u, (width - 16 * u) * share, 5 * u, faded(share > 0.35f ? color : red, strength), 2 * u);
            }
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
        const std::string words = "HUNTS " + f.name(m.target);
        const float width = std::max(draw.text_width(24 * u, words), 90 * u) + 22 * u;
        const float y = s.y - 74 * u;
        plate(draw, s.x - width / 2, y, width, 60 * u, u, 0.66f);
        draw.text(s.x, y + 1 * u, 19 * u, kind_name(m.kind), red, Align::center);
        draw.text(s.x, y + 20 * u, 24 * u, words, color, Align::center);
        draw.rectangle(s.x - width / 2 + 8 * u, y + 49 * u, width - 16 * u, 5 * u, {1, 1, 1, 0.20f}, 1 * u);
        draw.rectangle(s.x - width / 2 + 8 * u, y + 49 * u, (width - 16 * u) * static_cast<float>(m.health) / 255.0f, 5 * u, red, 1 * u);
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
                    const std::string label = f.level.job == sim::JobKind::hold ? std::string(arena_info(f.view.level).machine) + " " + std::to_string(i + 1)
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

// Everybody and everything the player may know about, on a plan of the arena. A mimic
// looks like the friend it copies here as well.
void Hud::map_marks(const Frame& f, const Plan& plan, float size) const {
    Overlay& draw = f.draw;
    const float u = f.u * size;
    const float margin = 9 * u;
    const auto inside = [&](Vec3 at) { return std::pair{plan.across_inside(at, margin), plan.down_inside(at, margin)}; };
    if (f.view.phase == Phase::playing) {
        for (const sim::JobState& job : f.view.jobs) {
            if (job.carrier != sim::no_player) continue;
            const auto [x, y] = inside(job.position);
            const bool done = job.progress == 255;
            draw.diamond(x, y, 9 * u, {0, 0, 0, 0.8f});
            draw.diamond(x, y, 6.5f * u, done ? green : job.active || f.level.job == sim::JobKind::carry ? amber : faded(amber, 0.4f));
        }
        if (f.level.job == sim::JobKind::carry) {
            const auto [x, y] = inside(f.level.delivery);
            draw.diamond(x, y, 10 * u, {0, 0, 0, 0.8f});
            draw.diamond(x, y, 7.5f * u, white);
        }
    } else if (f.view.phase == Phase::leaving) {
        const auto [x, y] = inside(f.level.exit);
        const float grow = 1.0f + 0.25f * std::sin(time_ * 6.0f);
        draw.diamond(x, y, 13 * u * grow, {0, 0, 0, 0.8f});
        draw.diamond(x, y, 10 * u * grow, green);
    }
    for (const sim::MonsterState& m : f.view.monsters) {
        if (m.shadow_only || m.action == sim::MonsterAction::dying) continue;
        const auto [x, y] = inside(m.position);
        const float r = (m.kind == sim::MonsterKind::warden ? 10 : 6.5f) * u;
        draw.rectangle(x - r - 2 * u, y - r - 2 * u, 2 * r + 4 * u, 2 * r + 4 * u, ink::of_player(m.target), r + 2 * u);
        draw.rectangle(x - r, y - r, 2 * r, 2 * r, red, r);
    }
    for (const Alarm& ping : pings_) {
        const auto [x, y] = inside(ping.position);
        const Color color = ink::of_player(ping.from);
        const float wave = std::fmod(ping.age, 1.2f) / 1.2f;
        draw.arc(x, y, (8 + 14 * wave) * u, 3 * u, faded(color, 1.0f - wave));
        draw.diamond(x, y, 10 * u, {0, 0, 0, 0.8f});
        draw.diamond(x, y, 7 * u, color);
    }
    for (const Alarm& alarm : alarms_) {
        const auto [x, y] = inside(alarm.position);
        draw.arc(x, y, (10 + 16 * std::fmod(alarm.age * 1.6f, 1.0f)) * u, 3.5f * u, faded(red, 1.0f - ease(1.6f, 2.8f, alarm.age)));
    }
    for (const sim::CharacterState& c : f.view.characters) {
        if (c.id == f.view.self) continue;
        const auto [x, y] = inside(c.position);
        const float r = 6.5f * u;
        draw.rectangle(x - r - 2 * u, y - r - 2 * u, 2 * r + 4 * u, 2 * r + 4 * u, {0, 0, 0, 0.8f}, r + 2 * u);
        draw.rectangle(x - r, y - r, 2 * r, 2 * r, ink::of_player(c.look), r);
        if (c.down) {
            draw.line(x - 6 * u, y - 6 * u, x + 6 * u, y + 6 * u, 4 * u, red);
            draw.line(x - 6 * u, y + 6 * u, x + 6 * u, y - 6 * u, 4 * u, red);
        }
    }
    // The player itself: an arrow with the direction it looks in.
    const auto [x, y] = inside(f.eye);
    const float yaw = f.in.stage.scene().camera.yaw;
    const float ax = -std::sin(yaw);
    const float ay = -std::cos(yaw);
    for (const float width : {8.0f, 4.0f}) {
        const Color color = width > 5 ? Color{0, 0, 0, 0.85f} : white;
        for (const float side : {-1.0f, 1.0f}) {
            draw.line(x + ax * 10 * u, y + ay * 10 * u, x - ax * 7 * u - ay * side * 7 * u, y - ay * 7 * u + ax * side * 7 * u, width * u, color);
        }
    }
}

void Hud::corners(const Frame& f) {
    const float u = f.u;
    Overlay& draw = f.draw;
    const float edge = 34 * u;

    // Top left: where everybody is, and what to do.
    const float map_w = 300 * u;
    const float map_h = 236 * u;
    plate(draw, edge, edge, map_w, map_h, u, 0.80f, true);
    const Plan plan = Plan::around(f.level, edge + 6 * u, edge + 6 * u, map_w - 12 * u, map_h - 12 * u, 4.6f * u, f.eye);
    draw_plan(draw, f.level, plan, arena_info(f.view.level).ground, 0.85f);
    map_marks(f, plan, 1.0f);

    const std::string goal = f.view.phase == Phase::leaving ? "Get to the exit together"
                             : f.view.phase == Phase::boss  ? "Kill the Warden"
                                                            : f.level.goal;
    const std::string number = "ARENA " + std::to_string(f.view.level + 1) + "   " + upper(f.level.name);
    const float top = edge + map_h + 10 * u;
    const float wide = std::max({map_w, draw.text_width(31 * u, goal) + 32 * u, draw.text_width(21 * u, number) + 32 * u});
    plate(draw, edge, top, wide, 100 * u, u);
    draw.text(edge + 16 * u, top + 8 * u, 21 * u, number, amber);
    draw.text(edge + 16 * u, top + 31 * u, 31 * u, goal, white);
    const auto count = static_cast<float>(std::max<std::size_t>(f.view.jobs.size(), 1));
    const float piece = (wide - 32 * u - 6 * u * (count - 1)) / count;
    float x = edge + 16 * u;
    for (const sim::JobState& job : f.view.jobs) {
        const bool done = job.progress == 255;
        draw.rectangle(x, top + 76 * u, piece, 10 * u, {1, 1, 1, 0.14f}, 1.5f * u);
        const float share = done ? 1.0f : static_cast<float>(job.progress) / 255.0f;
        if (job.carrier != sim::no_player) {
            draw.rectangle(x, top + 76 * u, piece, 10 * u, faded(ink::of_player(job.carrier), 0.85f), 1.5f * u);
        } else if (share > 0.0f) {
            draw.rectangle(x, top + 76 * u, piece * share, 10 * u, done ? green : amber, 1.5f * u);
        }
        x += piece + 6 * u;
    }

    // Bottom left: the team, with the player itself last and largest.
    const float bottom = f.h - edge;
    float y = bottom - 104 * u;
    for (auto it = f.view.team.rbegin(); it != f.view.team.rend(); ++it) {
        if (it->id == f.in.me) continue;
        y -= 52 * u;
        const Color color = ink::of_player(it->id);
        plate(draw, edge, y, 330 * u, 46 * u, u);
        draw.rectangle(edge + 10 * u, y + 9 * u, 28 * u, 28 * u, it->down ? faded(red, 0.7f + 0.3f * std::sin(time_ * 6.0f)) : color, 2 * u);
        draw.text(edge + 24 * u, y + 9 * u, 25 * u, f.name(it->id).substr(0, 1), {0.05f, 0.06f, 0.06f, 1}, Align::center);
        draw.text(edge + 50 * u, y + 4 * u, 26 * u, f.name(it->id), it->down ? dim : white);
        if (it->down) {
            draw.text(edge + 316 * u, y + 5 * u, 24 * u, it->revive > 0 ? "GETTING UP" : "DOWN", it->revive > 0 ? green : red, Align::right);
        }
        const float share = it->down ? static_cast<float>(it->revive) / 255.0f : static_cast<float>(it->health) / sim::max_health;
        draw.rectangle(edge + 50 * u, y + 33 * u, 266 * u, 6 * u, {1, 1, 1, 0.16f}, 1 * u);
        draw.rectangle(edge + 50 * u, y + 33 * u, 266 * u * share, 6 * u, it->down ? green : share > 0.35f ? color : red, 1 * u);
    }
    if (f.status) {
        const float share = std::clamp(health_ / sim::max_health, 0.0f, 1.0f);
        const bool weak = f.status->down || f.status->health <= 35;
        const Color own = ink::of_player(f.in.me);
        const float t = bottom - 96 * u;
        plate(draw, edge, t, 430 * u, 96 * u, u, 0.74f, true);
        if (weak) draw.outline(edge, t, 430 * u, 96 * u, 3 * u, faded(red, 0.55f + 0.45f * std::sin(time_ * 7.0f)), 2 * u);
        draw.rectangle(edge + 16 * u, t + 18 * u, 6 * u, 60 * u, own, 1 * u);
        write(draw, edge + 36 * u, t + 8 * u, 74 * u, std::to_string(f.status->health), weak ? red : white);
        draw.text(edge + 160 * u, t + 13 * u, 28 * u, f.name(f.in.me), own);
        // Ten pieces, so that a glance is enough.
        for (int i = 0; i < 10; ++i) {
            const float left = edge + (160 + 25.4f * static_cast<float>(i)) * u;
            const float full = std::clamp(share * 10.0f - static_cast<float>(i), 0.0f, 1.0f);
            draw.rectangle(left, t + 54 * u, 21 * u, 22 * u, {1, 1, 1, 0.14f}, 1.5f * u);
            if (full > 0.03f) draw.rectangle(left, t + 54 * u, 21 * u * full, 22 * u, weak ? red : green, 1.5f * u);
        }
    }

    // Bottom right: the weapon, or what is in hand instead.
    const float right = f.w - edge;
    if (f.status && !f.status->down) {
        const float t = bottom - 96 * u;
        const float left = right - 380 * u;
        plate(draw, left, t, 380 * u, 96 * u, u, 0.74f, true);
        if (f.me && f.me->carrying) {
            draw.text(left + 18 * u, t + 10 * u, 40 * u, "CARRYING FUEL", amber);
            draw.text(left + 18 * u, t + 56 * u, 25 * u, "You cannot shoot.  R  put it down", white);
        } else {
            const bool low = f.view.ammo <= 6;
            if (f.view.reloading) {
                draw.text(left + 18 * u, t + 14 * u, 42 * u, "RELOADING", amber);
            } else {
                const float w = write(draw, left + 18 * u, t + 2 * u, 66 * u, std::to_string(f.view.ammo), low ? red : white);
                draw.text(left + 26 * u + w, t + 28 * u, 32 * u, "/ " + std::to_string(sim::magazine_size), dim);
                draw.text(right - 18 * u, t + 26 * u, 28 * u, low ? "R  RELOAD" : "RIFLE", low ? red : dim, Align::right);
            }
            const float step = 344 * u / static_cast<float>(sim::magazine_size);
            for (int i = 0; i < sim::magazine_size; ++i) {
                const bool there = i < f.view.ammo && !f.view.reloading;
                draw.rectangle(left + 18 * u + step * static_cast<float>(i), t + 70 * u, step * 0.62f, 15 * u, there ? (low ? red : amber) : Color{1, 1, 1, 0.16f}, 2 * u);
            }
        }
        draw.text(right - 6 * u, t - 30 * u, 23 * u, "TAB  map", faded(white, 0.55f), Align::right);
    }

    // Top right: what has happened to the others.
    y = edge;
    for (const Line& line : lines_) {
        const float strength = 1.0f - ease(4.5f, 6.0f, line.age);
        const float width = draw.text_width(26 * u, line.text) + 28 * u;
        plate(draw, right - width, y, width, 36 * u, u, 0.60f * strength);
        draw.text(right - 14 * u, y + 3 * u, 26 * u, line.text, faded(line.color, strength), Align::right);
        y += 42 * u;
    }
}

// While Tab is held: the whole arena, and how everybody is doing.
void Hud::big_map(const Frame& f) {
    const float u = f.u;
    Overlay& draw = f.draw;
    draw.rectangle(0, 0, f.w, f.h, {0.02f, 0.028f, 0.03f, 0.72f});
    const float x = f.w / 2;
    ink::title(draw, x, 30 * u, 70 * u, f.level.name, white, Align::center);
    write(draw, x, 98 * u, 30 * u, f.level.goal, amber, Align::center);
    const float wide = std::min(1120 * u, f.w - 80 * u);
    const float tall = 640 * u;
    const float across = f.level.high.x - f.level.low.x;
    const float deep = f.level.high.z - f.level.low.z;
    const float scale = std::min(wide / across, tall / deep);
    const float left = x - across * scale / 2;
    plate(draw, left - 10 * u, 146 * u, across * scale + 20 * u, deep * scale + 20 * u, u, 0.95f, true);
    const Plan plan = Plan::whole(f.level, left, 156 * u, across * scale, deep * scale);
    draw_plan(draw, f.level, plan, arena_info(f.view.level).ground);
    map_marks(f, plan, 1.6f);
    team_table(f, 176 * u + deep * scale);
}

void Hud::boss_bar(const Frame& f) {
    if (f.view.phase != Phase::boss) {
        return;
    }
    const float u = f.u;
    const float x = f.w / 2;
    const auto boss = std::find_if(f.view.monsters.begin(), f.view.monsters.end(), [](const sim::MonsterState& m) { return m.kind == sim::MonsterKind::warden; });
    plate(f.draw, x - 330 * u, 28 * u, 660 * u, 116 * u, u, 0.74f, true);
    ink::title(f.draw, x, 33 * u, 48 * u, "THE WARDEN", white, Align::center);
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
            ink::title(draw, x, f.h * 0.34f + 34 * u, 76 * u, "WAITING FOR ANOTHER PLAYER", white, Align::center);
            write(draw, x, f.h * 0.34f + 116 * u, 30 * u, "Alone, nobody could tell you what is behind you.", dim, Align::center);
            if (!f.in.invitation.empty()) write(draw, x, f.h * 0.34f + 158 * u, 30 * u, f.in.invitation, amber, Align::center);
            break;
        }
        case Phase::briefing: {
            if (!f.in.playing) break;  // the menu is in the same place
            const float strength = ease(0.0f, 0.6f, phase_age_) * ease(0.0f, 0.8f, static_cast<float>(f.view.phase_ticks) / sim::ticks_per_second);
            draw.fade(0, 0, f.w * 0.80f, f.h, {0.02f, 0.028f, 0.03f, 0.82f * strength}, {0.008f, 0.010f, 0.010f, 0.0f});
            const float l = 120 * u;
            write(draw, l, f.h * 0.24f, 34 * u, "ARENA " + std::to_string(f.view.level + 1), faded(amber, strength));
            ink::title(draw, l, f.h * 0.24f + 30 * u, 132 * u, f.level.name, faded(white, strength));
            write(draw, l, f.h * 0.24f + 168 * u, 42 * u, f.level.goal, faded(white, strength));
            const char* tell = f.level.tell == sim::Tell::shadow    ? "Yours still throws a shadow. Watch the ground."
                               : f.level.tell == sim::Tell::ripples ? "Yours still moves the water. Watch for ripples."
                                                                    : "Lightning shows yours for a moment.";
            const char* extra = arena_info(f.view.level).tip;
            float y = f.h * 0.24f + 262 * u;
            for (const char* line : {"You cannot see the monster that hunts you. Your team can.", tell, extra}) {
                draw.diamond(l + 7 * u, y + 17 * u, 6 * u, faded(amber, strength));
                write(draw, l + 28 * u, y, 32 * u, line, faded(white, 0.92f * strength));
                y += 50 * u;
            }
            if (f.view.level == 0) {
                write(draw, l, y + 26 * u, 25 * u, "WASD move     SPACE jump     LEFT MOUSE fire     RIGHT MOUSE or F warn, or mark a place     R reload", faded(dim, strength));
            }
            if (!f.in.invitation.empty()) write(draw, l, y + 66 * u, 25 * u, f.in.invitation, faded(amber, strength));
            if (left <= 3) ink::title(draw, f.w - 120 * u, f.h * 0.40f, 170 * u, std::to_string(left), faded(white, 0.8f), Align::right);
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
            plate(draw, x - 220 * u, 30 * u, 440 * u, 100 * u, u, 0.74f, true);
            ink::title(draw, x, 34 * u, 56 * u, "GET TO THE EXIT", green, Align::center);
            write(draw, x, 88 * u, 28 * u, std::to_string(there) + " of " + std::to_string(standing) + " there", white, Align::center);
            break;
        }
        case Phase::cleared:
        case Phase::failed:
        case Phase::won: {
            const bool lost = f.view.phase == Phase::failed;
            const bool won = f.view.phase == Phase::won;
            const float strength = ease(0.0f, 0.8f, phase_age_);
            const float bar = 104 * u * strength;
            draw.rectangle(0, 0, f.w, f.h, {0.004f, 0.006f, 0.008f, 0.52f * strength});
            draw.rectangle(0, 0, f.w, bar, {0, 0, 0, 1});
            draw.rectangle(0, f.h - bar, f.w, bar, {0, 0, 0, 1});
            const float y = f.h * 0.19f;
            const Color color = lost ? red : won ? amber : white;
            const float wide = ink::title(draw, x, y, 140 * u, lost ? "NOBODY LEFT STANDING" : won ? "YOU ALL MADE IT" : "ARENA CLEARED", faded(color, strength), Align::center);
            const float across = wide * 0.5f * ease(0.3f, 1.6f, phase_age_);
            draw.rectangle(x - across, y + 122 * u, across * 2, 3 * u, faded(red, 0.9f * strength));
            const std::string next = lost  ? "Trying again in " + std::to_string(left)
                                     : won ? "The Warden is dead. A harder round starts in " + std::to_string(left)
                                           : "Next: " + std::string(sim::levels()[std::min<std::size_t>(f.view.level + 1u, sim::levels().size() - 1)].name) + " in " + std::to_string(left);
            write(draw, x, y + 140 * u, 34 * u, next, faded(dim, strength), Align::center);
            const float table = ease(0.7f, 1.4f, phase_age_);
            draw.set_opacity(table);
            plate(draw, x - 380 * u, y + 214 * u, 760 * u, (62 + 48 * static_cast<float>(f.view.team.size())) * u, u, 0.60f, true);
            team_table(f, y + 230 * u);
            draw.set_opacity(1.0f);
            draw.film(f.in.size, 0.8f * strength, time_);
            break;
        }
        case Phase::playing:
        case Phase::boss:
            break;
    }

    if (f.status && f.status->down && f.hunting) {
        ink::title(draw, x, f.h * 0.62f - 8 * u, 76 * u, "YOU ARE DOWN", red, Align::center);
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

// The picture of the second camera: what it was, and nothing else.
void Hud::kill_card(const Frame& f, const KillCam& cam) {
    Overlay& draw = f.draw;
    const float u = f.u;
    const float t = cam.time();
    draw.fade(0, 0, f.w * 0.5f, f.h, {0.004f, 0.006f, 0.008f, 0.62f * ease(0.0f, 0.4f, t)}, {0, 0, 0, 0});
    draw.film(f.in.size, 0.75f, time_);
    const float bar = 118 * u;  // as in the opening
    draw.rectangle(0, 0, f.w, bar, {0, 0, 0, 1});
    draw.rectangle(0, f.h - bar, f.w, bar, {0, 0, 0, 1});

    const float x = (110 + 12 * t) * u;  // never quite still
    const float y = f.h * 0.60f;
    write(draw, x, y, 36 * u, "This is what was hunting you", faded(amber, ease(0.45f, 0.90f, t)));
    const float wide = ink::title(draw, x, y + 34 * u, 190 * u, kind_name(cam.kind()), faded(white, ease(0.12f, 0.45f, t)));
    draw.rectangle(x, y + 208 * u, wide * ease(0.35f, 1.6f, t), 3 * u, faded(red, 0.9f));
    write(draw, f.w - 60 * u, f.h - bar * 0.5f - 13 * u, 26 * u, "SPACE  skip", faded(dim, 0.7f * ease(0.6f, 1.0f, t)), Align::right);
}

void Hud::draw(Overlay& overlay, const Input& input) {
    notice(input);
    const Frame f(overlay, input);
    if (f.status) {
        health_ += (static_cast<float>(f.status->health) - health_) * (1.0f - std::exp(-9.0f * input.seconds));
    }
    if (input.kill_cam && input.kill_cam->running()) {
        kill_card(f, *input.kill_cam);
    } else {
        everything(f);
    }
    if (input.kill_cam && input.kill_cam->veil() > 0.0f) {
        overlay.rectangle(0, 0, f.w, f.h, {0, 0, 0, input.kill_cam->veil()});
    }
}

void Hud::everything(const Frame& f) {
    const Input& input = f.in;
    const bool over = f.view.phase == Phase::cleared || f.view.phase == Phase::failed || f.view.phase == Phase::won;
    if (!over && f.view.phase != Phase::briefing) {
        if (input.playing) {
            markers(f);
            middle(f);
        }
        corners(f);
        boss_bar(f);
        if (map_open_ && input.playing) {
            big_map(f);
            return;
        }
    } else if (f.view.phase == Phase::briefing && input.playing) {
        middle(f);
    }
    banners(f);
}

void Hud::draw_loading(Overlay& draw, render::Size size, int level, float progress, float time, float texts) {
    const float w = static_cast<float>(size.width);
    const float h = static_cast<float>(size.height);
    const float u = h / 1080.0f;
    const sim::Level& place = sim::levels()[static_cast<std::size_t>(level)];
    draw.rectangle(0, 0, w, h, {0.018f, 0.026f, 0.030f, 1.0f});
    const Plan plan = Plan::whole(place, w - 1010 * u, h / 2 - 330 * u, 890 * u, 620 * u);
    draw_plan(draw, place, plan, arena_info(level).ground, 0.60f);
    // A lamp wanders over the plan.
    draw.dusk(0, 0, w, h, w - (565 + 240 * std::sin(time * 0.45f)) * u, h / 2 + 130 * u * std::sin(time * 0.62f + 1.0f), 620 * u, {0.008f, 0.012f, 0.015f, 0.94f});
    write(draw, 120 * u, h * 0.24f, 34 * u, "ARENA " + std::to_string(level + 1), faded(amber, texts));
    ink::title(draw, 120 * u, h * 0.24f + 30 * u, 132 * u, place.name, faded(white, texts));
    write(draw, 120 * u, h * 0.24f + 168 * u, 42 * u, place.goal, faded(white, texts));
    draw.rectangle(120 * u, h - 120 * u, w - 240 * u, 4 * u, {1, 1, 1, 0.12f}, 2 * u);
    draw.rectangle(120 * u, h - 120 * u, (w - 240 * u) * std::clamp(progress, 0.0f, 1.0f), 4 * u, red, 2 * u);
    draw.film(size, 1.0f, time);
}

}  // namespace client
