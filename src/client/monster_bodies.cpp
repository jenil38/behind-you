#include <vector>

#include "bodies.hpp"
#include "body_parts.hpp"

namespace client {
namespace {

// Bent rows of ridges, like ribs under thin skin.
float ridges(float along, float per_metre) {
    const float wave = std::sin(along * per_metre * 2 * math::pi);
    return wave > 0 ? wave : wave * 0.6f;
}

// Blotches and veins, from 0 to 1.
float veins(Vec3 p, float scale) {
    const float a = 1.0f - std::abs(bumps(p * scale)) * 3.2f;
    const float b = 1.0f - std::abs(bumps(p * (scale * 2.3f) + Vec3{4, 1, 7})) * 3.4f;
    return std::clamp(std::max(a, b * 0.7f), 0.0f, 1.0f);
}

void fangs(MeshBuilder& b, Vec3 center, Vec3 radius, int count, float length, float width) {
    // Rows above and below an opening that faces -z.
    for (const float side : sides) {
        for (int i = 0; i < count; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(count) * 2 - 1;
            const float curve = std::sqrt(std::max(0.0f, 1.0f - t * t));
            const float uneven = 0.45f + 0.85f * std::abs(std::sin(static_cast<float>(i) * 12.9f + side));
            const Vec3 root = center + Vec3{t * radius.x, side * radius.y * (0.35f + 0.65f * curve), -radius.z * curve};
            b.cone(root, root + Vec3{-t * 0.004f, -side * length * uneven * (0.5f + 0.5f * curve), -length * 0.18f}, width, width * 0.12f, 6, false);
        }
    }
}

}  // namespace

const Biped stalker_joints{
    {0, 1.020f, 0.060f},     {0, 1.200f, 0.110f},     {0, 1.420f, 0.045f},     {0, 1.620f, -0.080f},  {0, 1.690f, -0.215f},
    {0.205f, 1.570f, -0.015f}, {0.330f, 1.150f, 0.100f}, {0.400f, 0.700f, -0.080f},
    {0.100f, 0.970f, 0.060f}, {0.150f, 0.560f, -0.120f}, {0.150f, 0.170f, 0.130f}, {0.160f, 0.030f, -0.100f}};

const Biped warden_joints{
    {0, 1.420f, 0.050f},     {0, 1.680f, 0.060f},     {0, 2.020f, 0.000f},     {0, 2.370f, -0.120f},  {0, 2.460f, -0.240f},
    {0.500f, 2.270f, 0.000f}, {0.740f, 1.680f, 0.070f}, {0.800f, 1.080f, -0.120f},
    {0.220f, 1.360f, 0.040f}, {0.290f, 0.760f, -0.070f}, {0.310f, 0.170f, 0.080f}, {0.330f, 0.070f, -0.200f}};

const Vec3 crawler_body{0, 0.370f, 0.0f};
const Vec3 crawler_neck{0, 0.385f, -0.240f};

CrawlerLeg crawler_leg(int number) {
    const float side = number % 2 == 0 ? -1.0f : 1.0f;
    switch (number / 2) {
        case 0: return {{side * 0.120f, 0.370f, -0.170f}, {side * 0.330f, 0.640f, -0.330f}, {side * 0.480f, 0.0f, -0.520f}};
        case 1: return {{side * 0.140f, 0.370f, -0.030f}, {side * 0.400f, 0.660f, -0.010f}, {side * 0.620f, 0.0f, 0.010f}};
        default: return {{side * 0.120f, 0.375f, 0.110f}, {side * 0.340f, 0.630f, 0.290f}, {side * 0.500f, 0.0f, 0.520f}};
    }
}

// Thin and far too tall, with hands that hang to its knees.
BodyMesh make_stalker(float coarse) {
    BodyMesh out;
    const Biped& j = stalker_joints;
    Clay flesh;
    flesh.melt = 0.05f;
    flesh.bone = pelvis;
    flesh.ball(j.pelvis, {0.112f, 0.082f, 0.080f});
    for (const float s : sides) {
        flesh.limb(j.pelvis + Vec3{s * 0.045f, 0.045f, -0.050f}, j.pelvis + Vec3{s * 0.105f, 0.060f, 0.000f}, 0.020f, 0.024f);
    }
    flesh.bone = spine;
    flesh.limb(j.pelvis + Vec3{0, 0.03f, 0.012f}, j.spine, 0.062f, 0.058f);
    flesh.limb(j.spine, j.chest + Vec3{0, -0.05f, 0.02f}, 0.058f, 0.080f);
    flesh.bone = chest;
    flesh.ball(j.chest + Vec3{0, 0.010f, 0.0f}, {0.138f, 0.185f, 0.118f}, math::rotation_x(0.42f));
    flesh.ball(j.chest + Vec3{0, 0.110f, -0.010f}, {0.158f, 0.095f, 0.112f}, math::rotation_x(0.30f));
    for (const float s : sides) {
        flesh.limb(j.chest + Vec3{s * 0.060f, 0.080f, -0.085f}, on(s, j.shoulder) + Vec3{0, -0.020f, -0.012f}, 0.046f, 0.040f);
        flesh.limb(j.chest + Vec3{s * 0.105f, -0.050f, 0.050f}, on(s, j.shoulder) + Vec3{0, -0.045f, 0.020f}, 0.040f, 0.036f);
    }
    flesh.melt = 0.025f;
    for (const float s : sides) {
        flesh.limb(j.chest + Vec3{s * 0.018f, 0.165f, -0.150f}, on(s, j.shoulder) + Vec3{0, 0.022f, 0}, 0.015f, 0.019f);
        flesh.limb(j.chest + Vec3{s * 0.085f, 0.140f, 0.085f}, j.chest + Vec3{s * 0.120f, -0.010f, 0.125f}, 0.034f, 0.014f);
        flesh.ball(on(s, j.shoulder), {0.050f, 0.052f, 0.050f});
    }
    flesh.melt = 0.012f;
    for (int i = 0; i < 13; ++i) {  // every bone of its back shows
        const float t = static_cast<float>(i) / 12;
        const float y = 1.05f + 0.60f * t;
        const float z = t < 0.35f ? math::lerp({0, 0, 0.125f}, {0, 0, 0.172f}, t / 0.35f).z : 0.172f - 0.145f * (t - 0.35f) / 0.65f * (t - 0.35f) / 0.65f * 1.5f;
        flesh.bone = t < 0.15f ? pelvis : t < 0.45f ? spine : chest;
        flesh.ball({0, y, z}, {0.015f, 0.017f, 0.021f});
    }
    flesh.melt = 0.03f;
    flesh.bone = chest;
    flesh.limb(j.neck + Vec3{0, -0.05f, 0.03f}, math::lerp(j.neck, j.head, 0.5f), 0.054f, 0.038f);
    flesh.bone = head;
    flesh.limb(math::lerp(j.neck, j.head, 0.5f), j.head + Vec3{0, 0.02f, 0.02f}, 0.038f, 0.040f);
    flesh.ball(j.head + Vec3{0, 0.062f, 0.012f}, {0.070f, 0.078f, 0.124f}, math::rotation_x(0.22f));
    flesh.limb(j.head + Vec3{0, 0.030f, -0.030f}, j.head + Vec3{0, -0.012f, -0.128f}, 0.056f, 0.036f);
    flesh.melt = 0.012f;
    for (const float s : sides) {
        flesh.limb(j.head + Vec3{s * 0.012f, 0.090f, -0.098f}, j.head + Vec3{s * 0.056f, 0.078f, -0.062f}, 0.012f, 0.013f);
        flesh.limb(j.head + Vec3{s * 0.058f, 0.040f, -0.045f}, j.head + Vec3{s * 0.044f, 0.012f, -0.110f}, 0.013f, 0.009f);
    }
    // The mouth reaches from ear to ear; the sockets are deep and nearly empty.
    flesh.carve = true;
    flesh.melt = 0.010f;
    flesh.ball(j.head + Vec3{0, 0.003f, -0.118f}, {0.062f, 0.021f, 0.074f}, math::rotation_x(-0.12f));
    for (const float s : sides) {
        flesh.ball(j.head + Vec3{s * 0.031f, 0.064f, -0.108f}, {0.018f, 0.013f, 0.026f});
    }
    flesh.carve = false;
    for (const float s : sides) {
        flesh.melt = 0.030f;
        flesh.bone = left_or_right(s, arm_l);
        flesh.limb(on(s, j.shoulder), on(s, math::lerp(j.shoulder, j.elbow, 0.45f)), 0.040f, 0.036f);
        flesh.limb(on(s, math::lerp(j.shoulder, j.elbow, 0.45f)), on(s, j.elbow), 0.036f, 0.024f);
        flesh.bone = left_or_right(s, forearm_l);
        flesh.ball(on(s, j.elbow) + Vec3{0, 0, 0.010f}, {0.029f, 0.034f, 0.031f});
        flesh.limb(on(s, j.elbow), on(s, math::lerp(j.elbow, j.wrist, 0.35f)), 0.027f, 0.032f);
        flesh.limb(on(s, math::lerp(j.elbow, j.wrist, 0.35f)), on(s, j.wrist), 0.032f, 0.019f);
        flesh.bone = left_or_right(s, hand_l);
        const Hand h = modelled_hand(j);
        hand(flesh, {on(s, h.wrist), on(s, h.along), on(s, h.palm)}, s, {{0.10f, 0.32f, 0.38f}, 2.75f, 0.92f, 0.22f, 0.16f});

        flesh.melt = 0.035f;
        flesh.bone = left_or_right(s, thigh_l);
        flesh.limb(on(s, j.hip), on(s, math::lerp(j.hip, j.knee, 0.40f)), 0.062f, 0.055f);
        flesh.limb(on(s, math::lerp(j.hip, j.knee, 0.40f)), on(s, j.knee), 0.055f, 0.033f);
        flesh.bone = left_or_right(s, shin_l);
        flesh.ball(on(s, j.knee) + Vec3{0, 0, -0.006f}, {0.036f, 0.042f, 0.038f});
        flesh.limb(on(s, j.knee), on(s, math::lerp(j.knee, j.ankle, 0.35f)) + Vec3{0, 0, 0.012f}, 0.032f, 0.037f);
        flesh.limb(on(s, math::lerp(j.knee, j.ankle, 0.35f)) + Vec3{0, 0, 0.012f}, on(s, j.ankle), 0.037f, 0.019f);
        flesh.bone = left_or_right(s, foot_l);
        flesh.limb(on(s, j.ankle), on(s, j.toe), 0.023f, 0.022f);
        flesh.melt = 0.012f;
        for (const float a : {-0.42f, 0.0f, 0.38f}) {
            const Vec3 way{s * std::sin(a), 0, -std::cos(a)};
            const Vec3 knuckle = on(s, j.toe) + way * 0.075f + Vec3{0, 0.004f, 0};
            flesh.limb(on(s, j.toe), knuckle, 0.018f, 0.014f);
            flesh.limb(knuckle, knuckle + way * 0.070f + Vec3{0, -0.026f, 0}, 0.013f, 0.0035f);
        }
        flesh.limb(on(s, j.ankle), on(s, j.ankle) + Vec3{0, -0.060f, 0.075f}, 0.018f, 0.004f);
    }
    flesh.relief = [j](Vec3 p) {
        const Vec3 q = p - (j.chest + Vec3{0, 0.02f, 0});
        const float cage = near(q.y, 0.0f, 0.20f) * smooth(0.020f, 0.055f, std::abs(p.x)) * near(p.x, 0.0f, 0.19f);
        const float rib = ridges(p.y + 0.42f * (p.z - j.chest.z) - 0.18f * std::abs(p.x), 21.0f);
        const float sinew = bumps({p.x * 60.0f, p.y * 9.0f, p.z * 60.0f});
        return 0.0062f * cage * rib + 0.0016f * sinew + 0.0018f * bumps(p * 34.0f) + 0.0014f * veins(p, 15.0f);
    };
    flesh.paint = [j](Vec3 p, Vec3 n) {
        // As if it had reached into tar.
        const float tar = std::max(smooth(1.24f, 0.86f, p.y) * smooth(0.22f, 0.30f, std::abs(p.x)), smooth(0.66f, 0.30f, p.y + 0.10f * bumps(p * 8.0f)));
        const float vein = veins(p, 13.0f) * 0.42f;
        const float blotch = 0.5f + 0.5f * bumps(p * 6.0f);
        const float back = smooth(0.05f, 0.85f, n.z) * 0.45f;
        const float mouth = near(p.y, j.head.y + 0.003f, 0.05f) * smooth(-0.045f, -0.085f, p.z - j.head.z) * near(p.x, 0, 0.085f);
        const float shade = (1.0f - 0.35f * blotch * 0.6f) * (1.0f - back);
        Rgb c{shade * (1 - vein * 0.8f), shade * (1 - vein), shade * (1 - vein * 0.85f)};
        c = Rgb{c.r * (1 - 0.45f * mouth), c.g * (1 - 0.88f * mouth), c.b * (1 - 0.86f * mouth)};
        const float left = 1 - 0.94f * tar;
        return c * left;
    };
    join(out.plain, flesh.mesh(0.0100f * coarse, Material::skin, {0.66f, 0.58f, 0.53f}));

    MeshBuilder b;
    b.bone = head;
    b.material = Material::polymer;
    b.tint = {0.42f, 0.33f, 0.20f};
    fangs(b, j.head + Vec3{0, 0.003f, -0.064f}, {0.055f, 0.022f, 0.078f}, 24, 0.027f, 0.0027f);
    // Spines that rise when it is about to strike belong to the back.
    b.tint = {0.030f, 0.026f, 0.024f};
    b.bone = chest;
    for (int i = 0; i < 7; ++i) {
        const float t = static_cast<float>(i) / 6;
        const Vec3 root{0, 1.32f + 0.32f * t, 0.172f - 0.115f * t * t};
        const float size = 0.055f + 0.060f * std::sin(math::pi * (0.15f + 0.75f * t));
        b.cone(root, root + Vec3{0.006f * std::sin(static_cast<float>(i) * 2.1f), size * 0.55f, size}, 0.0085f, 0.0010f, 7, false);
    }
    join(out.plain, b.take());

    b.tint = {1.0f, 0.78f, 0.55f};
    b.material = Material::polymer;
    b.bone = head;
    b.glowing(3.0f);
    for (const float s : sides) {
        b.ball(j.head + Vec3{s * 0.031f, 0.064f, -0.090f}, {0.0058f, 0.0055f, 0.0050f}, 10);
    }
    join(out.burning, b.take());
    return out;
}

// A body bent the wrong way round, carried by six legs.
BodyMesh make_crawler(float coarse) {
    BodyMesh out;
    constexpr int body = 0;
    constexpr int skull = 1;
    Clay flesh;
    flesh.melt = 0.06f;
    flesh.bone = body;
    flesh.ball({0, 0.375f, -0.070f}, {0.158f, 0.112f, 0.200f});
    flesh.limb({0, 0.380f, 0.060f}, {0, 0.390f, 0.200f}, 0.088f, 0.080f);
    flesh.ball({0, 0.405f, 0.290f}, {0.128f, 0.108f, 0.190f}, math::rotation_x(-0.22f));
    flesh.ball({0, 0.470f, 0.430f}, {0.052f, 0.048f, 0.080f}, math::rotation_x(-0.5f));
    flesh.melt = 0.03f;
    for (int i = 0; i < crawler_legs; ++i) {
        flesh.ball(crawler_leg(i).hip, {0.052f, 0.048f, 0.052f});
    }
    flesh.melt = 0.012f;
    for (int i = 0; i < 12; ++i) {
        const float t = static_cast<float>(i) / 11;
        const float z = -0.22f + 0.60f * t;
        const float top = 0.480f - 0.09f * (t - 0.28f) * (t - 0.28f) * 4 + 0.075f * smooth(0.5f, 0.85f, t);
        flesh.ball({0, top, z}, {0.013f, 0.020f, 0.017f});
    }
    flesh.melt = 0.035f;
    flesh.limb({0, 0.385f, -0.200f}, crawler_neck + Vec3{0, 0.010f, -0.040f}, 0.062f, 0.046f);
    flesh.bone = skull;
    flesh.limb(crawler_neck + Vec3{0, 0.010f, -0.040f}, {0, 0.405f, -0.350f}, 0.046f, 0.046f);
    flesh.ball({0, 0.428f, -0.400f}, {0.071f, 0.078f, 0.096f}, math::rotation_x(0.15f));
    flesh.limb({0, 0.395f, -0.425f}, {0, 0.368f, -0.475f}, 0.050f, 0.036f);
    flesh.melt = 0.012f;
    for (const float s : sides) {
        flesh.limb({s * 0.012f, 0.462f, -0.480f}, {s * 0.058f, 0.450f, -0.448f}, 0.012f, 0.012f);
        flesh.limb({s * 0.056f, 0.408f, -0.440f}, {s * 0.036f, 0.380f, -0.488f}, 0.015f, 0.010f);
    }
    flesh.carve = true;
    flesh.melt = 0.010f;
    flesh.ball({0, 0.376f, -0.512f}, {0.030f, 0.034f, 0.050f});
    for (const float s : sides) {
        flesh.ball({s * 0.029f, 0.434f, -0.492f}, {0.019f, 0.014f, 0.024f});
    }
    flesh.carve = false;
    flesh.relief = [](Vec3 p) {
        const float top = smooth(0.40f, 0.47f, p.y);
        const float under = smooth(0.40f, 0.33f, p.y) * near(p.z, -0.07f, 0.22f) * smooth(0.015f, 0.05f, std::abs(p.x));
        const float rear = smooth(0.10f, 0.20f, p.z);
        const float plate = std::fmod(p.z + 10.0f, 0.062f) / 0.062f;
        return 0.0060f * plate * top * rear + 0.0060f * under * ridges(p.z + 0.35f * p.y, 20.0f) + 0.0022f * bumps(p * 30.0f) + 0.0016f * veins(p, 14.0f);
    };
    flesh.paint = [](Vec3 p, Vec3) {
        const float pale = smooth(-0.26f, -0.36f, p.z);
        const float vein = veins(p, 12.0f) * 0.5f;
        const float blotch = 0.5f + 0.5f * bumps(p * 8.0f);
        const float mouth = near(p.y, 0.374f, 0.050f) * near(p.x, 0, 0.045f) * smooth(-0.45f, -0.48f, p.z);
        const Rgb dark{0.30f + 0.12f * blotch, 0.17f + 0.08f * blotch, 0.14f + 0.06f * blotch};
        const Rgb face{1.0f - 0.5f * vein, 0.86f - 0.62f * vein, 0.78f - 0.55f * vein};
        const Rgb c = dark * (1 - pale) + face * pale;
        return Rgb{c.r * (1 - 0.5f * mouth), c.g * (1 - 0.9f * mouth), c.b * (1 - 0.9f * mouth)};
    };

    Clay shell;  // the legs are hard, like those of a crab
    shell.melt = 0.010f;
    for (int i = 0; i < crawler_legs; ++i) {
        const CrawlerLeg leg = crawler_leg(i);
        const Vec3 out_way = math::normalize(Vec3{leg.knee.x - leg.hip.x, 0, leg.knee.z - leg.hip.z});
        shell.bone = 2 + i * 2;
        shell.limb(leg.hip, math::lerp(leg.hip, leg.knee, 0.45f), 0.030f, 0.034f);
        shell.limb(math::lerp(leg.hip, leg.knee, 0.45f), leg.knee, 0.034f, 0.020f);
        shell.bone = 3 + i * 2;
        shell.ball(leg.knee, {0.026f, 0.026f, 0.026f});
        const Vec3 bend = math::lerp(leg.knee, leg.foot, 0.45f) + out_way * 0.030f;
        shell.limb(leg.knee, bend, 0.022f, 0.019f);
        shell.limb(bend, leg.foot, 0.019f, 0.0035f);
        shell.limb(leg.knee, leg.knee + out_way * 0.050f + Vec3{0, 0.060f, 0}, 0.014f, 0.0020f);
        for (int k = 1; k < 4; ++k) {
            const Vec3 root = math::lerp(leg.knee, bend, 0.28f * static_cast<float>(k));
            shell.limb(root, root + out_way * 0.034f + Vec3{0, 0.014f, 0}, 0.0075f, 0.0012f);
        }
    }
    shell.relief = [](Vec3 p) { return 0.0012f * bumps(p * 55.0f) + 0.0010f * bumps(p * 22.0f); };
    shell.paint = [](Vec3 p, Vec3) {
        const float ring = 0.75f + 0.25f * std::sin(p.y * 55.0f + 3.0f * bumps(p * 9.0f));
        const float joint = near(p.y, 0.64f, 0.07f);
        return Rgb{ring + 1.1f * joint, ring + 0.45f * joint, ring + 0.30f * joint};
    };
    const Clay* all[] = {&flesh, &shell};
    join(out.plain, flesh.mesh(0.0092f * coarse, Material::skin, {0.68f, 0.60f, 0.54f}, all));
    join(out.plain, shell.mesh(0.0082f * std::min(coarse, 1.9f), Material::polymer, {0.075f, 0.050f, 0.042f}, all));

    MeshBuilder b;
    b.bone = skull;
    b.material = Material::polymer;
    b.tint = {0.045f, 0.030f, 0.026f};
    for (const float s : sides) {  // pincers beside the mouth
        const Vec3 pincer[] = {{s * 0.046f, 0.372f, -0.455f}, {s * 0.066f, 0.352f, -0.510f}, {s * 0.044f, 0.342f, -0.560f}};
        b.pipe(pincer, 0.0100f, 9);
        b.cone(pincer[2], pincer[2] + Vec3{-s * 0.034f, -0.004f, -0.022f}, 0.0100f, 0.0010f, 9, false);
    }
    b.tint = {0.60f, 0.52f, 0.40f};
    fangs(b, {0, 0.376f, -0.482f}, {0.026f, 0.030f, 0.030f}, 9, 0.017f, 0.0034f);
    join(out.plain, b.take());

    b.bone = skull;
    b.tint = {1.0f, 0.62f, 0.36f};
    b.glowing(3.0f);
    for (const float s : sides) {
        b.ball({s * 0.029f, 0.434f, -0.476f}, {0.0085f, 0.0080f, 0.0070f}, 10);
        b.ball({s * 0.050f, 0.462f, -0.462f}, {0.0055f, 0.0055f, 0.0050f}, 8);
        b.ball({s * 0.018f, 0.476f, -0.478f}, {0.0050f, 0.0050f, 0.0045f}, 8);
    }
    join(out.burning, b.take());
    return out;
}

// The thing that lives in the power plant, grown together with parts of it.
BodyMesh make_warden(float coarse) {
    BodyMesh out;
    const Biped& j = warden_joints;
    Clay flesh;
    flesh.melt = 0.12f;
    flesh.bone = pelvis;
    flesh.ball(j.pelvis, {0.265f, 0.190f, 0.200f});
    flesh.bone = spine;
    flesh.ball(j.spine, {0.255f, 0.260f, 0.215f});
    flesh.bone = chest;
    flesh.ball(j.chest + Vec3{0, 0.030f, 0.010f}, {0.430f, 0.340f, 0.285f}, math::rotation_x(0.16f));
    flesh.ball(j.chest + Vec3{0, 0.190f, 0.130f}, {0.330f, 0.210f, 0.200f});
    for (const float s : sides) {
        flesh.limb(j.neck + Vec3{s * 0.05f, 0.03f, 0.10f}, on(s, j.shoulder) + Vec3{0, 0.06f, 0.02f}, 0.150f, 0.130f);
        flesh.ball(j.chest + Vec3{s * 0.170f, 0.075f, -0.180f}, {0.185f, 0.145f, 0.120f});
    }
    flesh.melt = 0.05f;
    flesh.bone = head;
    flesh.limb(j.neck, j.head, 0.115f, 0.100f);
    flesh.ball(j.head + Vec3{0, 0.080f, -0.010f}, {0.112f, 0.140f, 0.135f});
    flesh.limb(j.head + Vec3{0, 0.020f, -0.060f}, j.head + Vec3{0, -0.050f, -0.120f}, 0.090f, 0.070f);
    for (const float s : sides) {
        // One arm has outgrown the other.
        const float big = s > 0 ? 1.24f : 1.0f;
        flesh.melt = 0.09f;
        flesh.bone = left_or_right(s, arm_l);
        flesh.ball(on(s, j.shoulder), {0.190f * big, 0.200f * big, 0.185f * big});
        flesh.limb(on(s, j.shoulder), on(s, math::lerp(j.shoulder, j.elbow, 0.5f)), 0.150f * big, 0.148f * big);
        flesh.limb(on(s, math::lerp(j.shoulder, j.elbow, 0.5f)), on(s, j.elbow), 0.148f * big, 0.108f * big);
        flesh.bone = left_or_right(s, forearm_l);
        flesh.limb(on(s, j.elbow), on(s, math::lerp(j.elbow, j.wrist, 0.35f)), 0.115f * big, 0.142f * big);
        flesh.limb(on(s, math::lerp(j.elbow, j.wrist, 0.35f)), on(s, j.wrist), 0.142f * big, 0.090f * big);
        flesh.bone = left_or_right(s, hand_l);
        const Hand h = modelled_hand(j);
        hand(flesh, {on(s, h.wrist), on(s, h.along), on(s, h.palm)}, s, {{0.42f, 0.62f, 0.55f}, 2.45f * big, 2.75f * big, 0.16f, 0.62f});

        flesh.melt = 0.09f;
        flesh.bone = left_or_right(s, thigh_l);
        flesh.limb(on(s, j.hip), on(s, math::lerp(j.hip, j.knee, 0.45f)) + Vec3{0, 0, -0.02f}, 0.190f, 0.172f);
        flesh.limb(on(s, math::lerp(j.hip, j.knee, 0.45f)) + Vec3{0, 0, -0.02f}, on(s, j.knee), 0.172f, 0.118f);
        flesh.bone = left_or_right(s, shin_l);
        flesh.ball(on(s, j.knee) + Vec3{0, 0, -0.03f}, {0.112f, 0.125f, 0.110f});
        flesh.limb(on(s, j.knee), on(s, math::lerp(j.knee, j.ankle, 0.38f)) + Vec3{0, 0, 0.035f}, 0.115f, 0.132f);
        flesh.limb(on(s, math::lerp(j.knee, j.ankle, 0.38f)) + Vec3{0, 0, 0.035f}, on(s, j.ankle), 0.132f, 0.092f);
        flesh.bone = left_or_right(s, foot_l);
        flesh.limb(on(s, j.ankle), on(s, j.toe), 0.105f, 0.080f);
        flesh.limb(on(s, j.ankle) + Vec3{0, -0.05f, 0}, on(s, j.ankle) + Vec3{0, -0.090f, 0.110f}, 0.090f, 0.070f);
        flesh.melt = 0.03f;
        for (const float a : {-0.42f, 0.0f, 0.40f}) {
            const Vec3 way{s * std::sin(a), 0, -std::cos(a)};
            flesh.limb(on(s, j.toe) + way * 0.02f, on(s, j.toe) + way * 0.135f + Vec3{0, -0.026f, 0}, 0.062f, 0.036f);
        }
    }
    flesh.relief = [j](Vec3 p) {
        const float belly = near(p.y, j.spine.y, 0.32f) * near(p.x, 0, 0.30f);
        const float fibre = bumps({p.x * 26.0f, p.y * 5.0f, p.z * 26.0f});
        return 0.0085f * fibre + 0.0060f * bumps(p * 14.0f) + 0.0028f * bumps(p * 40.0f) + 0.0060f * veins(p, 6.0f) - 0.0100f * belly * veins(p + Vec3{3, 0, 1}, 3.4f);
    };
    flesh.paint = [](Vec3 p, Vec3) {
        const float vein = veins(p, 6.0f);
        const float burnt = smooth(-0.2f, 0.5f, bumps(p * 2.6f));
        const Rgb raw{0.95f, 0.62f, 0.52f};
        const Rgb black{0.30f, 0.26f, 0.25f};
        const Rgb c = raw * (1 - burnt) + black * burnt;
        return c * (1.0f - 0.45f * vein);
    };

    // Iron grown into it: shoulder plates, breastplate and a mask.
    Clay iron;
    iron.melt = 0.02f;
    iron.bone = head;
    iron.ball(j.head + Vec3{0, 0.070f, -0.035f}, {0.140f, 0.180f, 0.165f});
    iron.carve = true;
    iron.melt = 0.004f;
    iron.ball(j.head + Vec3{0, 0.070f, -0.022f}, {0.128f, 0.168f, 0.153f});
    iron.block(j.head + Vec3{0, 0.07f, 0.110f}, {0.3f, 0.3f, 0.150f}, 0.01f);
    iron.block(j.head + Vec3{0, 0.095f, -0.200f}, {0.095f, 0.0155f, 0.120f}, 0.004f);  // it looks out of a slit
    for (int i = -2; i <= 2; ++i) {
        iron.block(j.head + Vec3{0.026f * static_cast<float>(i), -0.030f, -0.200f}, {0.0065f, 0.042f, 0.12f}, 0.004f);
    }
    iron.carve = false;
    Clay shoulders;
    shoulders.melt = 0.004f;
    for (const float s : sides) {
        const float big = s > 0 ? 1.24f : 1.0f;
        shoulders.bone = chest;
        shoulders.carve = false;
        shoulders.ball(on(s, j.shoulder) + Vec3{s * 0.02f, 0.045f, 0}, Vec3{0.285f, 0.250f, 0.270f} * big);
        shoulders.carve = true;
        shoulders.ball(on(s, j.shoulder) + Vec3{s * 0.018f, 0.040f, 0}, Vec3{0.258f, 0.223f, 0.243f} * big);
        shoulders.block(on(s, j.shoulder) + Vec3{-s * 0.260f, 0, 0}, {0.240f, 0.4f, 0.4f}, 0.01f, math::rotation_z(s * 0.35f));
        shoulders.block(on(s, j.shoulder) + Vec3{0, -0.330f * big, 0}, {0.5f, 0.300f, 0.5f}, 0.01f, math::rotation_z(s * 0.30f));
        shoulders.carve = false;
    }
    const auto dents = [](Vec3 p) { return 0.0050f * bumps(p * 9.0f) + 0.0016f * bumps(p * 34.0f); };
    iron.relief = dents;
    shoulders.relief = dents;
    const Clay* all[] = {&flesh, &iron, &shoulders};
    join(out.plain, flesh.mesh(0.0200f * coarse, Material::hide, {0.20f, 0.155f, 0.135f}, all));
    join(out.plain, iron.mesh(0.0110f * coarse, Material::painted_metal, {0.17f, 0.155f, 0.140f}, all));
    join(out.plain, shoulders.mesh(0.0150f * coarse, Material::painted_metal, {0.24f, 0.19f, 0.13f}, all));

    MeshBuilder b;
    b.bone = chest;
    b.bevel = 0.010f;
    const auto plate = [&](Vec3 center, Vec3 size, float tilt_x, float tilt_y, Rgb tint) {
        b.material = Material::painted_metal;
        b.tint = tint;
        b.shift_texture();
        b.transform = math::translation(center) * math::rotation_y(tilt_y) * math::rotation_x(tilt_x);
        b.box({}, size);
        b.material = Material::steel;
        b.tint = {0.28f, 0.25f, 0.22f};
        for (const float x : sides) {
            for (const float y : sides) {
                const Vec3 at{x * (size.x / 2 - 0.030f), y * (size.y / 2 - 0.030f), -size.z / 2};
                b.cylinder(at, at + Vec3{0, 0, -0.012f}, 0.013f, 6);
            }
        }
        b.transform = math::identity();
    };
    const Rgb green{0.16f, 0.21f, 0.18f};
    const Rgb yellow{0.42f, 0.30f, 0.07f};
    plate(j.chest + Vec3{-0.215f, 0.085f, -0.330f}, {0.270f, 0.330f, 0.024f}, 0.16f, 0.34f, green);
    plate(j.chest + Vec3{0.215f, 0.070f, -0.330f}, {0.270f, 0.360f, 0.024f}, 0.16f, -0.34f, green);
    plate(j.chest + Vec3{0.050f, -0.240f, -0.285f}, {0.360f, 0.140f, 0.022f}, -0.14f, -0.05f, yellow);
    plate(j.chest + Vec3{0, 0.120f, 0.345f}, {0.460f, 0.380f, 0.030f}, -0.20f, 0, green);
    // Grille over the burning heart.
    b.material = Material::steel;
    b.tint = {0.16f, 0.14f, 0.13f};
    for (int i = 0; i < 5; ++i) {
        const float y = -0.080f + 0.060f * static_cast<float>(i);
        b.cylinder(j.chest + Vec3{-0.110f, y, -0.352f}, j.chest + Vec3{0.110f, y, -0.352f}, 0.0095f, 8);
    }
    // Insulators stand out of its back, as on the transformers.
    for (const float x : {-0.200f, 0.0f, 0.200f}) {
        const Vec3 root = j.chest + Vec3{x, 0.270f, 0.250f};
        const Vec3 way = math::normalize(Vec3{x * 1.2f, 0.80f, 0.62f});
        const float tall = x == 0.0f ? 0.50f : 0.38f;
        b.material = Material::polymer;
        b.tint = {0.17f, 0.075f, 0.045f};
        b.cylinder(root, root + way * tall, 0.034f, 14);
        const int discs = static_cast<int>(tall / 0.052f);
        for (int i = 1; i < discs; ++i) {
            const Vec3 at = root + way * (0.052f * static_cast<float>(i));
            b.cone(at, at + way * 0.022f, 0.078f - 0.004f * static_cast<float>(i), 0.036f, 18);
        }
        b.material = Material::steel;
        b.tint = {0.45f, 0.42f, 0.38f};
        b.cylinder(root + way * tall, root + way * (tall + 0.055f), 0.026f, 12);
    }
    // Cables run from its back into the arms and legs.
    b.material = Material::polymer;
    for (const float s : sides) {
        b.tint = {0.018f, 0.018f, 0.018f};
        b.bone = chest;
        const Vec3 upper[] = {j.chest + Vec3{s * 0.120f, 0.180f, 0.330f}, j.chest + Vec3{s * 0.340f, 0.330f, 0.330f}, on(s, j.shoulder) + Vec3{s * 0.020f, 0.080f, 0.235f}};
        b.pipe(upper, 0.027f, 10);
        const Vec3 side_run[] = {j.chest + Vec3{s * 0.200f, -0.050f, 0.300f}, j.chest + Vec3{s * 0.400f, -0.180f, 0.180f}, j.spine + Vec3{s * 0.270f, 0.020f, 0.020f}, j.pelvis + Vec3{s * 0.250f, 0.060f, -0.060f}};
        b.pipe(side_run, 0.021f, 10);
        b.bone = left_or_right(s, forearm_l);
        b.tint = {0.10f, 0.022f, 0.012f};
        const Vec3 lower[] = {on(s, j.elbow) + Vec3{0, 0.02f, 0.120f}, on(s, math::lerp(j.elbow, j.wrist, 0.4f)) + Vec3{s * 0.075f, 0, 0.145f}, on(s, j.wrist) + Vec3{s * 0.040f, 0.040f, 0.095f}};
        b.pipe(lower, 0.018f, 9);
        b.material = Material::steel;
        b.tint = {0.20f, 0.18f, 0.16f};
        const Vec3 axis = math::normalize(on(s, j.wrist) - on(s, j.elbow));
        const Vec3 cuff = on(s, math::lerp(j.elbow, j.wrist, 0.80f));
        const float big = s > 0 ? 1.24f : 1.0f;
        b.cylinder(cuff - axis * 0.035f, cuff + axis * 0.035f, 0.126f * big, 24);
        b.material = Material::polymer;
    }
    join(out.plain, b.take());

    // What burns inside.
    b.material = Material::polymer;
    b.tint = {1.0f, 0.20f, 0.03f};
    b.glowing(5.0f);
    b.bone = chest;
    b.ball(j.chest + Vec3{0, 0.040f, -0.245f}, {0.115f, 0.155f, 0.095f}, 22);
    b.bone = head;
    b.box(j.head + Vec3{0, 0.095f, -0.142f}, {0.170f, 0.026f, 0.020f});
    for (int i = -2; i <= 2; ++i) {
        b.box(j.head + Vec3{0.026f * static_cast<float>(i), -0.030f, -0.150f}, {0.009f, 0.070f, 0.010f});
    }
    join(out.burning, b.take());
    return out;
}

}  // namespace client
