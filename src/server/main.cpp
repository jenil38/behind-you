#include <atomic>
#include <charconv>
#include <chrono>
#include <csignal>
#include <exception>
#include <iostream>
#include <string_view>
#include <thread>

#define NOMINMAX
#include <windows.h>
#include <timeapi.h>

#include "server/server.hpp"

namespace {

std::atomic<bool> running = true;
static_assert(std::atomic<bool>::is_always_lock_free);  // safe in a signal handler
void stop(int) { running = false; }

constexpr const char* usage = "Usage: server [port] [--local]\n"
                              "  --local  accept players on this computer only\n";

}  // namespace

int main(int argc, char** argv) try {
    server::Config config;
    config.log = &std::cout;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--local") {
            config.loopback_only = true;
            continue;
        }
        const char* end = argument.data() + argument.size();
        const auto [stopped, error] = std::from_chars(argument.data(), end, config.port);
        if (error != std::errc{} || stopped != end || config.port == 0) {
            std::cerr << usage;
            return 2;
        }
    }

    server::Server server(config);
    std::signal(SIGINT, stop);
    std::cout << "Arena server on port " << server.port()
              << (config.loopback_only ? " (this computer only)" : "") << ". Ctrl+C stops it."
              << std::endl;

    // Windows sleeps in steps of about 16 ms unless asked for finer ones.
    timeBeginPeriod(1);
    using clock = std::chrono::steady_clock;
    constexpr auto tick_length =
        std::chrono::duration_cast<clock::duration>(std::chrono::seconds(1)) /
        sim::ticks_per_second;
    constexpr auto max_lag = std::chrono::milliseconds(250);
    auto next = clock::now();
    while (running) {
        server.tick();
        // Counting from the planned time, not from now, keeps the average exact.
        next += tick_length;
        const auto now = clock::now();
        if (now - next > max_lag) {
            next = now;  // e.g. the PC slept: skip the gap, don't fast-forward
        }
        std::this_thread::sleep_until(next);
    }
    timeEndPeriod(1);
    std::cout << "Stopped.\n";
} catch (const std::exception& error) {
    std::cerr << "Fatal: " << error.what() << '\n';
    return 1;
}
