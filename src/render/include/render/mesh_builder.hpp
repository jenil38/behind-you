#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "math/mat4.hpp"
#include "math/vec3.hpp"
#include "render/material.hpp"

namespace render {

// Linear light or colour, not the sRGB values of an image file.
struct Rgb {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    friend Rgb operator*(Rgb c, float s) { return {c.r * s, c.g * s, c.b * s}; }
    friend Rgb operator+(Rgb a, Rgb b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
    friend bool operator==(const Rgb&, const Rgb&) = default;
};
// From the 0xRRGGBB notation of paint programs.
Rgb rgb(std::uint32_t hex);

// A plain box as light sees it. Baked lighting is stored on its six faces, and the
// detailed shapes built around the box take their light from there.
struct SolidBox {
    math::Vec3 center;
    math::Vec3 half;
    Rgb albedo;
    bool see_through = false;  // e.g. a wire fence
};

struct Vertex {
    math::Vec3 position;
    math::Vec3 normal;
    math::Vec3 tangent;  // the way u runs
    float u = 0.0f;      // in repeats of the material
    float v = 0.0f;
    Rgb tint;
    float occlusion = 1.0f;  // 0 deep in a corner, 1 in the open
    Material material = Material::concrete;
    std::uint8_t glow = 0;  // see glowing()
    std::uint8_t bones[2] = {0, 0};
    float weight = 0.0f;  // of the second bone
    int light_face = -1;  // box * 6 + face, or -1 to be lit like a moving object
    float light_s = 0.0f;  // metres across that face
    float light_t = 0.0f;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    void append(const MeshData& other, const math::Mat4& transform);
};

// Builds meshes out of simple shapes. Set the public members, then add shapes; each
// shape takes the settings of that moment. Sizes are in metres, and textures keep
// their real size whatever the shape.
class MeshBuilder {
public:
    Material material = Material::concrete;
    Rgb tint;
    float occlusion = 1.0f;
    float bevel = 0.008f;  // rounding of box edges; real edges are never razor-sharp
    int bone = 0;

    // Shapes shine by themselves, with a brightness like that of a Lamp.
    void glowing(float brightness, bool failing = false);

    // The boxes that light static shapes. Without them shapes count as moving.
    void light_from(const std::vector<SolidBox>* boxes) { boxes_ = boxes; }
    // Shapes from now on belong to this box, or to one face of it: 0 to 5 for
    // +x, -x, +y, -y, +z, -z.
    void attach(int box, int face = -1) {
        box_ = box;
        face_ = face;
    }
    void detach() { box_ = -1; }

    // Shapes are placed by this transform.
    math::Mat4 transform = math::identity();

    // Shifts the texture, so that equal parts do not look like copies.
    void shift_texture();
    void align_texture() { shift_u_ = shift_v_ = 0.0f; }

    // Corners counter-clockwise as seen from the front.
    void quad(math::Vec3 a, math::Vec3 b, math::Vec3 c, math::Vec3 d);
    void triangle(math::Vec3 a, math::Vec3 b, math::Vec3 c);
    // Part of a picture on a flat rectangle: `corner` is its lower left.
    void picture(math::Vec3 corner, math::Vec3 right, math::Vec3 up, float u0, float v0, float u1, float v1);
    // `skip` leaves out hidden faces: one bit per face, in the order above.
    void box(math::Vec3 center, math::Vec3 size, unsigned skip = 0);
    // By base centre, which is how things stand on the ground.
    void block(math::Vec3 base, math::Vec3 size) {
        box(base + math::Vec3{0, size.y / 2, 0}, size);
    }
    void cylinder(math::Vec3 from, math::Vec3 to, float radius, int sides = 16, bool caps = true) {
        cone(from, to, radius, radius, sides, caps);
    }
    void cone(math::Vec3 from, math::Vec3 to, float radius_from, float radius_to, int sides = 16,
              bool caps = true);
    // A bent pipe through the points, with rounded corners.
    void pipe(std::span<const math::Vec3> points, float radius, int sides = 10);
    void ball(math::Vec3 center, math::Vec3 radius, int sides = 16);
    // A profile of (radius, height) pairs turned round the y axis.
    void turned(math::Vec3 base, std::span<const math::Vec3> profile, int sides = 24);
    // The wavy steel sheet of containers and garage doors. Starts at `corner`; waves
    // follow each other along `across` and point towards cross(across, up).
    void corrugated(math::Vec3 corner, math::Vec3 across, math::Vec3 up, float pitch, float depth);
    // The outline of such a sheet: distance along it (x) and how far it stands out (y).
    static std::vector<math::Vec3> corrugation(float width, float pitch, float depth);
    // Outlines in the x-y plane pushed out along z from `z0` to `z1`. Convex, and
    // counter-clockwise as seen from +z.
    void extruded(std::span<const math::Vec3> outline, float z0, float z1);
    // A finished mesh in the current material settings' place.
    void add(const MeshData& mesh) { data_.append(mesh, transform); }

    const MeshData& data() const { return data_; }
    MeshData take() { return std::move(data_); }

private:
    struct Corner {
        math::Vec3 position;
        math::Vec3 normal;
        float u, v;
    };
    void face(std::span<const Corner> corners, math::Vec3 tangent, math::Vec3 facing);
    void flat(std::span<const math::Vec3> corners, std::span<const math::Vec3> normals);

    MeshData data_;
    const std::vector<SolidBox>* boxes_ = nullptr;
    int box_ = -1;
    int face_ = -1;
    std::uint8_t glow_ = 0;
    float shift_u_ = 0.0f;
    float shift_v_ = 0.0f;
    int grain_ = -1;  // axis that wood grain follows, or -1
    std::uint32_t shifts_ = 0;
};

}  // namespace render
