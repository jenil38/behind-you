#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "math/vec3.hpp"
#include "sim/collision.hpp"

namespace sim {

// What a solid box stands for. The rules only use its shape; the client uses this
// to decide what to draw there.
enum class Prop : std::uint8_t {
    ground,
    wall,
    fence,  // stops everything except light
    inner_wall,
    ceiling,
    // Container yard
    container,
    crate,
    barrier,
    generator,
    // Subway station
    column,
    train,
    train_side,
    train_floor,
    train_roof,
    stairs,
    plinth,
    pump,
    kiosk,
    bench,
    ticket_gate,
    vending_machine,
    rubble,
    // Power plant
    transformer,
    turbine,
    breaker,
    post,
    // Desert airfield
    hangar_wall,
    hangar_roof,
    aircraft_floor,
    aircraft_side,
    aircraft_roof,
    aircraft_nose,
    aircraft_wing,
    aircraft_engine,
    tower,
    building,
    tank,
    truck,
    sandbags,
    radio,
};

struct LevelBox {
    Aabb box;
    Prop prop;
};

// The one thing that gives a monster away to the player it is hunting.
enum class Tell : std::uint8_t {
    shadow,     // its shadow still falls on the ground
    ripples,    // it disturbs the water
    lightning,  // every flash shows it for a moment
};

enum class JobKind : std::uint8_t {
    carry,          // bring things to one place; whoever carries cannot shoot
    hold,           // stand at a machine until it runs
    hold_together,  // man two machines at the same moment
};

struct Level {
    const char* name = "";
    const char* goal = "";
    Tell tell = Tell::shadow;
    JobKind job = JobKind::carry;
    float job_seconds = 24.0f;  // at one machine
    int danger = 0;             // how many monsters, how often, and of which kinds
    bool boss = false;          // the Warden comes when the work is done
    std::vector<LevelBox> boxes;
    // Corners of the walkable area. Only x and z matter.
    math::Vec3 low;
    math::Vec3 high;
    float ceiling = 0.0f;  // 0 under open sky
    float water = -1.0f;   // height of the surface; below 0 when dry
    math::Vec3 sun;        // direction towards the sun or moon; zero indoors
    // All of these are where feet or a base stand.
    std::vector<math::Vec3> player_spawns;
    std::vector<math::Vec3> monster_spawns;
    std::vector<math::Vec3> job_spots;
    math::Vec3 delivery;  // where carried things go
    math::Vec3 exit;
};

// Compiled into both programs, so a level never has to be sent.
std::span<const Level> levels();

// True if nothing solid is between the two points.
bool clear_line(const Level& level, math::Vec3 from, math::Vec3 to);
// Whether something at this point casts a shadow of its own.
bool in_sunlight(const Level& level, math::Vec3 point);

}  // namespace sim
