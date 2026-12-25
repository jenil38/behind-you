#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

#include "ecs/registry.hpp"
#include "math/vec3.hpp"
#include "sim/level.hpp"
#include "sim/navigation.hpp"

namespace sim {

inline constexpr int ticks_per_second = 60;
inline constexpr int max_players = 4;
inline constexpr int min_players = 2;
inline constexpr int max_health = 100;
inline constexpr int magazine_size = 30;
inline constexpr int fire_interval = 7;    // ticks between shots
inline constexpr int reload_time = 96;     // ticks
inline constexpr float eye_height = 0.7f;  // above the player's centre
inline constexpr math::Vec3 player_half{0.33f, 0.9f, 0.33f};
inline constexpr float job_reach = 2.0f;  // how close counts as being there
inline constexpr float exit_reach = 4.5f;
inline constexpr float kill_cam_seconds = 2.4f;  // how long a player may look at what was hunting them

using PlayerId = std::uint8_t;  // 1 to max_players
inline constexpr PlayerId no_player = 0;
// Names a moving thing in the snapshots. Random, so it says nothing about what it
// belongs to: a mimic must be impossible to tell from a friend.
using NetId = std::uint16_t;

enum Button : std::uint16_t {
    button_forward = 1 << 0,
    button_back = 1 << 1,
    button_left = 1 << 2,
    button_right = 1 << 3,
    button_jump = 1 << 4,
    button_fire = 1 << 5,
    button_warn = 1 << 6,
    button_reload = 1 << 7,  // or put down what you carry
    all_buttons = (1 << 8) - 1,
};

// What a player is trying to do. This is all a client ever gets to say.
struct PlayerInput {
    std::uint16_t buttons = 0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    std::uint32_t sequence = 0;  // counts a client's inputs, so it can tell which were heard
};

enum class Phase : std::uint8_t {
    waiting,   // for a second player
    briefing,  // the level is shown, nothing hunts yet
    playing,
    boss,
    leaving,  // the job is done, everybody to the exit
    cleared,
    failed,  // everybody is down
    won,
};

enum class MonsterKind : std::uint8_t { stalker, crawler, mimic, warden };
inline constexpr int monster_kinds = 4;

enum class MonsterAction : std::uint8_t {
    hunting,
    rushing,
    winding_up,  // about to strike: the moment to dodge
    recovering,
    leaping,
    charging,
    stunned,
    dying,
};

// Someone who looks like a player. Not always one.
struct CharacterState {
    NetId id = 0;
    PlayerId look = no_player;  // whose name and colour it wears
    bool down = false;
    bool carrying = false;
    math::Vec3 position;
    float yaw = 0.0f;
    float pitch = 0.0f;
};

struct MonsterState {
    NetId id = 0;
    MonsterKind kind = MonsterKind::stalker;
    MonsterAction action = MonsterAction::hunting;
    PlayerId target = no_player;
    bool shadow_only = false;  // the viewer may see its shadow but not its body
    bool on_ceiling = false;
    bool climbing = false;
    std::uint8_t health = 255;  // 255 is unhurt
    math::Vec3 position;
    float yaw = 0.0f;
};

struct ProjectileState {
    std::uint32_t id = 0;
    PlayerId owner = no_player;
    math::Vec3 position;
};

struct PlayerStatus {
    PlayerId id = no_player;
    std::uint8_t health = 0;
    bool down = false;
    std::uint8_t revive = 0;  // progress, 255 is done
    std::uint8_t kills = 0;
    std::uint8_t warnings = 0;
    std::uint8_t revives = 0;
};

struct JobState {
    math::Vec3 position;
    std::uint8_t progress = 0;  // 255 is done
    bool active = false;        // can be worked on now
    PlayerId carrier = no_player;
};

enum class EventKind : std::uint8_t {
    shot,       // who fired
    impact,     // a shot struck something solid
    wound,      // a shot struck something living
    ripple,     // something stirred the water
    drip,       // something passed overhead
    warning,    // a teammate has seen what hunts you, there
    struck,     // a monster hit you, from there
    roar,       // the boss picked someone else
    lightning,
    job_step,   // part of the job is done
    ping,       // a teammate marks this place
    kill_cam,   // you killed what was hunting you, there: have a good look at it
};
struct Event {
    EventKind kind = EventKind::shot;
    PlayerId who = no_player;
    math::Vec3 position;
};

// One moment of the game as one player is allowed to know it.
struct Snapshot {
    std::uint32_t tick = 0;
    std::uint8_t level = 0;
    std::uint8_t round = 0;  // how often the game was won; each round is harder
    Phase phase = Phase::waiting;
    std::uint16_t phase_ticks = 0;  // left of it, if it ends by itself
    NetId self = 0;                 // which character is the viewer
    std::uint32_t heard = 0;        // the last input of the viewer that is part of this
    math::Vec3 velocity;            // of the viewer
    bool on_ground = false;
    std::uint8_t pulse = 0;         // how near your own hunter is, never where
    std::uint8_t ammo = 0;
    bool reloading = false;
    std::vector<PlayerStatus> team;
    std::vector<CharacterState> characters;
    std::vector<MonsterState> monsters;
    std::vector<ProjectileState> projectiles;
    std::vector<JobState> jobs;
    std::vector<Event> events;  // that happened in this tick
};

struct Monster;  // see components.hpp

// The authoritative game. Same seed and inputs in, same result out; no clock,
// window or network, so the server can run it and tests can step it directly.
class World {
public:
    explicit World(std::uint32_t seed = 1, int first_level = 0);

    // Empty if the game is full.
    std::optional<PlayerId> add_player();
    void remove_player(PlayerId id);
    int player_count() const;

    // Keeps the latest input until the next step. A press is remembered even if a
    // later input in the same tick released it.
    void set_input(PlayerId id, const PlayerInput& input);
    // For a player whose connection stalled: stop them where they are.
    void release_buttons(PlayerId id);

    void step();

    // What this player may know. A monster that hunts them is left out, or sent as
    // whatever they are meant to see. No client can be hacked into showing more,
    // because it never receives more.
    Snapshot view_for(PlayerId viewer) const;

private:
    friend struct WorldTestAccess;

    enum class Sight { hidden, shadow, disguised, plain };
    struct AimedEvent {
        Event event;
        PlayerId only_for;  // no_player means everyone
    };
    struct Job {
        math::Vec3 position;
        float progress = 0.0f;  // 1 is done
        PlayerId carrier = no_player;
        bool done = false;
    };
    struct Paths {
        NavGrid::Field walk, climb, ceiling, wide;
    };
    struct Mind;  // one monster and what it is after

    const Level& level() const { return levels()[static_cast<std::size_t>(level_)]; }
    const Navigation& nav() const { return navigation(level_); }
    bool hunting() const {
        return phase_ == Phase::playing || phase_ == Phase::boss || phase_ == Phase::leaving;
    }
    float random(float low, float high);
    NetId new_net_id();
    void emit(EventKind kind, PlayerId who, math::Vec3 position, PlayerId only_for = no_player);

    // Players (players.cpp)
    ecs::Entity entity_of(PlayerId id) const;
    bool standing(PlayerId id) const;
    int standing_count() const;
    bool carrying(PlayerId id) const;
    void put_down(PlayerId id);
    void place_player(PlayerId id);
    void move_players();
    void fire_weapons();
    void move_projectiles(float dt);
    void call_warnings();
    void tend_players(float dt);
    void hurt_player(ecs::Entity player, int damage, math::Vec3 from);

    // Monsters (monsters.cpp)
    void spawn_monsters();
    ecs::Entity spawn(MonsterKind kind, math::Vec3 feet);
    math::Vec3 find_spawn();
    PlayerId choose_target(PlayerId except);
    void hunt_player(Monster& monster, PlayerId target);
    void update_paths();
    void move_monsters(float dt);
    void act(Mind& mind, float dt);
    void approach(Mind& mind, float dt);
    void advance(Mind& mind, float speed, float dt);
    void fly(Mind& mind, float dt);
    void charge(Mind& mind, float dt);
    void strike(Mind& mind);
    void hurt_monster(ecs::Entity monster, int damage, PlayerId attacker);
    int monster_count() const;
    bool boss_alive() const;
    Sight sight(const Monster& monster, math::Vec3 position, PlayerId viewer) const;

    // The level (world.cpp)
    void load_level(int level);
    void set_phase(Phase phase, int ticks = 0);
    void clear_moving_things(bool projectiles_only);
    void work_on_jobs(float dt);
    bool job_active(std::size_t index) const;
    int jobs_done() const;
    void update_weather();
    void update_phase();

    ecs::Registry registry_;
    std::array<ecs::Entity, max_players> players_{};
    std::array<Paths, max_players> paths_;
    std::vector<Job> jobs_;
    std::vector<AimedEvent> events_;
    std::mt19937 random_;
    std::uint32_t tick_ = 0;
    std::uint32_t next_projectile_id_ = 1;
    int first_level_;
    int level_ = 0;
    int round_ = 0;
    Phase phase_ = Phase::waiting;
    int phase_ticks_ = 0;
    int spawn_ticks_ = 0;
    int calm_ticks_ = 0;       // until the next lightning
    int lightning_ticks_ = 0;  // left of the current flash
    int boss_calls_ = 0;
};

}  // namespace sim
