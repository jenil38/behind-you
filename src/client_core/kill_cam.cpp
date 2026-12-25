#include "client_core/kill_cam.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "sim/level.hpp"

namespace client {
namespace {

using math::Vec3;

constexpr float closing = 0.16f;  // seconds until it is black
constexpr float opening = 0.34f;  // and until the game is back
constexpr float elbow_room = 0.28f;  // between the camera and anything solid
constexpr float arc = 0.30f;  // radians it travels
constexpr float nearest = 1.2f;  // metres; closer shows nothing

// How to film each kind. Heights are above the ground, in metres.
struct Style {
    float distance;
    float camera;
    float aim;       // while it stands
    float aim_down;  // once it has collapsed
    float middle;
    float head;
};
constexpr std::array<Style, sim::monster_kinds> styles{{
    {4.0f, 0.90f, 1.22f, 0.78f, 0.90f, 1.75f},
    {2.5f, 0.80f, 0.38f, 0.30f, 0.35f, 0.45f},
    {3.5f, 1.00f, 1.15f, 0.78f, 0.90f, 1.75f},
    {5.4f, 1.10f, 1.75f, 1.15f, 1.45f, 2.80f},
}};
const Style& style(sim::MonsterKind kind) { return styles[static_cast<std::size_t>(kind)]; }

float smooth(float from, float to, float x) {
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
float mix(float a, float b, float t) { return a + (b - a) * t; }

// How much of the way is free, from 0 to 1, for something as thick as the camera.
float free_share(const sim::Level& level, Vec3 from, Vec3 to) {
    float share = 1.0f;
    for (const sim::LevelBox& solid : level.boxes) {
        const Vec3 off = from - solid.box.center;
        const Vec3 gap{std::max(0.0f, std::abs(off.x) - solid.box.half.x), std::max(0.0f, std::abs(off.y) - solid.box.half.y),
                       std::max(0.0f, std::abs(off.z) - solid.box.half.z)};
        const float thick = std::min(elbow_room, 0.85f * math::length(gap));  // it may start right beside a wall
        const sim::Aabb wide{solid.box.center, solid.box.half + Vec3{thick, thick, thick}};
        if (const auto t = sim::segment_hit(from, to - from, wide)) {
            share = std::min(share, *t);
        }
    }
    return share;
}
// The height of whatever the monster stands on, or will fall on.
float ground_below(const sim::Level& level, Vec3 body) {
    constexpr float deep = 30.0f;
    constexpr float foothold = 0.5f;  // the middle of a body may be over the edge
    float drop = 1.0f;
    for (const sim::LevelBox& solid : level.boxes) {
        const sim::Aabb wide{solid.box.center, solid.box.half + Vec3{foothold, 0, foothold}};
        const auto t = sim::segment_hit(body, {0, -deep, 0}, wide);
        if (t && *t > 0.0f) {  // otherwise it is a wall beside it
            drop = std::min(drop, *t);
        }
    }
    return drop < 1.0f ? body.y - deep * drop : 0.0f;
}
float distance_to_line(Vec3 point, Vec3 from, Vec3 to) {
    const Vec3 way = to - from;
    const float t = std::clamp(math::dot(point - from, way) / std::max(math::dot(way, way), 1e-4f), 0.0f, 1.0f);
    return math::length(point - (from + way * t));
}
Vec3 around(float angle) { return {std::sin(angle), 0.0f, std::cos(angle)}; }

}  // namespace

void KillCam::begin(const sim::Level& level, const sim::MonsterState& monster, Vec3 killer, std::span<const Vec3> others) {
    time_ = 0.0f;
    monster_ = monster.id;
    kind_ = monster.kind;
    const Style& film = style(kind_);

    // Whatever was climbing or leaping comes down, so everything is measured from there.
    ground_ = {monster.position.x, ground_below(level, monster.position), monster.position.z};

    // From where can it be seen best? Half from the side, as a portrait.
    const Vec3 middle = ground_ + Vec3{0, 0.7f, 0};
    const float front = monster.yaw + math::pi;
    float best = -std::numeric_limits<float>::max();
    for (int i = 0; i < 24; ++i) {
        const float off = math::wrap_angle(static_cast<float>(i) * math::pi / 12.0f);
        const float turn = off > 0 ? -arc : arc;  // round to its front
        float room = film.distance;
        for (const float share : {0.0f, 0.5f, 1.0f}) {
            const Vec3 far_end = ground_ + around(front + off + turn * share) * film.distance + Vec3{0, film.camera, 0};
            room = std::min(room, film.distance * free_share(level, middle, far_end));
        }
        const Vec3 camera = ground_ + around(front + off + turn * 0.5f) * room + Vec3{0, film.camera, 0};
        float score = 3.0f * std::min(room / film.distance, 1.0f) - 0.9f * std::abs(std::abs(off) - 0.85f);
        score -= 2.0f * smooth(1.5f, 2.2f, std::abs(off));  // no face, no reveal
        if (room < nearest) {
            score -= 10.0f * (nearest - room);
        }
        const Vec3 way = around(front + off + turn) * room - around(front + off) * room;
        for (const Vec3 other : others) {
            // Nobody in the way, and nobody's head filling a corner.
            score -= 2.5f * smooth(1.0f, 0.4f, distance_to_line(other, camera, middle));
            score -= 1.5f * smooth(1.9f, 0.9f, distance_to_line(other, camera - way * 0.5f, camera + way * 0.5f));
        }
        // On its bright side.
        score += 0.7f * math::dot(around(front + off), level.sun);
        // And with an open view, not with a wall across half of the picture.
        for (const float side : {-0.42f, 0.42f}) {
            const Vec3 edge = camera - around(front + off + turn * 0.5f + side) * room;
            score -= 0.6f * (1.0f - free_share(level, camera, edge));
        }
        if (score > best) {
            best = score;
            angle_ = front + off;
            turn_ = turn;
            distance_ = room;
        }
    }
    if (distance_ < 0.5f * nearest) {
        // Wedged into something. The way the bullet came is free.
        angle_ = std::atan2(killer.x - ground_.x, killer.z - ground_.z);
        turn_ = 0.0f;
        distance_ = std::clamp(std::hypot(killer.x - ground_.x, killer.z - ground_.z) - 0.4f, nearest, film.distance);
    }
}

void KillCam::advance(float seconds) { time_ += seconds; }

void KillCam::skip() {
    if (time_ < sim::kill_cam_seconds - closing) {
        time_ = sim::kill_cam_seconds - closing;
    }
}

float KillCam::pace() const {
    // Almost still at first, then slowly on.
    return running() ? mix(0.10f, 0.42f, smooth(0.35f, 1.3f, time_)) : 1.0f;
}

float KillCam::veil() const {
    return smooth(sim::kill_cam_seconds - closing, sim::kill_cam_seconds, time_) * (1.0f - smooth(sim::kill_cam_seconds, sim::kill_cam_seconds + opening, time_));
}

Vec3 KillCam::place(float share) const {
    return ground_ + around(angle_ + turn_ * share) * (distance_ * mix(1.0f, 0.90f, share)) + Vec3{0, style(kind_).camera, 0};
}

KillCam::View KillCam::view(Vec3 body) const {
    const Style& film = style(kind_);
    const float share = smooth(-0.6f, sim::kill_cam_seconds + 0.6f, time_);
    const float standing = std::max(film.aim, film.head - 0.35f * distance_);  // close up, only its upper part fits
    const float height = mix(standing, film.aim_down, smooth(0.7f, 2.2f, time_));
    const float in_the_air = std::max(0.0f, body.y - ground_.y - film.middle);  // in a leap, or falling off a ceiling
    const Vec3 position = place(share);
    const Vec3 to = Vec3{body.x, ground_.y + height + in_the_air, body.z} - position;
    View out;
    out.position = position;
    out.vertical_fov = 0.74f;
    // A little beside the middle: that is where its name goes.
    out.yaw = math::wrap_angle(std::atan2(-to.x, -to.z) + 0.13f);
    out.pitch = std::atan2(to.y, std::hypot(to.x, to.z));
    return out;
}

}  // namespace client
