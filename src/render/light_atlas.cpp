#include "light_atlas.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace render {
namespace {

using math::Vec3;

int across_axis(int face) { return face / 2 == 0 ? 2 : 0; }
int up_axis(int face) { return face / 2 == 1 ? 2 : 1; }

bool inside(const SolidBox& box, Vec3 p) {
    return std::abs(p.x - box.center.x) < box.half.x && std::abs(p.y - box.center.y) < box.half.y &&
           std::abs(p.z - box.center.z) < box.half.z;
}

bool can_be_seen(const std::vector<SolidBox>& boxes, std::size_t which, int face, Vec3 low, Vec3 high) {
    const SolidBox& box = boxes[which];
    const int axis = face / 2;
    const float side = face % 2 == 0 ? 1.0f : -1.0f;
    constexpr int grid = 9;
    for (int i = 0; i < grid * grid; ++i) {
        Vec3 p = box.center;
        p[axis] += side * (box.half[axis] + 0.02f);
        const int s = across_axis(face);
        const int t = up_axis(face);
        p[s] += box.half[s] * (2.0f * (static_cast<float>(i % grid) + 0.5f) / grid - 1.0f);
        p[t] += box.half[t] * (2.0f * (static_cast<float>(i / grid) + 0.5f) / grid - 1.0f);
        if (p.x < low.x || p.x > high.x || p.y < low.y || p.y > high.y || p.z < low.z || p.z > high.z) {
            continue;
        }
        if (std::none_of(boxes.begin(), boxes.end(), [&](const SolidBox& other) {
                return !other.see_through && inside(other, p);
            })) {
            return true;
        }
    }
    return false;
}

}  // namespace

LightAtlas::LightAtlas(const std::vector<SolidBox>& boxes, Vec3 low, Vec3 high, float texel) {
    faces.resize(boxes.size() * 6);
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        for (int face = 0; face < 6; ++face) {
            if (!can_be_seen(boxes, i, face, low, high)) {
                continue;
            }
            Rect& rect = faces[i * 6 + static_cast<std::size_t>(face)];
            const auto texels = [&](int axis) {
                const float size = boxes[i].half[axis] * 2.0f;
                return std::clamp(static_cast<int>(std::ceil(size / texel)) + 1, 2, width - 2);
            };
            rect.width = texels(across_axis(face));
            rect.height = texels(up_axis(face));
        }
    }
    // Fill rows from left to right, tallest faces first.
    std::vector<std::size_t> order(faces.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::sort(order.begin(), order.end(),
              [&](std::size_t a, std::size_t b) { return faces[a].height > faces[b].height; });
    int x = 0;
    int row = 0;
    int tallest = 0;
    for (const std::size_t i : order) {
        Rect& rect = faces[i];
        if (x + rect.width > width) {
            x = 0;
            row += tallest;
            tallest = 0;
        }
        rect.x = x;
        rect.y = row;
        x += rect.width;
        tallest = std::max(tallest, rect.height);
    }
    height = (row + tallest + 63) / 64 * 64;
}

std::array<float, 2> LightAtlas::place(const SolidBox& box, int face, float s, float t) const {
    // The outermost samples lie exactly on the edges of the face, so filtering never
    // reaches a neighbour in the image.
    const Rect& rect = faces[static_cast<std::size_t>(face)];
    const auto along = [&](float metres, int axis, int start, int count) {
        const float share = metres / std::max(box.half[axis] * 2.0f, 1e-5f);
        return static_cast<float>(start) + 0.5f + std::clamp(share, 0.0f, 1.0f) * static_cast<float>(count - 1);
    };
    return {along(s, across_axis(face % 6), rect.x, rect.width) / static_cast<float>(width),
            along(t, up_axis(face % 6), rect.y, rect.height) / static_cast<float>(height)};
}

}  // namespace render
