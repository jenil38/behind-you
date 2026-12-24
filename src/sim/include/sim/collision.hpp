#pragma once

#include <optional>

#include "math/vec3.hpp"

namespace sim {

// Axis-aligned bounding box: a box that never rotates.
struct Aabb {
    math::Vec3 center;
    math::Vec3 half;
};

// Boxes that only touch do not overlap.
bool overlaps(const Aabb& a, const Aabb& b);

// How far along start -> start + travel the segment first enters the box, from
// 0 to 1. Empty if it misses. Testing the whole path rather than the end point
// stops fast projectiles from jumping through thin walls.
std::optional<float> segment_hit(math::Vec3 start, math::Vec3 travel, const Aabb& box);

}  // namespace sim
