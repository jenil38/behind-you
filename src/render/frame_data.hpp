#pragma once

#include <array>
#include <cstdint>

#include "math/mat4.hpp"
#include "math/vec3.hpp"
#include "render/mesh_builder.hpp"

namespace render {

// GPU blocks count in groups of four numbers.
struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};
inline Vec4 pack(math::Vec3 v, float w = 0.0f) { return {v.x, v.y, v.z, w}; }
inline Vec4 pack(Rgb c, float w = 0.0f) { return {c.r, c.g, c.b, w}; }

inline constexpr std::size_t max_spots = 4;
inline constexpr std::size_t max_feet = 16;
inline constexpr std::size_t max_ripples = 16;

struct SpotData {
    Vec4 position;
    Vec4 direction;
    math::Mat4 shadow_matrix;
};

// Matches the Frame block in frame.glsl.
struct FrameData {
    math::Mat4 view_projection;
    math::Mat4 from_clip;
    math::Mat4 sun_matrix;
    math::Mat4 mirror_matrix;
    Vec4 eye;
    Vec4 sun_direction;
    Vec4 sun_color;
    Vec4 sky_flash;
    Vec4 volume_low;
    Vec4 volume_scale;
    Vec4 haze;
    Vec4 ground;
    Vec4 mirror_point;
    Vec4 room_low;
    Vec4 room_high;
    Vec4 target;
    std::array<std::int32_t, 4> counts{};
    std::array<SpotData, max_spots> spots;
    std::array<Vec4, max_feet> feet;
    std::array<Vec4, max_ripples> ripples;
};

// Texture units, the same in every shader that lights something.
enum Unit : unsigned {
    unit_material_color = 0,
    unit_material_surface = 1,
    unit_map_steady = 2,
    unit_map_failing = 3,
    unit_volume_steady = 4,
    unit_volume_steady_from = 5,
    unit_volume_failing = 6,
    unit_randoms = 7,
    unit_volume_failing_from = 8,
    unit_sun_shadow = 9,
    unit_spot_shadow = 10,
    unit_surroundings = 11,
    unit_mirror_image = 12,
    unit_stains = 13,
    unit_drops = 14,
    unit_picture = 15,
};

}  // namespace render
