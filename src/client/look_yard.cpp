// Level 1: a container yard by the harbour, with the sun going down over the water.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "kit.hpp"
#include "looks.hpp"

namespace client {
namespace {

using math::Mat4;

struct Brand {
    const char* name;
    std::uint32_t paint;
    std::uint32_t letters;
};
constexpr std::array brands{
    Brand{"NORDHAVN", 0x6e2f22, 0xe2dac8},   Brand{"KESTREL LINE", 0x27455f, 0xe6e6de},
    Brand{"TRANSMAR", 0x3a5748, 0xe6e2d0},   Brand{"ORIENT STAR", 0x96502a, 0xebe4d4},
    Brand{"BALTICA", 0x868b88, 0x25344f},    Brand{"HARROW & SONS", 0x52262a, 0xdcd0b6},
    Brand{"SOLANO", 0x9c7a36, 0x2e2212},     Brand{"POLAR", 0xb4b7b2, 0x8a2a20},
};

// A shipping container, down to the bars on its doors. Built lying along x, with the
// doors at +x.
void container(Kit& kit, int box, int brand_number) {
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const bool along_z = solid.half.z > solid.half.x;
    const float length = std::max(solid.half.x, solid.half.z) * 2;
    const float width = std::min(solid.half.x, solid.half.z) * 2;
    const float height = solid.half.y * 2;
    const Brand& brand = brands[static_cast<std::size_t>(brand_number) % brands.size()];
    const Rgb paint = rgb(brand.paint) * kit.between(0.85f, 1.1f);
    kit.look.boxes[static_cast<std::size_t>(box)].albedo = paint * 0.8f;
    const float turn = (along_z ? math::pi / 2 : 0.0f) + (kit.pick(2) ? math::pi : 0.0f);
    kit.build.transform = math::translation(solid.center - Vec3{0, solid.half.y, 0}) * math::rotation_y(turn);
    kit.build.attach(box);
    kit.build.bevel = 0.006f;
    const float x = length / 2;
    const float z = width / 2;
    auto& b = kit.build;

    // Frame: castings at the corners, posts between them, rails along the edges.
    for (const float sx : {-1.0f, 1.0f}) {
        for (const float sz : {-1.0f, 1.0f}) {
            kit.use(Material::steel, paint * 0.9f + Rgb{0.05f, 0.045f, 0.04f}, 0.9f);
            for (const float y : {0.059f, height - 0.059f}) {
                b.box({sx * (x - 0.086f), y, sz * (z - 0.078f)}, {0.178f, 0.118f, 0.162f});
                b.tint = {0.01f, 0.01f, 0.01f};
                b.box({sx * (x + 0.0035f), y, sz * (z - 0.078f)}, {0.002f, 0.055f, 0.085f});
                b.box({sx * (x - 0.086f), y, sz * (z + 0.0035f)}, {0.09f, 0.05f, 0.002f});
                b.tint = paint * 0.9f;
            }
            kit.use(Material::painted_metal, paint);
            b.box({sx * (x - 0.06f), height / 2, sz * (z - 0.07f)}, {0.11f, height - 0.23f, 0.13f});
        }
    }
    kit.use(Material::painted_metal, paint);
    for (const float sz : {-1.0f, 1.0f}) {
        b.box({0, 0.095f, sz * (z - 0.032f)}, {length - 0.34f, 0.15f, 0.05f});
        b.box({0, height - 0.035f, sz * (z - 0.032f)}, {length - 0.34f, 0.065f, 0.055f});
        // Pockets for the forks of a lifter.
        b.tint = {0.012f, 0.011f, 0.010f};
        for (const float px : {-1.03f, 1.03f}) {
            b.box({px, 0.075f, sz * (z - 0.004f)}, {0.36f, 0.115f, 0.01f});
        }
        b.tint = paint;
    }
    for (const float sx : {-1.0f, 1.0f}) {
        b.box({sx * (x - 0.05f), 0.09f, 0}, {0.08f, 0.16f, width - 0.31f});
        b.box({sx * (x - 0.05f), height - 0.05f, 0}, {0.08f, 0.10f, width - 0.31f});
    }

    // Corrugated sides, end and roof.
    constexpr float pitch = 0.278f;
    constexpr float depth = 0.036f;
    const float panel = length - 0.23f;
    const float low = 0.165f;
    const float tall = height - low - 0.065f;
    const Vec3 up{0, tall, 0};
    kit.use(Material::painted_metal, paint);
    const Vec3 right_corner{-panel / 2, low, z - 0.052f};
    const Vec3 left_corner{panel / 2, low, -(z - 0.052f)};
    b.corrugated(right_corner, {panel, 0, 0}, up, pitch, depth);
    kit.use(Material::painted_metal, paint);
    b.corrugated(left_corner, {-panel, 0, 0}, up, pitch, depth);
    kit.use(Material::painted_metal, paint);
    b.corrugated({-(x - 0.075f), low, -(z - 0.13f)}, {0, 0, width - 0.26f}, up, 0.25f, 0.045f);
    kit.use(Material::painted_metal, paint * 0.9f);
    b.corrugated({-panel / 2, height - 0.035f, z - 0.05f}, {panel, 0, 0}, {0, 0, -(width - 0.10f)}, 0.21f, 0.02f);

    // Doors: two leaves with hinges, seals and four locking bars.
    const float leaf = (width - 0.27f) / 2;
    for (const float sz : {-1.0f, 1.0f}) {
        kit.use(Material::painted_metal, paint);
        const float middle = sz * (leaf / 2 + 0.006f);
        b.corrugated({x - 0.062f, low + 0.02f, middle + leaf / 2 - 0.05f}, {0, 0, -(leaf - 0.10f)}, {0, tall - 0.04f, 0}, 0.47f, 0.022f);
        for (const float edge : {-1.0f, 1.0f}) {
            b.box({x - 0.045f, height / 2 + 0.05f, middle + edge * (leaf / 2 - 0.03f)}, {0.045f, tall, 0.06f});
            b.box({x - 0.045f, height / 2 + 0.05f + edge * (tall / 2 - 0.03f), middle}, {0.045f, 0.06f, leaf - 0.12f});
        }
        for (int i = 0; i < 4; ++i) {
            const float y = 0.42f + static_cast<float>(i) * (height - 0.84f) / 3;
            b.box({x - 0.012f, y, sz * (width / 2 - 0.125f)}, {0.03f, 0.10f, 0.13f});
        }
        kit.use(Material::steel, {0.75f, 0.74f, 0.72f}, 0.9f);
        for (const float offset : {0.17f, leaf - 0.24f}) {
            const float bar = sz * offset;
            b.cylinder({x + 0.012f, 0.09f, bar}, {x + 0.012f, height - 0.09f, bar}, 0.017f, 10);
            for (const float y : {0.10f, height - 0.10f}) {
                b.box({x + 0.012f, y, bar}, {0.05f, 0.06f, 0.09f});
            }
            for (const float y : {0.55f, 1.32f, 2.05f}) {
                b.box({x + 0.004f, y, bar}, {0.04f, 0.05f, 0.11f});
            }
            b.box({x + 0.026f, 1.08f, bar - sz * 0.16f}, {0.018f, 0.035f, 0.36f});
            b.box({x + 0.008f, 1.08f, bar - sz * 0.31f}, {0.03f, 0.075f, 0.05f});
        }
    }
    kit.use(Material::polymer, {0.02f, 0.02f, 0.02f}, 0.6f);
    b.box({x - 0.036f, height / 2 + 0.05f, 0}, {0.03f, tall, 0.022f});

    // Lettering follows the waves of the steel.
    const std::string number = std::string(brand.name).substr(0, 3) + "U " +
                               std::to_string(204517 + 90173 * (brand_number % 8) + 7 * (brand_number / 8)) + " 4";
    const Patch name = kit.words(brand.name, brand.letters, 150);
    const Patch code = kit.words(number, brand.letters, 44);
    const Patch type = kit.words(length > 8 ? "45G1" : "22G1", brand.letters, 44);
    const std::vector<Vec3> waves = render::MeshBuilder::corrugation(panel, pitch, depth);
    const float big = std::min(length > 8 ? 1.05f : 0.72f, (panel - 1.6f) / name.shape);
    const float wear = kit.between(0.35f, 0.85f);
    for (const bool right : {true, false}) {
        const Vec3 corner = right ? right_corner : left_corner;
        const Vec3 along{right ? 1.0f : -1.0f, 0, 0};
        kit.stick_on_waves(name, corner, along, {0, 1, 0}, waves, (panel - big * name.shape) / 2, tall * 0.42f, big, wear, {}, box);
        kit.stick_on_waves(code, corner, along, {0, 1, 0}, waves, panel - 0.20f - 0.15f * code.shape, tall - 0.24f, 0.15f, wear, {}, box);
        kit.stick_on_waves(type, corner, along, {0, 1, 0}, waves, panel - 0.20f - 0.15f * type.shape, tall - 0.42f, 0.15f, wear, {}, box);
    }
    const Patch table = kit.drawing(std::string("table ") + brand.name, 230, 190, [&](render::Painter& sheet, int px, int py) {
        static constexpr const char* rows[] = {"MAX GROSS  30.480 KG", "           67.200 LB", "TARE        3.780 KG",
                                               "NET        26.700 KG", "CU. CAP.     76.4 M3"};
        for (int i = 0; i < 5; ++i) {
            sheet.text(px + 2, py + i * 37, 34, rows[i], {brand.letters, 1.0f});
        }
    });
    const Vec3 door_up{0, 1, 0};
    const Vec3 door_right{0, 0, -1};
    kit.stick(code, {x - 0.036f + 0.003f, height - 0.35f, -0.56f}, door_right, door_up, 0.11f, wear, {}, box);
    kit.stick(table, {x - 0.036f + 0.003f, height - 0.86f, -0.56f}, door_right, door_up, 0.42f, wear, {}, box);
    kit.build.transform = math::identity();
    kit.build.detach();
}

// A diesel generator in a steel housing. The side with the panel faces +z, where the
// fuel is handed over.
void generator(Kit& kit, int box) {
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    auto& b = kit.build;
    b.transform = math::translation(solid.center - Vec3{0, solid.half.y, 0});
    b.attach(box);
    const Vec3 size = solid.half * 2.0f;
    const Rgb yellow = rgb(0xb98518);
    const Rgb dark = rgb(0x26282a);
    kit.use(Material::painted_metal, dark);
    b.box({0, 0.11f, 0}, {size.x, 0.22f, size.z});  // skid with the tank in it
    for (const float x : {-0.9f, 0.9f}) {
        b.tint = {0.005f, 0.005f, 0.005f};
        b.box({x, 0.10f, 0}, {0.30f, 0.11f, size.z + 0.006f});
    }
    kit.use(Material::painted_metal, yellow);
    b.bevel = 0.03f;
    b.box({0, 0.93f, 0}, {size.x - 0.04f, 1.42f, size.z - 0.06f});
    b.bevel = 0.006f;
    b.box({0, 1.655f, 0}, {size.x, 0.05f, size.z});
    const float front = size.z / 2 - 0.028f;
    for (const float side : {1.0f, -1.0f}) {
        const Vec3 right{side, 0, 0};
        // Doors with handles; the intake and the outlet of the cooling air.
        for (const float x : {-1.05f, -0.32f}) {
            kit.use(Material::painted_metal, yellow * 0.96f);
            b.box({side * x, 0.93f, side * front}, {0.68f, 1.26f, 0.02f});
            kit.use(Material::steel, {0.6f, 0.6f, 0.6f});
            b.box({side * (x + 0.27f), 0.95f, side * (front + 0.022f)}, {0.03f, 0.16f, 0.03f});
            kit.use(Material::painted_metal, yellow * 0.9f, 0.9f);
            kit.louvres({side * x, 1.22f, side * (front + 0.012f)}, right, {0, 1, 0}, 0.50f, 0.48f, 9);
        }
    }
    // The panel: gauges, a small screen, switches and a red stop button.
    kit.use(Material::painted_metal, dark);
    b.box({0.72f, 1.12f, front}, {1.0f, 0.74f, 0.05f});
    kit.use(Material::painted_metal, rgb(0x55595a));
    b.box({0.72f, 1.12f, front + 0.028f}, {0.92f, 0.66f, 0.012f});
    for (int i = 0; i < 3; ++i) {
        const float x = 0.40f + 0.20f * static_cast<float>(i);
        kit.use(Material::steel, {0.5f, 0.5f, 0.5f});
        b.cylinder({x, 1.30f, front + 0.03f}, {x, 1.30f, front + 0.052f}, 0.075f, 20);
        kit.use(Material::polymer, {0.75f, 0.73f, 0.66f});
        b.glowing(0.35f);
        b.cylinder({x, 1.30f, front + 0.045f}, {x, 1.30f, front + 0.0535f}, 0.064f, 20);
        b.glowing(0.0f);
        kit.use(Material::polymer, {0.5f, 0.03f, 0.02f});
        b.transform = math::translation(solid.center - Vec3{0, solid.half.y, 0}) * math::translation({x, 1.30f, front + 0.056f}) *
                      math::rotation_z(0.9f - 0.5f * static_cast<float>(i));
        b.box({0, 0.022f, 0}, {0.005f, 0.055f, 0.002f});
        b.transform = math::translation(solid.center - Vec3{0, solid.half.y, 0});
    }
    kit.use(Material::polymer, {0.25f, 0.95f, 0.55f});
    b.glowing(1.6f);
    b.box({1.03f, 1.30f, front + 0.036f}, {0.20f, 0.12f, 0.006f});
    b.glowing(0.0f);
    kit.use(Material::polymer, {0.55f, 0.02f, 0.015f});
    b.cylinder({1.05f, 1.02f, front + 0.03f}, {1.05f, 1.02f, front + 0.075f}, 0.038f, 16);
    for (int i = 0; i < 4; ++i) {
        kit.use(Material::polymer, i == 0 ? Rgb{0.05f, 0.6f, 0.1f} : Rgb{0.02f, 0.02f, 0.02f});
        b.glowing(i == 0 ? 3.0f : 0.0f);
        b.cylinder({0.38f + 0.12f * static_cast<float>(i), 1.02f, front + 0.03f}, {0.38f + 0.12f * static_cast<float>(i), 1.02f, front + 0.05f}, 0.018f, 12);
    }
    b.glowing(0.0f);
    // Filler neck with its cap hanging from a chain.
    kit.use(Material::steel, {0.65f, 0.63f, 0.6f});
    b.cylinder({0.05f, 0.62f, front}, {0.05f, 0.72f, front + 0.12f}, 0.055f, 16);
    kit.use(Material::polymer, {0.45f, 0.02f, 0.015f});
    b.cylinder({0.05f, 0.40f, front + 0.02f}, {0.05f, 0.40f, front + 0.055f}, 0.062f, 16);
    kit.use(Material::steel);
    kit.cable({0.05f, 0.62f, front + 0.05f}, {0.05f, 0.40f, front + 0.05f}, 0.02f, 0.004f);
    // Exhaust with a rain cap, and lifting eyes.
    kit.use(Material::steel, {0.55f, 0.42f, 0.34f});
    const Vec3 exhaust[] = {{-1.1f, 1.66f, -0.3f}, {-1.1f, 2.15f, -0.3f}, {-1.1f, 2.32f, -0.48f}};
    b.pipe(exhaust, 0.055f, 14);
    b.cylinder({-1.1f, 1.67f, -0.3f}, {-1.1f, 1.70f, -0.3f}, 0.10f, 16);
    kit.use(Material::steel);
    for (const float x : {-1.35f, 1.35f}) {
        const Vec3 eye[] = {{x, 1.67f, -0.06f}, {x, 1.77f, -0.05f}, {x, 1.77f, 0.05f}, {x, 1.67f, 0.06f}};
        b.pipe(eye, 0.012f, 8);
    }
    const Patch label = kit.words("DIESEL", 0x14110d, 110);
    const Patch danger = kit.drawing("danger", 190, 170, [](render::Painter& sheet, int x, int y) {
        sheet.triangle(static_cast<float>(x) + 95, static_cast<float>(y) + 2, static_cast<float>(x) + 188, static_cast<float>(y) + 166,
                       static_cast<float>(x) + 2, static_cast<float>(y) + 166, {0x15120e, 1.0f});
        sheet.triangle(static_cast<float>(x) + 95, static_cast<float>(y) + 22, static_cast<float>(x) + 171, static_cast<float>(y) + 156,
                       static_cast<float>(x) + 19, static_cast<float>(y) + 156, {0xd8a014, 1.0f});
        sheet.triangle(static_cast<float>(x) + 104, static_cast<float>(y) + 52, static_cast<float>(x) + 76, static_cast<float>(y) + 104,
                       static_cast<float>(x) + 100, static_cast<float>(y) + 104, {0x15120e, 1.0f});
        sheet.triangle(static_cast<float>(x) + 92, static_cast<float>(y) + 94, static_cast<float>(x) + 116, static_cast<float>(y) + 94,
                       static_cast<float>(x) + 86, static_cast<float>(y) + 146, {0x15120e, 1.0f});
    });
    kit.stick(label, {0.05f, 0.86f, front + 0.002f}, {1, 0, 0}, {0, 1, 0}, 0.11f, 0.3f, {}, box);
    kit.stick(danger, {0.72f, 0.60f, front + 0.002f}, {1, 0, 0}, {0, 1, 0}, 0.19f, 0.3f, {}, box);
    b.transform = math::identity();
    b.detach();
}

// The inside of a brick wall, built facing +z with x along it. `gap` leaves an opening
// around x = 0 for the gate.
void brick_wall(Kit& kit, int box, Vec3 inward, float gap) {
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    auto& b = kit.build;
    const bool along_x = std::abs(inward.z) > 0.5f;
    const float length = (along_x ? solid.half.x : solid.half.z) * 2;
    const float height = solid.half.y * 2;
    const Vec3 middle = solid.center - Vec3{0, solid.half.y, 0} + math::multiply(inward, solid.half);
    b.transform = math::translation(middle) * math::rotation_y(std::atan2(inward.x, inward.z));
    b.attach(box, along_x ? (inward.z > 0 ? 4 : 5) : (inward.x > 0 ? 0 : 1));
    const auto wall = [&](float from, float to, float base, float top) {
        kit.use(Material::brick, {}, 1.0f);
        b.align_texture();
        b.quad({from, base, 0}, {to, base, 0}, {to, top, 0}, {from, top, 0});
    };
    if (gap > 0.0f) {
        wall(-length / 2, -gap / 2, 0, height);
        wall(gap / 2, length / 2, 0, height);
        wall(-gap / 2, gap / 2, 4.3f, height);
        kit.use(Material::concrete);
        b.box({0, 4.15f, -0.38f}, {gap + 0.8f, 0.36f, 0.86f});
        for (const float side : {-1.0f, 1.0f}) {
            b.box({side * (gap / 2 + 0.16f), 2.0f, -0.38f}, {0.42f, 4.0f, 0.88f});
        }
    } else {
        wall(-length / 2, length / 2, 0, height);
    }
    const auto run = [&](float y, float tall, float out) {
        // In pieces with joints between them, leaving out the gap.
        const int pieces = static_cast<int>(length / 2.4f);
        for (int i = 0; i < pieces; ++i) {
            const float x = length * ((static_cast<float>(i) + 0.5f) / static_cast<float>(pieces) - 0.5f);
            if (y < 4.0f && std::abs(x) < gap / 2 + 1.3f) {
                continue;
            }
            kit.use(Material::concrete, Rgb{1, 1, 1} * kit.between(0.86f, 1.05f));
            b.box({x, y + tall / 2, out / 2 - 0.05f}, {length / static_cast<float>(pieces) - 0.008f, tall, out + 0.1f});
        }
    };
    run(0.0f, 0.42f, 0.05f);
    run(height - 0.14f, 0.16f, 0.10f);
    // Piers that stiffen it.
    const int piers = static_cast<int>(length / 5.6f);
    for (int i = 0; i <= piers; ++i) {
        const float x = length * (static_cast<float>(i) / static_cast<float>(piers) - 0.5f);
        if (std::abs(x) < gap / 2 + 0.9f) {
            continue;
        }
        kit.use(Material::brick, {0.96f, 0.96f, 0.96f});
        b.align_texture();
        b.box({x, height / 2, 0.02f}, {0.48f, height - 0.1f, 0.16f});
    }
    b.transform = math::identity();
    b.detach();
}

// Wire mesh between posts, topped with barbed wire. Runs along z, seen from +x.
void harbour_fence(Kit& kit, int box) {
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    auto& b = kit.build;
    b.transform = math::translation({solid.center.x + 0.36f, 0, 0});
    const float half = solid.half.z + 0.5f;
    constexpr float tall = 3.3f;
    constexpr float step = 2.95f;
    kit.use(Material::concrete);
    b.box({0, 0.07f, 0}, {0.24f, 0.18f, half * 2});
    std::array<std::vector<Vec3>, 3> barbs;
    for (float z = -half; z <= half + 0.1f; z += step) {
        kit.use(Material::steel, {0.62f, 0.64f, 0.63f});
        b.cylinder({0, 0, z}, {0, tall, z}, 0.034f, 12);
        b.cylinder({0, tall, z}, {-0.36f, tall + 0.38f, z}, 0.018f, 8);
        kit.use(Material::steel, {0.5f, 0.5f, 0.5f});
        b.cone({0, tall, z}, {0, tall + 0.05f, z}, 0.040f, 0.012f, 12);
        for (std::size_t i = 0; i < barbs.size(); ++i) {
            const float t = 0.28f + 0.34f * static_cast<float>(i);
            barbs[i].push_back({-0.36f * t, tall + 0.38f * t, z});
        }
        if (z + step <= half + 0.1f) {
            kit.use(Material::wire);
            b.align_texture();
            b.quad({0.036f, 0.12f, z + step}, {0.036f, 0.12f, z}, {0.036f, tall, z}, {0.036f, tall, z + step});
            if (kit.pick(3) == 0) {  // braces
                kit.use(Material::steel, {0.6f, 0.62f, 0.61f});
                b.cylinder({-0.02f, 0.2f, z}, {-0.02f, tall - 0.4f, z + step}, 0.016f, 8);
            }
        }
    }
    kit.use(Material::steel, {0.62f, 0.64f, 0.63f});
    b.cylinder({0, tall, -half}, {0, tall, half}, 0.021f, 10);
    kit.use(Material::steel, {0.45f, 0.42f, 0.40f});
    for (const auto& line : barbs) {
        for (std::size_t i = 1; i < line.size(); ++i) {
            kit.cable(line[i - 1], line[i], 0.02f, 0.0035f);
            for (int k = 1; k < 14; ++k) {
                const Vec3 p = math::lerp(line[i - 1], line[i], static_cast<float>(k) / 14.0f) - Vec3{0, 0.018f, 0};
                const float a = kit.between(0, 6.28f);
                const Vec3 d{std::cos(a) * 0.022f, std::sin(a) * 0.022f, 0.012f};
                b.cylinder(p - d, p + d, 0.002f, 3, false);
            }
        }
    }
    const Patch sign = kit.drawing("deep water", 420, 300, [](render::Painter& sheet, int x, int y) {
        sheet.rectangle(x, y, 420, 300, {0xd8d3c4, 1.0f});
        sheet.rectangle(x, y, 420, 92, {0x8f1a12, 1.0f});
        sheet.text(x + 72, y + 8, 78, "DANGER", {0xf4efe2, 1.0f});
        sheet.text(x + 48, y + 112, 62, "DEEP WATER", {0x1b1916, 1.0f});
        sheet.text(x + 60, y + 188, 62, "KEEP BACK", {0x1b1916, 1.0f});
    });
    for (const float z : {-13.3f, 7.4f}) {
        kit.use(Material::painted_metal, {0.5f, 0.5f, 0.48f});
        b.box({0.055f, 1.72f, z}, {0.006f, 0.64f, 0.90f});
        kit.stick(sign, {0.060f, 1.72f, z}, {0, 0, -1}, {0, 1, 0}, 0.62f, 0.35f);
    }
    b.transform = math::identity();
}

// ---- What can be seen beyond the walls ----

void lattice(Kit& kit, Vec3 from, Vec3 to, float width, float thickness, int bays) {
    // Four long tubes joined by diagonals: the arms of cranes.
    auto& b = kit.build;
    const Vec3 along = to - from;
    const Vec3 x = math::normalize(along);
    const Vec3 side = math::normalize(math::cross(std::abs(x.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, x));
    const Vec3 up = math::cross(x, side);
    std::array<Vec3, 4> corner{};
    for (std::size_t i = 0; i < 4; ++i) {
        corner[i] = side * ((i == 0 || i == 3 ? 0.5f : -0.5f) * width) + up * ((i < 2 ? 0.5f : -0.5f) * width);
        b.cylinder(from + corner[i], to + corner[i], thickness, 6, false);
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

// The cranes that unload ships: legs astride the quay and a long arm over the water,
// which lies towards -x.
void harbour_crane(Kit& kit, Vec3 base, Rgb paint, bool raised, float scale) {
    auto& b = kit.build;
    b.transform = math::translation(base) * math::scaling({scale, scale, scale});
    b.bevel = 0.0f;
    kit.use(Material::painted_metal, paint);
    constexpr float deck = 38.0f;
    for (const float x : {-11.0f, 11.0f}) {
        for (const float z : {-9.0f, 9.0f}) {
            b.box({x, deck / 2, z}, {1.5f, deck, 1.5f});
            b.box({x, 0.9f, z}, {2.0f, 1.8f, 6.0f});
        }
        b.box({x, 11.0f, 0}, {1.3f, 1.8f, 18.0f});
        b.box({x, deck, 0}, {1.5f, 2.0f, 19.5f});
        b.cylinder({x, 12.0f, -9.0f}, {x, deck - 1, 9.0f}, 0.45f, 8);
    }
    for (const float z : {-9.0f, 9.0f}) {
        b.box({0, 11.0f, z}, {22.0f, 1.8f, 1.3f});
        b.box({0, deck, z}, {22.0f, 1.6f, 1.2f});
        b.cylinder({-11.0f, 12.0f, z}, {11.0f, deck - 1, z}, 0.45f, 8);
    }
    const Vec3 top{-9.0f, 61.0f, 0};
    for (const float z : {-7.0f, 7.0f}) {
        b.cylinder({-11.0f, deck, z}, top, 0.55f, 8);
        b.cylinder({11.0f, deck, z}, top + Vec3{1.5f, 0, 0}, 0.40f, 8);
    }
    const Vec3 hinge{-12.0f, deck + 1.0f, 0};
    const Vec3 tip = raised ? hinge + Vec3{-9.0f, 46.0f, 0} : hinge + Vec3{-46.0f, 0, 0};
    lattice(kit, hinge, tip, 3.4f, 0.32f, 14);
    lattice(kit, {-12.0f, deck + 1.0f, 0}, {28.0f, deck + 1.0f, 0}, 3.4f, 0.32f, 12);
    kit.use(Material::steel, {0.35f, 0.35f, 0.36f});
    for (const float z : {-1.5f, 1.5f}) {
        b.cylinder(top + Vec3{0, 0, z}, math::lerp(hinge, tip, 0.62f) + Vec3{0, 1.6f, z}, 0.16f, 4, false);
        b.cylinder(top + Vec3{0, 0, z}, math::lerp(hinge, tip, 0.97f) + Vec3{0, 1.6f, z}, 0.16f, 4, false);
        b.cylinder(top + Vec3{0, 0, z}, {26.0f, deck + 2.5f, z}, 0.16f, 4, false);
    }
    kit.use(Material::painted_metal, paint * 1.3f);
    b.box({16.0f, deck + 5.0f, 0}, {11.0f, 5.0f, 7.0f});
    kit.use(Material::painted_metal, {0.6f, 0.6f, 0.58f});
    b.box({-16.0f, deck - 3.0f, 2.6f}, {3.0f, 3.0f, 2.6f});
    kit.use(Material::polymer, {1.0f, 0.12f, 0.05f});
    b.glowing(35.0f);
    b.ball(top + Vec3{0, 1.2f, 0}, {0.5f, 0.5f, 0.5f}, 8);
    b.ball(tip + Vec3{0, 2.2f, 0}, {0.4f, 0.4f, 0.4f}, 8);
    b.glowing(0.0f);
    b.bevel = 0.006f;
    b.transform = math::identity();
}

void warehouse(Kit& kit, Vec3 base, Vec3 size, float turn, Rgb paint) {
    auto& b = kit.build;
    b.transform = math::translation(base) * math::rotation_y(turn);
    b.bevel = 0.0f;
    kit.use(Material::painted_metal, paint);
    const float x = size.x / 2;
    const float z = size.z / 2;
    b.corrugated({-x, 0, z}, {size.x, 0, 0}, {0, size.y, 0}, 0.9f, 0.10f);
    b.corrugated({x, 0, -z}, {-size.x, 0, 0}, {0, size.y, 0}, 0.9f, 0.10f);
    b.corrugated({x, 0, z}, {0, 0, -size.z}, {0, size.y, 0}, 0.9f, 0.10f);
    b.corrugated({-x, 0, -z}, {0, 0, size.z}, {0, size.y, 0}, 0.9f, 0.10f);
    const float ridge = size.y + size.z * 0.13f;
    kit.use(Material::painted_metal, paint * 0.7f);
    b.quad({-x - 0.4f, size.y, z + 0.4f}, {x + 0.4f, size.y, z + 0.4f}, {x + 0.4f, ridge, 0}, {-x - 0.4f, ridge, 0});
    b.quad({x + 0.4f, size.y, -z - 0.4f}, {-x - 0.4f, size.y, -z - 0.4f}, {-x - 0.4f, ridge, 0}, {x + 0.4f, ridge, 0});
    b.triangle({x, size.y, z}, {x, size.y, -z}, {x, ridge, 0});
    b.triangle({-x, size.y, -z}, {-x, size.y, z}, {-x, ridge, 0});
    // A band of windows, a few of them lit.
    const int panes = static_cast<int>(size.x / 3.2f);
    for (int i = 0; i < panes; ++i) {
        const float px = size.x * ((static_cast<float>(i) + 0.5f) / static_cast<float>(panes) - 0.5f);
        for (const float side : {-1.0f, 1.0f}) {
            const bool lit = kit.pick(4) == 0;
            kit.use(lit ? Material::polymer : Material::glass, lit ? Rgb{1.0f, 0.72f, 0.40f} : Rgb{});
            b.glowing(lit ? 2.5f : 0.0f);
            b.box({px, size.y * 0.72f, side * (z + 0.08f)}, {2.3f, 1.3f, 0.10f});
        }
    }
    b.glowing(0.0f);
    b.bevel = 0.006f;
    b.transform = math::identity();
}

void light_mast(Kit& kit, Vec3 base, Vec3 target, float height) {
    auto& b = kit.build;
    kit.use(Material::steel, {0.55f, 0.56f, 0.56f});
    b.cone(base, base + Vec3{0, height, 0}, 0.20f, 0.09f, 12);
    b.box(base + Vec3{0, height, 0}, {0.12f, 0.12f, 2.6f});
    for (const float z : {-1.0f, -0.35f, 0.35f, 1.0f}) {
        const std::size_t lamps = kit.look.lamps.size();
        kit.flood_lamp(base + Vec3{0.1f, height + 0.35f, z}, target + Vec3{0, 0, z * 4}, 0.42f, {1.0f, 0.82f, 0.58f}, 0.0f, false);
        kit.look.lamps.resize(lamps);  // too weak to matter while the sun is up
    }
}

void beyond_the_walls(Kit& kit) {
    auto& b = kit.build;
    // The quay, its edge and the sea.
    kit.use(Material::concrete, {0.8f, 0.8f, 0.8f});
    b.bevel = 0.0f;
    b.quad({-38, -0.01f, 400}, {-28.6f, -0.01f, 400}, {-28.6f, -0.01f, -400}, {-38, -0.01f, -400});
    b.quad({-38, 0.18f, 400}, {-37.4f, 0.18f, 400}, {-37.4f, 0.18f, -400}, {-38, 0.18f, -400});
    b.quad({-37.4f, 0, 400}, {-37.4f, 0, -400}, {-37.4f, 0.18f, -400}, {-37.4f, 0.18f, 400});
    kit.use(Material::glass, {}, 1.0f);
    for (int i = 0; i < 7; ++i) {  // larger pieces further out, to keep the waves in proportion
        const float from = -38.0f - 14.0f * (std::pow(3.0f, static_cast<float>(i)) - 1.0f);
        const float to = -38.0f - 14.0f * (std::pow(3.0f, static_cast<float>(i + 1)) - 1.0f);
        b.quad({to, -2.6f, 4500}, {from, -2.6f, 4500}, {from, -2.6f, -4500}, {to, -2.6f, -4500});
    }
    b.bevel = 0.006f;
    for (float z = -88; z <= 90; z += 16) {  // bollards
        kit.use(Material::steel, {0.10f, 0.10f, 0.11f});
        const Vec3 profile[] = {{0.0f, 0.0f, 0}, {0.30f, 0.0f, 0}, {0.24f, 0.10f, 0}, {0.17f, 0.32f, 0}, {0.20f, 0.44f, 0},
                                {0.30f, 0.50f, 0}, {0.28f, 0.58f, 0}, {0.0f, 0.62f, 0}};
        b.turned({-36.6f, 0, z}, profile, 18);
    }
    harbour_crane(kit, {-27, 0, 78}, rgb(0x9a3222), false, 1.0f);
    harbour_crane(kit, {-27, 0, 118}, rgb(0x9a3222), true, 1.0f);
    harbour_crane(kit, {-27, 0, -92}, rgb(0x2d5f86), false, 1.0f);
    harbour_crane(kit, {-27, 0, -190}, rgb(0x2d5f86), true, 1.0f);

    // A ship at anchor, far out.
    b.bevel = 0.0f;
    b.transform = math::translation({-420, -2.6f, -250}) * math::rotation_y(1.1f);
    kit.use(Material::painted_metal, rgb(0x3a1a18));
    const Vec3 hull[] = {{-95, 0, 0}, {88, 0, 0}, {104, 15, 0}, {-98, 13, 0}};
    b.extruded(hull, -13, 13);
    kit.use(Material::painted_metal, {0.55f, 0.55f, 0.52f});
    b.box({-72, 27, 0}, {14, 28, 24});
    b.box({-74, 45, 0}, {6, 8, 8});
    for (int i = 0; i < 9; ++i) {
        for (int layer = 0; layer < 2 + kit.pick(3); ++layer) {
            kit.use(Material::painted_metal, rgb(brands[static_cast<std::size_t>(kit.pick(8))].paint));
            b.box({-52.0f + 15.5f * static_cast<float>(i), 16.0f + 2.7f * static_cast<float>(layer), 0}, {13, 2.6f, 24});
        }
    }
    b.transform = math::identity();
    // Hills on the far shore and inland.
    const auto ridge = [&](Vec3 from, Vec3 to, float height, int seed) {
        const Vec3 inward = math::normalize(math::cross(to - from, {0, 1, 0}));
        kit.use(Material::concrete, {0.16f, 0.17f, 0.12f});
        constexpr int pieces = 60;
        const auto top = [&](int i) {
            const float t = static_cast<float>(i) / pieces;
            const auto s = static_cast<float>(seed);
            const float h = 0.5f + 0.28f * std::sin(t * 9.0f + s) + 0.16f * std::sin(t * 23.0f + s * 2.3f) + 0.06f * std::sin(t * 61.0f + s * 3.1f);
            return math::lerp(from, to, t) + Vec3{0, height * std::max(h, 0.05f) * std::sin(math::pi * std::clamp(t, 0.02f, 0.98f)), 0};
        };
        for (int i = 0; i < pieces; ++i) {
            const Vec3 a = top(i);
            const Vec3 c = top(i + 1);
            b.quad({a.x - inward.x * -160, -4, a.z - inward.z * -160}, {c.x - inward.x * -160, -4, c.z - inward.z * -160}, c, a);
        }
    };
    ridge({-3600, 0, -900}, {-2400, 0, -3400}, 330, 1);
    ridge({-2300, 0, 3300}, {-3700, 0, 700}, 240, 4);
    ridge({900, 0, -2600}, {2700, 0, -300}, 380, 7);
    ridge({2800, 0, -200}, {1200, 0, 2700}, 300, 11);

    // The rest of the port: ground, sheds, more containers, lamps.
    kit.use(Material::asphalt, {0.9f, 0.9f, 0.9f});
    b.quad({28.4f, -0.02f, 420}, {600, -0.02f, 420}, {600, -0.02f, -420}, {28.4f, -0.02f, -420});
    b.quad({-28.6f, -0.02f, -22.6f}, {28.4f, -0.02f, -22.6f}, {28.4f, -0.02f, -420}, {-28.6f, -0.02f, -420});
    b.quad({-28.6f, -0.02f, 420}, {28.4f, -0.02f, 420}, {28.4f, -0.02f, 22.6f}, {-28.6f, -0.02f, 22.6f});
    warehouse(kit, {92, 0, -34}, {58, 11, 34}, math::pi / 2, rgb(0x6d7a7c));
    warehouse(kit, {96, 0, 42}, {64, 13, 38}, math::pi / 2, rgb(0x7c6a52));
    warehouse(kit, {-2, 0, -74}, {70, 12, 30}, 0, rgb(0x59666b));
    warehouse(kit, {10, 0, 82}, {60, 10, 30}, 0, rgb(0x7a4a3a));
    for (const auto& [x, z, turn] : {std::array{-16.0f, -31.0f, 0.0f}, {-2.0f, -31.5f, 0.0f}, {13.0f, -30.5f, 0.0f}, {-9.0f, -34.6f, 0.0f},
                                     {6.0f, -34.6f, 0.0f}, {38.0f, -17.0f, 1.0f}, {38.4f, 16.0f, 1.0f}, {41.4f, -16.0f, 1.0f},
                                     {41.8f, 14.0f, 1.0f}, {-14.0f, 31.0f, 0.0f}, {2.0f, 31.0f, 0.0f}, {17.0f, 32.0f, 0.0f},
                                     {-6.0f, 34.6f, 0.0f}}) {
        const int layers = 2 + kit.pick(3);
        for (int layer = 0; layer < layers; ++layer) {
            const Rgb paint = rgb(brands[static_cast<std::size_t>(kit.pick(8))].paint);
            b.transform = math::translation({x + kit.between(-0.1f, 0.1f), 2.6f * static_cast<float>(layer), z}) *
                          math::rotation_y(turn * math::pi / 2);
            kit.use(Material::painted_metal, paint);
            for (const float side : {-1.0f, 1.0f}) {
                b.corrugated({-6.0f * side, 0.16f, 1.17f * side}, {12.0f * side, 0, 0}, {0, 2.36f, 0}, 0.4f, 0.036f);
                b.box({0, 0.08f, 1.19f * side}, {12.2f, 0.16f, 0.07f});
                b.box({0, 2.56f, 1.19f * side}, {12.2f, 0.08f, 0.07f});
                b.corrugated({6.0f * side, 0.16f, 1.12f * side}, {0, 0, -2.24f * side}, {0, 2.36f, 0}, 0.4f, 0.036f);
                for (const float end : {-1.0f, 1.0f}) {
                    b.box({6.03f * end, 1.3f, 1.16f * side}, {0.14f, 2.6f, 0.14f});
                }
            }
            b.quad({-6.1f, 2.58f, 1.2f}, {6.1f, 2.58f, 1.2f}, {6.1f, 2.58f, -1.2f}, {-6.1f, 2.58f, -1.2f});
        }
    }
    b.transform = math::identity();
    b.bevel = 0.006f;
    light_mast(kit, {30.5f, 0, -23.5f}, {0, 0, 0}, 13);
    light_mast(kit, {30.5f, 0, 23.5f}, {0, 0, 0}, 13);
    light_mast(kit, {-30.5f, 0, -23.5f}, {0, 0, 0}, 13);
    light_mast(kit, {-30.5f, 0, 23.5f}, {0, 0, 0}, 13);
    kit.use(Material::polymer, {0.012f, 0.012f, 0.012f});
    kit.cable({30.5f, 12.4f, -23.5f}, {30.5f, 12.2f, 23.5f}, 1.6f, 0.018f);
    kit.cable({-30.5f, 12.4f, -23.5f}, {30.5f, 12.4f, -23.5f}, 2.0f, 0.018f);
    kit.cable({-30.5f, 12.4f, 23.5f}, {30.5f, 12.4f, 23.5f}, 2.0f, 0.018f);
}

// ---- Smaller things ----

void on_the_walls(Kit& kit) {
    auto& b = kit.build;
    // North wall faces +z at z = -22, south wall faces -z at z = 22, east wall -x at x = 28.
    const auto pipe_run = [&](Vec3 from, Vec3 to, float radius, Rgb paint) {
        kit.use(Material::painted_metal, paint);
        b.cylinder(from, to, radius, 14, false);
        const Vec3 step = to - from;
        const int clamps = static_cast<int>(math::length(step) / 2.6f);
        for (int i = 0; i <= clamps; ++i) {
            const Vec3 p = from + step * ((static_cast<float>(i) + 0.3f) / (static_cast<float>(clamps) + 0.6f));
            kit.use(Material::steel, {0.5f, 0.5f, 0.5f});
            b.cylinder(p - math::normalize(step) * 0.02f, p + math::normalize(step) * 0.02f, radius * 1.18f, 14);
        }
    };
    b.attach(1, 4);
    pipe_run({-27.5f, 3.4f, -21.78f}, {27.5f, 3.4f, -21.78f}, 0.055f, rgb(0x6c7472));
    pipe_run({-27.5f, 3.62f, -21.80f}, {27.5f, 3.62f, -21.80f}, 0.034f, rgb(0x8c3a22));
    for (const float x : {-20.6f, -3.4f, 9.6f, 22.4f}) {  // down to the ground
        pipe_run({x, 0.2f, -21.80f}, {x, 3.4f, -21.80f}, 0.034f, rgb(0x6c7472));
        kit.use(Material::painted_metal, rgb(0x7b807d));
        b.box({x, 1.45f, -21.80f}, {0.34f, 0.46f, 0.18f});
        kit.use(Material::steel);
        b.box({x + 0.12f, 1.45f, -21.70f}, {0.025f, 0.07f, 0.02f});
    }
    b.attach(4, 1);
    pipe_run({27.80f, 3.3f, -21.5f}, {27.80f, 3.3f, -3.2f}, 0.055f, rgb(0x6c7472));
    pipe_run({27.80f, 3.3f, 3.2f}, {27.80f, 3.3f, 21.5f}, 0.055f, rgb(0x6c7472));
    b.detach();

    // Roller shutters and barred windows.
    const auto shutter = [&](Vec3 base, Vec3 right, int box, int face) {
        b.attach(box, face);
        const Vec3 out = math::cross(right, {0, 1, 0});
        b.transform = math::from_axes(right, {0, 1, 0}, out, base);
        kit.use(Material::concrete, {0.85f, 0.85f, 0.85f});
        b.box({0, 3.05f, 0.03f}, {4.0f, 0.30f, 0.16f});
        for (const float x : {-1.0f, 1.0f}) {
            kit.use(Material::steel, {0.35f, 0.36f, 0.37f});
            b.box({x * 1.82f, 1.45f, 0.05f}, {0.14f, 2.9f, 0.12f});
        }
        kit.use(Material::painted_metal, rgb(0x49616b));
        for (int i = 0; i < 24; ++i) {
            const float y = 0.06f + 0.12f * static_cast<float>(i);
            b.quad({-1.76f, y, 0.055f}, {1.76f, y, 0.055f}, {1.76f, y + 0.07f, 0.075f}, {-1.76f, y + 0.07f, 0.075f});
            b.quad({-1.76f, y + 0.07f, 0.075f}, {1.76f, y + 0.07f, 0.075f}, {1.76f, y + 0.12f, 0.055f}, {-1.76f, y + 0.12f, 0.055f});
        }
        kit.use(Material::steel, {0.3f, 0.3f, 0.3f});
        b.box({0, 0.05f, 0.07f}, {3.5f, 0.10f, 0.05f});
        b.transform = math::identity();
        b.detach();
    };
    shutter({-12.0f, 0, -22}, {1, 0, 0}, 1, 4);
    shutter({16.5f, 0, -22}, {1, 0, 0}, 1, 4);
    shutter({12.5f, 0, 22}, {-1, 0, 0}, 2, 5);
    const auto window = [&](Vec3 center, Vec3 right, int box, int face, bool lit) {
        b.attach(box, face);
        const Vec3 out = math::cross(right, {0, 1, 0});
        b.transform = math::from_axes(right, {0, 1, 0}, out, center);
        kit.use(Material::concrete, {0.9f, 0.88f, 0.85f});
        b.box({0, -0.68f, 0.04f}, {1.9f, 0.10f, 0.20f});
        b.box({0, 0.70f, 0.02f}, {1.9f, 0.16f, 0.12f});
        kit.use(lit ? Material::polymer : Material::glass, lit ? Rgb{1.0f, 0.70f, 0.36f} : Rgb{});
        b.glowing(lit ? 1.6f : 0.0f);
        b.box({0, 0, 0.004f}, {1.66f, 1.26f, 0.01f});
        b.glowing(0.0f);
        kit.use(Material::painted_metal, rgb(0x3b4244));
        for (const float x : {-0.80f, -0.27f, 0.27f, 0.80f}) {
            b.box({x, 0, 0.02f}, {0.045f, 1.26f, 0.035f});
        }
        for (const float y : {-0.61f, 0.0f, 0.61f}) {
            b.box({0, y, 0.02f}, {1.66f, 0.045f, 0.035f});
        }
        kit.use(Material::steel, {0.35f, 0.30f, 0.26f});
        for (int i = 0; i < 9; ++i) {
            b.cylinder({-0.72f + 0.18f * static_cast<float>(i), -0.62f, 0.10f}, {-0.72f + 0.18f * static_cast<float>(i), 0.64f, 0.10f}, 0.008f, 6, false);
        }
        b.transform = math::identity();
        b.detach();
    };
    int count = 0;
    for (const float x : {-24.6f, -6.4f, 5.4f, 26.0f}) {
        window({x, 2.45f, -22}, {1, 0, 0}, 1, 4, ++count % 3 == 0);
    }
    for (const float x : {-21.5f, -10.0f, 1.2f, 21.5f}) {
        window({x, 2.45f, 22}, {-1, 0, 0}, 2, 5, ++count % 3 == 0);
    }
    for (const float z : {-14.0f, -7.0f, 7.0f, 14.0f}) {
        window({28, 2.45f, z}, {0, 0, 1}, 4, 1, ++count % 3 == 0);
    }

    // Someone got here before you.
    const Patch warning = kit.words("DON'T LOOK BACK", 0x8c130c, 150, render::Painter::Face::plain);
    const Patch question = kit.words("LOOK FOR ITS SHADOW", 0xd8d2c2, 130, render::Painter::Face::plain);
    const Patch bay = kit.words("BAY 4", 0xe2ddcb, 200, render::Painter::Face::stencil);
    const Patch exit = kit.words("EXIT", 0xe2ddcb, 160);
    kit.stick(warning, {1.9f, 1.55f, -21.995f}, {1, 0.05f, 0}, {-0.05f, 1, 0}, 0.62f, 0.55f, {}, 1);
    kit.stick(question, {-15.8f, 1.6f, 21.995f}, {-1, -0.03f, 0}, {-0.03f, 1, 0}, 0.52f, 0.6f, {}, 2);
    kit.stick(bay, {8.6f, 3.0f, 21.995f}, {-1, 0, 0}, {0, 1, 0}, 0.75f, 0.7f, {}, 2);
    kit.stick(exit, {27.9f, 4.17f, 0}, {0, 0, 1}, {0, 1, 0}, 0.30f, 0.3f);
}

void on_the_ground(Kit& kit) {
    // Lines and numbers for the lorries, mostly worn away.
    const Patch line = kit.drawing("yellow line", 256, 16, [](render::Painter& sheet, int x, int y) { sheet.rectangle(x, y, 256, 16, {0xc79a2a, 1.0f}); });
    const Patch white = kit.drawing("white line", 256, 16, [](render::Painter& sheet, int x, int y) { sheet.rectangle(x, y, 256, 16, {0xc8c6bc, 1.0f}); });
    const Patch zebra = kit.drawing("zebra", 256, 128, [](render::Painter& sheet, int x, int y) {
        for (int i = 0; i < 8; ++i) {
            sheet.rectangle(x + i * 32, y, 17, 128, {0xc8c6bc, 1.0f});
        }
    });
    const auto stripe = [&](const Patch& paint, Vec3 from, Vec3 to, float width, float wear) {
        // Long lines in pieces, so the paint keeps its proportions.
        const Vec3 along = to - from;
        const float length = math::length(along);
        const Vec3 x = along * (1.0f / length);
        const Vec3 up = math::cross({0, 1, 0}, x);
        const float piece = width * paint.shape;
        for (float at = 0; at < length - 0.01f; at += piece) {
            kit.stick(paint, from + x * (at + piece / 2), x, up, width, wear, {}, 0);
        }
    };
    stripe(line, {-26, 0, -3.6f}, {4, 0, -3.6f}, 0.13f, 0.8f);
    stripe(line, {-26, 0, 3.8f}, {-7, 0, 3.8f}, 0.13f, 0.8f);
    stripe(line, {15, 0, 4.9f}, {27, 0, 4.9f}, 0.13f, 0.8f);
    stripe(line, {15, 0, -4.9f}, {27, 0, -4.9f}, 0.13f, 0.8f);
    stripe(line, {-26.5f, 0, -12.4f}, {-3.6f, 0, -12.4f}, 0.13f, 0.85f);
    stripe(line, {-24, 0, 12.6f}, {-8, 0, 12.6f}, 0.13f, 0.85f);
    stripe(white, {10.0f, 0, 1.0f}, {10.0f, 0, 3.6f}, 0.10f, 0.6f);
    stripe(white, {14.0f, 0, 3.6f}, {14.0f, 0, 1.0f}, 0.10f, 0.6f);
    stripe(white, {10.0f, 0, 3.6f}, {14.0f, 0, 3.6f}, 0.10f, 0.6f);
    kit.stick(zebra, {24.6f, 0, 0}, {0, 0, 1}, {1, 0, 0}, 2.6f, 0.7f, {}, 0);
    static constexpr const char* bays[] = {"A 01", "A 02", "A 03", "B 07", "B 08", "B 09", "C 12", "C 13", "D 21"};
    const std::array<Vec3, 9> places{{{-17, 0, -13.0f}, {-2, 0, -13.1f}, {14.6f, 0, -14.0f}, {-11.8f, 0, 2.0f}, {-18, 0, 4.6f}, {-3.0f, 0, 9},
                                      {13.2f, 0, 8.6f}, {-17, 0, 13.0f}, {4, 0, 15.1f}}};
    for (std::size_t i = 0; i < places.size(); ++i) {
        const Patch number = kit.words(bays[i], 0xc8c6bc, 100);
        kit.stick(number, places[i], {0, 0, -1}, {-1, 0, 0}, 0.62f, 0.85f, {}, 0);
    }
    const Patch clear = kit.words("KEEP CLEAR", 0xc79a2a, 110);
    kit.stick(clear, {12, 0, 4.15f}, {1, 0, 0}, {0, 0, -1}, 0.55f, 0.6f, {}, 0);
    const Patch arrow = kit.drawing("arrow", 140, 260, [](render::Painter& sheet, int x, int y) {
        sheet.triangle(static_cast<float>(x) + 70, static_cast<float>(y) + 4, static_cast<float>(x) + 134, static_cast<float>(y) + 104,
                       static_cast<float>(x) + 6, static_cast<float>(y) + 104, {0xc8c6bc, 1.0f});
        sheet.rectangle(x + 52, y + 100, 36, 156, {0xc8c6bc, 1.0f});
    });
    for (const float x : {-16.0f, -2.0f, 19.5f}) {
        kit.stick(arrow, {x, 0, x < 0 ? 0.6f : 0.0f}, {0, 0, 1}, {1, 0, 0}, 2.4f, 0.8f, {}, 0);
    }
    const Patch oil = kit.drawing("oil", 256, 256, [&](render::Painter& sheet, int x, int y) {
        for (int i = 0; i < 26; ++i) {
            const float a = kit.between(0, 6.28f);
            const float d = kit.between(0, 58);
            const float r = kit.between(14, 58) * (1.0f - d / 90.0f);
            sheet.disc(static_cast<float>(x) + 128 + d * std::cos(a), static_cast<float>(y) + 128 + d * std::sin(a), r, {0x0a0908, 0.16f});
        }
    });
    for (int i = 0; i < 16; ++i) {
        const float a = kit.between(0, 6.28f);
        kit.stick(oil, {kit.between(-24, 25), 0, kit.between(-19, 19)}, {std::cos(a), 0, std::sin(a)}, {std::sin(a), 0, -std::cos(a)},
                  kit.between(0.8f, 2.6f), 0.35f, {}, 0);
    }
    // Drains and covers let into the asphalt.
    auto& b = kit.build;
    b.attach(0, 2);
    for (const auto& [x, z] : {std::pair{-20.5f, 1.8f}, {-0.4f, 1.6f}, {16.2f, -0.4f}, {-13.6f, -9.6f}, {21.0f, 6.6f}, {-9.4f, 17.6f}}) {
        kit.use(Material::steel, {0.42f, 0.40f, 0.38f});
        b.cylinder({x, -0.02f, z}, {x, 0.006f, z}, 0.36f, 28);
        b.tint = {0.20f, 0.19f, 0.18f};
        for (int i = -2; i <= 2; ++i) {
            const float w = 0.50f - 0.09f * std::abs(static_cast<float>(i));
            b.box({x, 0.007f, z + 0.115f * static_cast<float>(i)}, {w, 0.004f, 0.035f});
        }
    }
    for (const float x : {-21.0f, -6.0f, 5.0f, 23.0f}) {
        kit.use(Material::steel, {0.35f, 0.33f, 0.31f});
        b.box({x, 0.0f, 0.2f}, {0.42f, 0.014f, 0.62f});
        b.tint = {0.004f, 0.004f, 0.004f};
        for (int i = 0; i < 9; ++i) {
            b.box({x, 0.008f, -0.05f + 0.062f * static_cast<float>(i)}, {0.32f, 0.003f, 0.028f});
        }
    }
    b.detach();
    rubbish(kit, {-27.6f, 0, -21.6f}, {27.6f, 0, 21.6f}, 150);
}

void on_top_of_containers(Kit& kit) {
    // Nobody walks up here much, so there is room for clutter.
    pallet(kit, {-18.6f, 2.6f, -15.2f}, 0.3f);
    pallet(kit, {-18.5f, 2.75f, -15.1f}, 0.5f);
    oil_drum(kit, {-14.0f, 2.6f, -15.3f}, rgb(0x27466b), 1.0f);
    oil_drum(kit, {-13.3f, 2.6f, -14.8f}, rgb(0x8a2f1f), 2.0f);
    oil_drum(kit, {17.6f, 2.6f, 10.7f}, rgb(0x355a3a), 0.4f);
    pallet(kit, {11.0f, 2.6f, 10.4f}, 1.2f);
    oil_drum(kit, {-5.0f, 2.6f, 13.6f}, rgb(0x8a2f1f), 0.2f);
}

}  // namespace

void shipping_container(Kit& kit, int box, int brand) { container(kit, box, brand); }
void big_shed(Kit& kit, Vec3 base, Vec3 size, float turn, Rgb paint) { warehouse(kit, base, size, turn, paint); }

render::LevelLook yard_look() {
    Kit kit(sim::levels()[0], 11);
    render::LevelLook& look = kit.look;
    look.weather = render::Weather::sunset;
    look.high.y = 7.0f;
    look.sun_color = Rgb{1.0f, 0.63f, 0.34f} * 11.0f;
    look.mirror_point = {-4.0f, 3.2f, 0.6f};
    look.haze = {0.96f, 0.93f, 0.90f};
    look.haze_density = 0.0042f;
    look.wetness = 0.40f;
    look.exposure = 0.80f;

    // The ground, in squares so that far ones can be skipped.
    kit.build.attach(0, 2);
    kit.build.bevel = 0.0f;
    kit.use(Material::asphalt);
    kit.build.align_texture();
    for (float x = -29; x < 29; x += 14.5f) {
        for (float z = -23; z < 23; z += 11.5f) {
            kit.build.quad({x, 0, z + 11.5f}, {x + 14.5f, 0, z + 11.5f}, {x + 14.5f, 0, z}, {x, 0, z});
        }
    }
    kit.build.detach();
    kit.build.bevel = 0.006f;

    brick_wall(kit, 1, {0, 0, 1}, 0);
    brick_wall(kit, 2, {0, 0, -1}, 0);
    harbour_fence(kit, 3);
    brick_wall(kit, 4, {-1, 0, 0}, 5.0f);
    // An order without neighbours that look alike.
    constexpr std::array order{3, 1, 6, 0, 4, 2, 5, 7, 3, 2, 1, 6, 0, 7, 4, 5, 2, 3, 1, 0, 6, 4};
    std::size_t containers = 0;
    for (std::size_t i = 0; i < kit.level.boxes.size(); ++i) {
        const int box = static_cast<int>(i);
        switch (kit.level.boxes[i].prop) {
            case sim::Prop::container: container(kit, box, order[containers++ % order.size()] + 8 * box); break;
            case sim::Prop::crate: wooden_crate(kit, box); break;
            case sim::Prop::barrier: concrete_barrier(kit, box); break;
            case sim::Prop::generator: generator(kit, box); break;
            default: break;
        }
    }
    on_the_walls(kit);
    on_the_ground(kit);
    on_top_of_containers(kit);
    beyond_the_walls(kit);
    return kit.finish();
}

}  // namespace client
