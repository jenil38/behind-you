#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "bot/brain.hpp"
#include "client_core/net_client.hpp"

namespace bot {

// A brain with a network connection: a complete computer player.
class Player {
public:
    // Throws net::NetError if the server cannot be reached.
    Player(const std::string& host, std::uint16_t port, int number, std::uint32_t seed);

    // Call once per tick. False once disconnected.
    bool update();

    bool joined() const { return client_.status() == client::NetClient::Status::playing; }
    const std::string& name() const { return name_; }
    const std::string& close_reason() const { return client_.close_reason(); }
    int snapshots() const { return snapshots_; }
    int levels_cleared() const { return levels_cleared_; }

private:
    std::string name_;
    client::NetClient client_;
    Brain brain_;
    sim::Phase phase_ = sim::Phase::waiting;
    int snapshots_ = 0;
    int levels_cleared_ = 0;
};

}  // namespace bot
