#include "net/protocol.hpp"

#include <algorithm>
#include <cmath>

#include "net/bytes.hpp"

namespace net {
namespace {

// Far more than the game ever produces, and little enough to fit in one frame.
constexpr std::size_t max_characters = 16;
constexpr std::size_t max_monsters = 24;
constexpr std::size_t max_projectiles = 64;
constexpr std::size_t max_jobs = 8;
constexpr std::size_t max_events = 64;

std::vector<std::uint8_t> frame(MessageType type, const ByteWriter& writer) {
    return encode_frame(static_cast<std::uint8_t>(type), writer.bytes());
}
bool is(const Frame& frame, MessageType type) {
    return frame.type == static_cast<std::uint8_t>(type);
}
bool valid_id(sim::PlayerId id) { return id >= 1 && id <= sim::max_players; }
bool valid_or_none(sim::PlayerId id) { return id <= sim::max_players; }
bool finite(math::Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Angles fit in two bytes with an error far too small to see.
void write_angle(ByteWriter& w, float radians) {
    w.u16(static_cast<std::uint16_t>(
        std::lround(math::wrap_angle(radians) / math::pi * 32767.0f) + 32768));
}
float read_angle(ByteReader& r) {
    return (static_cast<float>(r.u16()) - 32768.0f) / 32767.0f * math::pi;
}

std::uint8_t pack(bool a, bool b, bool c = false) {
    return static_cast<std::uint8_t>((a ? 1 : 0) | (b ? 2 : 0) | (c ? 4 : 0));
}

template <typename T, typename F>
void write_list(ByteWriter& w, const std::vector<T>& items, std::size_t most, F&& write) {
    const std::size_t count = std::min(items.size(), most);
    w.u8(static_cast<std::uint8_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        write(items[i]);
    }
}
// `read` returns false if an item makes no sense.
template <typename T, typename F>
bool read_list(ByteReader& r, std::vector<T>& items, std::size_t most, F&& read) {
    const std::size_t count = r.u8();
    if (count > most) {
        return false;
    }
    items.resize(count);
    return std::all_of(items.begin(), items.end(), read);
}
template <typename Enum>
bool read_enum(ByteReader& r, Enum& out, Enum last) {
    const std::uint8_t value = r.u8();
    out = static_cast<Enum>(value);
    return value <= static_cast<std::uint8_t>(last);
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
    w.u16(message.buttons);
    w.f32(message.yaw);
    w.f32(message.pitch);
    w.u32(message.sequence);
    return frame(MessageType::input, w);
}

std::optional<sim::PlayerInput> decode_input(const Frame& frame) {
    ByteReader r(frame.payload);
    sim::PlayerInput out;
    out.buttons = r.u16();
    out.yaw = r.f32();
    out.pitch = r.f32();
    out.sequence = r.u32();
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
    w.u8(message.level);
    w.u8(message.round);
    w.u8(static_cast<std::uint8_t>(message.phase));
    w.u16(message.phase_ticks);
    w.u16(message.self);
    w.u32(message.heard);
    w.vec3(message.velocity);
    w.u8(message.on_ground ? 1 : 0);
    w.u8(message.pulse);
    w.u8(message.ammo);
    w.u8(message.reloading ? 1 : 0);
    write_list(w, message.team, sim::max_players, [&](const sim::PlayerStatus& player) {
        w.u8(player.id);
        w.u8(player.health);
        w.u8(player.down ? 1 : 0);
        w.u8(player.revive);
        w.u8(player.kills);
        w.u8(player.warnings);
        w.u8(player.revives);
    });
    write_list(w, message.characters, max_characters, [&](const sim::CharacterState& character) {
        w.u16(character.id);
        w.u8(character.look);
        w.u8(pack(character.down, character.carrying));
        w.vec3(character.position);
        write_angle(w, character.yaw);
        write_angle(w, character.pitch);
    });
    write_list(w, message.monsters, max_monsters, [&](const sim::MonsterState& monster) {
        w.u16(monster.id);
        w.u8(static_cast<std::uint8_t>(monster.kind));
        w.u8(static_cast<std::uint8_t>(monster.action));
        w.u8(monster.target);
        w.u8(pack(monster.shadow_only, monster.on_ceiling, monster.climbing));
        w.u8(monster.health);
        w.vec3(monster.position);
        write_angle(w, monster.yaw);
    });
    write_list(w, message.projectiles, max_projectiles, [&](const sim::ProjectileState& projectile) {
        w.u32(projectile.id);
        w.u8(projectile.owner);
        w.vec3(projectile.position);
    });
    write_list(w, message.jobs, max_jobs, [&](const sim::JobState& job) {
        w.vec3(job.position);
        w.u8(job.progress);
        w.u8(job.active ? 1 : 0);
        w.u8(job.carrier);
    });
    write_list(w, message.events, max_events, [&](const sim::Event& event) {
        w.u8(static_cast<std::uint8_t>(event.kind));
        w.u8(event.who);
        w.vec3(event.position);
    });
    return frame(MessageType::snapshot, w);
}

std::optional<sim::Snapshot> decode_snapshot(const Frame& frame) {
    if (!is(frame, MessageType::snapshot)) return std::nullopt;
    ByteReader r(frame.payload);
    sim::Snapshot out;
    out.tick = r.u32();
    out.level = r.u8();
    out.round = r.u8();
    bool ok = out.level < sim::levels().size();
    ok = ok && read_enum(r, out.phase, sim::Phase::won);
    out.phase_ticks = r.u16();
    out.self = r.u16();
    out.heard = r.u32();
    out.velocity = r.vec3();
    out.on_ground = r.u8() != 0;
    ok = ok && finite(out.velocity);
    out.pulse = r.u8();
    out.ammo = r.u8();
    out.reloading = r.u8() != 0;
    ok = ok && read_list(r, out.team, sim::max_players, [&](sim::PlayerStatus& player) {
        player.id = r.u8();
        player.health = r.u8();
        player.down = r.u8() != 0;
        player.revive = r.u8();
        player.kills = r.u8();
        player.warnings = r.u8();
        player.revives = r.u8();
        return valid_id(player.id);
    });
    ok = ok && read_list(r, out.characters, max_characters, [&](sim::CharacterState& character) {
        character.id = r.u16();
        character.look = r.u8();
        const std::uint8_t flags = r.u8();
        character.down = (flags & 1) != 0;
        character.carrying = (flags & 2) != 0;
        character.position = r.vec3();
        character.yaw = read_angle(r);
        character.pitch = read_angle(r);
        return valid_id(character.look) && finite(character.position);
    });
    ok = ok && read_list(r, out.monsters, max_monsters, [&](sim::MonsterState& monster) {
        monster.id = r.u16();
        const bool known = read_enum(r, monster.kind, sim::MonsterKind::warden) &&
                           read_enum(r, monster.action, sim::MonsterAction::dying);
        monster.target = r.u8();
        const std::uint8_t flags = r.u8();
        monster.shadow_only = (flags & 1) != 0;
        monster.on_ceiling = (flags & 2) != 0;
        monster.climbing = (flags & 4) != 0;
        monster.health = r.u8();
        monster.position = r.vec3();
        monster.yaw = read_angle(r);
        return known && valid_or_none(monster.target) && finite(monster.position);
    });
    ok = ok && read_list(r, out.projectiles, max_projectiles, [&](sim::ProjectileState& projectile) {
        projectile.id = r.u32();
        projectile.owner = r.u8();
        projectile.position = r.vec3();
        return valid_or_none(projectile.owner) && finite(projectile.position);
    });
    ok = ok && read_list(r, out.jobs, max_jobs, [&](sim::JobState& job) {
        job.position = r.vec3();
        job.progress = r.u8();
        job.active = r.u8() != 0;
        job.carrier = r.u8();
        return valid_or_none(job.carrier) && finite(job.position);
    });
    ok = ok && read_list(r, out.events, max_events, [&](sim::Event& event) {
        const bool known = read_enum(r, event.kind, sim::EventKind::job_step);
        event.who = r.u8();
        event.position = r.vec3();
        return known && valid_or_none(event.who) && finite(event.position);
    });
    if (!ok || !r.complete()) return std::nullopt;
    return out;
}

}  // namespace net
