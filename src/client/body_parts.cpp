#include "body_parts.hpp"

namespace client {

std::array<Vec3, 4> finger_joints(const Hand& at, float side, const Fingers& fingers, int finger) {
    const Vec3 thumb = math::cross(at.along, at.palm) * side;
    const float k = static_cast<float>(finger) - 1.5f;
    const float share = (finger == 0 ? 0.92f : finger == 3 ? 0.80f : 1.0f) * fingers.length;
    const Vec3 way = math::normalize(at.along - thumb * (k * fingers.spread));
    constexpr std::array bones{0.042f, 0.028f, 0.022f};
    std::array<Vec3, 4> out;
    out[0] = at.wrist + at.along * (0.092f - 0.003f * k * k) - thumb * (k * 0.0205f);
    float angle = 0.0f;
    for (std::size_t j = 0; j < 3; ++j) {
        angle += fingers.bend[j];
        out[j + 1] = out[j] + (way * std::cos(angle) + at.palm * std::sin(angle)) * (bones[j] * share);
    }
    return out;
}

void hand(Clay& clay, const Hand& at, float side, const Fingers& fingers) {
    const Vec3 d = at.along;
    const Vec3 n = at.palm;
    const Vec3 thumb = math::cross(d, n) * side;
    const float t = fingers.thickness;
    clay.melt = 0.018f * t;
    clay.limb(at.wrist - d * 0.02f, at.wrist + d * 0.02f, 0.030f * t, 0.030f * t);
    for (const float across : {-0.022f, 0.0f, 0.022f}) {
        clay.limb(at.wrist + d * 0.025f + thumb * across, at.wrist + d * 0.088f + thumb * (across * 1.15f), 0.0165f * t, 0.0150f * t);
    }
    clay.melt = 0.009f * t;
    for (int i = 0; i < 4; ++i) {
        const std::array<Vec3, 4> joints = finger_joints(at, side, fingers, i);
        constexpr std::array widths{0.0118f, 0.0108f, 0.0100f, 0.0088f};
        for (std::size_t j = 0; j < 3; ++j) {
            clay.limb(joints[j], joints[j + 1], widths[j] * t, widths[j + 1] * t * (j == 2 ? fingers.point : 1.0f));
        }
    }
    const Vec3 root = at.wrist + d * 0.030f + thumb * 0.028f;
    const Vec3 knuckle = root + math::normalize(d * 0.75f + thumb * 0.55f + n * 0.45f) * 0.040f * fingers.length;
    const Vec3 tip = knuckle + math::normalize(d * 0.75f + n * 0.65f - thumb * 0.05f) * 0.040f * fingers.length;
    clay.limb(root, knuckle, 0.0165f * t, 0.0130f * t);
    clay.limb(knuckle, tip, 0.0130f * t, 0.0112f * t * fingers.point);
}

float folds(Vec3 p, float along, float strength) {
    const float wander = bumps(p * 9.0f) * 0.9f + bumps(p * 21.0f) * 0.35f;
    const float ridge = std::sin(along * 62.0f + wander * 4.2f);
    return strength * (0.55f * ridge + 0.9f * bumps({p.x * 15.0f, p.y * 24.0f, p.z * 15.0f}));
}

}  // namespace client
