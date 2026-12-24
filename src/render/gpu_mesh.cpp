#include "gpu_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <tuple>

#include "light_atlas.hpp"

namespace render {
namespace {

using math::Vec3;

// What every pass needs is kept apart from what only the final colours need, so
// that shadow passes read as little memory as possible.
struct Place {
    Vec3 position;
    std::uint8_t bones[4];  // two bones, weight of the second, unused
};
struct Look {
    std::uint32_t normal;
    std::uint32_t tangent;
    float u, v;
    std::uint8_t tint[4];  // square roots, to keep dark colours apart; occlusion
    std::uint8_t kind[4];  // material, glow, lit by a map, unused
    std::uint16_t light[2];
};

std::uint32_t pack_direction(Vec3 v) {
    std::uint32_t out = 0;
    for (int axis = 0; axis < 3; ++axis) {
        const auto value = static_cast<std::int32_t>(std::lround(std::clamp(v[axis], -1.0f, 1.0f) * 511.0f));
        out |= (static_cast<std::uint32_t>(value) & 1023u) << (10 * axis);
    }
    return out;
}

std::uint8_t to_byte(float x) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(x, 0.0f, 1.0f) * 255.0f));
}

bool in_view(const Bounds& bounds, const math::Mat4& clip) {
    // Outside if all eight corners are beyond the same side of the picture.
    std::array<int, 6> outside{};
    for (int i = 0; i < 8; ++i) {
        const Vec3 p{i & 1 ? bounds.high.x : bounds.low.x, i & 2 ? bounds.high.y : bounds.low.y,
                     i & 4 ? bounds.high.z : bounds.low.z};
        std::array<float, 4> c{};
        for (int row = 0; row < 4; ++row) {
            c[static_cast<std::size_t>(row)] =
                clip.at(row, 0) * p.x + clip.at(row, 1) * p.y + clip.at(row, 2) * p.z + clip.at(row, 3);
        }
        for (std::size_t axis = 0; axis < 3; ++axis) {
            outside[axis * 2] += c[axis] < -c[3];
            outside[axis * 2 + 1] += c[axis] > c[3];
        }
    }
    return std::none_of(outside.begin(), outside.end(), [](int n) { return n == 8; });
}

}  // namespace

void Bounds::include(Vec3 p) {
    low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
    high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
}

GpuMesh::GpuMesh(const MeshData& data, const std::vector<SolidBox>* boxes, const LightAtlas* atlas,
                 float chunk_size) {
    std::vector<Place> places;
    std::vector<Look> looks;
    places.reserve(data.vertices.size());
    looks.reserve(data.vertices.size());
    for (const Vertex& vertex : data.vertices) {
        places.push_back({vertex.position, {vertex.bones[0], vertex.bones[1], to_byte(vertex.weight), 0}});
        Look look{};
        look.normal = pack_direction(vertex.normal);
        look.tangent = pack_direction(vertex.tangent);
        look.u = vertex.u;
        look.v = vertex.v;
        look.tint[0] = to_byte(std::sqrt(vertex.tint.r));
        look.tint[1] = to_byte(std::sqrt(vertex.tint.g));
        look.tint[2] = to_byte(std::sqrt(vertex.tint.b));
        look.tint[3] = to_byte(vertex.occlusion);
        look.kind[0] = static_cast<std::uint8_t>(vertex.material);
        look.kind[1] = vertex.glow;
        if (atlas && boxes && vertex.light_face >= 0) {
            const auto face = static_cast<std::size_t>(vertex.light_face);
            const auto [x, y] = atlas->place((*boxes)[face / 6], vertex.light_face, vertex.light_s, vertex.light_t);
            look.kind[2] = 1;
            look.light[0] = static_cast<std::uint16_t>(std::lround(x * 65535.0f));
            look.light[1] = static_cast<std::uint16_t>(std::lround(y * 65535.0f));
        }
        looks.push_back(look);
    }

    // Group the triangles by where they are.
    using Key = std::tuple<int, int, int>;
    std::map<Key, std::vector<std::uint32_t>> groups;
    for (std::size_t i = 0; i + 2 < data.indices.size(); i += 3) {
        const Vertex& a = data.vertices[data.indices[i]];
        const Vec3 middle = (a.position + data.vertices[data.indices[i + 1]].position +
                             data.vertices[data.indices[i + 2]].position) * (1.0f / 3.0f);
        Key key{a.material == Material::wire ? 1 : 0, 0, 0};
        if (chunk_size > 0.0f) {
            std::get<1>(key) = static_cast<int>(std::floor(middle.x / chunk_size));
            std::get<2>(key) = static_cast<int>(std::floor(middle.z / chunk_size));
        }
        auto& group = groups[key];
        group.insert(group.end(), {data.indices[i], data.indices[i + 1], data.indices[i + 2]});
    }
    std::vector<std::uint32_t> indices;
    indices.reserve(data.indices.size());
    for (const auto& [key, group] : groups) {
        Chunk chunk{{}, std::get<0>(key) == 1 ? Part::cutout : Part::solid,
                    static_cast<GLsizei>(group.size()), indices.size() * sizeof(std::uint32_t)};
        for (const std::uint32_t index : group) {
            chunk.bounds.include(data.vertices[index].position);
            indices.push_back(index);
        }
        chunks_.push_back(chunk);
    }

    glBindVertexArray(array_);
    glBindBuffer(GL_ARRAY_BUFFER, places_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(places.size() * sizeof(Place)), places.data(),
                 GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Place), nullptr);
    glVertexAttribIPointer(1, 4, GL_UNSIGNED_BYTE, sizeof(Place),
                           reinterpret_cast<const void*>(offsetof(Place, bones)));
    glBindBuffer(GL_ARRAY_BUFFER, looks_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(looks.size() * sizeof(Look)), looks.data(),
                 GL_STATIC_DRAW);
    const auto at = [](std::size_t offset) { return reinterpret_cast<const void*>(offset); };
    glVertexAttribPointer(2, 4, GL_INT_2_10_10_10_REV, GL_TRUE, sizeof(Look), at(offsetof(Look, normal)));
    glVertexAttribPointer(3, 4, GL_INT_2_10_10_10_REV, GL_TRUE, sizeof(Look), at(offsetof(Look, tangent)));
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, sizeof(Look), at(offsetof(Look, u)));
    glVertexAttribPointer(5, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Look), at(offsetof(Look, tint)));
    glVertexAttribIPointer(6, 4, GL_UNSIGNED_BYTE, sizeof(Look), at(offsetof(Look, kind)));
    glVertexAttribPointer(7, 2, GL_UNSIGNED_SHORT, GL_TRUE, sizeof(Look), at(offsetof(Look, light)));
    for (GLuint i = 0; i < 8; ++i) {
        glEnableVertexAttribArray(i);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint32_t)),
                 indices.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
}

void GpuMesh::draw(Part part, const math::Mat4* clip) const {
    std::vector<GLsizei> counts;
    std::vector<const void*> starts;
    for (const Chunk& chunk : chunks_) {
        if (chunk.part != part || (clip && !in_view(chunk.bounds, *clip))) {
            continue;
        }
        const bool follows = !counts.empty() &&
                             reinterpret_cast<std::size_t>(starts.back()) +
                                     static_cast<std::size_t>(counts.back()) * sizeof(std::uint32_t) ==
                                 chunk.first;
        if (follows) {
            counts.back() += chunk.count;
        } else {
            counts.push_back(chunk.count);
            starts.push_back(reinterpret_cast<const void*>(chunk.first));
        }
    }
    if (!counts.empty()) {
        glBindVertexArray(array_);
        glMultiDrawElements(GL_TRIANGLES, counts.data(), GL_UNSIGNED_INT, starts.data(),
                            static_cast<GLsizei>(counts.size()));
    }
}

}  // namespace render
