#include <atomic>
#include <charconv>
#include <csignal>
#include <exception>
#include <iostream>
#include <random>
#include <string_view>

#include "server/server.hpp"

namespace {

std::atomic<bool> running = true;
static_assert(std::atomic<bool>::is_always_lock_free);  // safe in a signal handler
void stop(int) { running = false; }

constexpr const char* usage = "Usage: server [port] [--local] [--level 1-3]\n"
                              "  --local  accept players on this computer only\n"
                              "  --level  start at a later level\n";

template <typename Number>
bool parse(std::string_view text, Number& out) {
    const char* end = text.data() + text.size();
    const auto [stopped, error] = std::from_chars(text.data(), end, out);
    return error == std::errc{} && stopped == end;
}

}  // namespace

int main(int argc, char** argv) try {
    server::Config config;
    config.log = &std::cout;
    config.seed = std::random_device{}();
    int level = 1;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        bool ok = true;
        if (argument == "--local") {
            config.loopback_only = true;
        } else if (argument == "--level") {
            ok = i + 1 < argc && parse(argv[++i], level) && level >= 1 &&
                 level <= static_cast<int>(sim::levels().size());
        } else {
            ok = parse(argument, config.port) && config.port != 0;
        }
        if (!ok) {
            std::cerr << usage;
            return 2;
        }
    }
    config.first_level = level - 1;

    server::Server server(config);
    std::signal(SIGINT, stop);
    std::cout << "Behind You server on port " << server.port()
              << (config.loopback_only ? " (this computer only)" : "") << ". Ctrl+C stops it."
              << std::endl;
    server::run(server, running);
    std::cout << "Stopped.\n";
} catch (const std::exception& error) {
    std::cerr << "Fatal: " << error.what() << '\n';
    return 1;
}
