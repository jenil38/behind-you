#pragma once

#include <optional>
#include <string>

#include "bot/brain.hpp"
#include "client/hud.hpp"
#include "client/stage.hpp"
#include "client_core/kill_cam.hpp"
#include "client_core/net_client.hpp"
#include "client_core/predictor.hpp"
#include "client_core/snapshot_buffer.hpp"
#include "render/window.hpp"

namespace client {

// One stay in a game, from connecting to leaving: turns keys into inputs, and what
// the server says into something to look at.
class Session {
public:
    // Throws net::NetError if nobody answers there.
    Session(const std::string& host, std::uint16_t port, const std::string& name) : net_(host, port, name) {}

    // `turn` is how far the player looks around for each pixel of the mouse.
    void update(render::Window& window, float turn, float seconds);
    // From now on a computer player decides, to watch or to record.
    void hand_over(std::uint32_t seed) { brain_.emplace(seed); }

    bool closed() const { return net_.status() == NetClient::Status::closed; }
    const std::string& close_reason() const { return net_.close_reason(); }
    // Empty until the first word from the server.
    const std::optional<sim::Snapshot>& view() const { return view_; }
    const KillCam& kill_cam() const { return kill_cam_; }

    // Passes everything on to what is seen and heard.
    void show(Stage& stage, float seconds);
    void show(Hud& hud, render::Overlay& overlay, const Stage& stage, render::Size size, bool playing, const std::string& invitation, float seconds);

private:
    void receive();
    void look_around(render::Window& window, float turn);
    void read_keys(const render::Window& window);
    void stand_still(render::Window& window);
    void begin_kill_cam(math::Vec3 where);
    void tick();

    NetClient net_;
    SnapshotBuffer buffer_;
    Predictor predictor_;
    KillCam kill_cam_;
    std::optional<sim::Snapshot> view_;
    std::vector<sim::Event> events_;
    std::optional<bot::Brain> brain_;
    sim::PlayerInput thought_;
    float yaw_ = 0.0f;
    float pitch_ = 0.0f;
    float turned_x_ = 0.0f;
    float turned_y_ = 0.0f;
    std::uint16_t buttons_ = 0;  // seen since the last input was sent
    std::uint32_t sequence_ = 0;
    double since_input_ = 0.0;
    bool trigger_ready_ = false;
    bool trigger_ = false;
    bool jump_ready_ = true;
    int seen_level_ = -1;
    sim::Phase seen_phase_ = sim::Phase::waiting;
};

}  // namespace client
