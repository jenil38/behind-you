#include "sim/navigation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace sim {
namespace {

using math::Vec3;

constexpr float cell_size = 0.5f;
constexpr float head_room = 1.9f;
constexpr float step_height = 0.5f;   // walked over without noticing
constexpr float climb_limit = 3.0f;   // the most that can be climbed in one go
constexpr float blocked = 1000.0f;
constexpr std::uint16_t unreachable = std::numeric_limits<std::uint16_t>::max();

struct Offset {
    int dx, dz;
};
constexpr std::array<Offset, 8> neighbours{
    {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}};

}  // namespace

NavGrid::NavGrid(const Level& level, float radius, Layer layer)
    : low_(level.low),
      width_(static_cast<int>(std::ceil((level.high.x - level.low.x) / cell_size))),
      depth_(static_cast<int>(std::ceil((level.high.z - level.low.z) / cell_size))),
      height_(static_cast<std::size_t>(width_ * depth_), 0.0f) {
    for (int cell = 0; cell < width_ * depth_; ++cell) {
        const Vec3 at = center(cell);
        float& height = height_[static_cast<std::size_t>(cell)];
        const auto covers = [&](const Aabb& box) {
            return std::abs(at.x - box.center.x) < box.half.x + radius &&
                   std::abs(at.z - box.center.z) < box.half.z + radius;
        };
        // Close to the outer walls there is no room for a body.
        if (at.x < level.low.x + radius || at.x > level.high.x - radius ||
            at.z < level.low.z + radius || at.z > level.high.z - radius) {
            height = blocked;
        } else if (layer == Layer::ceiling) {
            // Upside down, the only obstacles are things that reach the ceiling.
            for (const LevelBox& box : level.boxes) {
                if (box.prop != Prop::ceiling && covers(box.box) &&
                    box.box.center.y + box.box.half.y > level.ceiling - 0.7f) {
                    height = blocked;
                }
            }
        } else {
            // Stand on the ground, or on whatever leaves too little head room above.
            for (bool raised = true; raised;) {
                raised = false;
                for (const LevelBox& box : level.boxes) {
                    const float bottom = box.box.center.y - box.box.half.y;
                    const float top = box.box.center.y + box.box.half.y;
                    if (top > height + 0.01f && bottom < height + head_room && covers(box.box)) {
                        height = top;
                        raised = true;
                    }
                }
            }
            // High roofs are out of bounds, and so is standing under the ceiling.
            if (height > 3.2f || (level.ceiling > 0.0f && height > level.ceiling - head_room)) {
                height = blocked;
            }
        }
    }
}

int NavGrid::index(Vec3 position) const {
    const int x = std::clamp(static_cast<int>((position.x - low_.x) / cell_size), 0, width_ - 1);
    const int z = std::clamp(static_cast<int>((position.z - low_.z) / cell_size), 0, depth_ - 1);
    return z * width_ + x;
}

Vec3 NavGrid::center(int cell) const {
    return {low_.x + (static_cast<float>(cell % width_) + 0.5f) * cell_size,
            height_[static_cast<std::size_t>(cell)],
            low_.z + (static_cast<float>(cell / width_) + 0.5f) * cell_size};
}

float NavGrid::height_at(Vec3 position) const {
    return height_[static_cast<std::size_t>(index(position))];
}

bool NavGrid::can_stand(Vec3 position) const { return height_at(position) < blocked; }

std::optional<int> NavGrid::step_cost(int from, int dx, int dz, float climb_cost) const {
    const int x = from % width_ + dx;
    const int z = from / width_ + dz;
    if (x < 0 || x >= width_ || z < 0 || z >= depth_) {
        return std::nullopt;
    }
    const auto height = [&](int cell) { return height_[static_cast<std::size_t>(cell)]; };
    const float here = height(from);
    const float rise = height(z * width_ + x) - here;
    if (here >= blocked || here + rise >= blocked || rise > climb_limit) {
        return std::nullopt;
    }
    if (dx != 0 && dz != 0) {
        // Diagonally only across level ground, so corners are never cut.
        const bool level_ground = std::abs(rise) <= step_height &&
                                  std::abs(height(from + dx) - here) <= step_height &&
                                  std::abs(height(from + dz * width_) - here) <= step_height;
        return level_ground ? std::optional(7) : std::nullopt;
    }
    if (rise > step_height) {
        return 5 + std::min(400, static_cast<int>(rise * climb_cost * 10.0f));
    }
    return rise < -step_height ? 10 : 5;
}

void NavGrid::flood(Vec3 goal, float climb_cost, Field& field) const {
    field.cost.assign(height_.size(), unreachable);
    field.climb_cost = climb_cost;
    int start = index(goal);
    if (height_[static_cast<std::size_t>(start)] >= blocked) {
        // The goal is squeezed against something: use the nearest free square.
        float best = std::numeric_limits<float>::max();
        for (int cell = 0; cell < width_ * depth_; ++cell) {
            const Vec3 at = center(cell);
            const float d = std::hypot(at.x - goal.x, at.z - goal.z);
            if (at.y < blocked && d < best) {
                best = d;
                start = cell;
            }
        }
    }

    // Costs are small whole numbers, so instead of sorting, squares wait in one
    // bucket per cost. A step costs less than the number of buckets, which is why
    // they can be reused in a ring.
    std::array<std::vector<int>, 512> buckets;
    field.cost[static_cast<std::size_t>(start)] = 0;
    buckets[0].push_back(start);
    std::size_t waiting = 1;
    for (std::size_t cost = 0; waiting > 0; ++cost) {
        std::vector<int>& bucket = buckets[cost % buckets.size()];
        for (std::size_t i = 0; i < bucket.size(); ++i) {
            const int cell = bucket[i];
            --waiting;
            if (field.cost[static_cast<std::size_t>(cell)] != cost) {
                continue;  // reached more cheaply in the meantime
            }
            for (const Offset& step : neighbours) {
                const int x = cell % width_ + step.dx;
                const int z = cell / width_ + step.dz;
                if (x < 0 || x >= width_ || z < 0 || z >= depth_) {
                    continue;
                }
                // The walk goes the other way, from the neighbour towards the goal.
                const int from = z * width_ + x;
                const auto price = step_cost(from, -step.dx, -step.dz, climb_cost);
                if (!price) {
                    continue;
                }
                const std::size_t total = cost + static_cast<std::size_t>(*price);
                if (total < field.cost[static_cast<std::size_t>(from)]) {
                    field.cost[static_cast<std::size_t>(from)] = static_cast<std::uint16_t>(total);
                    buckets[total % buckets.size()].push_back(from);
                    ++waiting;
                }
            }
        }
        bucket.clear();
    }
}

float NavGrid::distance(const Field& field, Vec3 from) const {
    if (field.cost.empty()) {
        return 1e9f;
    }
    const std::uint16_t cost = field.cost[static_cast<std::size_t>(index(from))];
    return cost == unreachable ? 1e9f : static_cast<float>(cost) * 0.1f;
}

bool NavGrid::straight(Vec3 from, Vec3 to) const {
    const float height = height_at(from);
    const float length = std::hypot(to.x - from.x, to.z - from.z);
    const int samples = static_cast<int>(length / (cell_size * 0.4f)) + 1;
    for (int i = 1; i <= samples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(samples);
        if (std::abs(height_at(math::lerp(from, to, t)) - height) > step_height) {
            return false;
        }
    }
    return true;
}

Vec3 NavGrid::next_point(const Field& field, Vec3 from) const {
    if (field.cost.empty()) {
        return from;
    }
    int cell = index(from);
    int best = cell;
    for (int step = 0; step < 14; ++step) {
        int next = cell;
        // From inside an obstacle, any way out will do.
        const bool stuck = height_[static_cast<std::size_t>(cell)] >= blocked;
        int lowest = std::numeric_limits<int>::max();
        for (const Offset& offset : neighbours) {
            const int x = cell % width_ + offset.dx;
            const int z = cell / width_ + offset.dz;
            if (x < 0 || x >= width_ || z < 0 || z >= depth_) {
                continue;
            }
            const int candidate = z * width_ + x;
            const std::uint16_t rest = field.cost[static_cast<std::size_t>(candidate)];
            const auto price = stuck ? std::optional(5)
                                     : step_cost(cell, offset.dx, offset.dz, field.climb_cost);
            if (rest != unreachable && rest < field.cost[static_cast<std::size_t>(cell)] && price &&
                rest + *price < lowest) {
                lowest = rest + *price;
                next = candidate;
            }
        }
        if (next == cell) {
            break;
        }
        const bool level_ground = std::abs(height_[static_cast<std::size_t>(next)] -
                                           height_[static_cast<std::size_t>(cell)]) <= step_height;
        if (step > 0 && (!level_ground || !straight(from, center(next)))) {
            break;
        }
        best = next;
        if (!level_ground) {
            break;  // climb or drop here first
        }
        cell = next;
    }
    return center(best);
}

const Navigation& navigation(int level) {
    static const std::vector<Navigation> all = [] {
        std::vector<Navigation> out;
        for (const Level& l : levels()) {
            out.push_back({NavGrid(l, 0.36f), NavGrid(l, 1.0f),
                           NavGrid(l, 0.45f, NavGrid::Layer::ceiling)});
        }
        return out;
    }();
    return all[static_cast<std::size_t>(level)];
}

}  // namespace sim
