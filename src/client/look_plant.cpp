// Level 3: the yard of a power plant, at night, in a thunderstorm.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "kit.hpp"
#include "looks.hpp"

namespace client {
namespace {

using sim::Prop;

const Rgb grey_paint = rgb(0x6f7673);
const Rgb dark_steel = rgb(0x2c3133);
const Rgb sodium{1.0f, 0.70f, 0.38f};
const Rgb halide{0.86f, 0.95f, 1.0f};

// Yellow and black bars, for everything one should not walk into.
Patch hazard(Kit& kit) {
    return kit.drawing("hazard edge", 420, 42, [](render::Painter& sheet, int x, int y) {
        sheet.rectangle(x, y, 420, 42, {0xc9981f, 1.0f});
        sheet.stripes(x, y, 420, 42, 21, {0x141210, 1.0f});
    });
}

Patch warning_plate(Kit& kit, const char* line) {
    return kit.drawing(std::string("warning ") + line, 300, 300, [&](render::Painter& s, int x, int y) {
        const auto fx = static_cast<float>(x);
        const auto fy = static_cast<float>(y);
        s.rectangle(x, y, 300, 300, {0xd0a022, 1.0f});
        s.frame(x + 6, y + 6, 288, 288, 5, {0x141210, 1.0f});
        s.triangle(fx + 150, fy + 22, fx + 256, fy + 198, fx + 44, fy + 198, {0x141210, 1.0f});
        s.triangle(fx + 150, fy + 52, fx + 230, fy + 184, fx + 70, fy + 184, {0xd0a022, 1.0f});
        s.triangle(fx + 162, fy + 78, fx + 130, fy + 138, fx + 158, fy + 138, {0x141210, 1.0f});
        s.triangle(fx + 148, fy + 126, fx + 176, fy + 126, fx + 142, fy + 178, {0x141210, 1.0f});
        const int width = render::Painter::text_width(64, line);
        s.text(x + (300 - width) / 2, y + 216, 64, line, {0x141210, 1.0f});
    });
}

// ---- Walls ----

// The inside of the outer wall: concrete panels between columns, wire on top.
void outer_wall(Kit& kit, int box, Vec3 inward) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const bool along_x = std::abs(inward.z) > 0.5f;
    constexpr float half = 26.0f;
    const float height = solid.half.y * 2;
    const Vec3 middle = solid.center - Vec3{0, solid.half.y, 0} + math::multiply(inward, solid.half);
    b.transform = math::translation(middle) * math::rotation_y(std::atan2(inward.x, inward.z));
    b.attach(box, along_x ? (inward.z > 0 ? 4 : 5) : (inward.x > 0 ? 0 : 1));
    constexpr int panels = 13;
    constexpr float step = half * 2 / panels;
    for (int i = 0; i < panels; ++i) {
        const float x = -half + step * (static_cast<float>(i) + 0.5f);
        for (int row = 0; row < 4; ++row) {
            const float low = 1.5f * static_cast<float>(row);
            kit.use(Material::concrete, Rgb{0.74f, 0.75f, 0.74f} * kit.between(0.82f, 1.04f));
            b.bevel = 0.02f;
            b.box({x, low + 0.75f, -0.03f}, {step - 0.30f, 1.485f, 0.08f});
        }
        kit.use(Material::concrete, {0.60f, 0.61f, 0.61f});
        b.box({x - step / 2, height / 2, 0.03f}, {0.34f, height, 0.20f});
        b.bevel = 0.006f;
    }
    kit.use(Material::concrete, {0.56f, 0.57f, 0.57f});
    b.box({half, height / 2, 0.03f}, {0.34f, height, 0.20f});
    b.box({0, height + 0.05f, -0.1f}, {half * 2, 0.14f, 0.5f});
    b.detach();
    for (int i = 0; i <= panels; ++i) {
        const float x = -half + step * static_cast<float>(i);
        kit.use(Material::steel, {0.4f, 0.4f, 0.4f});
        b.cylinder({x, height, -0.1f}, {x, height + 0.55f, 0.18f}, 0.022f, 8);
    }
    kit.use(Material::steel, {0.42f, 0.40f, 0.38f});
    for (int line = 0; line < 4; ++line) {
        const float t = 0.25f + 0.24f * static_cast<float>(line);
        const Vec3 up{0, height + 0.55f * t, -0.1f + 0.28f * t};
        for (int i = 0; i < panels; ++i) {
            const Vec3 a = up + Vec3{-half + step * static_cast<float>(i), 0, 0};
            const Vec3 c = a + Vec3{step, 0, 0};
            kit.cable(a, c, 0.02f, 0.004f);
            for (int k = 1; k < 12; ++k) {
                const Vec3 p = math::lerp(a, c, static_cast<float>(k) / 12) - Vec3{0, 0.016f, 0};
                const float turn = kit.between(0, 6.28f);
                const Vec3 d{0.010f, std::cos(turn) * 0.026f, std::sin(turn) * 0.026f};
                b.cylinder(p - d, p + d, 0.0025f, 3, false);
            }
        }
    }
    b.transform = math::identity();
}

// Blockwork walls of the corner bays and between the transformers.
void inner_wall(Kit& kit, int box, bool fire_wall) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const Vec3 h = solid.half;
    b.attach(box);
    b.bevel = 0.012f;
    if (fire_wall) {
        kit.use(Material::concrete, {0.66f, 0.67f, 0.66f});
        for (int i = 0; i < 3; ++i) {  // cast in three lifts
            const float y = solid.center.y - h.y + h.y * 2 * (static_cast<float>(i) + 0.5f) / 3;
            b.shift_texture();
            b.box({solid.center.x, y, solid.center.z}, {h.x * 2 - 0.02f, h.y * 2 / 3 - 0.012f, h.z * 2 - 0.02f});
        }
    } else {
        for (int side = 0; side < 4; ++side) {
            kit.use(Material::concrete, {0.34f, 0.40f, 0.38f});
            b.align_texture();
            kit.side_of(box, side, 0.0f, 1.3f);
            kit.use(Material::concrete, {0.12f, 0.14f, 0.13f});
            kit.side_of(box, side, 1.3f, 1.36f);
            kit.use(Material::concrete, {0.70f, 0.70f, 0.66f});
            kit.side_of(box, side, 1.36f, 9.0f);
        }
    }
    b.bevel = 0.006f;
    kit.use(Material::steel, {0.45f, 0.45f, 0.44f});
    b.box({solid.center.x, solid.center.y + h.y + 0.02f, solid.center.z}, {h.x * 2 + 0.08f, 0.05f, h.z * 2 + 0.08f});
    for (const float sx : {-1.0f, 1.0f}) {
        for (const float sz : {-1.0f, 1.0f}) {  // steel on the corners
            const Vec3 corner{solid.center.x + sx * h.x, solid.center.y, solid.center.z + sz * h.z};
            kit.use(Material::painted_metal, rgb(0xb58a1c));
            b.box({corner.x - sx * 0.035f, 1.0f, corner.z + sz * 0.003f}, {0.08f, 2.0f, 0.010f});
            b.box({corner.x + sx * 0.003f, 1.0f, corner.z - sz * 0.035f}, {0.010f, 2.0f, 0.08f});
        }
    }
    b.detach();
}

// ---- Machines ----

// A stack of porcelain discs that keeps a live line away from the steel below.
void insulator(Kit& kit, Vec3 base, float height, float radius, Vec3 up = {0, 1, 0}) {
    auto& b = kit.build;
    const Vec3 x = math::normalize(up);
    kit.use(Material::steel, {0.5f, 0.5f, 0.5f});
    b.cylinder(base, base + x * 0.08f, radius * 1.15f, 14);
    const int discs = std::max(3, static_cast<int>(height / 0.11f));
    for (int i = 0; i < discs; ++i) {
        const float y = 0.08f + (height - 0.16f) * (static_cast<float>(i) + 0.5f) / static_cast<float>(discs);
        const float r = radius * (1.0f - 0.25f * static_cast<float>(i) / static_cast<float>(discs));
        kit.use(Material::glass, rgb(0x5a2a18));
        b.cone(base + x * (y - 0.030f), base + x * (y + 0.012f), r, r * 0.55f, 16);
        b.cylinder(base + x * (y - 0.05f), base + x * (y + 0.05f), radius * 0.48f, 10, false);
    }
    kit.use(Material::steel, {0.7f, 0.7f, 0.7f});
    b.cylinder(base + x * (height - 0.08f), base + x * (height + 0.06f), radius * 0.4f, 10);
}

void transformer(Kit& kit, int box) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const float out = solid.center.x < 0 ? -1.0f : 1.0f;
    const Vec3 at = solid.center - Vec3{0, solid.half.y, 0};
    b.attach(box);
    b.transform = math::translation(at) * math::rotation_y(out < 0 ? math::pi : 0.0f);
    const Rgb paint = grey_paint * 0.9f;
    kit.use(Material::concrete, {0.7f, 0.7f, 0.68f});
    b.box({0, 0.12f, 0}, {4.6f, 0.24f, 3.0f});
    kit.use(Material::painted_metal, paint);
    b.bevel = 0.03f;
    b.box({0, 1.40f, 0}, {3.3f, 2.20f, 1.46f});
    b.bevel = 0.008f;
    b.box({0, 2.53f, 0}, {3.44f, 0.08f, 1.60f});
    b.box({0, 0.34f, 0}, {3.44f, 0.10f, 1.60f});
    for (int i = 0; i < 6; ++i) {  // stiffeners
        const float x = -1.45f + 0.58f * static_cast<float>(i);
        for (const float s : {-1.0f, 1.0f}) {
            b.box({x, 1.42f, s * 0.76f}, {0.07f, 2.10f, 0.08f});
        }
    }
    kit.use(Material::steel, {0.55f, 0.55f, 0.54f});
    for (int i = 0; i < 18; ++i) {
        for (const float s : {-1.0f, 1.0f}) {
            kit.bolt({-1.62f + 0.19f * static_cast<float>(i), 2.57f, s * 0.75f}, {0, 1, 0}, 0.022f);
        }
    }
    // Radiators: rows of thin hollow plates on both long sides and at the ends.
    kit.use(Material::painted_metal, paint * 1.08f);
    for (const float s : {-1.0f, 1.0f}) {
        for (int i = 0; i < 26; ++i) {
            const float x = -1.62f + 0.13f * static_cast<float>(i);
            b.box({x, 1.32f, s * 1.18f}, {0.028f, 1.70f, 0.60f});
        }
        b.cylinder({-1.70f, 2.10f, s * 1.0f}, {1.70f, 2.10f, s * 1.0f}, 0.07f, 12);
        b.cylinder({-1.70f, 0.55f, s * 1.0f}, {1.70f, 0.55f, s * 1.0f}, 0.07f, 12);
        for (int i = 0; i < 9; ++i) {
            b.box({s * 1.98f, 1.32f, -0.60f + 0.15f * static_cast<float>(i)}, {0.60f, 1.70f, 0.028f});
        }
    }
    // The oil tank on top, with its gauge.
    b.cylinder({-1.5f, 2.98f, -0.45f}, {1.0f, 2.98f, -0.45f}, 0.27f, 24);
    for (const float x : {-1.1f, 0.6f}) {
        b.box({x, 2.68f, -0.45f}, {0.10f, 0.32f, 0.40f});
    }
    kit.gauge({1.01f, 2.98f, -0.45f}, {1, 0, 0}, 0.11f, 0.7f);
    kit.use(Material::painted_metal, paint);
    const Vec3 neck[] = {{0.9f, 2.75f, -0.45f}, {1.35f, 2.75f, -0.45f}, {1.35f, 2.55f, -0.45f}};
    b.pipe(neck, 0.05f, 10);
    kit.cabinet({1.70f, 0.75f, 0.0f}, {1, 0, 0}, {0.80f, 1.10f, 0.36f}, paint * 0.8f);
    b.detach();
    for (const float x : {-1.05f, 0.0f, 1.05f}) {
        insulator(kit, {x, 2.57f, 0.38f}, 1.45f, 0.15f, {0.10f * x, 1, 0.12f});
    }
    b.transform = math::identity();
    const int number = (solid.center.x > 0) * 2 + (solid.center.z > 0) + 1;
    const Patch name = kit.words("T" + std::to_string(number), 0xe2ded0, 190, render::Painter::Face::stencil);
    const Patch plate = warning_plate(kit, "110 kV");
    // Towards the middle of the yard, on the fire wall between them.
    const float wall_x = out * 7.4f;
    kit.stick(name, {wall_x - out * 0.248f, 3.45f, solid.center.z}, {0, 0, out}, {0, 1, 0}, 0.8f, 0.55f);
    kit.plate(plate, {wall_x - out * 0.250f, 2.0f, solid.center.z - 1.6f}, {0, 0, out}, {0, 1, 0}, 0.5f, 0.35f);
}

// A gas turbine in its housing: intake on the roof, chimney, doors and stairs.
void turbine(Kit& kit, int box) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const float out = solid.center.x < 0 ? -1.0f : 1.0f;  // away from the middle of the yard
    b.attach(box);
    b.transform = math::translation(solid.center - Vec3{0, solid.half.y, 0}) * math::rotation_y(out < 0 ? math::pi : 0.0f);
    const Rgb paint = rgb(0x5e7c78);
    const Vec3 size = solid.half * 2.0f;
    kit.use(Material::concrete, {0.62f, 0.62f, 0.60f});
    b.box({0, 0.15f, 0}, {size.x, 0.30f, size.z});
    kit.use(Material::painted_metal, dark_steel);
    b.box({0, 0.38f, 0}, {size.x - 0.06f, 0.18f, size.z - 0.06f});
    b.box({0, 2.94f, 0}, {size.x, 0.12f, size.z});
    // Panels between posts. Every face looks a little different.
    const auto wall = [&](Vec3 origin, Vec3 right, float width, int pieces) {
        const Vec3 facing = math::cross(right, {0, 1, 0});
        const float step = width / static_cast<float>(pieces);
        const math::Mat4 before = b.transform;
        b.transform = before * math::from_axes(right, {0, 1, 0}, facing, origin);
        for (int i = 0; i < pieces; ++i) {
            const float x = -width / 2 + step * (static_cast<float>(i) + 0.5f);
            kit.use(Material::painted_metal, dark_steel * 1.3f);
            b.box({x - step / 2, 1.68f, -0.03f}, {0.12f, 2.44f, 0.12f});
            kit.use(Material::painted_metal, paint * kit.between(0.88f, 1.06f));
            switch (i % 4) {
                case 0:  // a door with a window
                    b.box({x, 1.68f, -0.06f}, {step - 0.12f, 2.44f, 0.05f});
                    b.box({x, 1.52f, -0.03f}, {1.0f, 2.06f, 0.05f});
                    kit.use(Material::glass, {});
                    b.box({x, 2.10f, -0.002f}, {0.42f, 0.42f, 0.02f});
                    kit.use(Material::steel, {0.6f, 0.6f, 0.6f});
                    b.box({x + 0.38f, 1.45f, 0.02f}, {0.05f, 0.18f, 0.05f});
                    break;
                case 1:  // louvres
                    b.box({x, 1.68f, -0.10f}, {step - 0.12f, 2.44f, 0.05f});
                    kit.louvres({x, 1.72f, -0.06f}, {1, 0, 0}, {0, 1, 0}, step - 0.26f, 2.10f, 18);
                    break;
                case 2:  // ribbed sheet
                    b.corrugated({x - step / 2 + 0.06f, 0.47f, -0.09f}, {step - 0.12f, 0, 0}, {0, 2.42f, 0}, 0.24f, 0.05f);
                    break;
                default:  // a plain hatch, bolted on
                    b.box({x, 1.68f, -0.06f}, {step - 0.12f, 2.44f, 0.05f});
                    b.box({x, 1.40f, -0.035f}, {step - 0.55f, 1.30f, 0.04f});
                    kit.use(Material::steel, {0.55f, 0.55f, 0.55f});
                    for (const float sx : {-1.0f, 1.0f}) {
                        for (int k = 0; k < 4; ++k) {
                            kit.bolt({x + sx * (step / 2 - 0.34f), 0.85f + 0.37f * static_cast<float>(k), -0.015f}, {0, 0, 1}, 0.018f);
                        }
                    }
                    break;
            }
        }
        kit.use(Material::painted_metal, dark_steel * 1.3f);
        b.box({width / 2, 1.68f, -0.03f}, {0.12f, 2.44f, 0.12f});
        b.transform = before;
    };
    wall({size.x / 2, 0, 0}, {0, 0, -1}, size.z - 0.12f, 6);
    wall({-size.x / 2, 0, 0}, {0, 0, 1}, size.z - 0.12f, 6);
    wall({0, 0, size.z / 2}, {1, 0, 0}, size.x - 0.12f, 2);
    wall({0, 0, -size.z / 2}, {-1, 0, 0}, size.x - 0.12f, 2);
    b.detach();

    // On the roof: filter house, silencer, chimney, railing.
    kit.use(Material::painted_metal, grey_paint);
    b.box({0.2f, 3.55f, -3.9f}, {3.2f, 1.1f, 3.6f});
    b.box({0.2f, 5.0f, -3.9f}, {3.8f, 1.9f, 4.2f});
    for (const float side : {-1.0f, 1.0f}) {
        for (int i = 0; i < 4; ++i) {  // hoods over the intake
            const float y = 4.25f + 0.44f * static_cast<float>(i);
            kit.use(Material::painted_metal, grey_paint * 0.9f);
            const float x = 0.2f + side * 1.9f;
            b.quad({x, y + 0.34f, side > 0 ? -1.85f : -5.95f}, {x + side * 0.45f, y, side > 0 ? -1.85f : -5.95f},
                   {x + side * 0.45f, y, side > 0 ? -5.95f : -1.85f}, {x, y + 0.34f, side > 0 ? -5.95f : -1.85f});
            b.quad({x, y + 0.33f, side > 0 ? -5.95f : -1.85f}, {x + side * 0.45f, y - 0.01f, side > 0 ? -5.95f : -1.85f},
                   {x + side * 0.45f, y - 0.01f, side > 0 ? -1.85f : -5.95f}, {x, y + 0.33f, side > 0 ? -1.85f : -5.95f});
        }
    }
    const Vec3 duct[] = {{0.2f, 3.0f, 0.4f}, {0.2f, 4.0f, 0.4f}, {0.2f, 4.0f, 3.0f}};
    kit.use(Material::steel, {0.42f, 0.42f, 0.42f});
    b.pipe(duct, 0.55f, 20);
    b.cylinder({0.2f, 3.0f, 3.9f}, {0.2f, 11.5f, 3.9f}, 0.95f, 32);
    for (int i = 0; i < 7; ++i) {
        const float y = 3.4f + 1.25f * static_cast<float>(i);
        b.cylinder({0.2f, y, 3.9f}, {0.2f, y + 0.09f, 3.9f}, 1.01f, 32);
    }
    kit.use(Material::polymer, {0.004f, 0.004f, 0.004f});
    b.cylinder({0.2f, 11.49f, 3.9f}, {0.2f, 11.505f, 3.9f}, 0.88f, 28);
    kit.use(Material::polymer, {1.0f, 0.10f, 0.04f});
    b.glowing(50.0f);
    b.ball({0.2f, 11.75f, 2.95f}, {0.11f, 0.14f, 0.11f}, 10);
    b.glowing(0.0f);
    kit.use(Material::steel, {0.5f, 0.5f, 0.5f});
    const float rx = size.x / 2 - 0.08f;
    const float rz = size.z / 2 - 0.08f;
    for (const float y : {3.5f, 4.0f}) {
        b.cylinder({-rx, y, -rz}, {-rx, y, rz}, 0.02f, 8, false);
        b.cylinder({rx, y, -rz}, {rx, y, rz}, 0.02f, 8, false);
        b.cylinder({-rx, y, rz}, {rx, y, rz}, 0.02f, 8, false);
        b.cylinder({-rx, y, -rz}, {rx, y, -rz}, 0.02f, 8, false);
    }
    for (float z = -rz; z <= rz + 0.01f; z += rz / 4) {
        b.cylinder({-rx, 3.0f, z}, {-rx, 4.0f, z}, 0.02f, 8, false);
        b.cylinder({rx, 3.0f, z}, {rx, 4.0f, z}, 0.02f, 8, false);
    }
    // Ladder up the side that faces the yard.
    for (const float z : {5.05f, 5.50f}) {
        b.cylinder({-size.x / 2 - 0.10f, 0.1f, z}, {-size.x / 2 - 0.10f, 4.0f, z}, 0.02f, 8, false);
    }
    for (int i = 0; i < 12; ++i) {
        const float y = 0.4f + 0.29f * static_cast<float>(i);
        b.cylinder({-size.x / 2 - 0.10f, y, 5.05f}, {-size.x / 2 - 0.10f, y, 5.50f}, 0.012f, 6, false);
    }
    b.transform = math::identity();

    const Patch name = kit.words(out < 0 ? "GT 1" : "GT 2", 0xe2ded0, 190, render::Painter::Face::stencil);
    const Patch bars = hazard(kit);
    const float face = solid.center.x - out * (solid.half.x + 0.012f);
    kit.stick(name, {face, 1.75f, solid.center.z - out * 3.25f}, {0, 0, out}, {0, 1, 0}, 0.9f, 0.45f, {}, box);
    for (int i = 0; i < 9; ++i) {
        kit.stick(bars, {solid.center.x - out * (solid.half.x + 0.001f), 0.15f, solid.center.z - 5.6f + 1.4f * static_cast<float>(i)},
                  {0, 0, out}, {0, 1, 0}, 0.14f, 0.6f, {}, box);
    }
}

// The switches everything here is about.
void breaker(Kit& kit, int box, int number) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const float out = solid.center.z < 0 ? -1.0f : 1.0f;
    const Vec3 size = solid.half * 2.0f;
    b.attach(box);
    b.transform = math::translation(solid.center - Vec3{0, solid.half.y, 0}) * math::rotation_y(out < 0 ? 0.0f : math::pi);
    kit.use(Material::concrete, {0.62f, 0.62f, 0.60f});
    b.box({0, 0.06f, 0}, {size.x, 0.12f, size.z});
    kit.use(Material::painted_metal, rgb(0x7a7f78));
    b.box({0, 1.16f, -0.02f}, {size.x - 0.04f, 2.08f, size.z - 0.08f});
    const float front = size.z / 2 - 0.05f;
    for (const float x : {-0.60f, 0.60f}) {  // narrow doors left and right
        b.box({x, 1.16f, front}, {0.50f, 1.96f, 0.03f});
        kit.use(Material::steel, {0.5f, 0.5f, 0.5f});
        b.box({x * 0.66f, 1.15f, front + 0.03f}, {0.03f, 0.16f, 0.03f});
        kit.use(Material::painted_metal, rgb(0x6c716a));
        kit.louvres({x, 0.40f, front + 0.02f}, {1, 0, 0}, {0, 1, 0}, 0.36f, 0.30f, 6);
        kit.use(Material::painted_metal, rgb(0x7a7f78));
    }
    // The middle: a slot with a big red lever, dials above it.
    kit.use(Material::painted_metal, dark_steel);
    b.box({0, 1.16f, front}, {0.64f, 1.96f, 0.035f});
    kit.use(Material::steel, {0.62f, 0.62f, 0.61f});
    b.box({0, 1.02f, front + 0.022f}, {0.40f, 0.86f, 0.02f});
    kit.use(Material::polymer, {0.005f, 0.005f, 0.005f});
    b.box({0, 1.02f, front + 0.034f}, {0.07f, 0.70f, 0.008f});
    kit.use(Material::steel, {0.35f, 0.35f, 0.35f});
    b.cylinder({-0.10f, 0.86f, front + 0.07f}, {0.10f, 0.86f, front + 0.07f}, 0.055f, 16);
    kit.use(Material::painted_metal, rgb(0xa02015));
    b.cylinder({0, 0.86f, front + 0.07f}, {0, 1.32f, front + 0.24f}, 0.026f, 12);
    b.cylinder({-0.15f, 1.32f, front + 0.24f}, {0.15f, 1.32f, front + 0.24f}, 0.034f, 14);
    kit.gauge({-0.16f, 1.70f, front + 0.02f}, {0, 0, 1}, 0.085f, 0.62f);
    kit.gauge({0.16f, 1.70f, front + 0.02f}, {0, 0, 1}, 0.085f, 0.35f);
    b.detach();
    // Pipes with the cables, up and over the wall.
    kit.use(Material::steel, {0.42f, 0.42f, 0.42f});
    for (const float x : {-0.55f, -0.40f, -0.25f}) {
        const Vec3 line[] = {{x, 2.2f, -0.1f}, {x, 3.0f + 0.2f * x, -0.1f}, {x, 3.4f + 0.2f * x, -0.40f}, {x, 6.2f, -0.40f}};
        b.pipe(line, 0.045f, 10);
    }
    b.transform = math::identity();

    const char* letters[] = {"A", "B", "C", "D"};
    const Patch letter = kit.drawing(std::string("breaker ") + letters[number], 200, 200, [&](render::Painter& s, int x, int y) {
        s.disc(static_cast<float>(x) + 100, static_cast<float>(y) + 100, 96, {0xe2ded0, 1.0f});
        s.disc(static_cast<float>(x) + 100, static_cast<float>(y) + 100, 84, {0x9b1c14, 1.0f});
        const int width = render::Painter::text_width(150, letters[number]);
        s.text(x + 100 - width / 2, y + 22, 150, letters[number], {0xe2ded0, 1.0f});
    });
    const Vec3 right{out < 0 ? 1.0f : -1.0f, 0, 0};
    const float wall = out * 25.99f;
    kit.stick(letter, {solid.center.x + right.x * 1.55f, 3.6f, wall}, right, {0, 1, 0}, 1.1f, 0.45f, {}, out < 0 ? 1 : 2);
    kit.plate(warning_plate(kit, "BREAKER"), {solid.center.x - right.x * 1.65f, 1.75f, wall}, right, {0, 1, 0}, 0.46f, 0.3f, out < 0 ? 1 : 2);
    // Where to stand.
    const Patch bars = hazard(kit);
    const float z = solid.center.z - out * 1.5f;
    kit.stick(bars, {solid.center.x, 0, z - out * 0.75f}, {1, 0, 0}, {0, 0, -1}, 0.12f, 0.5f, {}, 0);
    kit.stick(bars, {solid.center.x, 0, z + out * 0.75f}, {1, 0, 0}, {0, 0, -1}, 0.12f, 0.5f, {}, 0);
    for (const float s : {-1.0f, 1.0f}) {
        kit.stick(bars, {solid.center.x + s * 0.66f, 0, z}, {0, 0, 1}, {1, 0, 0}, 0.12f, 0.5f, {}, 0);
    }
    // A small lamp that runs on batteries.
    kit.use(Material::painted_metal, dark_steel);
    b.box({solid.center.x, 2.92f, out * 25.90f}, {0.34f, 0.20f, 0.16f});
    kit.use(Material::polymer, {1.0f, 0.34f, 0.10f});
    b.glowing(14.0f);
    b.box({solid.center.x, 2.90f, out * 25.82f}, {0.28f, 0.13f, 0.03f});
    b.glowing(0.0f);
    render::Lamp lamp{{solid.center.x, 2.86f, out * 25.74f}, {0.14f, 0, 0}, {0, 0.05f, 0.05f * -out}, {1.0f, 0.42f, 0.16f}, 26.0f, false};
    if (math::cross(lamp.half_u, lamp.half_v).y > 0) {
        lamp.half_u = lamp.half_u * -1.0f;
    }
    kit.look.lamps.push_back(lamp);
}

void lamp_post(Kit& kit, int box) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const Vec3 at{solid.center.x, 0, solid.center.z};
    b.attach(box);
    kit.use(Material::concrete, {0.66f, 0.66f, 0.64f});
    b.box(at + Vec3{0, 0.35f, 0}, {0.50f, 0.70f, 0.50f});
    kit.use(Material::steel, {0.45f, 0.46f, 0.46f});
    b.box(at + Vec3{0, 0.72f, 0}, {0.42f, 0.04f, 0.42f});
    // A lattice of four angles and diagonals.
    for (const float sx : {-1.0f, 1.0f}) {
        for (const float sz : {-1.0f, 1.0f}) {
            b.box(at + Vec3{sx * 0.17f, 3.4f, sz * 0.17f}, {0.055f, 5.4f, 0.055f});
        }
    }
    for (int i = 0; i < 10; ++i) {
        const float y = 0.75f + 0.53f * static_cast<float>(i);
        const float s = i % 2 == 0 ? 1.0f : -1.0f;
        for (const float side : {-1.0f, 1.0f}) {
            b.cylinder(at + Vec3{-0.17f * s, y, side * 0.17f}, at + Vec3{0.17f * s, y + 0.53f, side * 0.17f}, 0.015f, 6, false);
            b.cylinder(at + Vec3{side * 0.17f, y, 0.17f * s}, at + Vec3{side * 0.17f, y + 0.53f, -0.17f * s}, 0.015f, 6, false);
        }
    }
    b.box(at + Vec3{0, 6.1f, 0}, {0.9f, 0.10f, 0.9f});
    b.detach();
    const float sx = at.x < 0 ? -1.0f : 1.0f;
    const float sz = at.z < 0 ? -1.0f : 1.0f;
    // One towards the middle, one out towards the corner bay.
    kit.flood_lamp(at + Vec3{-sx * 0.35f, 6.55f, -sz * 0.35f}, {sx * 1.5f, 0, sz * 1.0f}, 0.80f, halide, 300.0f, true);
    kit.flood_lamp(at + Vec3{sx * 0.35f, 6.55f, sz * 0.35f}, {sx * 21.0f, 0, sz * 21.5f}, 0.80f, sodium, 330.0f, true);
}

// ---- Above and beyond ----

void lattice(Kit& kit, Vec3 from, Vec3 to, float width, float thickness, int bays) {
    auto& b = kit.build;
    const Vec3 along = to - from;
    const Vec3 x = math::normalize(along);
    const Vec3 side = math::normalize(math::cross(std::abs(x.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, x));
    const Vec3 up = math::cross(x, side);
    std::array<Vec3, 4> corner{};
    for (std::size_t i = 0; i < 4; ++i) {
        corner[i] = side * ((i == 0 || i == 3 ? 0.5f : -0.5f) * width) + up * ((i < 2 ? 0.5f : -0.5f) * width);
        b.cylinder(from + corner[i], to + corner[i], thickness, 5, false);
    }
    for (int bay = 0; bay < bays; ++bay) {
        const Vec3 a = from + along * (static_cast<float>(bay) / static_cast<float>(bays));
        const Vec3 c = from + along * (static_cast<float>(bay + 1) / static_cast<float>(bays));
        for (std::size_t i = 0; i < 4; ++i) {
            const std::size_t j = (i + 1) % 4;
            b.cylinder(a + corner[bay % 2 ? i : j], c + corner[bay % 2 ? j : i], thickness * 0.55f, 4, false);
        }
    }
}

// Steel frames that carry the lines from the transformers over the wall.
void gantries(Kit& kit) {
    auto& b = kit.build;
    for (const float sz : {-1.0f, 1.0f}) {
        const float z = sz * 21.4f;
        kit.use(Material::steel, {0.38f, 0.39f, 0.39f});
        for (const float x : {-15.0f, -5.4f, 5.4f, 15.0f}) {
            lattice(kit, {x, 0, z}, {x, 9.0f, z}, 0.42f, 0.030f, 14);
        }
        lattice(kit, {-15.4f, 9.0f, z}, {15.4f, 9.0f, z}, 0.50f, 0.032f, 40);
        for (const float side : {-1.0f, 1.0f}) {
            for (int i = 0; i < 3; ++i) {
                const float x = side * (8.6f + 2.2f * static_cast<float>(i));
                insulator(kit, {x, 8.7f, z}, 1.1f, 0.13f, {0, -1, 0});
                const float bushing = side * (11.0f - side * (side < 0 ? 1.0f : -1.0f) * (-1.05f + 1.05f * static_cast<float>(i)));
                kit.use(Material::polymer, {0.012f, 0.012f, 0.012f});
                kit.cable({x, 7.55f, z}, {bushing, 4.05f, sz * 18.0f + (side < 0 ? -0.55f : 0.55f)}, 0.25f, 0.016f);
                kit.cable({x, 7.55f, z}, {x * 1.15f, 13.0f, sz * 60.0f}, 1.6f, 0.018f);
            }
        }
    }
    // Pipes on trestles along the outer walls, east and west.
    for (const float sx : {-1.0f, 1.0f}) {
        const float x = sx * 25.55f;
        for (const auto& [offset, y, radius, paint] : {std::tuple{0.0f, 4.6f, 0.16f, rgb(0x7a7f78)}, {0.05f, 5.05f, 0.11f, rgb(0x8a4a22)}, {0.0f, 5.40f, 0.08f, rgb(0x3f5c6e)}}) {
            kit.use(Material::painted_metal, paint);
            b.cylinder({x + offset * sx, y, -25.8f}, {x + offset * sx, y, 25.8f}, radius, 16, false);
            for (float z = -24; z <= 24.5f; z += 6) {
                kit.use(Material::steel, {0.45f, 0.45f, 0.45f});
                b.cylinder({x + offset * sx, y, z + 1.6f}, {x + offset * sx, y, z + 1.72f}, radius * 1.4f, 16);
                b.box({x + sx * 0.12f, y - radius - 0.03f, z}, {0.72f, 0.06f, 0.10f});
            }
        }
        kit.use(Material::steel, {0.45f, 0.45f, 0.45f});
        for (const float z : {-12.0f, 12.0f}) {
            const Vec3 drop[] = {{x, 4.6f, z}, {x, 0.6f, z}, {x - sx * 0.9f, 0.6f, z}};
            static_cast<void>(drop);
            kit.use(Material::painted_metal, rgb(0x7a7f78));
            b.cylinder({x, 0.0f, z}, {x, 4.6f, z}, 0.12f, 14, false);
            kit.hand_wheel({x - sx * 0.34f, 1.25f, z}, {-sx, 0, 0}, 0.20f, rgb(0x9b2418));
            kit.use(Material::painted_metal, rgb(0x7a7f78));
            b.cylinder({x, 1.05f, z}, {x, 1.45f, z}, 0.19f, 16);
        }
    }
}

void on_the_walls(Kit& kit) {
    auto& b = kit.build;
    // The gate you came through, shut.
    b.attach(2, 5);
    kit.use(Material::painted_metal, rgb(0x4a5a5c));
    b.corrugated({3.1f, 0.05f, 25.90f}, {-6.2f, 0, 0}, {0, 4.4f, 0}, 0.30f, 0.05f);
    kit.use(Material::steel, {0.35f, 0.36f, 0.37f});
    for (const float x : {-3.2f, 3.2f}) {
        b.box({x, 2.3f, 25.88f}, {0.24f, 4.7f, 0.20f});
    }
    b.box({0, 4.60f, 25.88f}, {6.6f, 0.26f, 0.22f});
    b.detach();
    const Patch bars = hazard(kit);
    for (int i = 0; i < 5; ++i) {
        kit.stick(bars, {-2.48f + 1.24f * static_cast<float>(i), 0.22f, 25.84f}, {-1, 0, 0}, {0, 1, 0}, 0.20f, 0.5f, {}, 2);
    }
    // Lamps over doors that never open again.
    const auto door = [&](Vec3 base, Vec3 right, int box, bool lit) {
        const Vec3 out = math::cross(right, {0, 1, 0});
        b.attach(box);
        b.transform = math::from_axes(right, {0, 1, 0}, out, base);
        kit.use(Material::painted_metal, rgb(0x50605c));
        b.box({0, 1.08f, 0.06f}, {1.05f, 2.12f, 0.06f});
        kit.use(Material::steel, {0.35f, 0.36f, 0.37f});
        b.box({-0.57f, 1.10f, 0.07f}, {0.09f, 2.20f, 0.12f});
        b.box({0.57f, 1.10f, 0.07f}, {0.09f, 2.20f, 0.12f});
        b.box({0, 2.20f, 0.07f}, {1.23f, 0.09f, 0.12f});
        b.box({0.38f, 1.02f, 0.12f}, {0.14f, 0.03f, 0.05f});
        b.detach();
        b.transform = math::identity();
        const std::size_t count = kit.look.lamps.size();
        kit.flood_lamp(base + out * 0.35f + Vec3{0, 3.0f, 0}, base + out * 2.2f, 0.34f, lit ? sodium : Rgb{0.05f, 0.05f, 0.05f}, lit ? 330.0f : 0.0f, true);
        if (!lit) {
            kit.look.lamps.resize(count);
        }
    };
    door({-12.0f, 0, -25.92f}, {1, 0, 0}, 1, true);
    door({6.0f, 0, -25.92f}, {1, 0, 0}, 1, false);
    door({-25.92f, 0, -6.0f}, {0, 0, -1}, 3, true);
    door({25.92f, 0, 6.0f}, {0, 0, 1}, 4, true);
    door({12.0f, 0, 25.92f}, {-1, 0, 0}, 2, true);

    const Patch flash = kit.words("IT SHOWS IN THE LIGHTNING", 0x9c1a10, 150, render::Painter::Face::plain);
    const Patch mind = kit.words("IT CHANGES ITS MIND", 0x9c1a10, 150, render::Painter::Face::plain);
    const Patch both = kit.words("BOTH AT ONCE!", 0xe2ded0, 150, render::Painter::Face::plain);
    kit.stick(flash, {-10.5f, 2.3f, 25.985f}, {-1, 0.03f, 0}, {0.03f, 1, 0}, 0.75f, 0.5f, {}, 2);
    kit.stick(mind, {-2.0f, 2.2f, -25.985f}, {1, 0.03f, 0}, {-0.03f, 1, 0}, 0.75f, 0.5f, {}, 1);
    kit.stick(both, {17.34f, 2.3f, 23.4f}, {0, 0.03f, 1}, {0, 1, -0.03f}, 0.55f, 0.5f);
}

void on_the_ground(Kit& kit) {
    const Patch line = kit.drawing("yellow line", 256, 16, [](render::Painter& sheet, int x, int y) { sheet.rectangle(x, y, 256, 16, {0xc79a2a, 1.0f}); });
    const auto stripe = [&](Vec3 from, Vec3 to, float width) {
        const Vec3 along = to - from;
        const float length = math::length(along);
        const Vec3 x = along * (1.0f / length);
        const float piece = width * line.shape;
        for (float at = 0; at < length - 0.01f; at += piece) {
            kit.stick(line, from + x * (at + piece / 2), x, math::cross({0, 1, 0}, x), width, 0.75f, {}, 0);
        }
    };
    for (const float s : {-1.0f, 1.0f}) {  // the marked way across the yard
        stripe({s * 1.6f, 0, 25}, {s * 1.6f, 0, 6}, 0.13f);
        stripe({s * 1.6f, 0, -6}, {s * 1.6f, 0, -25}, 0.13f);
        stripe({s * 6, 0, 1.6f}, {s * 14, 0, 1.6f}, 0.13f);
        stripe({s * 6, 0, -1.6f}, {s * 14, 0, -1.6f}, 0.13f);
    }
    // A ring in the middle, where the lines meet.
    for (int i = 0; i < 40; ++i) {
        const float a = math::pi * 2 * static_cast<float>(i) / 40;
        kit.stick(line.part(0.285f), {4.6f * std::cos(a), 0, 4.6f * std::sin(a)}, {-std::sin(a), 0, std::cos(a)}, {-std::cos(a), 0, -std::sin(a)}, 0.16f, 0.7f, {}, 0);
    }
    const Patch far_side = kit.words("NO STOPPING", 0xc79a2a, 110);
    kit.stick(far_side, {0, 0, 17}, {1, 0, 0}, {0, 0, -1}, 0.7f, 0.75f, {}, 0);
    kit.stick(far_side, {0, 0, -17}, {-1, 0, 0}, {0, 0, 1}, 0.7f, 0.75f, {}, 0);

    auto& b = kit.build;
    b.attach(0, 2);
    // Covers over the cable trenches, plate by plate.
    for (const float sx : {-1.0f, 1.0f}) {
        for (int i = 0; i < 46; ++i) {
            const float z = -23.6f + 1.02f * static_cast<float>(i);
            kit.use(Material::steel, Rgb{0.30f, 0.29f, 0.28f} * kit.between(0.8f, 1.15f));
            b.box({sx * 3.7f, 0.004f, z}, {0.90f, 0.012f, 1.0f});
            kit.use(Material::polymer, {0.004f, 0.004f, 0.004f});
            b.box({sx * 3.7f, 0.011f, z + 0.36f}, {0.16f, 0.002f, 0.035f});
            b.box({sx * 3.7f, 0.011f, z - 0.36f}, {0.16f, 0.002f, 0.035f});
        }
    }
    for (const auto& [x, z] : {std::pair{0.0f, 9.4f}, {0.4f, -10.6f}, {-12.4f, 11.8f}, {12.2f, -12.4f}, {-20.8f, 12.8f}, {21.0f, -12.6f}}) {
        kit.use(Material::steel, {0.42f, 0.40f, 0.38f});
        b.cylinder({x, -0.02f, z}, {x, 0.006f, z}, 0.36f, 28);
        b.tint = {0.20f, 0.19f, 0.18f};
        for (int i = -2; i <= 2; ++i) {
            b.box({x, 0.007f, z + 0.115f * static_cast<float>(i)}, {0.50f - 0.09f * std::abs(static_cast<float>(i)), 0.004f, 0.035f});
        }
    }
    // The hatch in the middle of the ring.
    kit.use(Material::steel, {0.34f, 0.33f, 0.32f});
    b.box({0, 0.006f, 0}, {2.4f, 0.018f, 2.4f});
    b.tint = {0.10f, 0.10f, 0.10f};
    for (int i = 0; i < 17; ++i) {
        b.box({0, 0.016f, -1.04f + 0.13f * static_cast<float>(i)}, {2.1f, 0.004f, 0.045f});
    }
    b.detach();
    rubbish(kit, {-25.6f, 0, -25.6f}, {25.6f, 0, 25.6f}, 90);
}

// A tower built of steel angles, with arms for the lines.
void pylon(Kit& kit, Vec3 base, float height, float turn) {
    auto& b = kit.build;
    b.transform = math::translation(base) * math::rotation_y(turn);
    kit.use(Material::steel, {0.30f, 0.31f, 0.32f});
    const auto corner = [&](int i, float y) {
        const float w = (y < height * 0.62f ? 4.2f - 3.0f * y / (height * 0.62f) : 1.2f - 0.7f * (y - height * 0.62f) / (height * 0.38f));
        return Vec3{(i == 0 || i == 3 ? 1.0f : -1.0f) * w, y, (i < 2 ? 1.0f : -1.0f) * w};
    };
    constexpr int bays = 11;
    for (int bay = 0; bay < bays; ++bay) {
        const float y0 = height * static_cast<float>(bay) / bays;
        const float y1 = height * static_cast<float>(bay + 1) / bays;
        for (int i = 0; i < 4; ++i) {
            const int j = (i + 1) % 4;
            b.cylinder(corner(i, y0), corner(i, y1), 0.13f, 4, false);
            b.cylinder(corner(i, y0), corner(j, y1), 0.07f, 4, false);
            b.cylinder(corner(j, y0), corner(i, y1), 0.07f, 4, false);
        }
    }
    for (const float share : {0.66f, 0.80f, 0.94f}) {
        const float y = height * share;
        const float reach = share == 0.80f ? 8.5f : 6.5f;
        for (const float s : {-1.0f, 1.0f}) {
            b.cylinder({s * 0.8f, y - 0.8f, 0.5f}, {s * reach, y, 0}, 0.09f, 4, false);
            b.cylinder({s * 0.8f, y - 0.8f, -0.5f}, {s * reach, y, 0}, 0.09f, 4, false);
            b.cylinder({s * 0.8f, y + 1.1f, 0}, {s * reach, y, 0}, 0.08f, 4, false);
            b.cylinder({s * reach, y, 0}, {s * reach, y - 1.8f, 0}, 0.11f, 5, false);
            kit.use(Material::polymer, {0.01f, 0.01f, 0.01f});
            for (const float side : {-1.0f, 1.0f}) {
                kit.cable({s * reach, y - 1.8f, 0}, {s * reach, y - 1.8f, side * 130.0f}, 6.5f, 0.05f);
            }
            kit.use(Material::steel, {0.30f, 0.31f, 0.32f});
        }
    }
    kit.use(Material::polymer, {1.0f, 0.08f, 0.03f});
    b.glowing(45.0f);
    b.ball({0, height + 0.6f, 0}, {0.45f, 0.5f, 0.45f}, 8);
    b.glowing(0.0f);
    b.transform = math::identity();
}

void beyond_the_walls(Kit& kit) {
    auto& b = kit.build;
    b.bevel = 0.0f;
    kit.use(Material::asphalt, {0.8f, 0.8f, 0.8f});
    b.quad({-600, -0.03f, 600}, {600, -0.03f, 600}, {600, -0.03f, -600}, {-600, -0.03f, -600});
    // The turbine hall to the north, with light in some of its windows.
    const auto hall = [&](Vec3 base, Vec3 size, int columns, int rows, Rgb paint) {
        b.transform = math::translation(base);
        kit.use(Material::concrete, paint);
        b.box({0, size.y / 2, 0}, size);
        for (int i = 0; i <= columns; ++i) {
            const float x = size.x * (static_cast<float>(i) / static_cast<float>(columns) - 0.5f);
            for (const float side : {-1.0f, 1.0f}) {
                b.box({x, size.y / 2, side * size.z / 2}, {1.0f, size.y, 1.0f});
            }
        }
        for (int i = 0; i < columns; ++i) {
            for (int row = 0; row < rows; ++row) {
                const float x = size.x * ((static_cast<float>(i) + 0.5f) / static_cast<float>(columns) - 0.5f);
                const float y = size.y * (0.22f + 0.66f * static_cast<float>(row) / static_cast<float>(std::max(rows - 1, 1)));
                for (const float side : {-1.0f, 1.0f}) {
                    const bool lit = kit.pick(5) == 0;
                    kit.use(lit ? Material::polymer : Material::glass, lit ? Rgb{1.0f, 0.72f, 0.40f} * kit.between(0.5f, 1.0f) : Rgb{});
                    b.glowing(lit ? kit.between(0.25f, 0.9f) : 0.0f);
                    const float width = size.x / static_cast<float>(columns) * 0.66f;
                    const float tall = size.y / static_cast<float>(rows) * 0.52f;
                    b.box({x, y, side * (size.z / 2 + 0.05f)}, {width, tall, 0.12f});
                    b.glowing(0.0f);
                    if (lit) {  // bars, and a blind that is partly down
                        kit.use(Material::steel, {0.06f, 0.06f, 0.06f});
                        for (int k = 1; k < 4; ++k) {
                            b.box({x + width * (static_cast<float>(k) / 4 - 0.5f), y, side * (size.z / 2 + 0.14f)}, {0.12f, tall, 0.06f});
                        }
                        b.box({x, y, side * (size.z / 2 + 0.14f)}, {width, 0.12f, 0.06f});
                        const float drop = tall * kit.between(0.0f, 0.5f);
                        kit.use(Material::concrete, {0.20f, 0.17f, 0.13f});
                        b.box({x, y + tall / 2 - drop / 2, side * (size.z / 2 + 0.15f)}, {width, drop, 0.02f});
                    }
                }
            }
        }
        b.glowing(0.0f);
        b.transform = math::identity();
    };
    hall({-8, 0, -62}, {104, 31, 34}, 17, 4, {0.40f, 0.41f, 0.42f});
    hall({64, 0, -58}, {34, 21, 30}, 6, 3, {0.36f, 0.37f, 0.38f});
    hall({-76, 0, 14}, {30, 16, 74}, 5, 2, {0.38f, 0.38f, 0.37f});
    hall({14, 0, 70}, {76, 13, 26}, 12, 2, {0.34f, 0.35f, 0.36f});
    // Chimneys with red lights.
    for (const auto& [x, z, height] : {std::array{-34.0f, -88.0f, 118.0f}, {12.0f, -92.0f, 118.0f}, {62.0f, -90.0f, 84.0f}}) {
        kit.use(Material::concrete, {0.44f, 0.44f, 0.44f});
        b.cone({x, 0, z}, {x, height, z}, 5.2f, 3.0f, 32);
        for (const float share : {0.70f, 0.82f, 0.94f}) {
            kit.use(Material::concrete, {0.42f, 0.10f, 0.07f});
            const float r = 5.2f - 2.2f * share + 0.05f;
            b.cylinder({x, height * share, z}, {x, height * share + 5.0f, z}, r, 32, false);
        }
        kit.use(Material::polymer, {1.0f, 0.08f, 0.03f});
        b.glowing(50.0f);
        for (int i = 0; i < 4; ++i) {
            const float a = math::pi * (0.25f + 0.5f * static_cast<float>(i));
            b.ball({x + 3.4f * std::cos(a), height - 0.8f, z + 3.4f * std::sin(a)}, {0.5f, 0.6f, 0.5f}, 8);
            b.ball({x + 4.6f * std::cos(a), height * 0.5f, z + 4.6f * std::sin(a)}, {0.5f, 0.6f, 0.5f}, 8);
        }
        b.glowing(0.0f);
    }
    // Cooling towers.
    for (const auto& [x, z] : {std::pair{150.0f, -96.0f}, {196.0f, 6.0f}, {132.0f, 92.0f}}) {
        std::vector<Vec3> profile;
        for (int i = 0; i <= 18; ++i) {
            const float t = static_cast<float>(i) / 18;
            const float waist = (t - 0.74f) * 1.65f;
            profile.push_back({22.0f * std::sqrt(0.62f + waist * waist), 6.0f + 88.0f * t, 0});
        }
        kit.use(Material::concrete, {0.46f, 0.46f, 0.45f});
        b.turned({x, 0, z}, profile, 48);
        for (int i = 0; i < 32; ++i) {
            const float a = math::pi * 2 * static_cast<float>(i) / 32;
            const float r = profile.front().x;
            b.cylinder({x + (r + 2) * std::cos(a), 0, z + (r + 2) * std::sin(a)}, {x + r * std::cos(a + 0.1f), 6.2f, z + r * std::sin(a + 0.1f)}, 0.5f, 5, false);
        }
        kit.use(Material::polymer, {1.0f, 0.08f, 0.03f});
        b.glowing(45.0f);
        for (int i = 0; i < 3; ++i) {
            const float a = math::pi * 2 * (static_cast<float>(i) + 0.4f) / 3;
            b.ball({x + 19.0f * std::cos(a), 94.6f, z + 19.0f * std::sin(a)}, {0.6f, 0.7f, 0.6f}, 8);
        }
        b.glowing(0.0f);
    }
    pylon(kit, {-52, 0, 92}, 44, 0.5f);
    pylon(kit, {44, 0, 118}, 46, -0.4f);
    pylon(kit, {-120, 0, -60}, 50, 1.1f);
    b.bevel = 0.006f;
}

}  // namespace

render::LevelLook plant_look() {
    Kit kit(sim::levels()[2], 37);
    render::LevelLook& look = kit.look;
    look.weather = render::Weather::storm;
    look.high.y = 8.0f;
    look.mirror_point = {0, 3.0f, 0};
    look.haze = {0.90f, 0.96f, 1.0f};
    look.haze_density = 0.0075f;
    look.wetness = 0.78f;
    look.exposure = 1.5f;

    kit.build.attach(0, 2);
    kit.build.bevel = 0.0f;
    kit.use(Material::asphalt);
    kit.build.align_texture();
    for (float x = -27; x < 27; x += 13.5f) {
        for (float z = -27; z < 27; z += 13.5f) {
            kit.build.quad({x, 0, z + 13.5f}, {x + 13.5f, 0, z + 13.5f}, {x + 13.5f, 0, z}, {x, 0, z});
        }
    }
    kit.build.detach();
    kit.build.bevel = 0.006f;

    outer_wall(kit, 1, {0, 0, 1});
    outer_wall(kit, 2, {0, 0, -1});
    outer_wall(kit, 3, {1, 0, 0});
    outer_wall(kit, 4, {-1, 0, 0});
    int breakers = 0;
    const std::size_t boxes = kit.level.boxes.size();
    for (std::size_t i = 0; i < boxes; ++i) {
        const int box = static_cast<int>(i);
        const math::Vec3 center = kit.level.boxes[i].box.center;
        switch (kit.level.boxes[i].prop) {
            case Prop::inner_wall: inner_wall(kit, box, std::abs(center.x) < 8.0f); break;
            case Prop::transformer: transformer(kit, box); break;
            case Prop::turbine: turbine(kit, box); break;
            case Prop::breaker: breaker(kit, box, breakers++); break;
            case Prop::post: lamp_post(kit, box); break;
            case Prop::barrier: concrete_barrier(kit, box); break;
            case Prop::crate: wooden_crate(kit, box); break;
            default: break;
        }
    }
    gantries(kit);
    on_the_walls(kit);
    on_the_ground(kit);
    beyond_the_walls(kit);
    return kit.finish();
}

}  // namespace client
