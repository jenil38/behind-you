#include "host/host.hpp"

#include <algorithm>
#include <chrono>

#include "net/socket.hpp"

namespace host {
namespace {

server::Config config_for(const Options& options) {
    server::Config config;
    config.port = options.port;
    config.loopback_only = !options.open_to_network;
    config.seed = options.seed;
    config.first_level = options.first_level;
    return config;
}

}  // namespace

Host::Host(const Options& options)
    : options_(options), server_(config_for(options)), thread_([this](const std::stop_token& stop) { run(stop); }) {}

void Host::adjust_bots() {
    const auto joined = std::count_if(bots_.begin(), bots_.end(), [](const auto& bot) { return bot->joined(); });
    const int people = server_.player_count() - static_cast<int>(joined);
    const int room = sim::max_players - people - (options_.keep_place_free ? 1 : 0);
    const int wanted = people > 0 ? std::clamp(options_.bots, 0, std::max(room, 0)) : 0;
    if (static_cast<int>(bots_.size()) > wanted) {
        bots_.pop_back();
    } else if (static_cast<int>(bots_.size()) < wanted) {
        try {
            bots_.push_back(std::make_unique<bot::Player>("127.0.0.1", server_.port(), next_bot_, options_.seed + 101u * static_cast<unsigned>(next_bot_ + 1)));
            ++next_bot_;
        } catch (const net::NetError&) {
            // Then without it.
        }
    }
}

void Host::run(const std::stop_token& stop) {
    using clock = std::chrono::steady_clock;
    constexpr auto step = std::chrono::nanoseconds(1'000'000'000 / sim::ticks_per_second);
    auto next = clock::now();
    for (int tick = 0; !stop.stop_requested(); ++tick) {
        server_.tick();
        std::erase_if(bots_, [](const auto& bot) { return !bot->update(); });
        if (tick % 20 == 0) {
            adjust_bots();
        }
        next += step;
        const auto now = clock::now();
        if (next < now - std::chrono::milliseconds(250)) {
            next = now;  // far behind, after a sleep of the computer for example
        }
        std::this_thread::sleep_until(next);
    }
}

std::string own_address() { return net::local_address(); }

}  // namespace host
