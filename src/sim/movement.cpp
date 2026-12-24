#include "sim/movement.hpp"

#include <algorithm>

#include "sim/tick.hpp"
#include "sim/world.hpp"

namespace sim {
namespace {

using math::Vec3;

constexpr float run_speed = 5.0f;
constexpr float carry_speed = 3.7f;
constexpr float ground_acceleration = 45.0f;
constexpr float air_acceleration = 12.0f;
constexpr float gravity = 17.0f;
constexpr float jump_speed = 6.2f;
constexpr float step_height = 0.45f;  // walked up without jumping
// Gap left after a collision, so rounding never leaves two boxes overlapping.
constexpr float skin = 0.001f;

Vec3 wish_direction(const Walk& walk) {
    const Vec3 forward = math::look_direction(walk.yaw, 0.0f);
    const Vec3 right = math::right_direction(walk.yaw);
    Vec3 wish;
    if (walk.buttons & button_forward) wish += forward;
    if (walk.buttons & button_back) wish += forward * -1.0f;
    if (walk.buttons & button_right) wish += right;
    if (walk.buttons & button_left) wish += right * -1.0f;
    return math::normalize(wish);  // otherwise diagonals would be faster
}

}  // namespace

float walking_speed(bool down, bool carrying) { return down ? 0.0f : carrying ? carry_speed : run_speed; }

void move_body(Body& body, const Walk& walk, const Level& level) {
    static const float dt = tick_duration_seconds(ticks_per_second);
    const auto blocked = [&](const Aabb& place) {
        return std::any_of(level.boxes.begin(), level.boxes.end(),
                           [&](const LevelBox& box) { return overlaps(place, box.box); });
    };

    // Speed up towards the wanted velocity, at most `change` this tick.
    const Vec3 wanted = wish_direction(walk) * walk.speed;
    const Vec3 gap{wanted.x - body.velocity.x, 0.0f, wanted.z - body.velocity.z};
    const float change = (body.on_ground ? ground_acceleration : air_acceleration) * dt;
    body.velocity += math::normalize(gap) * std::min(change, math::length(gap));

    if (body.on_ground && walk.speed > 0.0f && (walk.buttons & button_jump)) {
        body.velocity.y = jump_speed;
        body.on_ground = false;
    }
    body.velocity.y -= gravity * dt;
    const bool may_step = body.on_ground;
    body.on_ground = false;

    // One axis at a time: a blocked axis stops, the others keep going, which is
    // what makes players slide along walls.
    for (const int axis : {0, 2, 1}) {
        const float travel = (body.velocity[axis] + walk.push[axis]) * dt;
        body.position[axis] += travel;
        for (const LevelBox& solid : level.boxes) {
            if (!overlaps({body.position, player_half}, solid.box)) {
                continue;
            }
            if (axis != 1 && may_step) {
                // Low enough to step onto, if there is room up there.
                const float top = solid.box.center.y + solid.box.half.y;
                Vec3 raised = body.position;
                raised.y = top + player_half.y + skin;
                if (top - (body.position.y - player_half.y) <= step_height && !blocked({raised, player_half})) {
                    body.position = raised;
                    continue;
                }
            }
            const float reach = solid.box.half[axis] + player_half[axis] + skin;
            body.position[axis] = solid.box.center[axis] + (travel > 0.0f ? -reach : reach);
            body.velocity[axis] = 0.0f;
            if (axis == 1 && travel < 0.0f) {
                body.on_ground = true;
            }
        }
    }
}

}  // namespace sim
