#pragma once

#include <cstdint>

#include "math/vec3.hpp"

namespace client {

enum class Sound : std::uint8_t {
    own_shot,
    shot,
    dry_fire,
    magazine_out,
    magazine_in,
    impact,
    wound,
    step,
    step_water,
    heartbeat,
    warning,       // someone shouts at you
    warned,        // you shouted
    ping,          // a place was marked
    struck,
    stalker_attack,
    crawler_attack,
    mimic_attack,
    warden_attack,
    warden_step,
    warden_smash,
    roar,
    monster_dies,
    breath,        // of a monster
    vanish,        // it has chosen you
    drip,
    thunder,
    job_step,
    power_down,
    power_up,
    pick_up,
    down,
    revived,
    cleared,
    failed,
    won,
    intro,         // before the title
    title,         // the title appears
    begin,         // the arena is open
    hit,           // you hit something
    kill,          // you killed something
    hover,         // another row of a menu
    click,
    kill_cam,      // you see what was hunting you
    count,
};

// Something to be heard now.
struct Cue {
    Sound sound = Sound::click;
    math::Vec3 position;
    bool everywhere = false;  // no direction, no distance
    float volume = 1.0f;
    float pitch = 1.0f;
    float delay = 0.0f;  // seconds
};

}  // namespace client
