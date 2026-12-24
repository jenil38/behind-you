#include "bot/brain.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "sim/collision.hpp"

namespace bot {
namespace {

using math::Vec3;
using sim::CharacterState;
using sim::MonsterState;
using sim::Phase;

constexpr float field_of_view = 0.45f;  // cosine of about 63 degrees each side
constexpr float hearing = 3.0f;         // metres; this close it needs no eyes
constexpr float notice_after = 0.45f;   // seconds in view, more for a mere shadow
constexpr float forget_after = 1.5f;

float flat_distance(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
Vec3 eye_of(const CharacterState& c) { return c.position + Vec3{0.0f, sim::eye_height, 0.0f}; }

}  // namespace

float Brain::between(float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(random_);
}

bool Brain::standing(sim::PlayerId id) const {
    return std::any_of(view_.team.begin(), view_.team.end(),
                       [&](const sim::PlayerStatus& p) { return p.id == id && !p.down; });
}

const CharacterState* Brain::friend_with(sim::PlayerId id) const {
    for (const CharacterState& c : view_.characters) {
        if (c.look == id && c.id != self_.id) {
            return &c;
        }
    }
    return nullptr;
}

bool Brain::sees(Vec3 point) const {
    const Vec3 to = point - eye_of(self_);
    const float distance = math::length(to);
    const Vec3 look = math::look_direction(input_.yaw, input_.pitch);
    return (distance < hearing || math::dot(math::normalize(to), look) > field_of_view) &&
           sim::clear_line(sim::levels()[view_.level], eye_of(self_), point);
}

void Brain::observe(const sim::Snapshot& view) {
    const bool new_level = view.level != view_.level || view.phase == Phase::briefing;
    view_ = view;
    for (const CharacterState& c : view.characters) {
        if (c.id == view.self) {
            self_ = c;
            me_ = c.look;
        }
    }
    if (new_level) {
        alarm_ticks_ = 0;
        input_.yaw = self_.yaw;
    }
    for (const sim::Event& event : view.events) {
        const float distance = math::length(event.position - self_.position);
        if (event.kind == sim::EventKind::warning ||
            (event.kind == sim::EventKind::struck && event.who == me_)) {
            if (alarm_ticks_ == 0) {
                reaction_ = static_cast<int>(between(18.0f, 42.0f));
            }
            alarm_ = event.position;
            alarm_ticks_ = 110;
        } else if (event.kind == sim::EventKind::ripple && distance < 6.0f && distance > 1.3f) {
            // Water moves, and nobody is there.
            const auto near = [&](const auto& someone) {
                return flat_distance(someone.position, event.position) < 1.3f;
            };
            if (std::none_of(view.characters.begin(), view.characters.end(), near) &&
                std::none_of(view.monsters.begin(), view.monsters.end(), near) &&
                sees(event.position + Vec3{0.0f, 0.8f, 0.0f})) {
                alarm_ = event.position + Vec3{0.0f, 0.9f, 0.0f};
                alarm_ticks_ = std::max(alarm_ticks_, 45);
            }
        }
    }
}

sim::PlayerInput Brain::think() {
    alarm_ticks_ = std::max(0, alarm_ticks_ - 1);
    reaction_ = std::max(0, reaction_ - 1);
    warn_pause_ = std::max(0, warn_pause_ - 1);
    if (--habit_ticks_ <= 0) {
        habit_ticks_ = static_cast<int>(between(25.0f, 60.0f));
        aim_error_ = {between(-0.22f, 0.22f), between(-0.3f, 0.2f), between(-0.22f, 0.22f)};
    }
    input_.buttons = 0;
    if (me_ == sim::no_player) {
        return input_;
    }
    look_around();
    find_target();
    if (!self_.down) {
        walk(choose_goal());
    } else if (has_target_) {
        aim_at(target_, 5.0f);
    }
    shoot_and_warn();
    return input_;
}

void Brain::look_around() {
    constexpr float dt = 1.0f / sim::ticks_per_second;
    for (Impression& i : impressions_) {
        i.seconds -= notice_after / forget_after * dt;
    }
    std::erase_if(impressions_, [](const Impression& i) { return i.seconds <= 0.0f; });
    for (const MonsterState& m : view_.monsters) {
        if (m.action == sim::MonsterAction::dying || !sees(m.position)) {
            continue;
        }
        auto found = std::find_if(impressions_.begin(), impressions_.end(),
                                  [&](const Impression& i) { return i.id == m.id; });
        if (found == impressions_.end()) {
            impressions_.push_back({m.id, 0.0f});
            found = impressions_.end() - 1;
        }
        // Things further away take longer to make out, shadows longer still.
        const float distance = math::length(m.position - self_.position);
        const float clarity = (m.shadow_only ? 0.5f : 1.0f) / (0.7f + 0.05f * distance);
        found->seconds = std::min(found->seconds + 2.0f * dt * clarity, 2.0f * notice_after);
    }
}

bool Brain::noticed(sim::NetId id) const {
    return std::any_of(impressions_.begin(), impressions_.end(), [&](const Impression& i) {
        return i.id == id && i.seconds > notice_after;
    });
}

// Picks the most urgent thing to shoot at, if anything.
void Brain::find_target() {
    has_target_ = false;
    target_is_guess_ = false;
    worth_warning_ = false;
    float most_urgent = std::numeric_limits<float>::max();
    const auto consider = [&](Vec3 point, float urgency, bool guess, bool warn) {
        if (urgency < most_urgent) {
            most_urgent = urgency;
            has_target_ = true;
            target_ = point;
            target_is_guess_ = guess;
            worth_warning_ = warn;
        }
    };
    for (const MonsterState& m : view_.monsters) {
        if (m.action == sim::MonsterAction::dying || !noticed(m.id) || !sees(m.position)) {
            continue;
        }
        const float from_me = math::length(m.position - self_.position);
        if (m.shadow_only || m.target == me_) {
            consider(m.position, from_me - 3.0f, m.shadow_only, false);
            continue;
        }
        const CharacterState* prey = friend_with(m.target);
        const float gap = prey ? math::length(prey->position - m.position) : 20.0f;
        consider(m.position, gap + 0.25f * from_me, false, prey && gap < 10.0f && standing(m.target));
    }
    // Two friends with the same face: one of them is no friend.
    bool in_doubt = false;
    for (const CharacterState& c : view_.characters) {
        if (c.id == self_.id || c.down) {
            continue;
        }
        const CharacterState* twin = nullptr;
        for (const CharacterState& other : view_.characters) {
            if (other.id != c.id && other.look == c.look) {
                twin = &other;
            }
        }
        const float distance = math::length(c.position - self_.position);
        if (!twin || distance > 7.0f || !sees(c.position)) {
            continue;
        }
        in_doubt = true;
        // Suspect the nearer one, then change its mind if that leads nowhere.
        const bool nearer = distance < math::length(twin->position - self_.position);
        if (doubt_ticks_ > 30 && nearer == (doubt_ticks_ / 80 % 2 == 0)) {
            consider(c.position, 2.0f + distance, false, false);
        }
    }
    doubt_ticks_ = in_doubt ? doubt_ticks_ + 1 : 0;
    if (alarm_ticks_ > 0 && reaction_ == 0) {
        consider(alarm_, 1.0f, true, false);
    }
}

Brain::Goal Brain::choose_goal() {
    const sim::Level& level = sim::levels()[view_.level];
    // A fallen friend comes first, for whoever is closest.
    for (const CharacterState& c : view_.characters) {
        if (!c.down || c.id == self_.id) {
            continue;
        }
        const float mine = flat_distance(c.position, self_.position);
        const bool closest = std::none_of(
            view_.characters.begin(), view_.characters.end(), [&](const CharacterState& other) {
                return !other.down && other.id != self_.id &&
                       flat_distance(other.position, c.position) < mine - 0.5f;
            });
        if (closest) {
            return {c.position, 1.2f, c.position + (c.position - self_.position)};
        }
    }
    switch (view_.phase) {
        case Phase::playing: return work();
        case Phase::leaving:
            return {level.exit + Vec3{0.8f * static_cast<float>(me_) - 2.0f, 0.0f, 0.0f}, 1.5f,
                    level.player_spawns.front()};
        case Phase::boss: {
            // Keep moving, in a wide circle that never meets the others'.
            roam_angle_ += 0.006f;
            const float angle = roam_angle_ + static_cast<float>(me_) * math::pi * 0.5f;
            const Vec3 place{11.0f * std::cos(angle), 0.0f, 12.0f * std::sin(angle)};
            return {place, 1.0f, {}};
        }
        default: return {self_.position, 1.0f, self_.position + math::look_direction(self_.yaw, 0.0f)};
    }
}

// Its share of the level's task: do it, or guard whoever does.
Brain::Goal Brain::work() {
    const sim::Level& level = sim::levels()[view_.level];
    std::vector<const CharacterState*> crew;
    for (const sim::PlayerStatus& p : view_.team) {
        const CharacterState* who = p.id == me_ ? &self_ : friend_with(p.id);
        if (!p.down && who) {
            crew.push_back(who);
        }
    }
    const auto guard = [&](Vec3 place, Vec3 worker) -> Goal {
        // Spread round the worker, watching what is behind them.
        const float angle = static_cast<float>(me_) * 2.1f;
        return {place + Vec3{3.2f * std::cos(angle), 0.0f, 3.2f * std::sin(angle)}, 1.4f, worker};
    };

    if (level.job == sim::JobKind::hold_together) {
        // Half of the crew goes to each of the two live machines.
        std::vector<Vec3> spots;
        for (const sim::JobState& job : view_.jobs) {
            if (job.active) {
                spots.push_back(job.position);
            }
        }
        if (spots.size() < 2) {
            return {self_.position, 1.0f, {}};
        }
        const auto preference = [&](const CharacterState* c) {
            return flat_distance(c->position, spots[0]) - flat_distance(c->position, spots[1]);
        };
        std::stable_sort(crew.begin(), crew.end(), [&](const auto* a, const auto* b) {
            return preference(a) < preference(b);
        });
        const auto place = static_cast<std::size_t>(
            std::find_if(crew.begin(), crew.end(), [&](const auto* c) { return c->id == self_.id; }) -
            crew.begin());
        const Vec3 spot = spots[place < (crew.size() + 1) / 2 ? 0 : 1];
        return {spot, 1.2f, {}};
    }

    // The nearest unfinished piece of work, seen from the middle of the group.
    Vec3 middle;
    for (const CharacterState* c : crew) {
        middle += c->position * (1.0f / static_cast<float>(crew.size()));
    }
    const sim::JobState* next = nullptr;
    float best = std::numeric_limits<float>::max();
    for (const sim::JobState& job : view_.jobs) {
        if (job.carrier == me_) {
            return {level.delivery, 0.8f, level.delivery};
        }
        if (job.active) {
            const float distance =
                job.carrier != sim::no_player ? -1.0f : flat_distance(job.position, middle);
            if (distance < best) {
                best = distance;
                next = &job;
            }
        }
    }
    if (!next) {
        return {self_.position, 1.0f, {}};
    }
    if (next->carrier != sim::no_player) {
        // Walk behind the carrier, who cannot shoot.
        const Vec3 forward = [&] {
            const CharacterState* carrier = friend_with(next->carrier);
            return carrier ? math::look_direction(carrier->yaw, 0.0f) : Vec3{};
        }();
        return {next->position - forward * 2.5f, 1.5f, next->position};
    }
    const bool closest = std::none_of(crew.begin(), crew.end(), [&](const CharacterState* c) {
        return c->id != self_.id && flat_distance(c->position, next->position) + 0.3f <
                                        flat_distance(self_.position, next->position);
    });
    return closest ? Goal{next->position, level.job == sim::JobKind::carry ? 0.5f : 1.2f, middle}
                   : guard(next->position, next->position);
}

void Brain::walk(const Goal& goal) {
    const sim::NavGrid& grid = sim::navigation(view_.level).floor;
    if (path_level_ != view_.level || ++path_age_ > 45 || flat_distance(path_goal_, goal.place) > 1.0f) {
        grid.flood(goal.place, 50.0f, path_);
        path_goal_ = goal.place;
        path_level_ = view_.level;
        path_age_ = 0;
    }
    const Vec3 feet = self_.position - Vec3{0.0f, sim::player_half.y, 0.0f};
    const bool arrived = flat_distance(self_.position, goal.place) < goal.stop;
    Vec3 step = grid.next_point(path_, feet) - feet;
    step.y = 0.0f;

    // Under attack from close by: back away while shooting.
    const float danger = has_target_ ? flat_distance(target_, self_.position) : 1e9f;
    const bool hunted = target_is_guess_ || alarm_ticks_ > 0;
    if (hunted && danger < 5.0f) {
        const Vec3 away = math::normalize({self_.position.x - target_.x, 0.0f, self_.position.z - target_.z});
        const Vec3 aside{-away.z, 0.0f, away.x};
        const Vec3 options[] = {away, math::normalize(away + aside), math::normalize(away - aside), aside,
                                aside * -1.0f};
        for (const Vec3 option : options) {
            if (std::abs(grid.height_at(feet + option * 0.8f) - feet.y) < 0.5f) {
                step = option;
                break;
            }
        }
    } else if (arrived) {
        step = {};
    }

    // Where to look: at trouble, else mostly ahead with regular glances at friends.
    if (has_target_) {
        aim_at(target_ + aim_error_ * (0.6f + 0.12f * danger), target_is_guess_ ? 7.0f : 6.0f);
    } else {
        nervous_ticks_ = std::max(0, nervous_ticks_ - 1);
        if (view_.pulse > 150 && nervous_ticks_ == 0) {
            nervous_ticks_ = static_cast<int>(between(110.0f, 200.0f));
        }
        if (--glance_ticks_ <= -120) {
            glance_ticks_ = static_cast<int>(between(45.0f, 90.0f));
        }
        Vec3 look = arrived ? goal.face : self_.position + math::normalize(step) * 5.0f;
        if (nervous_ticks_ > 80) {
            look = self_.position - math::look_direction(self_.yaw, 0.0f) * 5.0f;  // behind me?
        } else if (glance_ticks_ > 0 || arrived) {
            float nearest = 18.0f;
            for (const CharacterState& c : view_.characters) {
                const float distance = flat_distance(c.position, self_.position);
                if (c.id != self_.id && distance > 1.0f && distance < nearest) {
                    nearest = distance;
                    look = c.position;
                }
            }
        }
        if (flat_distance(look, self_.position) > 0.3f) {
            aim_at({look.x, eye_of(self_).y - 0.3f, look.z}, 4.0f);
        }
    }

    if (math::length(step) < 0.15f) {
        return;
    }
    // Walking and looking are independent: turn the direction into buttons.
    step = math::normalize(step);
    const float ahead = math::dot(step, math::look_direction(input_.yaw, 0.0f));
    const float right = math::dot(step, math::right_direction(input_.yaw));
    if (ahead > 0.38f) input_.buttons |= sim::button_forward;
    if (ahead < -0.38f) input_.buttons |= sim::button_back;
    if (right > 0.38f) input_.buttons |= sim::button_right;
    if (right < -0.38f) input_.buttons |= sim::button_left;
}

void Brain::aim_at(Vec3 point, float turn_speed) {
    const Vec3 to = point - eye_of(self_);
    const float most = turn_speed / sim::ticks_per_second;
    const float yaw = math::wrap_angle(std::atan2(-to.x, -to.z) - input_.yaw);
    const float pitch = std::atan2(to.y, std::hypot(to.x, to.z)) - input_.pitch;
    input_.yaw = math::wrap_angle(input_.yaw + std::clamp(yaw * 0.25f, -most, most));
    input_.pitch += std::clamp(pitch * 0.25f, -most, most);
}

void Brain::shoot_and_warn() {
    const Vec3 eye = eye_of(self_);
    const Vec3 look = math::look_direction(input_.yaw, input_.pitch);
    const float distance = has_target_ ? math::length(target_ - eye) : 0.0f;
    const bool on_target =
        has_target_ && math::dot(look, math::normalize(target_ - eye)) > std::cos(0.05f + 0.5f / (1.0f + distance));
    if (on_target && worth_warning_ && warn_pause_ < 10) {
        input_.buttons |= sim::button_warn;  // pressed for a moment, then released
        if (warn_pause_ == 0) {
            warn_pause_ = static_cast<int>(between(110.0f, 170.0f));
        }
    }
    if (self_.down || self_.carrying) {
        // Trouble while carrying: put it down and fight.
        if (self_.carrying && has_target_ && distance < 6.0f && view_.tick % 20 < 10) {
            input_.buttons |= sim::button_reload;
        }
        return;
    }
    if (!has_target_) {
        if (view_.ammo < sim::magazine_size / 2 && view_.tick % 20 < 10) {
            input_.buttons |= sim::button_reload;
        }
        return;
    }
    // Hold fire while a friend stands in the way.
    const bool blocked = std::any_of(
        view_.characters.begin(), view_.characters.end(), [&](const CharacterState& c) {
            return c.id != self_.id && !c.down && math::length(c.position - target_) > 0.7f &&
                   sim::segment_hit(eye, look * distance,
                                    {c.position, sim::player_half + Vec3{0.15f, 0.1f, 0.15f}});
        });
    if (on_target && !blocked) {
        input_.buttons |= sim::button_fire;
    }
}

}  // namespace bot
