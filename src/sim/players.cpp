// The systems that act for players: walking, shooting, warning, healing.

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "sim/collision.hpp"
#include "sim/components.hpp"
#include "sim/movement.hpp"
#include "sim/world.hpp"

namespace sim {
namespace {

using math::Vec3;

constexpr float max_pitch = 1.5f;    // just short of straight up
constexpr float elbow_room = 0.75f;  // closer than this, players push each other apart
constexpr float push_speed = 3.5f;

constexpr float projectile_speed = 130.0f;
constexpr int projectile_lifetime = ticks_per_second;
constexpr int shot_damage = 12;
constexpr int friendly_fire_damage = 6;  // enough to think twice about a mimic

constexpr int warn_interval = ticks_per_second * 3 / 4;
constexpr float warn_range = 45.0f;
constexpr float warn_cone = 0.965f;  // cosine of about 15 degrees

constexpr int ping_interval = ticks_per_second * 3 / 2;
constexpr float ping_range = 90.0f;

constexpr float revive_reach = 1.8f;
constexpr float revive_seconds = 2.5f;
constexpr int revived_health = 50;
constexpr int healing_delay = 7 * ticks_per_second;
constexpr float healing_per_second = 6.0f;

// Gap left after a collision, so rounding never leaves two boxes overlapping.
constexpr float skin = 0.001f;

}  // namespace

ecs::Entity World::entity_of(PlayerId id) const {
    return id >= 1 && id <= max_players ? players_[id - 1u] : ecs::Entity{};
}

bool World::standing(PlayerId id) const {
    const Player* player = registry_.find<Player>(entity_of(id));
    return player && !player->down;
}

int World::standing_count() const {
    int count = 0;
    registry_.each<Player>([&](ecs::Entity, const Player& player) { count += !player.down; });
    return count;
}

bool World::carrying(PlayerId id) const {
    return id != no_player &&
           std::any_of(jobs_.begin(), jobs_.end(), [&](const Job& job) { return job.carrier == id; });
}

void World::put_down(PlayerId id) {
    for (Job& job : jobs_) {
        if (id != no_player && job.carrier == id) {
            job.carrier = no_player;
        }
    }
}

void World::place_player(PlayerId id) {
    const ecs::Entity entity = entity_of(id);
    if (!registry_.alive(entity)) {
        return;
    }
    const Vec3 feet = level().player_spawns[id - 1u];
    const Vec3 ahead = math::normalize(Vec3{} - feet);
    registry_.get<Position>(entity).value = feet + Vec3{0.0f, player_half.y + skin, 0.0f};
    registry_.get<Velocity>(entity).value = {};
    registry_.get<Health>(entity) = Health{};
    Player& player = registry_.get<Player>(entity);
    Player fresh{.id = player.id, .net_id = player.net_id, .input = player.input};
    fresh.input.yaw = std::atan2(-ahead.x, -ahead.z);
    fresh.input.pitch = 0.0f;
    fresh.previous = player.held();
    fresh.kills = player.kills;
    fresh.warnings = player.warnings;
    fresh.revives = player.revives;
    player = fresh;
}

void World::set_input(PlayerId id, const PlayerInput& input) {
    Player* player = registry_.find<Player>(entity_of(id));
    if (!player || !std::isfinite(input.yaw) || !std::isfinite(input.pitch)) {
        return;
    }
    player->input.sequence = input.sequence;
    player->input.buttons = input.buttons & all_buttons;
    player->input.yaw = math::wrap_angle(input.yaw);
    player->input.pitch = std::clamp(input.pitch, -max_pitch, max_pitch);
    player->seen |= player->input.buttons;
}

void World::release_buttons(PlayerId id) {
    if (Player* player = registry_.find<Player>(entity_of(id))) {
        player->input.buttons = 0;
    }
}

void World::move_players() {
    // Gently, so nobody can block a passage or stand inside somebody else.
    std::array<Vec3, max_players> push{};
    registry_.each<Player, Position>([&](ecs::Entity, const Player& a, const Position& at) {
        registry_.each<Player, Position>([&](ecs::Entity, const Player& b, const Position& other) {
            Vec3 apart = at.value - other.value;
            const bool same_floor = std::abs(apart.y) < player_half.y * 2.0f;
            apart.y = 0.0f;
            const float distance = math::length(apart);
            if (a.id == b.id || a.down || b.down || !same_floor || distance >= elbow_room) {
                return;
            }
            const Vec3 way = distance > 0.01f ? apart * (1.0f / distance)
                                              : Vec3{a.id < b.id ? 1.0f : -1.0f, 0.0f, 0.0f};
            push[a.id - 1u] += way * (push_speed * (1.0f - distance / elbow_room));
        });
    });
    registry_.each<Player, Position, Velocity>([&](ecs::Entity, Player& player, Position& position, Velocity& velocity) {
        Body body{position.value, velocity.value, player.on_ground};
        move_body(body,
                  {player.held(), player.input.yaw, walking_speed(player.down, carrying(player.id)), push[player.id - 1u]},
                  level());
        position.value = body.position;
        velocity.value = body.velocity;
        player.on_ground = body.on_ground;
    });
}

void World::fire_weapons() {
    struct Shot {
        PlayerId owner;
        Vec3 origin;
        Vec3 velocity;
    };
    std::vector<Shot> shots;
    registry_.each<Player, Position>([&](ecs::Entity, Player& player, const Position& position) {
        player.fire_cooldown = std::max(0, player.fire_cooldown - 1);
        if (player.reload_ticks > 0 && --player.reload_ticks == 0) {
            player.ammo = magazine_size;
        }
        if (player.down || carrying(player.id)) {
            player.reload_ticks = 0;
            return;
        }
        const bool wants_reload = player.pressed(button_reload) && player.ammo < magazine_size;
        if (player.reload_ticks == 0 && player.pickup_delay == 0 &&
            (wants_reload || player.ammo == 0)) {
            player.reload_ticks = reload_time;
        }
        if (player.reload_ticks > 0 || player.fire_cooldown > 0 || !player.holds(button_fire)) {
            return;
        }
        player.fire_cooldown = fire_interval;
        --player.ammo;
        shots.push_back({player.id, position.value + Vec3{0.0f, eye_height, 0.0f},
                         math::look_direction(player.input.yaw, player.input.pitch) *
                             projectile_speed});
    });
    for (const Shot& shot : shots) {
        const ecs::Entity entity = registry_.create();
        registry_.add(entity, Projectile{next_projectile_id_++, shot.owner, projectile_lifetime});
        registry_.add(entity, Position{shot.origin});
        registry_.add(entity, Velocity{shot.velocity});
        emit(EventKind::shot, shot.owner, shot.origin);
    }
}

void World::move_projectiles(float dt) {
    struct Hit {
        ecs::Entity victim;
        PlayerId attacker;
        Vec3 from;
    };
    std::vector<ecs::Entity> spent;
    std::vector<Hit> hits;
    registry_.each<Projectile, Position, Velocity>([&](ecs::Entity entity, Projectile& projectile,
                                                       Position& position,
                                                       const Velocity& velocity) {
        const Vec3 travel = velocity.value * dt;
        float nearest = std::numeric_limits<float>::max();
        ecs::Entity victim;
        for (const LevelBox& solid : level().boxes) {
            if (const auto t = segment_hit(position.value, travel, solid.box)) {
                nearest = std::min(nearest, *t);
            }
        }
        // Strictly nearer, so a wall in front of something always protects it.
        const auto try_hit = [&](ecs::Entity target, const Aabb& body) {
            const auto t = segment_hit(position.value, travel, body);
            if (t && *t < nearest) {
                nearest = *t;
                victim = target;
            }
        };
        registry_.each<Monster, Position, Collider>([&](ecs::Entity target, const Monster& monster,
                                                        const Position& body, const Collider& size) {
            if (monster.action != MonsterAction::dying) {
                try_hit(target, {body.value, size.half});
            }
        });
        registry_.each<Player, Position, Collider>([&](ecs::Entity target, const Player& player,
                                                       const Position& body, const Collider& size) {
            if (player.id != projectile.owner && !player.down) {
                try_hit(target, {body.value, size.half});
            }
        });
        if (nearest <= 1.0f) {
            spent.push_back(entity);
            const Vec3 point = position.value + travel * nearest;
            const bool living = victim != ecs::Entity{};
            emit(living ? EventKind::wound : EventKind::impact, projectile.owner, point);
            if (living) {
                hits.push_back({victim, projectile.owner, position.value});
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
        if (registry_.find<Monster>(hit.victim)) {
            hurt_monster(hit.victim, shot_damage, hit.attacker);
        } else {
            hurt_player(hit.victim, friendly_fire_damage, hit.from);
        }
    }
}

void World::call_warnings() {
    registry_.each<Player, Position>([&](ecs::Entity, Player& player, const Position& position) {
        player.warn_cooldown = std::max(0, player.warn_cooldown - 1);
        player.ping_cooldown = std::max(0, player.ping_cooldown - 1);
        if (!player.pressed(button_warn) || player.warn_cooldown > 0 || !hunting()) {
            return;
        }
        // Whatever is nearest to the middle of the view, hunts someone else and is
        // not behind a wall.
        const Vec3 eye = position.value + Vec3{0.0f, eye_height, 0.0f};
        const Vec3 look = math::look_direction(player.input.yaw, player.input.pitch);
        const Monster* spotted = nullptr;
        Vec3 where;
        float best = warn_cone;
        registry_.each<Monster, Position>([&](ecs::Entity, const Monster& monster,
                                              const Position& body) {
            const Vec3 to = body.value - eye;
            const float distance = math::length(to);
            // Up close a body fills more of the view than its centre suggests.
            const float centred = math::dot(look, math::normalize(to)) + 0.5f / (1.0f + distance * distance);
            if (monster.action != MonsterAction::dying && monster.target != player.id &&
                standing(monster.target) && distance < warn_range && centred > best &&
                clear_line(level(), eye, body.value)) {
                best = centred;
                spotted = &monster;
                where = body.value;
            }
        });
        if (spotted) {
            player.warn_cooldown = warn_interval;
            ++player.warnings;
            emit(EventKind::warning, player.id, where, spotted->target);
            return;
        }
        // Nothing to warn of: mark the place looked at, for everybody. Monsters are left
        // out on purpose, or a ping would tell players where their own hunter stands.
        if (player.ping_cooldown > 0) {
            return;
        }
        float nearest = 2.0f;
        for (const LevelBox& solid : level().boxes) {
            if (const auto t = segment_hit(eye, look * ping_range, solid.box)) {
                nearest = std::min(nearest, *t);
            }
        }
        if (nearest <= 1.0f) {  // not the sky
            player.ping_cooldown = ping_interval;
            emit(EventKind::ping, player.id, eye + look * (ping_range * nearest));
        }
    });
}

// Healing, helping each other up, and other things that take time.
void World::tend_players(float dt) {
    registry_.each<Player, Position, Health>([&](ecs::Entity, Player& player,
                                                 const Position& position, Health& health) {
        player.pickup_delay = std::max(0, player.pickup_delay - 1);
        player.safe_ticks = std::max(0, player.safe_ticks - 1);
        player.kill_cam_pause = std::max(0, player.kill_cam_pause - 1);
        if (!player.down) {
            if (++player.unhurt_ticks > healing_delay && health.current < health.maximum) {
                player.healing += healing_per_second * dt;
                const int whole = static_cast<int>(player.healing);
                player.healing -= static_cast<float>(whole);
                health.current = std::min(health.maximum, health.current + whole);
            }
            return;
        }
        Player* helper = nullptr;
        registry_.each<Player, Position>([&](ecs::Entity, Player& other, const Position& at) {
            if (!other.down && math::length(at.value - position.value) < revive_reach) {
                helper = &other;
            }
        });
        player.revive = std::max(0.0f, player.revive + (helper ? dt : -0.5f * dt) / revive_seconds);
        if (player.revive >= 1.0f) {
            player.down = false;
            player.revive = 0.0f;
            player.unhurt_ticks = 0;
            health.current = revived_health;
            ++helper->revives;
        }
    });
}

void World::hurt_player(ecs::Entity entity, int damage, Vec3 from) {
    Player& player = registry_.get<Player>(entity);
    Health& health = registry_.get<Health>(entity);
    if (player.down || player.safe_ticks > 0 || !hunting()) {
        return;
    }
    health.current = std::max(0, health.current - damage);
    player.unhurt_ticks = 0;
    emit(EventKind::struck, player.id, from, player.id);
    if (health.current == 0) {
        player.down = true;
        player.revive = 0.0f;
        put_down(player.id);
    }
}

}  // namespace sim
