#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "bot/player.hpp"
#include "server/server.hpp"

namespace host {

struct Options {
    bool open_to_network = false;  // friends on other computers may join
    bool keep_place_free = false;  // computer players leave one place for the next friend
    int bots = 2;                  // computer players, as long as there is room
    int first_level = 0;
    std::uint16_t port = 0;        // 0 picks a free one
    std::uint32_t seed = 1;
};

// A whole game in the background of another program: the same server as the stand-
// alone one, with computer players that make room when people join. They connect
// over the network like everybody else, so nothing here can give anyone an edge.
class Host {
public:
    // Throws net::NetError if the port is taken.
    explicit Host(const Options& options);
    ~Host() = default;  // stops the thread
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    std::uint16_t port() const { return server_.port(); }

private:
    void run(const std::stop_token& stop);
    void adjust_bots();

    Options options_;
    server::Server server_;
    std::vector<std::unique_ptr<bot::Player>> bots_;
    int next_bot_ = 0;
    std::jthread thread_;  // last, so that it is gone before the rest is
};

// How other computers on the same network reach this one. Empty if there is none.
std::string own_address();

}  // namespace host
