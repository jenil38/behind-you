#pragma once

#include <array>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "client/sounds.hpp"
#include "render/world_renderer.hpp"
#include "sim/world.hpp"

namespace client {

class KillCam;

// Each player's colour, shared by the world and the screen texts.
render::Rgb player_color(sim::PlayerId id);

// The shapes of everything that moves. Making them takes a few seconds and needs no
// window, so it can happen on other threads meanwhile.
struct Models;
struct ModelsDeleter {
    void operator()(Models* models) const;
};
using ModelsPtr = std::unique_ptr<Models, ModelsDeleter>;
ModelsPtr make_models();

// What the player does this frame, known here before the server has answered.
struct Self {
    float yaw = 0.0f;
    float pitch = 0.0f;
    float turned_x = 0.0f;  // since the last frame
    float turned_y = 0.0f;
    bool trigger = false;
    math::Vec3 position;       // of the body's centre
    bool has_position = false;  // otherwise the snapshot's is used
    const KillCam* kill_cam = nullptr;  // only while it runs
};

// A place on the screen's behalf: where a name or a marker belongs.
struct Label {
    math::Vec3 position;
    sim::PlayerId look = sim::no_player;
    bool down = false;
};

// The visible world. Copies what the snapshots say into its own entities and adds
// everything the rules do not care about: how things move, flash, splash and break.
// Nothing in here can influence the game.
class Stage {
public:
    Stage(render::WorldRenderer& renderer, const Models& models);
    ~Stage();
    Stage(const Stage&) = delete;
    Stage& operator=(const Stage&) = delete;

    void clear();
    void update(const sim::Snapshot& view, std::span<const sim::Event> events, const Self& self, float seconds);

    const render::Scene& scene() const;
    render::Scene& scene();
    std::vector<Cue> take_cues();
    // 0 to 1: how much of a fight is going on.
    float heat() const;
    // Everybody who looks like a teammate.
    const std::vector<Label>& labels() const;
    // Of the last blow, seen by the player: 0 ahead, positive to the left.
    float struck_from() const;
    float struck_strength() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace client
