#pragma once

#include <cstdint>

#include "math/vec3.hpp"
#include "sim/world.hpp"

// Plain data. All behaviour lives in the systems in world.cpp.
namespace sim {

struct Position {
    math::Vec3 value;
};
struct Velocity {
    math::Vec3 value;
};
struct Collider {
    math::Vec3 half;
};
struct Solid {};  // tag: blocks movement and projectiles

struct Health {
    int current = max_health;
    int respawn_ticks = 0;
};

struct Player {
    PlayerId id = no_player;
    PlayerInput input;
    std::uint8_t pressed = 0;  // buttons seen since the last step
    bool on_ground = false;
    int fire_cooldown = 0;
    int kills = 0;
    int deaths = 0;
};

struct Projectile {
    std::uint32_t id = 0;
    PlayerId owner = no_player;
    int ticks_left = 0;
};

}  // namespace sim
