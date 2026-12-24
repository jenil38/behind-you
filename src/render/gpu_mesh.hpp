#pragma once

#include <vector>

#include "gl_objects.hpp"
#include "math/mat4.hpp"
#include "render/mesh_builder.hpp"

namespace render {

struct LightAtlas;

struct Bounds {
    math::Vec3 low{1e9f, 1e9f, 1e9f};
    math::Vec3 high{-1e9f, -1e9f, -1e9f};
    void include(math::Vec3 p);
};

// A mesh in GPU memory, cut into chunks so that whatever is out of sight is skipped.
class GpuMesh {
public:
    // `atlas` places the surfaces that have baked light; null for moving things.
    GpuMesh(const MeshData& data, const std::vector<SolidBox>* boxes, const LightAtlas* atlas,
            float chunk_size = 0.0f);

    enum class Part { solid, cutout };  // cutouts, like wire mesh, are full of holes
    // Draws what is in view of `clip`, or everything if it is null.
    void draw(Part part, const math::Mat4* clip) const;

private:
    struct Chunk {
        Bounds bounds;
        Part part;
        GLsizei count;
        std::size_t first;
    };
    Buffer places_;
    Buffer looks_;
    Buffer indices_;
    VertexArray array_;
    std::vector<Chunk> chunks_;
};

}  // namespace render
