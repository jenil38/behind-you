#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "net/framing.hpp"
#include "sim/world.hpp"

// Every message the client and server can exchange. The client has only two:
// who it is and which buttons it holds. No message lets it claim a position, a
// hit or a score.
namespace net {

// Raise when a message or the arena changes: mismatched builds then refuse to
// connect instead of misreading each other.
inline constexpr std::uint16_t protocol_version = 1;
inline constexpr std::uint16_t default_port = 7777;
inline constexpr std::size_t max_name_length = 16;

enum class MessageType : std::uint8_t {
    // client to server
    hello = 1,
    input = 2,
    // server to client
    welcome = 16,
    reject = 17,
    roster = 18,
    snapshot = 19,
    hit = 20,
};

struct Hello {
    std::uint16_t version = protocol_version;
    std::string name;
};
struct Welcome {
    sim::PlayerId player_id = sim::no_player;
};
struct Reject {
    std::string reason;
};
struct RosterEntry {
    sim::PlayerId id = sim::no_player;
    std::string name;
};
using Roster = std::vector<RosterEntry>;

// Each returns a complete frame, ready to send.
std::vector<std::uint8_t> encode(const Hello& message);
std::vector<std::uint8_t> encode(const sim::PlayerInput& message);
std::vector<std::uint8_t> encode(const Welcome& message);
std::vector<std::uint8_t> encode(const Reject& message);
std::vector<std::uint8_t> encode(const Roster& message);
std::vector<std::uint8_t> encode(const sim::Snapshot& message);
std::vector<std::uint8_t> encode(const sim::HitEvent& message);

// Each checks the type, length and values, and is empty if anything is wrong.
std::optional<Hello> decode_hello(const Frame& frame);
std::optional<sim::PlayerInput> decode_input(const Frame& frame);
std::optional<Welcome> decode_welcome(const Frame& frame);
std::optional<Reject> decode_reject(const Frame& frame);
std::optional<Roster> decode_roster(const Frame& frame);
std::optional<sim::Snapshot> decode_snapshot(const Frame& frame);
std::optional<sim::HitEvent> decode_hit(const Frame& frame);

}  // namespace net
