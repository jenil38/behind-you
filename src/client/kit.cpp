#include "kit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace client {

namespace {

Rgb average_color(sim::Prop prop) {
    switch (prop) {
        case sim::Prop::ground: return {0.10f, 0.10f, 0.10f};
        case sim::Prop::container: return {0.22f, 0.12f, 0.08f};
        case sim::Prop::crate: return {0.24f, 0.17f, 0.11f};
        case sim::Prop::generator: return {0.20f, 0.18f, 0.08f};
        case sim::Prop::train:
        case sim::Prop::train_side:
        case sim::Prop::train_roof: return {0.30f, 0.30f, 0.29f};
        case sim::Prop::train_floor: return {0.10f, 0.10f, 0.10f};
        case sim::Prop::turbine: return {0.12f, 0.17f, 0.16f};
        case sim::Prop::transformer: return {0.20f, 0.22f, 0.21f};
        case sim::Prop::breaker: return {0.22f, 0.22f, 0.20f};
        case sim::Prop::post: return {0.15f, 0.15f, 0.15f};
        case sim::Prop::hangar_wall:
        case sim::Prop::hangar_roof: return {0.34f, 0.36f, 0.36f};
        case sim::Prop::aircraft_side:
        case sim::Prop::aircraft_roof:
        case sim::Prop::aircraft_nose:
        case sim::Prop::aircraft_wing:
        case sim::Prop::aircraft_engine: return {0.50f, 0.50f, 0.48f};
        case sim::Prop::aircraft_floor: return {0.16f, 0.16f, 0.16f};
        case sim::Prop::tower:
        case sim::Prop::building: return {0.52f, 0.48f, 0.42f};
        case sim::Prop::tank: return {0.55f, 0.54f, 0.50f};
        case sim::Prop::truck: return {0.42f, 0.30f, 0.12f};
        case sim::Prop::sandbags: return {0.42f, 0.34f, 0.23f};
        case sim::Prop::radio: return {0.35f, 0.16f, 0.06f};
        default: return {0.30f, 0.29f, 0.27f};
    }
}

}  // namespace

Kit::Kit(const sim::Level& source, unsigned seed) : level(source), random(seed) {
    look.low = level.low;
    look.high = level.high;
    look.sun = level.sun;
    look.water = level.water;
    for (const sim::LevelBox& box : level.boxes) {
        look.boxes.push_back(
            {box.box.center, box.box.half, average_color(box.prop), box.prop == sim::Prop::fence});
    }
    build.light_from(&look.boxes);
    prints_.light_from(&look.boxes);
    prints_.material = Material::print;
}

float Kit::between(float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); }

void Kit::use(Material material, Rgb tint, float occlusion) {
    build.material = material;
    build.tint = tint;
    build.occlusion = occlusion;
    build.glowing(0.0f);
    build.shift_texture();
}

int Kit::solid(Vec3 center, Vec3 half, Rgb albedo) {
    look.boxes.push_back({center, half, albedo, false});
    return static_cast<int>(look.boxes.size()) - 1;
}

std::pair<int, int> Kit::reserve(int width, int height) {
    // Rows from left to right, with a gap so that neighbours do not bleed in.
    constexpr int gap = 8;
    if (shelf_x_ + width + gap > sheet_.width()) {
        shelf_x_ = 4;
        shelf_y_ += shelf_height_ + gap;
        shelf_height_ = 0;
    }
    if (shelf_y_ + height + gap > sheet_.height()) {
        throw std::runtime_error("Too many signs for one sheet");
    }
    const std::pair at{shelf_x_, shelf_y_};
    shelf_x_ += width + gap;
    shelf_height_ = std::max(shelf_height_, height);
    return at;
}

Patch Kit::patch_at(int x, int y, int width, int height) const {
    const auto w = static_cast<float>(sheet_.width());
    const auto h = static_cast<float>(sheet_.height());
    return {static_cast<float>(x) / w, 1.0f - static_cast<float>(y + height) / h, static_cast<float>(x + width) / w,
            1.0f - static_cast<float>(y) / h, static_cast<float>(width) / static_cast<float>(height)};
}

Patch Kit::words(std::string_view text, std::uint32_t color, int height, render::Painter::Face face) {
    const int width = render::Painter::text_width(height, text, face) + 4;
    const std::string name = std::string(text) + '/' + std::to_string(color) + '/' + std::to_string(height) +
                             '/' + std::to_string(static_cast<int>(face));
    return drawing(name, width, height, [&](render::Painter& sheet, int x, int y) {
        // A trace of the colour all around keeps the edges clean when seen small.
        sheet.rectangle(x, y, width, height, {color, 0.004f});
        sheet.text(x + 2, y, height, text, {color, 1.0f}, face);
    });
}

void Kit::stick(const Patch& patch, Vec3 center, Vec3 right, Vec3 up, float height, float wear, Rgb tint, int box) {
    const Vec3 r = math::normalize(right) * (height * patch.shape);
    const Vec3 u = math::normalize(up) * height;
    const Vec3 lift = math::normalize(math::cross(r, u)) * 0.003f;
    prints_.tint = tint;
    prints_.occlusion = wear;
    if (box >= 0) {
        prints_.attach(box);
    } else {
        prints_.detach();
    }
    prints_.transform = build.transform;
    prints_.picture(center - r * 0.5f - u * 0.5f + lift, r, u, patch.u0, patch.v0, patch.u1, patch.v1);
}

void Kit::stick_on_waves(const Patch& patch, Vec3 corner, Vec3 right, Vec3 up, const std::vector<Vec3>& line, float from,
                         float base, float height, float wear, Rgb tint, int box) {
    const Vec3 x = math::normalize(right);
    const Vec3 y = math::normalize(up);
    const Vec3 out = math::cross(x, y);
    const float width = height * patch.shape;
    prints_.tint = tint;
    prints_.occlusion = wear;
    prints_.attach(box);
    prints_.transform = build.transform;
    for (std::size_t i = 1; i < line.size(); ++i) {
        const float a = std::max(line[i - 1].x, from);
        const float b = std::min(line[i].x, from + width);
        if (b <= a) {
            continue;
        }
        const auto depth = [&](float at) {
            const float t = (at - line[i - 1].x) / (line[i].x - line[i - 1].x);
            return line[i - 1].y + (line[i].y - line[i - 1].y) * t;
        };
        const Vec3 lift = out * 0.003f;
        const Vec3 p = corner + x * a + y * base + out * depth(a) + lift;
        const Vec3 q = corner + x * b + y * base + out * depth(b) + lift;
        const auto u = [&](float at) { return patch.u0 + (patch.u1 - patch.u0) * (at - from) / width; };
        prints_.picture(p, q - p, y * height, u(a), patch.v0, u(b), patch.v1);
    }
}

void Kit::bolt(Vec3 at, Vec3 facing, float size) {
    build.cylinder(at, at + math::normalize(facing) * (size * 0.7f), size, 6);
}

void Kit::cable(Vec3 from, Vec3 to, float sag, float radius) {
    std::vector<Vec3> points;
    constexpr int pieces = 10;
    for (int i = 0; i <= pieces; ++i) {
        const float t = static_cast<float>(i) / pieces;
        points.push_back(math::lerp(from, to, t) - Vec3{0, sag * 4.0f * t * (1.0f - t), 0});
    }
    build.pipe(points, radius, 6);
}

void Kit::louvres(Vec3 center, Vec3 right, Vec3 up, float width, float height, int count) {
    // Slats that slope down and outwards, in front of a dark opening.
    const Vec3 x = math::normalize(right) * width;
    const Vec3 y = math::normalize(up);
    const Vec3 out = math::normalize(math::cross(right, up));
    const Vec3 corner = center - x * 0.5f - y * (height * 0.5f);
    const Rgb paint = build.tint;
    const float open = build.occlusion;
    build.tint = paint * 0.15f;
    build.occlusion = 0.25f;
    build.quad(corner, corner + x, corner + x + y * height, corner + y * height);
    build.tint = paint;
    build.occlusion = open;
    const float step = height / static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        const Vec3 low = corner + y * (step * (static_cast<float>(i) + 0.12f)) + out * (step * 0.55f);
        const Vec3 high = corner + y * (step * (static_cast<float>(i) + 0.95f)) + out * 0.002f;
        build.quad(low, low + x, high + x, high);
        build.quad(low + x, low, low - out * (step * 0.12f) - y * 0.004f, low + x - out * (step * 0.12f) - y * 0.004f);
    }
}

void Kit::strip_lamp(Vec3 center, Vec3 along, Vec3 facing, float length, Rgb color, float brightness, bool failing) {
    const Vec3 x = math::normalize(along);
    const Vec3 down = math::normalize(facing);
    const Vec3 side = math::cross(down, x);
    const math::Mat4 before = build.transform;
    // Built hanging from above: y is away from where it shines.
    build.transform = before * math::from_axes(x, down * -1.0f, math::cross(x, down * -1.0f), center);
    use(Material::painted_metal, rgb(0xb9bdb6));
    build.box({0, 0.075f, 0}, {length, 0.05f, 0.16f});
    build.box({length / 2 - 0.02f, 0.03f, 0}, {0.04f, 0.09f, 0.14f});
    build.box({-length / 2 + 0.02f, 0.03f, 0}, {0.04f, 0.09f, 0.14f});
    for (const float z : {-0.04f, 0.04f}) {
        build.material = Material::polymer;
        build.tint = color;
        build.glowing(std::min(brightness * 1.6f, 60.0f), failing);
        build.cylinder({-length / 2 + 0.04f, 0.022f, z}, {length / 2 - 0.04f, 0.022f, z}, 0.016f, 8, false);
    }
    build.glowing(0.0f);
    build.transform = before;
    look.lamps.push_back({center, x * (length / 2 - 0.05f), side * 0.07f, color, brightness, failing});
    if (math::dot(math::cross(look.lamps.back().half_u, look.lamps.back().half_v), down) < 0.0f) {
        look.lamps.back().half_v = side * -0.07f;
    }
}

void Kit::flanged_pipe(std::span<const Vec3> points, float radius, Rgb paint) {
    use(Material::painted_metal, paint);
    build.pipe(points, radius, 18);
    const auto flange = [&](Vec3 at, Vec3 inward) {
        const Vec3 along = math::normalize(inward);
        build.cylinder(at, at + along * (radius * 0.22f), radius * 1.55f, 20);
        const Vec3 x = math::normalize(math::cross(along, std::abs(along.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
        const Vec3 y = math::cross(along, x);
        use(Material::steel, {0.7f, 0.68f, 0.66f});
        for (int i = 0; i < 8; ++i) {
            const float a = math::pi * 2 * static_cast<float>(i) / 8;
            const Vec3 p = at + (x * std::cos(a) + y * std::sin(a)) * (radius * 1.30f);
            build.cylinder(p - along * 0.006f, p + along * (radius * 0.22f + 0.012f), radius * 0.13f, 6);
        }
        use(Material::painted_metal, paint);
    };
    flange(points.front(), points[1] - points[0]);
    flange(points.back(), points[points.size() - 2] - points.back());
}

void Kit::hand_wheel(Vec3 center, Vec3 facing, float radius, Rgb paint) {
    const Vec3 out = math::normalize(facing);
    const Vec3 x = math::normalize(math::cross(out, std::abs(out.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
    const Vec3 y = math::cross(out, x);
    use(Material::painted_metal, paint);
    constexpr int pieces = 20;
    const auto rim = [&](int i) {
        const float a = math::pi * 2 * static_cast<float>(i) / pieces;
        return center + (x * std::cos(a) + y * std::sin(a)) * radius;
    };
    for (int i = 0; i < pieces; ++i) {
        build.cylinder(rim(i), rim(i + 1), radius * 0.10f, 8, false);
    }
    for (int i = 0; i < 5; ++i) {
        build.cylinder(center - out * (radius * 0.12f), rim(i * 4), radius * 0.07f, 6, false);
    }
    use(Material::steel, {0.6f, 0.6f, 0.6f});
    build.cylinder(center - out * (radius * 0.7f), center + out * (radius * 0.12f), radius * 0.13f, 10);
}

void Kit::gauge(Vec3 center, Vec3 facing, float radius, float value) {
    const Vec3 out = math::normalize(facing);
    const Vec3 x = math::normalize(math::cross({0, 1, 0}, out));
    const math::Mat4 before = build.transform;
    build.transform = before * math::from_axes(x, math::cross(out, x), out, center);
    use(Material::steel, {0.55f, 0.55f, 0.55f});
    build.cylinder({0, 0, 0}, {0, 0, radius * 0.32f}, radius, 22);
    use(Material::polymer, {0.72f, 0.70f, 0.62f});
    build.glowing(0.25f);
    build.cylinder({0, 0, radius * 0.2f}, {0, 0, radius * 0.335f}, radius * 0.86f, 22);
    build.glowing(0.0f);
    for (int i = 0; i <= 8; ++i) {
        const float a = 3.93f - 4.71f * static_cast<float>(i) / 8;
        use(Material::polymer, {0.02f, 0.02f, 0.02f});
        const Vec3 d{std::cos(a), std::sin(a), 0};
        build.cylinder(d * (radius * 0.62f) + Vec3{0, 0, radius * 0.34f}, d * (radius * 0.78f) + Vec3{0, 0, radius * 0.34f}, radius * 0.022f, 4);
    }
    const float a = 3.93f - 4.71f * value;
    use(Material::polymer, {0.55f, 0.03f, 0.02f});
    build.cylinder({0, 0, radius * 0.35f}, Vec3{std::cos(a), std::sin(a), 0} * (radius * 0.7f) + Vec3{0, 0, radius * 0.35f}, radius * 0.03f, 4);
    build.transform = before;
}

void Kit::cabinet(Vec3 base, Vec3 facing, Vec3 size, Rgb paint) {
    const Vec3 out = math::normalize(facing);
    const Vec3 x = math::cross({0, 1, 0}, out);
    const math::Mat4 before = build.transform;
    build.transform = before * math::from_axes(x, {0, 1, 0}, out, base);
    use(Material::painted_metal, paint);
    build.box({0, size.y / 2, 0}, size);
    const float front = size.z / 2;
    build.box({0, size.y / 2, front + 0.008f}, {size.x - 0.05f, size.y - 0.05f, 0.016f});
    build.box({0, size.y + 0.012f, 0.01f}, {size.x + 0.04f, 0.024f, size.z + 0.05f});
    use(Material::steel, {0.5f, 0.5f, 0.5f});
    build.box({size.x * 0.36f, size.y * 0.52f, front + 0.03f}, {0.022f, 0.11f, 0.028f});
    for (const float y : {0.16f, 0.84f}) {
        build.cylinder({-size.x / 2 + 0.03f, size.y * y - 0.04f, front + 0.018f}, {-size.x / 2 + 0.03f, size.y * y + 0.04f, front + 0.018f}, 0.011f, 8);
    }
    use(Material::painted_metal, paint * 0.9f);
    louvres({0, size.y * 0.17f, front + 0.018f}, {1, 0, 0}, {0, 1, 0}, size.x * 0.55f, size.y * 0.13f, 5);
    build.transform = before;
}

void Kit::plate(const Patch& patch, Vec3 center, Vec3 right, Vec3 up, float height, float wear, int box) {
    const Vec3 x = math::normalize(right);
    const Vec3 y = math::normalize(up);
    const Vec3 out = math::cross(x, y);
    const math::Mat4 before = build.transform;
    build.transform = before * math::from_axes(x, y, out, center);
    use(Material::steel, {0.55f, 0.55f, 0.54f});
    build.box({0, 0, 0.004f}, {height * patch.shape + 0.02f, height + 0.02f, 0.008f});
    for (const float sx : {-1.0f, 1.0f}) {
        for (const float sy : {-1.0f, 1.0f}) {
            bolt({sx * (height * patch.shape / 2 - 0.02f), sy * (height / 2 - 0.02f), 0.010f}, {0, 0, 1}, 0.006f);
        }
    }
    stick(patch, {0, 0, 0.008f}, {1, 0, 0}, {0, 1, 0}, height, wear, {}, box);
    build.transform = before;
}

void Kit::side_of(int box, int side, float low, float high, float from, float to) {
    const render::SolidBox& solid = look.boxes[static_cast<std::size_t>(box)];
    const Vec3 a = solid.center - solid.half;
    const Vec3 b = solid.center + solid.half;
    low = std::max(low, a.y);
    high = std::min(high, b.y);
    from = std::max(from, side < 2 ? a.z : a.x);
    to = std::min(to, side < 2 ? b.z : b.x);
    if (high <= low + 1e-4f || to <= from + 1e-4f) {
        return;
    }
    switch (side) {
        case 0: build.quad({b.x, low, to}, {b.x, low, from}, {b.x, high, from}, {b.x, high, to}); break;
        case 1: build.quad({a.x, low, from}, {a.x, low, to}, {a.x, high, to}, {a.x, high, from}); break;
        case 2: build.quad({from, low, b.z}, {to, low, b.z}, {to, high, b.z}, {from, high, b.z}); break;
        default: build.quad({to, low, a.z}, {from, low, a.z}, {from, high, a.z}, {to, high, a.z}); break;
    }
}

void Kit::flood_lamp(Vec3 center, Vec3 target, float size, Rgb color, float brightness, bool failing) {
    const Vec3 out = math::normalize(target - center);
    const Vec3 x = math::normalize(math::cross({0, 1, 0}, out));
    const Vec3 y = math::cross(out, x);
    const math::Mat4 before = build.transform;
    build.transform = before * math::from_axes(x, y, out, center);
    use(Material::painted_metal, rgb(0x2e3133));
    build.box({0, 0, -0.10f}, {size * 1.16f, size * 0.86f, 0.10f});
    for (int i = -3; i <= 3; ++i) {  // cooling fins
        build.box({static_cast<float>(i) * size * 0.14f, 0, -0.19f}, {0.012f, size * 0.7f, 0.08f});
    }
    build.box({0, size * 0.44f, 0.0f}, {size * 1.16f, 0.02f, 0.16f});
    build.material = Material::polymer;
    build.tint = color;
    build.glowing(60.0f, failing);
    build.box({0, 0, -0.045f}, {size, size * 0.7f, 0.02f});
    build.glowing(0.0f);
    build.transform = before;
    look.lamps.push_back({center + out * 0.02f, x * (size / 2), y * (size * 0.35f), color, brightness, failing});
}

render::LevelLook Kit::finish() {
    look.mesh = build.take();
    look.prints = prints_.take();
    look.picture = sheet_.take();
    return std::move(look);
}

void oil_drum(Kit& kit, Vec3 base, Rgb paint, float turn) {
    const math::Mat4 before = kit.build.transform;
    kit.build.transform = before * math::translation(base) * math::rotation_y(turn);
    kit.use(Material::painted_metal, paint);
    // Two rolling hoops and a rim at both ends.
    const Vec3 profile[] = {{0.0f, 0.03f, 0},  {0.275f, 0.03f, 0}, {0.285f, 0.0f, 0},  {0.295f, 0.01f, 0},
                            {0.288f, 0.05f, 0}, {0.288f, 0.28f, 0}, {0.300f, 0.30f, 0}, {0.288f, 0.32f, 0},
                            {0.288f, 0.56f, 0}, {0.300f, 0.58f, 0}, {0.288f, 0.60f, 0}, {0.288f, 0.84f, 0},
                            {0.297f, 0.87f, 0}, {0.285f, 0.88f, 0}, {0.275f, 0.86f, 0}, {0.0f, 0.86f, 0}};
    kit.build.turned({}, profile, 28);
    kit.use(Material::steel);
    kit.build.cylinder({0.18f, 0.86f, 0}, {0.18f, 0.885f, 0}, 0.035f, 10);
    kit.build.cylinder({-0.2f, 0.86f, 0.03f}, {-0.2f, 0.878f, 0.03f}, 0.02f, 8);
    kit.build.transform = before;
}

void pallet(Kit& kit, Vec3 base, float turn) {
    const math::Mat4 before = kit.build.transform;
    kit.build.transform = before * math::translation(base) * math::rotation_y(turn);
    kit.use(Material::wood, {0.85f, 0.8f, 0.72f});
    for (const float z : {-0.36f, 0.0f, 0.36f}) {
        kit.build.shift_texture();
        kit.build.box({0, 0.011f, z}, {1.2f, 0.022f, 0.10f});
        for (const float x : {-0.53f, 0.0f, 0.53f}) {
            kit.build.box({x, 0.061f, z}, {0.14f, 0.078f, 0.10f});
        }
        kit.build.box({0, 0.111f, z}, {1.2f, 0.022f, 0.10f});
    }
    for (int i = 0; i < 5; ++i) {
        kit.build.shift_texture();
        kit.build.box({-0.53f + 0.265f * static_cast<float>(i), 0.133f, 0}, {0.14f, 0.022f, 0.8f});
    }
    kit.build.transform = before;
}

void wooden_crate(Kit& kit, int box) {
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const math::Mat4 before = kit.build.transform;
    kit.build.attach(box);
    const Vec3 h = solid.half;
    const float shade = kit.between(0.75f, 1.05f);
    const Rgb tint{shade, shade * 0.95f, shade * 0.86f};
    constexpr float board = 0.024f;
    kit.use(Material::wood, tint * 0.8f, 0.8f);
    kit.build.box(solid.center, (h - Vec3{board, board, board}) * 2.0f);
    for (int side = 0; side < 5; ++side) {
        // Four sides and the lid, each built facing +z.
        const math::Mat4 turn = side < 4 ? math::rotation_y(static_cast<float>(side) * math::pi / 2)
                                         : math::rotation_x(-math::pi / 2);
        const float reach = side < 4 ? h.z : h.y;
        kit.build.transform = math::translation(solid.center) * turn;
        const float width = h.x * 2;
        const float height = side < 4 ? h.y * 2 : h.z * 2;
        constexpr int planks = 6;
        for (int i = 0; i < planks; ++i) {
            const float y = height * ((static_cast<float>(i) + 0.5f) / planks - 0.5f);
            kit.use(Material::wood, tint * kit.between(0.78f, 1.08f));
            kit.build.box({0, y, reach - board * 0.7f + kit.between(-0.002f, 0.002f)},
                          {width - 0.03f, height / planks - 0.007f, board * 0.8f});
        }
        kit.use(Material::wood, tint * 0.95f);
        for (const float x : {-1.0f, 1.0f}) {
            kit.build.shift_texture();
            kit.build.box({x * (width / 2 - 0.055f), 0, reach + board * 0.1f}, {0.11f, height, board});
        }
        for (const float y : {-1.0f, 1.0f}) {
            kit.build.shift_texture();
            kit.build.box({0, y * (height / 2 - 0.055f), reach + board * 0.05f}, {width - 0.22f, 0.11f, board});
        }
        if (side < 4) {
            const float slope = std::atan2(height - 0.22f, width - 0.22f);
            kit.build.transform = kit.build.transform * math::rotation_z(side % 2 == 0 ? slope : -slope);
            kit.build.box({0, 0, reach + board * 0.02f}, {std::hypot(width - 0.22f, height - 0.22f) - 0.06f, 0.10f, board * 0.9f});
        }
        kit.use(Material::steel, {}, 0.9f);
        kit.build.transform = math::translation(solid.center) * turn;
        for (const float x : {-1.0f, 1.0f}) {
            for (const float y : {-1.0f, 1.0f}) {
                for (const float d : {0.02f, 0.085f}) {
                    kit.bolt({x * (width / 2 - 0.05f), y * (height / 2 - d), reach + board * 0.6f}, {0, 0, 1}, 0.005f);
                }
            }
        }
    }
    kit.build.transform = before;
    static constexpr const char* marks[] = {"FRAGILE", "THIS WAY UP", "KEEP DRY", "HANDLE WITH CARE"};
    const Patch mark = kit.words(marks[kit.pick(4)], 0x14110f, 48, render::Painter::Face::stencil);
    const float z = solid.center.z + h.z + board * 0.62f;
    kit.stick(mark, {solid.center.x, solid.center.y + 0.22f, z}, {1, 0, 0}, {0, 1, 0}, 0.13f, 0.7f, {}, box);
    kit.build.detach();
}

void concrete_barrier(Kit& kit, int box) {
    const render::SolidBox solid = kit.look.boxes[static_cast<std::size_t>(box)];
    const bool along_z = solid.half.z > solid.half.x;
    const float length = std::max(solid.half.x, solid.half.z) * 2;
    const math::Mat4 before = kit.build.transform;
    kit.build.transform = math::translation(solid.center - Vec3{0, solid.half.y, 0}) *
                          math::rotation_y(along_z ? 0.0f : math::pi / 2);
    kit.build.attach(box);
    kit.use(Material::concrete, {}, 1.0f);
    const float z = length / 2 - 0.01f;
    // Wide foot, steep slope, narrow top: a wheel climbs it and falls back.
    const Vec3 foot[] = {{-0.29f, 0.0f, 0}, {0.29f, 0.0f, 0}, {0.29f, 0.09f, 0}, {-0.29f, 0.09f, 0}};
    const Vec3 slope[] = {{-0.29f, 0.09f, 0}, {0.29f, 0.09f, 0}, {0.155f, 0.34f, 0}, {-0.155f, 0.34f, 0}};
    const Vec3 upper[] = {{-0.155f, 0.34f, 0}, {0.155f, 0.34f, 0}, {0.09f, 0.93f, 0}, {0.075f, 0.95f, 0},
                          {-0.075f, 0.95f, 0}, {-0.09f, 0.93f, 0}};
    kit.build.extruded(foot, -z, z);
    kit.build.extruded(slope, -z, z);
    kit.build.extruded(upper, -z, z);
    kit.use(Material::steel);
    for (const float end : {-1.0f, 1.0f}) {
        const Vec3 loop[] = {{0, 0.95f, end * (z - 0.5f) - 0.09f}, {0, 1.02f, end * (z - 0.5f) - 0.08f},
                             {0, 1.02f, end * (z - 0.5f) + 0.08f}, {0, 0.95f, end * (z - 0.5f) + 0.09f}};
        kit.build.pipe(loop, 0.009f, 6);
    }
    // Warning colours on the upper part of both sides.
    const Patch stripes = kit.drawing("barrier", 360, 60, [](render::Painter& sheet, int x, int y) {
        sheet.rectangle(x, y, 360, 60, {0xc9c4b4, 1.0f});
        sheet.stripes(x, y, 360, 60, 30, {0x9b1c14, 1.0f});
    });
    const Vec3 up = math::normalize(Vec3{-0.065f, 0.59f, 0});
    kit.stick(stripes, {0.1225f, 0.63f, 0}, {0, 0, -1}, up, (length - 0.1f) / stripes.shape, 0.75f, {}, box);
    kit.stick(stripes, {-0.1225f, 0.63f, 0}, {0, 0, 1}, {-up.x, up.y, 0}, (length - 0.1f) / stripes.shape, 0.75f, {}, box);
    kit.build.transform = before;
    kit.build.detach();
}

void rubbish(Kit& kit, Vec3 low, Vec3 high, int count) {
    const auto buried = [&](Vec3 p) {
        return std::any_of(kit.look.boxes.begin(), kit.look.boxes.end(), [&](const render::SolidBox& box) {
            return !box.see_through && box.center.y + box.half.y > 0.05f &&
                   std::abs(p.x - box.center.x) < box.half.x + 0.05f && std::abs(p.z - box.center.z) < box.half.z + 0.05f;
        });
    };
    const math::Mat4 before = kit.build.transform;
    for (int i = 0; i < count; ++i) {
        const Vec3 p{kit.between(low.x, high.x), low.y, kit.between(low.z, high.z)};
        if (buried(p)) {
            continue;
        }
        kit.build.attach(0, 2);
        kit.build.transform = math::translation(p) * math::rotation_y(kit.between(0.0f, 6.28f));
        switch (kit.pick(6)) {
            case 0:  // a flattened carton
                kit.use(Material::wood, Rgb{0.62f, 0.50f, 0.36f} * kit.between(0.6f, 1.0f));
                kit.build.box({0, 0.008f, 0}, {kit.between(0.2f, 0.5f), 0.012f, kit.between(0.15f, 0.35f)});
                break;
            case 1:  // paper
                kit.use(Material::polymer, Rgb{0.7f, 0.68f, 0.62f} * kit.between(0.5f, 0.9f));
                kit.build.quad({-0.1f, 0.006f, 0.14f}, {0.1f, 0.012f, 0.14f}, {0.1f, 0.006f, -0.14f}, {-0.1f, 0.018f, -0.14f});
                break;
            case 2: {  // a can, its paint worn
                constexpr std::array<Rgb, 3> paints{{{0.42f, 0.12f, 0.09f}, {0.14f, 0.24f, 0.36f}, {0.34f, 0.33f, 0.30f}}};
                kit.use(Material::steel, paints[static_cast<std::size_t>(i) % paints.size()]);
                kit.build.cylinder({-0.06f, 0.033f, 0}, {0.06f, 0.033f, 0}, 0.033f, 12);
                break;
            }
            case 3:  // a length of wood
                kit.use(Material::wood, Rgb{0.8f, 0.75f, 0.68f} * kit.between(0.6f, 1.0f));
                kit.build.box({0, 0.018f, 0}, {kit.between(0.3f, 0.9f), 0.035f, 0.07f});
                break;
            default:  // stones
                for (int k = 0; k < 4; ++k) {
                    const float r = kit.between(0.008f, 0.028f);
                    kit.use(Material::concrete, Rgb{0.7f, 0.68f, 0.65f} * kit.between(0.5f, 1.0f));
                    kit.build.ball({kit.between(-0.2f, 0.2f), r * 0.5f, kit.between(-0.2f, 0.2f)}, {r * 1.3f, r * 0.8f, r}, 7);
                }
                break;
        }
    }
    kit.build.transform = before;
    kit.build.detach();
}

}  // namespace client
