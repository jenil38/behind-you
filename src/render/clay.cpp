#include "render/clay.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <unordered_map>

#include "render/material.hpp"

namespace render {
namespace {

using math::Vec3;

// Like the smaller of the two, but rounding off the crease where they are close.
float soft_min(float a, float b, float k) {
    if (k <= 0.0f) {
        return std::min(a, b);
    }
    const float h = std::max(k - std::abs(a - b), 0.0f) / k;
    return std::min(a, b) - h * h * k * 0.25f;
}

float random_at(int x, int y, int z) {
    auto n = static_cast<std::uint32_t>(x * 374761393 + y * 668265263 + z * 2147483629);
    n = (n ^ (n >> 13)) * 1274126177u;
    return static_cast<float>((n ^ (n >> 16)) & 0xffffu) / 32767.5f - 1.0f;
}

}  // namespace

float bumps(Vec3 p) {
    const float fx = std::floor(p.x);
    const float fy = std::floor(p.y);
    const float fz = std::floor(p.z);
    const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float tx = ease(p.x - fx);
    const float ty = ease(p.y - fy);
    const float tz = ease(p.z - fz);
    const int x = static_cast<int>(fx);
    const int y = static_cast<int>(fy);
    const int z = static_cast<int>(fz);
    float sum = 0.0f;
    for (int i = 0; i < 8; ++i) {
        const int dx = i & 1;
        const int dy = (i >> 1) & 1;
        const int dz = i >> 2;
        sum += (dx ? tx : 1 - tx) * (dy ? ty : 1 - ty) * (dz ? tz : 1 - tz) * random_at(x + dx, y + dy, z + dz);
    }
    return sum;
}

void Clay::limb(Vec3 from, Vec3 to, float radius_from, float radius_to) {
    shapes_.push_back({Kind::limb, from, to, radius_from, radius_to, math::identity(), bone, melt, carve});
}

void Clay::ball(Vec3 center, Vec3 radius, const math::Mat4& turn) {
    shapes_.push_back({Kind::ball, center, radius, 0, 0, math::inverse_rigid(math::translation(center) * turn), bone, melt, carve});
}

void Clay::block(Vec3 center, Vec3 half, float rounding, const math::Mat4& turn) {
    shapes_.push_back({Kind::block, center, half, rounding, 0, math::inverse_rigid(math::translation(center) * turn), bone, melt, carve});
}

float Clay::distance_to(const Shape& shape, Vec3 p) {
    switch (shape.kind) {
        case Kind::limb: {
            // Two balls of different size and everything between them.
            const Vec3 axis = shape.b - shape.a;
            const float l2 = math::dot(axis, axis);
            if (l2 < 1e-9f) {
                return math::length(p - shape.a) - std::max(shape.ra, shape.rb);
            }
            const float rr = shape.ra - shape.rb;
            const float a2 = l2 - rr * rr;
            const float il2 = 1.0f / l2;
            const Vec3 pa = p - shape.a;
            const float y = math::dot(pa, axis);
            const float z = y - l2;
            const Vec3 x = pa * l2 - axis * y;
            const float x2 = math::dot(x, x);
            const float y2 = y * y * l2;
            const float z2 = z * z * l2;
            const float k = (rr < 0 ? -1.0f : 1.0f) * rr * rr * x2;
            if ((z < 0 ? -1.0f : 1.0f) * a2 * z2 > k) {
                return std::sqrt(x2 + z2) * il2 - shape.rb;
            }
            if ((y < 0 ? -1.0f : 1.0f) * a2 * y2 < k) {
                return std::sqrt(x2 + y2) * il2 - shape.ra;
            }
            return (std::sqrt(x2 * a2 * il2) + y * rr) * il2 - shape.ra;
        }
        case Kind::ball: {
            const Vec3 q = math::transform_point(shape.back, p);
            const Vec3 r = shape.b;
            const Vec3 scaled{q.x / r.x, q.y / r.y, q.z / r.z};
            const Vec3 twice{scaled.x / r.x, scaled.y / r.y, scaled.z / r.z};
            const float k0 = math::length(scaled);
            const float k1 = math::length(twice);
            return k1 > 1e-6f ? k0 * (k0 - 1.0f) / k1 : -std::min({r.x, r.y, r.z});
        }
        default: {
            const Vec3 q = math::transform_point(shape.back, p);
            const Vec3 d{std::abs(q.x) - shape.b.x + shape.ra, std::abs(q.y) - shape.b.y + shape.ra,
                         std::abs(q.z) - shape.b.z + shape.ra};
            const Vec3 out{std::max(d.x, 0.0f), std::max(d.y, 0.0f), std::max(d.z, 0.0f)};
            return math::length(out) + std::min(std::max({d.x, d.y, d.z}), 0.0f) - shape.ra;
        }
    }
}

float Clay::distance(Vec3 p) const {
    float d = 1e6f;
    for (const Shape& shape : shapes_) {
        const float to = distance_to(shape, p);
        d = shape.carve ? -soft_min(-d, to, shape.melt) : soft_min(d, to, shape.melt);
    }
    return d;
}

MeshData Clay::mesh(float cell, Material material, Rgb tint, std::span<const Clay* const> around) const {
    MeshData out;
    if (shapes_.empty()) {
        return out;
    }
    Vec3 low{1e9f, 1e9f, 1e9f};
    Vec3 high{-1e9f, -1e9f, -1e9f};
    for (const Shape& shape : shapes_) {
        if (shape.carve) {
            continue;
        }
        const float reach = shape.kind == Kind::limb   ? std::max(shape.ra, shape.rb)
                            : shape.kind == Kind::ball ? std::max({shape.b.x, shape.b.y, shape.b.z})
                                                       : math::length(shape.b);
        const Vec3 r{reach, reach, reach};
        for (const Vec3 p : {shape.a, shape.kind == Kind::limb ? shape.b : shape.a}) {
            for (int axis = 0; axis < 3; ++axis) {
                low[axis] = std::min(low[axis], p[axis] - reach);
                high[axis] = std::max(high[axis], p[axis] + reach);
            }
        }
        static_cast<void>(r);
    }
    const float margin = 0.02f + 2.0f * cell;
    low = low - Vec3{margin, margin, margin};
    high = high + Vec3{margin, margin, margin};
    const std::array<int, 3> count{static_cast<int>((high.x - low.x) / cell) + 2, static_cast<int>((high.y - low.y) / cell) + 2,
                                   static_cast<int>((high.z - low.z) / cell) + 2};
    const auto index = [&](int x, int y, int z) {
        return (static_cast<std::size_t>(z) * static_cast<std::size_t>(count[1]) + static_cast<std::size_t>(y)) *
                   static_cast<std::size_t>(count[0]) + static_cast<std::size_t>(x);
    };
    const auto at = [&](int x, int y, int z) {
        return low + Vec3{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)} * cell;
    };
    const auto field = [&](Vec3 p) { return distance(p) - (relief ? relief(p) : 0.0f); };

    // Distances are only worked out near the surface: a block whose middle is farther
    // away than its corners reach cannot contain any of it.
    constexpr float unknown = std::numeric_limits<float>::max();
    std::vector<float> samples(static_cast<std::size_t>(count[0]) * static_cast<std::size_t>(count[1]) * static_cast<std::size_t>(count[2]), unknown);
    constexpr int block = 6;
    std::vector<std::array<int, 3>> near_surface;
    for (int z = 0; z + 1 < count[2]; z += block) {
        for (int y = 0; y + 1 < count[1]; y += block) {
            for (int x = 0; x + 1 < count[0]; x += block) {
                const Vec3 middle = at(x, y, z) + Vec3{1, 1, 1} * (cell * block * 0.5f);
                if (std::abs(distance(middle)) < cell * block * 0.9f + 0.03f) {
                    near_surface.push_back({x, y, z});
                }
            }
        }
    }
    const auto sample = [&](int x, int y, int z) {
        float& value = samples[index(x, y, z)];
        if (value == unknown) {
            value = field(at(x, y, z));
        }
        return value;
    };

    // One point per cell that the surface passes through, in the middle of the places
    // where it cuts the cell's edges.
    std::unordered_map<std::size_t, std::uint32_t> point_in;
    std::vector<Vec3> points;
    std::vector<std::array<int, 3>> cells;
    for (const auto& [x0, y0, z0] : near_surface) {
        for (int z = z0; z < std::min(z0 + block, count[2] - 1); ++z) {
            for (int y = y0; y < std::min(y0 + block, count[1] - 1); ++y) {
                for (int x = x0; x < std::min(x0 + block, count[0] - 1); ++x) {
                    std::array<float, 8> d{};
                    int inside = 0;
                    for (int i = 0; i < 8; ++i) {
                        d[static_cast<std::size_t>(i)] = sample(x + (i & 1), y + ((i >> 1) & 1), z + (i >> 2));
                        inside += d[static_cast<std::size_t>(i)] < 0.0f;
                    }
                    if (inside == 0 || inside == 8) {
                        continue;
                    }
                    Vec3 sum;
                    int cuts = 0;
                    for (int i = 0; i < 8; ++i) {
                        for (const int step : {1, 2, 4}) {
                            if (i & step) {
                                continue;
                            }
                            const float a = d[static_cast<std::size_t>(i)];
                            const float b = d[static_cast<std::size_t>(i | step)];
                            if ((a < 0.0f) == (b < 0.0f)) {
                                continue;
                            }
                            const Vec3 p = at(x + (i & 1), y + ((i >> 1) & 1), z + (i >> 2));
                            const Vec3 q = at(x + ((i | step) & 1), y + (((i | step) >> 1) & 1), z + ((i | step) >> 2));
                            sum += math::lerp(p, q, a / (a - b));
                            ++cuts;
                        }
                    }
                    point_in.emplace(index(x, y, z), static_cast<std::uint32_t>(points.size()));
                    points.push_back(sum * (1.0f / static_cast<float>(cuts)));
                    cells.push_back({x, y, z});
                }
            }
        }
    }

    // Move every point onto the surface and see which way it faces there.
    const float h = std::max(cell * 0.35f, 0.0012f);
    std::vector<Vec3> normals(points.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto slope = [&](Vec3 p) {
            return Vec3{field(p + Vec3{h, 0, 0}) - field(p - Vec3{h, 0, 0}), field(p + Vec3{0, h, 0}) - field(p - Vec3{0, h, 0}),
                        field(p + Vec3{0, 0, h}) - field(p - Vec3{0, 0, h})} * (0.5f / h);
        };
        Vec3 g = slope(points[i]);
        const float steep = std::max(math::dot(g, g), 0.25f);
        const float off = std::clamp(field(points[i]), -cell, cell);
        points[i] = points[i] - g * (off / steep);
        g = slope(points[i]);
        normals[i] = math::normalize(g);
    }

    // What else each point needs, once.
    std::vector<Vertex> plain(points.size());
    const auto anything = [&](Vec3 p) {
        float d = distance(p);
        for (const Clay* other : around) {
            d = std::min(d, other->distance(p));
        }
        return d;
    };
    for (std::size_t i = 0; i < points.size(); ++i) {
        Vertex& v = plain[i];
        v.position = points[i];
        v.normal = normals[i];
        v.material = material;
        v.tint = tint;
        if (paint) {
            const Rgb c = paint(points[i], normals[i]);
            v.tint = {tint.r * c.r, tint.g * c.g, tint.b * c.b};
        }
        float closed = 0.0f;
        for (const float reach : {0.015f, 0.04f, 0.09f}) {
            closed += std::max(0.0f, reach - anything(points[i] + normals[i] * reach)) / reach * 0.42f;
        }
        v.occlusion = std::clamp(1.0f - closed, 0.12f, 1.0f);
        // Each bone pulls the more, the closer its shapes are.
        std::array<float, 64> pull{};
        for (const Shape& shape : shapes_) {
            if (!shape.carve) {
                const float d = std::max(distance_to(shape, points[i]), 0.0f);
                float& strongest = pull[static_cast<std::size_t>(shape.bone)];
                strongest = std::max(strongest, std::exp(-d / 0.018f));
            }
        }
        std::size_t first = 0;
        for (std::size_t b = 1; b < pull.size(); ++b) {
            if (pull[b] > pull[first]) {
                first = b;
            }
        }
        std::size_t second = first == 0 ? 1 : 0;
        for (std::size_t b = 0; b < pull.size(); ++b) {
            if (b != first && pull[b] > pull[second]) {
                second = b;
            }
        }
        const float share = pull[second] / std::max(pull[first] + pull[second], 1e-9f);
        v.bones[0] = static_cast<std::uint8_t>(first);
        v.bones[1] = static_cast<std::uint8_t>(share > 0.01f ? second : first);
        v.weight = share > 0.01f ? share : 0.0f;
    }

    // Two triangles across every grid edge that the surface cuts, textured from the
    // side they face most.
    std::map<std::pair<std::uint32_t, int>, std::uint32_t> made;
    const float tile = 1.0f / material_info[static_cast<std::size_t>(material)].tile;
    const auto corner = [&](std::uint32_t point, int side) {
        const auto [found, fresh] = made.try_emplace({point, side}, static_cast<std::uint32_t>(out.vertices.size()));
        if (fresh) {
            Vertex v = plain[point];
            const float s = side & 1 ? -1.0f : 1.0f;
            switch (side / 2) {
                case 0:
                    v.tangent = {0, 0, -s};
                    v.u = -s * v.position.z * tile;
                    v.v = v.position.y * tile;
                    break;
                case 1:
                    v.tangent = {1, 0, 0};
                    v.u = v.position.x * tile;
                    v.v = -s * v.position.z * tile;
                    break;
                default:
                    v.tangent = {s, 0, 0};
                    v.u = s * v.position.x * tile;
                    v.v = v.position.y * tile;
                    break;
            }
            out.vertices.push_back(v);
        }
        return found->second;
    };
    for (std::size_t i = 0; i < cells.size(); ++i) {
        const auto [x, y, z] = cells[i];
        const bool inside = sample(x, y, z) < 0.0f;
        for (int axis = 0; axis < 3; ++axis) {
            // The edge from this cell's first corner along the axis, and the four cells
            // that share it.
            const std::array<int, 3> step{axis == 0, axis == 1, axis == 2};
            if ((sample(x + step[0], y + step[1], z + step[2]) < 0.0f) == inside) {
                continue;
            }
            const std::array<int, 3> s{axis == 2, axis == 0, axis == 1};
            const std::array<int, 3> t{axis == 1, axis == 2, axis == 0};
            std::array<std::uint32_t, 4> quad{};
            bool whole = true;
            for (std::size_t k = 0; k < 4; ++k) {
                const int ds = k == 1 || k == 2;
                const int dt = k >= 2;
                const int cx = x - s[0] * ds - t[0] * dt;
                const int cy = y - s[1] * ds - t[1] * dt;
                const int cz = z - s[2] * ds - t[2] * dt;
                if (cx < 0 || cy < 0 || cz < 0) {
                    whole = false;
                    break;
                }
                const auto found = point_in.find(index(cx, cy, cz));
                if (found == point_in.end()) {
                    whole = false;
                    break;
                }
                quad[k] = found->second;
            }
            if (!whole) {
                continue;
            }
            if (!inside) {
                std::swap(quad[1], quad[3]);
            }
            const Vec3 n = normals[quad[0]] + normals[quad[1]] + normals[quad[2]] + normals[quad[3]];
            const Vec3 a{std::abs(n.x), std::abs(n.y), std::abs(n.z)};
            const int major = a.x > a.y && a.x > a.z ? 0 : a.y > a.z * 1.15f ? 1 : 2;
            const int side = major * 2 + (n[major] < 0.0f);
            const std::array<std::uint32_t, 4> v{corner(quad[0], side), corner(quad[1], side), corner(quad[2], side), corner(quad[3], side)};
            // Split along the shorter diagonal.
            if (math::length(points[quad[0]] - points[quad[2]]) <= math::length(points[quad[1]] - points[quad[3]])) {
                out.indices.insert(out.indices.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
            } else {
                out.indices.insert(out.indices.end(), {v[1], v[2], v[3], v[1], v[3], v[0]});
            }
        }
    }
    return out;
}

}  // namespace render
