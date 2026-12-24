#pragma once

#include <span>

#include "math/vec3.hpp"

namespace render {

struct Vertex {
    math::Vec3 position;
    math::Vec3 normal;  // which way the surface faces, for lighting
};

// Triangles stored on the GPU.
class Mesh {
public:
    explicit Mesh(std::span<const Vertex> vertices);
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void draw() const;

private:
    unsigned int vertex_array_ = 0;
    unsigned int vertex_buffer_ = 0;
    int vertex_count_ = 0;
};

}  // namespace render
