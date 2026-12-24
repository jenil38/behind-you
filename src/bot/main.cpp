// Computer players. They connect exactly like a person's client and see only what
// the server sends, so they also serve as an end-to-end load test.

#include <charconv>
#include <chrono>
#include <exception>
#include <iostream>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "bot/player.hpp"

namespace {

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

    std::vector<std::unique_ptr<bot::Player>> bots;
    for (int i = 0; i < count; ++i) {
        bots.push_back(std::make_unique<bot::Player>(host, port, i, std::random_device{}()));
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
    for (const auto& bot : bots) {
        std::cout << bot->name() << ": " << bot->snapshots() << " snapshots, "
                  << bot->levels_cleared() << " levels cleared\n";
    }
} catch (const std::exception& error) {
    std::cerr << "Fatal: " << error.what() << '\n';
    return 1;
}
