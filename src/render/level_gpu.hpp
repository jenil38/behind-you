#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "frame_data.hpp"
#include "gl_objects.hpp"
#include "gpu_mesh.hpp"
#include "light_atlas.hpp"
#include "render/world_renderer.hpp"
#include "shared.hpp"

namespace render {

// A level on the GPU, with the light in it worked out in advance.
class LevelGpu {
public:
    LevelGpu(const LevelLook& look, const Shared& shared, float light_texel);

    // Works on the lighting for about this long. True once all of it is done.
    bool prepare(double seconds);
    float progress() const;

    // Binds everything the shaders need to light something in this level.
    void bind_lighting() const;
    // Fills in the parts of the frame data that belong to the level.
    void describe(FrameData& frame) const;
    SurfaceKind surface_kind() const;

    LevelLook look;  // without the meshes
    LightAtlas atlas;
    GpuMesh mesh;
    GpuMesh prints;
    GpuMesh hull;  // just the boxes, which is enough for soft-edged shadows
    Bounds bounds;

    Texture sky;
    Texture picture;
    Texture surroundings;  // what shiny things reflect, blurrier in smaller levels

private:
    // Something that can be done a few rows at a time.
    struct Work {
        int rows;
        std::function<void(int first, int count)> run;
        float weight;
        int granularity = 8;
        int done = 0;
    };
    void add(int rows, float weight, std::function<void(int, int)> run, int granularity = 8);
    void plan_sky();
    void plan_light();
    void plan_surroundings();

    const Shared& shared_;
    std::array<int, 3> cells_{};
    math::Vec3 cell_size_;
    Texture steady_;
    Texture failing_;
    std::array<Texture, 4> air_;  // steady, where from, failing, where from
    float average_light_ = 1.0f;
    std::vector<Work> works_;
    std::size_t current_ = 0;
    double rows_per_second_ = 0.0;
};

}  // namespace render
