#include "sim/level.hpp"

#include <algorithm>
#include <array>

namespace sim {
namespace {

using math::Vec3;

// Adds a box given the centre of its base and its full size.
void put(Level& level, Prop prop, float x, float z, float width, float height, float depth,
         float base = 0.0f) {
    level.boxes.push_back({{{x, base + height * 0.5f, z}, {width * 0.5f, height * 0.5f, depth * 0.5f}},
                           prop});
}

// Floor and four surrounding walls for the area from `low` to `high`.
void enclose(Level& level, float half_width, float half_depth, float wall_height,
             Prop west = Prop::wall) {
    level.low = {-half_width, 0.0f, -half_depth};
    level.high = {half_width, 0.0f, half_depth};
    const float width = half_width * 2 + 2;
    const float depth = half_depth * 2 + 2;
    put(level, Prop::ground, 0, 0, width, 1, depth, -1);
    put(level, Prop::wall, 0, -half_depth - 0.5f, width, wall_height, 1);
    put(level, Prop::wall, 0, half_depth + 0.5f, width, wall_height, 1);
    put(level, west, -half_width - 0.5f, 0, 1, wall_height, half_depth * 2);
    put(level, Prop::wall, half_width + 0.5f, 0, 1, wall_height, half_depth * 2);
}

// Real shipping container sizes, lying along x or z.
constexpr float container_width = 2.45f;
constexpr float container_height = 2.6f;
constexpr float short_container = 6.1f;
constexpr float long_container = 12.2f;

void container_x(Level& level, float x, float z, float length, float base = 0.0f) {
    put(level, Prop::container, x, z, length, container_height, container_width, base);
}
void container_z(Level& level, float x, float z, float length, float base = 0.0f) {
    put(level, Prop::container, x, z, container_width, container_height, length, base);
}
void crate(Level& level, float x, float z) { put(level, Prop::crate, x, z, 1.2f, 1.2f, 1.2f); }

Level container_yard() {
    Level level;
    level.name = "Container yard";
    level.goal = "Carry 5 fuel cans to the generator";
    level.tell = Tell::shadow;
    level.job = JobKind::carry;
    // The sun sets behind the players' backs, over an open fence. Whatever follows
    // them throws a long shadow past their feet.
    level.sun = math::normalize({-0.93f, 0.36f, 0.16f});
    enclose(level, 28, 22, 5, Prop::fence);

    // Lanes that always have two ways out, so nobody is ever safely cornered.
    container_x(level, -17, -15, long_container);
    container_x(level, -2, -15, long_container);
    container_x(level, -5, -15, short_container, container_height);
    container_x(level, 15, -16, long_container);
    container_z(level, -10, -5.5f, long_container);
    container_x(level, -1, -7.5f, short_container);
    container_z(level, 8, -8.5f, short_container);
    container_z(level, 8, -8.5f, short_container, container_height);
    container_x(level, 20, -8, short_container);
    container_x(level, -18, 6.5f, long_container);
    container_z(level, -5, 9, long_container);
    container_x(level, 4, 7, short_container);
    container_x(level, 4, 7, short_container, container_height);
    container_x(level, 14, 10.5f, long_container);
    container_x(level, -17, 15, long_container);
    container_x(level, 5, 17, long_container);
    container_z(level, 24, 11, short_container);
    container_x(level, 19, 17, short_container);
    for (const auto& [x, z] : {std::pair{-7.9f, -3.0f}, {-7.9f, -1.7f}, {2.8f, -7.2f}, {0.2f, 6.6f},
                               {21.2f, 9.8f}, {-24.7f, 8.5f}, {12.0f, -13.8f}, {-10.0f, 11.0f}}) {
        crate(level, x, z);
    }
    for (const auto& [x, z] : {std::pair{6.0f, -2.0f}, {6.0f, 2.2f}, {17.0f, -3.4f},
                               {17.0f, 3.4f}, {-17.0f, -4.0f}}) {
        put(level, Prop::barrier, x, z, 0.6f, 0.95f, 3.0f);
    }
    put(level, Prop::generator, 12, 0, 3.0f, 1.7f, 1.6f);

    level.player_spawns = {{-25, 0, -2.4f}, {-25, 0, -0.8f}, {-25, 0, 0.8f}, {-25, 0, 2.4f}};
    level.monster_spawns = {{-25, 0, -19},  {25, 0, -20},    {25, 0, 20},      {-25, 0, 19},
                            {-1, 0, -20},   {4, 0, 20.3f},   {25.5f, 0, -12},  {-25.5f, 0, 11},
                            {13, 0, -12},   {-12, 0, 19.5f}, {-1.5f, 0, 11.5f}, {-15, 0, -10}};
    level.job_spots = {{-22, 0, -19.5f}, {22, 0, -20}, {14, 0, 14}, {-22.5f, 0, 19.3f}, {-2, 0, -11.2f}};
    level.delivery = {12, 0, 1.9f};
    level.exit = {25.2f, 0, 0};
    return level;
}

// A wall along x with doorways, 2.2 m high, at the given places.
void wall_with_doors(Level& level, float from, float to, float z, std::initializer_list<float> doors) {
    constexpr float door_width = 1.7f;
    constexpr float door_height = 2.3f;
    float start = from;
    const auto piece = [&](float a, float b) {
        put(level, Prop::inner_wall, (a + b) / 2, z, b - a, level.ceiling, 0.4f);
    };
    for (const float door : doors) {
        piece(start, door - door_width / 2);
        put(level, Prop::inner_wall, door, z, door_width, level.ceiling - door_height, 0.4f,
            door_height);
        start = door + door_width / 2;
    }
    piece(start, to);
}

Level flooded_station() {
    Level level;
    level.name = "Flooded station";
    level.goal = "Start the 3 pumps";
    level.tell = Tell::ripples;
    level.job = JobKind::hold;
    level.danger = 1;
    level.ceiling = 4.6f;
    level.water = 0.22f;
    enclose(level, 24, 14, level.ceiling);
    put(level, Prop::ceiling, 0, 0, 50, 0.5f, 30, level.ceiling);

    // A train on the north side. The middle carriage stands open.
    constexpr float side = -9.4f;
    constexpr float train_middle = -10.95f;
    put(level, Prop::train, -17.0f, train_middle, 14.0f, 3.4f, 3.1f);
    put(level, Prop::train, 17.0f, train_middle, 14.0f, 3.4f, 3.1f);
    put(level, Prop::train_floor, 0, train_middle, 19.6f, 0.36f, 3.1f);
    put(level, Prop::train_roof, 0, train_middle, 19.6f, 0.6f, 3.1f, 2.8f);
    put(level, Prop::train_side, 0, -12.44f, 19.6f, 2.44f, 0.12f, 0.36f);
    for (const auto& [middle, length] : {std::pair{-8.9f, 1.8f}, {-4.5f, 3.4f}, {0.0f, 2.2f},
                                         {4.5f, 3.4f}, {8.9f, 1.8f}}) {
        put(level, Prop::train_side, middle, side - 0.06f, length, 2.44f, 0.12f, 0.36f);
    }
    put(level, Prop::wall, 0, -13.25f, 48, level.ceiling, 1.5f);

    for (int i = 0; i < 6; ++i) {
        const float x = -17.0f + 6.4f * static_cast<float>(i);
        put(level, Prop::column, x, -4.5f, 0.9f, level.ceiling, 0.9f);
        put(level, Prop::column, x, 3.5f, 0.9f, level.ceiling, 0.9f);
    }

    // Three rooms on the south side, joined so that each has two ways out.
    wall_with_doors(level, -24, 24, 7.6f, {-20.5f, -11.5f, 0.0f, 11.5f, 20.5f});
    for (const float x : {-8.0f, 8.0f}) {
        put(level, Prop::inner_wall, x, 8.8f, 0.4f, level.ceiling, 2.0f);
        put(level, Prop::inner_wall, x, 10.65f, 0.4f, level.ceiling - 2.3f, 1.7f, 2.3f);
        put(level, Prop::inner_wall, x, 12.75f, 0.4f, level.ceiling, 2.5f);
    }
    for (const float x : {-16.0f, 0.0f, 16.0f}) {
        put(level, Prop::plinth, x, 12.2f, 3.4f, 0.4f, 2.6f);
        put(level, Prop::pump, x, 12.9f, 2.0f, 1.3f, 1.1f, 0.4f);
    }

    put(level, Prop::kiosk, -1.6f, -0.5f, 3.2f, 2.5f, 2.2f);
    for (int i = 0; i < 5; ++i) {
        put(level, Prop::ticket_gate, 13.4f, -3.6f + 1.8f * static_cast<float>(i), 1.6f, 1.05f, 0.3f);
    }
    for (const auto& [x, z] : {std::pair{-13.8f, -4.5f}, {-7.4f, 3.5f}, {5.4f, -4.5f}, {-13.8f, 3.5f}}) {
        put(level, Prop::bench, x, z, 2.2f, 0.5f, 0.6f);
    }
    for (const float x : {-4.6f, -3.5f, 4.6f}) {
        put(level, Prop::vending_machine, x, 6.95f, 1.0f, 1.9f, 0.8f);
    }
    put(level, Prop::rubble, -21.8f, -7.0f, 3.6f, 1.6f, 3.4f);
    for (int i = 0; i < 8; ++i) {
        const auto step = static_cast<float>(i);
        put(level, Prop::stairs, 21.0f + step * 0.35f + (3.0f - step * 0.35f) / 2, 0,
            3.0f - step * 0.35f, 0.2f, 5.0f, step * 0.2f);
    }

    level.player_spawns = {{-21.5f, 0, -1.5f}, {-21.5f, 0, 0}, {-21.5f, 0, 1.5f}, {-20, 0, 0}};
    level.monster_spawns = {{21, 0, -7.5f},   {21, 0, 5.5f},   {-10.5f, 0, 9.6f}, {10.5f, 0, 9.6f},
                            {22, 0, 9.8f},    {-22, 0, 9.8f},  {-5.5f, 0, 12.5f}, {5.5f, 0, 12.5f},
                            {0, 0.36f, -11},  {8, 0, -7.2f},   {-10, 0, -7.2f},   {10, 0, 5.5f}};
    level.job_spots = {{-16, 0.4f, 11.6f}, {0, 0.4f, 11.6f}, {16, 0.4f, 11.6f}};
    level.exit = {19.4f, 0, 0};
    return level;
}

Level power_plant() {
    Level level;
    level.name = "Power plant";
    level.goal = "Hold both live breakers at the same time";
    level.tell = Tell::lightning;
    level.job = JobKind::hold_together;
    level.job_seconds = 14.0f;
    level.danger = 2;
    level.boss = true;
    enclose(level, 26, 26, 6);

    for (const float sx : {-1.0f, 1.0f}) {
        for (const float sz : {-1.0f, 1.0f}) {
            // A walled corner bay with a breaker in it and two ways in.
            put(level, Prop::breaker, sx * 23.5f, sz * 25.4f, 1.8f, 2.2f, 0.9f);
            put(level, Prop::inner_wall, sx * 17.6f, sz * 23.4f, 0.5f, 3.4f, 5.0f);
            put(level, Prop::inner_wall, sx * 23.2f, sz * 17.4f, 5.4f, 3.4f, 0.5f);
            // Transformers behind a fire wall.
            put(level, Prop::transformer, sx * 11.0f, sz * 18.0f, 4.6f, 3.2f, 3.0f);
            put(level, Prop::inner_wall, sx * 7.4f, sz * 18.0f, 0.5f, 4.4f, 5.6f);
            put(level, Prop::barrier, sx * 5.5f, sz * 8.2f, 3.0f, 0.95f, 0.6f);
            put(level, Prop::post, sx * 9.0f, sz * 9.6f, 0.5f, 6.0f, 0.5f);
        }
        put(level, Prop::turbine, sx * 17.0f, 0, 4.4f, 3.0f, 13.0f);
        put(level, Prop::crate, sx * 13.6f, 8.6f, 1.2f, 1.2f, 1.2f);
        put(level, Prop::crate, sx * 13.4f, -9.4f, 1.2f, 1.2f, 1.2f);
    }

    level.player_spawns = {{-2.4f, 0, 23}, {-0.8f, 0, 23}, {0.8f, 0, 23}, {2.4f, 0, 23}};
    level.monster_spawns = {{0, 0, -23},   {-14, 0, -23}, {14, 0, -23}, {-23.5f, 0, 0}, {23.5f, 0, 0},
                            {-23, 0, 11},  {23, 0, 11},   {-23, 0, -11}, {23, 0, -11},  {-14, 0, 23},
                            {14, 0, 23},   {0, 0, -15}};
    // Opposite corners in pairs: nobody can stand guard over both.
    level.job_spots = {{-23.5f, 0, -23.9f}, {23.5f, 0, 23.9f}, {23.5f, 0, -23.9f}, {-23.5f, 0, 23.9f}};
    level.exit = {0, 0, 0};
    return level;
}

// By far the largest: a runway in the desert, with a cargo plane on its belly that
// can be walked through.
Level desert_airfield() {
    Level level;
    level.name = "Desert airfield";
    level.goal = "Switch on the 5 radio beacons";
    level.tell = Tell::shadow;
    level.job = JobKind::hold;
    level.job_seconds = 12.0f;
    level.danger = 2;
    level.boss = true;
    level.sun = math::normalize({-0.55f, 0.62f, 0.35f});
    constexpr float half_x = 52;
    constexpr float half_z = 38;
    level.low = {-half_x, 0, -half_z};
    level.high = {half_x, 0, half_z};
    put(level, Prop::ground, 0, 0, half_x * 2 + 2, 1, half_z * 2 + 2, -1);
    put(level, Prop::fence, 0, -half_z - 0.5f, half_x * 2 + 2, 5, 1);
    put(level, Prop::fence, 0, half_z + 0.5f, half_x * 2 + 2, 5, 1);
    put(level, Prop::fence, -half_x - 0.5f, 0, 1, 5, half_z * 2);
    put(level, Prop::fence, half_x + 0.5f, 0, 1, 5, half_z * 2);

    // The plane, nose to the east. Its ramp and four doors are open.
    constexpr float plane_z = 2.0f;
    put(level, Prop::aircraft_floor, 2, plane_z, 28, 0.4f, 4.7f);
    for (const float side : {-1.0f, 1.0f}) {
        for (const auto& [from, to] : {std::pair{-12.0f, -7.0f}, {-5.0f, 7.0f}, {9.0f, 16.0f}}) {
            put(level, Prop::aircraft_side, (from + to) / 2, plane_z + side * 2.35f, to - from, 3.0f, 0.3f, 0.4f);
        }
        for (const float out : {8.0f, 14.0f}) {
            put(level, Prop::aircraft_engine, 6.6f, plane_z + side * out, 5.0f, 1.3f, 1.3f, 3.5f);
        }
    }
    put(level, Prop::aircraft_roof, 0, plane_z, 32, 1.3f, 4.7f, 3.4f);
    put(level, Prop::aircraft_nose, 18.6f, plane_z, 5.2f, 4.0f, 4.4f);
    put(level, Prop::aircraft_wing, 5.0f, plane_z, 4.4f, 0.5f, 38, 4.8f);

    // Two hangars, open to the runway, with doors at the back and the sides.
    for (const float x : {-26.0f, 18.0f}) {
        constexpr float tall = 7.0f;
        constexpr float back = -35.0f;
        constexpr float front = -19.0f;
        for (const float side : {-1.0f, 1.0f}) {
            put(level, Prop::hangar_wall, x + side * 9.5f, front, 5.0f, tall, 0.4f);
            put(level, Prop::hangar_wall, x + side * 6.75f, back, 10.5f, tall, 0.4f);
            put(level, Prop::hangar_wall, x + side * 11.8f, -31.6f, 0.4f, tall, 6.4f);
            put(level, Prop::hangar_wall, x + side * 11.8f, -22.6f, 0.4f, tall, 6.8f);
            put(level, Prop::hangar_wall, x + side * 11.8f, -27.2f, 0.4f, tall - 2.6f, 2.4f, 2.6f);
        }
        put(level, Prop::hangar_wall, x, back, 3.0f, tall - 2.6f, 0.4f, 2.6f);
        put(level, Prop::hangar_wall, x, front, 14.0f, 1.6f, 0.4f, tall - 1.6f);
        put(level, Prop::hangar_roof, x, -27, 24.4f, 0.4f, 16.8f, tall);
    }

    put(level, Prop::tower, 32, 27, 6, 13, 6);
    put(level, Prop::building, -3, 29, 18, 4.2f, 8);
    put(level, Prop::tank, -33, 26, 6, 5, 6);
    put(level, Prop::tank, -24.5f, 29, 6, 5, 6);
    put(level, Prop::truck, 29, 9.5f, 7.6f, 2.9f, 2.5f);
    put(level, Prop::truck, -27, -9, 7.6f, 2.9f, 2.5f);

    container_x(level, -36, 12, long_container);
    container_z(level, -42.5f, 21, short_container);
    container_x(level, -14, 17, short_container);
    container_x(level, -14, 17, short_container, container_height);
    container_x(level, 13, 20, long_container);
    container_z(level, 21.8f, 28.5f, short_container);
    container_z(level, 43, 17, long_container);
    container_x(level, 38, -13, long_container);
    container_z(level, 44, -24, short_container);
    container_x(level, 38, -33, short_container);
    container_z(level, -43, -20, long_container);
    container_x(level, -4, -14, short_container);
    container_z(level, -5, -28, long_container);
    container_z(level, -5, -28, short_container, container_height);

    for (const auto& [x, z] : {std::pair{-33.0f, -32.5f}, {-31.7f, -32.5f}, {-20.0f, -23.0f}, {12.0f, -23.0f}, {25.5f, -32.0f},
                               {25.5f, -30.7f}, {-7.6f, 17.0f}, {6.0f, 17.0f}, {38.6f, 9.0f}, {-1.2f, -17.0f},
                               {-39.0f, 24.0f}, {36.6f, -10.9f}, {-28.9f, 14.4f}, {48.5f, 27.0f}}) {
        crate(level, x, z);
    }
    for (const auto& [x, z] : {std::pair{-38.0f, 0.0f}, {-24.0f, 3.0f}, {28.0f, -4.0f}, {38.0f, 3.5f}, {-18.0f, -7.0f}}) {
        put(level, Prop::sandbags, x, z, 0.9f, 1.1f, 4.0f);
    }
    for (const auto& [x, z] : {std::pair{-32.0f, -14.5f}, {24.0f, -14.5f}, {4.0f, 12.6f}, {-20.0f, 11.0f}}) {
        put(level, Prop::sandbags, x, z, 4.0f, 1.1f, 0.9f);
    }
    for (const auto& [x, z] : {std::pair{-31.0f, 6.0f}, {-14.5f, -11.0f}, {12.0f, -9.5f}, {33.0f, 16.0f}, {47.0f, -6.0f}}) {
        put(level, Prop::barrier, x, z, 0.6f, 0.95f, 3.0f);
    }

    for (const auto& [x, y, z] : {std::array{-26.0f, 0.0f, -30.0f}, {18.0f, 0.0f, -30.0f}, {14.8f, 0.4f, 2.0f},
                                  {-46.0f, 0.0f, 33.0f}, {41.0f, 0.0f, 31.0f}}) {
        put(level, Prop::radio, x, z, 0.9f, 1.4f, 0.9f, y);
    }

    level.player_spawns = {{-48, 0, -2.4f}, {-48, 0, -0.8f}, {-48, 0, 0.8f}, {-48, 0, 2.4f}};
    level.monster_spawns = {{45, 0, -2},     {48, 0, 34},     {48, 0, -34},   {-48, 0, -34},   {-36, 0, 35},
                            {-26, 0, -36.5f}, {18, 0, -36.5f}, {-11, 0, -30},  {2, 0, -30},     {-20, 0, -32},
                            {12, 0, -32},    {32, 0, -29},    {-9, 0, 35},    {12, 0, 34},     {26, 0, 33},
                            {25, 0, 20},     {-18, 0, 24},    {-29, 0, 34},   {-46, 0, 13},    {-48, 0, -14},
                            {10, 0, 14},     {-8, 0, -9},     {22, 0, -9},    {48.5f, 0, 14},  {34, 0, -17},
                            {-36, 0, -16},   {0, 0, 22},      {37, 0, 21},     {-36, 0, 14.8f}, {-40.3f, 0, -22}};
    level.job_spots = {{-26, 0, -28.6f}, {18, 0, -28.6f}, {13.4f, 0.4f, 2}, {-46, 0, 31.6f}, {41, 0, 29.6f}};
    level.exit = {46, 0, 3};
    return level;
}

}  // namespace

std::span<const Level> levels() {
    static const std::array all{container_yard(), flooded_station(), power_plant(), desert_airfield()};
    return all;
}

bool clear_line(const Level& level, Vec3 from, Vec3 to) {
    return std::none_of(level.boxes.begin(), level.boxes.end(), [&](const LevelBox& box) {
        return segment_hit(from, to - from, box.box).has_value();
    });
}

bool in_sunlight(const Level& level, Vec3 point) {
    if (level.sun == Vec3{}) {
        return false;
    }
    return std::none_of(level.boxes.begin(), level.boxes.end(), [&](const LevelBox& box) {
        return box.prop != Prop::fence &&
               segment_hit(point, level.sun * 200.0f, box.box).has_value();
    });
}

}  // namespace sim
