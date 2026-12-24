#include "client/scene.hpp"

#include <algorithm>
#include <vector>

#include "sim/arena.hpp"

namespace client {
namespace {

using math::Mat4;
using math::Vec3;

struct Transform {
    Vec3 position;
    float yaw = 0.0f;
    float pitch = 0.0f;
};
struct Box {
    Vec3 size;
    render::Material material;
};
struct Avatar {  // drawn as several boxes
    Vec3 color;
};
struct Spark {
    Vec3 velocity;
    float seconds_left = 0.0f;
};

render::Material surface_material(sim::Surface surface) {
    switch (surface) {
        case sim::Surface::floor: return {{0.10f, 0.12f, 0.16f}, 0.0f, 1.0f};
        case sim::Surface::wall: return {{0.21f, 0.25f, 0.33f}, 0.0f, 0.35f};
        case sim::Surface::platform: return {{0.16f, 0.30f, 0.34f}, 0.0f, 0.6f};
        case sim::Surface::crate: return {{0.45f, 0.27f, 0.12f}, 0.0f, 0.0f};
    }
    return {};
}

void draw_avatar(render::BoxRenderer& renderer, const Transform& t, const Avatar& avatar) {
    // Offsets are from the player's centre; the body turns, only the head and
    // weapon tilt.
    const Mat4 body = math::translation(t.position) * math::rotation_y(t.yaw);
    const Mat4 head = body * math::translation({0, sim::eye_height, 0}) * math::rotation_x(t.pitch);
    const auto part = [&](const Mat4& parent, Vec3 offset, Vec3 size, render::Material material) {
        renderer.draw(parent * math::translation(offset) * math::scaling(size), material);
    };
    const render::Material suit{avatar.color};
    const render::Material dark{{0.05f, 0.05f, 0.06f}};
    part(body, {-0.17f, -0.55f, 0}, {0.22f, 0.70f, 0.28f}, dark);
    part(body, {0.17f, -0.55f, 0}, {0.22f, 0.70f, 0.28f}, dark);
    part(body, {0, 0.13f, 0}, {0.70f, 0.68f, 0.38f}, suit);
    part(head, {0, 0, 0}, {0.36f, 0.36f, 0.36f}, suit);
    part(head, {0, 0.02f, -0.16f}, {0.30f, 0.10f, 0.08f}, {{0.75f, 0.95f, 1.0f}, 0.9f});
    part(head, {0.30f, -0.32f, -0.35f}, {0.09f, 0.13f, 0.60f}, dark);
}

}  // namespace

Vec3 player_color(sim::PlayerId id) {
    switch (id) {
        case 1: return {0.90f, 0.22f, 0.16f};
        case 2: return {0.12f, 0.48f, 0.95f};
        case 3: return {0.20f, 0.75f, 0.28f};
        case 4: return {0.95f, 0.68f, 0.10f};
        default: return {0.70f, 0.70f, 0.70f};
    }
}

Scene::Scene() {
    for (const sim::ArenaBox& box : sim::arena_boxes()) {
        const ecs::Entity entity = registry_.create();
        registry_.add(entity, Transform{box.box.center});
        registry_.add(entity, Box{box.box.half * 2.0f, surface_material(box.surface)});
    }
}

void Scene::update(const sim::Snapshot& snapshot, sim::PlayerId self, float seconds) {
    sync_players(snapshot, self);
    sync_projectiles(snapshot);
    move_sparks(seconds);
    recoil_ = std::max(0.0f, recoil_ - seconds * 8.0f);
}

void Scene::sync_players(const sim::Snapshot& snapshot, sim::PlayerId self) {
    std::unordered_map<std::uint32_t, ecs::Entity> current;
    for (const sim::PlayerState& player : snapshot.players) {
        if (player.id == self || player.health == 0) {
            continue;
        }
        const auto known = players_.find(player.id);
        const ecs::Entity entity = known != players_.end() ? known->second : registry_.create();
        registry_.add(entity, Transform{player.position, player.yaw, player.pitch});
        registry_.add(entity, Avatar{player_color(player.id)});
        current[player.id] = entity;
    }
    for (const auto& [id, entity] : players_) {
        if (!current.contains(id)) {
            const Vec3 where = registry_.get<Transform>(entity).position;
            registry_.destroy(entity);
            for (int i = 0; i < 4; ++i) {
                spawn_sparks(where, player_color(static_cast<sim::PlayerId>(id)));
            }
        }
    }
    players_ = std::move(current);
}

void Scene::sync_projectiles(const sim::Snapshot& snapshot) {
    std::unordered_map<std::uint32_t, ecs::Entity> current;
    for (const sim::ProjectileState& projectile : snapshot.projectiles) {
        const auto known = projectiles_.find(projectile.id);
        const ecs::Entity entity =
            known != projectiles_.end() ? known->second : registry_.create();
        const Vec3 color = player_color(projectile.owner) * 0.7f + Vec3{0.35f, 0.35f, 0.35f};
        registry_.add(entity, Transform{projectile.position});
        registry_.add(entity, Box{{0.16f, 0.16f, 0.16f}, {color, 1.0f}});
        current[projectile.id] = entity;
    }
    for (const auto& [id, entity] : projectiles_) {
        if (!current.contains(id)) {
            const Vec3 where = registry_.get<Transform>(entity).position;
            const Vec3 color = registry_.get<Box>(entity).material.color;
            registry_.destroy(entity);
            spawn_sparks(where, color);
        }
    }
    projectiles_ = std::move(current);
}

void Scene::spawn_sparks(Vec3 position, Vec3 color) {
    std::uniform_real_distribution<float> spread(-1.0f, 1.0f);
    for (int i = 0; i < 6; ++i) {
        const ecs::Entity entity = registry_.create();
        const float yaw = spread(random_) * math::pi;
        registry_.add(entity, Transform{position, yaw});
        registry_.add(entity, Box{{0.07f, 0.07f, 0.07f}, {color, 1.0f}});
        const Vec3 velocity{spread(random_) * 4, 2 + spread(random_) * 2, spread(random_) * 4};
        registry_.add(entity, Spark{velocity, 0.4f + spread(random_) * 0.15f});
    }
}

void Scene::move_sparks(float seconds) {
    std::vector<ecs::Entity> finished;
    registry_.each<Spark, Transform>([&](ecs::Entity entity, Spark& spark, Transform& transform) {
        spark.velocity.y -= 12.0f * seconds;
        transform.position += spark.velocity * seconds;
        spark.seconds_left -= seconds;
        if (spark.seconds_left <= 0.0f) {
            finished.push_back(entity);
        }
    });
    for (const ecs::Entity entity : finished) {
        registry_.destroy(entity);
    }
}

void Scene::draw(render::BoxRenderer& renderer, const render::Camera& camera, render::Size size,
                 bool show_weapon) const {
    renderer.begin(size, camera);
    registry_.each<Box, Transform>([&](ecs::Entity, const Box& box, const Transform& transform) {
        // Our own shots start at the eye; skip anything that would fill the view.
        if (math::length(transform.position - camera.position) < 0.8f) {
            return;
        }
        renderer.draw(math::translation(transform.position) * math::rotation_y(transform.yaw) *
                          math::scaling(box.size),
                      box.material);
    });
    registry_.each<Avatar, Transform>(
        [&](ecs::Entity, const Avatar& avatar, const Transform& transform) {
            draw_avatar(renderer, transform, avatar);
        });

    if (show_weapon) {
        renderer.clear_depth();  // so it never pokes into a wall
        const Mat4 hand = math::translation(camera.position) * math::rotation_y(camera.yaw) *
                          math::rotation_x(camera.pitch) *
                          math::translation({0.24f, -0.21f, -0.62f + recoil_ * 0.09f}) *
                          math::rotation_x(recoil_ * 0.10f);
        renderer.draw(hand * math::scaling({0.05f, 0.07f, 0.38f}), {{0.10f, 0.11f, 0.13f}});
        renderer.draw(hand * math::translation({0, 0.042f, -0.03f}) *
                          math::scaling({0.016f, 0.016f, 0.28f}),
                      {{0.35f, 0.85f, 1.0f}, 0.8f});
        renderer.draw(hand * math::translation({0, -0.08f, 0.11f}) *
                          math::scaling({0.04f, 0.12f, 0.06f}),
                      {{0.07f, 0.07f, 0.08f}});
    }
}

}  // namespace client
