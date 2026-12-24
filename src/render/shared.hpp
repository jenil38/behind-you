#pragma once

#include <map>
#include <memory>
#include <string>

#include "gl_objects.hpp"
#include "materials.hpp"
#include "render/shader.hpp"

namespace render {

// Which features a version of the surface shader has. Leaving out what a level does
// not need is what keeps it fast.
struct SurfaceKind {
    bool moving = false;
    bool cutout = false;
    bool print = false;
    bool sun = false;
    bool spots = false;
    bool wet = false;
    bool flooded = false;
    bool mirror = false;    // shows the mirror image in wet ground
    bool mirrored = false;  // draws the mirror image: cut off at the water
    friend auto operator<=>(const SurfaceKind&, const SurfaceKind&) = default;
};

// Textures and programs that every level uses.
class Shared {
public:
    explicit Shared(int material_size);

    const Shader& surface(const SurfaceKind& kind) const;
    // Depth only, for shadows and for finding out what is in front.
    const Shader& depth(bool moving) const { return moving ? depth_moving_ : depth_still_; }
    // Depth, and how far things moved across the picture since the last frame.
    const Shader& motion() const { return motion_; }

    // Draws one big triangle over the current target.
    void cover() const;

    Texture randoms;
    MaterialTextures materials;
    Texture stains;
    Texture cloud_noise;

private:
    mutable std::map<SurfaceKind, std::unique_ptr<Shader>> surfaces_;
    Shader depth_still_;
    Shader depth_moving_;
    Shader motion_;
    VertexArray nothing_;
};

}  // namespace render
