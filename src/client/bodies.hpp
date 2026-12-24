#pragma once

#include <array>

#include "math/mat4.hpp"
#include "math/vec3.hpp"
#include "render/mesh_builder.hpp"

namespace client {

using math::Mat4;
using math::Vec3;

// Bones of everything that walks on two legs.
enum Bone : int {
    pelvis, spine, chest, head,
    arm_l, arm_r, forearm_l, forearm_r, hand_l, hand_r,
    thigh_l, thigh_r, shin_l, shin_r, foot_l, foot_r,
    biped_bones,
};

// Where the joints are in the pose a body is modelled in. It stands at the origin and
// looks towards -z. Limbs are those of the right side; the left mirrors them.
struct Biped {
    Vec3 pelvis, spine, chest, neck, head;
    Vec3 shoulder, elbow, wrist;
    Vec3 hip, knee, ankle, toe;
};
extern const Biped human_joints;
extern const Biped mimic_joints;
extern const Biped stalker_joints;
extern const Biped warden_joints;

// A wrist, and how the hand is turned: along the fingers, and out of the palm.
struct Hand {
    Vec3 wrist;
    Vec3 along;
    Vec3 palm;
    Mat4 frame() const;
};
// The right hand as it is modelled.
Hand modelled_hand(const Biped& joints);

// Bones of the crawler: body, head, then two for each of its six legs.
inline constexpr int crawler_legs = 6;
inline constexpr int crawler_bones = 2 + crawler_legs * 2;
struct CrawlerLeg {
    Vec3 hip, knee, foot;
};
extern const Vec3 crawler_body;
extern const Vec3 crawler_neck;
CrawlerLeg crawler_leg(int number);  // even on the left, front to back

struct BodyMesh {
    render::MeshData plain;
    render::MeshData colored;  // takes the colour of its player
    render::MeshData burning;  // shines when the monster is about to strike
};
// `coarse` is 1 for a close look and more for triangles that many times as wide.
BodyMesh make_human(float coarse);
BodyMesh make_mimic(float coarse);
BodyMesh make_stalker(float coarse);
BodyMesh make_crawler(float coarse);
BodyMesh make_warden(float coarse);

// Things to hold. The rifle points towards -z; its origin is where the right hand is.
struct RifleMesh {
    render::MeshData body;
    render::MeshData magazine;
    render::MeshData lamp;  // the glass of its flashlight
};
RifleMesh make_rifle();
inline const Vec3 rifle_muzzle{0.0f, 0.062f, -0.600f};
inline const Vec3 rifle_lamp{-0.040f, 0.052f, -0.425f};
// Where the hands go on it.
Hand rifle_grip();     // right
Hand rifle_support();  // left
// Forearms and gloves as their owner sees them, already on the rifle.
struct FirstPersonArms {
    render::MeshData right;
    render::MeshData left;
};
FirstPersonArms make_first_person_arms();

render::MeshData make_fuel_can();  // stands at the origin
Hand can_handle(bool left);

}  // namespace client
