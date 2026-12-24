#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "sim/arena.hpp"
#include "sim/collision.hpp"
#include "sim/components.hpp"
#include "sim/tick.hpp"
#include "sim/world.hpp"

using math::Vec3;

namespace sim {
// Lets tests set up a situation directly instead of walking players into it.
struct WorldTestAccess {
    static void place(World& world, PlayerId id, Vec3 position) {
        world.registry_.get<Position>(world.entity_of(id)).value = position;
        world.registry_.get<Velocity>(world.entity_of(id)).value = {};
    }
    static void set_kills(World& world, PlayerId id, int kills) {
        world.registry_.get<Player>(world.entity_of(id)).kills = kills;
    }
};
}  // namespace sim

namespace {

constexpr float ground = sim::player_half.y;

sim::PlayerState state(const sim::World& world, sim::PlayerId id) {
    const auto snapshot = world.snapshot();
    const auto found = std::find_if(snapshot.players.begin(), snapshot.players.end(),
                                    [&](const auto& p) { return p.id == id; });
    REQUIRE(found != snapshot.players.end());
    return *found;
}

void run(sim::World& world, int ticks) {
    for (int i = 0; i < ticks; ++i) world.step();
}

// Two players facing each other across clear floor, player 1 looking at player 2.
struct Duel {
    sim::World world;
    sim::PlayerId a = *world.add_player();
    sim::PlayerId b = *world.add_player();
    Duel() {
        world.step();  // starts the match
        line_up();
    }
    void line_up() {
        sim::WorldTestAccess::place(world, a, {-16.0f, ground, 17.0f});
        sim::WorldTestAccess::place(world, b, {-16.0f, ground, 9.0f});
    }
    void eliminate_b() {
        world.set_input(a, {.buttons = sim::button_fire});
        for (int i = 0; i < 200 && state(world, b).health > 0; ++i) world.step();
        world.set_input(a, {});
        REQUIRE(state(world, b).health == 0);
    }
};

}  // namespace

TEST_CASE("tick duration is the inverse of the rate, and bad rates are rejected") {
    CHECK(sim::tick_duration_seconds(50) == doctest::Approx(0.02f));
    CHECK_THROWS_AS(sim::tick_duration_seconds(0), std::invalid_argument);
    CHECK_THROWS_AS(sim::tick_duration_seconds(-5), std::invalid_argument);
}

TEST_CASE("box overlap excludes touching faces") {
    const sim::Aabb box{{0, 0, 0}, {1, 1, 1}};
    CHECK(sim::overlaps(box, {{1.9f, 0, 0}, {1, 1, 1}}));
    CHECK_FALSE(sim::overlaps(box, {{2, 0, 0}, {1, 1, 1}}));
    CHECK_FALSE(sim::overlaps(box, {{0, 5, 0}, {1, 1, 1}}));
}

TEST_CASE("segments hit boxes in their path only") {
    const sim::Aabb box{{5, 0, 0}, {1, 1, 1}};
    CHECK(sim::segment_hit({0, 0, 0}, {10, 0, 0}, box).value() == doctest::Approx(0.4f));
    CHECK_FALSE(sim::segment_hit({0, 0, 0}, {3, 0, 0}, box));   // stops short
    CHECK_FALSE(sim::segment_hit({0, 0, 0}, {-10, 0, 0}, box)); // wrong way
    CHECK_FALSE(sim::segment_hit({0, 2, 0}, {10, 0, 0}, box));  // passes above
}

TEST_CASE("every spawn point is clear of the arena") {
    for (const Vec3 spawn : sim::spawn_points()) {
        for (const auto& box : sim::arena_boxes()) {
            CHECK_FALSE(sim::overlaps({spawn + Vec3{0, ground + 0.001f, 0}, sim::player_half},
                                      box.box));
        }
    }
}

TEST_CASE("players stand on the floor and move at the speed limit, diagonals included") {
    sim::World world;
    const auto id = *world.add_player();
    sim::WorldTestAccess::place(world, id, {-16, ground + 0.01f, 17});
    run(world, 30);
    CHECK(state(world, id).position.y == doctest::Approx(ground).epsilon(0.01));

    world.set_input(id, {.buttons = sim::button_forward | sim::button_right});
    run(world, 30);
    const Vec3 before = state(world, id).position;
    run(world, 30);
    CHECK(math::length(state(world, id).position - before) ==
          doctest::Approx(3.5f).epsilon(0.01));
}

TEST_CASE("walls stop players, who slide along them") {
    sim::World world;
    const auto id = *world.add_player();
    sim::WorldTestAccess::place(world, id, {-19, ground, 17});
    world.set_input(id, {.buttons = sim::button_forward | sim::button_left});
    run(world, 60);
    const Vec3 position = state(world, id).position;
    CHECK(position.x == doctest::Approx(-20.0f + sim::player_half.x).epsilon(0.001));
    CHECK(position.z < 14.0f);
}

TEST_CASE("a jump clears a crate but not a platform") {
    sim::World world;
    const auto id = *world.add_player();
    sim::WorldTestAccess::place(world, id, {-16, ground, 17});
    run(world, 5);
    world.set_input(id, {.buttons = sim::button_jump});
    world.step();
    world.set_input(id, {});
    float peak = 0.0f;
    for (int i = 0; i < 60; ++i) {
        world.step();
        peak = std::max(peak, state(world, id).position.y - ground);
    }
    CHECK(peak > 1.3f);
    CHECK(peak < 2.0f);
    CHECK(state(world, id).position.y == doctest::Approx(ground).epsilon(0.01));
}

TEST_CASE("nobody escapes the arena, whatever they press") {
    sim::World world;
    for (int i = 0; i < sim::max_players; ++i) world.add_player();
    unsigned seed = 12345;
    const auto random = [&seed] { return (seed = seed * 1664525u + 1013904223u) >> 16; };
    for (int tick = 0; tick < 6000; ++tick) {
        for (sim::PlayerId id = 1; id <= sim::max_players; ++id) {
            if (random() % 20 == 0) {
                world.set_input(id, {static_cast<std::uint8_t>(random() % 64),
                                     static_cast<float>(random() % 628) / 100.0f, 0.0f});
            }
        }
        world.step();
        for (const auto& player : world.snapshot().players) {
            REQUIRE(std::abs(player.position.x) <= 19.7f);
            REQUIRE(std::abs(player.position.z) <= 19.7f);
            REQUIRE(player.position.y >= ground - 0.01f);
        }
    }
}

TEST_CASE("four hits eliminate a player, score a kill and lead to a respawn") {
    Duel duel;
    duel.eliminate_b();
    CHECK(state(duel.world, duel.a).kills == 1);
    CHECK(state(duel.world, duel.b).deaths == 1);
    const auto events = duel.world.take_events();
    REQUIRE(events.size() == 4);
    CHECK_FALSE(events[2].eliminated);
    CHECK(events[3].eliminated);
    CHECK(events[3].attacker == duel.a);
    CHECK(events[3].victim == duel.b);

    run(duel.world, 4 * sim::ticks_per_second);
    CHECK(state(duel.world, duel.b).health == sim::max_health);
}

TEST_CASE("a wall protects the player behind it") {
    Duel duel;
    sim::WorldTestAccess::place(duel.world, duel.a, {0, ground, 14});
    sim::WorldTestAccess::place(duel.world, duel.b, {0, ground, 7});
    duel.world.set_input(duel.a, {.buttons = sim::button_fire});
    run(duel.world, 120);
    CHECK(state(duel.world, duel.b).health == sim::max_health);
}

TEST_CASE("sending input faster does not fire faster") {
    Duel duel;
    sim::WorldTestAccess::place(duel.world, duel.b, {16, ground, -17});
    for (int tick = 0; tick < 60; ++tick) {
        for (int i = 0; i < 20; ++i) {
            duel.world.set_input(duel.a, {.buttons = sim::button_fire, .pitch = 1.5f});
        }
        duel.world.step();
    }
    CHECK(duel.world.snapshot().projectiles.size() <= 4);
    CHECK(duel.world.snapshot().projectiles.size() >= 3);
}

TEST_CASE("a tap that was already released within the tick still fires") {
    Duel duel;
    duel.world.set_input(duel.a, {.buttons = sim::button_fire});
    duel.world.set_input(duel.a, {});
    duel.world.step();
    CHECK(duel.world.snapshot().projectiles.size() == 1);
    run(duel.world, 20);
    CHECK(duel.world.snapshot().projectiles.size() <= 1);
}

TEST_CASE("nonsense input is ignored or clamped") {
    Duel duel;
    duel.world.set_input(duel.a, {.yaw = std::numeric_limits<float>::quiet_NaN()});
    duel.world.set_input(duel.a, {.pitch = std::numeric_limits<float>::infinity()});
    duel.world.set_input(99, {.buttons = 255});
    CHECK(state(duel.world, duel.a).yaw == 0.0f);
    duel.world.set_input(duel.a, {.yaw = 1000.0f, .pitch = 50.0f});
    CHECK(std::abs(state(duel.world, duel.a).yaw) <= math::pi);
    CHECK(state(duel.world, duel.a).pitch < math::pi / 2);
}

TEST_CASE("the match waits for two players, ends at the kill limit and restarts") {
    sim::World world;
    const auto a = *world.add_player();
    world.step();
    CHECK(world.snapshot().phase == sim::Phase::waiting);
    const auto b = *world.add_player();
    world.step();
    CHECK(world.snapshot().phase == sim::Phase::playing);

    sim::WorldTestAccess::set_kills(world, a, sim::kills_to_win);
    world.step();
    CHECK(world.snapshot().phase == sim::Phase::finished);
    CHECK(world.snapshot().winner == a);
    CHECK(world.snapshot().phase_ticks > 0);

    run(world, 9 * sim::ticks_per_second);
    CHECK(world.snapshot().phase == sim::Phase::playing);
    CHECK(world.snapshot().winner == sim::no_player);
    CHECK(state(world, a).kills == 0);

    world.remove_player(b);
    world.step();
    CHECK(world.snapshot().phase == sim::Phase::waiting);
}

TEST_CASE("the game holds four players and reuses freed slots without old shots") {
    Duel duel;
    CHECK(duel.world.add_player());
    CHECK(duel.world.add_player());
    CHECK_FALSE(duel.world.add_player());

    duel.world.set_input(duel.a, {.buttons = sim::button_fire});
    duel.world.step();
    CHECK(duel.world.snapshot().projectiles.size() == 1);
    duel.world.remove_player(duel.a);
    CHECK(duel.world.snapshot().projectiles.empty());
    CHECK(duel.world.add_player() == duel.a);
}
