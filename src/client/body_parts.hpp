#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "bodies.hpp"
#include "render/clay.hpp"

// What the models of people and monsters have in common.
namespace client {

using render::bumps;
using render::Clay;
using render::Material;
using render::MeshBuilder;
using render::MeshData;
using render::Rgb;
using render::rgb;

inline constexpr std::array sides{-1.0f, 1.0f};
inline Vec3 on(float side, Vec3 p) { return {p.x * side, p.y, p.z}; }
inline int left_or_right(float side, int left) { return side < 0 ? left : left + 1; }
inline float smooth(float low, float high, float x) {
    const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// 1 at `center`, fading to 0 at `reach` on either side.
inline float near(float x, float center, float reach) { return 1.0f - smooth(0.0f, reach, std::abs(x - center)); }

inline void join(MeshData& all, const MeshData& part) { all.append(part, math::identity()); }

// A gloved or bare hand with its fingers bent by the given angles.
struct Fingers {
    std::array<float, 3> bend{0.70f, 1.05f, 0.85f};
    float length = 1.0f;
    float thickness = 1.0f;
    float spread = 0.0f;
    float point = 1.0f;  // how thick the tips are, against the rest
};
void hand(Clay& clay, const Hand& at, float side, const Fingers& fingers);
// From the knuckle to the tip; finger 0 is next to the thumb.
std::array<Vec3, 4> finger_joints(const Hand& at, float side, const Fingers& fingers, int finger);

// Folds in cloth: ridges across a limb, strongest at its joints.
float folds(Vec3 p, float along, float strength);

}  // namespace client
