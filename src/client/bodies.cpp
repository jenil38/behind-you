#include "bodies.hpp"

#include <vector>

#include "body_parts.hpp"

namespace client {
namespace {

// ---- People ----

// Clothes hang on any body with these joints, so the mimic wears them as well.
struct Cloth {
    Clay trousers, jacket, boots, soles, vest;
};
Cloth dress(const Biped& j, bool torn) {
    Cloth c;
    const float leg = j.hip.y - j.knee.y;
    const float arm = math::length(j.elbow - j.shoulder);

    c.trousers.melt = 0.05f;
    c.trousers.bone = pelvis;
    c.trousers.ball(j.pelvis + Vec3{0, -0.005f, 0}, {0.158f, 0.110f, 0.112f});
    for (const float s : sides) {
        c.trousers.bone = pelvis;
        c.trousers.ball(on(s, {0.072f, j.pelvis.y - 0.050f, j.pelvis.z + 0.045f}), {0.086f, 0.090f, 0.080f});
        c.trousers.bone = left_or_right(s, thigh_l);
        c.trousers.limb(on(s, j.hip), on(s, j.knee), 0.090f, 0.066f);
        c.trousers.melt = 0.02f;
        c.trousers.block(on(s, {j.hip.x + 0.076f, j.hip.y - leg * 0.55f, 0.0f}), {0.020f, 0.080f, 0.062f}, 0.014f);
        c.trousers.melt = 0.04f;
        c.trousers.bone = left_or_right(s, shin_l);
        const Vec3 low = math::lerp(j.knee, j.ankle, torn ? 0.60f : 0.66f);
        c.trousers.limb(on(s, j.knee), on(s, low), 0.066f, 0.064f);
        c.trousers.ball(on(s, math::lerp(j.knee, j.ankle, 0.32f) + Vec3{0, 0, 0.026f}), {0.054f, 0.095f, 0.052f});
    }
    c.trousers.relief = [j, leg, torn](Vec3 p) {
        const float knee = near(p.y, j.knee.y + 0.01f, 0.17f);
        const float crotch = near(p.y, j.hip.y - 0.04f, 0.13f);
        const float cuff = near(p.y, j.knee.y - leg * 0.60f, 0.12f);
        return folds(p, p.y + 0.35f * std::abs(p.x) - 0.2f * p.z, 0.0022f + 0.0050f * knee + 0.0040f * crotch + 0.0062f * cuff + (torn ? 0.003f : 0.0f));
    };

    c.jacket.melt = 0.06f;
    c.jacket.bone = spine;
    c.jacket.ball(math::lerp(j.pelvis, j.spine, 0.45f), {0.160f, 0.095f, 0.118f});
    c.jacket.ball(j.spine, {0.146f, 0.150f, 0.110f});
    c.jacket.bone = chest;
    c.jacket.ball(j.chest + Vec3{0, 0.045f, 0.0f}, {0.172f, 0.185f, 0.122f});
    c.jacket.limb({-j.shoulder.x + 0.03f, j.shoulder.y, j.shoulder.z}, {j.shoulder.x - 0.03f, j.shoulder.y, j.shoulder.z}, 0.068f, 0.068f);
    c.jacket.melt = 0.03f;
    c.jacket.limb({0, j.neck.y - 0.035f, j.neck.z}, {0, j.neck.y + 0.030f, j.neck.z - 0.008f}, 0.070f, 0.064f);
    for (const float s : sides) {
        c.jacket.melt = 0.05f;
        c.jacket.bone = left_or_right(s, arm_l);
        c.jacket.ball(on(s, j.shoulder + Vec3{0.012f, -0.012f, 0}), {0.068f, 0.074f, 0.068f});
        c.jacket.limb(on(s, j.shoulder), on(s, j.elbow), 0.062f, 0.051f);
        c.jacket.bone = left_or_right(s, forearm_l);
        c.jacket.limb(on(s, j.elbow), on(s, math::lerp(j.elbow, j.wrist, torn ? 0.55f : 0.90f)), 0.052f, 0.041f);
    }
    c.jacket.relief = [j, arm, torn](Vec3 p) {
        const Vec3 q{std::abs(p.x), p.y, p.z};
        const Vec3 axis = math::normalize(j.elbow - j.shoulder);
        const float s = math::dot(q - j.shoulder, axis);
        const float sleeve = smooth(j.shoulder.x - 0.03f, j.shoulder.x + 0.03f, q.x);
        const float elbow = near(s, arm, 0.13f) * sleeve;
        const float pit = near(s, 0.05f, 0.11f) * near(q.y, j.shoulder.y - 0.09f, 0.10f);
        const float waist = near(p.y, j.spine.y - 0.02f, 0.14f) * (1.0f - sleeve);
        const float along = sleeve > 0.5f ? s : p.y + 0.3f * p.x;
        return folds(p, along, 0.0018f + 0.0052f * elbow + 0.0040f * pit + 0.0038f * waist + (torn ? 0.003f : 0.0f));
    };

    c.boots.melt = 0.03f;
    c.soles.melt = 0.01f;
    for (const float s : sides) {
        const Vec3 ankle = on(s, j.ankle);
        c.boots.bone = left_or_right(s, shin_l);
        c.boots.limb(ankle + Vec3{0, 0.175f, 0.004f}, ankle + Vec3{0, 0.035f, 0.002f}, 0.057f, 0.048f);
        c.boots.bone = left_or_right(s, foot_l);
        c.boots.limb(ankle + Vec3{0, -0.022f, 0.015f}, on(s, j.toe) + Vec3{0, 0.022f, 0.030f}, 0.046f, 0.039f);
        c.boots.ball(on(s, j.toe) + Vec3{0, 0.020f, 0.012f}, {0.045f, 0.040f, 0.062f});
        c.boots.ball(ankle + Vec3{0, -0.036f, 0.036f}, {0.037f, 0.044f, 0.038f});
        c.soles.bone = left_or_right(s, foot_l);
        c.soles.block(on(s, {(j.ankle.x + j.toe.x) * 0.5f, 0.013f, (j.ankle.z + j.toe.z) * 0.5f + 0.004f}), {0.044f, 0.013f, 0.128f}, 0.012f,
                      math::rotation_y(-s * 0.05f));
    }
    c.boots.relief = [](Vec3 p) { return 0.0016f * std::sin(p.y * 90.0f + 3.0f * bumps(p * 12.0f)) * smooth(0.08f, 0.16f, p.y); };

    c.vest.melt = 0.03f;
    c.vest.bone = chest;
    const Vec3 middle = j.chest + Vec3{0, 0.012f, 0};
    c.vest.block(middle + Vec3{0, 0, -0.112f}, {0.132f, 0.158f, 0.026f}, 0.022f);
    c.vest.block(middle + Vec3{0, 0.010f, 0.118f}, {0.132f, 0.165f, 0.024f}, 0.022f);
    for (const float s : sides) {
        c.vest.limb(middle + on(s, {0.085f, 0.135f, -0.108f}), {s * 0.092f, j.shoulder.y + 0.066f, j.shoulder.z}, 0.019f, 0.021f);
        c.vest.limb({s * 0.092f, j.shoulder.y + 0.066f, j.shoulder.z}, middle + on(s, {0.085f, 0.145f, 0.112f}), 0.021f, 0.019f);
    }
    c.vest.bone = spine;
    c.vest.block(j.spine + Vec3{0, 0.030f, 0.002f}, {0.164f, 0.062f, 0.126f}, 0.058f);
    c.vest.relief = [](Vec3 p) {
        // Rows of webbing for hanging things on.
        const float row = std::sin(p.y * 165.0f);
        return 0.0016f * smooth(-0.25f, 0.25f, row) + 0.0008f * bumps(p * 30.0f);
    };
    return c;
}

// Pouches, buckles, laces: everything on a person that has edges.
void gear(MeshBuilder& b, const Biped& j) {
    const Vec3 middle = j.chest + Vec3{0, 0.012f, 0};
    const Rgb cloth = rgb(0x5d6458);
    const Rgb dark = rgb(0x2c3132);
    b.bevel = 0.006f;
    b.bone = spine;
    b.material = Material::fabric;
    for (const float x : {-0.088f, 0.0f, 0.088f}) {  // magazines on the belly
        b.tint = cloth;
        b.box({x, j.spine.y + 0.035f, -0.148f}, {0.074f, 0.115f, 0.040f});
        b.tint = cloth * 1.25f;
        b.box({x, j.spine.y + 0.082f, -0.152f}, {0.078f, 0.040f, 0.044f});
        b.material = Material::polymer;
        b.tint = dark;
        b.box({x, j.spine.y + 0.066f, -0.176f}, {0.020f, 0.014f, 0.006f});
        b.material = Material::fabric;
    }
    for (const float s : sides) {
        b.tint = cloth * 0.9f;
        b.box({s * 0.172f, j.spine.y + 0.020f, 0.020f}, {0.046f, 0.120f, 0.100f});
        b.tint = cloth * 1.2f;
        b.box({s * 0.174f, j.spine.y + 0.068f, 0.020f}, {0.050f, 0.034f, 0.104f});
    }
    b.bone = chest;
    // Radio on the left of the chest, its cable and its aerial.
    b.material = Material::polymer;
    b.tint = dark;
    b.box(middle + Vec3{-0.088f, 0.090f, -0.150f}, {0.052f, 0.090f, 0.030f});
    b.cylinder(middle + Vec3{-0.104f, 0.135f, -0.150f}, middle + Vec3{-0.112f, 0.300f, -0.140f}, 0.0045f, 8);
    b.tint = {0.12f, 0.55f, 0.18f};
    b.glowing(1.5f);
    b.box(middle + Vec3{-0.078f, 0.122f, -0.1655f}, {0.008f, 0.004f, 0.002f});
    b.glowing(0.0f);
    b.tint = dark;
    const Vec3 wire[] = {middle + Vec3{-0.080f, 0.138f, -0.150f}, middle + Vec3{-0.060f, 0.190f, -0.120f}, {-0.075f, j.neck.y + 0.06f, -0.03f}, {-0.092f, j.head.y + 0.03f, 0.005f}};
    b.pipe(wire, 0.0035f, 6);
    // Pack on the back.
    b.material = Material::fabric;
    b.bevel = 0.022f;
    b.tint = cloth * 0.95f;
    b.box(middle + Vec3{0, 0.020f, 0.178f}, {0.215f, 0.285f, 0.090f});
    b.box(middle + Vec3{0, -0.050f, 0.232f}, {0.170f, 0.130f, 0.045f});
    b.bevel = 0.005f;
    b.tint = dark;
    for (const float x : {-0.068f, 0.068f}) {
        b.box(middle + Vec3{x, 0.020f, 0.2265f}, {0.018f, 0.290f, 0.006f});
    }
    b.material = Material::polymer;
    for (const float x : {-0.068f, 0.068f}) {
        b.box(middle + Vec3{x, 0.095f, 0.231f}, {0.026f, 0.030f, 0.008f});
    }
    // Belt with its buckle.
    b.bone = pelvis;
    b.tint = dark;
    b.box({0, j.pelvis.y + 0.055f, -0.120f}, {0.050f, 0.036f, 0.010f});
    // Knee pads and laces.
    for (const float s : sides) {
        b.bone = left_or_right(s, shin_l);
        b.bevel = 0.012f;
        b.tint = rgb(0x34393a);
        b.box(on(s, j.knee) + Vec3{0, 0.004f, -0.062f}, {0.098f, 0.135f, 0.030f});
        b.box(on(s, j.knee) + Vec3{0, 0.004f, -0.076f}, {0.066f, 0.085f, 0.018f});
        b.bevel = 0.003f;
        b.tint = rgb(0x0f1010);
        for (int i = 0; i < 5; ++i) {
            const float y = 0.035f + 0.027f * static_cast<float>(i);
            b.cylinder(on(s, j.ankle) + Vec3{-0.024f, y, -0.047f}, on(s, j.ankle) + Vec3{0.024f, y + 0.012f, -0.047f}, 0.0032f, 5);
            b.cylinder(on(s, j.ankle) + Vec3{0.024f, y, -0.047f}, on(s, j.ankle) + Vec3{-0.024f, y + 0.012f, -0.047f}, 0.0032f, 5);
        }
    }
}

// Helmet, gas mask and headset. `at` is the skull's base.
void masked_head(MeshData& plain, MeshData& colored, Vec3 at, float cell) {
    const Vec3 skull = at + Vec3{0, 0.092f, 0.004f};
    Clay hood;
    hood.bone = head;
    hood.melt = 0.03f;
    hood.ball(skull, {0.083f, 0.112f, 0.098f});
    hood.bone = chest;
    hood.limb(at + Vec3{0, -0.100f, 0.014f}, at + Vec3{0, -0.045f, 0.010f}, 0.062f, 0.057f);
    hood.bone = head;
    hood.limb(at + Vec3{0, -0.045f, 0.010f}, at + Vec3{0, 0.020f, 0.004f}, 0.057f, 0.060f);
    hood.relief = [](Vec3 p) { return folds(p, p.y + 0.3f * p.x, 0.0014f); };

    Clay mask;
    mask.bone = head;
    mask.melt = 0.022f;
    mask.ball(at + Vec3{0, 0.080f, -0.034f}, {0.072f, 0.092f, 0.078f});
    mask.ball(at + Vec3{0, 0.030f, -0.070f}, {0.050f, 0.044f, 0.050f});
    mask.limb(at + Vec3{0, 0.030f, -0.095f}, at + Vec3{0, 0.022f, -0.132f}, 0.032f, 0.030f);
    for (const float s : sides) {
        mask.limb(at + Vec3{s * 0.030f, 0.030f, -0.090f}, at + Vec3{s * 0.056f, 0.014f, -0.116f}, 0.024f, 0.026f);
        mask.limb(at + Vec3{s * 0.033f, 0.103f, -0.088f}, at + Vec3{s * 0.037f, 0.102f, -0.106f}, 0.034f, 0.033f);
    }

    Clay shell;
    shell.bone = head;
    shell.melt = 0.012f;
    shell.ball(skull + Vec3{0, 0.024f, 0.003f}, {0.118f, 0.116f, 0.137f});
    shell.carve = true;
    shell.block(at + Vec3{0, -0.030f, 0.0f}, {0.2f, 0.115f, 0.2f}, 0.004f);
    shell.block(at + Vec3{0, 0.030f, -0.165f}, {0.2f, 0.110f, 0.095f}, 0.010f, math::rotation_x(-0.18f));
    shell.carve = false;
    shell.limb(at + Vec3{-0.055f, 0.151f, -0.118f}, at + Vec3{0.055f, 0.151f, -0.118f}, 0.006f, 0.006f);

    Clay stripe;
    stripe.bone = head;
    stripe.melt = 0.004f;
    stripe.ball(skull + Vec3{0, 0.024f, 0.003f}, {0.1205f, 0.1185f, 0.1395f});
    stripe.carve = true;
    stripe.block(at + Vec3{0, 0.0f, 0.0f}, {0.2f, 0.165f, 0.2f}, 0.002f);
    for (const float s : sides) {
        stripe.block(at + Vec3{s * 0.130f, 0.15f, 0}, {0.100f, 0.2f, 0.2f}, 0.002f);
    }
    stripe.carve = false;

    const Clay* all[] = {&hood, &mask, &shell};
    join(plain, hood.mesh(cell * 1.3f, Material::fabric, rgb(0x363b3b), all));
    join(plain, mask.mesh(cell, Material::polymer, rgb(0x2b2e2f), all));
    join(colored, shell.mesh(cell, Material::painted_metal, {0.85f, 0.85f, 0.85f}, all));
    join(plain, stripe.mesh(cell, Material::painted_metal, rgb(0xdfe3de), all));

    MeshBuilder b;
    b.bone = head;
    b.bevel = 0.004f;
    for (const float s : sides) {
        // Eye glasses in their rings.
        const Vec3 eye = at + Vec3{s * 0.037f, 0.102f, -0.128f};
        const Vec3 out = math::normalize(Vec3{s * 0.16f, 0.02f, -1.0f});
        b.material = Material::steel;
        b.tint = {0.22f, 0.22f, 0.22f};
        b.cylinder(eye, eye + out * 0.012f, 0.0335f, 28);
        b.material = Material::glass;
        b.tint = {0.55f, 0.62f, 0.62f};
        b.cone(eye + out * 0.004f, eye + out * 0.0150f, 0.0285f, 0.022f, 28);
        // Filters.
        const Vec3 way = math::normalize(Vec3{s * 0.62f, -0.26f, -0.74f});
        const Vec3 from = at + Vec3{s * 0.060f, 0.012f, -0.122f};
        b.material = Material::polymer;
        b.tint = rgb(0x4b514e);
        b.cylinder(from, from + way * 0.018f, 0.024f, 20);
        b.cylinder(from + way * 0.018f, from + way * 0.052f, 0.037f, 26);
        b.tint = rgb(0x111212);
        b.cylinder(from + way * 0.052f, from + way * 0.054f, 0.031f, 22);
        for (int i = 0; i < 3; ++i) {
            b.tint = rgb(0x3a3f3d);
            b.cylinder(from + way * (0.022f + 0.010f * static_cast<float>(i)), from + way * (0.026f + 0.010f * static_cast<float>(i)), 0.0385f, 26);
        }
        // Headset and helmet rail.
        const Vec3 ear = at + Vec3{s * 0.083f, 0.075f, 0.018f};
        b.tint = rgb(0x3f4543);
        b.bevel = 0.012f;
        b.box(ear + Vec3{s * 0.012f, 0, 0}, {0.034f, 0.076f, 0.060f});
        b.bevel = 0.004f;
        b.box(at + Vec3{s * 0.1165f, 0.118f, 0.010f}, {0.010f, 0.022f, 0.110f});
        // Straps of the mask.
        b.material = Material::fabric;
        b.tint = rgb(0x141515);
        const Vec3 strap[] = {at + Vec3{s * 0.062f, 0.055f, -0.070f}, at + Vec3{s * 0.086f, 0.052f, -0.030f}, at + Vec3{s * 0.084f, 0.050f, 0.050f}};
        b.pipe(strap, 0.006f, 6);
        b.material = Material::polymer;
    }
    // Outlet valve, plate for night glasses, a lamp at the back of the helmet.
    b.tint = rgb(0x151616);
    b.cylinder(at + Vec3{0, 0.022f, -0.150f}, at + Vec3{0, 0.021f, -0.166f}, 0.026f, 22);
    b.tint = rgb(0x262928);
    b.box(at + Vec3{0, 0.176f, -0.127f}, {0.046f, 0.040f, 0.012f});
    b.tint = {1.0f, 0.10f, 0.04f};
    b.glowing(5.0f);
    b.box(at + Vec3{0, 0.140f, 0.1440f}, {0.022f, 0.010f, 0.006f});
    b.glowing(0.0f);
    join(plain, b.take());
}

}  // namespace

const Biped human_joints{
    {0, 0.970f, 0.0f},      {0, 1.100f, 0.004f},     {0, 1.260f, 0.008f},     {0, 1.490f, 0.012f},   {0, 1.585f, 0.0f},
    {0.185f, 1.425f, 0.012f}, {0.3485f, 1.1915f, 0.018f}, {0.4885f, 0.9835f, -0.017f},
    {0.092f, 0.925f, 0.0f}, {0.100f, 0.495f, -0.012f}, {0.104f, 0.085f, 0.018f}, {0.112f, 0.030f, -0.145f}};

const Biped mimic_joints{
    {0, 1.000f, 0.0f},      {0, 1.140f, 0.010f},     {0, 1.310f, 0.020f},     {0, 1.545f, 0.012f},   {0, 1.800f, -0.060f},
    {0.180f, 1.475f, 0.016f}, {0.365f, 1.190f, 0.022f}, {0.560f, 0.860f, -0.030f},
    {0.088f, 0.950f, 0.0f}, {0.098f, 0.505f, -0.014f}, {0.104f, 0.085f, 0.018f}, {0.112f, 0.030f, -0.145f}};

Mat4 Hand::frame() const { return math::from_axes(along, palm, math::cross(along, palm), wrist); }

Hand modelled_hand(const Biped& j) {
    const Vec3 d = math::normalize(j.wrist - j.elbow);
    const Vec3 inward{-1, 0, 0};
    return {j.wrist, d, math::normalize(inward - d * math::dot(inward, d))};
}

BodyMesh make_human(float coarse) {
    BodyMesh out;
    const Biped& j = human_joints;
    const Cloth c = dress(j, false);
    Clay gloves;
    for (const float s : sides) {
        gloves.bone = left_or_right(s, hand_l);
        const Hand h = modelled_hand(j);
        hand(gloves, {on(s, h.wrist), on(s, h.along), on(s, h.palm)}, s, {});
    }
    const Clay* all[] = {&c.trousers, &c.jacket, &c.boots, &c.vest, &gloves};
    join(out.plain, c.trousers.mesh(0.0150f * coarse, Material::fabric, rgb(0x555c55), all));
    join(out.plain, c.jacket.mesh(0.0145f * coarse, Material::fabric, rgb(0x5f6a6a), all));
    // The vest, the helmet and the arm bands wear the player's colour.
    join(out.colored, c.vest.mesh(0.0120f * coarse, Material::fabric, {0.80f, 0.80f, 0.80f}, all));
    join(out.plain, c.boots.mesh(0.0130f * coarse, Material::polymer, rgb(0x3f362c), all));
    join(out.plain, c.soles.mesh(0.0130f * coarse, Material::polymer, rgb(0x1a1a1a), all));
    join(out.plain, gloves.mesh(0.0072f * coarse, Material::fabric, rgb(0x333737), all));
    MeshBuilder b;
    gear(b, j);
    join(out.plain, b.take());
    masked_head(out.plain, out.colored, j.head, 0.0085f * coarse);

    Clay bands;
    bands.melt = 0.004f;
    for (const float s : sides) {
        bands.bone = left_or_right(s, arm_l);
        bands.limb(on(s, math::lerp(j.shoulder, j.elbow, 0.42f)), on(s, math::lerp(j.shoulder, j.elbow, 0.62f)), 0.0605f, 0.0585f);
    }
    join(out.colored, bands.mesh(0.0065f * coarse, Material::fabric, {0.95f, 0.95f, 0.95f}));
    MeshBuilder p;
    p.material = Material::fabric;
    p.tint = {0.95f, 0.95f, 0.95f};
    p.bone = chest;
    p.bevel = 0.004f;
    const Vec3 middle = j.chest + Vec3{0, 0.012f, 0};
    p.box(middle + Vec3{0, 0.105f, 0.2255f}, {0.104f, 0.050f, 0.006f});
    p.box(middle + Vec3{0, -0.050f, 0.2560f}, {0.140f, 0.030f, 0.006f});
    p.box(middle + Vec3{0.078f, 0.095f, -0.1400f}, {0.060f, 0.036f, 0.006f});
    join(out.colored, p.take());
    return out;
}

// What only the one it hunts takes for a friend.
BodyMesh make_mimic(float coarse) {
    BodyMesh out;
    const Biped& j = mimic_joints;
    const Cloth c = dress(j, true);
    const Rgb pale{0.66f, 0.54f, 0.48f};

    Clay flesh;
    flesh.melt = 0.035f;
    flesh.bone = chest;
    flesh.limb(j.neck - Vec3{0, 0.06f, 0}, math::lerp(j.neck, j.head, 0.45f) + Vec3{0.012f, 0, 0.022f}, 0.050f, 0.038f);
    flesh.bone = head;
    flesh.limb(math::lerp(j.neck, j.head, 0.45f) + Vec3{0.012f, 0, 0.022f}, j.head + Vec3{0, 0.01f, 0}, 0.038f, 0.044f);
    // A face that has been pulled too long.
    flesh.ball(j.head + Vec3{0, 0.095f, -0.010f}, {0.079f, 0.100f, 0.098f});
    flesh.limb(j.head + Vec3{0, 0.060f, -0.060f}, j.head + Vec3{0, -0.130f, -0.088f}, 0.055f, 0.034f);
    flesh.melt = 0.015f;
    for (const float s : sides) {
        flesh.limb(j.head + Vec3{s * 0.020f, 0.118f, -0.098f}, j.head + Vec3{s * 0.058f, 0.112f, -0.076f}, 0.014f, 0.012f);
        flesh.limb(j.head + Vec3{s * 0.062f, 0.060f, -0.062f}, j.head + Vec3{s * 0.040f, 0.030f, -0.090f}, 0.016f, 0.010f);
    }
    flesh.carve = true;
    flesh.melt = 0.014f;
    flesh.ball(j.head + Vec3{0, -0.035f, -0.128f}, {0.036f, 0.092f, 0.060f});
    for (const float s : sides) {
        flesh.ball(j.head + Vec3{s * 0.034f, 0.094f, -0.108f}, {0.021f, 0.017f, 0.026f});
    }
    flesh.carve = false;
    flesh.melt = 0.03f;
    for (const float s : sides) {
        flesh.bone = left_or_right(s, forearm_l);
        flesh.limb(on(s, math::lerp(j.elbow, j.wrist, 0.35f)), on(s, j.wrist), 0.036f, 0.024f);
        flesh.bone = left_or_right(s, hand_l);
        const Hand h = modelled_hand(j);
        hand(flesh, {on(s, h.wrist), on(s, h.along), on(s, h.palm)}, s, {{0.12f, 0.35f, 0.45f}, 2.3f, 0.92f, 0.20f, 0.30f});
        flesh.melt = 0.03f;
    }
    flesh.relief = [](Vec3 p) { return 0.0028f * bumps(p * 26.0f) + 0.0016f * bumps(p * 60.0f); };
    flesh.paint = [j](Vec3 p, Vec3) {
        const float hands = smooth(j.elbow.x, j.wrist.x + 0.05f, std::abs(p.x));
        const float mouth = near(p.y, j.head.y - 0.035f, 0.13f) * near(p.x, 0.0f, 0.06f) * smooth(-0.07f, -0.10f, p.z - j.head.z);
        const float vein = smooth(0.10f, 0.75f, bumps(p * 17.0f) * 0.7f + bumps(p * 41.0f) * 0.5f);
        const Rgb base{1.0f - 0.72f * hands - 0.25f * vein, 1.0f - 0.80f * hands - 0.45f * vein, 1.0f - 0.80f * hands - 0.40f * vein};
        return Rgb{base.r * (1 - 0.55f * mouth), base.g * (1 - 0.90f * mouth), base.b * (1 - 0.90f * mouth)};
    };
    const Clay* all[] = {&c.trousers, &c.jacket, &c.boots, &c.vest, &flesh};
    join(out.plain, c.trousers.mesh(0.0150f * coarse, Material::fabric, rgb(0x4d504d), all));
    join(out.plain, c.jacket.mesh(0.0145f * coarse, Material::fabric, rgb(0x5b6262), all));
    join(out.plain, c.vest.mesh(0.0130f * coarse, Material::fabric, rgb(0x3b3833), all));
    join(out.plain, c.boots.mesh(0.0130f * coarse, Material::polymer, rgb(0x352c25), all));
    join(out.plain, c.soles.mesh(0.0130f * coarse, Material::polymer, rgb(0x0d0d0d), all));
    join(out.plain, flesh.mesh(0.0085f * coarse, Material::skin, pale, all));

    MeshBuilder b;
    b.bone = head;
    b.material = Material::polymer;
    b.tint = {0.62f, 0.55f, 0.42f};
    for (int i = 0; i < 26; ++i) {  // teeth all around the mouth
        const float a = math::pi * 2 * static_cast<float>(i) / 26;
        const Vec3 root = j.head + Vec3{0.034f * std::cos(a), -0.035f + 0.086f * std::sin(a), -0.112f + 0.006f * std::sin(a * 5.0f)};
        const Vec3 tip = root + Vec3{-0.014f * std::cos(a), -0.022f * std::sin(a), -0.010f};
        b.cone(root, tip, 0.0046f, 0.0010f, 6, false);
    }
    b.tint = {1.0f, 0.93f, 0.80f};
    b.glowing(1.1f);
    for (const float s : sides) {
        b.ball(j.head + Vec3{s * 0.034f, 0.094f, -0.090f}, {0.0062f, 0.0062f, 0.0062f}, 10);
    }
    b.glowing(0.0f);
    join(out.plain, b.take());
    Clay band;
    band.melt = 0.004f;
    band.bone = arm_l;
    band.limb(on(-1, math::lerp(j.shoulder, j.elbow, 0.42f)), on(-1, math::lerp(j.shoulder, j.elbow, 0.58f)), 0.0605f, 0.0585f);
    join(out.colored, band.mesh(0.0065f * coarse, Material::fabric, {0.7f, 0.7f, 0.7f}));
    return out;
}

// ---- The rifle ----

Hand rifle_grip() {
    const Vec3 along = math::normalize(Vec3{0.05f, 0.18f, -1.0f});
    const Vec3 left = {-1, 0, 0};
    return {{0.020f, -0.055f, 0.108f}, along, math::normalize(left - along * math::dot(left, along))};
}
Hand rifle_support() {
    const Vec3 along = math::normalize(Vec3{0.38f, 0.16f, -1.0f});
    const Vec3 up = math::normalize(Vec3{0.45f, 1.0f, 0.0f});
    return {{-0.058f, 0.004f, -0.225f}, along, math::normalize(up - along * math::dot(up, along))};
}

RifleMesh make_rifle() {
    RifleMesh out;
    MeshBuilder b;
    const Rgb black = rgb(0x1c1e20);
    const Rgb polymer = rgb(0x232626);
    const auto metal = [&](Rgb tint) {
        b.material = Material::painted_metal;
        b.tint = tint;
    };
    const auto plastic = [&](Rgb tint) {
        b.material = Material::polymer;
        b.tint = tint;
    };
    // An outline in the y-z plane, as wide as `width`. Points are {z, y}.
    const auto slab = [&](std::initializer_list<Vec3> outline, float width, float x = 0.0f) {
        b.transform = math::translation({x, 0, 0}) * math::rotation_y(math::pi / 2);
        // After the turn, the outline's x runs towards -z.
        std::vector<Vec3> points;
        for (const Vec3& p : outline) {
            points.push_back({-p.x, p.y, 0});
        }
        b.extruded(points, -width / 2, width / 2);
        b.transform = math::identity();
    };
    b.bevel = 0.0022f;
    // Lower receiver with the well for the magazine.
    metal(black);
    b.box({0, 0.022f, -0.045f}, {0.034f, 0.044f, 0.200f});
    b.box({0, 0.000f, -0.103f}, {0.030f, 0.060f, 0.072f});
    b.box({0, 0.036f, 0.050f}, {0.032f, 0.030f, 0.030f});
    // Upper receiver.
    b.box({0, 0.064f, -0.050f}, {0.033f, 0.044f, 0.232f});
    b.cylinder({0, 0.066f, -0.166f}, {0, 0.066f, -0.176f}, 0.0235f, 20);
    metal(black * 1.5f);
    b.box({0.0172f, 0.066f, -0.062f}, {0.002f, 0.018f, 0.062f});  // ejection port
    b.material = Material::steel;
    b.tint = {0.55f, 0.55f, 0.55f};
    b.cylinder({0.0165f, 0.066f, -0.088f}, {0.0165f, 0.066f, -0.036f}, 0.0060f, 12);
    metal(black);
    b.cylinder({0.0165f, 0.064f, -0.008f}, {0.0265f, 0.064f, 0.002f}, 0.0075f, 14);  // forward assist
    b.box({0, 0.0835f, 0.064f}, {0.050f, 0.008f, 0.014f});                           // charging handle
    for (const auto& [x, y, z] : {std::array{0.0172f, 0.030f, -0.128f}, {0.0172f, 0.040f, 0.046f}, {0.0172f, 0.022f, -0.012f}, {-0.0172f, 0.030f, -0.128f}, {-0.0172f, 0.040f, 0.046f}}) {
        b.material = Material::steel;
        b.tint = {0.30f, 0.30f, 0.30f};
        b.cylinder({x * 0.95f, y, z}, {x * 1.06f, y, z}, 0.0036f, 10);
    }
    metal(black * 1.3f);
    b.box({-0.0185f, 0.026f, 0.008f}, {0.004f, 0.007f, 0.024f});  // selector
    b.box({0.0185f, 0.018f, -0.062f}, {0.004f, 0.012f, 0.014f});  // magazine release

    // Handguard: eight-sided, with long slots that show the barrel.
    metal(black * 1.1f);
    constexpr float from = -0.176f;
    constexpr float to = -0.470f;
    const float axis = 0.062f;
    for (int i = 0; i < 8; ++i) {
        const float a = math::pi * 2 * (static_cast<float>(i) + 0.5f) / 8;
        const float c = math::pi * 2 * (static_cast<float>(i) + 1.5f) / 8;
        const Vec3 p{0.0255f * std::cos(a), axis + 0.0255f * std::sin(a), 0};
        const Vec3 q{0.0255f * std::cos(c), axis + 0.0255f * std::sin(c), 0};
        const Vec3 out_way = math::normalize(p + q - Vec3{0, axis * 2, 0});
        const bool slotted = i != 1 && i != 5;
        const auto strip = [&](Vec3 u, Vec3 v, float z0, float z1) {
            b.quad(u + Vec3{0, 0, z0}, v + Vec3{0, 0, z0}, v + Vec3{0, 0, z1}, u + Vec3{0, 0, z1});
            b.quad(v + Vec3{0, 0, z0} - out_way * 0.003f, u + Vec3{0, 0, z0} - out_way * 0.003f, u + Vec3{0, 0, z1} - out_way * 0.003f, v + Vec3{0, 0, z1} - out_way * 0.003f);
        };
        if (!slotted) {
            strip(q, p, to, from);
            continue;
        }
        const Vec3 m0 = math::lerp(p, q, 0.27f);
        const Vec3 m1 = math::lerp(p, q, 0.73f);
        strip(m0, p, to, from);
        strip(q, m1, to, from);
        constexpr int slots = 7;
        const float step = (from - to) / slots;
        for (int k = 0; k <= slots; ++k) {
            const float z = to + step * static_cast<float>(k);
            strip(m1, m0, std::max(z - 0.006f, to), std::min(z + 0.006f, from));
        }
    }
    b.cylinder({0, axis, to - 0.001f}, {0, axis, to + 0.004f}, 0.0255f, 8, true);
    // Rail along the top.
    metal(black);
    b.box({0, 0.0885f, -0.205f}, {0.016f, 0.006f, 0.530f});
    b.bevel = 0.0008f;
    for (int i = 0; i < 53; ++i) {
        b.box({0, 0.0930f, 0.056f - 0.010f * static_cast<float>(i)}, {0.0212f, 0.0050f, 0.0055f});
    }
    b.bevel = 0.0022f;
    // Barrel and muzzle brake.
    b.material = Material::steel;
    b.tint = {0.20f, 0.20f, 0.21f};
    b.cylinder({0, axis, -0.180f}, {0, axis, -0.545f}, 0.0082f, 16);
    metal(rgb(0x141516));
    b.cylinder({0, axis, -0.540f}, {0, axis, -0.600f}, 0.0118f, 18);
    b.cylinder({0, axis, -0.540f}, {0, axis, -0.546f}, 0.0135f, 18);
    plastic({0.002f, 0.002f, 0.002f});
    b.cylinder({0, axis, -0.5995f}, {0, axis, -0.6006f}, 0.0060f, 14);
    for (int i = 0; i < 6; ++i) {
        const float a = math::pi * 2 * static_cast<float>(i) / 6;
        const Vec3 d{std::cos(a), std::sin(a), 0};
        b.transform = math::translation(Vec3{0, axis, -0.572f} + d * 0.0113f) * math::rotation_z(a);
        b.box({}, {0.0020f, 0.0045f, 0.034f});
    }
    b.transform = math::identity();

    // Pistol grip, trigger and guard.
    plastic(polymer);
    slab({{-0.010f, 0.004f, 0}, {0.030f, 0.004f, 0}, {0.066f, -0.092f, 0}, {0.026f, -0.100f, 0}}, 0.027f);
    slab({{-0.004f, 0.004f, 0}, {0.026f, 0.004f, 0}, {0.060f, -0.090f, 0}, {0.032f, -0.096f, 0}}, 0.032f);
    b.tint = rgb(0x111212);
    for (int i = 0; i < 6; ++i) {
        const float t = 0.16f + 0.13f * static_cast<float>(i);
        const Vec3 p{0, 0.004f - 0.100f * t, 0.012f + 0.036f * t};
        b.box(p, {0.0335f, 0.0040f, 0.022f});
    }
    metal(black);
    const Vec3 guard[] = {{0, 0.000f, -0.066f}, {0, -0.024f, -0.058f}, {0, -0.026f, -0.024f}, {0, -0.004f, -0.006f}};
    b.pipe(guard, 0.0032f, 8);
    const Vec3 trigger[] = {{0, 0.004f, -0.036f}, {0, -0.009f, -0.040f}, {0, -0.019f, -0.032f}};
    b.pipe(trigger, 0.0026f, 8);

    // Stock on its tube.
    metal(black);
    b.cylinder({0, axis, 0.060f}, {0, axis, 0.245f}, 0.0148f, 18);
    b.cylinder({0, axis, 0.062f}, {0, axis, 0.070f}, 0.0190f, 18);
    plastic(polymer);
    slab({{0.128f, 0.078f, 0}, {0.268f, 0.082f, 0}, {0.268f, 0.044f, 0}, {0.128f, 0.046f, 0}}, 0.036f);
    slab({{0.190f, 0.050f, 0}, {0.268f, 0.050f, 0}, {0.268f, -0.050f, 0}, {0.250f, -0.050f, 0}}, 0.028f);
    plastic(rgb(0x0e0f0f));
    slab({{0.266f, 0.086f, 0}, {0.284f, 0.082f, 0}, {0.284f, -0.052f, 0}, {0.266f, -0.056f, 0}}, 0.038f);
    for (int i = 0; i < 8; ++i) {
        b.box({0, -0.040f + 0.016f * static_cast<float>(i), 0.2845f}, {0.036f, 0.005f, 0.004f});
    }

    // Red dot sight.
    metal(rgb(0x181a1b));
    b.box({0, 0.1010f, -0.045f}, {0.026f, 0.013f, 0.044f});
    b.cylinder({0, 0.1270f, -0.012f}, {0, 0.1270f, -0.078f}, 0.0205f, 26, false);
    for (int i = 0; i < 26; ++i) {  // seen from the inside
        const float a = math::pi * 2 * static_cast<float>(i) / 26;
        const float c = math::pi * 2 * static_cast<float>(i + 1) / 26;
        const Vec3 p{0.0180f * std::cos(a), 0.1270f + 0.0180f * std::sin(a), 0};
        const Vec3 q{0.0180f * std::cos(c), 0.1270f + 0.0180f * std::sin(c), 0};
        b.quad(p + Vec3{0, 0, -0.010f}, q + Vec3{0, 0, -0.010f}, q + Vec3{0, 0, -0.080f}, p + Vec3{0, 0, -0.080f});
        const Vec3 out_p{0.0215f * std::cos(a), 0.1270f + 0.0215f * std::sin(a), 0};
        const Vec3 out_q{0.0215f * std::cos(c), 0.1270f + 0.0215f * std::sin(c), 0};
        b.quad(p + Vec3{0, 0, -0.010f}, out_p + Vec3{0, 0, -0.010f}, out_q + Vec3{0, 0, -0.010f}, q + Vec3{0, 0, -0.010f});
        b.quad(out_p + Vec3{0, 0, -0.080f}, p + Vec3{0, 0, -0.080f}, q + Vec3{0, 0, -0.080f}, out_q + Vec3{0, 0, -0.080f});
    }
    b.cylinder({0, 0.1270f, -0.010f}, {0, 0.1270f, -0.018f}, 0.0215f, 26, false);
    b.cylinder({0, 0.1270f, -0.072f}, {0, 0.1270f, -0.080f}, 0.0215f, 26, false);
    b.cylinder({0, 0.1470f, -0.045f}, {0, 0.1545f, -0.045f}, 0.0085f, 16);
    b.cylinder({0.0200f, 0.1270f, -0.045f}, {0.0275f, 0.1270f, -0.045f}, 0.0085f, 16);
    b.material = Material::glass;
    b.tint = {0.55f, 0.35f, 0.45f};
    b.cylinder({0, 0.1270f, -0.074f}, {0, 0.1270f, -0.076f}, 0.0182f, 24);

    // Flashlight on the left of the handguard, with its switch cable.
    metal(rgb(0x1b1d1e));
    b.box({-0.029f, 0.058f, -0.375f}, {0.014f, 0.022f, 0.036f});
    const Vec3 lamp = rifle_lamp;
    b.cylinder({lamp.x, lamp.y, -0.330f}, {lamp.x, lamp.y, -0.405f}, 0.0125f, 20);
    b.cone({lamp.x, lamp.y, -0.400f}, {lamp.x, lamp.y, -0.418f}, 0.0125f, 0.0170f, 20);
    b.cylinder({lamp.x, lamp.y, -0.418f}, {lamp.x, lamp.y, -0.432f}, 0.0170f, 20, false);
    for (int i = 0; i < 5; ++i) {
        b.cylinder({lamp.x, lamp.y, -0.338f - 0.007f * static_cast<float>(i)}, {lamp.x, lamp.y, -0.341f - 0.007f * static_cast<float>(i)}, 0.0134f, 20);
    }
    plastic(rgb(0x101111));
    const Vec3 lead[] = {{lamp.x, lamp.y + 0.006f, -0.330f}, {lamp.x + 0.006f, lamp.y + 0.018f, -0.300f}, {-0.022f, 0.082f, -0.270f}, {-0.012f, 0.0925f, -0.250f}};
    b.pipe(lead, 0.0022f, 6);
    b.box({0, 0.0975f, -0.262f}, {0.024f, 0.006f, 0.052f});
    out.body = b.take();

    // Curved magazine, in pieces that lean forwards more and more.
    plastic(rgb(0x202322));
    Vec3 at{0, -0.020f, -0.103f};
    float lean = 0.05f;
    for (int i = 0; i < 6; ++i) {
        const Vec3 down{0, -std::cos(lean), -std::sin(lean)};
        b.transform = math::translation(at + down * 0.0145f) * math::rotation_x(lean);
        b.box({}, {0.0245f, 0.0315f, 0.060f});
        for (const float s : sides) {
            b.box({s * 0.0125f, 0, 0.010f}, {0.0025f, 0.0315f, 0.007f});
            b.box({s * 0.0125f, 0, -0.010f}, {0.0025f, 0.0315f, 0.007f});
        }
        at += down * 0.0290f;
        lean += 0.055f;
    }
    b.transform = math::translation(at) * math::rotation_x(lean);
    b.box({}, {0.0300f, 0.0120f, 0.067f});
    b.transform = math::identity();
    out.magazine = b.take();

    b.material = Material::polymer;
    b.tint = {1.0f, 0.95f, 0.85f};
    b.cylinder({lamp.x, lamp.y, -0.424f}, {lamp.x, lamp.y, -0.4275f}, 0.0150f, 20);
    out.lamp = b.take();
    return out;
}

FirstPersonArms make_first_person_arms() {
    FirstPersonArms out;
    const auto arm = [](const Hand& at, Vec3 elbow, float side, const Fingers& fingers) {
        MeshData all;
        Clay glove;
        glove.melt = 0.02f;
        hand(glove, at, side, fingers);
        const Vec3 back = math::normalize(elbow - at.wrist);
        glove.melt = 0.02f;
        glove.limb(at.wrist, at.wrist + back * 0.055f, 0.031f, 0.036f);
        glove.relief = [at](Vec3 p) {
            // Seams across the knuckles and creases at the wrist.
            const float s = math::dot(p - at.wrist, at.along);
            const float back_of_hand = smooth(0.0f, 0.02f, -math::dot(p - at.wrist, at.palm));
            return 0.0009f * bumps(p * 70.0f) + 0.0011f * std::sin(s * 210.0f + 2.5f * bumps(p * 25.0f)) * near(s, 0.0f, 0.05f) +
                   0.0016f * near(s, 0.082f, 0.012f) * back_of_hand;
        };
        Clay sleeve;
        sleeve.melt = 0.02f;
        sleeve.limb(at.wrist + back * 0.050f, elbow, 0.041f, 0.056f);
        sleeve.relief = [at, back](Vec3 p) {
            const float s = math::dot(p - at.wrist, back);
            return folds(p, s, 0.0026f + 0.0030f * near(s, 0.24f, 0.12f));
        };
        const Clay* both[] = {&glove, &sleeve};
        join(all, glove.mesh(0.0042f, Material::fabric, rgb(0x25292b), both));
        join(all, sleeve.mesh(0.0080f, Material::fabric, rgb(0x414b4a), both));
        MeshBuilder b;
        // Hard shell over the knuckles, strap at the wrist.
        const Vec3 thumb = math::cross(at.along, at.palm) * side;
        b.material = Material::polymer;
        b.tint = rgb(0x151717);
        b.bevel = 0.004f;
        for (int i = 0; i < 4; ++i) {
            const float k = static_cast<float>(i) - 1.5f;
            b.transform = math::from_axes(thumb, at.palm * -1.0f, math::cross(thumb, at.palm * -1.0f), at.wrist + at.along * 0.086f - at.palm * 0.0145f - thumb * (k * 0.0205f));
            b.box({}, {0.0165f, 0.0090f, 0.0240f});
        }
        // Rubber guards along the backs of the fingers.
        b.bevel = 0.0022f;
        for (int i = 0; i < 4; ++i) {
            const std::array<Vec3, 4> joints = finger_joints(at, side, fingers, i);
            for (std::size_t j = 0; j < 2; ++j) {
                const Vec3 way = math::normalize(joints[j + 1] - joints[j]);
                const Vec3 outward = math::normalize(math::cross(way, thumb) * side);
                b.transform = math::from_axes(math::cross(outward, way * -1.0f), outward, way * -1.0f,
                                              math::lerp(joints[j], joints[j + 1], 0.52f) + outward * 0.0098f);
                b.box({}, {0.0125f, 0.0050f, math::length(joints[j + 1] - joints[j]) * 0.66f});
            }
        }
        b.bevel = 0.004f;
        b.transform = math::from_axes(thumb, at.palm * -1.0f, math::cross(thumb, at.palm * -1.0f), at.wrist + back * 0.022f);
        b.material = Material::fabric;
        b.tint = rgb(0x121313);
        b.box({0, 0.028f, 0}, {0.044f, 0.010f, 0.026f});
        b.transform = math::identity();
        join(all, b.take());
        return all;
    };
    out.right = arm(rifle_grip(), {0.115f, -0.235f, 0.400f}, 1.0f, {{0.95f, 1.15f, 0.75f}, 1.0f, 1.0f, 0.0f, 1.0f});
    out.left = arm(rifle_support(), {-0.235f, -0.235f, 0.030f}, -1.0f, {{0.45f, 0.75f, 0.70f}, 1.0f, 1.0f, 0.02f, 1.0f});
    return out;
}

// ---- The fuel can ----

MeshData make_fuel_can() {
    MeshBuilder b;
    const Rgb red = rgb(0x8c1f14);
    b.material = Material::painted_metal;
    b.tint = red;
    b.bevel = 0.022f;
    b.box({0, 0.200f, 0}, {0.150f, 0.400f, 0.330f});
    b.bevel = 0.006f;
    b.box({0, 0.012f, 0}, {0.156f, 0.024f, 0.336f});
    // Pressed cross on both sides.
    for (const float s : sides) {
        for (const float turn : {0.86f, -0.86f}) {
            b.transform = math::translation({s * 0.0755f, 0.205f, 0}) * math::rotation_x(turn);
            b.box({}, {0.008f, 0.032f, 0.340f});
        }
        b.transform = math::identity();
        b.box({s * 0.0755f, 0.205f, 0}, {0.006f, 0.300f, 0.022f});
    }
    // Three handles, and the spout with its lever.
    for (const float x : {-0.048f, 0.0f, 0.048f}) {
        const Vec3 handle[] = {{x, 0.395f, 0.100f}, {x, 0.446f, 0.085f}, {x, 0.446f, -0.045f}, {x, 0.395f, -0.060f}};
        b.pipe(handle, 0.0085f, 10);
    }
    b.cylinder({0, 0.390f, -0.118f}, {0, 0.432f, -0.142f}, 0.034f, 20);
    b.material = Material::steel;
    b.tint = {0.55f, 0.55f, 0.54f};
    b.cylinder({0, 0.430f, -0.141f}, {0, 0.446f, -0.150f}, 0.037f, 20);
    b.box({0, 0.446f, -0.110f}, {0.020f, 0.010f, 0.075f});
    b.material = Material::polymer;
    b.tint = rgb(0xd9b02a);
    for (const float s : sides) {
        b.box({s * 0.0795f, 0.325f, 0.0f}, {0.002f, 0.050f, 0.140f});
    }
    return b.take();
}
Hand can_handle(bool left) {
    return {{left ? -0.052f : 0.052f, 0.530f, 0.02f}, {0, -1, 0}, {left ? 1.0f : -1.0f, 0, 0}};
}

}  // namespace client
