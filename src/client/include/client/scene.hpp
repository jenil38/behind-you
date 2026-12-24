#pragma once

#include <cstdint>
#include <random>
#include <unordered_map>

#include "ecs/registry.hpp"
#include "math/vec3.hpp"
#include "render/box_renderer.hpp"
#include "sim/world.hpp"

namespace client {

// Each player's colour, shared by the 3D view and the HUD.
math::Vec3 player_color(sim::PlayerId id);

// The visible world, kept as entities in the client's own registry. The game
// state is only ever copied in from snapshots; nothing here affects the rules.
class Scene {
public:
    Scene();

    // Matches the entities to the snapshot. `self` is hidden: it is the camera.
    void update(const sim::Snapshot& snapshot, sim::PlayerId self, float seconds);
    void draw(render::BoxRenderer& renderer, const render::Camera& camera, render::Size size,
              bool show_weapon) const;
    // Makes the first-person weapon jump back.
    void kick_weapon() { recoil_ = 1.0f; }

    std::size_t entity_count() const { return registry_.size(); }

private:
    void sync_players(const sim::Snapshot& snapshot, sim::PlayerId self);
    void sync_projectiles(const sim::Snapshot& snapshot);
    void spawn_sparks(math::Vec3 position, math::Vec3 color);
    void move_sparks(float seconds);

    ecs::Registry registry_;
    std::unordered_map<std::uint32_t, ecs::Entity> players_;
    std::unordered_map<std::uint32_t, ecs::Entity> projectiles_;
    std::minstd_rand random_;
    float recoil_ = 0.0f;
};

}  // namespace client
