#include "sim/world.hpp"

#include <algorithm>
#include <cmath>

#include "sim/components.hpp"
#include "sim/tick.hpp"

namespace sim {
namespace {

using math::Vec3;

constexpr int seconds(float s) { return static_cast<int>(s * ticks_per_second); }

constexpr int briefing_time = seconds(7);
constexpr int results_time = seconds(7);
constexpr int won_time = seconds(15);
constexpr int first_spawn_delay = seconds(3);

constexpr float pickup_reach = 1.2f;
constexpr float pump_seconds = 24.0f;    // for one person
constexpr float second_hand = 0.6f;      // two are faster, but then nobody looks out
constexpr float breaker_seconds = 14.0f;
constexpr float progress_lost_per_second = 0.04f;  // while nobody works on it

float flat_distance(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
Vec3 feet_of(Vec3 center) { return center - Vec3{0.0f, player_half.y, 0.0f}; }

std::uint8_t to_byte(float zero_to_one) {
    return static_cast<std::uint8_t>(std::clamp(zero_to_one, 0.0f, 1.0f) * 255.0f + 0.5f);
}
std::uint8_t count_byte(int n) { return static_cast<std::uint8_t>(std::clamp(n, 0, 255)); }

}  // namespace

World::World(std::uint32_t seed, int first_level)
    : random_(seed),
      first_level_(std::clamp(first_level, 0, static_cast<int>(levels().size()) - 1)) {
    load_level(first_level_);
}

std::optional<PlayerId> World::add_player() {
    for (std::size_t slot = 0; slot < players_.size(); ++slot) {
        if (registry_.alive(players_[slot])) {
            continue;
        }
        const auto id = static_cast<PlayerId>(slot + 1);
        const ecs::Entity entity = registry_.create();
        registry_.add(entity, Player{.id = id, .net_id = new_net_id()});
        registry_.add(entity, Position{});
        registry_.add(entity, Velocity{});
        registry_.add(entity, Collider{player_half});
        registry_.add(entity, Health{});
        players_[slot] = entity;
        place_player(id);
        return id;
    }
    return std::nullopt;
}

void World::remove_player(PlayerId id) {
    put_down(id);
    // Their shots go too: the ID may be reused, and the new player must not be
    // credited with an old player's hits.
    std::vector<ecs::Entity> doomed{entity_of(id)};
    registry_.each<Projectile>([&](ecs::Entity entity, const Projectile& projectile) {
        if (projectile.owner == id) {
            doomed.push_back(entity);
        }
    });
    for (const ecs::Entity entity : doomed) {
        registry_.destroy(entity);
    }
    if (player_count() == 0) {
        // Whoever comes next starts from the beginning.
        round_ = 0;
        load_level(first_level_);
        set_phase(Phase::waiting);
    }
}

int World::player_count() const {
    return static_cast<int>(std::count_if(players_.begin(), players_.end(),
                                          [&](ecs::Entity e) { return registry_.alive(e); }));
}

void World::step() {
    static const float dt = tick_duration_seconds(ticks_per_second);
    ++tick_;
    events_.clear();
    move_players();
    call_warnings();
    fire_weapons();
    move_projectiles(dt);
    if (hunting()) {
        tend_players(dt);
        work_on_jobs(dt);
        update_paths();
        spawn_monsters();
    }
    move_monsters(dt);
    update_weather();
    registry_.each<Player>([](ecs::Entity, Player& player) {
        player.previous = player.held();
        player.seen = 0;
    });
    update_phase();
}

float World::random(float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(random_);
}

NetId World::new_net_id() {
    for (;;) {
        const auto id = static_cast<NetId>(random_());
        bool taken = id == 0;
        registry_.each<Player>([&](ecs::Entity, const Player& p) { taken |= p.net_id == id; });
        registry_.each<Monster>([&](ecs::Entity, const Monster& m) { taken |= m.net_id == id; });
        if (!taken) {
            return id;
        }
    }
}

void World::emit(EventKind kind, PlayerId who, Vec3 position, PlayerId only_for) {
    events_.push_back({{kind, who, position}, only_for});
}

// --- The level -------------------------------------------------------------

void World::load_level(int level) {
    level_ = level;
    clear_moving_things(false);
    jobs_.clear();
    for (const Vec3 spot : this->level().job_spots) {
        jobs_.push_back({spot});
    }
    for (Paths& paths : paths_) {
        paths = {};
    }
    for (int id = 1; id <= max_players; ++id) {
        place_player(static_cast<PlayerId>(id));
    }
    spawn_ticks_ = first_spawn_delay;
    calm_ticks_ = seconds(4);
    lightning_ticks_ = 0;
    boss_calls_ = 0;
}

void World::set_phase(Phase phase, int ticks) {
    phase_ = phase;
    phase_ticks_ = ticks;
}

void World::clear_moving_things(bool projectiles_only) {
    std::vector<ecs::Entity> all;
    registry_.each<Projectile>([&](ecs::Entity e, const Projectile&) { all.push_back(e); });
    if (!projectiles_only) {
        registry_.each<Monster>([&](ecs::Entity e, const Monster&) { all.push_back(e); });
    }
    for (const ecs::Entity entity : all) {
        registry_.destroy(entity);
    }
}

int World::jobs_done() const {
    return static_cast<int>(
        std::count_if(jobs_.begin(), jobs_.end(), [](const Job& job) { return job.done; }));
}

bool World::job_active(std::size_t index) const {
    if (jobs_[index].done) {
        return false;
    }
    if (level().job != JobKind::hold_together) {
        return true;
    }
    // Machines come in pairs, and one pair is live at a time.
    return static_cast<int>(index / 2) == jobs_done() / 2;
}

void World::work_on_jobs(float dt) {
    const auto finish = [&](Job& job) {
        job.done = true;
        job.progress = 1.0f;
        job.carrier = no_player;
        emit(EventKind::job_step, no_player, job.position);
        // Success draws attention.
        spawn_ticks_ = std::min(spawn_ticks_, seconds(1.5f));
    };
    const auto hands = [&](const Job& job) {
        int count = 0;
        registry_.each<Player, Position>([&](ecs::Entity, const Player& player,
                                             const Position& position) {
            count += !player.down && flat_distance(position.value, job.position) < job_reach;
        });
        return count;
    };

    if (level().job == JobKind::carry) {
        for (Job& job : jobs_) {
            if (job.done) {
                continue;
            }
            registry_.each<Player, Position>([&](ecs::Entity, Player& player,
                                                 const Position& position) {
                const Vec3 feet = feet_of(position.value);
                if (job.carrier == no_player && !player.down && player.pickup_delay == 0 &&
                    !carrying(player.id) && math::length(feet - job.position) < pickup_reach) {
                    job.carrier = player.id;
                }
                if (job.carrier == player.id) {
                    job.position = feet;
                    if (player.pressed(button_reload)) {
                        job.carrier = no_player;
                        player.pickup_delay = seconds(1);
                    }
                }
            });
            if (job.carrier != no_player && flat_distance(job.position, level().delivery) < job_reach) {
                job.position = level().delivery;
                finish(job);
            }
        }
        return;
    }

    const bool together = level().job == JobKind::hold_together;
    const float needed = together ? breaker_seconds : pump_seconds;
    std::vector<float> speed(jobs_.size());
    for (std::size_t i = 0; i < jobs_.size(); ++i) {
        const int here = job_active(i) ? hands(jobs_[i]) : 0;
        if (together) {
            speed[i] = here > 0 && hands(jobs_[i ^ 1]) > 0 ? 1.0f : 0.0f;
        } else {
            speed[i] = here > 1 ? 1.0f + second_hand : static_cast<float>(here);
        }
    }
    for (std::size_t i = 0; i < jobs_.size(); ++i) {
        Job& job = jobs_[i];
        if (job.done) {
            continue;
        }
        if (speed[i] > 0.0f) {
            job.progress += speed[i] * dt / needed;
            if (job.progress >= 1.0f) {
                finish(job);
            }
        } else {
            job.progress = std::max(0.0f, job.progress - progress_lost_per_second * dt);
        }
    }
}

void World::update_weather() {
    if (level().tell != Tell::lightning) {
        return;
    }
    lightning_ticks_ = std::max(0, lightning_ticks_ - 1);
    if (--calm_ticks_ <= 0) {
        calm_ticks_ = seconds(random(3.5f, 7.5f));
        lightning_ticks_ = seconds(0.45f);
        const float angle = random(-math::pi, math::pi);
        emit(EventKind::lightning, no_player, {150.0f * std::cos(angle), 90.0f, 150.0f * std::sin(angle)});
    }
}

void World::update_phase() {
    phase_ticks_ = std::max(0, phase_ticks_ - 1);
    if (player_count() < min_players) {
        // Alone, nobody could ever tell you what is behind you.
        if (phase_ != Phase::waiting) {
            load_level(level_);
            set_phase(Phase::waiting);
        }
        return;
    }
    const bool all_done = jobs_done() == static_cast<int>(jobs_.size());
    const bool last_level = level_ + 1 == static_cast<int>(levels().size());
    switch (phase_) {
        case Phase::waiting:
            load_level(level_);
            set_phase(Phase::briefing, briefing_time);
            return;
        case Phase::briefing:
            if (phase_ticks_ == 0) {
                set_phase(Phase::playing);
            }
            return;
        case Phase::playing:
            if (all_done && last_level) {
                set_phase(Phase::boss);
                spawn(MonsterKind::warden, level().monster_spawns.front());
            } else if (all_done) {
                set_phase(Phase::leaving);
            }
            break;
        case Phase::boss:
            if (!boss_alive()) {
                set_phase(Phase::won, won_time);
                return;
            }
            break;
        case Phase::leaving: {
            bool everyone = standing_count() > 0;
            registry_.each<Player, Position>([&](ecs::Entity, const Player& player,
                                                 const Position& position) {
                everyone &= player.down || flat_distance(position.value, level().exit) < exit_reach;
            });
            if (everyone) {
                set_phase(Phase::cleared, results_time);
                clear_moving_things(false);
                return;
            }
            break;
        }
        case Phase::cleared:
        case Phase::failed:
            if (phase_ticks_ == 0) {
                load_level(phase_ == Phase::cleared ? level_ + 1 : level_);
                set_phase(Phase::briefing, briefing_time);
            }
            return;
        case Phase::won:
            if (phase_ticks_ == 0) {
                ++round_;
                load_level(0);
                set_phase(Phase::briefing, briefing_time);
            }
            return;
    }
    if (standing_count() == 0) {
        set_phase(Phase::failed, results_time);
        clear_moving_things(true);
    }
}

// --- What each player may know ---------------------------------------------

World::Sight World::sight(const Monster& monster, Vec3 position, PlayerId viewer) const {
    const Player* player = registry_.find<Player>(entity_of(viewer));
    if (monster.target != viewer || monster.action == MonsterAction::dying || !hunting() ||
        !player || player->down || lightning_ticks_ > 0) {
        return Sight::plain;
    }
    if (monster.kind == MonsterKind::mimic) {
        return monster.revealed_ticks > 0 ? Sight::plain : Sight::disguised;
    }
    if (level().tell == Tell::shadow && in_sunlight(level(), position)) {
        return Sight::shadow;
    }
    return Sight::hidden;
}

Snapshot World::view_for(PlayerId viewer) const {
    Snapshot out;
    out.tick = tick_;
    out.level = static_cast<std::uint8_t>(level_);
    out.round = count_byte(round_);
    out.phase = phase_;
    out.phase_ticks = static_cast<std::uint16_t>(phase_ticks_);

    Vec3 eye;
    registry_.each<Player, Position, Velocity, Health>([&](ecs::Entity, const Player& player, const Position& position,
                                                           const Velocity& velocity, const Health& health) {
        if (player.id == viewer) {
            out.self = player.net_id;
            out.heard = player.input.sequence;
            out.velocity = velocity.value;
            out.on_ground = player.on_ground;
            out.ammo = count_byte(player.ammo);
            out.reloading = player.reload_ticks > 0;
            eye = position.value;
        }
        out.team.push_back({player.id, count_byte(health.current), player.down,
                            to_byte(player.revive), count_byte(player.kills),
                            count_byte(player.warnings), count_byte(player.revives)});
        out.characters.push_back({player.net_id, player.id, player.down, carrying(player.id),
                                  position.value, player.input.yaw, player.input.pitch});
    });
    std::sort(out.team.begin(), out.team.end(),
              [](const PlayerStatus& a, const PlayerStatus& b) { return a.id < b.id; });

    float closest = 1e9f;
    registry_.each<Monster, Position, Health>([&](ecs::Entity, const Monster& monster,
                                                  const Position& position, const Health& health) {
        if (monster.target == viewer && monster.action != MonsterAction::dying && hunting()) {
            closest = std::min(closest, math::length(position.value - eye));
        }
        const Sight seen = sight(monster, position.value, viewer);
        if (seen == Sight::hidden) {
            return;
        }
        if (seen == Sight::disguised) {
            out.characters.push_back({monster.net_id, monster.disguise, false, false,
                                      position.value, monster.yaw, 0.0f});
            return;
        }
        out.monsters.push_back(
            {monster.net_id, monster.kind, monster.action, monster.target, seen == Sight::shadow,
             monster.on_ceiling, monster.climbing,
             to_byte(static_cast<float>(health.current) / static_cast<float>(health.maximum)),
             position.value, monster.yaw});
    });
    // In the order of their random names, or a mimic would always be listed last.
    std::sort(out.characters.begin(), out.characters.end(),
              [](const CharacterState& a, const CharacterState& b) { return a.id < b.id; });
    out.pulse = to_byte(1.0f - (closest - 2.0f) / 11.0f);

    registry_.each<Projectile, Position>(
        [&](ecs::Entity, const Projectile& projectile, const Position& position) {
            out.projectiles.push_back({projectile.id, projectile.owner, position.value});
        });
    for (std::size_t i = 0; i < jobs_.size(); ++i) {
        out.jobs.push_back({jobs_[i].position, to_byte(jobs_[i].progress), job_active(i),
                            jobs_[i].carrier});
    }
    for (const AimedEvent& event : events_) {
        if (event.only_for == no_player || event.only_for == viewer) {
            out.events.push_back(event.event);
        }
    }
    return out;
}

}  // namespace sim
