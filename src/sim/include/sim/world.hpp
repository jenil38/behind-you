#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ecs/registry.hpp"
#include "math/vec3.hpp"

namespace sim {

inline constexpr int ticks_per_second = 60;
inline constexpr int max_players = 4;
inline constexpr int max_health = 100;
inline constexpr int kills_to_win = 10;
inline constexpr float eye_height = 0.7f;  // above the player's centre
inline constexpr math::Vec3 player_half{0.4f, 0.9f, 0.4f};

using PlayerId = std::uint8_t;  // 1 to max_players
inline constexpr PlayerId no_player = 0;

enum Button : std::uint8_t {
    button_forward = 1 << 0,
    button_back = 1 << 1,
    button_left = 1 << 2,
    button_right = 1 << 3,
    button_jump = 1 << 4,
    button_fire = 1 << 5,
    all_buttons = (1 << 6) - 1,
};

// What a player is trying to do. This is all a client ever gets to say.
struct PlayerInput {
    std::uint8_t buttons = 0;
    float yaw = 0.0f;
    float pitch = 0.0f;
};

enum class Phase : std::uint8_t { waiting, playing, finished };

struct PlayerState {
    PlayerId id = no_player;
    std::uint8_t health = 0;  // 0 means eliminated
    std::uint8_t kills = 0;
    std::uint8_t deaths = 0;
    std::uint16_t respawn_ticks = 0;
    math::Vec3 position;
    float yaw = 0.0f;
    float pitch = 0.0f;
};

struct ProjectileState {
    std::uint32_t id = 0;
    PlayerId owner = no_player;
    math::Vec3 position;
};

// Everything a client needs to draw one moment of the game.
struct Snapshot {
    std::uint32_t tick = 0;
    Phase phase = Phase::waiting;
    std::uint16_t phase_ticks = 0;  // left until the next match, when finished
    PlayerId winner = no_player;
    std::vector<PlayerState> players;
    std::vector<ProjectileState> projectiles;
};

struct HitEvent {
    PlayerId attacker = no_player;
    PlayerId victim = no_player;
    bool eliminated = false;
};

// The authoritative game. Same inputs in, same result out; no clock, window or
// network, so the server can run it and tests can step it directly.
class World {
public:
    World();

    // Empty if the game is full.
    std::optional<PlayerId> add_player();
    void remove_player(PlayerId id);
    int player_count() const;

    // Keeps the latest input until the next step. A press of jump or fire is
    // remembered even if a later input in the same tick released it.
    void set_input(PlayerId id, const PlayerInput& input);

    void step();

    Snapshot snapshot() const;
    // Hits since the last call.
    std::vector<HitEvent> take_events();

private:
    friend struct WorldTestAccess;

    void start_match();
    void respawn(ecs::Entity entity);
    void move_players(float dt);
    void fire_weapons();
    void move_projectiles(float dt);
    void damage(ecs::Entity victim, PlayerId attacker);
    void update_respawns();
    void update_match();
    void clear_projectiles();
    ecs::Entity entity_of(PlayerId id) const;

    ecs::Registry registry_;
    std::array<ecs::Entity, max_players> players_{};
    std::vector<HitEvent> events_;
    std::uint32_t tick_ = 0;
    std::uint32_t next_projectile_id_ = 1;
    Phase phase_ = Phase::waiting;
    std::uint16_t phase_ticks_ = 0;
    PlayerId winner_ = no_player;
};

}  // namespace sim
