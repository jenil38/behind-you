#pragma once

#include <functional>
#include <span>
#include <vector>

#include "math/mat4.hpp"
#include "math/vec3.hpp"
#include "render/mesh_builder.hpp"

namespace render {

// Round shapes that melt into one another, for everything that was never made with a
// ruler: bodies, faces, cloth. Works with distances: every shape knows how far a point
// is from its surface, and the surface of the whole is where that distance is zero.
class Clay {
public:
    int bone = 0;         // the next shapes move with it
    float melt = 0.03f;   // metres over which they flow into the ones before
    bool carve = false;   // they are cut out instead

    void limb(math::Vec3 from, math::Vec3 to, float radius_from, float radius_to);
    void ball(math::Vec3 center, math::Vec3 radius, const math::Mat4& turn = math::identity());
    void block(math::Vec3 center, math::Vec3 half, float rounding, const math::Mat4& turn = math::identity());

    // Fine relief, in metres above the smooth surface.
    std::function<float(math::Vec3)> relief;
    // Colour that varies over the surface; multiplies the tint.
    std::function<Rgb(math::Vec3 position, math::Vec3 normal)> paint;

    float distance(math::Vec3 p) const;

    // Turns the surface into triangles about `cell` metres wide. Creases between this
    // and the shapes in `around` come out darker.
    MeshData mesh(float cell, Material material, Rgb tint, std::span<const Clay* const> around = {}) const;

private:
    enum class Kind { limb, ball, block };
    struct Shape {
        Kind kind;
        math::Vec3 a;  // one end, or the middle
        math::Vec3 b;  // the other end, or the size
        float ra = 0.0f;
        float rb = 0.0f;
        math::Mat4 back;  // from the world to the shape's own axes
        int bone = 0;
        float melt = 0.0f;
        bool carve = false;
    };
    static float distance_to(const Shape& shape, math::Vec3 p);

    std::vector<Shape> shapes_;
};

// Smooth random bumps from -1 to 1, about one per metre.
float bumps(math::Vec3 p);

}  // namespace render
