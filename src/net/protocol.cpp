#include "net/protocol.hpp"

#include <algorithm>
#include <cmath>

#include "net/bytes.hpp"

namespace net {
namespace {

constexpr std::size_t max_projectiles = 64;

std::vector<std::uint8_t> frame(MessageType type, const ByteWriter& writer) {
    return encode_frame(static_cast<std::uint8_t>(type), writer.bytes());
}
bool is(const Frame& frame, MessageType type) {
    return frame.type == static_cast<std::uint8_t>(type);
}
bool valid_id(sim::PlayerId id) { return id >= 1 && id <= sim::max_players; }
bool finite(math::Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

}  // namespace

std::vector<std::uint8_t> encode(const Hello& message) {
    ByteWriter w;
    w.u16(message.version);
    w.text(message.name);
    return frame(MessageType::hello, w);
}

std::optional<Hello> decode_hello(const Frame& frame) {
    ByteReader r(frame.payload);
    Hello out;
    out.version = r.u16();
    out.name = r.text();
    if (!is(frame, MessageType::hello) || !r.complete()) return std::nullopt;
    return out;
}

std::vector<std::uint8_t> encode(const sim::PlayerInput& message) {
    ByteWriter w;
    w.u8(message.buttons);
    w.f32(message.yaw);
    w.f32(message.pitch);
    return frame(MessageType::input, w);
}

std::optional<sim::PlayerInput> decode_input(const Frame& frame) {
    ByteReader r(frame.payload);
    sim::PlayerInput out;
    out.buttons = r.u8();
    out.yaw = r.f32();
    out.pitch = r.f32();
    if (!is(frame, MessageType::input) || !r.complete() || !std::isfinite(out.yaw) ||
        !std::isfinite(out.pitch) || (out.buttons & ~sim::all_buttons) != 0) {
        return std::nullopt;
    }
    return out;
}

std::vector<std::uint8_t> encode(const Welcome& message) {
    ByteWriter w;
    w.u8(message.player_id);
    return frame(MessageType::welcome, w);
}

std::optional<Welcome> decode_welcome(const Frame& frame) {
    ByteReader r(frame.payload);
    const Welcome out{r.u8()};
    if (!is(frame, MessageType::welcome) || !r.complete() || !valid_id(out.player_id)) {
        return std::nullopt;
    }
    return out;
}

std::vector<std::uint8_t> encode(const Reject& message) {
    ByteWriter w;
    w.text(message.reason);
    return frame(MessageType::reject, w);
}

std::optional<Reject> decode_reject(const Frame& frame) {
    ByteReader r(frame.payload);
    Reject out{r.text()};
    if (!is(frame, MessageType::reject) || !r.complete()) return std::nullopt;
    return out;
}

std::vector<std::uint8_t> encode(const Roster& message) {
    ByteWriter w;
    w.u8(static_cast<std::uint8_t>(message.size()));
    for (const RosterEntry& entry : message) {
        w.u8(entry.id);
        w.text(entry.name);
    }
    return frame(MessageType::roster, w);
}

std::optional<Roster> decode_roster(const Frame& frame) {
    ByteReader r(frame.payload);
    const std::size_t count = r.u8();
    if (!is(frame, MessageType::roster) || count > sim::max_players) return std::nullopt;
    Roster out;
    for (std::size_t i = 0; i < count; ++i) {
        const sim::PlayerId id = r.u8();
        out.push_back({id, r.text()});
        if (!valid_id(id)) return std::nullopt;
    }
    if (!r.complete()) return std::nullopt;
    return out;
}

std::vector<std::uint8_t> encode(const sim::Snapshot& message) {
    ByteWriter w;
    w.u32(message.tick);
    w.u8(static_cast<std::uint8_t>(message.phase));
    w.u16(message.phase_ticks);
    w.u8(message.winner);
    w.u8(static_cast<std::uint8_t>(message.players.size()));
    for (const sim::PlayerState& player : message.players) {
        w.u8(player.id);
        w.u8(player.health);
        w.u8(player.kills);
        w.u8(player.deaths);
        w.u16(player.respawn_ticks);
        w.vec3(player.position);
        w.f32(player.yaw);
        w.f32(player.pitch);
    }
    const std::size_t projectiles = std::min(message.projectiles.size(), max_projectiles);
    w.u8(static_cast<std::uint8_t>(projectiles));
    for (std::size_t i = 0; i < projectiles; ++i) {
        const sim::ProjectileState& projectile = message.projectiles[i];
        w.u32(projectile.id);
        w.u8(projectile.owner);
        w.vec3(projectile.position);
    }
    return frame(MessageType::snapshot, w);
}

std::optional<sim::Snapshot> decode_snapshot(const Frame& frame) {
    ByteReader r(frame.payload);
    sim::Snapshot out;
    out.tick = r.u32();
    const std::uint8_t phase = r.u8();
    out.phase_ticks = r.u16();
    out.winner = r.u8();
    const std::size_t players = r.u8();
    if (!is(frame, MessageType::snapshot) ||
        phase > static_cast<std::uint8_t>(sim::Phase::finished) || players > sim::max_players) {
        return std::nullopt;
    }
    out.phase = static_cast<sim::Phase>(phase);
    for (std::size_t i = 0; i < players; ++i) {
        sim::PlayerState player;
        player.id = r.u8();
        player.health = r.u8();
        player.kills = r.u8();
        player.deaths = r.u8();
        player.respawn_ticks = r.u16();
        player.position = r.vec3();
        player.yaw = r.f32();
        player.pitch = r.f32();
        if (!valid_id(player.id) || !finite(player.position) || !std::isfinite(player.yaw) ||
            !std::isfinite(player.pitch)) {
            return std::nullopt;
        }
        out.players.push_back(player);
    }
    const std::size_t projectiles = r.u8();
    if (projectiles > max_projectiles) return std::nullopt;
    for (std::size_t i = 0; i < projectiles; ++i) {
        sim::ProjectileState projectile;
        projectile.id = r.u32();
        projectile.owner = r.u8();
        projectile.position = r.vec3();
        if (!finite(projectile.position)) return std::nullopt;
        out.projectiles.push_back(projectile);
    }
    if (!r.complete()) return std::nullopt;
    return out;
}

std::vector<std::uint8_t> encode(const sim::HitEvent& message) {
    ByteWriter w;
    w.u8(message.attacker);
    w.u8(message.victim);
    w.u8(message.eliminated ? 1 : 0);
    return frame(MessageType::hit, w);
}

std::optional<sim::HitEvent> decode_hit(const Frame& frame) {
    ByteReader r(frame.payload);
    sim::HitEvent out;
    out.attacker = r.u8();
    out.victim = r.u8();
    out.eliminated = r.u8() != 0;
    if (!is(frame, MessageType::hit) || !r.complete()) return std::nullopt;
    return out;
}

}  // namespace net
