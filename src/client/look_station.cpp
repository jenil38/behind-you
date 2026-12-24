// Level 2: a subway station that has been left to the water.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "kit.hpp"
#include "looks.hpp"

namespace client {
namespace {

using sim::Prop;

const Rgb cream = rgb(0xd2ccb8);
const Rgb bottle_green = rgb(0x2b4d3f);
const Rgb trim = rgb(0x1a2622);
const Rgb train_blue = rgb(0x2a4560);
const Rgb signal_yellow = rgb(0xc9981f);

struct Zone {
    float top;
    Material material;
    Rgb tint;
};
constexpr float everywhere = 1000.0f;

// Dresses one side of a wall in bands of different height.
template <std::size_t Count>
void dress(Kit& kit, int box, int side, const std::array<Zone, Count>& zones, float from = -everywhere,
           float to = everywhere) {
    float low = 0.0f;
    kit.build.attach(box);
    for (const Zone& zone : zones) {
        kit.use(zone.material, zone.tint);
        kit.build.align_texture();
        kit.side_of(box, side, low, zone.top, from, to);
        low = zone.top;
    }
    kit.build.detach();
}

const std::array<Zone, 6> hall{Zone{0.14f, Material::concrete, {0.45f, 0.45f, 0.43f}}, Zone{1.20f, Material::tiles, bottle_green},
                               Zone{1.30f, Material::tiles, trim}, Zone{3.50f, Material::tiles, cream},
                               Zone{3.60f, Material::tiles, trim}, Zone{9.0f, Material::concrete, {0.62f, 0.61f, 0.56f}}};
const std::array<Zone, 3> service{Zone{1.42f, Material::concrete, {0.30f, 0.42f, 0.37f}}, Zone{1.47f, Material::concrete, {0.10f, 0.12f, 0.11f}},
                                  Zone{9.0f, Material::concrete, {0.80f, 0.79f, 0.72f}}};

// A rail that sticks out where two bands of tiles meet.
void rail(Kit& kit, int box, int side, float y) {
    const render::SolidBox& solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const Vec3 h = solid.half;
    const Vec3 out = side == 0 ? Vec3{1, 0, 0} : side == 1 ? Vec3{-1, 0, 0} : side == 2 ? Vec3{0, 0, 1} : Vec3{0, 0, -1};
    if (y > solid.center.y + h.y || y < solid.center.y - h.y) {
        return;
    }
    Vec3 at = solid.center + math::multiply(out, h);
    at.y = y;
    kit.build.attach(box);
    kit.use(Material::tiles, trim);
    kit.build.box(at + out * 0.008f, side < 2 ? Vec3{0.03f, 0.05f, h.z * 2} : Vec3{h.x * 2, 0.05f, 0.03f});
    kit.build.detach();
}

void column(Kit& kit, int box, int number) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    for (int side = 0; side < 4; ++side) {
        dress(kit, box, side, hall);
    }
    b.attach(box);
    // Steel on the corners as high as luggage reaches, a foot and a head.
    kit.use(Material::steel, {0.62f, 0.62f, 0.6f}, 0.95f);
    const float h = solid.half.x;
    for (const float sx : {-1.0f, 1.0f}) {
        for (const float sz : {-1.0f, 1.0f}) {
            const Vec3 corner{solid.center.x + sx * h, 0, solid.center.z + sz * h};
            b.box(corner + Vec3{-sx * 0.03f, 0.95f, sz * 0.002f}, {0.07f, 1.9f, 0.008f});
            b.box(corner + Vec3{sx * 0.002f, 0.95f, -sz * 0.03f}, {0.008f, 1.9f, 0.07f});
        }
    }
    kit.use(Material::concrete, {0.45f, 0.45f, 0.43f}, 0.9f);
    b.box({solid.center.x, 0.07f, solid.center.z}, {h * 2 + 0.05f, 0.16f, h * 2 + 0.05f});
    kit.use(Material::concrete, {0.62f, 0.61f, 0.56f}, 0.85f);
    b.box({solid.center.x, 4.28f, solid.center.z}, {h * 2 + 0.24f, 0.24f, h * 2 + 0.24f});
    b.detach();

    const Patch name = kit.drawing("station name", 620, 120, [](render::Painter& sheet, int x, int y) {
        sheet.rectangle(x, y, 620, 120, {0x16324f, 1.0f});
        sheet.frame(x + 6, y + 6, 608, 108, 4, {0xe8e4d6, 1.0f});
        sheet.text(x + 96, y + 14, 92, "HARROW LANE", {0xe8e4d6, 1.0f});
    });
    // Along the platform every other column carries the name of the station.
    if (solid.center.z < 0) {
        kit.plate(name, {solid.center.x, 2.25f, solid.center.z - h}, {-1, 0, 0}, {0, 1, 0}, 0.165f, 0.45f, box);
    }
    if (number % 2 == 0) {
        kit.plate(name, {solid.center.x - h, 2.25f, solid.center.z}, {0, 0, 1}, {0, 1, 0}, 0.165f, 0.45f, box);
    }
}

// ---- Posters ----

Patch poster(Kit& kit, int number) {
    switch (number % 5) {
        case 0:
            return kit.drawing("poster coast", 300, 440, [](render::Painter& s, int x, int y) {
                const auto fx = static_cast<float>(x);
                const auto fy = static_cast<float>(y);
                for (int i = 0; i < 300; ++i) {  // an evening sky, row by row
                    const auto t = static_cast<std::uint32_t>(i);
                    s.rectangle(x, y + i, 300, 1, {((214 - t / 5) << 16) | ((150 - t / 4) << 8) | (70 + t / 6), 1.0f});
                }
                s.disc(fx + 190, fy + 214, 52, {0xf6e2b0, 1.0f});
                s.rectangle(x, y + 262, 300, 178, {0x234a58, 1.0f});
                for (int i = 0; i < 9; ++i) {
                    s.rectangle(x + 150 + (i * 37) % 60, y + 270 + i * 14, 80 - i * 6, 3, {0xe8c890, 0.8f});
                }
                s.triangle(fx, fy + 170, fx + 130, fy + 262, fx, fy + 262, {0x1d2b33, 1.0f});
                s.text(x + 22, y + 18, 58, "THE COAST", {0xfaf0dc, 1.0f});
                s.text(x + 24, y + 384, 36, "ONLY 40 MINUTES", {0xfaf0dc, 1.0f});
            });
        case 1:
            return kit.drawing("poster missing", 300, 440, [](render::Painter& s, int x, int y) {
                const auto fx = static_cast<float>(x);
                const auto fy = static_cast<float>(y);
                s.rectangle(x, y, 300, 440, {0xddd6c4, 1.0f});
                s.text(x + 42, y + 8, 86, "MISSING", {0x8e1a12, 1.0f});
                s.rectangle(x + 50, y + 104, 200, 196, {0x8d897e, 1.0f});
                // Two figures. One of them has no face.
                s.disc(fx + 112, fy + 172, 28, {0x2a2826, 1.0f});
                s.rectangle(x + 76, y + 204, 72, 96, {0x2a2826, 1.0f});
                s.disc(fx + 190, fy + 166, 28, {0xc9c4b6, 1.0f});
                s.rectangle(x + 154, y + 198, 72, 102, {0xc9c4b6, 1.0f});
                s.text(x + 36, y + 312, 34, "LAST SEEN HERE,", {0x1c1a17, 1.0f});
                s.text(x + 36, y + 348, 34, "WALKING WITH", {0x1c1a17, 1.0f});
                s.text(x + 36, y + 384, 34, "A FRIEND", {0x1c1a17, 1.0f});
            });
        case 2:
            return kit.drawing("poster coffee", 300, 440, [](render::Painter& s, int x, int y) {
                const auto fx = static_cast<float>(x);
                const auto fy = static_cast<float>(y);
                s.rectangle(x, y, 300, 440, {0x5b1f1a, 1.0f});
                s.disc(fx + 150, fy + 236, 104, {0xc98f3c, 1.0f});
                s.rectangle(x + 88, y + 196, 116, 104, {0xf0e6d2, 1.0f});
                s.disc(fx + 212, fy + 240, 30, {0xf0e6d2, 1.0f});
                s.disc(fx + 212, fy + 240, 17, {0xc98f3c, 1.0f});
                s.rectangle(x + 88, y + 196, 116, 16, {0x2a1710, 1.0f});
                s.text(x + 24, y + 22, 76, "WAKE UP.", {0xf0e6d2, 1.0f});
                s.text(x + 58, y + 372, 46, "HOT COFFEE", {0xf0e6d2, 1.0f});
            });
        case 3:
            return kit.drawing("poster safety", 300, 440, [](render::Painter& s, int x, int y) {
                const auto fx = static_cast<float>(x);
                const auto fy = static_cast<float>(y);
                s.rectangle(x, y, 300, 440, {0xd2a62a, 1.0f});
                s.triangle(fx + 150, fy + 40, fx + 268, fy + 236, fx + 32, fy + 236, {0x171410, 1.0f});
                s.rectangle(x + 140, y + 110, 20, 70, {0xd2a62a, 1.0f});
                s.disc(fx + 150, fy + 204, 13, {0xd2a62a, 1.0f});
                s.text(x + 34, y + 256, 52, "LOOK AFTER", {0x171410, 1.0f});
                s.text(x + 34, y + 310, 52, "EACH OTHER.", {0x171410, 1.0f});
                s.text(x + 34, y + 384, 32, "City Transport", {0x171410, 1.0f});
            });
        default:
            return kit.drawing("poster lines", 300, 440, [](render::Painter& s, int x, int y) {
                const auto fx = static_cast<float>(x);
                const auto fy = static_cast<float>(y);
                s.rectangle(x, y, 300, 440, {0xe6e2d6, 1.0f});
                s.text(x + 20, y + 10, 44, "CITY LINES", {0x1c2a3a, 1.0f});
                const std::array<std::uint32_t, 4> color{0xa52a20, 0x1f5a8a, 0x3a7a46, 0xc08a1a};
                for (int i = 0; i < 4; ++i) {
                    const auto k = static_cast<float>(i);
                    s.rectangle(x + 24, y + 92 + i * 74, 252, 9, {color[static_cast<std::size_t>(i)], 1.0f});
                    s.rectangle(x + 64 + i * 52, y + 72, 9, 330, {color[static_cast<std::size_t>(i)], 0.9f});
                    for (int j = 0; j < 5; ++j) {
                        s.disc(fx + 40 + 54 * static_cast<float>(j), fy + 96 + 74 * k, 8, {0x1c1a17, 1.0f});
                        s.disc(fx + 40 + 54 * static_cast<float>(j), fy + 96 + 74 * k, 5, {0xf6f2e8, 1.0f});
                    }
                }
            });
    }
}

void framed_poster(Kit& kit, int number, Vec3 center, Vec3 right, int box, float height = 1.35f) {
    auto& b = kit.build;
    const Patch picture = poster(kit, number);
    const Vec3 out = math::cross(right, {0, 1, 0});
    const float width = height * picture.shape;
    b.attach(box);
    b.transform = math::from_axes(right, {0, 1, 0}, out, center);
    kit.use(Material::steel, {0.35f, 0.35f, 0.34f});
    b.box({0, 0, 0.006f}, {width + 0.02f, height + 0.02f, 0.012f});
    for (const float s : {-1.0f, 1.0f}) {
        b.box({s * (width / 2 + 0.02f), 0, 0.018f}, {0.045f, height + 0.085f, 0.036f});
        b.box({0, s * (height / 2 + 0.02f), 0.018f}, {width, 0.045f, 0.036f});
    }
    b.transform = math::identity();
    b.detach();
    kit.stick(picture, center + out * 0.012f, right, {0, 1, 0}, height, 0.62f, {0.85f, 0.85f, 0.82f}, box);
}

// ---- The train ----

// The outside of a carriage between two places along x, facing +z at z = -9.4.
void carriage_side(Kit& kit, int box, float from, float to, float low, float high, bool lit, bool doors) {
    auto& b = kit.build;
    constexpr float z = -9.4f;
    b.attach(box);
    const float width = to - from;
    const float x = (from + to) / 2;
    const auto band = [&](float y0, float y1, float depth, Material material, Rgb tint) {
        y0 = std::max(y0, low);
        y1 = std::min(y1, high);
        if (y1 > y0) {
            kit.use(material, tint);
            b.box({x, (y0 + y1) / 2, z - depth / 2 + 0.004f}, {width, y1 - y0, depth});
        }
    };
    band(0.0f, 0.36f, 0.10f, Material::steel, {0.12f, 0.12f, 0.12f});
    band(0.36f, 0.62f, 0.05f, Material::painted_metal, {0.55f, 0.56f, 0.55f});
    band(0.62f, 1.10f, 0.05f, Material::painted_metal, {0.62f, 0.63f, 0.61f});
    band(1.10f, 1.22f, 0.055f, Material::painted_metal, train_blue);
    band(2.18f, 2.62f, 0.05f, Material::painted_metal, {0.62f, 0.63f, 0.61f});
    band(2.62f, 2.72f, 0.055f, Material::painted_metal, train_blue);
    band(2.72f, high, 0.05f, Material::painted_metal, {0.50f, 0.51f, 0.50f});
    // Pressed ribs below the windows.
    kit.use(Material::painted_metal, {0.62f, 0.63f, 0.61f});
    for (int i = 0; i < 4; ++i) {
        b.box({x, 0.70f + 0.10f * static_cast<float>(i), z + 0.006f}, {width - 0.02f, 0.035f, 0.014f});
    }
    // Windows, with rounded corners and rubber around them.
    const int windows = std::max(1, static_cast<int>(std::lround(width / 1.75f)));
    for (int i = 0; i < windows; ++i) {
        const float step = width / static_cast<float>(windows);
        const float at = from + step * (static_cast<float>(i) + 0.5f);
        const bool door = doors && i % 3 == 1;
        kit.use(Material::painted_metal, {0.62f, 0.63f, 0.61f});
        const float half = std::min(step / 2 - 0.09f, 0.72f);
        b.box({at - (half + step / 2) / 2 - 0.005f, 1.70f, z - 0.021f}, {step / 2 - half + 0.01f, 0.97f, 0.05f});
        b.box({at + (half + step / 2) / 2 + 0.005f, 1.70f, z - 0.021f}, {step / 2 - half + 0.01f, 0.97f, 0.05f});
        kit.use(Material::polymer, {0.02f, 0.02f, 0.02f}, 0.8f);
        b.box({at, 1.70f, z - 0.018f}, {half * 2, 0.97f, 0.040f});
        const bool glows = lit && kit.pick(3) != 0;
        kit.use(glows ? Material::polymer : Material::glass, glows ? Rgb{0.75f, 0.80f, 0.70f} : Rgb{0.7f, 0.75f, 0.75f});
        b.glowing(glows ? 0.55f : 0.0f);
        b.box({at, 1.70f, z - 0.012f}, {half * 2 - 0.07f, 0.90f, 0.040f});
        b.glowing(0.0f);
        if (glows) {  // seats and rails, and in one window somebody
            const bool somebody = std::abs(at - 15.0f) < 0.9f;
            const Patch inside = kit.drawing(somebody ? "window person" : "window", 280, 180, [&](render::Painter& s, int px, int py) {
                const auto fx = static_cast<float>(px);
                const auto fy = static_cast<float>(py);
                s.rectangle(px, py + 132, 280, 48, {0x101214, 0.86f});
                s.rectangle(px + 18, py + 104, 74, 40, {0x15191c, 0.90f});
                s.rectangle(px + 188, py + 104, 74, 40, {0x15191c, 0.90f});
                s.rectangle(px + 136, py, 7, 140, {0x1c2022, 0.92f});
                s.rectangle(px, py + 22, 280, 5, {0x1c2022, 0.85f});
                for (int k = 0; k < 9; ++k) {  // dirt running down the glass
                    s.rectangle(px + (k * 71) % 270, py, 3 + k % 3, 60 + (k * 37) % 110, {0x1a1a16, 0.20f});
                }
                if (somebody) {
                    s.disc(fx + 82, fy + 54, 25, {0x08090a, 0.97f});
                    s.rectangle(px + 72, py + 70, 20, 24, {0x08090a, 0.97f});
                    s.disc(fx + 58, fy + 112, 26, {0x08090a, 0.97f});
                    s.disc(fx + 106, fy + 112, 26, {0x08090a, 0.97f});
                    s.rectangle(px + 34, py + 108, 96, 72, {0x08090a, 0.97f});
                    s.rectangle(px + 56, py + 86, 52, 40, {0x08090a, 0.97f});
                }
            });
            const float tall = 0.90f;
            const float wide = half * 2 - 0.07f;
            kit.stick({inside.u0, inside.v0, inside.u1, inside.v1, wide / tall}, {at, 1.70f, z + 0.009f}, {1, 0, 0}, {0, 1, 0}, tall, 0.0f, {}, box);
        }
        if (door) {  // two leaves that meet in the middle
            kit.use(Material::polymer, {0.015f, 0.015f, 0.015f}, 0.7f);
            for (const float s : {-1.0f, 0.0f, 1.0f}) {
                b.box({at + s * (half + 0.03f), 1.48f, z + 0.004f}, {0.022f, 2.22f, 0.016f});
            }
            kit.use(Material::painted_metal, signal_yellow);
            b.box({at, 0.395f, z + 0.014f}, {half * 2 + 0.06f, 0.05f, 0.05f});
        }
    }
    b.detach();
}

void train(Kit& kit) {
    auto& b = kit.build;
    for (const float middle : {-17.0f, 17.0f}) {
        const int box = middle < 0 ? 6 : 7;
        carriage_side(kit, box, middle - 7.0f, middle + 7.0f, 0.0f, 3.02f, middle > 0, true);
        b.attach(box);
        // Rounded edge of the roof, gutters and air units.
        kit.use(Material::painted_metal, {0.36f, 0.37f, 0.37f});
        const Vec3 curve[] = {{-3.1f, 3.02f, 0}, {0.0f, 3.02f, 0}, {-0.03f, 3.16f, 0}, {-0.14f, 3.28f, 0}, {-0.34f, 3.37f, 0}, {-0.62f, 3.40f, 0}, {-3.1f, 3.40f, 0}};
        b.transform = math::translation({middle + 7.0f, 0, -9.4f}) * math::rotation_y(-math::pi / 2);
        b.extruded(curve, 0.0f, 14.0f);
        b.transform = math::identity();
        kit.use(Material::steel, {0.35f, 0.35f, 0.35f});
        b.box({middle, 3.03f, -9.385f}, {14.0f, 0.03f, 0.05f});
        for (const float x : {-3.6f, 3.2f}) {
            kit.use(Material::painted_metal, {0.30f, 0.31f, 0.31f});
            b.box({middle + x, 3.52f, -10.95f}, {2.6f, 0.26f, 1.5f});
        }
        // The end that faces the open carriage.
        const float end = middle < 0 ? middle + 7.0f : middle - 7.0f;
        kit.use(Material::painted_metal, {0.50f, 0.51f, 0.50f});
        b.box({end + (middle < 0 ? -0.02f : 0.02f), 1.70f, -10.95f}, {0.05f, 3.38f, 3.08f});
        b.detach();
    }
    const Patch number = kit.words("4127", 0xe8e4d6, 90);
    const Patch arrow = kit.words("MIND THE GAP", 0xc9a227, 70);
    for (const float x : {-22.6f, 11.3f}) {
        kit.stick(number, {x, 2.40f, -9.392f}, {1, 0, 0}, {0, 1, 0}, 0.22f, 0.4f, {}, x < 0 ? 6 : 7);
    }

    // The open carriage: side panels between the doorways.
    for (const int box : {11, 12, 13, 14, 15}) {
        const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
        carriage_side(kit, box, solid.center.x - solid.half.x, solid.center.x + solid.half.x, 0.36f, 2.80f, false, false);
        // Inside: panels, a window ledge and rubber strips where the doors slide in.
        b.attach(box);
        const float w = solid.half.x * 2;
        kit.use(Material::painted_metal, {0.62f, 0.60f, 0.52f});
        b.box({solid.center.x, 0.76f, -9.50f}, {w, 0.80f, 0.04f});
        b.box({solid.center.x, 2.49f, -9.50f}, {w, 0.62f, 0.04f});
        kit.use(Material::glass, {0.7f, 0.75f, 0.75f});
        b.box({solid.center.x, 1.67f, -9.505f}, {w - 0.16f, 1.02f, 0.02f});
        kit.use(Material::steel, {0.55f, 0.55f, 0.55f});
        b.box({solid.center.x, 1.17f, -9.53f}, {w, 0.03f, 0.05f});
        for (const float s : {-1.0f, 1.0f}) {
            b.box({solid.center.x + s * (w / 2 - 0.04f), 1.58f, -9.46f}, {0.08f, 2.44f, 0.12f});
            b.cylinder({solid.center.x + s * (w / 2 - 0.10f), 0.9f, -9.60f}, {solid.center.x + s * (w / 2 - 0.10f), 1.9f, -9.60f}, 0.014f, 10);
        }
        b.detach();
    }
    // Floor with a yellow edge, sill plates and grit worn into it.
    b.attach(8);
    kit.use(Material::polymer, {0.10f, 0.105f, 0.11f});
    b.box({0, 0.352f, -10.95f}, {19.6f, 0.016f, 3.1f});
    kit.use(Material::steel, {0.12f, 0.12f, 0.12f});
    b.box({0, 0.17f, -9.42f}, {19.6f, 0.34f, 0.04f});
    for (const float x : {-7.1f, -1.95f, 1.95f, 7.1f}) {
        kit.use(Material::steel, {0.6f, 0.6f, 0.58f});
        b.box({x, 0.355f, -9.47f}, {1.76f, 0.02f, 0.14f});
        kit.use(Material::polymer, signal_yellow);
        b.box({x, 0.358f, -9.62f}, {1.76f, 0.012f, 0.10f});
        kit.stick(arrow, {x, 0.366f, -9.86f}, {1, 0, 0}, {0, 0, -1}, 0.16f, 0.8f, {}, 8);
    }
    b.detach();
    // Roof: ceiling panels, lamps, hand rails with straps.
    b.attach(9);
    kit.use(Material::painted_metal, {0.66f, 0.65f, 0.58f});
    b.box({0, 2.79f, -10.95f}, {19.6f, 0.03f, 3.0f});
    kit.use(Material::painted_metal, {0.62f, 0.63f, 0.61f});
    b.box({0, 2.92f, -9.42f}, {19.6f, 0.26f, 0.05f});
    kit.use(Material::painted_metal, {0.36f, 0.37f, 0.37f});
    b.box({0, 3.22f, -10.95f}, {19.6f, 0.36f, 3.0f});
    b.detach();
    kit.use(Material::steel, {0.7f, 0.7f, 0.68f});
    for (const float z : {-10.35f, -11.55f}) {
        b.cylinder({-9.7f, 2.18f, z}, {9.7f, 2.18f, z}, 0.016f, 10);
        for (float x = -9.0f; x < 9.5f; x += 1.5f) {
            kit.use(Material::steel, {0.7f, 0.7f, 0.68f});
            b.cylinder({x, 2.18f, z}, {x, 2.78f, z}, 0.012f, 8, false);
            const float swing = kit.between(-0.06f, 0.06f);
            kit.use(Material::polymer, {0.03f, 0.03f, 0.03f});
            b.box({x + 0.4f + swing / 2, 2.09f, z}, {0.025f, 0.17f, 0.006f});
            const Vec3 grip{x + 0.4f + swing, 1.94f, z};
            for (int i = 0; i < 10; ++i) {
                const float a = math::pi * 2 * static_cast<float>(i) / 10;
                const float c = math::pi * 2 * static_cast<float>(i + 1) / 10;
                b.cylinder(grip + Vec3{0, std::cos(a), std::sin(a)} * 0.06f, grip + Vec3{0, std::cos(c), std::sin(c)} * 0.06f, 0.011f, 6, false);
            }
        }
    }
    // The far side: windows, folded seats, adverts.
    b.attach(10);
    kit.use(Material::painted_metal, {0.62f, 0.60f, 0.52f});
    b.box({0, 0.76f, -12.37f}, {19.6f, 0.80f, 0.05f});
    b.box({0, 2.49f, -12.37f}, {19.6f, 0.62f, 0.05f});
    for (int i = 0; i < 9; ++i) {
        const float x = -8.8f + 2.2f * static_cast<float>(i);
        kit.use(Material::glass, {0.7f, 0.75f, 0.75f});
        b.box({x, 1.67f, -12.375f}, {1.9f, 1.0f, 0.03f});
        kit.use(Material::painted_metal, {0.62f, 0.60f, 0.52f});
        b.box({x + 1.1f, 1.67f, -12.37f}, {0.32f, 1.04f, 0.05f});
        for (int k = 0; k < 4; ++k) {
            kit.use(Material::fabric, k % 2 == 0 ? rgb(0x2c4a66) : rgb(0x27415a));
            b.bevel = 0.02f;
            b.box({x - 0.72f + 0.48f * static_cast<float>(k), 0.92f, -12.29f}, {0.44f, 0.46f, 0.09f});
            b.bevel = 0.006f;
        }
    }
    b.detach();
    for (const float x : {-5.5f, 1.1f, 7.7f}) {
        kit.stick(poster(kit, static_cast<int>(x + 10.0f)), {x, 2.47f, -12.343f}, {1, 0, 0}, {0, 1, 0}, 0.5f, 0.4f, {0.8f, 0.8f, 0.8f}, 10);
    }
    // Rubber bellows between the carriages.
    for (const float side : {-1.0f, 1.0f}) {
        for (int i = 0; i < 4; ++i) {
            kit.use(Material::polymer, {0.02f, 0.02f, 0.02f}, 0.6f);
            b.box({side * (9.83f + 0.045f * static_cast<float>(i)), 1.75f, -10.95f}, {0.02f, 3.0f, 2.9f - 0.1f * static_cast<float>(i % 2)});
        }
    }
    kit.strip_lamp({-6.4f, 2.70f, -10.95f}, {1, 0, 0}, {0, -1, 0}, 1.4f, {1.0f, 0.93f, 0.78f}, 20.0f, false);
    kit.strip_lamp({0.4f, 2.70f, -10.95f}, {1, 0, 0}, {0, -1, 0}, 1.4f, {1.0f, 0.93f, 0.78f}, 20.0f, true);
    kit.strip_lamp({7.2f, 2.70f, -10.95f}, {1, 0, 0}, {0, -1, 0}, 1.4f, {1.0f, 0.93f, 0.78f}, 14.0f, false);
}

// ---- Rooms ----

void walls(Kit& kit) {
    auto& b = kit.build;
    // Hall sides.
    for (int box = 29; box <= 39; ++box) {
        dress(kit, box, 3, hall);
        dress(kit, box, 2, service);
        for (const int side : {0, 1}) {
            dress(kit, box, side, hall);
        }
        rail(kit, box, 3, 1.25f);
        rail(kit, box, 3, 3.55f);
    }
    for (int box = 40; box <= 45; ++box) {
        for (int side = 0; side < 4; ++side) {
            dress(kit, box, side, service);
        }
    }
    dress(kit, 3, 0, hall, -14, 7.4f);
    dress(kit, 3, 0, service, 7.8f, 14);
    dress(kit, 2, 3, service);
    dress(kit, 4, 1, service, 7.8f, 14);
    dress(kit, 4, 1, hall, -14, -2.5f);
    dress(kit, 4, 1, hall, 2.5f, 7.4f);
    rail(kit, 3, 0, 1.25f);
    rail(kit, 3, 0, 3.55f);
    // Behind and above the train there is only the bare tunnel.
    const std::array<Zone, 1> tunnel{Zone{9.0f, Material::concrete, {0.30f, 0.30f, 0.29f}}};
    dress(kit, 16, 2, tunnel);

    // Undersides of the door openings, and steel frames around them.
    const auto doorway = [&](Vec3 center, bool along_x, int lintel) {
        const float half = 0.85f;
        b.attach(lintel);
        b.transform = math::translation(center) * math::rotation_y(along_x ? 0.0f : math::pi / 2);
        kit.use(Material::concrete, {0.5f, 0.5f, 0.47f});
        b.quad({-half, 2.3f, -0.2f}, {half, 2.3f, -0.2f}, {half, 2.3f, 0.2f}, {-half, 2.3f, 0.2f});
        kit.use(Material::painted_metal, rgb(0x3e4a45));
        for (const float z : {-0.205f, 0.205f}) {
            b.box({0, 2.335f, z}, {half * 2 + 0.14f, 0.075f, 0.05f});
        }
        b.detach();
        for (const float s : {-1.0f, 1.0f}) {
            for (const float z : {-0.205f, 0.205f}) {
                b.box({s * (half + 0.03f), 1.15f, z}, {0.075f, 2.30f, 0.05f});
            }
        }
        b.transform = math::identity();
    };
    constexpr std::array doors{-20.5f, -11.5f, 0.0f, 11.5f, 20.5f};
    for (std::size_t i = 0; i < doors.size(); ++i) {
        doorway({doors[i], 0, 7.6f}, true, 30 + static_cast<int>(i) * 2);
    }
    doorway({-8, 0, 10.65f}, false, 41);
    doorway({8, 0, 10.65f}, false, 44);
    const std::array<const char*, 5> names{"PUMP ROOM 1", "PUMP ROOM 1", "PUMP ROOM 2", "PUMP ROOM 3", "PUMP ROOM 3"};
    for (std::size_t i = 0; i < doors.size(); ++i) {
        const Patch sign = kit.drawing(std::string("door ") + names[i], 420, 90, [&](render::Painter& s, int x, int y) {
            s.rectangle(x, y, 420, 90, {0x1b1e1f, 1.0f});
            s.text(x + 34, y + 8, 72, names[i], {0xe6b52a, 1.0f});
        });
        kit.plate(sign, {doors[i], 2.62f, 7.4f}, {-1, 0, 0}, {0, 1, 0}, 0.30f, 0.25f, 30 + static_cast<int>(i) * 2);
    }

    int number = 0;
    for (const float x : {-17.4f, -14.9f, 2.4f, 7.0f, 9.2f, 14.6f, 17.4f}) {
        const int box = x < -12.4f ? 31 : x < 10.6f ? 35 : 37;
        framed_poster(kit, number++, {x, 1.98f, 7.4f}, {-1, 0, 0}, box);
    }
    for (const float z : {-3.6f, 3.8f}) {
        framed_poster(kit, number++, {-24, 1.98f, z}, {0, 0, -1}, 3);
    }
    framed_poster(kit, 1, {-17.0f, 1.98f, 3.05f}, {-1, 0, 0}, 18, 1.0f);
    framed_poster(kit, 3, {-4.65f, 1.98f, -4.5f}, {0, 0, 1}, 21, 1.0f);
    framed_poster(kit, 1, {8.15f, 1.98f, 3.5f}, {0, 0, 1}, 26, 1.0f);

    // Written by the last ones who came down here.
    const Patch water = kit.words("WATCH THE WATER", 0x9c1a10, 150, render::Painter::Face::plain);
    const Patch count = kit.words("COUNT YOUR FRIENDS", 0x9c1a10, 150, render::Painter::Face::plain);
    const Patch again = kit.words("THAT WAS NOT ROBIN", 0x161412, 110, render::Painter::Face::plain);
    kit.stick(water, {-24 + 0.002f, 2.35f, 0.2f}, {0, 0.03f, -1}, {0, 1, 0.03f}, 0.52f, 0.5f, {}, 3);
    kit.stick(count, {-7.0f, 2.5f, 7.398f}, {-1, 0.05f, 0}, {0.05f, 1, 0}, 0.46f, 0.55f, {}, 33);
    kit.stick(again, {-12.0f, 2.5f, 13.998f}, {-1, 0.04f, 0}, {0.04f, 1, 0}, 0.40f, 0.6f, {}, 2);
}

void floor_and_ceiling(Kit& kit) {
    auto& b = kit.build;
    b.bevel = 0.0f;
    b.attach(0, 2);
    kit.use(Material::tiles, {0.42f, 0.42f, 0.39f});
    b.align_texture();
    for (float x = -24; x < 24; x += 12) {
        b.quad({x, 0, 7.6f}, {x + 12, 0, 7.6f}, {x + 12, 0, -9.4f}, {x, 0, -9.4f});
    }
    kit.use(Material::concrete, {0.62f, 0.62f, 0.58f});
    for (float x = -24; x < 24; x += 12) {
        b.quad({x, 0, 14}, {x + 12, 0, 14}, {x + 12, 0, 7.6f}, {x, 0, 7.6f});
        b.quad({x, 0, -9.4f}, {x + 12, 0, -9.4f}, {x + 12, 0, -12.5f}, {x, 0, -12.5f});
    }
    // Raised strip that warns blind passengers of the edge.
    kit.use(Material::polymer, signal_yellow * 0.9f);
    b.box({0, 0.004f, -8.45f}, {47.9f, 0.008f, 0.42f});
    for (float x = -23.8f; x < 23.9f; x += 0.14f) {
        for (const float z : {-8.60f, -8.45f, -8.30f}) {
            b.box({x, 0.010f, z}, {0.05f, 0.008f, 0.05f}, 0b001000);
        }
    }
    b.attach(5, 3);
    kit.use(Material::concrete, {0.52f, 0.51f, 0.47f});
    b.align_texture();
    for (float x = -24; x < 24; x += 12) {
        for (float z = -14; z < 14; z += 14) {
            b.quad({x, 4.6f, z}, {x + 12, 4.6f, z}, {x + 12, 4.6f, z + 14}, {x, 4.6f, z + 14});
        }
    }
    b.bevel = 0.02f;
    kit.use(Material::concrete, {0.50f, 0.49f, 0.45f}, 0.9f);
    for (int i = 0; i < 6; ++i) {
        const float x = -17.0f + 6.4f * static_cast<float>(i);
        b.shift_texture();
        b.box({x, 4.44f, -1.0f}, {0.46f, 0.34f, 16.8f});
    }
    for (const float z : {-4.5f, 3.5f}) {
        b.shift_texture();
        b.box({0, 4.47f, z}, {48, 0.28f, 0.40f});
    }
    b.bevel = 0.006f;
    b.detach();

    // Pipes and cable trays under the ceiling.
    const auto run = [&](float z, float y, float radius, Rgb paint, float from, float to) {
        kit.use(Material::painted_metal, paint);
        b.cylinder({from, y, z}, {to, y, z}, radius, 14, false);
        for (float x = from + 1.3f; x < to; x += 3.2f) {
            kit.use(Material::steel, {0.45f, 0.45f, 0.44f});
            b.cylinder({x, y, z}, {x, 4.6f, z}, 0.007f, 6, false);
            b.cylinder({x - 0.02f, y, z}, {x + 0.02f, y, z}, radius * 1.12f, 14);
            kit.use(Material::painted_metal, paint);
            if (kit.pick(3) == 0) {
                b.cylinder({x + 1.1f, y, z}, {x + 1.22f, y, z}, radius * 1.35f, 14);
            }
        }
    };
    run(-7.75f, 4.12f, 0.085f, rgb(0x6d2f22), -24, 24);
    run(-7.45f, 4.20f, 0.05f, rgb(0x7f8681), -24, 24);
    run(6.85f, 4.10f, 0.11f, rgb(0x55645c), -24, 24);
    run(6.52f, 4.22f, 0.05f, rgb(0x6d2f22), -24, 24);
    run(13.62f, 3.70f, 0.14f, rgb(0x3f5c6e), -24, 24);
    run(13.68f, 4.10f, 0.06f, rgb(0x7f8681), -24, 24);
    // Ventilation duct with grilles, one length of it hanging down.
    for (int i = 0; i < 11; ++i) {
        const float x = -20.0f + 3.9f * static_cast<float>(i);
        const bool loose = i == 7;
        b.transform = math::translation({x, loose ? 3.72f : 4.18f, 1.55f}) * math::rotation_z(loose ? -0.24f : 0.0f);
        kit.use(Material::steel, {0.50f, 0.51f, 0.50f});
        b.box({0, 0, 0}, {3.86f, 0.36f, 0.72f});
        kit.use(Material::steel, {0.40f, 0.41f, 0.40f});
        b.box({-1.92f, 0, 0}, {0.05f, 0.42f, 0.78f});
        b.box({1.92f, 0, 0}, {0.05f, 0.42f, 0.78f});
        if (i % 2 == 0) {
            kit.use(Material::steel, {0.35f, 0.35f, 0.35f});
            kit.louvres({0.4f, -0.181f, 0}, {1, 0, 0}, {0, 0, 1}, 0.7f, 0.42f, 8);
        }
        b.transform = math::identity();
    }
    kit.use(Material::polymer, {0.015f, 0.015f, 0.015f});
    for (const float z : {-2.75f, -2.82f, -2.88f, -2.95f}) {
        for (int i = 0; i < 7; ++i) {
            const float x = -24.0f + 6.9f * static_cast<float>(i);
            kit.cable({x, 4.36f, z}, {x + 6.9f, 4.36f, z}, kit.between(0.04f, 0.22f), 0.014f);
        }
    }
}

void lamps(Kit& kit) {
    const Rgb tube{0.86f, 1.0f, 0.90f};
    enum State { on, bad, dead };
    struct Spot {
        float x, z;
        State state;
        float y = 4.12f;
    };
    for (const Spot& spot : {Spot{-20.5f, -6.4f, dead}, {-13.8f, -6.4f, on}, {-7.4f, -6.4f, bad}, {-1.0f, -6.4f, dead}, {5.4f, -6.4f, on},
                             {11.8f, -6.4f, bad}, {18.6f, -6.4f, on}, {-20.5f, -0.6f, on}, {-13.8f, -0.6f, bad}, {-7.4f, -0.6f, on},
                             {5.4f, -0.6f, on}, {11.8f, -0.6f, dead}, {-20.5f, 5.3f, dead}, {-13.8f, 5.3f, on}, {-7.4f, 5.3f, dead},
                             {-1.0f, 5.3f, on}, {5.4f, 5.3f, bad}, {11.8f, 5.3f, on}, {18.6f, 5.3f, dead}, {-19.6f, 10.4f, bad},
                             {-13.2f, 10.4f, on}, {-4.6f, 10.4f, dead}, {3.2f, 10.4f, on}, {12.6f, 10.4f, on}, {20.0f, 10.4f, bad}}) {
        kit.use(Material::steel, {0.45f, 0.45f, 0.44f});
        for (const float s : {-0.55f, 0.55f}) {
            kit.build.cylinder({spot.x + s, spot.y + 0.1f, spot.z}, {spot.x + s, 4.6f, spot.z}, 0.006f, 6, false);
        }
        const std::size_t count = kit.look.lamps.size();
        kit.strip_lamp({spot.x, spot.y, spot.z}, {1, 0, 0}, {0, -1, 0}, 1.55f, spot.state == dead ? Rgb{0.05f, 0.05f, 0.05f} : tube,
                       spot.state == dead ? 0.0f : 105.0f, spot.state == bad);
        if (spot.state == dead) {
            kit.look.lamps.resize(count);
        }
    }
}

void pump_room(Kit& kit, int number) {
    auto& b = kit.build;
    const float x = -16.0f + 16.0f * static_cast<float>(number);
    const int plinth = 46 + 2 * number;
    const int pump = plinth + 1;
    const Rgb paint = rgb(0x2c5a72);
    b.attach(plinth);
    kit.use(Material::concrete, {0.72f, 0.70f, 0.64f});
    b.bevel = 0.02f;
    b.box({x, 0.20f, 12.2f}, {3.4f, 0.40f, 2.6f});
    b.bevel = 0.006f;
    b.detach();
    const Patch edge = kit.drawing("barrier", 360, 60, [](render::Painter& sheet, int px, int py) {
        sheet.rectangle(px, py, 360, 60, {0xc9c4b4, 1.0f});
        sheet.stripes(px, py, 360, 60, 30, {0x9b1c14, 1.0f});
    });
    const Patch hazard = kit.drawing("hazard edge", 420, 42, [](render::Painter& sheet, int px, int py) {
        sheet.rectangle(px, py, 420, 42, {0xc9981f, 1.0f});
        sheet.stripes(px, py, 420, 42, 21, {0x141210, 1.0f});
    });
    static_cast<void>(edge);
    for (int i = 0; i < 3; ++i) {
        kit.stick(hazard, {x - 1.12f + 1.12f * static_cast<float>(i), 0.345f, 10.9f}, {-1, 0, 0}, {0, 1, 0}, 0.11f, 0.5f, {}, plinth);
    }

    // Motor on the left, pump on the right, on a common steel frame.
    b.attach(pump);
    b.transform = math::translation({x, 0.4f, 12.9f});
    kit.use(Material::steel, {0.25f, 0.25f, 0.25f});
    for (const float z : {-0.38f, 0.38f}) {
        b.box({0, 0.07f, z}, {2.0f, 0.14f, 0.12f});
    }
    kit.use(Material::painted_metal, paint);
    b.cylinder({-0.92f, 0.62f, 0}, {-0.02f, 0.62f, 0}, 0.37f, 28);
    b.cone({-1.0f, 0.62f, 0}, {-0.92f, 0.62f, 0}, 0.28f, 0.385f, 28);
    for (int i = 0; i < 26; ++i) {  // cooling fins
        const float a = math::pi * 2 * static_cast<float>(i) / 26;
        const Vec3 d{0, std::cos(a), std::sin(a)};
        const Vec3 side{0, -std::sin(a) * 0.006f, std::cos(a) * 0.006f};
        const Vec3 p = Vec3{0, 0.62f, 0} + d * 0.36f;
        const Vec3 q = Vec3{0, 0.62f, 0} + d * 0.42f;
        b.quad(Vec3{-0.88f, 0, 0} + p + side, Vec3{-0.10f, 0, 0} + p + side, Vec3{-0.10f, 0, 0} + q + side, Vec3{-0.88f, 0, 0} + q + side);
        b.quad(Vec3{-0.10f, 0, 0} + p - side, Vec3{-0.88f, 0, 0} + p - side, Vec3{-0.88f, 0, 0} + q - side, Vec3{-0.10f, 0, 0} + q - side);
        b.quad(Vec3{-0.88f, 0, 0} + q + side, Vec3{-0.10f, 0, 0} + q + side, Vec3{-0.10f, 0, 0} + q - side, Vec3{-0.88f, 0, 0} + q - side);
    }
    b.box({-0.46f, 1.05f, 0}, {0.34f, 0.22f, 0.30f});  // terminal box
    b.box({-0.46f, 0.20f, 0}, {0.62f, 0.14f, 0.60f});
    kit.use(Material::painted_metal, signal_yellow);
    b.cylinder({-0.02f, 0.62f, 0}, {0.26f, 0.62f, 0}, 0.20f, 20, false);  // guard over the coupling
    kit.use(Material::painted_metal, paint * 0.9f);
    b.cylinder({0.26f, 0.62f, 0}, {0.36f, 0.62f, 0}, 0.30f, 24);
    b.cylinder({0.36f, 0.62f, 0}, {0.80f, 0.62f, 0}, 0.48f, 30);  // the casing with the wheel in it
    b.cylinder({0.80f, 0.62f, 0}, {0.86f, 0.62f, 0}, 0.34f, 24);
    b.box({0.58f, 0.16f, 0}, {0.5f, 0.2f, 0.7f});
    kit.use(Material::steel, {0.6f, 0.58f, 0.55f});
    for (int i = 0; i < 12; ++i) {
        const float a = math::pi * 2 * static_cast<float>(i) / 12;
        kit.bolt({0.80f, 0.62f + 0.42f * std::cos(a), 0.42f * std::sin(a)}, {1, 0, 0}, 0.022f);
    }
    b.detach();
    const Vec3 up[] = {{0.58f, 1.05f, 0.18f}, {0.58f, 3.30f, 0.18f}, {0.58f, 3.30f, 0.72f}};
    kit.flanged_pipe(up, 0.15f, rgb(0x3f5c6e));
    const Vec3 in[] = {{0.86f, 0.62f, 0}, {1.35f, 0.62f, 0}, {1.35f, 0.62f, 1.10f}};
    kit.flanged_pipe(in, 0.15f, rgb(0x3f5c6e));
    // A valve in the rising pipe.
    kit.use(Material::painted_metal, rgb(0x7a2a20));
    b.cylinder({0.58f, 1.85f, 0.18f}, {0.58f, 2.12f, 0.18f}, 0.20f, 20);
    b.cylinder({0.58f, 1.98f, 0.18f}, {0.58f, 1.98f, -0.18f}, 0.07f, 14);
    kit.hand_wheel({0.58f, 1.98f, -0.24f}, {0, 0, -1}, 0.17f, rgb(0x9b2418));
    kit.gauge({0.58f, 1.45f, 0.02f}, {0, 0, -1}, 0.075f, 0.1f);
    kit.use(Material::polymer, {0.015f, 0.015f, 0.015f});
    kit.cable({-0.46f, 1.10f, 0.1f}, {-1.05f, 1.45f, 1.02f}, 0.18f, 0.018f);
    b.transform = math::identity();

    // Switchgear on the wall next to it.
    const float back = 13.84f;
    kit.cabinet({x - 1.35f, 0.75f, back}, {0, 0, -1}, {0.72f, 1.15f, 0.30f}, rgb(0x767c78));
    kit.use(Material::polymer, {0.75f, 0.06f, 0.03f});
    b.glowing(6.0f);
    b.cylinder({x - 1.55f, 1.72f, back - 0.16f}, {x - 1.55f, 1.72f, back - 0.19f}, 0.020f, 12);
    kit.use(Material::polymer, {0.05f, 0.35f, 0.08f});
    b.glowing(0.0f);
    b.cylinder({x - 1.45f, 1.72f, back - 0.16f}, {x - 1.45f, 1.72f, back - 0.19f}, 0.020f, 12);
    const Patch label = kit.words("PUMP " + std::to_string(number + 1), 0xe6e2d4, 150, render::Painter::Face::stencil);
    kit.stick(label, {x + 0.2f, 2.62f, 14 - 0.002f}, {-1, 0, 0}, {0, 1, 0}, 0.46f, 0.6f, {}, 2);
    // Shelves, tools, drums.
    const float wall = number == 2 ? x + 4.6f : x - 4.9f;
    oil_drum(kit, {wall, 0, 13.3f}, rgb(0x355a3a), 0.6f);
    oil_drum(kit, {wall + 0.66f, 0, 13.45f}, rgb(0x8a2f1f), 2.6f);
    kit.cabinet({x + 2.9f, 0.10f, 13.86f}, {0, 0, -1}, {1.0f, 1.9f, 0.26f}, rgb(0x4e5a55));
    const Patch danger = kit.drawing("high voltage", 260, 240, [](render::Painter& s, int px, int py) {
        const auto fx = static_cast<float>(px);
        const auto fy = static_cast<float>(py);
        s.rectangle(px, py, 260, 240, {0xc9981f, 1.0f});
        s.triangle(fx + 130, fy + 8, fx + 226, fy + 168, fx + 34, fy + 168, {0x141210, 1.0f});
        s.triangle(fx + 130, fy + 34, fx + 202, fy + 154, fx + 58, fy + 154, {0xc9981f, 1.0f});
        s.triangle(fx + 140, fy + 62, fx + 112, fy + 114, fx + 136, fy + 114, {0x141210, 1.0f});
        s.triangle(fx + 128, fy + 104, fx + 152, fy + 104, fx + 122, fy + 148, {0x141210, 1.0f});
        s.text(px + 36, py + 176, 56, "DANGER", {0x141210, 1.0f});
    });
    kit.plate(danger, {x + 2.9f, 1.45f, 13.86f - 0.148f}, {-1, 0, 0}, {0, 1, 0}, 0.30f, 0.3f);
}

// ---- Furniture ----

void kiosk(Kit& kit) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[52];
    b.attach(52);
    b.transform = math::translation({solid.center.x, 0, solid.center.z});
    const Vec3 h = solid.half;
    kit.use(Material::painted_metal, rgb(0x31473f));
    b.box({0, 1.25f, 0}, {h.x * 2 - 0.08f, 2.5f, h.z * 2 - 0.08f});
    kit.use(Material::painted_metal, rgb(0x223029));
    for (const float sx : {-1.0f, 1.0f}) {
        for (const float sz : {-1.0f, 1.0f}) {
            b.box({sx * (h.x - 0.04f), 1.25f, sz * (h.z - 0.04f)}, {0.10f, 2.5f, 0.10f});
        }
    }
    b.box({0, 2.44f, 0}, {h.x * 2 + 0.20f, 0.14f, h.z * 2 + 0.20f});
    b.box({0, 0.08f, 0}, {h.x * 2, 0.16f, h.z * 2});
    // Shutters on the long sides, half open on one of them.
    for (const float side : {-1.0f, 1.0f}) {
        const float top = 2.05f;
        const float low = side < 0 ? 0.95f : 1.45f;
        kit.use(Material::steel, {0.45f, 0.46f, 0.46f});
        for (int i = 0; low + 0.08f * static_cast<float>(i) < top; ++i) {
            const float y = low + 0.08f * static_cast<float>(i);
            b.box({0, y + 0.036f, side * (h.z - 0.035f)}, {2.7f, 0.066f, 0.03f});
        }
        kit.use(Material::polymer, {0.01f, 0.01f, 0.01f}, 0.4f);
        b.box({0, 1.48f, side * (h.z - 0.045f)}, {2.7f, 1.10f, 0.012f});
        kit.use(Material::steel, {0.6f, 0.6f, 0.58f});
        b.box({0, 0.92f, side * (h.z + 0.02f)}, {2.76f, 0.04f, 0.18f});
    }
    b.detach();
    b.transform = math::identity();
    const Patch news = kit.drawing("news", 720, 110, [](render::Painter& s, int x, int y) {
        s.rectangle(x, y, 720, 110, {0x8e2018, 1.0f});
        const int width = render::Painter::text_width(84, "NEWS  -  COFFEE  -  TEA");
        s.text(x + (720 - width) / 2, y + 12, 84, "NEWS  -  COFFEE  -  TEA", {0xf0e6d2, 1.0f});
    });
    kit.plate(news, {solid.center.x - h.x, 2.20f, solid.center.z}, {0, 0, 1}, {0, 1, 0}, 0.30f, 0.4f, 52);
    kit.plate(news, {solid.center.x, 2.22f, solid.center.z - h.z}, {-1, 0, 0}, {0, 1, 0}, 0.30f, 0.4f, 52);
    kit.plate(news, {solid.center.x, 2.22f, solid.center.z + h.z}, {1, 0, 0}, {0, 1, 0}, 0.30f, 0.4f, 52);
    framed_poster(kit, 2, {solid.center.x - h.x + 0.04f, 1.18f, solid.center.z - 0.45f}, {0, 0, 1}, 52, 1.1f);
    framed_poster(kit, 1, {solid.center.x - h.x + 0.04f, 1.18f, solid.center.z + 0.45f}, {0, 0, 1}, 52, 1.1f);
    framed_poster(kit, 4, {solid.center.x + h.x - 0.04f, 1.30f, solid.center.z}, {0, 0, -1}, 52, 1.25f);
}

void ticket_gate(Kit& kit, int box, int number) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    b.attach(box);
    b.transform = math::translation({solid.center.x, 0, solid.center.z});
    kit.use(Material::steel, {0.58f, 0.59f, 0.58f});
    b.bevel = 0.03f;
    b.box({0, 0.50f, 0}, {1.56f, 1.0f, 0.28f});
    b.bevel = 0.006f;
    kit.use(Material::polymer, {0.02f, 0.02f, 0.022f});
    b.box({0, 1.02f, 0}, {1.6f, 0.05f, 0.30f});
    kit.use(Material::steel, {0.45f, 0.45f, 0.45f});
    b.box({0, 0.05f, 0}, {1.6f, 0.10f, 0.30f});
    for (const float side : {-1.0f, 1.0f}) {
        // Ticket reader on top, arrow or cross at the front.
        kit.use(Material::polymer, {0.05f, 0.05f, 0.06f});
        b.box({side * 0.55f, 1.06f, 0}, {0.24f, 0.04f, 0.18f});
        const bool open = (number + (side > 0)) % 3 == 0;
        kit.use(Material::polymer, open ? Rgb{0.10f, 0.95f, 0.30f} : Rgb{1.0f, 0.10f, 0.05f});
        b.glowing(number == 3 ? 0.0f : 7.0f);
        if (open) {
            b.box({side * 0.785f, 0.80f, 0}, {0.01f, 0.03f, 0.13f});
            b.box({side * 0.785f, 0.825f, 0.03f}, {0.01f, 0.025f, 0.06f});
            b.box({side * 0.785f, 0.775f, 0.03f}, {0.01f, 0.025f, 0.06f});
        } else {
            b.transform = math::translation({solid.center.x + side * 0.785f, 0.80f, solid.center.z}) * math::rotation_x(math::pi / 4);
            b.box({}, {0.01f, 0.028f, 0.13f});
            b.box({}, {0.01f, 0.13f, 0.028f});
            b.transform = math::translation({solid.center.x, 0, solid.center.z});
        }
        b.glowing(0.0f);
        // Stubs of the glass wings.
        kit.use(Material::polymer, {0.75f, 0.10f, 0.05f});
        b.box({0, 0.72f, side * 0.165f}, {0.42f, 0.55f, 0.05f});
    }
    b.transform = math::identity();
    b.detach();
}

void bench(Kit& kit, int box) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    b.attach(box);
    b.transform = math::translation({solid.center.x, 0, solid.center.z});
    for (const float x : {-0.85f, 0.85f}) {
        kit.use(Material::steel, {0.22f, 0.23f, 0.23f});
        b.box({x, 0.22f, 0}, {0.07f, 0.44f, 0.50f});
        b.box({x, 0.02f, 0}, {0.16f, 0.04f, 0.58f});
    }
    for (int i = 0; i < 5; ++i) {
        const float shade = kit.between(0.55f, 0.8f);
        kit.use(Material::wood, {shade, shade * 0.88f, shade * 0.74f});
        b.box({0, 0.47f, -0.24f + 0.12f * static_cast<float>(i)}, {2.2f, 0.045f, 0.10f});
    }
    b.transform = math::identity();
    b.detach();
}

void vending_machine(Kit& kit, int box, int number) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const bool works = number != 1;
    const bool flickers = number == 2;
    const Rgb paint = number == 0 ? rgb(0x8e1f1a) : number == 1 ? rgb(0x2b3f63) : rgb(0x2f6048);
    b.attach(box);
    b.transform = math::from_axes({-1, 0, 0}, {0, 1, 0}, {0, 0, -1}, {solid.center.x, 0, solid.center.z});
    kit.use(Material::painted_metal, paint);
    b.bevel = 0.02f;
    b.box({0, 0.95f, -0.04f}, {1.0f, 1.9f, 0.72f});
    b.bevel = 0.006f;
    b.box({0, 1.80f, 0.33f}, {1.0f, 0.20f, 0.08f});
    b.box({0, 0.28f, 0.33f}, {1.0f, 0.56f, 0.08f});
    b.box({-0.47f, 1.12f, 0.33f}, {0.06f, 1.14f, 0.08f});
    b.box({0.36f, 1.12f, 0.33f}, {0.28f, 1.14f, 0.08f});
    // The lit window with its goods.
    kit.use(Material::polymer, works ? Rgb{0.80f, 0.92f, 1.0f} : Rgb{0.03f, 0.03f, 0.03f});
    b.glowing(works ? 1.8f : 0.0f, flickers);
    b.box({-0.11f, 1.12f, 0.322f}, {0.66f, 1.12f, 0.01f});
    for (int row = 0; row < 5; ++row) {
        kit.use(Material::steel, {0.5f, 0.5f, 0.5f});
        b.box({-0.11f, 0.62f + 0.215f * static_cast<float>(row), 0.345f}, {0.64f, 0.012f, 0.05f});
        for (int i = 0; i < 6; ++i) {
            if (kit.pick(5) == 0) {
                continue;  // sold out
            }
            constexpr std::array<std::uint32_t, 6> colors{0xb8241c, 0x1f5f9c, 0xd8a81e, 0x2f8a4a, 0xd8d4c8, 0x8a3f8e};
            kit.use(Material::polymer, rgb(colors[static_cast<std::size_t>((row * 7 + i / 2 * 3) % 6)]));
            b.glowing(works ? 0.9f : 0.0f, flickers);
            const float x = -0.37f + 0.104f * static_cast<float>(i);
            const float y = 0.627f + 0.215f * static_cast<float>(row);
            if (row < 2) {
                b.cylinder({x, y, 0.345f}, {x, y + 0.13f, 0.345f}, 0.032f, 10);
            } else {
                b.box({x, y + 0.075f, 0.345f}, {0.078f, 0.15f, 0.03f});
            }
        }
    }
    b.glowing(0.0f);
    kit.use(Material::polymer, {0.02f, 0.02f, 0.02f});
    b.box({0.36f, 1.35f, 0.375f}, {0.17f, 0.26f, 0.012f});
    b.box({-0.11f, 0.32f, 0.372f}, {0.56f, 0.18f, 0.012f});
    kit.use(Material::steel, {0.65f, 0.65f, 0.63f});
    b.box({0.36f, 1.10f, 0.375f}, {0.10f, 0.05f, 0.014f});
    kit.use(Material::polymer, {0.2f, 1.0f, 0.5f});
    b.glowing(works ? 3.0f : 0.0f, flickers);
    b.box({0.36f, 1.42f, 0.383f}, {0.13f, 0.045f, 0.004f});
    b.glowing(0.0f);
    b.transform = math::identity();
    b.detach();
    if (works) {
        kit.look.lamps.push_back({{solid.center.x + 0.1f, 1.12f, solid.center.z - 0.42f}, {-0.33f, 0, 0}, {0, 0.55f, 0}, {0.78f, 0.90f, 1.0f}, 4.5f, flickers});
    }
}

void fallen_ceiling(Kit& kit) {
    auto& b = kit.build;
    const render::SolidBox solid = kit.look.boxes[65];
    b.attach(65);
    b.bevel = 0.015f;
    const auto chunk = [&](Vec3 center, Vec3 size, float yaw, float pitch, float roll) {
        b.transform = math::translation(solid.center + center - Vec3{0, solid.half.y, 0}) * math::rotation_y(yaw) *
                      math::rotation_x(pitch) * math::rotation_z(roll);
        kit.use(Material::concrete, Rgb{0.62f, 0.60f, 0.55f} * kit.between(0.75f, 1.1f));
        b.box({}, size);
    };
    // Big slabs leaning on each other, then smaller and smaller pieces.
    chunk({0.0f, 0.45f, 0.0f}, {3.3f, 0.9f, 3.1f}, 0.06f, 0.05f, 0.04f);
    chunk({-0.6f, 1.15f, 0.3f}, {2.1f, 0.34f, 2.3f}, 0.5f, 0.30f, 0.22f);
    chunk({0.7f, 1.05f, -0.6f}, {1.8f, 0.34f, 1.7f}, -0.4f, -0.34f, -0.30f);
    chunk({1.35f, 0.55f, 0.9f}, {1.2f, 0.32f, 1.6f}, 0.9f, 0.15f, -0.75f);
    chunk({-1.2f, 0.75f, -1.1f}, {1.3f, 0.30f, 1.1f}, -0.7f, -0.6f, 0.3f);
    for (int i = 0; i < 90; ++i) {
        const float x = kit.between(-1.95f, 1.95f);
        const float z = kit.between(-1.85f, 1.85f);
        const float edge = std::max(std::abs(x) / 1.95f, std::abs(z) / 1.85f);
        const float r = kit.between(0.05f, 0.24f);
        chunk({x, std::max(0.05f, (1.0f - edge) * 1.5f - 0.05f), z}, {r * 1.6f, r, r * 1.2f}, kit.between(0, 6), kit.between(-0.6f, 0.6f), kit.between(-0.6f, 0.6f));
    }
    for (int i = 0; i < 26; ++i) {  // tiles that came down with it
        const float x = kit.between(-1.8f, 1.8f);
        const float z = kit.between(-1.7f, 1.7f);
        const float edge = std::max(std::abs(x) / 1.95f, std::abs(z) / 1.85f);
        b.transform = math::translation({solid.center.x + x, std::max(0.05f, (1.0f - edge) * 1.6f), solid.center.z + z}) *
                      math::rotation_y(kit.between(0, 6)) * math::rotation_x(kit.between(-0.5f, 0.5f));
        kit.use(Material::tiles, kit.pick(2) ? cream : bottle_green);
        b.box({}, {0.15f, 0.012f, 0.075f});
    }
    // Reinforcing bars, bent out of the slabs and out of the hole above.
    b.transform = math::translation({solid.center.x, 0, solid.center.z});
    for (int i = 0; i < 16; ++i) {
        kit.use(Material::steel, {0.34f, 0.20f, 0.13f});
        const Vec3 from{kit.between(-1.4f, 1.4f), kit.between(0.7f, 1.3f), kit.between(-1.3f, 1.3f)};
        const Vec3 bar[] = {from, from + Vec3{kit.between(-0.3f, 0.3f), kit.between(0.25f, 0.5f), kit.between(-0.3f, 0.3f)},
                            from + Vec3{kit.between(-0.8f, 0.8f), kit.between(0.3f, 0.75f), kit.between(-0.8f, 0.8f)}};
        b.pipe(bar, 0.009f, 6);
    }
    b.detach();
    b.attach(5, 3);
    kit.use(Material::polymer, {0.004f, 0.004f, 0.004f}, 0.2f);
    const Vec3 hole[] = {{-1.5f, 0, -0.5f}, {-0.9f, 0, -1.4f}, {0.5f, 0, -1.5f}, {1.4f, 0, -0.8f}, {1.5f, 0, 0.6f}, {0.6f, 0, 1.4f}, {-0.8f, 0, 1.3f}, {-1.6f, 0, 0.5f}};
    for (std::size_t i = 1; i + 1 < std::size(hole); ++i) {
        const Vec3 up{0, 4.594f, 0};
        b.triangle(hole[0] + up, hole[i] + up, hole[i + 1] + up);
    }
    b.detach();
    for (std::size_t i = 0; i < std::size(hole); ++i) {
        const Vec3 p = hole[i];
        const Vec3 q = hole[(i + 1) % std::size(hole)];
        kit.use(Material::concrete, {0.58f, 0.56f, 0.5f});
        const Vec3 m = (p + q) * 0.5f;
        b.transform = math::translation({solid.center.x + m.x, 4.56f, solid.center.z + m.z}) * math::rotation_y(std::atan2(-(q.z - p.z), q.x - p.x)) * math::rotation_x(kit.between(-0.3f, 0.3f));
        b.box({}, {math::length(q - p) + 0.05f, 0.14f, 0.16f});
        b.transform = math::translation({solid.center.x, 0, solid.center.z});
        kit.use(Material::steel, {0.34f, 0.20f, 0.13f});
        for (int k = 0; k < 2; ++k) {
            const Vec3 from = math::lerp(p, q, kit.between(0.2f, 0.8f)) + Vec3{0, 4.58f, 0};
            const Vec3 inward = math::normalize(m) * -1.0f;
            const Vec3 bar[] = {from, from + inward * kit.between(0.1f, 0.3f) - Vec3{0, 0.12f, 0}, from + inward * kit.between(0.2f, 0.5f) - Vec3{0, kit.between(0.3f, 0.7f), 0}};
            b.pipe(bar, 0.008f, 6);
        }
    }
    b.transform = math::identity();
    b.bevel = 0.006f;
}

// The way out: stairs that go on beyond the wall, up to the light of the street.
void stairs(Kit& kit) {
    auto& b = kit.build;
    for (int i = 0; i < 8; ++i) {
        const int box = 66 + i;
        const float x = 21.0f + 0.35f * static_cast<float>(i);
        const float y = 0.2f * static_cast<float>(i + 1);
        b.attach(box);
        kit.use(Material::concrete, {0.66f, 0.65f, 0.60f});
        b.box({x + 0.19f, y - 0.10f, 0}, {0.38f, 0.20f, 5.0f});
        kit.use(Material::polymer, signal_yellow);
        b.box({x + 0.045f, y + 0.002f, 0}, {0.06f, 0.010f, 5.0f});
    }
    b.detach();
    for (int i = 8; i < 26; ++i) {
        const float x = 21.0f + 0.35f * static_cast<float>(i);
        const float y = 0.2f * static_cast<float>(i + 1);
        kit.use(Material::concrete, {0.66f, 0.65f, 0.60f});
        b.box({x + 0.19f, y - 0.10f, 0}, {0.38f, 0.20f, 5.0f});
    }
    // The shaft: side walls, sloping roof, and the evening beyond it.
    for (const float side : {-1.0f, 1.0f}) {
        const float z = side * 2.5f;
        kit.use(Material::tiles, cream);
        b.align_texture();
        if (side < 0) {
            b.quad({24, 0, z}, {30.6f, 4.0f, z}, {30.6f, 7.8f, z}, {24, 4.2f, z});
        } else {
            b.quad({30.6f, 4.0f, z}, {24, 0, z}, {24, 4.2f, z}, {30.6f, 7.8f, z});
        }
        kit.use(Material::steel, {0.62f, 0.62f, 0.6f});
        const Vec3 rail_line[] = {{20.8f, 0.0f, z - side * 0.10f}, {20.8f, 0.95f, z - side * 0.10f}, {21.05f, 1.15f, z - side * 0.10f}, {30.4f, 6.45f, z - side * 0.10f}};
        b.pipe(rail_line, 0.024f, 12);
    }
    kit.use(Material::steel, {0.62f, 0.62f, 0.6f});
    const Vec3 middle_rail[] = {{20.9f, 0.0f, 0}, {20.9f, 0.95f, 0}, {21.15f, 1.15f, 0}, {30.4f, 6.4f, 0}};
    b.pipe(middle_rail, 0.024f, 12);
    for (int i = 0; i < 4; ++i) {
        const float x = 21.7f + 0.75f * static_cast<float>(i);
        b.cylinder({x, 0.4f + 0.5714f * (x - 21.0f) - 0.3f, 0}, {x, 1.15f + 0.567f * (x - 21.05f), 0}, 0.016f, 8, false);
    }
    kit.use(Material::concrete, {0.6f, 0.6f, 0.56f});
    b.quad({24, 4.2f, -2.5f}, {30.6f, 7.8f, -2.5f}, {30.6f, 7.8f, 2.5f}, {24, 4.2f, 2.5f});
    b.attach(4, 1);
    b.quad({24, 4.2f, -2.5f}, {24, 4.2f, 2.5f}, {24, 4.6f, 2.5f}, {24, 4.6f, -2.5f});
    b.detach();
    kit.use(Material::polymer, {0.62f, 0.76f, 1.0f});
    b.glowing(5.0f);
    b.quad({30.6f, 3.2f, -2.6f}, {30.6f, 3.2f, 2.6f}, {30.6f, 8.0f, 2.6f}, {30.6f, 8.0f, -2.6f});
    b.glowing(0.0f);
    // What reaches the hall from up there.
    kit.look.lamps.push_back({{23.96f, 2.9f, 0}, {0, 0, 2.3f}, {0, 1.15f, 0}, {0.62f, 0.76f, 1.0f}, 2.6f, false});
    if (math::dot(math::cross(kit.look.lamps.back().half_u, kit.look.lamps.back().half_v), {-1, 0, 0}) < 0) {
        kit.look.lamps.back().half_u = {0, 0, -2.3f};
    }
}

// A sign that shines, hanging from the ceiling and readable from both sides.
void hanging_sign(Kit& kit, const Patch& patch, Vec3 center, Vec3 right, float height, Rgb light, float glow) {
    auto& b = kit.build;
    const Vec3 out = math::cross(right, {0, 1, 0});
    b.transform = math::from_axes(right, {0, 1, 0}, out, center);
    const float width = height * patch.shape;
    kit.use(Material::painted_metal, {0.05f, 0.055f, 0.055f});
    b.box({0, 0, 0}, {width + 0.08f, height + 0.08f, 0.10f});
    kit.use(Material::polymer, light);
    b.glowing(glow);
    b.box({0, 0, 0}, {width, height, 0.112f});
    b.glowing(0.0f);
    kit.use(Material::steel, {0.45f, 0.45f, 0.44f});
    for (const float s : {-0.4f, 0.4f}) {
        b.cylinder({s * width, height / 2, 0}, {s * width, 4.6f - center.y, 0}, 0.010f, 8, false);
    }
    b.transform = math::identity();
    kit.stick(patch, center + out * 0.057f, right, {0, 1, 0}, height, 0.05f, {0.03f, 0.03f, 0.03f});
    kit.stick(patch, center - out * 0.057f, right * -1.0f, {0, 1, 0}, height, 0.05f, {0.03f, 0.03f, 0.03f});
}

void signs(Kit& kit) {
    const auto letters = [&](const char* text, bool arrow) {
        const int width = render::Painter::text_width(96, text) + (arrow ? 130 : 50);
        return kit.drawing(std::string("lit ") + text, width, 120, [&](render::Painter& s, int x, int y) {
            s.text(x + 24, y + 10, 96, text, {0xffffff, 1.0f});
            if (arrow) {
                const auto fx = static_cast<float>(x + width);
                const auto fy = static_cast<float>(y);
                s.triangle(fx - 58, fy + 24, fx - 26, fy + 66, fx - 90, fy + 66, {0xffffff, 1.0f});
                s.rectangle(x + width - 68, y + 62, 20, 38, {0xffffff, 1.0f});
            }
        });
    };
    const Rgb white{0.9f, 0.95f, 0.88f};
    const Rgb green{0.10f, 0.85f, 0.35f};
    const Patch out = letters("WAY OUT", true);
    const Patch platform = letters("PLATFORM 1", false);
    const Patch pumps = letters("PUMP ROOMS", false);
    hanging_sign(kit, out, {-15.6f, 3.45f, -1.8f}, {0, 0, 1}, 0.32f, green, 2.4f);
    hanging_sign(kit, out, {7.0f, 3.45f, -0.6f}, {0, 0, 1}, 0.32f, green, 2.4f);
    hanging_sign(kit, out, {18.6f, 3.50f, 0.0f}, {0, 0, 1}, 0.42f, green, 3.0f);
    hanging_sign(kit, platform, {-10.6f, 3.45f, -7.0f}, {0, 0, 1}, 0.30f, white, 1.3f);
    hanging_sign(kit, platform, {5.4f, 3.45f, -7.0f}, {0, 0, 1}, 0.30f, white, 0.0f);
    hanging_sign(kit, pumps, {-10.6f, 3.45f, 5.6f}, {0, 0, 1}, 0.30f, white, 1.3f);
    hanging_sign(kit, pumps, {8.6f, 3.45f, 5.6f}, {0, 0, 1}, 0.30f, white, 1.3f);

    // A clock that stopped.
    auto& b = kit.build;
    b.transform = math::translation({1.0f, 3.35f, -3.2f}) * math::rotation_y(math::pi / 2);
    kit.use(Material::painted_metal, {0.05f, 0.055f, 0.055f});
    b.cylinder({0, 0, -0.07f}, {0, 0, 0.07f}, 0.36f, 36);
    b.cylinder({0, 0.35f, 0}, {0, 1.25f, 0}, 0.018f, 10, false);
    for (const float side : {-1.0f, 1.0f}) {
        kit.use(Material::polymer, {0.92f, 0.90f, 0.80f});
        b.glowing(1.1f);
        b.cylinder({0, 0, side * 0.06f}, {0, 0, side * 0.075f}, 0.32f, 36);
        b.glowing(0.0f);
        kit.use(Material::polymer, {0.01f, 0.01f, 0.01f});
        for (int i = 0; i < 12; ++i) {
            const float a = math::pi * 2 * static_cast<float>(i) / 12;
            const Vec3 d{std::sin(a), std::cos(a), 0};
            b.cylinder(d * 0.25f + Vec3{0, 0, side * 0.078f}, d * 0.295f + Vec3{0, 0, side * 0.078f}, i % 3 == 0 ? 0.011f : 0.006f, 6);
        }
        for (const auto& [angle, length, width] : {std::array{side * 1.75f, 0.17f, 0.012f}, {side * 5.55f, 0.25f, 0.008f}}) {
            b.cylinder({0, 0, side * 0.080f}, {std::sin(angle) * length, std::cos(angle) * length, side * 0.080f}, width, 6);
        }
    }
    b.transform = math::identity();
}

// Things drifting on the water.
void flotsam(Kit& kit) {
    auto& b = kit.build;
    const float y = kit.level.water;
    for (int i = 0; i < 46; ++i) {
        const Vec3 p{kit.between(-23, 20), y, kit.between(-9, 13.5f)};
        const bool blocked = std::any_of(kit.look.boxes.begin(), kit.look.boxes.end(), [&](const render::SolidBox& box) {
            return box.center.y - box.half.y < 1.0f && box.center.y + box.half.y > 0.05f && std::abs(p.x - box.center.x) < box.half.x + 0.3f &&
                   std::abs(p.z - box.center.z) < box.half.z + 0.3f;
        });
        if (blocked) {
            continue;
        }
        b.transform = math::translation(p) * math::rotation_y(kit.between(0, 6.28f));
        switch (kit.pick(4)) {
            case 0:
                kit.use(Material::wood, Rgb{0.7f, 0.64f, 0.55f} * kit.between(0.5f, 0.9f));
                b.box({0, 0.004f, 0}, {kit.between(0.4f, 1.1f), 0.03f, 0.10f});
                break;
            case 1:
                kit.use(Material::polymer, Rgb{0.62f, 0.60f, 0.52f} * kit.between(0.6f, 1.0f));
                b.quad({-0.15f, 0.006f, 0.21f}, {0.15f, 0.007f, 0.21f}, {0.15f, 0.006f, -0.21f}, {-0.15f, 0.008f, -0.21f});
                break;
            case 2:
                kit.use(Material::polymer, kit.pick(2) ? Rgb{0.10f, 0.30f, 0.16f} : Rgb{0.55f, 0.60f, 0.62f});
                b.cylinder({-0.09f, 0.004f, 0}, {0.08f, 0.012f, 0}, 0.031f, 10);
                b.cone({0.08f, 0.012f, 0}, {0.13f, 0.014f, 0}, 0.031f, 0.012f, 10);
                break;
            default:
                kit.use(Material::polymer, {0.72f, 0.70f, 0.66f});
                b.cone({0, 0.0f, -0.04f}, {0, 0.02f, 0.06f}, 0.028f, 0.040f, 12);
                break;
        }
    }
    b.transform = math::identity();
}

}  // namespace

render::LevelLook station_look() {
    Kit kit(sim::levels()[1], 23);
    render::LevelLook& look = kit.look;
    look.weather = render::Weather::indoors;
    look.high.y = kit.level.ceiling;
    look.mirror_point = {4.6f, 2.3f, -0.6f};
    look.haze = {0.92f, 1.0f, 0.96f};
    look.haze_density = 0.020f;
    look.exposure = 1.45f;
    // What light picks up as it bounces around.
    look.boxes[0].albedo = {0.10f, 0.11f, 0.10f};
    look.boxes[5].albedo = {0.22f, 0.21f, 0.19f};
    for (int box = 17; box <= 45; ++box) {
        look.boxes[static_cast<std::size_t>(box)].albedo = {0.36f, 0.37f, 0.32f};
    }

    floor_and_ceiling(kit);
    walls(kit);
    for (int i = 0; i < 12; ++i) {
        column(kit, 17 + i, i / 2);
    }
    train(kit);
    lamps(kit);
    for (int i = 0; i < 3; ++i) {
        pump_room(kit, i);
    }
    kiosk(kit);
    for (int i = 0; i < 5; ++i) {
        ticket_gate(kit, 53 + i, i);
    }
    for (int i = 0; i < 4; ++i) {
        bench(kit, 58 + i);
    }
    for (int i = 0; i < 3; ++i) {
        vending_machine(kit, 62 + i, i);
    }
    fallen_ceiling(kit);
    stairs(kit);
    signs(kit);
    flotsam(kit);
    return kit.finish();
}

}  // namespace client
