// Level 4: an airfield in the desert, late in the morning. A cargo plane has come down
// on its belly on the runway.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "kit.hpp"
#include "looks.hpp"

namespace client {
namespace {

using math::Mat4;
using sim::Prop;

const Rgb sand{1.38f, 0.84f, 0.50f};  // on top of the grey of the concrete texture
const Rgb hull = rgb(0xd9dad4);
const Rgb livery = rgb(0xc8561c);

const render::SolidBox& solid_of(const Kit& kit, int box) { return kit.look.boxes[static_cast<std::size_t>(box)]; }

// Flat ground in squares, so that far ones can be skipped.
void ground(Kit& kit, float x0, float z0, float x1, float z1, float y, float step) {
    const int across = std::max(1, static_cast<int>(std::ceil((x1 - x0) / step)));
    const int deep = std::max(1, static_cast<int>(std::ceil((z1 - z0) / step)));
    const float w = (x1 - x0) / static_cast<float>(across);
    const float d = (z1 - z0) / static_cast<float>(deep);
    for (int i = 0; i < across; ++i) {
        for (int k = 0; k < deep; ++k) {
            const float x = x0 + w * static_cast<float>(i);
            const float z = z0 + d * static_cast<float>(k);
            kit.build.quad({x, y, z + d}, {x + w, y, z + d}, {x + w, y, z}, {x, y, z});
        }
    }
}

void on_the_ground(Kit& kit) {
    auto& b = kit.build;
    b.bevel = 0.0f;
    b.attach(0, 2);
    b.align_texture();
    kit.use(Material::concrete, sand);
    ground(kit, -53, 10.5f, 53, 39, 0, 13.5f);
    ground(kit, -53, -39, 53, -18, 0, 13.5f);
    ground(kit, -53, -18, -40, -6.5f, 0, 13.0f);
    ground(kit, 32, -18, 53, -6.5f, 0, 13.0f);
    kit.use(Material::concrete, {1.12f, 1.06f, 0.96f});
    ground(kit, -40, -18, 32, -6.5f, 0, 12.0f);
    kit.use(Material::asphalt);
    ground(kit, -53, -6.5f, 53, 10.5f, 0, 14.0f);
    // Floors of the hangars, and joints between the slabs in front of them.
    kit.use(Material::concrete, {1.05f, 1.02f, 0.96f});
    for (const float x : {-26.0f, 18.0f}) {
        ground(kit, x - 11.6f, -34.8f, x + 11.6f, -18.0f, 0.012f, 12.0f);
    }
    kit.use(Material::polymer, {0.05f, 0.045f, 0.04f});
    for (float x = -34; x < 32; x += 6) {
        b.box({x, 0.001f, -12.25f}, {0.035f, 0.006f, 11.5f});
    }
    b.box({-4, 0.001f, -12.25f}, {72.0f, 0.006f, 0.035f});
    b.detach();
    b.bevel = 0.006f;

    const Patch white = kit.drawing("white line", 256, 16, [](render::Painter& sheet, int x, int y) { sheet.rectangle(x, y, 256, 16, {0xe6e3d8, 1.0f}); });
    const Patch yellow = kit.drawing("yellow line", 256, 16, [](render::Painter& sheet, int x, int y) { sheet.rectangle(x, y, 256, 16, {0xd9a21e, 1.0f}); });
    const auto stripe = [&](const Patch& paint, Vec3 from, Vec3 to, float width, float wear) {
        const Vec3 along = to - from;
        const float length = math::length(along);
        const Vec3 x = along * (1.0f / length);
        const Vec3 up = math::cross({0, 1, 0}, x);
        const float piece = width * paint.shape;
        for (float at = 0; at < length - 0.01f; at += piece) {
            const float here = std::min(piece, length - at);
            kit.stick(paint.part(here / piece), from + x * (at + here / 2), x, up, width, wear, {}, 0);
        }
    };
    for (const float z : {-5.7f, 9.7f}) {
        stripe(white, {-52, 0, z}, {52, 0, z}, 0.45f, 0.45f);
    }
    for (const float x : {-31.0f, -19.0f, 25.0f, 37.0f}) {
        stripe(white, {x, 0, 2}, {x + 7.0f, 0, 2}, 0.5f, 0.45f);
    }
    for (int i = 0; i < 8; ++i) {
        const float z = -4.3f + 1.75f * static_cast<float>(i) + (i > 3 ? 0.35f : 0.0f);
        stripe(white, {44, 0, z}, {51, 0, z}, 0.85f, 0.5f);
        stripe(white, {-51.5f, 0, z}, {-46, 0, z}, 0.85f, 0.5f);
    }
    const Patch number = kit.words("27", 0xe6e3d8, 170);
    kit.stick(number, {40.0f, 0, 6.2f}, {0, 0, -1}, {-1, 0, 0}, 4.2f, 0.45f, {}, 0);
    const Patch other = kit.words("09", 0xe6e3d8, 170);
    kit.stick(other, {-41.5f, 0, -2.2f}, {0, 0, 1}, {1, 0, 0}, 4.2f, 0.45f, {}, 0);
    // Yellow lines lead from the hangars to the runway.
    for (const float x : {-26.0f, 18.0f}) {
        stripe(yellow, {x, 0, -20.0f}, {x, 0, -6.4f}, 0.16f, 0.35f);
    }
    stripe(yellow, {-39.5f, 0, -8.2f}, {31.5f, 0, -8.2f}, 0.16f, 0.35f);

    // Where the plane slid, and where oil has dripped.
    const Patch skid = kit.drawing("skid", 384, 40, [&](render::Painter& sheet, int x, int y) {
        for (int i = 0; i < 90; ++i) {
            const int at = kit.pick(340);
            sheet.rectangle(x + at, y + kit.pick(32), 30 + kit.pick(30), 2 + kit.pick(6), {0x0b0a09, 0.28f});
        }
    });
    for (const float z : {-0.2f, 1.2f, 2.9f, 4.4f}) {
        for (float x = -50; x < -13; x += 9.4f) {
            kit.stick(skid, {x + 4.7f, 0, z + 0.02f * x}, {1, 0, 0.02f}, {0.02f, 0, -1}, 0.9f, 0.25f, {}, 0);
        }
    }
    const Patch oil = kit.drawing("oil", 256, 256, [&](render::Painter& sheet, int x, int y) {
        for (int i = 0; i < 26; ++i) {
            const float a = kit.between(0, 6.28f);
            const float d = kit.between(0, 58);
            const float r = kit.between(14, 58) * (1.0f - d / 90.0f);
            sheet.disc(static_cast<float>(x) + 128 + d * std::cos(a), static_cast<float>(y) + 128 + d * std::sin(a), r, {0x14100c, 0.14f});
        }
    });
    for (const auto& [x, z, size] : {std::array{7.0f, -6.0f, 3.0f}, {6.4f, 10.2f, 2.6f}, {-26.0f, -22.0f, 2.2f}, {19.0f, -24.0f, 2.8f}, {28.0f, 7.4f, 2.0f}, {-27.0f, -7.0f, 2.2f}}) {
        kit.stick(oil, {x, 0.012f, z}, {1, 0, 0}, {0, 0, -1}, size, 0.2f, {}, 0);
    }
    // Sand blown across everything flat.
    const Patch drift = kit.drawing("drift", 384, 192, [&](render::Painter& sheet, int x, int y) {
        for (int i = 0; i < 60; ++i) {
            const float r = kit.between(16, 60);
            sheet.disc(static_cast<float>(x) + kit.between(64, 320), static_cast<float>(y) + kit.between(62, 130), r, {0xc9a878, 0.07f});
        }
    });
    for (int i = 0; i < 46; ++i) {
        const float a = kit.between(-0.4f, 0.4f);
        kit.stick(drift, {kit.between(-49, 49), 0.0f, kit.between(-17.5f, 10.4f)}, {std::cos(a), 0, std::sin(a)}, {std::sin(a), 0, -std::cos(a)},
                  kit.between(1.8f, 5.0f), 0.0f, {}, 0);
    }
    rubbish(kit, {-51, 0, -37}, {51, 0, 37}, 110);
    // Stones and dry grass at the edges.
    for (int i = 0; i < 240; ++i) {
        const float x = kit.between(-51.5f, 51.5f);
        const float z = kit.pick(2) ? kit.between(11.5f, 37.5f) : kit.between(-37.5f, -35.6f);
        b.attach(0, 2);
        const bool inside = std::any_of(kit.level.boxes.begin() + 1, kit.level.boxes.end(), [&](const sim::LevelBox& box) {
            return std::abs(box.box.center.x - x) < box.box.half.x + 0.3f && std::abs(box.box.center.z - z) < box.box.half.z + 0.3f;
        });
        if (inside) {
            continue;
        }
        if (i % 3 != 0) {
            kit.use(Material::concrete, sand * kit.between(0.55f, 0.85f));
            const float r = kit.between(0.03f, 0.13f);
            b.ball({x, r * 0.3f, z}, {r * 1.3f, r * 0.8f, r}, 7);
        } else {
            for (int k = 0; k < 14; ++k) {
                kit.use(Material::fabric, rgb(0xa08a4c) * kit.between(0.7f, 1.2f));
                const Vec3 root{x + kit.between(-0.12f, 0.12f), 0, z + kit.between(-0.12f, 0.12f)};
                b.cone(root, root + Vec3{kit.between(-0.16f, 0.16f), kit.between(0.14f, 0.42f), kit.between(-0.16f, 0.16f)}, 0.006f, 0.001f, 4, false);
            }
        }
    }
    b.detach();
}

// Wire mesh between steel posts, from one corner to the next. The inside is to the
// right when walking along it.
void chain_fence(Kit& kit, Vec3 from, Vec3 to) {
    auto& b = kit.build;
    const float length = math::length(to - from);
    const Vec3 along = (to - from) * (1.0f / length);
    b.transform = math::from_axes(along, {0, 1, 0}, math::cross(along, {0, 1, 0}), from);
    constexpr float tall = 3.2f;
    const int fields = static_cast<int>(length / 3.0f);
    const float step = length / static_cast<float>(fields);
    for (int i = 0; i <= fields; ++i) {
        const float x = step * static_cast<float>(i);
        kit.use(Material::steel, {0.62f, 0.60f, 0.56f});
        b.cylinder({x, 0, 0}, {x, tall, 0}, 0.034f, 9);
        b.cylinder({x, tall, 0}, {x, tall + 0.38f, 0.34f}, 0.018f, 6);
        if (i == fields) {
            break;
        }
        kit.use(Material::wire);
        b.align_texture();
        b.quad({x, 0.05f, 0}, {x + step, 0.05f, 0}, {x + step, tall, 0}, {x, tall, 0});
    }
    kit.use(Material::steel, {0.62f, 0.60f, 0.56f});
    b.cylinder({0, tall, 0}, {length, tall, 0}, 0.021f, 8);
    kit.use(Material::steel, {0.45f, 0.42f, 0.38f});
    for (const float t : {0.33f, 0.66f, 1.0f}) {
        b.cylinder({0, tall + 0.38f * t, 0.34f * t}, {length, tall + 0.38f * t, 0.34f * t}, 0.004f, 4, false);
    }
    b.transform = math::identity();
}

void sandbags(Kit& kit, int box) {
    const render::SolidBox solid = solid_of(kit, box);
    const bool along_z = solid.half.z > solid.half.x;
    const float length = std::max(solid.half.x, solid.half.z) * 2;
    auto& b = kit.build;
    b.transform = math::translation(solid.center - Vec3{0, solid.half.y, 0}) * math::rotation_y(along_z ? math::pi / 2 : 0.0f);
    b.attach(box);
    constexpr float bag = 0.58f;
    constexpr int rows = 6;
    for (int row = 0; row < rows; ++row) {
        const float y = 0.10f + 0.182f * static_cast<float>(row);
        const float shift = row % 2 ? bag / 2 : 0.0f;
        for (const float z : {-0.22f, 0.22f}) {
            for (float x = -length / 2 + bag / 2 + shift; x < length / 2 - 0.1f; x += bag) {
                kit.use(Material::fabric, rgb(0xa98f64) * kit.between(0.82f, 1.10f), 0.75f + 0.05f * static_cast<float>(row));
                b.ball({x + kit.between(-0.02f, 0.02f), y, z * (1.0f - 0.03f * static_cast<float>(row)) + kit.between(-0.02f, 0.02f)}, {bag * 0.54f, 0.118f, 0.235f}, 10);
            }
        }
    }
    b.transform = math::identity();
    b.detach();
}

void hangar(Kit& kit, float x, int number) {
    auto& b = kit.build;
    const Rgb paint = number == 1 ? rgb(0x7f9aa0) : rgb(0xa9a48e);
    constexpr float tall = 7.0f;
    // A vault over the flat ceiling, with its two ends closed.
    constexpr int pieces = 14;
    const auto rib = [&](int i) {
        const float t = static_cast<float>(i) / pieces;
        const float a = math::pi * t;
        return Vec3{x - 12.4f * std::cos(a), tall + 0.35f + 3.0f * std::sin(a), 0};
    };
    b.bevel = 0.0f;
    b.detach();
    for (int i = 0; i < pieces; ++i) {
        const Vec3 p = rib(i);
        const Vec3 q = rib(i + 1);
        kit.use(Material::painted_metal, paint * (i % 2 ? 0.80f : 0.86f));
        b.quad({p.x, p.y, -18.2f}, {q.x, q.y, -18.2f}, {q.x, q.y, -35.6f}, {p.x, p.y, -35.6f});
        kit.use(Material::painted_metal, paint);
        b.triangle({q.x, q.y, -18.75f}, {p.x, p.y, -18.75f}, {x, tall + 0.3f, -18.75f});
        b.triangle({p.x, p.y, -35.25f}, {q.x, q.y, -35.25f}, {x, tall + 0.3f, -35.25f});
    }
    kit.use(Material::painted_metal, paint * 0.7f);
    b.bevel = 0.01f;
    b.box({x, tall + 0.25f, -18.6f}, {25.2f, 0.5f, 0.5f});

    // Steel beams under the ceiling and against the walls.
    kit.use(Material::painted_metal, rgb(0x8d3b22));
    for (const float z : {-20.4f, -24.0f, -27.2f, -30.6f, -34.2f}) {
        b.box({x, tall - 0.18f, z}, {23.2f, 0.30f, 0.14f});
        b.box({x, tall - 0.62f, z}, {23.2f, 0.07f, 0.10f});
        for (int i = 0; i < 12; ++i) {
            const float from = x - 11.6f + 1.93f * static_cast<float>(i);
            b.cylinder({from, tall - (i % 2 ? 0.32f : 0.60f), z}, {from + 1.93f, tall - (i % 2 ? 0.60f : 0.32f), z}, 0.025f, 6, false);
        }
        if (std::abs(z + 27.2f) > 1.0f) {
            for (const float side : {-1.0f, 1.0f}) {
                b.box({x + side * 11.5f, tall / 2, z}, {0.18f, tall, 0.14f});
            }
        }
    }
    // Lamps that nobody has switched off.
    for (const float dx : {-6.5f, 0.0f, 6.5f}) {
        for (const float z : {-22.2f, -28.9f}) {
            kit.strip_lamp({x + dx, tall - 0.75f, z}, {1, 0, 0}, {0, -1, 0}, 2.4f, {1.0f, 0.95f, 0.86f}, 420.0f, false);
        }
    }
    const Patch name = kit.words("HANGAR " + std::to_string(number), 0xf2efe4, 120);
    kit.stick(name, {x, 6.2f, -18.795f}, {1, 0, 0}, {0, 1, 0}, 1.15f, 0.3f);
    const Patch big = kit.words(std::to_string(number), 0xf2efe4, 170);
    for (const float side : {-1.0f, 1.0f}) {
        kit.stick(big, {x + side * 9.5f, 3.4f, -18.735f}, {1, 0, 0}, {0, 1, 0}, 2.6f, 0.4f);
    }
}

// A wall or ceiling of ribbed sheet, seen from both sides.
void hangar_sheet(Kit& kit, int box) {
    const render::SolidBox solid = solid_of(kit, box);
    auto& b = kit.build;
    const Rgb paint = solid.center.x < -4 ? rgb(0x7f9aa0) : rgb(0xa9a48e);
    const Vec3 low = solid.center - solid.half;
    const Vec3 size = solid.half * 2.0f;
    b.attach(box);
    b.bevel = 0.0f;
    if (solid.half.y < 0.3f) {
        kit.use(Material::painted_metal, paint * 0.95f);
        b.quad({low.x, low.y, low.z}, {low.x + size.x, low.y, low.z}, {low.x + size.x, low.y, low.z + size.z}, {low.x, low.y, low.z + size.z});
        b.detach();
        return;
    }
    kit.use(Material::painted_metal, paint);
    constexpr float depth = 0.045f;
    if (solid.half.z < 0.3f) {
        b.corrugated({low.x, low.y, low.z + size.z - depth}, {size.x, 0, 0}, {0, size.y, 0}, 0.36f, depth);
        b.corrugated({low.x + size.x, low.y, low.z + depth}, {-size.x, 0, 0}, {0, size.y, 0}, 0.36f, depth);
    } else {
        b.corrugated({low.x + size.x - depth, low.y, low.z + size.z}, {0, 0, -size.z}, {0, size.y, 0}, 0.36f, depth);
        b.corrugated({low.x + depth, low.y, low.z}, {0, 0, size.z}, {0, size.y, 0}, 0.36f, depth);
    }
    // Frames round the openings.
    kit.use(Material::painted_metal, rgb(0x4a4d4c));
    const bool along_x = solid.half.z < 0.3f;
    for (const float end : {-1.0f, 1.0f}) {
        const Vec3 at = solid.center + (along_x ? Vec3{end * solid.half.x, 0, 0} : Vec3{0, 0, end * solid.half.z});
        b.box(at, {along_x ? 0.10f : 0.44f, size.y, along_x ? 0.44f : 0.10f});
    }
    if (low.y > 1.0f) {
        b.box({solid.center.x, low.y, solid.center.z}, {along_x ? size.x : 0.44f, 0.10f, along_x ? 0.44f : size.z});
    }
    b.detach();
}

// ---- The plane ----

constexpr float plane_z = 2.0f;
constexpr int ring_points = 44;

// A point of its cross-section: 0 at the middle of the belly, going round over the
// side towards +z, the back and the other side.
Vec3 ring(float t, float half_width, float low, float high) {
    const float a = 2.0f * math::pi * t;
    const auto bent = [](float x) { return std::copysign(std::pow(std::abs(x), 2.0f / 3.4f), x); };
    return {0, (low + high) / 2 - (high - low) / 2 * bent(std::cos(a)), half_width * bent(std::sin(a))};
}

struct Slice {
    float x, half_width, low, high;
};
// The skin between two slices, as far as `wanted` agrees with the height.
template <typename Wanted>
void skin(Kit& kit, Slice from, Slice to, Wanted wanted) {
    for (int i = 0; i < ring_points; ++i) {
        const float t0 = static_cast<float>(i) / ring_points;
        const float t1 = static_cast<float>(i + 1) / ring_points;
        const Vec3 a = ring(t0, from.half_width, from.low, from.high) + Vec3{from.x, 0, plane_z};
        const Vec3 d = ring(t1, from.half_width, from.low, from.high) + Vec3{from.x, 0, plane_z};
        const Vec3 b = ring(t0, to.half_width, to.low, to.high) + Vec3{to.x, 0, plane_z};
        const Vec3 c = ring(t1, to.half_width, to.low, to.high) + Vec3{to.x, 0, plane_z};
        if (wanted((a.y + d.y) / 2)) {
            kit.build.quad(a, b, c, d);
        }
    }
}

void plane_body(Kit& kit, const std::vector<int>& sides, int roof, int floor, int nose) {
    auto& b = kit.build;
    const auto all = [](float) { return true; };
    constexpr Slice front{16.0f, 2.52f, 0.0f, 4.75f};
    b.bevel = 0.0f;
    b.align_texture();

    // The back and the belly in one piece each; the sides stop at the doors.
    for (float x = -12; x < 16; x += 4) {
        kit.use(Material::painted_metal, hull);
        b.attach(roof);
        skin(kit, {x, 2.52f, 0, 4.75f}, {x + 4, 2.52f, 0, 4.75f}, [](float y) { return y > 3.4f; });
        kit.use(Material::painted_metal, rgb(0x7c8285), 0.7f);
        b.attach(floor);
        skin(kit, {x, 2.52f, 0, 4.75f}, {x + 4, 2.52f, 0, 4.75f}, [](float y) { return y < 0.45f; });
    }
    for (const int box : sides) {
        const render::SolidBox solid = solid_of(kit, box);
        const float x0 = solid.center.x - solid.half.x;
        const float x1 = solid.center.x + solid.half.x;
        const float out = solid.center.z > plane_z ? 1.0f : -1.0f;
        const Vec3 right{out, 0, 0};
        b.attach(box);
        const auto panel = [&](float low, float high, Rgb paint) {
            kit.use(Material::painted_metal, paint);
            const float z = plane_z + out * 2.515f;
            const float l = out > 0 ? x0 : x1;
            const float r = out > 0 ? x1 : x0;
            b.quad({l, low, z}, {r, low, z}, {r, high, z}, {l, high, z});
        };
        panel(0.38f, 1.35f, rgb(0x7c8285));
        panel(1.35f, 1.75f, livery);
        panel(1.75f, 3.42f, hull);
        // Inside: bare metal with ribs, and canvas seats folded against it.
        kit.use(Material::painted_metal, rgb(0x8f9a8c));
        const float zi = plane_z + out * 2.2f;
        const float l = out > 0 ? x1 : x0;
        const float r = out > 0 ? x0 : x1;
        b.quad({l, 0.4f, zi}, {r, 0.4f, zi}, {r, 3.4f, zi}, {l, 3.4f, zi});
        for (float x = x0 + 0.1f; x <= x1; x += 0.98f) {
            b.box({x, 1.9f, zi - out * 0.05f}, {0.07f, 3.0f, 0.10f});
        }
        for (const float y : {1.0f, 2.35f}) {
            b.box({(x0 + x1) / 2, y, zi - out * 0.04f}, {x1 - x0, 0.05f, 0.06f});
        }
        for (float x = x0 + 0.7f; x < x1 - 0.5f; x += 0.98f) {
            kit.use(Material::fabric, rgb(0xb5482a));
            b.box({x, 0.86f, zi - out * 0.20f}, {0.62f, 0.05f, 0.34f});
            b.box({x, 1.22f, zi - out * 0.10f}, {0.62f, 0.62f, 0.05f});
            kit.use(Material::steel, {0.6f, 0.6f, 0.6f});
            b.cylinder({x - 0.31f, 0.86f, zi - out * 0.36f}, {x + 0.31f, 0.86f, zi - out * 0.36f}, 0.014f, 6);
        }
        // Door frames.
        kit.use(Material::painted_metal, rgb(0xd9a21e));
        for (const float x : {x0, x1}) {
            if (x > -11.9f && x < 15.9f) {
                b.box({x, 1.9f, plane_z + out * 2.36f}, {0.09f, 3.0f, 0.36f});
            }
        }
        // Windows and rivets.
        for (float x = x0 + 1.0f; x < x1 - 0.6f; x += 1.96f) {
            const Vec3 at{x, 2.45f, plane_z + out * 2.515f};
            kit.use(Material::steel, {0.55f, 0.55f, 0.55f});
            b.cylinder(at, at + Vec3{0, 0, out * 0.018f}, 0.24f, 22);
            kit.use(Material::glass, {});
            b.cylinder(at, at + Vec3{0, 0, out * 0.024f}, 0.19f, 22);
        }
        kit.use(Material::steel, {0.42f, 0.42f, 0.42f});
        for (float x = x0; x < x1; x += 2.0f) {
            b.box({x, 1.9f, plane_z + out * 2.516f}, {0.012f, 3.0f, 0.005f});
        }
        if (x1 - x0 > 10.0f) {
            const Patch name = kit.words("MERIDIAN AIR CARGO", 0x2a3f55, 105);
            kit.stick(name, {1.0f, 3.03f, plane_z + out * 2.522f}, right, {0, 1, 0}, 0.62f, 0.15f, {}, box);
        } else if (x1 > 15.0f) {
            const Patch code = kit.words("N417MC", 0x2a3f55, 90);
            kit.stick(code, {12.4f, 3.03f, plane_z + out * 2.522f}, right, {0, 1, 0}, 0.5f, 0.15f, {}, box);
        }
    }

    // Floor and ceiling inside, with rails for the freight.
    b.attach(floor);
    kit.use(Material::steel, {0.55f, 0.55f, 0.54f});
    kit.side_of(floor, 1, 0.0f, 0.4f);
    b.quad({-12, 0.4f, plane_z + 2.35f}, {16, 0.4f, plane_z + 2.35f}, {16, 0.4f, plane_z - 2.35f}, {-12, 0.4f, plane_z - 2.35f});
    kit.use(Material::steel, {0.30f, 0.30f, 0.30f});
    for (const float z : {-1.2f, -0.4f, 0.4f, 1.2f}) {
        b.box({2, 0.405f, plane_z + z}, {28, 0.02f, 0.08f});
    }
    b.attach(roof);
    kit.use(Material::painted_metal, rgb(0x8f9a8c));
    b.quad({-12, 3.4f, plane_z - 2.3f}, {16, 3.4f, plane_z - 2.3f}, {16, 3.4f, plane_z + 2.3f}, {-12, 3.4f, plane_z + 2.3f});
    for (float x = -11.5f; x < 16; x += 1.96f) {
        b.box({x, 3.36f, plane_z}, {0.08f, 0.08f, 4.4f});
    }
    const Vec3 pipe[] = {{-11.8f, 3.28f, plane_z - 1.7f}, {15.8f, 3.28f, plane_z - 1.7f}};
    kit.use(Material::steel, {0.7f, 0.7f, 0.68f});
    b.pipe(pipe, 0.045f, 10);
    for (const float x : {-8.0f, -1.0f, 6.0f, 13.0f}) {
        kit.strip_lamp({x, 3.24f, plane_z}, {1, 0, 0}, {0, -1, 0}, 1.4f, {1.0f, 0.93f, 0.80f}, 260.0f, false);
    }
    // The wall to the cockpit.
    b.attach(nose);
    kit.use(Material::painted_metal, rgb(0x8f9a8c));
    b.quad({16.0f, 0.4f, plane_z - 2.2f}, {16.0f, 0.4f, plane_z + 2.2f}, {16.0f, 3.4f, plane_z + 2.2f}, {16.0f, 3.4f, plane_z - 2.2f});
    kit.use(Material::painted_metal, rgb(0x5d665c));
    b.box({15.98f, 1.40f, plane_z - 1.2f}, {0.05f, 1.95f, 0.85f});
    const Patch crew = kit.words("CREW ONLY", 0xe8e4d6, 60);
    kit.stick(crew, {15.95f, 1.9f, plane_z - 1.2f}, {0, 0, 1}, {0, 1, 0}, 0.13f, 0.3f, {}, nose);

    // Nose and cockpit.
    const Slice shape[] = {front, {17.6f, 2.44f, 0.05f, 4.66f}, {19.0f, 2.18f, 0.22f, 4.30f}, {20.2f, 1.72f, 0.55f, 3.45f}, {21.1f, 1.12f, 0.95f, 2.75f}, {21.6f, 0.45f, 1.35f, 2.20f}, {21.7f, 0.05f, 1.72f, 1.80f}};
    for (std::size_t i = 1; i < std::size(shape); ++i) {
        kit.use(Material::painted_metal, i > 4 ? rgb(0x26282a) : hull);
        skin(kit, shape[i - 1], shape[i], all);
    }
    // Dark panes around the front.
    kit.use(Material::glass, {});
    b.attach(nose);
    for (const float out : {-1.0f, 1.0f}) {
        const auto pane = [&](Vec3 p, Vec3 q, float low, float tall) {
            const Vec3 a = out > 0 ? p : q;
            const Vec3 c = out > 0 ? q : p;
            const Vec3 lean{-0.32f, tall, 0};
            b.quad(a + Vec3{0, low, 0}, c + Vec3{0, low, 0}, c + lean + Vec3{0, low, 0}, a + lean + Vec3{0, low, 0});
        };
        pane({17.7f, 0, plane_z + out * 2.42f}, {19.0f, 0, plane_z + out * 2.19f}, 3.05f, 0.62f);
        pane({19.1f, 0, plane_z + out * 2.17f}, {20.05f, 0, plane_z + out * 1.30f}, 3.05f, 0.62f);
        pane({20.12f, 0, plane_z + out * 1.24f}, {20.36f, 0, plane_z + out * 0.06f}, 3.05f, 0.56f);
    }

    // The tail rises behind the open hold.
    b.attach(roof);
    const Slice tail[] = {{-12.0f, 2.52f, 2.90f, 4.75f}, {-14.0f, 2.25f, 3.30f, 4.80f}, {-17.0f, 1.45f, 3.75f, 4.90f}, {-20.5f, 0.45f, 4.35f, 4.95f}, {-21.2f, 0.05f, 4.65f, 4.80f}};
    for (std::size_t i = 1; i < std::size(tail); ++i) {
        kit.use(Material::painted_metal, hull);
        skin(kit, tail[i], tail[i - 1], all);
    }
    b.detach();
    b.transform = math::translation({0, 0, plane_z});
    kit.use(Material::painted_metal, livery);
    const Vec3 fin[] = {{-20.8f, 4.7f, 0}, {-13.6f, 4.7f, 0}, {-17.6f, 11.2f, 0}, {-21.0f, 11.2f, 0}};
    b.extruded(fin, -0.16f, 0.16f);
    kit.use(Material::painted_metal, hull);
    const Vec3 rudder[] = {{-22.2f, 5.0f, 0}, {-20.85f, 4.8f, 0}, {-21.05f, 11.0f, 0}, {-22.0f, 11.0f, 0}};
    b.extruded(rudder, -0.09f, 0.09f);
    for (const float out : {-1.0f, 1.0f}) {
        const float z0 = std::min(out * 0.2f, out * 7.0f);
        const Vec3 fin2[] = {{-21.0f, 4.75f, 0}, {-20.8f, 4.62f, 0}, {-18.1f, 4.66f, 0}, {-17.8f, 4.78f, 0}, {-18.2f, 4.88f, 0}};
        b.extruded(fin2, z0, z0 + 6.8f);
        const Patch code = kit.words("417", 0xf2efe4, 150);
        kit.stick(code, {-18.7f, 8.0f, out * 0.165f}, {out, 0, 0}, {0, 1, 0}, 1.7f, 0.15f);
    }
    b.transform = math::identity();

    // Its ramp lies on the runway where it broke off.
    b.bevel = 0.02f;
    b.transform = math::translation({-15.2f, 0.05f, plane_z + 0.7f}) * math::rotation_y(0.16f);
    kit.use(Material::steel, {0.50f, 0.50f, 0.49f});
    b.box({}, {3.4f, 0.10f, 3.6f});
    for (int i = 0; i < 8; ++i) {
        b.box({-1.5f + 0.42f * static_cast<float>(i), 0.055f, 0}, {0.05f, 0.03f, 3.4f});
    }
    b.transform = math::identity();
    b.bevel = 0.006f;
}

void wing(Kit& kit, int box) {
    const render::SolidBox solid = solid_of(kit, box);
    auto& b = kit.build;
    b.attach(box);
    b.transform = math::translation({solid.center.x, 5.0f, solid.center.z});
    b.bevel = 0.0f;
    const Vec3 profile[] = {{-2.2f, 0.02f, 0}, {-1.4f, -0.10f, 0}, {0.6f, -0.20f, 0}, {1.7f, -0.17f, 0}, {2.15f, -0.02f, 0}, {1.9f, 0.18f, 0}, {1.0f, 0.30f, 0}, {-0.4f, 0.26f, 0}};
    for (float z = -19; z < 19; z += 4.75f) {
        kit.use(Material::painted_metal, std::abs(z + 2.375f) > 14.0f ? livery : hull);
        b.extruded(profile, z, z + 4.75f);
    }
    // Flaps hang down behind it.
    kit.use(Material::painted_metal, rgb(0x9ea3a2));
    for (const auto& [from, to] : {std::pair{-12.5f, -3.0f}, {3.0f, 12.5f}}) {
        const Vec3 flap[] = {{-2.95f, -0.38f, 0}, {-2.90f, -0.43f, 0}, {-2.15f, -0.07f, 0}, {-2.2f, 0.03f, 0}};
        b.extruded(flap, from, to);
    }
    b.transform = math::identity();
    b.detach();
    b.bevel = 0.006f;
}

void engine(Kit& kit, int box, int number) {
    const render::SolidBox solid = solid_of(kit, box);
    auto& b = kit.build;
    b.attach(box);
    b.transform = math::translation(solid.center);
    kit.use(Material::painted_metal, hull);
    b.cone({-3.4f, 0.22f, 0}, {-1.0f, 0, 0}, 0.14f, 0.62f, 26);
    b.cylinder({-1.0f, 0, 0}, {1.5f, 0, 0}, 0.62f, 26);
    b.cone({1.5f, 0, 0}, {2.35f, 0, 0}, 0.62f, 0.44f, 26);
    kit.use(Material::painted_metal, livery);
    b.cylinder({1.0f, 0, 0}, {1.4f, 0, 0}, 0.628f, 26, false);
    kit.use(Material::polymer, {0.02f, 0.02f, 0.02f});
    b.ball({2.3f, -0.30f, 0}, {0.12f, 0.14f, 0.24f}, 12);
    kit.use(Material::steel, {0.35f, 0.32f, 0.30f});
    for (const float side : {-1.0f, 1.0f}) {
        b.cylinder({-0.4f, -0.2f, side * 0.60f}, {-1.3f, -0.26f, side * 0.72f}, 0.10f, 12);
    }
    // Four blades; those that hit the ground first are bent.
    kit.use(Material::painted_metal, rgb(0x2a2c2e));
    b.cone({2.35f, 0, 0}, {2.95f, 0, 0}, 0.30f, 0.05f, 20);
    const Mat4 place = b.transform;
    for (int i = 0; i < 4; ++i) {
        b.transform = place * math::translation({2.50f, 0, 0}) * math::rotation_x(math::pi / 2 * static_cast<float>(i) + 0.35f * static_cast<float>(number));
        kit.use(Material::painted_metal, rgb(0x34373a));
        b.box({0, 0.95f, 0}, {0.05f, 1.45f, 0.24f});
        kit.use(Material::painted_metal, rgb(0xd9a21e));
        b.box({0, 1.76f, 0}, {0.052f, 0.18f, 0.22f});
    }
    b.transform = math::identity();
    b.detach();
}

// ---- Buildings and vehicles ----

void window(Kit& kit, int box, Vec3 center, Vec3 right, float width, float height) {
    auto& b = kit.build;
    const Vec3 out = math::cross(right, {0, 1, 0});
    b.attach(box);
    b.transform = math::from_axes(right, {0, 1, 0}, out, center);
    kit.use(Material::glass, {});
    b.box({0, 0, 0.004f}, {width, height, 0.02f});
    kit.use(Material::painted_metal, rgb(0x3f5a63));
    for (const float side : {-0.5f, 0.0f, 0.5f}) {
        b.box({side * width, 0, 0.03f}, {0.07f, height + 0.07f, 0.06f});
    }
    for (const float side : {-0.5f, 0.5f}) {
        b.box({0, side * height, 0.03f}, {width + 0.07f, 0.07f, 0.06f});
    }
    kit.use(Material::concrete, {1.3f, 1.2f, 1.05f});
    b.box({0, -height / 2 - 0.08f, 0.07f}, {width + 0.3f, 0.08f, 0.18f});
    b.transform = math::identity();
    b.detach();
}

void walls_of(Kit& kit, int box, float low, float high, Rgb paint) {
    kit.build.attach(box);
    kit.use(Material::concrete, paint);
    for (int side = 0; side < 4; ++side) {
        kit.side_of(box, side, low, high);
    }
    kit.build.detach();
}

void terminal(Kit& kit, int box) {
    const render::SolidBox solid = solid_of(kit, box);
    const Vec3 low = solid.center - solid.half;
    const Vec3 high = solid.center + solid.half;
    auto& b = kit.build;
    walls_of(kit, box, 0, 0.7f, {0.62f, 0.95f, 1.10f});
    walls_of(kit, box, 0.7f, 4.2f, {1.95f, 1.85f, 1.65f});
    kit.use(Material::concrete, {1.5f, 1.4f, 1.25f});
    b.attach(box);
    for (const float side : {-1.0f, 1.0f}) {
        b.box({solid.center.x, high.y, solid.center.z + side * solid.half.z}, {solid.half.x * 2 + 0.5f, 0.32f, 0.5f});
        b.box({solid.center.x + side * solid.half.x, high.y, solid.center.z}, {0.5f, 0.32f, solid.half.z * 2 + 0.5f});
    }
    b.quad({low.x, high.y + 0.02f, high.z}, {high.x, high.y + 0.02f, high.z}, {high.x, high.y + 0.02f, low.z}, {low.x, high.y + 0.02f, low.z});
    b.detach();
    for (float x = low.x + 1.7f; x < high.x - 1; x += 2.92f) {
        const bool door = std::abs(x - solid.center.x) < 1.6f;
        if (!door) {
            window(kit, box, {x, 1.95f, low.z}, {-1, 0, 0}, 1.7f, 1.35f);
        }
        window(kit, box, {x, 1.95f, high.z}, {1, 0, 0}, 1.7f, 1.35f);
    }
    for (const float z : {-2.0f, 1.6f}) {
        window(kit, box, {low.x, 1.95f, solid.center.z + z}, {0, 0, 1}, 1.5f, 1.35f);
        window(kit, box, {high.x, 1.95f, solid.center.z + z}, {0, 0, -1}, 1.5f, 1.35f);
    }
    // The entrance faces the runway, under a thin roof.
    b.attach(box);
    kit.use(Material::painted_metal, rgb(0x2d6470));
    b.box({solid.center.x, 1.2f, low.z - 0.03f}, {2.3f, 2.4f, 0.08f});
    kit.use(Material::glass, {});
    for (const float side : {-0.52f, 0.52f}) {
        b.box({solid.center.x + side, 1.35f, low.z - 0.075f}, {0.85f, 1.7f, 0.02f});
    }
    kit.use(Material::steel, {0.7f, 0.7f, 0.7f});
    for (const float side : {-0.07f, 0.07f}) {
        b.cylinder({solid.center.x + side, 0.9f, low.z - 0.12f}, {solid.center.x + side, 1.5f, low.z - 0.12f}, 0.018f, 8);
    }
    kit.use(Material::painted_metal, livery);
    b.box({solid.center.x, 2.72f, low.z - 0.7f}, {4.6f, 0.12f, 1.4f});
    b.detach();
    const Patch name = kit.words("OASIS FIELD", 0x1f4a55, 130);
    kit.stick(name, {solid.center.x, 3.48f, low.z}, {-1, 0, 0}, {0, 1, 0}, 0.85f, 0.2f, {}, box);
    // Coolers and a water tank on the roof.
    for (const float x : {-7.5f, 4.0f, 6.0f}) {
        kit.cabinet({solid.center.x + x, high.y, solid.center.z + 0.6f}, {0, 0, -1}, {1.1f, 0.9f, 0.9f}, rgb(0xb9bdb6));
    }
    kit.use(Material::painted_metal, rgb(0x3a7f8c));
    b.cylinder({solid.center.x - 3, high.y + 0.5f, solid.center.z + 1}, {solid.center.x - 3, high.y + 2.2f, solid.center.z + 1}, 0.9f, 22);
}

void control_tower(Kit& kit, int box) {
    const render::SolidBox solid = solid_of(kit, box);
    const Vec3 c{solid.center.x, 0, solid.center.z};
    auto& b = kit.build;
    walls_of(kit, box, 0, 1.0f, {0.62f, 0.95f, 1.10f});
    walls_of(kit, box, 1.0f, 9.4f, {1.95f, 1.85f, 1.65f});
    b.attach(box);
    // Red and white squares, so that pilots notice it.
    for (int side = 0; side < 4; ++side) {
        for (int i = 0; i < 6; ++i) {
            for (int row = 0; row < 2; ++row) {
                const bool red = (i + row + side) % 2 == 0;
                kit.use(Material::painted_metal, red ? rgb(0xb8301c) : rgb(0xe8e4d8));
                const float s = -2.5f + static_cast<float>(i);
                const float y = 8.0f + static_cast<float>(row);
                const Vec3 at = side == 0 ? Vec3{3.02f, y, s} : side == 1 ? Vec3{-3.02f, y, s} : side == 2 ? Vec3{s, y, 3.02f} : Vec3{s, y, -3.02f};
                b.box(c + at, side < 2 ? Vec3{0.05f, 1.0f, 1.0f} : Vec3{1.0f, 1.0f, 0.05f});
            }
        }
    }
    kit.use(Material::concrete, {1.4f, 1.3f, 1.15f});
    b.box(c + Vec3{0, 9.55f, 0}, {7.4f, 0.3f, 7.4f});
    kit.use(Material::steel, {0.7f, 0.7f, 0.68f});
    for (const float side : {-1.0f, 1.0f}) {
        for (const float y : {10.2f, 10.7f}) {
            b.cylinder(c + Vec3{-3.6f, y, side * 3.6f}, c + Vec3{3.6f, y, side * 3.6f}, 0.025f, 8);
            b.cylinder(c + Vec3{side * 3.6f, y, -3.6f}, c + Vec3{side * 3.6f, y, 3.6f}, 0.025f, 8);
        }
        for (float s = -3.6f; s < 3.7f; s += 1.8f) {
            b.cylinder(c + Vec3{s, 9.7f, side * 3.6f}, c + Vec3{s, 10.7f, side * 3.6f}, 0.022f, 8);
            b.cylinder(c + Vec3{side * 3.6f, 9.7f, s}, c + Vec3{side * 3.6f, 10.7f, s}, 0.022f, 8);
        }
    }
    // The cab: glass that leans outwards under a wide roof.
    for (int side = 0; side < 4; ++side) {
        b.transform = math::translation(c) * math::rotation_y(math::pi / 2 * static_cast<float>(side));
        kit.use(Material::glass, {});
        b.quad({-2.4f, 10.6f, 2.4f}, {2.4f, 10.6f, 2.4f}, {2.9f, 12.4f, 2.9f}, {-2.9f, 12.4f, 2.9f});
        kit.use(Material::painted_metal, rgb(0xe8e4d8));
        b.box({0, 10.15f, 2.38f}, {4.8f, 0.95f, 0.08f});
        for (const float s : {-1.0f, -0.33f, 0.33f, 1.0f}) {
            b.cylinder({2.4f * s, 10.6f, 2.41f}, {2.9f * s, 12.4f, 2.91f}, 0.05f, 6);
        }
    }
    b.transform = math::identity();
    kit.use(Material::painted_metal, livery);
    b.box(c + Vec3{0, 12.55f, 0}, {6.8f, 0.3f, 6.8f});
    kit.use(Material::steel, {0.7f, 0.7f, 0.7f});
    b.cylinder(c + Vec3{1.6f, 12.7f, 1.0f}, c + Vec3{1.6f, 17.5f, 1.0f}, 0.05f, 10);
    b.cylinder(c + Vec3{-1.6f, 12.7f, -1.0f}, c + Vec3{-1.6f, 15.2f, -1.0f}, 0.03f, 8);
    kit.use(Material::painted_metal, rgb(0xe8e4d8));
    b.ball(c + Vec3{-0.4f, 13.7f, 1.2f}, {0.95f, 0.95f, 0.95f}, 22);
    b.detach();
    for (const float y : {3.0f, 5.8f}) {
        window(kit, box, c + Vec3{0, y, -3}, {-1, 0, 0}, 1.4f, 1.1f);
        window(kit, box, c + Vec3{-3, y, 0}, {0, 0, 1}, 1.4f, 1.1f);
        window(kit, box, c + Vec3{3, y, 0}, {0, 0, -1}, 1.4f, 1.1f);
    }
    const Patch tower = kit.words("TOWER", 0x1f4a55, 110);
    kit.stick(tower, c + Vec3{0, 7.0f, -3}, {-1, 0, 0}, {0, 1, 0}, 0.8f, 0.2f, {}, box);
}

void fuel_tank(Kit& kit, int box) {
    const render::SolidBox solid = solid_of(kit, box);
    const Vec3 c{solid.center.x, 0, solid.center.z};
    auto& b = kit.build;
    b.transform = math::translation(c);
    b.attach(box);
    // A low wall holds back whatever leaks.
    kit.use(Material::concrete, {1.4f, 1.3f, 1.15f});
    for (const float side : {-1.0f, 1.0f}) {
        b.box({0, 0.45f, side * 2.9f}, {6.0f, 0.9f, 0.2f});
        b.box({side * 2.9f, 0.45f, 0}, {0.2f, 0.9f, 6.0f});
    }
    b.detach();
    kit.use(Material::painted_metal, rgb(0xe6e3da));
    const Vec3 profile[] = {{2.72f, 0.0f, 0}, {2.72f, 4.7f, 0}, {2.78f, 4.74f, 0}, {2.78f, 4.84f, 0}, {2.6f, 4.9f, 0}, {1.4f, 5.25f, 0}, {0.0f, 5.35f, 0}};
    b.turned({}, profile, 48);
    kit.use(Material::painted_metal, livery);
    b.cylinder({0, 3.55f, 0}, {0, 4.05f, 0}, 2.735f, 48, false);
    kit.use(Material::steel, {0.6f, 0.6f, 0.58f});
    for (const float y : {1.5f, 3.0f}) {
        b.cylinder({0, y, 0}, {0, y + 0.03f, 0}, 2.745f, 48, false);
    }
    for (const float x : {-0.22f, 0.22f}) {
        b.cylinder({x, 0.1f, -2.86f}, {x, 5.5f, -2.86f}, 0.022f, 8);
    }
    for (int i = 0; i < 16; ++i) {
        const float y = 0.4f + 0.31f * static_cast<float>(i);
        b.cylinder({-0.22f, y, -2.86f}, {0.22f, y, -2.86f}, 0.014f, 6);
    }
    const Vec3 pipe[] = {{2.6f, 0.45f, 0.8f}, {3.25f, 0.45f, 0.8f}, {3.25f, 0.12f, 0.8f}};
    b.pipe(pipe, 0.09f, 12);
    const Patch name = kit.words("JET A-1", 0xb8301c, 90);
    kit.stick(name, {-1.35f, 2.35f, -2.42f}, {-0.87f, 0, 0.49f}, {0, 1, 0}, 0.62f, 0.3f);
    b.transform = math::identity();
}

void fuel_truck(Kit& kit, int box, Rgb paint) {
    const render::SolidBox solid = solid_of(kit, box);
    auto& b = kit.build;
    b.transform = math::translation({solid.center.x, 0, solid.center.z});
    b.attach(box);
    b.bevel = 0.05f;
    kit.use(Material::painted_metal, rgb(0x2a2c2e));
    b.box({0, 0.75f, 0}, {7.5f, 0.24f, 1.1f});
    // Cab at +x.
    kit.use(Material::painted_metal, paint);
    b.box({2.75f, 1.25f, 0}, {2.0f, 1.0f, 2.4f});
    const Vec3 cab[] = {{1.8f, 1.7f, 0}, {3.72f, 1.7f, 0}, {3.35f, 2.72f, 0}, {1.8f, 2.8f, 0}};
    b.extruded(cab, -1.12f, 1.12f);
    kit.use(Material::glass, {});
    b.quad({3.735f, 1.78f, 1.0f}, {3.735f, 1.78f, -1.0f}, {3.41f, 2.62f, -0.95f}, {3.41f, 2.62f, 0.95f});
    for (const float side : {-1.0f, 1.0f}) {
        const Vec3 pane[] = {{2.2f, 1.82f, side * 1.13f}, {3.45f, 1.82f, side * 1.13f}, {3.2f, 2.58f, side * 1.13f}, {2.2f, 2.62f, side * 1.13f}};
        if (side > 0) {
            b.quad(pane[0], pane[1], pane[2], pane[3]);
        } else {
            b.quad(pane[1], pane[0], pane[3], pane[2]);
        }
    }
    kit.use(Material::steel, {0.75f, 0.75f, 0.73f});
    b.box({3.76f, 0.72f, 0}, {0.16f, 0.28f, 2.4f});
    for (const float z : {-0.85f, 0.85f}) {
        b.cylinder({3.74f, 1.18f, z}, {3.79f, 1.18f, z}, 0.16f, 18);
    }
    kit.use(Material::polymer, {0.03f, 0.03f, 0.03f});
    b.box({3.755f, 1.32f, 0}, {0.03f, 0.40f, 1.1f});
    // The tank, its steps and hoses.
    kit.use(Material::painted_metal, rgb(0xe6e3da));
    b.cylinder({-3.7f, 1.95f, 0}, {1.55f, 1.95f, 0}, 0.92f, 34);
    kit.use(Material::painted_metal, livery);
    b.cylinder({-1.5f, 1.95f, 0}, {-0.9f, 1.95f, 0}, 0.926f, 34, false);
    kit.use(Material::steel, {0.6f, 0.6f, 0.6f});
    b.cylinder({-1.2f, 2.8f, 0}, {-1.2f, 2.94f, 0}, 0.24f, 18);
    b.box({-1.1f, 1.02f, 0}, {5.0f, 0.12f, 1.9f});
    kit.use(Material::painted_metal, paint);
    for (const float side : {-1.0f, 1.0f}) {
        b.box({-2.3f, 1.14f, side * 1.08f}, {2.7f, 0.07f, 0.36f});
        for (const float x : {2.75f, -1.7f, -2.9f}) {
            kit.use(Material::polymer, {0.025f, 0.025f, 0.025f});
            b.cylinder({x, 0.52f, side * 0.86f}, {x, 0.52f, side * 1.20f}, 0.52f, 28);
            kit.use(Material::steel, {0.65f, 0.65f, 0.63f});
            b.cylinder({x, 0.52f, side * 1.19f}, {x, 0.52f, side * 1.215f}, 0.27f, 20);
            kit.use(Material::painted_metal, paint);
        }
    }
    b.detach();
    const Patch warning = kit.words("FLAMMABLE", 0xb8301c, 80);
    kit.stick(warning, {-2.75f, 2.0f, 0.925f}, {1, 0, 0}, {0, 1, 0}, 0.42f, 0.2f, {}, box);
    kit.stick(warning, {-2.75f, 2.0f, -0.925f}, {-1, 0, 0}, {0, 1, 0}, 0.42f, 0.2f, {}, box);
    b.bevel = 0.006f;
    b.transform = math::identity();
}

// The machines to switch on. The game puts a signal lamp on top.
void radio(Kit& kit, int box, int number) {
    const render::SolidBox solid = solid_of(kit, box);
    const Vec3 base = solid.center - Vec3{0, solid.half.y, 0};
    const Vec3 spot = kit.level.job_spots[static_cast<std::size_t>(number)];
    const bool along_x = std::abs(spot.x - base.x) > std::abs(spot.z - base.z);
    const Vec3 facing = along_x ? Vec3{spot.x > base.x ? 1.0f : -1.0f, 0, 0} : Vec3{0, 0, spot.z > base.z ? 1.0f : -1.0f};
    const Vec3 right = math::cross({0, 1, 0}, facing);
    auto& b = kit.build;
    b.attach(box);
    kit.cabinet(base, facing, {0.88f, 1.38f, 0.84f}, livery);
    const Vec3 front = base + facing * 0.445f;
    kit.use(Material::polymer, {0.25f, 0.95f, 0.55f});
    b.glowing(2.2f);
    b.box(front + Vec3{0, 1.10f, 0} + right * -0.15f, along_x ? Vec3{0.012f, 0.16f, 0.36f} : Vec3{0.36f, 0.16f, 0.012f});
    b.glowing(0.0f);
    kit.gauge(front + Vec3{0, 1.10f, 0} + right * 0.22f, facing, 0.075f, 0.3f + 0.12f * static_cast<float>(number));
    const Patch name = kit.words("RADIO " + std::to_string(number + 1), 0xf2efe4, 110);
    kit.stick(name, front + facing * 0.004f + Vec3{0, 0.62f, 0}, right, {0, 1, 0}, 0.20f, 0.15f, {}, box);
    // Outdoors it has a mast of its own.
    if (number > 2) {
        const Vec3 foot = base - facing * 0.8f;
        kit.use(Material::painted_metal, rgb(0xb8301c));
        for (int i = 0; i < 6; ++i) {
            kit.use(Material::painted_metal, i % 2 ? rgb(0xe8e4d8) : rgb(0xb8301c));
            b.cylinder(foot + Vec3{0, 1.5f * static_cast<float>(i), 0}, foot + Vec3{0, 1.5f * static_cast<float>(i + 1), 0}, 0.055f, 10);
        }
        kit.use(Material::steel, {0.65f, 0.65f, 0.63f});
        for (int i = 0; i < 4; ++i) {
            const float y = 6.6f + 0.6f * static_cast<float>(i);
            const float reach = 0.85f - 0.14f * static_cast<float>(i);
            b.cylinder(foot + Vec3{-reach, y, 0}, foot + Vec3{reach, y, 0}, 0.014f, 6);
        }
        for (const float a : {0.5f, 2.6f, 4.7f}) {
            kit.cable(foot + Vec3{0, 6.2f, 0}, foot + Vec3{2.4f * std::cos(a), 0.0f, 2.4f * std::sin(a)}, 0.05f, 0.006f);
        }
        kit.use(Material::polymer, {0.02f, 0.02f, 0.02f});
        kit.cable(foot + Vec3{0, 1.9f, 0}, base + Vec3{0, 1.36f, 0}, 0.12f, 0.014f);
    }
    b.detach();
}

void windsock(Kit& kit, Vec3 base) {
    auto& b = kit.build;
    kit.use(Material::painted_metal, rgb(0xe8e4d8));
    b.cylinder(base, base + Vec3{0, 6.2f, 0}, 0.05f, 12);
    const Vec3 way = math::normalize(Vec3{1.0f, -0.16f, 0.25f});
    for (int i = 0; i < 5; ++i) {
        const auto s = static_cast<float>(i);
        const Vec3 at = base + Vec3{0.1f, 6.0f, 0} + way * (0.55f * s) - Vec3{0, 0.02f * s * s, 0};
        kit.use(Material::fabric, i % 2 ? rgb(0xeae6da) : rgb(0xd8481c));
        b.cone(at, at + way * 0.56f - Vec3{0, 0.03f * s, 0}, 0.30f - 0.032f * s, 0.27f - 0.032f * s, 16, false);
    }
}

void beyond_the_fence(Kit& kit) {
    auto& b = kit.build;
    b.bevel = 0.0f;
    // The desert, in rings that get coarser with distance.
    kit.use(Material::concrete, sand);
    const auto frame = [&](float ix, float iz, float ox, float oz, float step) {
        ground(kit, -ox, iz, ox, oz, -0.02f, step);
        ground(kit, -ox, -oz, ox, -iz, -0.02f, step);
        ground(kit, ix, -iz, ox, iz, -0.02f, step);
        ground(kit, -ox, -iz, -ix, iz, -0.02f, step);
    };
    frame(52.9f, 38.9f, 130, 120, 26);
    frame(130, 120, 520, 520, 130);
    frame(520, 520, 4200, 4200, 1200);
    // The runway goes on.
    kit.use(Material::asphalt);
    ground(kit, 52.9f, -6.5f, 330, 10.5f, -0.012f, 40);
    ground(kit, -330, -6.5f, -52.9f, 10.5f, -0.012f, 40);
    kit.use(Material::concrete, {1.9f, 1.85f, 1.75f});
    for (float x = 66; x < 330; x += 14) {
        for (const float side : {-1.0f, 1.0f}) {
            b.box({side * x, 0.0f, 2}, {7, 0.02f, 0.5f});
        }
    }

    // Table mountains in layers of red and yellow rock.
    const auto mesa = [&](Vec3 at, float width, float deep, float tall, float turn) {
        b.transform = math::translation(at) * math::rotation_y(turn);
        constexpr int sides = 40;
        float previous_height = -4.0f;
        float previous = 1.65f;
        const float seed = at.x * 0.01f + at.z * 0.007f;
        const auto rim = [&](int i, float grow) {
            const float a = 2.0f * math::pi * static_cast<float>(i % sides) / sides;
            const float rough = 1.0f + 0.10f * std::sin(a * 3 + seed) + 0.07f * std::sin(a * 7 + seed * 2) + 0.05f * std::sin(a * 13 + seed * 3);
            return Vec3{width * std::cos(a) * rough * grow, 0, -deep * std::sin(a) * rough * grow};
        };
        const std::array layers{std::pair{0.42f, 1.15f}, std::pair{0.60f, 1.05f}, std::pair{0.66f, 1.01f}, std::pair{0.90f, 0.97f}, std::pair{1.0f, 0.93f}};
        for (std::size_t layer = 0; layer < layers.size(); ++layer) {
            const auto [height, grow] = layers[layer];
            const std::array paints{rgb(0xb98a58), rgb(0xa8613a), rgb(0xc99a66), rgb(0x9c5634), rgb(0xb67a4a)};
            kit.use(Material::concrete, paints[layer] * 1.7f);
            for (int i = 0; i < sides; ++i) {
                const Vec3 a = rim(i, previous) + Vec3{0, previous_height, 0};
                const Vec3 c = rim(i + 1, previous) + Vec3{0, previous_height, 0};
                b.quad(a, c, rim(i + 1, grow) + Vec3{0, height * tall, 0}, rim(i, grow) + Vec3{0, height * tall, 0});
            }
            previous_height = height * tall;
            previous = grow;
        }
        kit.use(Material::concrete, rgb(0xc49a68) * 1.6f);
        for (int i = 0; i < sides; ++i) {
            b.triangle({0, tall, 0}, rim(i, previous) + Vec3{0, tall, 0}, rim(i + 1, previous) + Vec3{0, tall, 0});
        }
        b.transform = math::identity();
    };
    mesa({-260, 0, -900}, 330, 160, 150, 0.2f);
    mesa({420, 0, -1150}, 420, 180, 210, -0.3f);
    mesa({1250, 0, -500}, 300, 260, 170, 0.6f);
    mesa({1500, 0, 620}, 360, 240, 230, 0.1f);
    mesa({520, 0, 1250}, 460, 170, 140, 0.4f);
    mesa({-420, 0, 1100}, 280, 190, 190, -0.2f);
    mesa({-1300, 0, 640}, 380, 220, 160, 0.5f);
    mesa({-1450, 0, -520}, 330, 300, 240, 0.0f);
    mesa({150, 0, -640}, 42, 40, 95, 0.0f);
    mesa({-560, 0, -620}, 34, 38, 80, 0.7f);
    b.bevel = 0.006f;

    // Sheds, tanks, poles and stacked containers around the field.
    big_shed(kit, {-86, 0, -58}, {46, 9, 26}, 0.0f, rgb(0xa9a48e));
    big_shed(kit, {92, 0, -52}, {40, 8, 24}, 0.3f, rgb(0x7f9aa0));
    big_shed(kit, {4, 0, 72}, {44, 7, 20}, 0.0f, rgb(0xb09a78));
    for (int i = 0; i < 9; ++i) {
        const Vec3 at{-200.0f + 50.0f * static_cast<float>(i), 0, 56};
        kit.use(Material::wood, {0.6f, 0.5f, 0.4f});
        b.cylinder(at, at + Vec3{0, 9, 0}, 0.14f, 8);
        b.box(at + Vec3{0, 8.4f, 0}, {0.12f, 0.12f, 2.2f});
        if (i > 0) {
            kit.use(Material::polymer, {0.02f, 0.02f, 0.02f});
            for (const float z : {-1.0f, 0.0f, 1.0f}) {
                kit.cable(at + Vec3{-50, 8.5f, z}, at + Vec3{0, 8.5f, z}, 1.1f, 0.018f);
            }
        }
    }
    for (int i = 0; i < 40; ++i) {  // boulders
        const float a = kit.between(0, 6.28f);
        const float d = kit.between(68, 220);
        const float r = kit.between(0.4f, 2.2f);
        kit.use(Material::concrete, rgb(0xb0825a) * kit.between(1.2f, 1.8f));
        b.ball({d * std::cos(a) * 1.2f, r * 0.2f, d * std::sin(a)}, {r * 1.3f, r * 0.8f, r}, 9);
    }
}

void odds_and_ends(Kit& kit) {
    // Freight in the plane and the hangars, drums by the tanks.
    pallet(kit, {-10.6f, 0.42f, 0.9f}, 0.1f);
    pallet(kit, {-10.6f, 0.56f, 0.9f}, 0.2f);
    for (const auto& [x, z, color] : {std::tuple{-28.6f, 23.2f, 0xb8301cu}, {-29.3f, 23.6f, 0x2f6c8fu}, {-28.8f, 24.1f, 0xb8301cu},
                                      {29.0f, -34.2f, 0x2f6c8fu}, {28.3f, -34.3f, 0xd9a21eu}, {7.0f, -34.2f, 0xb8301cu},
                                      {-37.2f, -34.3f, 0x4d7a45u}, {-37.0f, -33.6f, 0xd9a21eu}}) {
        oil_drum(kit, {x, 0.01f, z}, rgb(color), kit.between(0, 6));
    }
    pallet(kit, {-14.8f, 5.2f, 17.0f}, 0.3f);
    oil_drum(kit, {-12.6f, 5.2f, 17.2f}, rgb(0x2f6c8f), 1.0f);
    pallet(kit, {-5.0f, 5.2f, -28.0f}, 1.4f);
    const Patch warning = kit.words("CHECK ITS SHADOW", 0xb8301c, 95, render::Painter::Face::plain);
    const Patch other = kit.words("NOBODY FLIES ALONE", 0x1f4a55, 95, render::Painter::Face::plain);
    kit.stick(warning, {-31.6f, 2.0f, -34.745f}, {1, 0.03f, 0}, {-0.03f, 1, 0}, 0.62f, 0.4f);
    kit.stick(other, {23.6f, 2.2f, -34.745f}, {1, -0.02f, 0}, {0.02f, 1, 0}, 0.55f, 0.4f);
    windsock(kit, {49.6f, 0, 12.8f});
    windsock(kit, {-50.2f, 0, -9.0f});
}

}  // namespace

render::LevelLook airfield_look() {
    Kit kit(sim::levels()[3], 53);
    render::LevelLook& look = kit.look;
    look.weather = render::Weather::sunset;
    look.high.y = 8.0f;
    look.sun_color = Rgb{1.0f, 0.90f, 0.76f} * 15.0f;
    look.mirror_point = {-22.0f, 3.0f, 6.0f};
    look.haze = {0.97f, 0.93f, 0.86f};
    look.haze_density = 0.0016f;
    look.exposure = 0.58f;
    look.boxes[0].albedo = {0.46f, 0.36f, 0.25f};

    on_the_ground(kit);
    chain_fence(kit, {-52.3f, 0, -38.3f}, {52.3f, 0, -38.3f});
    chain_fence(kit, {52.3f, 0, -38.3f}, {52.3f, 0, 38.3f});
    chain_fence(kit, {52.3f, 0, 38.3f}, {-52.3f, 0, 38.3f});
    chain_fence(kit, {-52.3f, 0, 38.3f}, {-52.3f, 0, -38.3f});

    // An order without neighbours that look alike.
    constexpr std::array order{1, 3, 6, 0, 4, 2, 7, 5, 0, 3, 1, 6, 2, 4, 7, 5};
    std::size_t containers = 0;
    std::vector<int> sides;
    int roof = 0;
    int floor = 0;
    int nose = 0;
    int engines = 0;
    int trucks = 0;
    int radios = 0;
    for (std::size_t i = 0; i < kit.level.boxes.size(); ++i) {
        const int box = static_cast<int>(i);
        switch (kit.level.boxes[i].prop) {
            case Prop::container: shipping_container(kit, box, order[containers++ % order.size()] + 8 * box); break;
            case Prop::crate: wooden_crate(kit, box); break;
            case Prop::barrier: concrete_barrier(kit, box); break;
            case Prop::sandbags: sandbags(kit, box); break;
            case Prop::hangar_wall:
            case Prop::hangar_roof: hangar_sheet(kit, box); break;
            case Prop::aircraft_floor: floor = box; break;
            case Prop::aircraft_side: sides.push_back(box); break;
            case Prop::aircraft_roof: roof = box; break;
            case Prop::aircraft_nose: nose = box; break;
            case Prop::aircraft_wing: wing(kit, box); break;
            case Prop::aircraft_engine: engine(kit, box, engines++); break;
            case Prop::tower: control_tower(kit, box); break;
            case Prop::building: terminal(kit, box); break;
            case Prop::tank: fuel_tank(kit, box); break;
            case Prop::truck: fuel_truck(kit, box, trucks++ ? rgb(0x2f6c8f) : rgb(0xd9a21e)); break;
            case Prop::radio: radio(kit, box, radios++); break;
            default: break;
        }
    }
    plane_body(kit, sides, roof, floor, nose);
    hangar(kit, -26, 1);
    hangar(kit, 18, 2);
    odds_and_ends(kit);
    beyond_the_fence(kit);
    return kit.finish();
}

}  // namespace client
