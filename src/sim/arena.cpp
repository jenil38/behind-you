#include "sim/arena.hpp"

#include <array>

namespace sim {
namespace {

// A box standing on the ground, given the centre of its base and its full size.
constexpr ArenaBox standing(Surface surface, float x, float z, float width, float height,
                            float depth) {
    return {{{x, height * 0.5f, z}, {width * 0.5f, height * 0.5f, depth * 0.5f}}, surface};
}

// 40 x 40 metres and symmetrical, so no spawn has an advantage. A jump clears
// about 1.6 m: crates (1.2) can be climbed, platforms (2.4) only from a crate.
constexpr std::array boxes{
    ArenaBox{{{0.0f, -0.5f, 0.0f}, {21.0f, 0.5f, 21.0f}}, Surface::floor},
    standing(Surface::wall, 0.0f, -20.5f, 42.0f, 5.0f, 1.0f),
    standing(Surface::wall, 0.0f, 20.5f, 42.0f, 5.0f, 1.0f),
    standing(Surface::wall, -20.5f, 0.0f, 1.0f, 5.0f, 42.0f),
    standing(Surface::wall, 20.5f, 0.0f, 1.0f, 5.0f, 42.0f),

    standing(Surface::platform, 0.0f, 0.0f, 7.0f, 2.4f, 7.0f),
    standing(Surface::crate, 4.5f, 0.0f, 2.0f, 1.2f, 2.0f),
    standing(Surface::crate, -4.5f, 0.0f, 2.0f, 1.2f, 2.0f),

    standing(Surface::wall, 0.0f, -10.0f, 8.0f, 3.0f, 1.0f),
    standing(Surface::wall, 0.0f, 10.0f, 8.0f, 3.0f, 1.0f),
    standing(Surface::wall, -11.0f, 0.0f, 1.0f, 3.0f, 8.0f),
    standing(Surface::wall, 11.0f, 0.0f, 1.0f, 3.0f, 8.0f),

    standing(Surface::wall, 10.0f, 10.0f, 2.0f, 4.0f, 2.0f),
    standing(Surface::wall, -10.0f, 10.0f, 2.0f, 4.0f, 2.0f),
    standing(Surface::wall, 10.0f, -10.0f, 2.0f, 4.0f, 2.0f),
    standing(Surface::wall, -10.0f, -10.0f, 2.0f, 4.0f, 2.0f),

    standing(Surface::crate, 15.0f, 5.0f, 1.8f, 1.2f, 1.8f),
    standing(Surface::crate, -15.0f, -5.0f, 1.8f, 1.2f, 1.8f),
    standing(Surface::crate, 5.0f, -15.0f, 1.8f, 1.2f, 1.8f),
    standing(Surface::crate, -5.0f, 15.0f, 1.8f, 1.2f, 1.8f),
};

constexpr std::array spawns{
    math::Vec3{17.0f, 0.0f, 17.0f},  math::Vec3{-17.0f, 0.0f, -17.0f},
    math::Vec3{17.0f, 0.0f, -17.0f}, math::Vec3{-17.0f, 0.0f, 17.0f},
    math::Vec3{17.0f, 0.0f, 0.0f},   math::Vec3{-17.0f, 0.0f, 0.0f},
    math::Vec3{0.0f, 0.0f, 17.0f},   math::Vec3{0.0f, 0.0f, -17.0f},
};

}  // namespace

std::span<const ArenaBox> arena_boxes() { return boxes; }
std::span<const math::Vec3> spawn_points() { return spawns; }

}  // namespace sim
