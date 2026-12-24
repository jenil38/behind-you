#include "pose.hpp"

#include <algorithm>
#include <cmath>

namespace client {
namespace {

using math::pi;
using sim::MonsterAction;
using sim::MonsterKind;

float ease(float low, float high, float x) {
    const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
float mix(float a, float b, float t) { return a + (b - a) * t; }
Vec3 mirrored(Vec3 p) { return {-p.x, p.y, p.z}; }
Vec3 on(int side, Vec3 p) { return side == 0 ? mirrored(p) : p; }

Mat4 turned(Vec3 r) { return math::rotation_y(r.y) * math::rotation_x(r.x) * math::rotation_z(r.z); }
Mat4 about(Vec3 pivot, const Mat4& turn) { return math::translation(pivot) * turn * math::translation(pivot * -1.0f); }

// Axes of a bone: y runs along it, z points as nearly as possible towards `hinge`.
Mat4 bone_frame(Vec3 from, Vec3 to, Vec3 hinge) {
    const Vec3 y = math::normalize(to - from);
    Vec3 x = math::cross(y, hinge);
    if (math::dot(x, x) < 1e-6f) {
        x = math::cross(y, std::abs(y.x) < 0.8f ? Vec3{1, 0, 0} : Vec3{0, 0, 1});
    }
    x = math::normalize(x);
    return math::from_axes(x, y, math::cross(x, y), from);
}

struct Bone {
    Vec3 from, to, hinge;
    Mat4 frame() const { return bone_frame(from, to, hinge); }
};
Mat4 moved(const Bone& modelled, const Bone& now) { return now.frame() * math::inverse_rigid(modelled.frame()); }

// Where the knee or elbow has to be for the far end to get to `to`. Pulls `to`
// closer if it is out of reach.
Vec3 middle_joint(Vec3 from, Vec3& to, float upper, float lower, Vec3 hinge) {
    Vec3 d = to - from;
    float l = std::max(math::length(d), 1e-4f);
    const float most = (upper + lower) * 0.998f;
    if (l > most) {
        d = d * (most / l);
        to = from + d;
        l = most;
    }
    const Vec3 axis = d * (1.0f / l);
    const float along = std::clamp((upper * upper - lower * lower + l * l) / (2 * l), -upper, upper);
    const float out = std::sqrt(std::max(0.0f, upper * upper - along * along));
    Vec3 side = hinge - axis * math::dot(hinge, axis);
    if (math::dot(side, side) < 1e-6f) {
        side = math::cross(axis, {1, 0, 0});
    }
    return from + axis * along + math::normalize(side) * out;
}

struct Foot {
    Vec3 offset;  // of the ankle from where it was modelled
    float tilt = 0.0f;  // toes up is positive
};
using Feet = std::array<Foot, 2>;

struct Gait {
    float cycle;   // metres per step with both feet
    float stance;  // share of it that a foot is on the ground
    float lift;    // of the foot when it swings forward
    float ahead;   // share of its travel that is in front of the hips
    float foot;    // from the ankle to the ball of the foot
};
Feet walk(const Travel& t, const Gait& gait) {
    Feet out;
    const float go = ease(0.15f, 0.9f, t.speed);
    const float travel = gait.cycle * gait.stance;
    for (std::size_t side = 0; side < 2; ++side) {
        const float phase = t.stride + (side == 0 ? 0.0f : 0.5f);
        const float p = phase - std::floor(phase);
        float along = 0.0f;
        float up = 0.0f;
        float tilt = 0.0f;
        if (p < gait.stance) {
            const float s = p / gait.stance;
            along = travel * (gait.ahead - s);
            tilt = s < 0.22f ? 0.30f * (1 - s / 0.22f) : s > 0.55f ? -0.85f * (s - 0.55f) / 0.45f : 0.0f;
        } else {
            const float s = (p - gait.stance) / (1 - gait.stance);
            along = travel * (gait.ahead - 1 + s * s * (3 - 2 * s));
            up = gait.lift * std::sin(pi * std::pow(s, 0.78f));
            tilt = s < 0.55f ? mix(-0.85f, -0.25f, s / 0.55f) : mix(-0.25f, 0.30f, (s - 0.55f) / 0.45f);
        }
        up += gait.foot * std::max(0.0f, std::sin(-tilt)) * 0.9f;
        out[side].offset = (t.way * along + Vec3{0, up, 0}) * go;
        out[side].tilt = tilt * go * (t.way.z < 0 ? 1.0f : -0.6f);
        // In the air both legs draw up.
        const float bent = t.air * (side == 0 ? 1.0f : 0.72f);
        out[side].offset = math::lerp(out[side].offset, {0, 0.24f * bent, side == 0 ? -0.10f : 0.14f}, t.air);
        out[side].tilt = mix(out[side].tilt, -0.45f, t.air);
    }
    return out;
}

Skeleton solve(const Biped& j, const Mat4& root, const Posture& p, const Feet& feet, float knees_out, bool arms_on_chest) {
    Skeleton b;
    b[pelvis] = math::translation(p.lift) * about(j.pelvis, turned(p.pelvis));
    b[spine] = b[pelvis] * about(math::lerp(j.pelvis, j.spine, 0.5f), turned(p.spine));
    b[chest] = b[spine] * about(math::lerp(j.spine, j.chest, 0.4f), turned(p.chest));
    b[head] = b[chest] * about(math::lerp(j.neck, j.head, 0.5f), turned(p.head));

    const float upper_arm = math::length(j.elbow - j.shoulder);
    const float forearm = math::length(j.wrist - j.elbow);
    const float thigh = math::length(j.knee - j.hip);
    const float shin = math::length(j.ankle - j.knee);
    const Hand rest = modelled_hand(j);
    for (int side = 0; side < 2; ++side) {
        const auto s = static_cast<std::size_t>(side);
        const Arm& arm = side == 0 ? p.left : p.right;
        const Mat4 frame = arms_on_chest ? b[chest] : math::identity();
        const Vec3 shoulder = math::transform_point(b[chest], on(side, j.shoulder));
        const Vec3 hinge = math::transform_direction(frame, arm.elbow);
        Vec3 wrist = math::transform_point(frame, arm.wrist);
        const Vec3 elbow = middle_joint(shoulder, wrist, upper_arm, forearm, hinge);
        b[arm_l + s] = moved({on(side, j.shoulder), on(side, j.elbow), {0, 0, 1}}, {shoulder, elbow, hinge});
        b[forearm_l + s] = moved({on(side, j.elbow), on(side, j.wrist), {0, 0, 1}}, {elbow, wrist, hinge});
        const Vec3 straight = math::normalize(wrist - elbow);
        const float held = std::min(math::length(arm.along), 1.0f);
        const Vec3 along = math::normalize(straight * (1 - held) + math::transform_direction(frame, arm.along));
        Vec3 palm = math::transform_direction(frame, arm.palm) + math::transform_direction(b[chest], Vec3{side == 0 ? 0.35f : -0.35f, 0, 0}) * (1 - held);
        palm = palm - along * math::dot(palm, along);
        if (math::dot(palm, palm) < 1e-5f) {
            palm = math::cross(along, {0, 0, side == 0 ? 1.0f : -1.0f});
        }
        const Hand modelled{on(side, rest.wrist), on(side, rest.along), on(side, rest.palm)};
        b[hand_l + s] = Hand{wrist, along, math::normalize(palm)}.frame() * math::inverse_rigid(modelled.frame());

        const Vec3 hip = math::transform_point(b[pelvis], on(side, j.hip));
        Vec3 ankle = on(side, j.ankle) + feet[s].offset;
        const Vec3 knee_way = math::normalize(Vec3{(side == 0 ? -1.0f : 1.0f) * knees_out, 0, -1});
        const Vec3 knee = middle_joint(hip, ankle, thigh, shin, knee_way);
        b[thigh_l + s] = moved({on(side, j.hip), on(side, j.knee), {0, 0, -1}}, {hip, knee, knee_way});
        b[shin_l + s] = moved({on(side, j.knee), on(side, j.ankle), {0, 0, -1}}, {knee, ankle, knee_way});
        b[foot_l + s] = math::translation(ankle) * math::rotation_x(feet[s].tilt) * math::translation(on(side, j.ankle) * -1.0f);
    }
    for (Mat4& bone : b) {
        bone = root * bone;
    }
    return b;
}

Arm mirrored(const Arm& a) { return {mirrored(a.wrist), mirrored(a.elbow), mirrored(a.along), mirrored(a.palm)}; }
Arm blend(const Arm& a, const Arm& b, float t) {
    return {math::lerp(a.wrist, b.wrist, t), math::lerp(a.elbow, b.elbow, t), math::lerp(a.along, b.along, t), math::lerp(a.palm, b.palm, t)};
}

float wave(float x) { return std::sin(x * 2 * pi); }

}  // namespace

Posture blend(const Posture& a, const Posture& b, float t) {
    Posture out;
    out.lift = math::lerp(a.lift, b.lift, t);
    out.pelvis = math::lerp(a.pelvis, b.pelvis, t);
    out.spine = math::lerp(a.spine, b.spine, t);
    out.chest = math::lerp(a.chest, b.chest, t);
    out.head = math::lerp(a.head, b.head, t);
    out.left = blend(a.left, b.left, t);
    out.right = blend(a.right, b.right, t);
    out.kneel = mix(a.kneel, b.kneel, t);
    return out;
}

// ---- People ----

HumanPose pose_human(const HumanMotion& m) {
    const Biped& j = human_joints;
    const Travel& t = m.travel;
    const float run = ease(1.5f, 4.6f, t.speed);
    const float go = ease(0.2f, 1.2f, t.speed);
    const float up = 1.0f - m.down;
    const Gait gait{mix(1.35f, 2.55f, run), mix(0.58f, 0.36f, run), mix(0.10f, 0.26f, run), mix(0.50f, 0.38f, run), 0.165f};
    Feet feet = walk(t, gait);

    // Hips turn towards the way it goes, so that running sideways looks like running.
    const float sideways = std::atan2(-t.way.x, std::abs(t.way.z) + 0.001f) * (t.way.z > 0.2f ? -1.0f : 1.0f);
    const float hips = std::clamp(sideways, -0.9f, 0.9f) * 0.55f * go * up;
    const float bob = std::cos(t.stride * 4 * pi) * mix(0.012f, 0.034f, run) * go;
    const float breath = std::sin(t.time * 1.9f);
    const float lean = -0.10f - 0.13f * run * (t.way.z < 0 ? 1.0f : -0.3f);
    const float blade = -0.60f * (1 - m.carry);  // the left shoulder leads

    Posture p;
    p.lift = {0.012f * wave(t.stride) * go, -0.045f - 0.045f * run + bob - 0.05f * t.air, 0.03f * run};
    p.pelvis = {lean * 0.35f, hips + blade * 0.30f, 0.035f * wave(t.stride) * go};
    p.spine = {lean * 0.40f + t.pitch * 0.15f, blade * 0.35f - hips * 0.5f, 0};
    p.chest = {lean * 0.35f + t.pitch * 0.30f + 0.010f * breath, blade * 0.35f - hips * 0.5f + 0.05f * wave(t.stride) * go, 0};
    p.head = {t.pitch * 0.50f - lean * 1.0f, -blade * 0.92f, 0.10f * (1 - m.carry)};
    p.lift = p.lift * up;
    p.pelvis = p.pelvis * up;
    p.spine = p.spine * up;
    p.chest = p.chest * up;
    p.head = math::lerp({-0.38f, 0.25f, 0}, p.head, up);
    for (std::size_t side = 0; side < 2; ++side) {
        // Lying: one knee drawn up.
        const Vec3 lying = side == 0 ? Vec3{0.02f, 0.30f, 0.03f} : Vec3{0.06f, 0.05f, 0.02f};
        feet[side].offset = math::lerp(feet[side].offset, lying, m.down);
        feet[side].tilt = mix(feet[side].tilt, -0.45f, m.down);
    }

    // Lying on its back, about where it fell.
    const float height = mix(j.pelvis.y, 0.150f, m.down);
    const Mat4 root = math::translation(t.feet) * math::rotation_y(t.yaw) * math::translation({0, height, 0}) *
                      math::rotation_x(1.46f * m.down) * math::translation({0, -j.pelvis.y, 0});

    // The rifle rests against the right shoulder and looks where the player does.
    const Skeleton torso = solve(j, math::identity(), p, feet, 0.12f, false);
    const Vec3 shoulder = math::transform_point(torso[chest], j.shoulder);
    const Vec3 sway{0.004f * wave(t.stride) * go, 0.007f * std::cos(t.stride * 4 * pi) * go + 0.002f * breath, 0.035f * m.recoil};
    const Mat4 aimed = math::translation(shoulder + Vec3{-0.050f, -0.004f, -0.085f} + sway) *
                       math::rotation_x(t.pitch + 0.05f * m.recoil) * math::rotation_y(0.02f) * math::translation({0, -0.040f, -0.262f});
    const Mat4 slung = torso[chest] * math::translation({0.02f, 1.24f, 0.300f}) * math::rotation_z(0.62f) * math::rotation_x(-pi / 2) * math::rotation_z(pi / 2);
    const Mat4 dropped = math::translation({0.52f, 1.02f, 0.12f}) * math::rotation_x(1.2f) * math::rotation_z(1.45f);
    Mat4 rifle = m.carry > 0.5f ? slung : aimed;
    if (m.down > 0.5f) {
        rifle = dropped;
    }

    const auto held = [&](const Hand& on_rifle, Vec3 elbow) {
        return Arm{math::transform_point(rifle, on_rifle.wrist), elbow, math::transform_direction(rifle, on_rifle.along), math::transform_direction(rifle, on_rifle.palm)};
    };
    const float swing = wave(t.stride) * go * mix(0.12f, 0.24f, run);
    const Arm free_left{{-0.300f, 0.915f + 0.10f * run, -0.040f - swing - 0.10f * run}, {-0.35f, 0, 1}, {}, {}};
    if (m.carry > 0.5f) {
        p.left = free_left;
        p.right = {{0.315f, 0.840f + 0.012f * bob, 0.030f + 0.25f * swing}, {0.3f, 0, 1}, {0, -1, 0}, {-1, 0, 0}};
    } else {
        p.right = held(rifle_grip(), {0.75f, -1.0f, 0.35f});
        p.left = held(rifle_support(), {-0.65f, -1.0f, 0.10f});
        // A shout and a wave of the arm.
        const float waving = std::sin(t.time * 13.0f) * 0.10f;
        const Arm wave_left{{-0.360f + waving, 1.920f, -0.180f}, {-1, -0.2f, 0.3f}, {0.1f, 1, 0}, {0, 0, -1}};
        p.left = blend(p.left, wave_left, m.warn);
    }
    const Arm on_wound{{0.060f, 1.120f, -0.185f}, {1, -0.2f, 0.2f}, {-0.8f, -0.3f, -0.2f}, {0.1f, 0, 1}};
    const Arm on_ground{{-0.480f, 1.020f, 0.060f}, {-0.3f, 0, 1}, {-0.8f, -0.5f, 0}, {0, 0, 1}};
    p.right = blend(p.right, on_wound, m.down);
    p.left = blend(p.left, on_ground, m.down);

    HumanPose out;
    out.bones = solve(j, root, p, feet, 0.12f, false);
    out.rifle = root * rifle;
    const Hand modelled = modelled_hand(j);
    const Mat4 right = out.bones[hand_r] * modelled.frame();
    out.can = right * math::inverse_rigid(can_handle(false).frame());
    return out;
}

// ---- Monsters on two legs ----

namespace {

struct Walker {
    const Biped& joints;
    Gait slow, fast;
    float slow_speed, fast_speed;
    float knees_out;
};
const Walker& walker(MonsterKind kind) {
    static const Walker mimic{mimic_joints, {1.30f, 0.60f, 0.10f, 0.50f, 0.165f}, {2.60f, 0.38f, 0.24f, 0.40f, 0.165f}, 1.5f, 5.0f, 0.10f};
    static const Walker stalker{stalker_joints, {1.75f, 0.60f, 0.17f, 0.48f, 0.21f}, {3.30f, 0.38f, 0.30f, 0.42f, 0.21f}, 1.5f, 5.5f, 0.22f};
    static const Walker warden{warden_joints, {2.60f, 0.60f, 0.22f, 0.50f, 0.26f}, {4.60f, 0.40f, 0.42f, 0.44f, 0.26f}, 2.0f, 11.0f, 0.20f};
    return kind == MonsterKind::warden ? warden : kind == MonsterKind::mimic ? mimic : stalker;
}

struct Wanted {
    Posture posture;
    float rate;  // how fast it gets there
};

Wanted stalker_posture(const MonsterMotion& m) {
    const Travel& t = m.travel;
    const float go = ease(0.2f, 1.5f, t.speed);
    const float beat = wave(t.stride);
    const float twitch = std::sin(t.time * 2.3f) + 0.5f * std::sin(t.time * 5.1f);
    Posture p;
    p.lift = {0.02f * beat * go, -0.10f + 0.020f * std::cos(t.stride * 4 * pi) * go, 0};
    p.pelvis = {-0.10f, 0.14f * beat * go, 0.05f * beat * go};
    p.spine = {-0.13f, -0.10f * beat * go, 0.02f * twitch};
    p.chest = {-0.14f + 0.02f * twitch, -0.12f * beat * go, 0};
    p.head = {0.30f, 0.10f * std::sin(t.time * 0.9f), 0.22f * std::sin(t.time * 0.7f)};
    // Hands held in front of it, ready.
    p.right = {{0.300f, 1.000f + 0.03f * twitch, -0.360f + 0.10f * beat * go}, {0.8f, -0.2f, 0.7f}, {-0.15f, -0.75f, -0.55f}, {-0.6f, -0.2f, 0.6f}};
    p.left = mirrored(Arm{{0.300f, 1.000f - 0.03f * twitch, -0.360f - 0.10f * beat * go}, {0.8f, -0.2f, 0.7f}, {-0.15f, -0.75f, -0.55f}, {-0.6f, -0.2f, 0.6f}});
    switch (m.action) {
        case MonsterAction::rushing:
        case MonsterAction::charging:
        case MonsterAction::leaping:
            p.spine.x = -0.34f;
            p.chest.x = -0.30f;
            p.head.x = 0.62f;
            p.right = {{0.420f, 1.150f, 0.300f + 0.20f * beat}, {0.7f, 0.2f, 0.7f}, {0.2f, -0.5f, 0.6f}, {-0.8f, 0, 0}};
            p.left = mirrored(Arm{{0.420f, 1.150f, 0.300f - 0.20f * beat}, {0.7f, 0.2f, 0.7f}, {0.2f, -0.5f, 0.6f}, {-0.8f, 0, 0}});
            return {p, 9.0f};
        case MonsterAction::winding_up: {
            // It straightens to its full height and raises its claws.
            const float shake = 0.012f * std::sin(t.time * 60.0f);
            p.lift.y = 0.0f;
            p.pelvis.x = 0.05f;
            p.spine = {0.16f, 0, shake};
            p.chest = {0.22f, 0, shake};
            p.head = {-0.10f, 0, 0};
            p.right = {{0.440f, 2.080f, 0.000f + shake}, {0.9f, 0.1f, 0.3f}, {-0.1f, 0.45f, -0.75f}, {-0.1f, -0.75f, -0.5f}};
            p.left = mirrored(p.right);
            return {p, 9.0f};
        }
        case MonsterAction::recovering:
            if (m.since < 0.30f) {
                p.lift.y = -0.16f;
                p.spine.x = -0.50f;
                p.chest.x = -0.42f;
                p.head.x = 0.70f;
                p.right = {{0.050f, 0.980f, -0.600f}, {0.8f, 0.3f, 0.4f}, {-0.3f, -0.85f, -0.3f}, {0, -0.3f, 0.9f}};
                p.left = mirrored(p.right);
                return {p, 26.0f};
            }
            return {p, 5.0f};
        case MonsterAction::stunned:
            p.spine = {0.36f, 0.2f, 0.10f * std::sin(t.time * 31.0f)};
            p.chest = {0.32f, 0.2f, 0};
            p.head = {0.50f, 0.3f, 0.3f};
            p.right = {{0.560f, 1.420f, 0.100f}, {0.5f, -0.6f, 0.6f}, {0.6f, 0.6f, 0}, {0, 0, -1}};
            p.left = {{-0.520f, 1.180f, -0.150f}, {-0.6f, -0.6f, 0.6f}, {-0.6f, 0.5f, 0}, {0, 0, -1}};
            return {p, 16.0f};
        case MonsterAction::dying: {
            const float fall = ease(0.0f, 0.9f, m.since);
            p.lift = {0, -0.72f * fall, 0.10f * fall};
            p.pelvis = {0.10f, 0, 0};
            p.spine = {-0.35f - 0.35f * fall, 0.2f, 0.1f};
            p.chest = {-0.35f - 0.30f * fall, 0.1f, 0};
            p.head = {-0.45f * fall, 0.2f, 0.4f};
            p.right = {{0.380f, 0.980f, -0.400f}, {0.8f, 0.2f, 0.6f}, {}, {}};
            p.left = {{-0.420f, 0.900f, -0.300f}, {-0.8f, 0.2f, 0.6f}, {}, {}};
            p.kneel = fall;
            return {p, 10.0f};
        }
        default:
            return {p, 7.0f};
    }
}

Wanted mimic_posture(const MonsterMotion& m) {
    const Travel& t = m.travel;
    const float go = ease(0.2f, 1.5f, t.speed);
    const float beat = wave(t.stride);
    // Now and then a jerk goes through it.
    const float jerk = std::pow(std::max(0.0f, std::sin(t.time * 3.7f) * std::sin(t.time * 2.1f)), 6.0f);
    Posture p;
    p.lift = {0.015f * beat * go, -0.05f + 0.020f * std::cos(t.stride * 4 * pi) * go, 0};
    p.pelvis = {-0.04f, 0.10f * beat * go, 0.04f * beat * go};
    p.spine = {-0.10f, -0.08f * beat * go, 0.06f + 0.16f * jerk};
    p.chest = {-0.12f, -0.08f * beat * go, 0.07f};
    p.head = {0.10f - 0.3f * jerk, 0.12f * std::sin(t.time * 0.8f), 0.45f + 0.35f * jerk};
    // It holds its hands as if there were a rifle in them.
    p.right = {{0.150f, 1.300f, -0.330f}, {0.9f, -0.8f, 0.3f}, {-0.25f, -0.35f, -0.85f}, {-0.7f, 0.2f, 0}};
    p.left = {{-0.060f, 1.330f + 0.04f * jerk, -0.560f}, {-0.8f, -0.8f, 0.2f}, {0.15f, -0.35f, -0.85f}, {0.4f, 0.7f, 0}};
    switch (m.action) {
        case MonsterAction::rushing:
        case MonsterAction::charging:
        case MonsterAction::leaping:
            p.spine.x = -0.26f;
            p.chest.x = -0.24f;
            p.head = {0.40f, 0, 0.25f};
            p.right = {{0.260f, 1.480f, -0.640f}, {0.9f, -0.6f, 0.3f}, {-0.1f, 0.15f, -0.95f}, {-0.2f, -0.9f, 0}};
            p.left = mirrored(p.right);
            return {p, 9.0f};
        case MonsterAction::winding_up:
            p.spine.x = 0.14f;
            p.chest.x = 0.18f;
            p.head = {0.30f, 0, 0.05f * std::sin(t.time * 50.0f)};
            p.right = {{0.560f, 1.760f, -0.060f}, {0.6f, -0.7f, 0.4f}, {0.1f, 0.6f, -0.6f}, {-0.5f, 0, -0.8f}};
            p.left = mirrored(p.right);
            return {p, 12.0f};
        case MonsterAction::recovering:
            if (m.since < 0.30f) {
                p.spine.x = -0.36f;
                p.chest.x = -0.30f;
                p.head = {0.50f, 0, 0};
                p.right = {{0.030f, 1.320f, -0.680f}, {0.9f, -0.2f, 0.3f}, {-0.5f, -0.4f, -0.7f}, {-0.6f, 0, 0.6f}};
                p.left = mirrored(p.right);
                return {p, 24.0f};
            }
            return {p, 5.0f};
        case MonsterAction::stunned:
            p.spine = {0.30f, -0.2f, 0};
            p.chest = {0.26f, -0.2f, 0};
            p.head = {0.55f, 0, -0.5f};
            p.right = {{0.520f, 1.260f, 0.050f}, {0.5f, -0.6f, 0.6f}, {}, {}};
            p.left = mirrored(p.right);
            return {p, 14.0f};
        case MonsterAction::dying: {
            const float fall = ease(0.0f, 0.9f, m.since);
            p.lift = {0, -0.70f * fall, 0.08f * fall};
            p.spine = {-0.30f * fall, 0, 0.3f * fall};
            p.chest = {-0.35f * fall, 0, 0.2f * fall};
            p.head = {-0.50f * fall, 0, 0.7f};
            p.right = {{0.400f, 1.000f, -0.200f}, {0.8f, 0, 0.6f}, {}, {}};
            p.left = mirrored(p.right);
            p.kneel = fall;
            return {p, 10.0f};
        }
        default:
            return {p, 7.0f};
    }
}

Wanted warden_posture(const MonsterMotion& m) {
    const Travel& t = m.travel;
    const float go = ease(0.3f, 2.0f, t.speed);
    const float beat = wave(t.stride);
    const float breath = std::sin(t.time * 2.6f);
    Posture p;
    p.lift = {0.05f * beat * go, -0.10f + 0.045f * std::cos(t.stride * 4 * pi) * go, 0};
    p.pelvis = {-0.06f, 0.13f * beat * go, 0.05f * beat * go};
    p.spine = {-0.12f, -0.08f * beat * go, 0};
    p.chest = {-0.14f + 0.025f * breath, -0.16f * beat * go, 0};
    p.head = {0.24f, 0.14f * std::sin(t.time * 1.1f), 0};
    p.right = {{0.860f, 1.130f, -0.260f + 0.30f * beat * go}, {0.7f, 0, 0.8f}, {}, {}};
    p.left = {{-0.820f, 1.150f, -0.240f - 0.30f * beat * go}, {-0.7f, 0, 0.8f}, {}, {}};
    switch (m.action) {
        case MonsterAction::rushing:
        case MonsterAction::charging:
        case MonsterAction::leaping:
            p.lift.y -= 0.12f;
            p.pelvis.x = -0.22f;
            p.spine.x = -0.36f;
            p.chest.x = -0.30f;
            p.head.x = 0.62f;
            p.right = {{0.560f, 1.500f, -0.820f}, {0.9f, -0.3f, 0.3f}, {-0.5f, 0.2f, -0.7f}, {-0.4f, -0.6f, 0}};
            p.left = {{-0.660f, 1.500f, -0.660f}, {-0.9f, -0.3f, 0.3f}, {0.5f, 0.2f, -0.7f}, {0.4f, -0.6f, 0}};
            return {p, 7.0f};
        case MonsterAction::winding_up: {
            const float shake = 0.010f * std::sin(t.time * 55.0f);
            p.lift.y = 0.0f;
            p.spine = {0.18f, 0, shake};
            p.chest = {0.26f, 0, shake};
            p.head = {-0.14f, 0, 0};
            p.right = {{0.420f, 3.080f, 0.050f}, {0.9f, 0, 0.4f}, {-0.3f, 0.4f, -0.5f}, {-0.6f, -0.4f, 0}};
            p.left = mirrored(p.right);
            return {p, 7.5f};
        }
        case MonsterAction::recovering:
            if (m.since < 0.34f) {
                p.lift.y = -0.34f;
                p.pelvis.x = -0.20f;
                p.spine.x = -0.55f;
                p.chest.x = -0.42f;
                p.head.x = 0.70f;
                p.right = {{0.300f, 1.080f, -0.980f}, {0.9f, 0.1f, 0.3f}, {-0.1f, -0.9f, -0.3f}, {-0.7f, 0, 0}};
                p.left = mirrored(p.right);
                return {p, 24.0f};
            }
            return {p, 4.0f};
        case MonsterAction::stunned:
            p.lift = {0, -0.52f, 0.05f};
            p.kneel = 1.0f;
            p.spine = {-0.34f, 0.1f, 0.03f * std::sin(t.time * 24.0f)};
            p.chest = {-0.34f, 0.1f, 0};
            p.head = {-0.50f, 0.1f, 0.2f};
            p.right = {{0.620f, 1.080f, -0.560f}, {0.8f, 0.2f, 0.5f}, {}, {}};
            p.left = {{-0.780f, 1.120f, -0.200f}, {-0.8f, 0.2f, 0.5f}, {}, {}};
            return {p, 9.0f};
        case MonsterAction::dying: {
            const float fall = ease(0.0f, 1.1f, m.since);
            p.lift = {0, -0.95f * fall, 0.10f};
            p.kneel = 1.0f;
            p.spine = {-0.45f * fall, 0, 0.1f};
            p.chest = {-0.50f * fall, 0.1f, 0.1f};
            p.head = {-0.55f * fall, 0, 0.3f};
            p.right = {{0.700f, 0.980f, -0.500f}, {0.8f, 0.2f, 0.5f}, {}, {}};
            p.left = mirrored(p.right);
            return {p, 8.0f};
        }
        default:
            return {p, 5.0f};
    }
}

}  // namespace

Skeleton pose_monster(MonsterKind kind, MonsterMotion& m, float seconds) {
    const Walker& w = walker(kind);
    const Travel& t = m.travel;
    const Wanted wanted = kind == MonsterKind::warden   ? warden_posture(m)
                          : kind == MonsterKind::mimic ? mimic_posture(m)
                                                       : stalker_posture(m);
    m.posture = m.fresh ? wanted.posture : blend(m.posture, wanted.posture, 1.0f - std::exp(-wanted.rate * seconds));
    m.fresh = false;

    const float run = ease(w.slow_speed, w.fast_speed, t.speed);
    const Gait gait{mix(w.slow.cycle, w.fast.cycle, run), mix(w.slow.stance, w.fast.stance, run), mix(w.slow.lift, w.fast.lift, run),
                    mix(w.slow.ahead, w.fast.ahead, run), w.slow.foot};
    Feet feet = walk(t, gait);
    const float k = m.posture.kneel;
    const float size = w.joints.hip.y;
    feet[1].offset = math::lerp(feet[1].offset, {0.02f, 0.05f * size, 0.44f * size}, k);
    feet[1].tilt = mix(feet[1].tilt, -1.15f, k);
    feet[0].offset = math::lerp(feet[0].offset, {-0.06f, 0, -0.16f * size}, k);
    feet[0].tilt = mix(feet[0].tilt, 0.0f, k);
    // In the end it sinks away.
    const float sunk = m.action == MonsterAction::dying ? ease(0.95f, 1.60f, m.since) * size * 0.9f : 0.0f;
    const Mat4 root = math::translation(t.feet - Vec3{0, sunk, 0}) * math::rotation_y(t.yaw);
    return solve(w.joints, root, m.posture, feet, w.knees_out, true);
}

// ---- The crawler ----

CrawlerSkeleton pose_crawler(const CrawlerMotion& m) {
    CrawlerSkeleton b;
    const float go = ease(0.15f, 1.2f, m.speed);
    const float breath = std::sin(m.time * 3.1f);
    Vec3 lift{0.012f * wave(m.stride) * go, 0.010f * breath + 0.016f * std::cos(m.stride * 4 * pi) * go, 0};
    Vec3 turn{0, 0.05f * wave(m.stride) * go, 0.05f * wave(m.stride + 0.2f) * go};
    Vec3 look{0.12f * std::sin(m.time * 1.7f), 0.30f * std::sin(m.time * 1.1f), 0.35f * std::sin(m.time * 0.8f)};
    float curl = 0.0f;    // legs drawn in, as dead insects do
    float reach = 0.0f;   // front legs raised, ready to jump
    float spread = 0.0f;  // stretched out in mid-air
    float over = 0.0f;    // rolled on its back
    switch (m.action) {
        case MonsterAction::winding_up: {
            const float t = ease(0.0f, 0.25f, m.since);
            lift.y -= 0.150f * t;
            lift.z += 0.090f * t;
            turn.x = 0.32f * t;
            turn.z += 0.02f * std::sin(m.time * 70.0f);
            look = {0.15f, 0, 0};
            reach = t;
            break;
        }
        case MonsterAction::leaping:
        case MonsterAction::rushing:
        case MonsterAction::charging:
            spread = m.action == MonsterAction::leaping ? 1.0f : 0.0f;
            look = {0.25f * spread, 0, 0};
            break;
        case MonsterAction::stunned:
            turn = {0.12f * std::sin(m.time * 33.0f), 0.2f, 0.25f * std::sin(m.time * 27.0f)};
            curl = 0.35f;
            break;
        case MonsterAction::dying:
            over = ease(0.0f, 0.40f, m.since);
            curl = ease(0.10f, 0.80f, m.since);
            lift.y = -0.14f * over - 0.55f * ease(1.0f, 1.6f, m.since);
            break;
        default:
            break;
    }
    turn.z += pi * over;
    lift.y += 0.10f * over;
    const Mat4 body = m.place * math::translation(lift) * about(crawler_body, turned(turn));
    b[0] = body;
    b[1] = body * about(crawler_neck, turned(look));
    const Mat4 ground = over > 0.0f ? body : m.place;
    for (int i = 0; i < crawler_legs; ++i) {
        const CrawlerLeg leg = crawler_leg(i);
        const auto n = static_cast<std::size_t>(i);
        // Three legs stand while the other three step.
        const bool first = (i == 0 || i == 3 || i == 4);
        const float phase = m.stride + (first ? 0.0f : 0.5f) + 0.03f * static_cast<float>(i);
        const float p = phase - std::floor(phase);
        constexpr float cycle = 0.80f;
        Vec3 foot = leg.foot;
        if (p < 0.5f) {
            foot.z += (p * 4 - 1) * cycle * 0.25f * go;
        } else {
            const float s = (p - 0.5f) * 2;
            foot.z += (1 - 2 * s * s * (3 - 2 * s)) * cycle * 0.25f * go;
            foot.y += 0.17f * std::sin(pi * s) * go;
        }
        const float front = i < 2 ? 1.0f : i < 4 ? 0.35f : 0.0f;
        foot = math::lerp(foot, {leg.foot.x * 0.72f, 0.62f + 0.05f * std::sin(m.time * 40.0f + static_cast<float>(i)), leg.foot.z - 0.18f}, reach * front);
        foot = math::lerp(foot, {leg.foot.x * 1.05f, 0.42f - 0.10f * front, leg.foot.z + (i < 2 ? -0.28f : i < 4 ? 0.10f : 0.34f)}, spread);
        foot = math::lerp(foot, {leg.foot.x * 0.36f, 0.05f, leg.foot.z * 0.45f - 0.04f}, curl);
        const Vec3 hip = math::transform_point(body, leg.hip);
        Vec3 tip = math::transform_point(ground, foot);
        const Vec3 out_way = math::normalize(Vec3{leg.knee.x - leg.hip.x, 0, leg.knee.z - leg.hip.z});
        const Vec3 hinge = math::transform_direction(ground, math::normalize(out_way * 0.55f + Vec3{0, 1, 0}));
        const Vec3 modelled_hinge = math::normalize(out_way * 0.55f + Vec3{0, 1, 0});
        const Vec3 knee = middle_joint(hip, tip, math::length(leg.knee - leg.hip), math::length(leg.foot - leg.knee), hinge);
        b[2 + n * 2] = moved({leg.hip, leg.knee, modelled_hinge}, {hip, knee, hinge});
        b[3 + n * 2] = moved({leg.knee, leg.foot, modelled_hinge}, {knee, tip, hinge});
    }
    return b;
}

// ---- First person ----

FirstPersonPose pose_first_person(const FirstPersonMotion& m) {
    FirstPersonPose out;
    const float go = ease(0.3f, 3.0f, m.speed);
    const float breath = std::sin(m.time * 1.7f);
    const float bob_x = wave(m.stride) * 0.0085f * go;
    const float bob_y = -std::abs(std::sin(m.stride * 2 * pi)) * 0.0105f * go + 0.0014f * breath;

    // The reload: tip the rifle, pull the magazine, push in a new one, turn it back.
    const float r = m.reload;
    const bool reloading = r >= 0.0f;
    const float tipped = reloading ? ease(0.0f, 0.14f, r) * (1 - ease(0.84f, 1.0f, r)) : 0.0f;
    const float out_of_well = reloading ? ease(0.18f, 0.34f, r) * (1 - ease(0.52f, 0.68f, r)) : 0.0f;
    const float slap = reloading ? std::exp(-std::pow((r - 0.70f) / 0.030f, 2.0f)) : 0.0f;
    const float tug = reloading ? std::exp(-std::pow((r - 0.19f) / 0.030f, 2.0f)) : 0.0f;

    const float away = std::max(m.lowered, m.carry);
    Vec3 place{0.128f + bob_x - m.turn_x * 0.030f, -0.188f + bob_y + m.turn_y * 0.026f - 0.030f * m.fall, -0.352f};
    place += Vec3{0, 0.004f, 0.046f} * m.recoil;
    place += Vec3{-0.030f, 0.150f + 0.020f * slap - 0.010f * tug, -0.050f} * tipped;
    place += Vec3{0.05f, -0.42f, 0.10f} * away;
    const Mat4 rifle = math::translation(place) * math::rotation_y(0.030f + 0.075f * m.turn_x + 0.16f * tipped) *
                       math::rotation_x(0.006f + 0.060f * m.recoil - 0.070f * m.turn_y - 0.045f * m.fall + 0.20f * tipped - 0.05f * tug - 0.65f * away) *
                       math::rotation_z(-0.030f * go * wave(m.stride) - 0.09f * m.turn_x - 0.78f * tipped + 0.012f * m.recoil);
    out.rifle = rifle;
    out.right_arm = rifle;
    const Vec3 down_well = Vec3{-0.03f, -0.150f, 0.030f} * out_of_well;
    out.magazine = rifle * math::translation(down_well) * about({0, -0.09f, -0.10f}, math::rotation_x(0.35f * out_of_well));

    // The left hand leaves the handguard for the magazine and comes back.
    const float busy = reloading ? ease(0.05f, 0.17f, r) * (1 - ease(0.74f, 0.90f, r)) : 0.0f;
    const Hand support = rifle_support();
    const Vec3 along = math::normalize(Vec3{0.55f, 0.55f, -0.62f});
    Vec3 palm{0.80f, -0.55f, 0.20f};
    palm = math::normalize(palm - along * math::dot(palm, along));
    const Hand at_magazine{Vec3{-0.070f, -0.205f, -0.050f} + down_well, along, palm};
    const Hand now{math::lerp(support.wrist, at_magazine.wrist, busy), math::normalize(math::lerp(support.along, at_magazine.along, busy)), {}};
    Vec3 turned_palm = math::lerp(support.palm, at_magazine.palm, busy);
    turned_palm = math::normalize(turned_palm - now.along * math::dot(turned_palm, now.along));
    out.left_arm = rifle * Hand{now.wrist, now.along, turned_palm}.frame() * math::inverse_rigid(support.frame());

    // The can swings in the right hand.
    const float swing = 0.10f * wave(m.stride) * go + 0.05f * m.turn_x;
    const Mat4 hung = math::translation({0.285f + bob_x * 1.5f, -0.128f + bob_y * 1.6f - 0.40f * (1 - m.carry), -0.500f}) * math::rotation_y(0.20f) *
                      math::rotation_x(swing) * math::translation({0, -0.545f, 0});
    out.can = hung;
    if (m.carry > 0.02f && m.lowered < 0.5f) {
        // The elbow stays out to the side, out of view.
        const Hand grip = can_handle(false);
        out.right_arm = hung * about(grip.wrist + grip.along * 0.08f, math::rotation_z(-0.85f)) * grip.frame() * math::inverse_rigid(rifle_grip().frame());
    }
    return out;
}

}  // namespace client
