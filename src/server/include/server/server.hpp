#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include "net/connection.hpp"
#include "net/protocol.hpp"
#include "net/socket.hpp"
#include "sim/world.hpp"

namespace server {

struct Config {
    std::uint16_t port = net::default_port;
    bool loopback_only = false;
    std::ostream* log = nullptr;
    std::uint32_t seed = 1;
    int first_level = 0;
};

// Owns the only true copy of the game. Runs on one thread and never blocks, so
// one slow or hostile client cannot hold up the others. Every player is sent only
// what they are allowed to know: cheating at hide and seek needs information, and
// that never leaves this computer.
class Server {
public:
    explicit Server(const Config& config);

    // One step of the game: read inputs, simulate, send everyone their own view.
    void tick();

    std::uint16_t port() const { return listener_.port(); }
    int player_count() const { return world_.player_count(); }
    std::size_t connection_count() const { return clients_.size(); }

private:
    struct Client {
        explicit Client(net::Socket socket) : connection(std::move(socket)) {}
        net::Connection connection;
        sim::PlayerId id = sim::no_player;  // none until the hello is accepted
        std::string name;
        std::uint64_t last_message = 0;
        std::uint64_t rejected_at = 0;  // non-zero: only waiting for them to leave
        std::string drop_reason;        // non-empty: remove at the end of the tick
        std::deque<sim::PlayerInput> inputs;  // waiting for their tick
    };

    void accept_clients();
    void read_from(Client& client);
    void handle(Client& client, const net::Frame& frame);
    void join(Client& client, const net::Hello& hello);
    void reject(Client& client, const std::string& reason);
    void apply_input(Client& client);
    void check_timeouts(Client& client);
    void broadcast();
    void remove_dropped();
    void send_to_players(const std::vector<std::uint8_t>& frame);
    void log(const std::string& line);

    net::Listener listener_;
    std::ostream* log_;
    sim::World world_;
    std::vector<std::unique_ptr<Client>> clients_;
    std::uint64_t now_ = 1;  // in ticks
    bool roster_changed_ = false;
};

// Ticks the server at the right speed until `running` turns false.
void run(Server& server, const std::atomic<bool>& running);

}  // namespace server
