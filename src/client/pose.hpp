#pragma once

#include <array>
#include <cstdint>

#include "bodies.hpp"
#include "math/mat4.hpp"
#include "sim/world.hpp"

// Turns what the server knows about a body, little more than a place and a direction,
// into bones.
namespace client {

using Skeleton = std::array<Mat4, biped_bones>;

// How a body travels. Its owner keeps this up to date from the places it has been.
struct Travel {
    Vec3 feet;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float time = 0.0f;    // seconds, for breathing and trembling
    float stride = 0.0f;  // steps taken so far, two feet to a step
    float speed = 0.0f;   // over the ground
    Vec3 way{0, 0, -1};   // it moves, seen by itself: right, up, back
    float air = 0.0f;     // 1 while off the ground
};

// One arm. Places are on the body as it was modelled, before it bends.
struct Arm {
    Vec3 wrist;
    Vec3 elbow;     // which way the elbow points
    Vec3 along{};   // the fingers; zero leaves them in line with the forearm
    Vec3 palm{};
};
// Everything above the legs. Postures can be blended, which is how movements start
// and end smoothly.
struct Posture {
    Vec3 lift;     // of the hips from where they were modelled
    Vec3 pelvis;   // turns about x, y and z
    Vec3 spine;
    Vec3 chest;
    Vec3 head;
    Arm left;
    Arm right;
    float kneel = 0.0f;  // of the right leg
};
Posture blend(const Posture& a, const Posture& b, float t);

struct HumanMotion {
    Travel travel;
    float down = 0.0f;    // 1 lying on the ground
    float carry = 0.0f;   // 1 with a fuel can in hand
    float recoil = 0.0f;
    float warn = 0.0f;    // 1 while shouting and waving
};
struct HumanPose {
    Skeleton bones;
    Mat4 rifle;
    Mat4 can;
};
HumanPose pose_human(const HumanMotion& motion);

struct MonsterMotion {
    Travel travel;
    sim::MonsterAction action = sim::MonsterAction::hunting;
    float since = 0.0f;  // seconds in this action
    Posture posture;     // the one it is in, on the way to the next
    bool fresh = true;   // it has none yet
};
// Moves the posture on and turns it into bones.
Skeleton pose_monster(sim::MonsterKind kind, MonsterMotion& motion, float seconds);

using CrawlerSkeleton = std::array<Mat4, crawler_bones>;
struct CrawlerMotion {
    Mat4 place;           // of the surface it stands on; y points away from it
    float time = 0.0f;
    float stride = 0.0f;
    float speed = 0.0f;
    sim::MonsterAction action = sim::MonsterAction::hunting;
    float since = 0.0f;
};
CrawlerSkeleton pose_crawler(const CrawlerMotion& motion);

// What the player sees of itself.
struct FirstPersonMotion {
    float time = 0.0f;
    float stride = 0.0f;
    float speed = 0.0f;
    float turn_x = 0.0f;   // recent turning, which the weapon follows late
    float turn_y = 0.0f;
    float recoil = 0.0f;   // 1 right after a shot
    float reload = -1.0f;  // progress from 0 to 1, or -1
    float lowered = 0.0f;  // 1 with the rifle out of sight
    float carry = 0.0f;
    float fall = 0.0f;     // pushed down by landing
};
struct FirstPersonPose {  // all relative to the camera
    Mat4 rifle;
    Mat4 magazine;
    Mat4 left_arm;
    Mat4 right_arm;
    Mat4 can;
};
FirstPersonPose pose_first_person(const FirstPersonMotion& motion);

}  // namespace client
