#include "sim/world.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "sim/arena.hpp"
#include "sim/collision.hpp"
#include "sim/components.hpp"
#include "sim/tick.hpp"

namespace sim {
namespace {

using math::Vec3;

constexpr float move_speed = 7.0f;
constexpr float ground_acceleration = 70.0f;
constexpr float air_acceleration = 20.0f;
constexpr float gravity = 20.0f;
constexpr float jump_speed = 8.0f;
constexpr float max_pitch = 1.55f;  // just short of straight up

constexpr float projectile_speed = 35.0f;
constexpr float projectile_radius = 0.1f;
constexpr int projectile_lifetime = 2 * ticks_per_second;
constexpr int fire_interval = ticks_per_second / 4;
constexpr int shot_damage = 25;

constexpr int respawn_delay = 3 * ticks_per_second;
constexpr int results_duration = 8 * ticks_per_second;

// Gap left after a collision, so rounding never leaves two boxes overlapping.
constexpr float skin = 0.001f;

bool holds(std::uint8_t buttons, Button button) { return (buttons & button) != 0; }

Vec3 wish_direction(const PlayerInput& input) {
    const Vec3 forward = math::look_direction(input.yaw, 0.0f);
    const Vec3 right = math::right_direction(input.yaw);
    Vec3 wish;
    if (holds(input.buttons, button_forward)) wish += forward;
    if (holds(input.buttons, button_back)) wish += forward * -1.0f;
    if (holds(input.buttons, button_right)) wish += right;
    if (holds(input.buttons, button_left)) wish += right * -1.0f;
    return math::normalize(wish);  // otherwise diagonals would be faster
}

}  // namespace

World::World() {
    for (const ArenaBox& box : arena_boxes()) {
        const ecs::Entity entity = registry_.create();
        registry_.add(entity, Position{box.box.center});
        registry_.add(entity, Collider{box.box.half});
        registry_.add(entity, Solid{});
    }
}

std::optional<PlayerId> World::add_player() {
    for (std::size_t slot = 0; slot < players_.size(); ++slot) {
        if (registry_.alive(players_[slot])) {
            continue;
        }
        const auto id = static_cast<PlayerId>(slot + 1);
        const ecs::Entity entity = registry_.create();
        registry_.add(entity, Player{.id = id});
        registry_.add(entity, Position{});
        registry_.add(entity, Velocity{});
        registry_.add(entity, Collider{player_half});
        registry_.add(entity, Health{});
        players_[slot] = entity;
        respawn(entity);
        return id;
    }
    return std::nullopt;
}

void World::remove_player(PlayerId id) {
    // Their shots go too: the ID may be reused, and the new player must not
    // be credited with an old player's hits.
    std::vector<ecs::Entity> doomed{entity_of(id)};
    registry_.each<Projectile>([&](ecs::Entity entity, const Projectile& projectile) {
        if (projectile.owner == id) {
            doomed.push_back(entity);
        }
    });
    for (const ecs::Entity entity : doomed) {
        registry_.destroy(entity);
    }
}

int World::player_count() const {
    return static_cast<int>(std::count_if(players_.begin(), players_.end(),
                                          [&](ecs::Entity e) { return registry_.alive(e); }));
}

ecs::Entity World::entity_of(PlayerId id) const {
    return id >= 1 && id <= max_players ? players_[id - 1u] : ecs::Entity{};
}

void World::set_input(PlayerId id, const PlayerInput& input) {
    Player* player = registry_.find<Player>(entity_of(id));
    if (!player || !std::isfinite(input.yaw) || !std::isfinite(input.pitch)) {
        return;
    }
    player->input.buttons = input.buttons & all_buttons;
    player->input.yaw = math::wrap_angle(input.yaw);
    player->input.pitch = std::clamp(input.pitch, -max_pitch, max_pitch);
    player->pressed |= player->input.buttons;
}

void World::step() {
    static const float dt = tick_duration_seconds(ticks_per_second);
    ++tick_;
    if (phase_ != Phase::finished) {
        move_players(dt);
        fire_weapons();
        move_projectiles(dt);
        update_respawns();
    }
    registry_.each<Player>([](ecs::Entity, Player& player) { player.pressed = 0; });
    update_match();
}

void World::move_players(float dt) {
    registry_.each<Player, Position, Velocity, Collider, Health>(
        [&](ecs::Entity, Player& player, Position& position, Velocity& velocity,
            const Collider& collider, const Health& health) {
            if (health.current <= 0) {
                return;
            }
            // Speed up towards the wanted velocity, at most `change` this tick.
            const Vec3 wanted = wish_direction(player.input) * move_speed;
            const Vec3 gap{wanted.x - velocity.value.x, 0.0f, wanted.z - velocity.value.z};
            const float change =
                (player.on_ground ? ground_acceleration : air_acceleration) * dt;
            velocity.value += math::normalize(gap) * std::min(change, math::length(gap));

            const auto buttons =
                static_cast<std::uint8_t>(player.input.buttons | player.pressed);
            if (player.on_ground && holds(buttons, button_jump)) {
                velocity.value.y = jump_speed;
            }
            velocity.value.y -= gravity * dt;
            player.on_ground = false;

            // One axis at a time: a blocked axis stops, the others keep going,
            // which is what makes players slide along walls.
            for (const int axis : {0, 2, 1}) {
                const float travel = velocity.value[axis] * dt;
                position.value[axis] += travel;
                registry_.each<Solid, Position, Collider>(
                    [&](ecs::Entity, const Solid&, const Position& solid, const Collider& size) {
                        if (!overlaps({position.value, collider.half}, {solid.value, size.half})) {
                            return;
                        }
                        const float reach = size.half[axis] + collider.half[axis] + skin;
                        position.value[axis] = solid.value[axis] + (travel > 0.0f ? -reach : reach);
                        velocity.value[axis] = 0.0f;
                        if (axis == 1 && travel < 0.0f) {
                            player.on_ground = true;
                        }
                    });
            }
        });
}

void World::fire_weapons() {
    struct Shot {
        PlayerId owner;
        Vec3 origin;
        Vec3 velocity;
    };
    std::vector<Shot> shots;
    registry_.each<Player, Position, Health>(
        [&](ecs::Entity, Player& player, const Position& position, const Health& health) {
            player.fire_cooldown = std::max(0, player.fire_cooldown - 1);
            const auto buttons =
                static_cast<std::uint8_t>(player.input.buttons | player.pressed);
            if (health.current <= 0 || player.fire_cooldown > 0 || !holds(buttons, button_fire)) {
                return;
            }
            player.fire_cooldown = fire_interval;
            shots.push_back({player.id, position.value + Vec3{0.0f, eye_height, 0.0f},
                             math::look_direction(player.input.yaw, player.input.pitch) *
                                 projectile_speed});
        });
    for (const Shot& shot : shots) {
        const ecs::Entity entity = registry_.create();
        registry_.add(entity, Projectile{next_projectile_id_++, shot.owner, projectile_lifetime});
        registry_.add(entity, Position{shot.origin});
        registry_.add(entity, Velocity{shot.velocity});
    }
}

void World::move_projectiles(float dt) {
    struct Hit {
        ecs::Entity victim;
        PlayerId attacker;
    };
    std::vector<ecs::Entity> spent;
    std::vector<Hit> hits;
    constexpr Vec3 radius{projectile_radius, projectile_radius, projectile_radius};

    registry_.each<Projectile, Position, Velocity>([&](ecs::Entity entity, Projectile& projectile,
                                                       Position& position,
                                                       const Velocity& velocity) {
        const Vec3 travel = velocity.value * dt;
        float nearest = std::numeric_limits<float>::max();
        ecs::Entity victim;

        registry_.each<Solid, Position, Collider>(
            [&](ecs::Entity, const Solid&, const Position& solid, const Collider& size) {
                if (const auto t = segment_hit(position.value, travel,
                                               {solid.value, size.half + radius})) {
                    nearest = std::min(nearest, *t);
                }
            });
        // Strictly nearer, so a wall in front of a player always protects them.
        registry_.each<Player, Position, Collider, Health>(
            [&](ecs::Entity target, const Player& player, const Position& body,
                const Collider& size, const Health& health) {
                if (player.id == projectile.owner || health.current <= 0) {
                    return;
                }
                const auto t =
                    segment_hit(position.value, travel, {body.value, size.half + radius});
                if (t && *t < nearest) {
                    nearest = *t;
                    victim = target;
                }
            });

        if (nearest <= 1.0f) {
            spent.push_back(entity);
            if (victim != ecs::Entity{}) {
                hits.push_back({victim, projectile.owner});
            }
            return;
        }
        position.value += travel;
        if (--projectile.ticks_left <= 0) {
            spent.push_back(entity);
        }
    });

    for (const ecs::Entity entity : spent) {
        registry_.destroy(entity);
    }
    for (const Hit& hit : hits) {
        damage(hit.victim, hit.attacker);
    }
}

void World::damage(ecs::Entity victim, PlayerId attacker) {
    Health& health = registry_.get<Health>(victim);
    if (health.current <= 0) {
        return;  // a second shot landed in the same tick
    }
    health.current = std::max(0, health.current - shot_damage);
    const bool eliminated = health.current == 0;
    Player& player = registry_.get<Player>(victim);
    if (eliminated) {
        health.respawn_ticks = respawn_delay;
        if (phase_ == Phase::playing) {
            ++player.deaths;
            if (Player* scorer = registry_.find<Player>(entity_of(attacker))) {
                ++scorer->kills;
            }
        }
    }
    events_.push_back({attacker, player.id, eliminated});
}

void World::update_respawns() {
    std::vector<ecs::Entity> ready;
    registry_.each<Health>([&](ecs::Entity entity, Health& health) {
        if (health.current <= 0 && --health.respawn_ticks <= 0) {
            ready.push_back(entity);
        }
    });
    for (const ecs::Entity entity : ready) {
        respawn(entity);
    }
}

void World::respawn(ecs::Entity entity) {
    // Pick the spawn whose nearest living opponent is furthest away.
    Vec3 best = spawn_points().front();
    float best_distance = -1.0f;
    for (const Vec3 spawn : spawn_points()) {
        float nearest = std::numeric_limits<float>::max();
        registry_.each<Player, Position, Health>([&](ecs::Entity other, const Player&,
                                                     const Position& position,
                                                     const Health& health) {
            if (other != entity && health.current > 0) {
                nearest = std::min(nearest, math::length(position.value - spawn));
            }
        });
        if (nearest > best_distance) {
            best_distance = nearest;
            best = spawn;
        }
    }
    registry_.get<Position>(entity).value = best + Vec3{0.0f, player_half.y + skin, 0.0f};
    registry_.get<Velocity>(entity).value = {};
    registry_.get<Health>(entity) = Health{};
    Player& player = registry_.get<Player>(entity);
    player.fire_cooldown = 0;
    player.on_ground = false;
}

void World::clear_projectiles() {
    std::vector<ecs::Entity> all;
    registry_.each<Projectile>(
        [&](ecs::Entity entity, const Projectile&) { all.push_back(entity); });
    for (const ecs::Entity entity : all) {
        registry_.destroy(entity);
    }
}

void World::start_match() {
    phase_ = Phase::playing;
    phase_ticks_ = 0;
    winner_ = no_player;
    clear_projectiles();
    // Mark everyone as out first, so old positions do not affect spawn choice.
    registry_.each<Player, Health>([](ecs::Entity, Player& player, Health& health) {
        player.kills = 0;
        player.deaths = 0;
        health.current = 0;
    });
    for (const ecs::Entity entity : players_) {
        if (registry_.alive(entity)) {
            respawn(entity);
        }
    }
}

void World::update_match() {
    if (phase_ == Phase::finished) {
        if (--phase_ticks_ > 0) {
            return;
        }
        phase_ = Phase::waiting;
        winner_ = no_player;
    }
    if (player_count() < 2) {
        phase_ = Phase::waiting;
        registry_.each<Player>([](ecs::Entity, Player& player) {
            player.kills = 0;
            player.deaths = 0;
        });
        // After a finished match a lone player may still be out; they respawn normally.
        return;
    }
    if (phase_ == Phase::waiting) {
        start_match();
        return;
    }
    registry_.each<Player>([&](ecs::Entity, const Player& player) {
        if (winner_ == no_player && player.kills >= kills_to_win) {
            winner_ = player.id;
        }
    });
    if (winner_ != no_player) {
        phase_ = Phase::finished;
        phase_ticks_ = results_duration;
        clear_projectiles();
    }
}

Snapshot World::snapshot() const {
    Snapshot out;
    out.tick = tick_;
    out.phase = phase_;
    out.phase_ticks = phase_ticks_;
    out.winner = winner_;
    registry_.each<Player, Position, Health>([&](ecs::Entity, const Player& player,
                                                 const Position& position, const Health& health) {
        out.players.push_back(
            {player.id, static_cast<std::uint8_t>(health.current),
             static_cast<std::uint8_t>(std::min(player.kills, 255)),
             static_cast<std::uint8_t>(std::min(player.deaths, 255)),
             static_cast<std::uint16_t>(health.current > 0 ? 0 : std::max(0, health.respawn_ticks)),
             position.value, player.input.yaw, player.input.pitch});
    });
    registry_.each<Projectile, Position>(
        [&](ecs::Entity, const Projectile& projectile, const Position& position) {
            out.projectiles.push_back({projectile.id, projectile.owner, position.value});
        });
    return out;
}

std::vector<HitEvent> World::take_events() { return std::exchange(events_, {}); }

}  // namespace sim
