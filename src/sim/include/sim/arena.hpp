#pragma once

#include <span>

#include "math/vec3.hpp"
#include "sim/collision.hpp"

namespace sim {

enum class Surface { floor, wall, platform, crate };

struct ArenaBox {
    Aabb box;
    Surface surface;
};

// Compiled into both programs, so the map never has to be sent.
std::span<const ArenaBox> arena_boxes();
// Feet positions.
std::span<const math::Vec3> spawn_points();

}  // namespace sim
