#pragma once

#include <cstdint>

#include "math/vec3.hpp"
#include "sim/world.hpp"

// Plain data. All behaviour lives in the systems in players.cpp and monsters.cpp.
namespace sim {

struct Position {
    math::Vec3 value;  // centre of the body
};
struct Velocity {
    math::Vec3 value;
};
struct Collider {
    math::Vec3 half;
};
struct Health {
    int current = max_health;
    int maximum = max_health;
};

struct Player {
    PlayerId id = no_player;
    NetId net_id = 0;
    PlayerInput input;
    std::uint16_t seen = 0;      // buttons seen since the last step
    std::uint16_t previous = 0;  // buttons held at the last step
    bool on_ground = false;
    bool down = false;
    float revive = 0.0f;  // seconds of help received
    float healing = 0.0f;  // fractions of a health point
    int unhurt_ticks = 0;
    int fire_cooldown = 0;
    int ammo = magazine_size;
    int reload_ticks = 0;
    int warn_cooldown = 0;
    int ping_cooldown = 0;
    int pickup_delay = 0;
    int safe_ticks = 0;      // nothing can hurt them that long
    int kill_cam_pause = 0;  // ticks until they can get another one
    int kills = 0;
    int warnings = 0;
    int revives = 0;

    std::uint16_t held() const { return static_cast<std::uint16_t>(input.buttons | seen); }
    bool holds(Button button) const { return (held() & button) != 0; }
    // Pressed just now, as opposed to still held.
    bool pressed(Button button) const { return (held() & ~previous & button) != 0; }
};

struct Monster {
    MonsterKind kind = MonsterKind::stalker;
    NetId net_id = 0;
    PlayerId target = no_player;
    PlayerId disguise = no_player;
    MonsterAction action = MonsterAction::hunting;
    int action_ticks = 0;
    int patience = 0;        // ticks until the boss turns to someone else
    int revealed_ticks = 0;  // the mimic's disguise is broken this long
    int pain = 0;            // recent damage; enough of it stuns
    float yaw = 0.0f;
    float stride = 0.0f;  // metres since it last left a trace
    bool on_ceiling = false;
    bool climbing = false;
    math::Vec3 velocity;  // while leaping or charging
};

struct Projectile {
    std::uint32_t id = 0;
    PlayerId owner = no_player;
    int ticks_left = 0;
};

}  // namespace sim
