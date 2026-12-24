#include <algorithm>
#include <charconv>
#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

#include "client/hud.hpp"
#include "client/scene.hpp"
#include "client_core/net_client.hpp"
#include "client_core/snapshot_buffer.hpp"
#include "render/box_renderer.hpp"
#include "render/overlay.hpp"
#include "render/window.hpp"

namespace {

constexpr float mouse_sensitivity = 0.0022f;  // radians per pixel
constexpr float max_pitch = 1.55f;
constexpr double input_interval = 1.0 / sim::ticks_per_second;

struct Address {
    std::string host = "127.0.0.1";
    std::uint16_t port = net::default_port;
};

// One stay on a server, from connecting to disconnecting.
class Session {
public:
    Session(const Address& address, const std::string& name)
        : net_(address.host, address.port, name) {}

    bool closed() const { return net_.status() == client::NetClient::Status::closed; }
    const std::string& close_reason() const { return net_.close_reason(); }

    void frame(render::Window& window, render::BoxRenderer& boxes, render::Overlay& overlay,
               float seconds) {
        look_around(window);
        receive();
        buffer_.advance(seconds);
        const auto view = buffer_.sample();
        if (view) {
            follow_self(*view);
        }
        send_input(window, seconds);
        if (!view) {
            return;
        }
        const auto name_of = [this](sim::PlayerId id) { return net_.name_of(id); };
        scene_.update(*view, net_.player_id(), seconds);
        hud_.update(seconds);
        scene_.draw(boxes, camera_, window.framebuffer_size(),
                    alive_ && view->phase != sim::Phase::finished);
        hud_.draw(overlay, window.framebuffer_size(), *view, net_.player_id(), name_of,
                  window.cursor_captured());
    }

private:
    void look_around(render::Window& window) {
        // Turning is immediate; only the position waits for the server.
        const render::MouseDelta mouse = window.take_mouse_delta();
        camera_.yaw = math::wrap_angle(camera_.yaw - mouse.x * mouse_sensitivity);
        camera_.pitch =
            std::clamp(camera_.pitch - mouse.y * mouse_sensitivity, -max_pitch, max_pitch);
    }

    void receive() {
        net_.poll();
        for (sim::Snapshot& snapshot : net_.take_snapshots()) {
            buffer_.push(std::move(snapshot));
        }
        for (const sim::HitEvent& hit : net_.take_hits()) {
            hud_.on_hit(hit, net_.player_id(),
                        [this](sim::PlayerId id) { return net_.name_of(id); });
        }
    }

    void follow_self(const sim::Snapshot& view) {
        for (const sim::PlayerState& player : view.players) {
            if (player.id != net_.player_id()) {
                continue;
            }
            const bool alive = player.health > 0;
            const math::Vec3 eye = player.position + math::Vec3{0, sim::eye_height, 0};
            const bool moved_far = math::length(eye - camera_.position) > 5.0f;
            if (alive && (!alive_ || moved_far)) {
                // Fresh spawn: face the middle of the arena.
                camera_.yaw = std::atan2(player.position.x, player.position.z);
                camera_.pitch = 0.0f;
            }
            alive_ = alive;
            camera_.position = eye;
        }
        // Our own shots, seen in the snapshot, drive the weapon's recoil.
        for (const sim::ProjectileState& projectile : view.projectiles) {
            if (projectile.owner == net_.player_id() && projectile.id > last_shot_) {
                last_shot_ = projectile.id;
                scene_.kick_weapon();
            }
        }
    }

    void send_input(const render::Window& window, float seconds) {
        // Keys are read every frame but sent at the tick rate, so remember any
        // press in between.
        if (window.cursor_captured()) {
            const auto hold = [&](render::Key key, sim::Button button) {
                if (window.key_down(key)) buttons_ |= button;
            };
            hold(render::Key::w, sim::button_forward);
            hold(render::Key::s, sim::button_back);
            hold(render::Key::a, sim::button_left);
            hold(render::Key::d, sim::button_right);
            hold(render::Key::space, sim::button_jump);
            if (window.left_mouse_down()) {
                if (trigger_ready_) buttons_ |= sim::button_fire;
            } else {
                trigger_ready_ = true;
            }
        } else {
            trigger_ready_ = false;  // the click that captures the cursor is not a shot
        }
        since_input_ += seconds;
        if (since_input_ >= input_interval) {
            since_input_ = std::fmod(since_input_, input_interval);
            net_.send_input({buttons_, camera_.yaw, camera_.pitch});
            buttons_ = 0;
        }
    }

    client::NetClient net_;
    client::SnapshotBuffer buffer_;
    client::Scene scene_;
    client::Hud hud_;
    render::Camera camera_;
    bool alive_ = false;
    bool trigger_ready_ = false;
    std::uint8_t buttons_ = 0;
    std::uint32_t last_shot_ = 0;
    double since_input_ = 0.0;
};

std::string ask(const std::string& question, const std::string& fallback) {
    std::cout << question << " [" << fallback << "]: " << std::flush;
    std::string answer;
    std::getline(std::cin, answer);
    return answer.empty() ? fallback : answer;
}

// "host" or "host:port".
Address parse_address(const std::string& text) {
    Address out;
    const auto colon = text.find(':');
    out.host = text.substr(0, colon);
    if (colon != std::string::npos) {
        const char* end = text.data() + text.size();
        const auto [stopped, error] = std::from_chars(text.data() + colon + 1, end, out.port);
        if (error != std::errc{} || stopped != end) {
            throw std::runtime_error("Not a valid address: " + text);
        }
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) try {
    if (argc > 3) {
        std::cerr << "Usage: client [address[:port]] [name]\n";
        return 2;
    }
    const Address address =
        parse_address(argc > 1 ? argv[1] : ask("Server address", Address{}.host));
    const std::string name = argc > 2 ? argv[2] : ask("Your name", "Player");

    render::Window window({.title = "Arena"});
    render::BoxRenderer boxes;
    render::Overlay overlay;

    std::unique_ptr<Session> session;
    std::string problem;
    const auto connect = [&] {
        try {
            session = std::make_unique<Session>(address, name);
        } catch (const net::NetError& error) {
            problem = error.what();
        }
    };
    connect();

    double previous = window.time_seconds();
    while (!window.should_close()) {
        window.poll_events();
        const double now = window.time_seconds();
        const auto seconds = static_cast<float>(now - previous);
        previous = now;

        if (!window.focused() || window.key_down(render::Key::escape)) {
            window.capture_cursor(false);
        } else if (session && window.left_mouse_down()) {
            window.capture_cursor(true);
        }

        const render::Size size = window.framebuffer_size();
        boxes.begin(size, {});
        if (session) {
            session->frame(window, boxes, overlay, seconds);
            if (session->closed()) {
                problem = session->close_reason();
                session.reset();
                window.capture_cursor(false);
            }
        } else {
            client::Hud::draw_message(overlay, size, "NOT CONNECTED",
                                      {problem, "PRESS R TO TRY AGAIN"});
            if (window.key_down(render::Key::r)) {
                connect();
            }
        }
        overlay.flush(size);
        window.swap_buffers();
    }
} catch (const std::exception& error) {
    std::cerr << "Fatal: " << error.what() << '\n';
    return 1;
}
