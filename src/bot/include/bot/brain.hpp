#pragma once

#include <cstdint>
#include <random>
#include <vector>

#include "math/vec3.hpp"
#include "sim/world.hpp"

namespace bot {

// Decides what a computer player does. It is given only what the server sends to
// its player, and looks only where it is facing, so it is as blind to its own
// hunter as a person is and depends on warnings just the same.
class Brain {
public:
    explicit Brain(std::uint32_t seed) : random_(seed) {}

    // Call for every snapshot, so that no event is missed.
    void observe(const sim::Snapshot& view);
    sim::PlayerInput think();

private:
    struct Goal {
        math::Vec3 place;
        float stop = 0.6f;  // close enough
        math::Vec3 face;    // where to look on arrival
    };

    float between(float low, float high);
    bool standing(sim::PlayerId id) const;
    const sim::CharacterState* friend_with(sim::PlayerId id) const;
    bool sees(math::Vec3 point) const;

    void look_around();
    bool noticed(sim::NetId id) const;
    void find_target();
    Goal choose_goal();
    Goal work();
    void walk(const Goal& goal);
    void aim_at(math::Vec3 point, float turn_speed);
    void shoot_and_warn();

    sim::Snapshot view_;
    sim::CharacterState self_;
    sim::PlayerId me_ = sim::no_player;
    sim::PlayerInput input_;
    std::mt19937 random_;

    // What it is dealing with.
    bool has_target_ = false;
    bool target_is_guess_ = false;  // a warning or a shadow, not something seen
    math::Vec3 target_;
    bool worth_warning_ = false;
    int reaction_ = 0;  // ticks before it responds to something new
    math::Vec3 alarm_;
    int alarm_ticks_ = 0;
    int doubt_ticks_ = 0;  // how long it has faced two of the same friend
    int warn_pause_ = 0;
    // How long each monster has been in view. It takes a moment to register.
    struct Impression {
        sim::NetId id = 0;
        float seconds = 0.0f;
    };
    std::vector<Impression> impressions_;

    // Habits.
    math::Vec3 aim_error_;
    int habit_ticks_ = 0;
    int glance_ticks_ = 0;
    int nervous_ticks_ = 0;
    float roam_angle_ = 0.0f;

    // The way to wherever it is going.
    sim::NavGrid::Field path_;
    math::Vec3 path_goal_;
    int path_level_ = -1;
    int path_age_ = 0;
};

}  // namespace bot
