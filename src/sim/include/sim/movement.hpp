#pragma once

#include <cstdint>

#include "math/vec3.hpp"
#include "sim/level.hpp"

namespace sim {

// How a player's body moves. The server decides with it; the client runs the very
// same code to show the result of a key press without waiting for the answer.
struct Body {
    math::Vec3 position;  // of the centre
    math::Vec3 velocity;
    bool on_ground = false;
};
struct Walk {
    std::uint16_t buttons = 0;
    float yaw = 0.0f;
    float speed = 0.0f;  // 0 for somebody who cannot move
    math::Vec3 push;     // from being crowded, metres per second
};

// Metres per second, at full run.
float walking_speed(bool down, bool carrying);

// One tick: gravity, jumping, sliding along walls and climbing low steps.
void move_body(Body& body, const Walk& walk, const Level& level);

}  // namespace sim
