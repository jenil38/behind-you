#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "math/vec3.hpp"
#include "sim/level.hpp"

namespace sim {

// Finds ways through a level. The floor is cut into half-metre squares that each
// know how high one can stand there. For a goal, one flood outwards gives every
// square its distance, and anyone anywhere then only has to walk downhill. That is
// much cheaper than a separate search for each monster.
class NavGrid {
public:
    enum class Layer { floor, ceiling };

    // `radius` is the clearance kept from obstacles.
    NavGrid(const Level& level, float radius, Layer layer = Layer::floor);

    struct Field {
        std::vector<std::uint16_t> cost;  // tenths of a metre to the goal
        float climb_cost = 0.0f;
    };

    // `climb_cost` is how many metres of detour one metre of climbing is worth.
    void flood(math::Vec3 goal, float climb_cost, Field& field) const;

    // Metres still to go, or a huge number if there is no way.
    float distance(const Field& field, math::Vec3 from) const;
    // Where to head next, as straight as the obstacles allow.
    math::Vec3 next_point(const Field& field, math::Vec3 from) const;

    float height_at(math::Vec3 position) const;
    bool can_stand(math::Vec3 position) const;

private:
    int index(math::Vec3 position) const;
    math::Vec3 center(int cell) const;
    // In tenths of a metre, or empty if that step is impossible.
    std::optional<int> step_cost(int from, int dx, int dz, float climb_cost) const;
    bool straight(math::Vec3 from, math::Vec3 to) const;

    math::Vec3 low_;
    int width_;
    int depth_;
    std::vector<float> height_;
};

// The grids for one level, built on first use and shared by everyone.
struct Navigation {
    NavGrid floor;
    NavGrid wide;  // for the boss
    NavGrid ceiling;
};
const Navigation& navigation(int level);

}  // namespace sim
