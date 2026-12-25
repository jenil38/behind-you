#pragma once

#include <span>

#include "math/vec3.hpp"
#include "sim/world.hpp"

namespace client {

// The moment after a player has killed what was hunting them: time slows down and a second
// camera shows the monster they could not see until then. Only the player's own picture
// slows down. The server does not wait, and lets nothing hurt them meanwhile.
class KillCam {
public:
    // `body` is the monster's centre and `killer` the player's. The camera keeps clear of
    // walls and of `others`, everybody else who stands around.
    void begin(const sim::Level& level, const sim::MonsterState& monster, math::Vec3 killer, std::span<const math::Vec3> others);
    void advance(float seconds);
    // Straight to the end of it.
    void skip();

    bool running() const { return time_ < sim::kill_cam_seconds; }
    float time() const { return time_; }  // seconds since the kill, as the player feels them
    // How fast the world goes: 1 as always, less while this is running.
    float pace() const;
    // From 0 to 1: the short blackness that hides the way back.
    float veil() const;
    sim::NetId monster() const { return monster_; }
    sim::MonsterKind kind() const { return kind_; }

    struct View {
        math::Vec3 position;
        float yaw = 0.0f;
        float pitch = 0.0f;
        float vertical_fov = 0.0f;
    };
    // `body` is where the monster is now: it may still be falling.
    View view(math::Vec3 body) const;

private:
    math::Vec3 place(float share) const;

    float time_ = 1e6f;  // long over
    sim::NetId monster_ = 0;
    sim::MonsterKind kind_ = sim::MonsterKind::stalker;
    // The camera moves on an arc around a point on the ground.
    math::Vec3 ground_;
    float angle_ = 0.0f;
    float turn_ = 0.0f;
    float distance_ = 1.0f;
};

}  // namespace client
