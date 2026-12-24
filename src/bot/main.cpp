// Computer players. They connect exactly like a person's client and see only
// what the server sends, so they also serve as an end-to-end load test.

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "client_core/net_client.hpp"
#include "sim/arena.hpp"
#include "sim/collision.hpp"

namespace {

using math::Vec3;

class Bot {
public:
    Bot(const std::string& host, std::uint16_t port, int number)
        : client_(host, port, "Bot " + std::to_string(number)),
          random_(std::random_device{}() + static_cast<unsigned>(number)) {}

    // False once disconnected.
    bool update() {
        client_.poll();
        for (const sim::HitEvent& hit : client_.take_hits()) {
            eliminations += hit.eliminated && hit.attacker == client_.player_id();
        }
        for (sim::Snapshot& snapshot : client_.take_snapshots()) {
            ++snapshots;
            matches += snapshot.phase == sim::Phase::finished &&
                       world_.phase != sim::Phase::finished;
            world_ = std::move(snapshot);
        }
        if (client_.status() == client::NetClient::Status::playing) {
            client_.send_input(think());
        }
        return client_.status() != client::NetClient::Status::closed;
    }

    const std::string& close_reason() const { return client_.close_reason(); }
    int snapshots = 0;
    int eliminations = 0;
    int matches = 0;

private:
    float between(float low, float high) {
        return std::uniform_real_distribution<float>(low, high)(random_);
    }

    static bool clear_view(Vec3 from, Vec3 to) {
        return std::none_of(sim::arena_boxes().begin(), sim::arena_boxes().end(),
                            [&](const sim::ArenaBox& box) {
                                return sim::segment_hit(from, to - from, box.box).has_value();
                            });
    }

    sim::PlayerInput think() {
        const sim::PlayerState* self = nullptr;
        for (const auto& player : world_.players) {
            if (player.id == client_.player_id()) self = &player;
        }
        if (!self || self->health == 0) {
            return input_;
        }
        const sim::PlayerState* target = nullptr;
        for (const auto& player : world_.players) {
            if (player.id != self->id && player.health > 0 &&
                (!target || math::length(player.position - self->position) <
                                math::length(target->position - self->position))) {
                target = &player;
            }
        }

        // A new plan about twice a second: aim is off by a new amount, and a bot
        // that has not moved picks a random way round the obstacle.
        if (--plan_ticks_ <= 0) {
            plan_ticks_ = static_cast<int>(between(20, 45));
            aim_error_ = between(-0.09f, 0.09f);
            strafe_ = between(0, 1) < 0.5f ? sim::button_left : sim::button_right;
            const bool stuck = math::length(self->position - last_position_) < 0.5f;
            detour_ = stuck ? between(-math::pi, math::pi) : 0.0f;
            jump_ = stuck || between(0, 1) < 0.15f;
            last_position_ = self->position;
        }

        input_.buttons = sim::button_forward;
        if (jump_) input_.buttons |= sim::button_jump;
        if (!target) {
            input_.yaw = self->yaw + 0.02f;
            return input_;
        }
        const Vec3 eye = self->position + Vec3{0, sim::eye_height, 0};
        const Vec3 aim = target->position - eye;
        const float wanted = std::atan2(-aim.x, -aim.z);
        if (clear_view(eye, target->position)) {
            input_.buttons = strafe_ | sim::button_fire;
            if (jump_) input_.buttons |= sim::button_jump;
            if (math::length(aim) > 9.0f) input_.buttons |= sim::button_forward;
            input_.pitch = std::atan2(aim.y, std::hypot(aim.x, aim.z)) + aim_error_ * 0.3f;
            turn_towards(wanted + aim_error_);
        } else {
            input_.pitch = 0.0f;
            turn_towards(wanted + detour_);
        }
        return input_;
    }

    void turn_towards(float yaw) {
        constexpr float max_turn = 0.08f;  // per tick
        input_.yaw += std::clamp(math::wrap_angle(yaw - input_.yaw), -max_turn, max_turn);
    }

    client::NetClient client_;
    std::mt19937 random_;
    sim::Snapshot world_;
    sim::PlayerInput input_;
    Vec3 last_position_;
    int plan_ticks_ = 0;
    float aim_error_ = 0.0f;
    float detour_ = 0.0f;
    std::uint8_t strafe_ = sim::button_left;
    bool jump_ = false;
};

template <typename Number>
bool parse(std::string_view text, Number& out) {
    const char* end = text.data() + text.size();
    const auto [stopped, error] = std::from_chars(text.data(), end, out);
    return error == std::errc{} && stopped == end;
}

}  // namespace

int main(int argc, char** argv) try {
    int count = 1;
    std::string host = "127.0.0.1";
    std::uint16_t port = net::default_port;
    int seconds = 0;
    if ((argc > 1 && !parse(argv[1], count)) || (argc > 3 && !parse(argv[3], port)) ||
        (argc > 4 && !parse(argv[4], seconds)) || count < 1 || count > sim::max_players) {
        std::cerr << "Usage: bot [count 1-4] [server address] [port] [seconds, 0 = until closed]\n";
        return 2;
    }
    if (argc > 2) host = argv[2];

    std::vector<std::unique_ptr<Bot>> bots;
    for (int i = 1; i <= count; ++i) {
        bots.push_back(std::make_unique<Bot>(host, port, i));
    }
    std::cout << count << " bot(s) playing on " << host << ':' << port << std::endl;

    using clock = std::chrono::steady_clock;
    const auto start = clock::now();
    auto next = start;
    while (seconds == 0 || clock::now() - start < std::chrono::seconds(seconds)) {
        for (const auto& bot : bots) {
            if (!bot->update()) {
                std::cerr << "Disconnected: " << bot->close_reason() << '\n';
                return 1;
            }
        }
        next += std::chrono::microseconds(1'000'000 / sim::ticks_per_second);
        std::this_thread::sleep_until(next);
    }
    for (std::size_t i = 0; i < bots.size(); ++i) {
        std::cout << "Bot " << i + 1 << ": " << bots[i]->snapshots << " snapshots, "
                  << bots[i]->eliminations << " eliminations, " << bots[i]->matches
                  << " matches finished\n";
    }
} catch (const std::exception& error) {
    std::cerr << "Fatal: " << error.what() << '\n';
    return 1;
}
