#include "client_core/net_client.hpp"

#include <utility>

namespace client {

NetClient::NetClient(const std::string& host, std::uint16_t port, const std::string& name)
    : connection_(net::Socket::connect(host, port)) {
    connection_.queue(net::encode(net::Hello{net::protocol_version, name}));
    connection_.flush();
}

void NetClient::send_input(const sim::PlayerInput& input) {
    if (status_ != Status::playing) {
        return;
    }
    connection_.queue(net::encode(input));
    if (!connection_.flush()) {
        close("Lost the connection to the server");
    }
}

void NetClient::poll() {
    if (status_ == Status::closed) {
        return;
    }
    const bool open = connection_.receive(1024 * 1024);
    net::Frame frame;
    while (status_ != Status::closed) {
        const auto result = connection_.next_frame(frame);
        if (result == net::FrameDecoder::Result::need_more) {
            break;
        }
        if (result == net::FrameDecoder::Result::malformed || !handle(frame)) {
            close("The server sent something unreadable");
        }
    }
    if (!open) {
        close("Lost the connection to the server");
    }
}

bool NetClient::handle(const net::Frame& frame) {
    switch (static_cast<net::MessageType>(frame.type)) {
        case net::MessageType::welcome:
            if (const auto welcome = net::decode_welcome(frame)) {
                player_id_ = welcome->player_id;
                status_ = Status::playing;
                return true;
            }
            return false;
        case net::MessageType::reject:
            if (const auto reject = net::decode_reject(frame)) {
                close(reject->reason);
                return true;
            }
            return false;
        case net::MessageType::roster:
            if (auto roster = net::decode_roster(frame)) {
                roster_ = std::move(*roster);
                return true;
            }
            return false;
        case net::MessageType::snapshot:
            if (auto snapshot = net::decode_snapshot(frame)) {
                snapshots_.push_back(std::move(*snapshot));
                return true;
            }
            return false;
        case net::MessageType::hit:
            if (const auto hit = net::decode_hit(frame)) {
                hits_.push_back(*hit);
                return true;
            }
            return false;
        default:
            return false;
    }
}

void NetClient::close(const std::string& reason) {
    // The first reason is the real one; later errors only follow from it.
    if (status_ != Status::closed) {
        status_ = Status::closed;
        close_reason_ = reason;
    }
}

std::string NetClient::name_of(sim::PlayerId id) const {
    for (const net::RosterEntry& entry : roster_) {
        if (entry.id == id) {
            return entry.name;
        }
    }
    return "Player " + std::to_string(id);
}

std::vector<sim::Snapshot> NetClient::take_snapshots() { return std::exchange(snapshots_, {}); }
std::vector<sim::HitEvent> NetClient::take_hits() { return std::exchange(hits_, {}); }

}  // namespace client
