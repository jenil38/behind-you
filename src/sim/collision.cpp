#include "sim/collision.hpp"

#include <algorithm>
#include <cmath>

namespace sim {

bool overlaps(const Aabb& a, const Aabb& b) {
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(a.center[axis] - b.center[axis]) >= a.half[axis] + b.half[axis]) {
            return false;
        }
    }
    return true;
}

std::optional<float> segment_hit(math::Vec3 start, math::Vec3 travel, const Aabb& box) {
    float enter = 0.0f;
    float exit = 1.0f;
    for (int axis = 0; axis < 3; ++axis) {
        const float low = box.center[axis] - box.half[axis];
        const float high = box.center[axis] + box.half[axis];
        if (std::abs(travel[axis]) < 1e-8f) {
            if (start[axis] < low || start[axis] > high) {
                return std::nullopt;
            }
            continue;
        }
        float t0 = (low - start[axis]) / travel[axis];
        float t1 = (high - start[axis]) / travel[axis];
        if (t0 > t1) {
            std::swap(t0, t1);
        }
        enter = std::max(enter, t0);
        exit = std::min(exit, t1);
        if (enter > exit) {
            return std::nullopt;
        }
    }
    return enter;
}

}  // namespace sim
