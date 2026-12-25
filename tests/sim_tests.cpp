#include <doctest.h>

#include <optional>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

#include "sim/components.hpp"
#include "sim/world.hpp"

namespace sim {

// Puts the world into the situation a test needs.
struct WorldTestAccess {
    static constexpr int never = 1'000'000;

    static math::Vec3 find_spawn(World& w) { return w.find_spawn(); }

    static void begin(World& w, int level, Phase phase = Phase::playing) {
        w.load_level(level);
        w.set_phase(phase);
        w.spawn_ticks_ = never;  // only the monsters a test asks for
        w.calm_ticks_ = never;
    }
    static void put(World& w, PlayerId id, math::Vec3 feet, float yaw = 0.0f) {
        w.registry_.get<Position>(w.entity_of(id)).value = feet + math::Vec3{0, player_half.y + 0.001f, 0};
        w.registry_.get<Velocity>(w.entity_of(id)).value = {};
        w.set_input(id, {0, yaw, 0});
    }
    static ecs::Entity monster(World& w, MonsterKind kind, math::Vec3 feet, PlayerId target) {
        const ecs::Entity entity = w.spawn(kind, feet);
        Monster& monster = w.registry_.get<Monster>(entity);
        w.hunt_player(monster, target);
        if (monster.kind == MonsterKind::crawler && w.level().ceiling > 0) monster.on_ceiling = true;
        return entity;
    }
    static Monster* find(World& w, ecs::Entity e) { return w.registry_.find<Monster>(e); }
    static void freeze(World& w, ecs::Entity e) {
        find(w, e)->action = MonsterAction::stunned;
        find(w, e)->action_ticks = never;
    }
    static math::Vec3& position(World& w, ecs::Entity e) { return w.registry_.get<Position>(e).value; }
    static Health& health(World& w, ecs::Entity e) { return w.registry_.get<Health>(e); }
    static ecs::Entity player(World& w, PlayerId id) { return w.entity_of(id); }
    static void hurt(World& w, PlayerId id, int damage) { w.hurt_player(w.entity_of(id), damage, {}); }
    static void flash(World& w, int ticks) { w.lightning_ticks_ = ticks; }
    static void finish_jobs(World& w) {
        for (auto& job : w.jobs_) job.done = true;
    }
    static void allow_spawns(World& w) { w.spawn_ticks_ = 0; }
    static int round(const World& w) { return w.round_; }
};

}  // namespace sim

using namespace sim;
using math::Vec3;
using Access = WorldTestAccess;

namespace {

constexpr float dt = 1.0f / ticks_per_second;

// A world with players 1 to `players`, already playing `level`.
World playing(int players, int level, Phase phase = Phase::playing) {
    World world(7);
    for (int i = 0; i < players; ++i) REQUIRE(world.add_player());
    Access::begin(world, level, phase);
    return world;
}
void run(World& world, float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * ticks_per_second); ++i) world.step();
}
// Steps until the condition holds. False if it never does.
bool run_until(World& world, float seconds, const std::function<bool()>& condition) {
    for (int i = 0; i < static_cast<int>(seconds * ticks_per_second); ++i) {
        if (condition()) return true;
        world.step();
    }
    return condition();
}
Vec3 position_of(const World& world, PlayerId id) {
    const Snapshot view = world.view_for(id);
    for (const CharacterState& c : view.characters) {
        if (c.id == view.self) return c.position;
    }
    FAIL("no such player");
    return {};
}
PlayerStatus status_of(const World& world, PlayerId id) {
    for (const PlayerStatus& s : world.view_for(id).team) {
        if (s.id == id) return s;
    }
    FAIL("no such player");
    return {};
}
int events_of(const Snapshot& view, EventKind kind) {
    return static_cast<int>(std::count_if(view.events.begin(), view.events.end(),
                                          [&](const Event& e) { return e.kind == kind; }));
}
float yaw_to(Vec3 from, Vec3 to) { return std::atan2(from.x - to.x, from.z - to.z); }

// Open places used by several tests.
const Vec3 sunny{-20, 0, -1};
const Vec3 hall{-10, 0, 0};

}  // namespace

TEST_CASE("Levels can be walked from end to end") {
    int index = 0;
    for (const Level& level : levels()) {
        CAPTURE(level.name);
        const NavGrid& grid = navigation(index).floor;
        NavGrid::Field field;
        grid.flood(level.player_spawns.front(), 50.0f, field);
        std::vector<Vec3> places = level.job_spots;
        places.insert(places.end(), level.player_spawns.begin(), level.player_spawns.end());
        places.insert(places.end(), level.monster_spawns.begin(), level.monster_spawns.end());
        places.push_back(level.exit);
        if (level.job == JobKind::carry) places.push_back(level.delivery);
        REQUIRE(level.player_spawns.size() == max_players);
        for (const Vec3 place : places) {
            CAPTURE(place.x);
            CAPTURE(place.z);
            CHECK(grid.can_stand(place));
            CHECK(grid.distance(field, place) < 120.0f);
        }
        ++index;
    }
}

TEST_CASE("Path finding goes round obstacles, or over them if climbing is cheap") {
    const NavGrid& grid = navigation(0).floor;
    // The two sides of the long container at x = -17, z = -15.
    const Vec3 north{-17, 0, -18}, south{-17, 0, -12};
    NavGrid::Field round, over;
    grid.flood(south, 50.0f, round);
    grid.flood(south, 1.0f, over);
    CHECK(grid.distance(round, north) > 14.0f);
    CHECK(grid.distance(over, north) < 12.0f);
    CHECK(grid.next_point(over, {-17, 0, -16.7f}).y > 2.0f);
    // Walked step by step, the long way round never leaves the ground.
    Vec3 at = north;
    for (int i = 0; i < 200 && math::length(at - south) > 0.7f; ++i) {
        at = grid.next_point(round, at);
        CHECK(at.y < 0.5f);
    }
    CHECK(math::length(at - south) < 0.8f);
}

TEST_CASE("Players walk at one speed in every direction and stop at walls") {
    World world = playing(2, 0);
    for (const int buttons : {button_forward + 0, button_forward | button_right}) {
        Access::put(world, 1, sunny);
        world.set_input(1, {static_cast<std::uint16_t>(buttons), -math::pi / 2, 0});
        run(world, 0.5f);
        const Vec3 before = position_of(world, 1);
        run(world, 0.5f);
        CHECK(math::length(position_of(world, 1) - before) == doctest::Approx(2.5f).epsilon(0.02));
    }
    // Into the fence at x = -28.
    Access::put(world, 1, {-26, 0, 0}, math::pi / 2);
    world.set_input(1, {button_forward, math::pi / 2, 0});
    run(world, 2.0f);
    CHECK(position_of(world, 1).x == doctest::Approx(-28 + player_half.x).epsilon(0.001));
}

TEST_CASE("Players who stand in each other move apart, gently and without entering walls") {
    World w(1, 0);
    const PlayerId a = *w.add_player();
    const PlayerId b = *w.add_player();
    Access::begin(w, 0);
    Access::put(w, a, {-25, 0, 0});
    Access::put(w, b, {-24.9f, 0, 0});
    const auto gap = [&] { return math::length(Access::position(w, Access::player(w, a)) - Access::position(w, Access::player(w, b))); };
    const float before = gap();
    w.step();
    CHECK(gap() > before);
    CHECK(gap() < before + 0.2f);
    for (int i = 0; i < 60; ++i) w.step();
    CHECK(gap() > 0.6f);
    CHECK(gap() < 1.0f);
}

TEST_CASE("Low edges are stepped onto, higher ones need a jump, containers are out of reach") {
    World world = playing(2, 1);
    // The open train carriage: its floor is 0.36 m up, behind the gap at x = -7.
    Access::put(world, 1, {-7.1f, 0, -8});
    world.set_input(1, {button_forward, 0, 0});
    run(world, 1.0f);
    CHECK(position_of(world, 1).z < -10.0f);
    CHECK(position_of(world, 1).y == doctest::Approx(0.36f + player_half.y).epsilon(0.01));

    Access::begin(world, 0);
    const Vec3 before_barrier{4.5f, 0, -2};  // 0.95 m high
    Access::put(world, 1, before_barrier);
    world.set_input(1, {button_forward, -math::pi / 2, 0});
    run(world, 1.0f);
    CHECK(position_of(world, 1).x < 6.0f);
    world.set_input(1, {button_forward | button_jump, -math::pi / 2, 0});
    run(world, 1.5f);
    CHECK(position_of(world, 1).x > 6.5f);

    Access::put(world, 1, {-17, 0, -11});
    world.set_input(1, {button_forward | button_jump, 0, 0});
    run(world, 3.0f);
    CHECK(position_of(world, 1).z > -13.7f);
}

TEST_CASE("The rifle fires at a fixed rate, runs dry and has to be reloaded") {
    World world = playing(2, 0);
    Access::put(world, 1, sunny);
    world.set_input(1, {button_fire, 0, 0.5f});
    int shots = 0;
    for (int i = 0; i < magazine_size * fire_interval; ++i) {
        world.step();
        shots += events_of(world.view_for(2), EventKind::shot);
    }
    CHECK(shots == magazine_size);
    CHECK(world.view_for(1).ammo == 0);
    run(world, 0.2f);
    CHECK(world.view_for(1).reloading);
    world.set_input(1, {0, 0, 0});
    run(world, 2.0f);
    CHECK(world.view_for(1).ammo == magazine_size);
    CHECK_FALSE(world.view_for(1).reloading);
}

TEST_CASE("Shots hurt monsters, hurt friends a little, and stop at walls") {
    World world = playing(2, 0);
    Access::put(world, 1, sunny);
    Access::put(world, 2, {27, 0, 20});
    const ecs::Entity stalker =
        Access::monster(world, MonsterKind::stalker, sunny + Vec3{6, 0, 0}, 2);
    Access::freeze(world, stalker);
    const int full = Access::health(world, stalker).current;
    world.set_input(1, {button_fire, -math::pi / 2, 0});
    world.step();
    world.set_input(1, {0, -math::pi / 2, 0});
    run(world, 0.3f);
    CHECK(Access::health(world, stalker).current == full - 12);

    world.set_input(1, {button_fire, -math::pi / 2, 0});
    CHECK(run_until(world, 4.0f, [&] { return status_of(world, 1).kills == 1; }));
    world.set_input(1, {});
    CHECK(run_until(world, 3.0f, [&] { return Access::find(world, stalker) == nullptr; }));

    Access::put(world, 2, sunny + Vec3{5, 0, 0});
    world.set_input(1, {button_fire, -math::pi / 2, 0});
    world.step();
    CHECK(run_until(world, 0.3f, [&] { return status_of(world, 2).health < max_health; }));
    CHECK(status_of(world, 2).health >= max_health - 12);

    // On the other side of a container.
    Access::begin(world, 0);
    Access::put(world, 1, {-17, 0, -12});
    Access::put(world, 2, {-17, 0, -18});
    world.set_input(1, {button_fire, 0, 0});
    run(world, 1.0f);
    CHECK(status_of(world, 2).health == max_health);
}

TEST_CASE("Nobody receives the monster that hunts them, everybody else does") {
    World world = playing(3, 1);  // under ground: no shadows, no lightning
    Access::put(world, 1, hall);
    Access::put(world, 2, hall + Vec3{0, 0, 2});
    Access::put(world, 3, hall + Vec3{2, 0, 2});
    for (const MonsterKind kind :
         {MonsterKind::stalker, MonsterKind::crawler, MonsterKind::warden}) {
        CAPTURE(static_cast<int>(kind));
        const ecs::Entity hunter = Access::monster(world, kind, hall + Vec3{5.5f, 0, 1}, 1);
        for (int i = 0; i < 40; ++i) {
            world.step();
            const Snapshot victim = world.view_for(1);
            CHECK(victim.monsters.empty());
            CHECK(victim.characters.size() == 3);
            CHECK(victim.pulse > 0);
            for (const PlayerId other : {PlayerId{2}, PlayerId{3}}) {
                const Snapshot view = world.view_for(other);
                REQUIRE(view.monsters.size() == 1);
                CHECK(view.monsters[0].target == 1);
                CHECK_FALSE(view.monsters[0].shadow_only);
                CHECK(view.pulse == 0);
            }
        }
        // Dead, it can be seen by its victim at last.
        Access::health(world, hunter).current = 1;
        Access::position(world, hunter) = hall + Vec3{5, 1.5f, 2};
        Access::freeze(world, hunter);
        world.set_input(3, {button_fire, yaw_to(hall + Vec3{2, 0, 2}, hall + Vec3{5, 0, 2}), 0});
        CHECK(run_until(world, 0.5f, [&] { return world.view_for(1).monsters.size() == 1; }));
        world.set_input(3, {});
        run(world, 2.0f);
        Access::begin(world, 1);
        Access::put(world, 1, hall);
        Access::put(world, 2, hall + Vec3{0, 0, 2});
        Access::put(world, 3, hall + Vec3{2, 0, 2});
    }
}

TEST_CASE("Outside, a hunter in the sun is given away by its shadow, one in the shade is not") {
    World world = playing(2, 0);
    Access::put(world, 1, sunny);
    Access::put(world, 2, sunny + Vec3{0, 0, 2});
    const ecs::Entity stalker =
        Access::monster(world, MonsterKind::stalker, sunny + Vec3{6, 0, 0}, 1);
    world.step();
    Snapshot view = world.view_for(1);
    REQUIRE(view.monsters.size() == 1);
    CHECK(view.monsters[0].shadow_only);

    const Vec3 shade{-7, 0.9f, -7};  // east of a tall container
    REQUIRE_FALSE(in_sunlight(levels()[0], shade));
    Access::position(world, stalker) = shade;
    world.step();
    CHECK(world.view_for(1).monsters.empty());
    CHECK(world.view_for(2).monsters.size() == 1);
}

TEST_CASE("Lightning shows a hunter for a moment") {
    World world = playing(2, 2);
    Access::put(world, 1, {0, 0, 5});
    Access::put(world, 2, {2, 0, 5});
    Access::monster(world, MonsterKind::stalker, {0, 0, -8}, 1);
    world.step();
    CHECK(world.view_for(1).monsters.empty());
    Access::flash(world, 5);
    CHECK(world.view_for(1).monsters.size() == 1);
    run(world, 0.2f);
    CHECK(world.view_for(1).monsters.empty());
}

TEST_CASE("Lightning comes by itself, and only in the storm") {
    World storm(3, 2);
    World yard(3, 0);
    int flashes[2] = {};
    int index = 0;
    for (World* world : {&storm, &yard}) {
        world->add_player();
        world->add_player();
        for (int i = 0; i < 30 * ticks_per_second; ++i) {
            world->step();
            flashes[index] += events_of(world->view_for(1), EventKind::lightning);
        }
        ++index;
    }
    CHECK(flashes[0] >= 3);
    CHECK(flashes[1] == 0);
}

TEST_CASE("A mimic is a friend to its victim and a monster to everyone else") {
    World world = playing(3, 1);
    Access::put(world, 1, hall);
    Access::put(world, 2, hall + Vec3{0, 0, 2});
    Access::put(world, 3, {15, 0, -6});
    const ecs::Entity mimic = Access::monster(world, MonsterKind::mimic, hall + Vec3{5, 0, 0}, 1);
    const NetId id = Access::find(world, mimic)->net_id;
    world.step();

    const Snapshot victim = world.view_for(1);
    CHECK(victim.monsters.empty());
    REQUIRE(victim.characters.size() == 4);
    const auto fake = std::find_if(victim.characters.begin(), victim.characters.end(),
                                   [&](const CharacterState& c) { return c.id == id; });
    REQUIRE(fake != victim.characters.end());
    CHECK(fake->look == 3);  // the teammate who is furthest away
    CHECK_FALSE(fake->down);
    CHECK(std::is_sorted(victim.characters.begin(), victim.characters.end(),
                         [](const CharacterState& a, const CharacterState& b) { return a.id < b.id; }));

    const Snapshot friends = world.view_for(2);
    CHECK(friends.characters.size() == 3);
    REQUIRE(friends.monsters.size() == 1);
    CHECK(friends.monsters[0].kind == MonsterKind::mimic);

    SUBCASE("shooting it breaks the disguise") {
        world.set_input(1, {button_fire, -math::pi / 2, 0});
        world.step();
        world.set_input(1, {0, -math::pi / 2, 0});
        CHECK(run_until(world, 0.5f, [&] { return world.view_for(1).monsters.size() == 1; }));
        CHECK(world.view_for(1).characters.size() == 3);
        CHECK(run_until(world, 4.0f, [&] { return world.view_for(1).monsters.empty(); }));
    }
    SUBCASE("it strikes when it gets close") {
        CHECK(run_until(world, 6.0f, [&] { return status_of(world, 1).health < max_health; }));
    }
}

TEST_CASE("Players who are down see everything and can still warn") {
    World world = playing(2, 1);
    Access::put(world, 1, hall);
    Access::put(world, 2, hall + Vec3{0, 0, 5});
    Access::monster(world, MonsterKind::stalker, hall + Vec3{5, 0, 0}, 1);
    world.step();
    REQUIRE(world.view_for(1).monsters.empty());
    Access::hurt(world, 1, 100);
    world.step();
    CHECK(status_of(world, 1).down);
    CHECK(world.view_for(1).monsters.size() == 1);
    CHECK(world.view_for(2).monsters.empty());  // it turned to the one left standing

    const Vec3 monster = world.view_for(1).monsters[0].position;
    const Vec3 eye = position_of(world, 1) + Vec3{0, eye_height, 0};
    const Vec3 to = math::normalize(monster - eye);
    world.set_input(1, {button_warn, yaw_to(eye, monster), std::asin(to.y)});
    world.step();
    CHECK(events_of(world.view_for(2), EventKind::warning) == 1);
}

TEST_CASE("A warning reaches only the player in danger, and needs a clear view") {
    World world = playing(3, 1);
    Access::put(world, 1, hall);
    Access::put(world, 2, hall + Vec3{0, 0, 2});
    Access::put(world, 3, hall + Vec3{-2, 0, 2});
    const ecs::Entity stalker = Access::monster(world, MonsterKind::stalker, hall + Vec3{6, 0, 0}, 1);
    const auto warn = [&](PlayerId who) {
        const float yaw = yaw_to(position_of(world, who), Access::position(world, stalker));
        world.set_input(who, {0, yaw, 0});
        run(world, 1.0f);  // let the button and the pause between warnings recover
        world.set_input(who, {button_warn, yaw_to(position_of(world, who), Access::position(world, stalker)), 0});
        world.step();
    };
    Access::freeze(world, stalker);

    warn(2);
    CHECK(events_of(world.view_for(2), EventKind::warning) == 0);
    CHECK(events_of(world.view_for(3), EventKind::warning) == 0);
    REQUIRE(events_of(world.view_for(1), EventKind::warning) == 1);
    const Snapshot warned = world.view_for(1);
    const auto warning = std::find_if(warned.events.begin(), warned.events.end(),
                                      [](const Event& e) { return e.kind == EventKind::warning; });
    CHECK(warning->who == 2);
    CHECK(math::length(warning->position - Access::position(world, stalker)) < 0.01f);
    CHECK(status_of(world, 2).warnings == 1);

    warn(1);  // cannot see it, so cannot point at it
    CHECK(status_of(world, 1).warnings == 0);

    Access::position(world, stalker) = {-16, 0.9f, 10};  // in the pump room
    warn(2);
    CHECK(status_of(world, 2).warnings == 1);
}

TEST_CASE("Without a monster to warn of, the same button marks a place for everybody") {
    World world = playing(3, 1);
    Access::put(world, 1, hall);
    Access::put(world, 2, hall + Vec3{0, 0, 2});
    Access::put(world, 3, hall + Vec3{-2, 0, 2});
    const auto press = [&](float yaw, float pitch) {
        world.set_input(1, {0, yaw, pitch});
        world.step();
        world.set_input(1, {button_warn, yaw, pitch});
        world.step();
    };
    const auto ping_seen_by = [&](PlayerId who) -> std::optional<Vec3> {
        for (const Event& e : world.view_for(who).events) {
            if (e.kind == EventKind::ping && e.who == 1) return e.position;
        }
        return std::nullopt;
    };
    press(0.0f, -0.6f);
    const auto marked = ping_seen_by(1);
    REQUIRE(marked);
    CHECK(marked->y == doctest::Approx(0.0f).epsilon(0.01));  // the floor in front
    CHECK(ping_seen_by(2));
    CHECK(ping_seen_by(3));
    CHECK(status_of(world, 1).warnings == 0);

    press(0.0f, -0.6f);
    CHECK(!ping_seen_by(2));  // not that often
    run(world, 1.6f);

    // Your own hunter in the line of sight changes nothing, so it cannot be found this way.
    const ecs::Entity stalker = Access::monster(world, MonsterKind::stalker, hall + Vec3{0, 0, -1.5f}, 1);
    Access::freeze(world, stalker);
    press(0.0f, -0.6f);
    const auto again = ping_seen_by(2);
    REQUIRE(again);
    CHECK(math::length(*again - *marked) < 0.05f);
    CHECK(events_of(world.view_for(2), EventKind::warning) == 0);
}

TEST_CASE("A stalker comes from behind, strikes and then turns to someone else") {
    World world = playing(2, 1);
    Access::put(world, 1, hall);  // looking towards -z
    Access::put(world, 2, {19, 0, -7});
    const ecs::Entity stalker = Access::monster(world, MonsterKind::stalker, hall + Vec3{0, 0, -5}, 1);
    REQUIRE(run_until(world, 12.0f, [&] {
        return Access::find(world, stalker)->action == MonsterAction::winding_up;
    }));
    CHECK(Access::position(world, stalker).z > position_of(world, 1).z - 0.6f);
    CHECK(run_until(world, 1.0f, [&] { return status_of(world, 1).health == max_health - 34; }));
    CHECK(Access::find(world, stalker)->target == 2);
    CHECK(world.view_for(1).monsters.size() == 1);
}

TEST_CASE("Stepping back in time avoids a blow") {
    World world = playing(2, 1);
    Access::put(world, 1, hall);
    Access::put(world, 2, {19, 0, -7});
    const ecs::Entity stalker = Access::monster(world, MonsterKind::stalker, hall + Vec3{0, 0, 4}, 1);
    REQUIRE(run_until(world, 12.0f, [&] {
        return Access::find(world, stalker)->action == MonsterAction::winding_up;
    }));
    world.set_input(1, {button_forward, 0, 0});
    run(world, 0.8f);
    CHECK(status_of(world, 1).health == max_health);
}

TEST_CASE("Enough hits in a row stop an attack") {
    World world = playing(2, 1);
    Access::put(world, 1, hall);
    Access::put(world, 2, hall + Vec3{5.5f, 0, 0});
    const ecs::Entity stalker = Access::monster(world, MonsterKind::stalker, hall + Vec3{1.2f, 0, 0}, 1);
    run(world, 0.1f);
    REQUIRE(Access::find(world, stalker)->action == MonsterAction::winding_up);
    world.set_input(2, {button_fire, math::pi / 2, 0});
    CHECK(run_until(world, 0.6f, [&] {
        return Access::find(world, stalker)->action == MonsterAction::stunned;
    }));
    CHECK(status_of(world, 1).health == max_health);
}

// Lets a player shoot at a stalker that hunts `prey` until it is dead.
void kill_stalker(World& world, PlayerId killer, PlayerId prey) {
    const Vec3 feet = position_of(world, killer) + Vec3{4, -0.9f, 0};
    const ecs::Entity stalker = Access::monster(world, MonsterKind::stalker, feet, prey);
    Access::freeze(world, stalker);
    Access::health(world, stalker).current = 5;
    world.set_input(killer, {button_fire, -math::pi / 2, 0});
    REQUIRE(run_until(world, 2.0f, [&] { return Access::find(world, stalker)->action == MonsterAction::dying; }));
    world.set_input(killer, {0, -math::pi / 2, 0});
}

TEST_CASE("Whoever kills their own hunter gets a kill-cam, and nobody else does") {
    World world = playing(2, 1);
    Access::put(world, 1, hall);
    Access::put(world, 2, {19, 0, -7});
    kill_stalker(world, 1, 1);
    const Snapshot view = world.view_for(1);
    REQUIRE(events_of(view, EventKind::kill_cam) == 1);
    CHECK(events_of(world.view_for(2), EventKind::kill_cam) == 0);
    // There is something to look at: now they see it plainly.
    REQUIRE(view.monsters.size() == 1);
    CHECK(view.monsters[0].action == MonsterAction::dying);
    CHECK_FALSE(view.monsters[0].shadow_only);
    const auto event = std::find_if(view.events.begin(), view.events.end(), [](const Event& e) { return e.kind == EventKind::kill_cam; });
    CHECK(math::length(event->position - view.monsters[0].position) < 0.01f);

    // Not every time, or it would only be in the way.
    kill_stalker(world, 1, 1);
    CHECK(events_of(world.view_for(1), EventKind::kill_cam) == 0);
    run(world, 21.0f);
    kill_stalker(world, 1, 1);
    CHECK(events_of(world.view_for(1), EventKind::kill_cam) == 1);
}

TEST_CASE("Killing a teammate's hunter is no reason for a kill-cam") {
    World world = playing(2, 1);
    Access::put(world, 1, hall);
    Access::put(world, 2, {19, 0, -7});
    kill_stalker(world, 1, 2);
    CHECK(events_of(world.view_for(1), EventKind::kill_cam) == 0);
    CHECK(events_of(world.view_for(2), EventKind::kill_cam) == 0);
    Access::hurt(world, 1, 10);
    CHECK(status_of(world, 1).health == max_health - 10);
}

TEST_CASE("Nothing hurts a player during their kill-cam, but soon after it does again") {
    World world = playing(2, 1);
    Access::put(world, 1, hall);
    Access::put(world, 2, {19, 0, -7});
    kill_stalker(world, 1, 1);
    Access::hurt(world, 1, 40);
    Access::hurt(world, 2, 40);  // the game goes on for the others
    CHECK(status_of(world, 1).health == max_health);
    CHECK(status_of(world, 2).health == max_health - 40);
    run(world, kill_cam_seconds);
    Access::hurt(world, 1, 40);
    CHECK(status_of(world, 1).health == max_health);
    run(world, 1.0f);
    Access::hurt(world, 1, 40);
    CHECK(status_of(world, 1).health == max_health - 40);
}

TEST_CASE("Crawlers cross the ceiling, drop on their prey and climb over containers") {
    World world = playing(2, 1);
    Access::put(world, 1, hall);
    Access::put(world, 2, {19, 0, -7});
    const ecs::Entity crawler = Access::monster(world, MonsterKind::crawler, hall + Vec3{12, 0, 1}, 1);
    Access::position(world, crawler).y = levels()[1].ceiling - 0.35f;
    int drips = 0;
    CHECK(run_until(world, 8.0f, [&] {
        drips += events_of(world.view_for(1), EventKind::drip);
        return Access::find(world, crawler)->action == MonsterAction::leaping;
    }));
    CHECK(drips > 0);
    CHECK(run_until(world, 1.5f, [&] { return status_of(world, 1).health == max_health - 28; }));

    Access::begin(world, 0);
    Access::put(world, 1, {-17, 0, -10});
    Access::put(world, 2, {27, 0, 20});
    const ecs::Entity climber = Access::monster(world, MonsterKind::crawler, {-17, 0, -19}, 1);
    CHECK(run_until(world, 6.0f, [&] { return Access::position(world, climber).y > 2.6f; }));
}

TEST_CASE("The boss turns to someone else in mid-fight, and is stunned when it hits a wall") {
    World world = playing(2, 2, Phase::boss);
    Access::put(world, 1, {-2, 0, 0});
    Access::put(world, 2, {2, 0, 0});
    Access::health(world, Access::player(world, 1)).current = 1000;  // to survive this
    const ecs::Entity boss = Access::monster(world, MonsterKind::warden, {0, 0, -20}, 1);
    CHECK(world.view_for(1).monsters.empty());
    CHECK(world.view_for(2).monsters.size() == 1);
    bool roared = false;
    CHECK(run_until(world, 14.0f, [&] {
        roared |= events_of(world.view_for(1), EventKind::roar) > 0;
        return Access::find(world, boss)->target == 2;
    }));
    CHECK(roared);

    Monster& monster = *Access::find(world, boss);
    Access::position(world, boss) = {-10, 1.45f, 0};
    monster.action = MonsterAction::charging;
    monster.action_ticks = 200;
    monster.velocity = {-11.5f, 0, 0};  // the turbine is at x = -17
    CHECK(run_until(world, 1.0f, [&] {
        return Access::find(world, boss)->action == MonsterAction::stunned;
    }));
}

TEST_CASE("The boss calls for help as it weakens, and its end wins the game") {
    const int last = static_cast<int>(levels().size()) - 1;
    REQUIRE(levels()[static_cast<std::size_t>(last)].boss);
    World world = playing(2, last, Phase::boss);
    Access::put(world, 1, {34, 0, -7});
    Access::put(world, 2, {32, 0, -7});
    const ecs::Entity boss = Access::monster(world, MonsterKind::warden, {34, 0, -1}, 1);
    Access::freeze(world, boss);
    const int full = Access::health(world, boss).maximum;
    Access::health(world, boss).current = full * 2 / 3 + 5;
    world.set_input(1, {button_fire, math::pi, 0});
    CHECK(run_until(world, 1.0f, [&] { return world.view_for(1).monsters.size() +
                                              world.view_for(2).monsters.size() > 1; }));
    Access::health(world, boss).current = 5;
    CHECK(run_until(world, 2.0f, [&] { return world.view_for(1).phase == Phase::won; }));
    CHECK(run_until(world, 16.0f, [&] { return world.view_for(1).phase == Phase::briefing; }));
    CHECK(world.view_for(1).level == 0);
    CHECK(Access::round(world) == 1);
}

TEST_CASE("A boss before the last level opens the way to the next one") {
    World world = playing(2, 2, Phase::boss);
    REQUIRE(levels()[2].boss);
    const ecs::Entity boss = Access::monster(world, MonsterKind::warden, {0, 0, 19}, 1);
    Access::put(world, 1, {0, 0, 13});
    Access::put(world, 2, {-2, 0, 13});
    Access::freeze(world, boss);
    Access::health(world, boss).current = 5;
    world.set_input(1, {button_fire, math::pi, 0});
    CHECK(run_until(world, 2.0f, [&] { return world.view_for(1).phase == Phase::cleared; }));
    CHECK(run_until(world, 8.0f, [&] { return world.view_for(1).phase == Phase::briefing; }));
    CHECK(world.view_for(1).level == 3);
    CHECK(Access::round(world) == 0);
}

TEST_CASE("On a huge map monsters still arrive from nearby") {
    World world = playing(2, 3);
    Access::put(world, 1, {-46, 0, 0});
    Access::put(world, 2, {-46, 0, 2});
    int arrived = 0;
    for (int i = 0; i < 40; ++i) {
        const Vec3 spot = Access::find_spawn(world);
        const float d = std::min(math::length(spot - Vec3{-46, 0, 0}), math::length(spot - Vec3{-46, 0, 2}));
        arrived += d < 33.0f && d > 10.0f;
    }
    CHECK(arrived == 40);
}

TEST_CASE("A teammate can help a fallen player up") {
    World world = playing(2, 0);
    Access::put(world, 1, sunny);
    Access::put(world, 2, sunny + Vec3{10, 0, 0});
    Access::hurt(world, 1, 100);
    world.set_input(1, {button_forward | button_fire, 0, 0});
    const Vec3 fell = position_of(world, 1);
    run(world, 3.0f);
    CHECK(status_of(world, 1).down);
    CHECK(math::length(position_of(world, 1) - fell) < 0.05f);  // cannot walk
    CHECK(world.view_for(1).ammo == magazine_size);              // or shoot
    world.set_input(1, {});
    Access::put(world, 2, sunny + Vec3{1, 0, 0});
    run(world, 2.7f);
    CHECK_FALSE(status_of(world, 1).down);
    CHECK(status_of(world, 1).health == 50);
    CHECK(status_of(world, 2).revives == 1);
    run(world, 16.0f);
    CHECK(status_of(world, 1).health == max_health);  // heals when left alone
}

TEST_CASE("When everybody is down the level starts again") {
    World world = playing(2, 1);
    Access::hurt(world, 1, 100);
    world.step();
    CHECK(world.view_for(1).phase == Phase::playing);
    Access::hurt(world, 2, 100);
    world.step();
    CHECK(world.view_for(1).phase == Phase::failed);
    CHECK(run_until(world, 8.0f, [&] { return world.view_for(1).phase == Phase::briefing; }));
    CHECK(world.view_for(1).level == 1);
    CHECK_FALSE(status_of(world, 1).down);
    CHECK(status_of(world, 1).health == max_health);
}

TEST_CASE("Fuel cans are carried by hand, one at a time, with no hand left to shoot") {
    World world = playing(2, 0);
    const Level& level = levels()[0];
    Access::put(world, 1, level.job_spots[0]);
    Access::put(world, 2, sunny);
    world.step();
    Snapshot view = world.view_for(2);
    CHECK(view.jobs[0].carrier == 1);
    world.set_input(1, {button_fire, 0, 0});
    run(world, 0.5f);
    CHECK(world.view_for(1).ammo == magazine_size);

    world.set_input(1, {button_reload, 0, 0});
    world.step();
    CHECK(world.view_for(1).jobs[0].carrier == no_player);
    run(world, 1.2f);
    CHECK(world.view_for(1).jobs[0].carrier == 1);  // still standing over it

    Access::put(world, 1, level.job_spots[1]);
    run(world, 0.1f);
    CHECK(world.view_for(1).jobs[1].carrier == no_player);
    Access::hurt(world, 1, 100);
    CHECK(world.view_for(1).jobs[0].carrier == no_player);
    CHECK(math::length(world.view_for(1).jobs[0].position - level.job_spots[1]) < 0.1f);

    Access::begin(world, 0);
    for (std::size_t i = 0; i < level.job_spots.size(); ++i) {
        Access::put(world, 1, level.job_spots[i]);
        world.step();
        Access::put(world, 1, level.delivery);
        world.step();
        CHECK(world.view_for(1).jobs[i].progress == 255);
    }
    CHECK(world.view_for(1).phase == Phase::leaving);
}

TEST_CASE("Pumps start while somebody stands at them") {
    World world = playing(2, 1);
    Access::put(world, 1, levels()[1].job_spots[0] + Vec3{0, 0, -1});
    run(world, 12.0f);
    const int half = world.view_for(1).jobs[0].progress;
    CHECK(half > 115);
    CHECK(half < 140);
    Access::put(world, 1, hall);
    run(world, 2.0f);
    CHECK(world.view_for(1).jobs[0].progress < half);
    // Two are faster than one.
    Access::put(world, 1, levels()[1].job_spots[0]);
    Access::put(world, 2, levels()[1].job_spots[0] + Vec3{0.8f, 0, 0});
    CHECK(run_until(world, 9.0f, [&] { return world.view_for(1).jobs[0].progress == 255; }));
}

TEST_CASE("Breakers need two people at the same moment, one pair after the other") {
    World world = playing(2, 2);
    const std::vector<Vec3>& spots = levels()[2].job_spots;
    CHECK(world.view_for(1).jobs[0].active);
    CHECK(world.view_for(1).jobs[1].active);
    CHECK_FALSE(world.view_for(1).jobs[2].active);
    Access::put(world, 1, spots[0]);
    run(world, 2.0f);
    CHECK(world.view_for(1).jobs[0].progress == 0);
    Access::put(world, 2, spots[1]);
    run(world, 14.2f);
    CHECK(world.view_for(1).jobs[0].progress == 255);
    CHECK(world.view_for(1).jobs[1].progress == 255);
    CHECK(world.view_for(1).jobs[2].active);
    Access::put(world, 1, spots[2]);
    Access::put(world, 2, spots[3]);
    run(world, 14.2f);
    CHECK(world.view_for(1).phase == Phase::boss);
    int bosses = 0;
    for (const PlayerId viewer : {PlayerId{1}, PlayerId{2}}) {
        for (const MonsterState& m : world.view_for(viewer).monsters) {
            bosses += m.kind == MonsterKind::warden;
        }
    }
    CHECK(bosses == 1);  // one of the two is hunted, and only the other sees it
}

TEST_CASE("The next level begins once everybody standing has reached the exit") {
    World world = playing(2, 0);
    Access::finish_jobs(world);
    world.step();
    REQUIRE(world.view_for(1).phase == Phase::leaving);
    Access::put(world, 1, levels()[0].exit);
    run(world, 0.5f);
    CHECK(world.view_for(1).phase == Phase::leaving);
    Access::put(world, 2, levels()[0].exit + Vec3{-1, 0, 1});
    world.step();
    CHECK(world.view_for(1).phase == Phase::cleared);
    CHECK(run_until(world, 8.0f, [&] { return world.view_for(1).phase == Phase::briefing; }));
    CHECK(world.view_for(1).level == 1);
}

TEST_CASE("The game waits for a second player, briefs them, and only then sends monsters") {
    World world(5);
    REQUIRE(world.add_player() == PlayerId{1});
    run(world, 1.0f);
    CHECK(world.view_for(1).phase == Phase::waiting);
    REQUIRE(world.add_player() == PlayerId{2});
    world.step();
    CHECK(world.view_for(1).phase == Phase::briefing);
    run(world, 6.0f);
    CHECK(world.view_for(1).monsters.size() + world.view_for(2).monsters.size() == 0);
    CHECK(run_until(world, 12.0f, [&] {
        return world.view_for(1).monsters.size() + world.view_for(2).monsters.size() > 0;
    }));
    world.remove_player(2);
    world.step();
    CHECK(world.view_for(1).phase == Phase::waiting);
    CHECK(world.view_for(1).monsters.empty());
}

TEST_CASE("At most four players, and a freed place can be taken again") {
    World world;
    for (int i = 1; i <= max_players; ++i) CHECK(world.add_player() == static_cast<PlayerId>(i));
    CHECK_FALSE(world.add_player());
    world.remove_player(3);
    CHECK(world.player_count() == 3);
    CHECK(world.add_player() == PlayerId{3});
    world.remove_player(9);  // unknown players are ignored
    CHECK(world.player_count() == 4);
}

TEST_CASE("Nonsense input is ignored") {
    World world = playing(2, 0);
    Access::put(world, 1, sunny);
    const Vec3 before = position_of(world, 1);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    world.set_input(1, {button_forward, nan, 0});
    world.set_input(1, {button_forward, 0, infinity});
    world.set_input(0, {button_forward, 0, 0});
    world.set_input(77, {button_forward, 0, 0});
    run(world, 0.5f);
    CHECK(math::length(position_of(world, 1) - before) < 0.05f);
    world.set_input(1, {0, 1e6f, 50.0f});
    const Snapshot view = world.view_for(1);
    for (const CharacterState& c : view.characters) {
        CHECK(std::abs(c.yaw) <= math::pi + 0.001f);
        CHECK(std::abs(c.pitch) < math::pi / 2);
    }
}

TEST_CASE("A button tapped between two ticks still counts") {
    World world = playing(2, 0);
    Access::put(world, 1, sunny);
    world.step();
    world.set_input(1, {button_fire, 0, 0});
    world.set_input(1, {0, 0, 0});
    world.step();
    CHECK(world.view_for(1).ammo == magazine_size - 1);
    world.step();
    run(world, 0.5f);
    CHECK(world.view_for(1).ammo == magazine_size - 1);
}

TEST_CASE("The same seed and inputs always play out the same") {
    const auto play = [] {
        World world(99, 1);
        world.add_player();
        world.add_player();
        for (int i = 0; i < 40 * ticks_per_second; ++i) {
            const auto wave = static_cast<float>(i) * 0.02f;
            world.set_input(1, {static_cast<std::uint16_t>(button_forward | (i % 50 < 9 ? button_fire : 0)),
                                std::sin(wave) * 3.0f, 0});
            world.set_input(2, {button_forward, std::cos(wave) * 3.0f, 0});
            world.step();
        }
        return world.view_for(1);
    };
    const Snapshot a = play();
    const Snapshot b = play();
    REQUIRE(a.characters.size() == b.characters.size());
    REQUIRE(a.monsters.size() == b.monsters.size());
    CHECK(a.phase == b.phase);
    for (std::size_t i = 0; i < a.characters.size(); ++i) {
        CHECK(a.characters[i].position == b.characters[i].position);
    }
    for (std::size_t i = 0; i < a.monsters.size(); ++i) {
        CHECK(a.monsters[i].position == b.monsters[i].position);
    }
}

TEST_CASE("Monsters keep coming, but never appear next to a player or in plain view") {
    for (int level = 0; level < 3; ++level) {
        CAPTURE(level);
        World world = playing(4, level);
        Access::allow_spawns(world);
        std::vector<NetId> known;
        int arrivals = 0;
        for (int i = 0; i < 60 * ticks_per_second; ++i) {
            world.step();
            // Between them, all four players see everything.
            for (PlayerId id = 1; id <= 4; ++id) {
                for (const MonsterState& m : world.view_for(id).monsters) {
                    if (std::find(known.begin(), known.end(), m.id) != known.end()) continue;
                    known.push_back(m.id);
                    ++arrivals;
                    for (PlayerId p = 1; p <= 4; ++p) {
                        CHECK(math::length(position_of(world, p) - m.position) > 7.0f);
                    }
                }
            }
        }
        CHECK(arrivals >= 3);
    }
}
