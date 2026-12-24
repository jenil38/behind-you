#include "render/mesh_builder.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace render {
namespace {

using math::Vec3;

int main_axis(Vec3 v) {
    const Vec3 a{std::abs(v.x), std::abs(v.y), std::abs(v.z)};
    return a.x >= a.y && a.x >= a.z ? 0 : a.y >= a.z ? 1 : 2;
}

// Any direction at a right angle to v.
Vec3 perpendicular(Vec3 v) {
    return math::normalize(std::abs(v.y) < 0.9f ? math::cross(v, {0, 1, 0}) : math::cross(v, {1, 0, 0}));
}

float to_linear(std::uint32_t byte) {
    const float c = static_cast<float>(byte & 255u) / 255.0f;
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

}  // namespace

Rgb rgb(std::uint32_t hex) { return {to_linear(hex >> 16), to_linear(hex >> 8), to_linear(hex)}; }

void MeshData::append(const MeshData& other, const math::Mat4& transform) {
    const auto first = static_cast<std::uint32_t>(vertices.size());
    for (Vertex vertex : other.vertices) {
        vertex.position = math::transform_point(transform, vertex.position);
        vertex.normal = math::normalize(math::transform_direction(transform, vertex.normal));
        vertex.tangent = math::normalize(math::transform_direction(transform, vertex.tangent));
        vertices.push_back(vertex);
    }
    for (const std::uint32_t index : other.indices) {
        indices.push_back(first + index);
    }
}

void MeshBuilder::glowing(float brightness, bool failing) {
    // Seven bits on a square-root scale up to 60, and one for "goes out".
    const float level = std::sqrt(std::clamp(brightness / 60.0f, 0.0f, 1.0f)) * 127.0f;
    glow_ = static_cast<std::uint8_t>(level + 0.5f) | (failing ? 128u : 0u);
}

void MeshBuilder::shift_texture() {
    ++shifts_;
    shift_u_ = std::fmod(static_cast<float>(shifts_) * 0.7548777f, 1.0f);
    shift_v_ = std::fmod(static_cast<float>(shifts_) * 0.5698403f, 1.0f);
}

// Every shape ends up here: a convex polygon whose corners already have texture
// positions, in metres.
void MeshBuilder::face(std::span<const Corner> corners, Vec3 tangent, Vec3 facing) {
    const float tile = material_info[static_cast<std::size_t>(material)].tile;
    const auto first = static_cast<std::uint32_t>(data_.vertices.size());
    const Vec3 world_facing = math::transform_direction(transform, facing);
    int light_face = -1;
    if (boxes_ && box_ >= 0) {
        const int axis = main_axis(world_facing);
        light_face = box_ * 6 + (face_ >= 0 ? face_ : axis * 2 + (world_facing[axis] < 0.0f ? 1 : 0));
    }
    for (const Corner& corner : corners) {
        Vertex vertex;
        vertex.position = math::transform_point(transform, corner.position);
        vertex.normal = math::normalize(math::transform_direction(transform, corner.normal));
        // Keep the tangent at a right angle to the normal, also on rounded shapes.
        const Vec3 t = math::transform_direction(transform, tangent);
        vertex.tangent = math::normalize(t - vertex.normal * math::dot(t, vertex.normal));
        vertex.u = corner.u / tile + shift_u_;
        vertex.v = corner.v / tile + shift_v_;
        vertex.tint = tint;
        vertex.occlusion = occlusion;
        vertex.material = material;
        vertex.glow = glow_;
        vertex.bones[0] = vertex.bones[1] = static_cast<std::uint8_t>(bone);
        vertex.light_face = light_face;
        if (light_face >= 0) {
            const SolidBox& box = (*boxes_)[static_cast<std::size_t>(box_)];
            const int axis = light_face % 6 / 2;
            const int s = axis == 0 ? 2 : 0;
            const int t_axis = axis == 1 ? 2 : 1;
            const auto along = [&](int a) {
                return std::clamp(vertex.position[a] - box.center[a] + box.half[a], 0.0f, box.half[a] * 2);
            };
            vertex.light_s = along(s);
            vertex.light_t = along(t_axis);
        }
        data_.vertices.push_back(vertex);
    }
    for (std::uint32_t i = 2; i < corners.size(); ++i) {
        data_.indices.insert(data_.indices.end(), {first, first + i - 1, first + i});
    }
}

// A flat polygon. The texture lies on it as if projected along the nearest axis, so
// it runs on from one piece to the next.
void MeshBuilder::flat(std::span<const Vec3> corners, std::span<const Vec3> normals) {
    Vec3 facing;
    for (std::size_t i = 2; i < corners.size(); ++i) {
        facing += math::cross(corners[i - 1] - corners[0], corners[i] - corners[0]);
    }
    facing = math::normalize(facing);
    const int axis = main_axis(facing);
    const float side = facing[axis] < 0.0f ? -1.0f : 1.0f;
    Vec3 u_axis = axis == 0 ? Vec3{0, 0, -side} : axis == 1 ? Vec3{1, 0, 0} : Vec3{side, 0, 0};
    Vec3 v_axis = axis == 1 ? Vec3{0, 0, -side} : Vec3{0, 1, 0};
    if (grain_ >= 0 && grain_ != axis) {
        Vec3 along;
        along[grain_] = 1.0f;
        if (std::abs(math::dot(along, u_axis)) < 0.5f) {  // turn by 90 degrees
            const Vec3 old_u = u_axis;
            u_axis = v_axis;
            v_axis = old_u * -1.0f;
        }
    }
    std::array<Corner, 16> out{};
    const std::size_t count = std::min(corners.size(), out.size());
    for (std::size_t i = 0; i < count; ++i) {
        out[i] = {corners[i], normals.empty() ? facing : normals[i], math::dot(corners[i], u_axis),
                  math::dot(corners[i], v_axis)};
    }
    face({out.data(), count}, u_axis, facing);
}

void MeshBuilder::quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
    const Vec3 corners[] = {a, b, c, d};
    flat(corners, {});
}

void MeshBuilder::triangle(Vec3 a, Vec3 b, Vec3 c) {
    const Vec3 corners[] = {a, b, c};
    flat(corners, {});
}

void MeshBuilder::picture(Vec3 corner, Vec3 right, Vec3 up, float u0, float v0, float u1, float v1) {
    const Vec3 facing = math::normalize(math::cross(right, up));
    const Corner corners[] = {{corner, facing, u0, v0},
                              {corner + right, facing, u1, v0},
                              {corner + right + up, facing, u1, v1},
                              {corner + up, facing, u0, v1}};
    face(corners, right, facing);
}

void MeshBuilder::box(Vec3 center, Vec3 size, unsigned skip) {
    const Vec3 half = size * 0.5f;
    const float r = std::min({bevel, half.x * 0.45f, half.y * 0.45f, half.z * 0.45f});
    if (material == Material::wood) {
        grain_ = main_axis(size);
    }
    // The corner of `half` on the given sides, pulled back by r except along `axis`.
    const auto corner = [&](int axis, float sx, float sy, float sz) {
        Vec3 p{sx * (half.x - r), sy * (half.y - r), sz * (half.z - r)};
        const Vec3 sign{sx, sy, sz};
        p[axis] = sign[axis] * half[axis];
        return center + p;
    };
    const auto normal = [](int axis, float sign) {
        Vec3 n;
        n[axis] = sign;
        return n;
    };
    for (int axis = 0; axis < 3; ++axis) {
        const int b = (axis + 1) % 3;
        const int c = (axis + 2) % 3;
        for (const float side : {1.0f, -1.0f}) {
            if ((skip >> (axis * 2 + (side < 0 ? 1 : 0))) & 1u) {
                continue;
            }
            const auto at = [&](float sb, float sc) {
                Vec3 sign;
                sign[axis] = side;
                sign[b] = sb;
                sign[c] = sc;
                return corner(axis, sign.x, sign.y, sign.z);
            };
            if (side > 0) {
                quad(at(-1, -1), at(1, -1), at(1, 1), at(-1, 1));
            } else {
                quad(at(-1, -1), at(-1, 1), at(1, 1), at(1, -1));
            }
        }
    }
    if (r > 0.0005f) {
        // Strips along the edges, lit as if rounded, and a triangle on each corner.
        for (int axis = 0; axis < 3; ++axis) {
            const int b = (axis + 1) % 3;
            const int c = (axis + 2) % 3;
            for (const float sb : {1.0f, -1.0f}) {
                for (const float sc : {1.0f, -1.0f}) {
                    const auto at = [&](int face_axis, float sa) {
                        Vec3 sign;
                        sign[axis] = sa;
                        sign[b] = sb;
                        sign[c] = sc;
                        return corner(face_axis, sign.x, sign.y, sign.z);
                    };
                    std::array<Vec3, 4> p{at(b, -1), at(b, 1), at(c, 1), at(c, -1)};
                    std::array<Vec3, 4> n{normal(b, sb), normal(b, sb), normal(c, sc), normal(c, sc)};
                    if (sb * sc > 0) {
                        std::swap(p[1], p[3]);
                        std::swap(n[1], n[3]);
                    }
                    flat(p, n);
                }
            }
        }
        for (const float sx : {1.0f, -1.0f}) {
            for (const float sy : {1.0f, -1.0f}) {
                for (const float sz : {1.0f, -1.0f}) {
                    std::array<Vec3, 3> p{corner(0, sx, sy, sz), corner(1, sx, sy, sz), corner(2, sx, sy, sz)};
                    std::array<Vec3, 3> n{normal(0, sx), normal(1, sy), normal(2, sz)};
                    if (sx * sy * sz < 0) {
                        std::swap(p[1], p[2]);
                        std::swap(n[1], n[2]);
                    }
                    flat(p, n);
                }
            }
        }
    }
    grain_ = -1;
}

void MeshBuilder::cone(Vec3 from, Vec3 to, float radius_from, float radius_to, int sides, bool caps) {
    const Vec3 axis = to - from;
    const float length = math::length(axis);
    const Vec3 up = math::normalize(axis);
    const Vec3 x = perpendicular(up);
    const Vec3 y = math::cross(up, x);
    const float lean = (radius_from - radius_to) / std::max(length, 1e-4f);
    const float around = 2.0f * math::pi * std::max(radius_from, radius_to);
    const auto direction = [&](int i) {
        const float angle = 2.0f * math::pi * static_cast<float>(i % sides) / static_cast<float>(sides);
        return x * std::cos(angle) + y * std::sin(angle);
    };
    for (int i = 0; i < sides; ++i) {
        const Vec3 a = direction(i);
        const Vec3 b = direction(i + 1);
        const Vec3 na = math::normalize(a + up * lean);
        const Vec3 nb = math::normalize(b + up * lean);
        const float ua = around * static_cast<float>(i) / static_cast<float>(sides);
        const float ub = around * static_cast<float>(i + 1) / static_cast<float>(sides);
        const Corner corners[] = {{from + a * radius_from, na, ua, 0.0f},
                                  {from + b * radius_from, nb, ub, 0.0f},
                                  {to + b * radius_to, nb, ub, length},
                                  {to + a * radius_to, na, ua, length}};
        face(corners, b - a, math::normalize(a + b));
    }
    if (!caps) {
        return;
    }
    for (const bool end : {false, true}) {
        const float radius = end ? radius_to : radius_from;
        const Vec3 middle = end ? to : from;
        const Vec3 normal = end ? up : up * -1.0f;
        if (radius < 1e-4f) {
            continue;
        }
        for (int i = 0; i < sides; ++i) {
            const Vec3 a = direction(end ? i : i + 1) * radius;
            const Vec3 b = direction(end ? i + 1 : i) * radius;
            const Corner corners[] = {{middle, normal, 0.0f, 0.0f},
                                      {middle + a, normal, math::dot(a, x), math::dot(a, y)},
                                      {middle + b, normal, math::dot(b, x), math::dot(b, y)}};
            face(corners, x, normal);
        }
    }
}

void MeshBuilder::pipe(std::span<const Vec3> points, float radius, int sides) {
    if (points.size() < 2) {
        return;
    }
    // Replace every corner by a short curve.
    std::vector<Vec3> path{points[0]};
    for (std::size_t i = 1; i + 1 < points.size(); ++i) {
        const Vec3 before = math::normalize(points[i - 1] - points[i]);
        const Vec3 after = math::normalize(points[i + 1] - points[i]);
        const float room = 0.45f * std::min(math::length(points[i - 1] - points[i]),
                                            math::length(points[i + 1] - points[i]));
        const float bend = std::min(radius * 3.0f, room);
        const Vec3 a = points[i] + before * bend;
        const Vec3 b = points[i] + after * bend;
        constexpr int steps = 5;
        for (int s = 0; s <= steps; ++s) {
            const float t = static_cast<float>(s) / steps;
            path.push_back(math::lerp(math::lerp(a, points[i], t), math::lerp(points[i], b, t), t));
        }
    }
    path.push_back(points.back());

    Vec3 x = perpendicular(math::normalize(path[1] - path[0]));
    float along = 0.0f;
    std::vector<Vec3> ring_before;
    for (std::size_t i = 0; i < path.size(); ++i) {
        const Vec3 forward = math::normalize(i + 1 < path.size() ? path[i + 1] - path[i] : path[i] - path[i - 1]);
        const Vec3 back = math::normalize(i > 0 ? path[i] - path[i - 1] : forward);
        const Vec3 up = math::normalize(forward + back);
        x = math::normalize(x - up * math::dot(x, up));  // carried along without twisting
        const Vec3 y = math::cross(up, x);
        std::vector<Vec3> ring;
        for (int s = 0; s < sides; ++s) {
            const float angle = 2.0f * math::pi * static_cast<float>(s) / static_cast<float>(sides);
            ring.push_back(x * std::cos(angle) + y * std::sin(angle));
        }
        if (i > 0) {
            const float step = math::length(path[i] - path[i - 1]);
            const float around = 2.0f * math::pi * radius / static_cast<float>(sides);
            for (int s = 0; s < sides; ++s) {
                const auto a = static_cast<std::size_t>(s);
                const auto b = static_cast<std::size_t>((s + 1) % sides);
                const float ua = around * static_cast<float>(s);
                const Corner corners[] = {
                    {path[i - 1] + ring_before[a] * radius, ring_before[a], ua, along},
                    {path[i - 1] + ring_before[b] * radius, ring_before[b], ua + around, along},
                    {path[i] + ring[b] * radius, ring[b], ua + around, along + step},
                    {path[i] + ring[a] * radius, ring[a], ua, along + step}};
                face(corners, ring[b] - ring[a], math::normalize(ring[a] + ring[b]));
            }
            along += step;
        }
        ring_before = ring;
    }
}

void MeshBuilder::ball(Vec3 center, Vec3 radius, int sides) {
    const int rings = std::max(3, sides / 2);
    const auto at = [&](int ring, int side) {
        const float a = math::pi * static_cast<float>(ring) / static_cast<float>(rings);
        const float b = 2.0f * math::pi * static_cast<float>(side) / static_cast<float>(sides);
        const Vec3 d{std::sin(a) * std::cos(b), std::cos(a), -std::sin(a) * std::sin(b)};
        const Vec3 normal = math::normalize({d.x / radius.x, d.y / radius.y, d.z / radius.z});
        return Corner{center + math::multiply(d, radius), normal, b * radius.x, -a * radius.y};
    };
    for (int ring = 0; ring < rings; ++ring) {
        for (int side = 0; side < sides; ++side) {
            const Corner a = at(ring + 1, side);
            const Corner b = at(ring + 1, side + 1);
            const Corner c = at(ring, side + 1);
            const Corner d = at(ring, side);
            const Vec3 facing = math::normalize(a.normal + b.normal + c.normal + d.normal);
            const Vec3 tangent = math::normalize(math::cross({0, 1, 0}, facing));
            if (ring == 0) {
                const Corner corners[] = {a, b, d};
                face(corners, tangent, facing);
            } else if (ring == rings - 1) {
                const Corner corners[] = {a, c, d};
                face(corners, tangent, facing);
            } else {
                const Corner corners[] = {a, b, c, d};
                face(corners, tangent, facing);
            }
        }
    }
}

void MeshBuilder::turned(Vec3 base, std::span<const Vec3> profile, int sides) {
    float along = 0.0f;
    for (std::size_t i = 1; i < profile.size(); ++i) {
        const Vec3 from = profile[i - 1];
        const Vec3 to = profile[i];
        const float step = std::hypot(to.x - from.x, to.y - from.y);
        const Vec3 slope = math::normalize({to.y - from.y, from.x - to.x, 0});  // points outwards
        for (int s = 0; s < sides && step > 0.0f; ++s) {
            const auto at = [&](Vec3 p, int side, float v) {
                const float angle = 2.0f * math::pi * static_cast<float>(side) / static_cast<float>(sides);
                const Vec3 out{std::cos(angle), 0, -std::sin(angle)};
                return Corner{base + out * p.x + Vec3{0, p.y, 0}, out * slope.x + Vec3{0, slope.y, 0},
                              angle * std::max(from.x, to.x), v};
            };
            const Corner corners[] = {at(from, s, along), at(from, s + 1, along), at(to, s + 1, along + step),
                                      at(to, s, along + step)};
            const Vec3 facing = math::normalize(corners[0].normal + corners[1].normal);
            const float middle = 2.0f * math::pi * (static_cast<float>(s) + 0.5f) / static_cast<float>(sides);
            face(corners, {-std::sin(middle), 0, -std::cos(middle)}, facing);
        }
        along += step;
    }
}

std::vector<Vec3> MeshBuilder::corrugation(float width, float pitch, float depth) {
    const int waves = std::max(1, static_cast<int>(std::lround(width / pitch)));
    const float step = width / static_cast<float>(waves);
    std::vector<Vec3> out;
    for (int i = 0; i < waves; ++i) {
        // Out, back in, stay in, out again.
        for (const Vec3& p : {Vec3{0.0f, 1, 0}, {0.27f, 1, 0}, {0.5f, 0, 0}, {0.77f, 0, 0}}) {
            out.push_back({(static_cast<float>(i) + p.x) * step, p.y * depth, 0});
        }
    }
    out.push_back({width, depth, 0});
    return out;
}

void MeshBuilder::corrugated(Vec3 corner, Vec3 across, Vec3 up, float pitch, float depth) {
    const Vec3 x = math::normalize(across);
    const Vec3 out = math::normalize(math::cross(across, up));
    const float height = math::length(up);
    const std::vector<Vec3> line = corrugation(math::length(across), pitch, depth);
    const float open = occlusion;
    for (std::size_t i = 1; i < line.size(); ++i) {
        const Vec3 a = corner + x * line[i - 1].x + out * line[i - 1].y;
        const Vec3 b = corner + x * line[i].x + out * line[i].y;
        const Vec3 facing = math::normalize(math::cross(b - a, up));
        const float width = math::length(b - a);
        const float u = line[i - 1].x;
        const Corner corners[] = {
            {a, facing, u, 0.0f}, {b, facing, u + width, 0.0f}, {b + up, facing, u + width, height}, {a + up, facing, u, height}};
        occlusion = open * (line[i - 1].y + line[i].y < depth * 0.5f ? 0.72f : 1.0f);
        face(corners, b - a, facing);
    }
    occlusion = open;
}

void MeshBuilder::extruded(std::span<const Vec3> outline, float z0, float z1) {
    std::vector<Vec3> front;
    std::vector<Vec3> back;
    for (const Vec3 p : outline) {
        front.push_back({p.x, p.y, z1});
        back.insert(back.begin(), {p.x, p.y, z0});
    }
    flat(front, {});
    flat(back, {});
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const Vec3 a = outline[i];
        const Vec3 b = outline[(i + 1) % outline.size()];
        quad({a.x, a.y, z1}, {a.x, a.y, z0}, {b.x, b.y, z0}, {b.x, b.y, z1});
    }
}

}  // namespace render
