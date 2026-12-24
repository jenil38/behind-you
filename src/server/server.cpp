#include "server/server.hpp"

#include <algorithm>
#include <ostream>

namespace server {
namespace {

constexpr std::size_t max_connections = 16;
constexpr std::size_t max_read_per_tick = 16 * 1024;
constexpr std::uint64_t second = sim::ticks_per_second;
constexpr std::uint64_t hello_timeout = 5 * second;
constexpr std::uint64_t silence_timeout = 10 * second;
constexpr std::uint64_t release_keys_after = second / 2;
constexpr std::uint64_t reject_linger = 1 * second;

// Names are shown on other people's screens and in the log, so keep only
// ordinary printable characters.
std::string clean_name(const std::string& name) {
    std::string out;
    for (const char c : name) {
        if (c >= ' ' && c <= '~' && out.size() < net::max_name_length) {
            out.push_back(c);
        }
    }
    const auto first = out.find_first_not_of(' ');
    if (first == std::string::npos) {
        return "Player";
    }
    return out.substr(first, out.find_last_not_of(' ') - first + 1);
}

}  // namespace

Server::Server(const Config& config)
    : listener_(config.port, config.loopback_only), log_(config.log) {}

void Server::tick() {
    ++now_;
    accept_clients();
    for (const auto& client : clients_) {
        read_from(*client);
        check_timeouts(*client);
    }
    remove_dropped();
    world_.step();
    broadcast();
    remove_dropped();
}

void Server::accept_clients() {
    while (auto socket = listener_.accept()) {
        if (clients_.size() >= max_connections) {
            continue;  // going out of scope closes it
        }
        clients_.push_back(std::make_unique<Client>(std::move(*socket)));
        clients_.back()->last_message = now_;
    }
}

void Server::read_from(Client& client) {
    const bool open = client.connection.receive(max_read_per_tick);
    net::Frame frame;
    while (client.drop_reason.empty() && client.rejected_at == 0) {
        const auto result = client.connection.next_frame(frame);
        if (result == net::FrameDecoder::Result::need_more) {
            break;
        }
        if (result == net::FrameDecoder::Result::malformed) {
            client.drop_reason = "sent a malformed frame";
            break;
        }
        handle(client, frame);
    }
    if (!open && client.drop_reason.empty()) {
        client.drop_reason = "disconnected";
    }
}

void Server::handle(Client& client, const net::Frame& frame) {
    client.last_message = now_;
    if (client.id == sim::no_player) {
        if (const auto hello = net::decode_hello(frame)) {
            join(client, *hello);
        } else {
            client.drop_reason = "did not start with a valid hello";
        }
        return;
    }
    if (const auto input = net::decode_input(frame)) {
        world_.set_input(client.id, *input);
    } else {
        client.drop_reason = "sent an invalid message";
    }
}

void Server::join(Client& client, const net::Hello& hello) {
    if (hello.version != net::protocol_version) {
        reject(client, "Different game version");
        return;
    }
    const auto id = world_.add_player();
    if (!id) {
        reject(client, "The game is full");
        return;
    }
    client.id = *id;
    client.name = clean_name(hello.name);
    client.connection.queue(net::encode(net::Welcome{*id}));
    roster_changed_ = true;
    log(client.name + " joined as player " + std::to_string(*id));
}

void Server::reject(Client& client, const std::string& reason) {
    // Closing at once could discard the message, so give it a moment to arrive.
    client.connection.queue(net::encode(net::Reject{reason}));
    client.connection.flush();
    client.connection.finish_sending();
    client.rejected_at = now_;
    log("Rejected a connection: " + reason);
}

void Server::check_timeouts(Client& client) {
    if (!client.drop_reason.empty()) {
        return;
    }
    const std::uint64_t silent = now_ - client.last_message;
    if (client.rejected_at != 0) {
        if (now_ - client.rejected_at > reject_linger) {
            client.drop_reason = "rejected";
        }
    } else if (client.id == sim::no_player) {
        if (silent > hello_timeout) {
            client.drop_reason = "never said hello";
        }
    } else if (silent > silence_timeout) {
        client.drop_reason = "timed out";
    } else if (silent == release_keys_after) {
        // Their connection stalled: stop them instead of running on blindly.
        const auto snapshot = world_.snapshot();
        for (const sim::PlayerState& player : snapshot.players) {
            if (player.id == client.id) {
                world_.set_input(client.id, {0, player.yaw, player.pitch});
            }
        }
    }
}

void Server::broadcast() {
    if (roster_changed_) {
        roster_changed_ = false;
        net::Roster roster;
        for (const auto& client : clients_) {
            if (client->id != sim::no_player) {
                roster.push_back({client->id, client->name});
            }
        }
        send_to_players(net::encode(roster));
    }
    for (const sim::HitEvent& event : world_.take_events()) {
        send_to_players(net::encode(event));
    }
    send_to_players(net::encode(world_.snapshot()));
    for (const auto& client : clients_) {
        if (client->id != sim::no_player && !client->connection.flush() &&
            client->drop_reason.empty()) {
            client->drop_reason = "stopped receiving";
        }
    }
}

void Server::send_to_players(const std::vector<std::uint8_t>& frame) {
    for (const auto& client : clients_) {
        if (client->id != sim::no_player) {
            client->connection.queue(frame);
        }
    }
}

void Server::remove_dropped() {
    std::erase_if(clients_, [&](const std::unique_ptr<Client>& client) {
        if (client->drop_reason.empty()) {
            return false;
        }
        if (client->id != sim::no_player) {
            world_.remove_player(client->id);
            roster_changed_ = true;
            log(client->name + " left: " + client->drop_reason);
        } else if (client->rejected_at == 0) {
            log("Dropped a connection: " + client->drop_reason);
        }
        return true;
    });
}

void Server::log(const std::string& line) {
    if (log_) {
        *log_ << line << std::endl;
    }
}

}  // namespace server
