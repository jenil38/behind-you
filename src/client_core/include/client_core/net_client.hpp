#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "net/connection.hpp"
#include "net/protocol.hpp"
#include "sim/world.hpp"

namespace client {

// The client's end of the protocol. Used by the game, the bots and the tests.
class NetClient {
public:
    enum class Status { joining, playing, closed };

    // Throws net::NetError if the server cannot be reached.
    NetClient(const std::string& host, std::uint16_t port, const std::string& name);

    void send_input(const sim::PlayerInput& input);
    // Reads everything that has arrived. Never waits.
    void poll();

    Status status() const { return status_; }
    const std::string& close_reason() const { return close_reason_; }
    sim::PlayerId player_id() const { return player_id_; }
    std::string name_of(sim::PlayerId id) const;

    std::vector<sim::Snapshot> take_snapshots();
    std::vector<sim::HitEvent> take_hits();

private:
    bool handle(const net::Frame& frame);
    void close(const std::string& reason);

    net::Connection connection_;
    Status status_ = Status::joining;
    std::string close_reason_;
    sim::PlayerId player_id_ = sim::no_player;
    net::Roster roster_;
    std::vector<sim::Snapshot> snapshots_;
    std::vector<sim::HitEvent> hits_;
};

}  // namespace client
