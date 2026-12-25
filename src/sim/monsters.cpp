// The systems that act for monsters. Each one hunts a single player and picks a
// new one after it has struck, so nobody stays safe or in danger for long.

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "sim/components.hpp"
#include "sim/world.hpp"

namespace sim {
namespace {

using math::Vec3;

constexpr int seconds(float s) { return static_cast<int>(s * ticks_per_second); }

struct Kind {
    Vec3 half;
    int health;
    float speed;
    float reach;  // between centres
    int damage;
    int wind_up;  // ticks of warning before the blow
    int recover;
};
// In the order of MonsterKind.
constexpr std::array<Kind, monster_kinds> kinds{{
    {{0.35f, 0.90f, 0.35f}, 108, 3.7f, 1.5f, 34, seconds(0.55f), seconds(0.9f)},
    {{0.50f, 0.35f, 0.50f}, 72, 4.7f, 5.0f, 28, seconds(0.45f), seconds(0.8f)},
    {player_half, 120, 4.3f, 1.4f, 45, seconds(0.35f), seconds(1.1f)},
    {{0.75f, 1.45f, 0.75f}, 1700, 3.6f, 2.6f, 50, seconds(0.70f), seconds(0.8f)},
}};
const Kind& stats(MonsterKind kind) { return kinds[static_cast<std::size_t>(kind)]; }

constexpr float gravity = 17.0f;
constexpr float climb_speed = 3.0f;
constexpr float turn_speed = 7.0f;  // radians per second
constexpr float rush_factor = 1.5f;
constexpr float charge_speed = 11.5f;
constexpr int charge_time = seconds(1.3f);
constexpr int stun_after_crash = seconds(2.2f);
constexpr int stun_from_pain = seconds(0.55f);
constexpr int dying_time = seconds(1.6f);
constexpr int reveal_time = seconds(2.5f);
// Longer than the kill-cam itself, to find one's feet again afterwards.
constexpr int kill_cam_safety = seconds(kill_cam_seconds + 0.8f);
constexpr int kill_cam_interval = seconds(20.0f);
constexpr int path_interval = 12;
constexpr float safe_spawn_distance = 11.0f;
constexpr float far_spawn_distance = 32.0f;  // from here it would take too long to arrive
constexpr int max_monsters = 12;

float flat_distance(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
float yaw_towards(Vec3 from, Vec3 to) { return std::atan2(from.x - to.x, from.z - to.z); }

}  // namespace

struct World::Mind {
    Monster& self;
    Vec3& position;  // centre
    const Kind& kind;
    ecs::Entity prey;
    Vec3 prey_position;
    float prey_yaw = 0.0f;

    float feet() const { return position.y - kind.half.y; }
    void turn_to(Vec3 point, float dt) {
        const float wanted = yaw_towards(position, point);
        const float most = turn_speed * dt;
        self.yaw = math::wrap_angle(
            self.yaw + std::clamp(math::wrap_angle(wanted - self.yaw), -most, most));
    }
    void begin(MonsterAction action, int ticks = 0) {
        self.action = action;
        self.action_ticks = ticks;
    }
};

int World::monster_count() const {
    int count = 0;
    registry_.each<Monster>([&](ecs::Entity, const Monster& monster) {
        count += monster.action != MonsterAction::dying;
    });
    return count;
}

bool World::boss_alive() const {
    bool found = false;
    registry_.each<Monster>([&](ecs::Entity, const Monster& monster) {
        found |= monster.kind == MonsterKind::warden && monster.action != MonsterAction::dying;
    });
    return found;
}

// --- Arriving --------------------------------------------------------------

void World::spawn_monsters() {
    for (; boss_calls_ > 0; --boss_calls_) {
        for (int i = 0; i < std::max(1, player_count() - 1); ++i) {
            spawn(MonsterKind::stalker, find_spawn());
        }
    }
    if (--spawn_ticks_ > 0) {
        return;
    }
    const int players = player_count();
    const int danger = level().danger;
    int limit = players + danger * (players - 1) / 2 + round_;
    if (phase_ == Phase::leaving) limit += 2;
    if (phase_ == Phase::boss) limit = players - 1 + round_;
    if (monster_count() >= std::min(limit, max_monsters)) {
        spawn_ticks_ = seconds(1.0f);
        return;
    }

    // Every level brings in something new, once its first task is done.
    int mimics = 0;
    registry_.each<Monster>([&](ecs::Entity, const Monster& monster) {
        mimics += monster.kind == MonsterKind::mimic && monster.action != MonsterAction::dying;
    });
    const bool started = jobs_done() > 0;
    const float dice = random(0.0f, 1.0f);
    MonsterKind kind = MonsterKind::stalker;
    if ((danger > 0 || round_ > 0 || started) && dice < 0.35f) {
        kind = MonsterKind::crawler;
    } else if ((danger > 1 || round_ > 0 || (danger == 1 && started)) && dice > 0.68f &&
               mimics < players / 2) {
        kind = MonsterKind::mimic;
    }
    spawn(kind, find_spawn());

    // More often in later levels, and as a level goes on.
    const float haste = static_cast<float>(danger) + static_cast<float>(round_) +
                        1.5f * static_cast<float>(jobs_done()) / static_cast<float>(jobs_.size());
    const float pause = 13.0f / (1.0f + 0.35f * haste) / static_cast<float>(players);
    spawn_ticks_ = seconds(std::max(0.8f, pause * random(0.7f, 1.3f)));
}

Vec3 World::find_spawn() {
    const std::vector<Vec3>& spots = level().monster_spawns;
    const auto start = static_cast<std::size_t>(random(0.0f, static_cast<float>(spots.size()) - 0.01f));
    Vec3 fallback = spots[start];
    std::optional<Vec3> distant;
    float distant_by = std::numeric_limits<float>::max();
    float furthest = -1.0f;
    for (std::size_t i = 0; i < spots.size(); ++i) {
        const Vec3 spot = spots[(start + i) % spots.size()];
        float nearest = std::numeric_limits<float>::max();
        bool watched = false;
        registry_.each<Player, Position>([&](ecs::Entity, const Player& player, const Position& p) {
            if (!player.down) {
                nearest = std::min(nearest, flat_distance(p.value, spot));
                watched |= clear_line(level(), p.value + Vec3{0.0f, eye_height, 0.0f},
                                      spot + Vec3{0.0f, 1.2f, 0.0f});
            }
        });
        if (nearest > safe_spawn_distance && !watched) {
            if (nearest < far_spawn_distance) {
                return spot;  // out of nowhere, but never in plain view
            }
            if (nearest < distant_by) {
                distant_by = nearest;
                distant = spot;
            }
        }
        if (nearest > furthest) {
            furthest = nearest;
            fallback = spot;
        }
    }
    return distant.value_or(fallback);
}

ecs::Entity World::spawn(MonsterKind kind, Vec3 feet) {
    const Kind& kin = stats(kind);
    float health = static_cast<float>(kin.health) * (1.0f + 0.2f * static_cast<float>(round_));
    if (kind == MonsterKind::warden) {
        health *= static_cast<float>(player_count());
    }
    Monster monster{.kind = kind, .net_id = new_net_id()};
    hunt_player(monster, choose_target(no_player));
    monster.patience = seconds(9.0f);
    monster.on_ceiling = kind == MonsterKind::crawler && level().ceiling > 0.0f &&
                         nav().ceiling.can_stand(feet);
    monster.yaw = yaw_towards(feet, {});
    Vec3 center = feet + Vec3{0.0f, kin.half.y, 0.0f};
    if (monster.on_ceiling) {
        center.y = level().ceiling - kin.half.y;
    }
    const ecs::Entity entity = registry_.create();
    registry_.add(entity, monster);
    registry_.add(entity, Position{center});
    registry_.add(entity, Collider{kin.half});
    registry_.add(entity, Health{static_cast<int>(health), static_cast<int>(health)});
    return entity;
}

// --- Choosing and finding prey ---------------------------------------------

PlayerId World::choose_target(PlayerId except) {
    std::array<int, max_players> hunters{};
    registry_.each<Monster>([&](ecs::Entity, const Monster& monster) {
        if (monster.target != no_player && monster.action != MonsterAction::dying) {
            ++hunters[monster.target - 1u];
        }
    });
    const auto start = static_cast<unsigned>(random_()) % max_players;
    PlayerId best = no_player;
    int fewest = std::numeric_limits<int>::max();
    for (unsigned i = 0; i < max_players; ++i) {
        const unsigned slot = (start + i) % max_players;
        const auto id = static_cast<PlayerId>(slot + 1);
        if (standing(id) && id != except && hunters[slot] < fewest) {
            fewest = hunters[slot];
            best = id;
        }
    }
    return best == no_player && standing(except) ? except : best;
}

void World::hunt_player(Monster& monster, PlayerId target) {
    monster.target = target;
    monster.disguise = no_player;
    monster.revealed_ticks = 0;
    const Position* prey = registry_.find<Position>(entity_of(target));
    if (monster.kind != MonsterKind::mimic || !prey) {
        return;
    }
    // Poses as whichever teammate the target has least chance of seeing right now.
    float furthest = -1.0f;
    registry_.each<Player, Position>([&](ecs::Entity, const Player& player, const Position& at) {
        const float distance = flat_distance(at.value, prey->value);
        if (player.id != target && distance > furthest) {
            furthest = distance;
            monster.disguise = player.id;
        }
    });
}

void World::update_paths() {
    std::array<std::array<bool, 4>, max_players> wanted{};  // walk, climb, ceiling, wide
    registry_.each<Monster>([&](ecs::Entity, const Monster& monster) {
        if (monster.target == no_player) {
            return;
        }
        std::array<bool, 4>& needs = wanted[monster.target - 1u];
        switch (monster.kind) {
            case MonsterKind::crawler:
                needs[1] = true;
                needs[2] = level().ceiling > 0.0f;
                break;
            case MonsterKind::warden: needs[3] = true; break;
            default: needs[0] = true;
        }
    });
    for (std::size_t slot = 0; slot < max_players; ++slot) {
        const Position* prey = registry_.find<Position>(players_[slot]);
        if (!prey) {
            continue;
        }
        // A few times a second is plenty, and players take turns.
        const bool due = tick_ % path_interval == slot * (path_interval / max_players);
        const auto refresh = [&](bool needed, const NavGrid& grid, float climb, NavGrid::Field& field) {
            if (needed && (due || field.cost.empty())) {
                grid.flood(prey->value, climb, field);
            }
        };
        refresh(wanted[slot][0], nav().floor, 50.0f, paths_[slot].walk);
        refresh(wanted[slot][1], nav().floor, 1.0f, paths_[slot].climb);
        refresh(wanted[slot][2], nav().ceiling, 1.0f, paths_[slot].ceiling);
        refresh(wanted[slot][3], nav().wide, 50.0f, paths_[slot].wide);
    }
}

// --- Acting ----------------------------------------------------------------

void World::move_monsters(float dt) {
    struct Body {
        const Monster* monster;
        Vec3* position;
        float radius;
    };
    std::vector<Body> bodies;
    std::vector<ecs::Entity> gone;
    registry_.each<Monster, Position>([&](ecs::Entity entity, Monster& monster, Position& position) {
        Mind mind{monster, position.value, stats(monster.kind)};
        if (monster.action == MonsterAction::dying) {
            // Whatever was climbing or flying comes down.
            const float ground = nav().floor.height_at(position.value);
            if (mind.feet() > ground) {
                position.value.y = std::max(ground + mind.kind.half.y, position.value.y - 6.0f * dt);
            }
            if (--monster.action_ticks <= 0) {
                gone.push_back(entity);
            }
            return;
        }
        if (!hunting()) {
            return;
        }
        if (!standing(monster.target)) {
            hunt_player(monster, choose_target(no_player));
        }
        mind.prey = entity_of(monster.target);
        if (const Position* prey = registry_.find<Position>(mind.prey)) {
            mind.prey_position = prey->value;
            mind.prey_yaw = registry_.get<Player>(mind.prey).input.yaw;
            act(mind, dt);
        }
        bodies.push_back({&monster, &position.value, mind.kind.half.x});
    });

    // Nobody stands inside somebody else.
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        for (std::size_t j = i + 1; j < bodies.size(); ++j) {
            Body& a = bodies[i];
            Body& b = bodies[j];
            const float room = a.radius + b.radius + 0.25f;
            const float gap = flat_distance(*a.position, *b.position);
            if (a.monster->on_ceiling != b.monster->on_ceiling || gap >= room || gap < 1e-4f) {
                continue;
            }
            const Vec3 apart{(a.position->x - b.position->x) / gap, 0.0f,
                             (a.position->z - b.position->z) / gap};
            for (Body* body : {&a, &b}) {
                const Vec3 moved =
                    *body->position + apart * ((room - gap) * (body == &a ? 0.15f : -0.15f));
                if (std::abs(nav().floor.height_at(moved) - nav().floor.height_at(*body->position)) <
                    0.3f) {
                    *body->position = moved;
                }
            }
        }
    }
    for (const ecs::Entity entity : gone) {
        registry_.destroy(entity);
    }
}

void World::act(Mind& mind, float dt) {
    Monster& self = mind.self;
    self.revealed_ticks = std::max(0, self.revealed_ticks - 1);
    self.action_ticks = std::max(0, self.action_ticks - 1);
    if (tick_ % 3 == 0) {
        self.pain = std::max(0, self.pain - 1);
    }
    if (self.kind == MonsterKind::warden && --self.patience <= 0 &&
        (self.action == MonsterAction::hunting || self.action == MonsterAction::recovering)) {
        // The boss turns to someone else, who can suddenly not see it any more.
        self.patience = seconds(random(7.0f, 10.0f));
        hunt_player(self, choose_target(self.target));
        emit(EventKind::roar, self.target, mind.position);
        return;
    }
    switch (self.action) {
        case MonsterAction::hunting:
        case MonsterAction::rushing:
            approach(mind, dt);
            break;
        case MonsterAction::winding_up:
            mind.turn_to(mind.prey_position, dt);
            if (self.action_ticks == 0) {
                strike(mind);
            }
            break;
        case MonsterAction::leaping: fly(mind, dt); break;
        case MonsterAction::charging: charge(mind, dt); break;
        case MonsterAction::recovering:
        case MonsterAction::stunned:
            if (self.action_ticks == 0) {
                mind.begin(MonsterAction::hunting);
            }
            break;
        case MonsterAction::dying: break;
    }
}

void World::approach(Mind& mind, float dt) {
    Monster& self = mind.self;
    const float distance = flat_distance(mind.position, mind.prey_position);
    const float height = std::abs(mind.position.y - mind.prey_position.y);
    const bool sees = clear_line(level(), mind.position, mind.prey_position);
    const bool in_reach = sees && distance < mind.kind.reach &&
                          (self.kind == MonsterKind::crawler || height < 1.5f);
    if (in_reach && !self.climbing) {
        mind.begin(MonsterAction::winding_up, mind.kind.wind_up);
        return;
    }

    float speed = mind.kind.speed * (1.0f + 0.06f * static_cast<float>(round_));
    self.action = MonsterAction::hunting;
    if (self.kind == MonsterKind::stalker && sees && distance < 7.0f && height < 1.0f) {
        const Vec3 facing = math::look_direction(mind.prey_yaw, 0.0f);
        const Vec3 away = math::normalize({mind.position.x - mind.prey_position.x, 0.0f,
                                           mind.position.z - mind.prey_position.z});
        if (math::dot(facing, away) > 0.2f) {
            // Creep round to the back first, by the shorter way.
            const float side = math::dot(math::right_direction(mind.prey_yaw), away) > 0 ? 1.0f : -1.0f;
            const Vec3 around = Vec3{-away.z, 0.0f, away.x} * (side * speed * dt) +
                                away * ((4.5f - distance) * 0.8f * dt);
            const Vec3 next = mind.position + around;
            if (std::abs(nav().floor.height_at(next) - mind.feet()) < 0.4f) {
                mind.position.x = next.x;
                mind.position.z = next.z;
                mind.turn_to(mind.prey_position, dt);
                return;
            }
        } else {
            self.action = MonsterAction::rushing;
            speed *= rush_factor;
        }
    }
    if (self.kind == MonsterKind::warden && sees && distance > 6.0f && distance < 17.0f &&
        self.patience % seconds(3.0f) == 0) {
        self.velocity = math::normalize({mind.prey_position.x - mind.position.x, 0.0f,
                                         mind.prey_position.z - mind.position.z}) *
                        charge_speed;
        mind.begin(MonsterAction::winding_up, mind.kind.wind_up);
        return;
    }
    if (self.kind == MonsterKind::crawler && !self.on_ceiling && level().ceiling > 0.0f &&
        distance > 7.0f && nav().ceiling.can_stand(mind.position)) {
        self.velocity = {0.0f, 12.5f, 0.0f};  // back up to where nobody looks
        mind.begin(MonsterAction::leaping);
        return;
    }
    advance(mind, speed, dt);
}

void World::advance(Mind& mind, float speed, float dt) {
    Monster& self = mind.self;
    const Paths& paths = paths_[self.target - 1u];
    const bool boss = self.kind == MonsterKind::warden;
    const NavGrid& grid = self.on_ceiling ? nav().ceiling : boss ? nav().wide : nav().floor;
    const NavGrid::Field& field = self.on_ceiling                       ? paths.ceiling
                                  : boss                                ? paths.wide
                                  : self.kind == MonsterKind::crawler   ? paths.climb
                                                                        : paths.walk;
    Vec3 goal = grid.next_point(field, mind.position);
    if (flat_distance(mind.position, mind.prey_position) < 1.2f) {
        goal = {mind.prey_position.x, mind.feet(), mind.prey_position.z};
    }
    mind.turn_to(goal, dt);

    self.climbing = !self.on_ceiling && goal.y > mind.feet() + 0.5f;
    if (self.climbing) {
        mind.position.y += std::min(climb_speed * dt, goal.y - mind.feet());
        return;
    }
    const float distance = flat_distance(mind.position, goal);
    const float travel = std::min(speed * dt, distance);
    if (distance > 1e-4f) {
        mind.position.x += (goal.x - mind.position.x) / distance * travel;
        mind.position.z += (goal.z - mind.position.z) / distance * travel;
    }
    const float feet = mind.feet();
    if (!self.on_ceiling) {
        // Stand on the ground, but stay up while crossing onto something higher.
        const float ground = grid.height_at(mind.position);
        const float support = std::max(ground < 100.0f ? ground : feet, std::min(goal.y, feet));
        const float change = std::clamp(support - feet, -7.0f * dt, 3.0f * dt);
        mind.position.y += change;
    }

    self.stride += travel;
    if (self.on_ceiling && self.stride > 1.7f) {
        self.stride = 0.0f;
        emit(EventKind::drip, no_player, mind.position);
    } else if (!self.on_ceiling && self.stride > 0.8f) {
        self.stride = 0.0f;
        if (feet < level().water) {
            emit(EventKind::ripple, no_player, {mind.position.x, level().water, mind.position.z});
        }
    }
}

void World::fly(Mind& mind, float dt) {
    Monster& self = mind.self;
    self.velocity.y -= gravity * dt;
    Vec3 next = mind.position + self.velocity * dt;
    const float feet = next.y - mind.kind.half.y;
    if (nav().floor.height_at(next) > feet + 0.3f) {
        // Something is in the way: drop down in front of it.
        next.x = mind.position.x;
        next.z = mind.position.z;
        self.velocity.x = self.velocity.z = 0.0f;
    }
    mind.position = next;
    if (level().ceiling > 0.0f && self.velocity.y > 0.0f &&
        next.y + mind.kind.half.y >= level().ceiling) {
        mind.position.y = level().ceiling - mind.kind.half.y;
        self.on_ceiling = true;
        mind.begin(MonsterAction::hunting);
        return;
    }
    const bool attacking = self.velocity.x != 0.0f || self.velocity.z != 0.0f;
    if (attacking && flat_distance(next, mind.prey_position) < 0.95f &&
        std::abs(next.y - mind.prey_position.y) < 1.3f) {
        hurt_player(mind.prey, mind.kind.damage, mind.position);
        self.velocity = {};
        mind.begin(MonsterAction::recovering, mind.kind.recover);
        if (standing_count() > 1) {
            hunt_player(self, choose_target(self.target));
        }
        // Falls through to the ground check while recovering in later ticks.
    }
    const float ground = nav().floor.height_at(mind.position);
    if (self.velocity.y <= 0.0f && mind.feet() <= ground) {
        mind.position.y = ground + mind.kind.half.y;
        if (level().water > ground) {
            emit(EventKind::ripple, no_player, {mind.position.x, level().water, mind.position.z});
        }
        if (self.action == MonsterAction::leaping) {
            mind.begin(MonsterAction::recovering, mind.kind.recover);
        }
    }
}

void World::charge(Mind& mind, float dt) {
    Monster& self = mind.self;
    const Vec3 next = mind.position + self.velocity * dt;
    if (std::abs(nav().wide.height_at(next) - mind.feet()) > 0.4f) {
        // Straight into something solid: everybody's chance.
        self.velocity = {};
        mind.begin(MonsterAction::stunned, stun_after_crash);
        return;
    }
    mind.position = next;
    // Nobody in its way is spared, not only the one it is after.
    std::vector<ecs::Entity> run_over;
    registry_.each<Player, Position>([&](ecs::Entity entity, const Player& player, const Position& p) {
        if (!player.down && flat_distance(p.value, next) < 1.25f) {
            run_over.push_back(entity);
        }
    });
    for (const ecs::Entity entity : run_over) {
        hurt_player(entity, mind.kind.damage, mind.position);
    }
    if (!run_over.empty() || self.action_ticks == 0) {
        self.velocity = {};
        mind.begin(MonsterAction::recovering, mind.kind.recover);
    }
}

void World::strike(Mind& mind) {
    Monster& self = mind.self;
    if (self.kind == MonsterKind::crawler) {
        // A leap that lands where the prey is now: sidestepping it works.
        const Vec3 to = mind.prey_position - mind.position;
        const float flat = std::hypot(to.x, to.z);
        const float time = self.on_ceiling ? 0.5f : std::clamp(flat / 9.0f, 0.35f, 0.7f);
        self.velocity = {to.x / time, to.y / time + 0.5f * gravity * time, to.z / time};
        if (flat < 0.05f) {
            self.velocity.x = 0.05f;  // straight down still counts as an attack
        }
        self.on_ceiling = false;
        mind.begin(MonsterAction::leaping);
        return;
    }
    if (self.kind == MonsterKind::warden && math::length(self.velocity) > 1.0f) {
        mind.begin(MonsterAction::charging, charge_time);
        return;
    }
    const bool hit = flat_distance(mind.position, mind.prey_position) < mind.kind.reach * 1.2f &&
                     std::abs(mind.position.y - mind.prey_position.y) < 1.6f &&
                     clear_line(level(), mind.position, mind.prey_position);
    mind.begin(MonsterAction::recovering, mind.kind.recover);
    if (!hit) {
        return;
    }
    hurt_player(mind.prey, mind.kind.damage + 3 * round_, mind.position);
    self.revealed_ticks = reveal_time;
    // Having struck, it turns on someone else: the victim can see it now, and may
    // return the favour of a warning.
    if (self.kind != MonsterKind::warden && standing_count() > 1) {
        hunt_player(self, choose_target(self.target));
    }
}

void World::hurt_monster(ecs::Entity entity, int damage, PlayerId attacker) {
    Monster& monster = registry_.get<Monster>(entity);
    Health& health = registry_.get<Health>(entity);
    if (monster.action == MonsterAction::dying) {
        return;  // a second shot landed in the same tick
    }
    const int before = health.current;
    health.current = std::max(0, health.current - damage);
    monster.revealed_ticks = std::max(monster.revealed_ticks, reveal_time);
    if (monster.kind == MonsterKind::warden) {
        // Calls for help at two thirds and at one third.
        for (const int third : {1, 2}) {
            const int mark = health.maximum * third / 3;
            boss_calls_ += before > mark && health.current <= mark;
        }
    } else {
        monster.pain += damage;
        if (monster.pain >= health.maximum / 3 && monster.action != MonsterAction::leaping) {
            // Enough hits in a row stop an attack: how teammates save each other.
            monster.pain = 0;
            monster.action = MonsterAction::stunned;
            monster.action_ticks = stun_from_pain;
        }
    }
    if (health.current == 0) {
        monster.action = MonsterAction::dying;
        monster.action_ticks = dying_time;
        monster.on_ceiling = false;
        monster.climbing = false;
        if (Player* player = registry_.find<Player>(entity_of(attacker))) {
            ++player->kills;
            if (attacker == monster.target && !player->down && player->kill_cam_pause == 0) {
                // The one moment to see plainly what was behind you. It is only seen by the
                // killer, and the game goes on meanwhile, so nothing may hurt them.
                player->kill_cam_pause = kill_cam_interval;
                player->safe_ticks = kill_cam_safety;
                emit(EventKind::kill_cam, attacker, registry_.get<Position>(entity).value, attacker);
            }
        }
    }
}

}  // namespace sim
