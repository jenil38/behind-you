#include <doctest.h>

#include <limits>
#include <random>
#include <vector>

#include "net/bytes.hpp"
#include "net/framing.hpp"
#include "net/protocol.hpp"
#include "sim/level.hpp"

using Result = net::FrameDecoder::Result;
using Bytes = std::vector<std::uint8_t>;

namespace {

net::Frame unframe(const Bytes& bytes) {
    net::FrameDecoder decoder;
    decoder.feed(bytes);
    net::Frame frame;
    REQUIRE(decoder.next(frame) == Result::frame);
    net::Frame extra;
    REQUIRE(decoder.next(extra) == Result::need_more);
    return frame;
}

sim::Snapshot full_snapshot() {
    sim::Snapshot out;
    out.tick = 123456;
    out.level = 2;
    out.round = 3;
    out.phase = sim::Phase::boss;
    out.phase_ticks = 300;
    out.self = 40000;
    out.heard = 987654;
    out.velocity = {1.0f, -2.0f, 3.0f};
    out.on_ground = true;
    out.pulse = 200;
    out.ammo = 17;
    out.reloading = true;
    const math::Vec3 place{1.5f, 2.5f, -3.5f};
    for (sim::PlayerId id = 1; id <= sim::max_players; ++id) {
        out.team.push_back({id, 75, true, 99, 3, 4, 5});
    }
    for (std::uint16_t i = 0; i < 16; ++i) {
        out.characters.push_back({static_cast<sim::NetId>(40000 + i), 4, i % 2 == 0, true, place, 0.5f, -0.25f});
    }
    for (std::uint16_t i = 0; i < 24; ++i) {
        out.monsters.push_back({static_cast<sim::NetId>(500 + i), sim::MonsterKind::crawler,
                                sim::MonsterAction::leaping, 3, i % 2 == 0, true, false, 128, place, -3.0f});
    }
    for (std::uint32_t i = 0; i < 64; ++i) {
        out.projectiles.push_back({70000 + i, 1, {static_cast<float>(i), 1, 2}});
        out.events.push_back({i == 0 ? sim::EventKind::kill_cam : sim::EventKind::warning, 2, {0, static_cast<float>(i), 0}});
    }
    for (int i = 0; i < 8; ++i) {
        out.jobs.push_back({place, 77, true, 2});
    }
    return out;
}

}  // namespace

TEST_CASE("numbers are written little-endian and survive a round trip") {
    net::ByteWriter w;
    w.u32(0x01020304);
    w.f32(-1.25f);
    w.text("hi");
    CHECK(w.bytes()[0] == 4);
    CHECK(w.bytes()[3] == 1);
    net::ByteReader r(w.bytes());
    CHECK(r.u32() == 0x01020304);
    CHECK(r.f32() == -1.25f);
    CHECK(r.text() == "hi");
    CHECK(r.complete());
    CHECK(r.u8() == 0);
    CHECK_FALSE(r.complete());
}

TEST_CASE("frames arriving one byte at a time are reassembled") {
    const Bytes bytes = net::encode_frame(7, Bytes{1, 2, 3});
    net::FrameDecoder decoder;
    net::Frame frame;
    for (std::size_t i = 0; i + 1 < bytes.size(); ++i) {
        decoder.feed({&bytes[i], 1});
        REQUIRE(decoder.next(frame) == Result::need_more);
    }
    decoder.feed({&bytes.back(), 1});
    REQUIRE(decoder.next(frame) == Result::frame);
    CHECK(frame.type == 7);
    CHECK(frame.payload == Bytes{1, 2, 3});
}

TEST_CASE("frames arriving together are separated") {
    Bytes bytes = net::encode_frame(1, {});
    const Bytes second = net::encode_frame(2, Bytes{9});
    bytes.insert(bytes.end(), second.begin(), second.end());
    bytes.push_back(5);  // the start of a third
    net::FrameDecoder decoder;
    decoder.feed(bytes);
    net::Frame frame;
    CHECK(decoder.next(frame) == Result::frame);
    CHECK(frame.type == 1);
    CHECK(decoder.next(frame) == Result::frame);
    CHECK(frame.type == 2);
    CHECK(decoder.next(frame) == Result::need_more);
}

TEST_CASE("impossible lengths are refused at once and for good") {
    for (const Bytes& header : {Bytes{0, 0}, Bytes{0xff, 0xff}}) {
        net::FrameDecoder decoder;
        decoder.feed(header);
        net::Frame frame;
        CHECK(decoder.next(frame) == Result::malformed);
        decoder.feed(net::encode_frame(1, {}));
        CHECK(decoder.next(frame) == Result::malformed);
    }
}

TEST_CASE("the largest possible snapshot fits in a frame and round-trips") {
    const auto original = full_snapshot();
    const auto copy = net::decode_snapshot(unframe(net::encode(original)));
    REQUIRE(copy);
    CHECK(copy->tick == original.tick);
    CHECK(copy->level == 2);
    CHECK(copy->round == 3);
    CHECK(copy->phase == original.phase);
    CHECK(copy->phase_ticks == 300);
    CHECK(copy->self == 40000);
    CHECK(copy->heard == 987654);
    CHECK(copy->velocity == original.velocity);
    CHECK(copy->on_ground);
    CHECK(copy->pulse == 200);
    CHECK(copy->ammo == 17);
    CHECK(copy->reloading);
    REQUIRE(copy->team.size() == 4);
    CHECK(copy->team[3].id == 4);
    CHECK(copy->team[3].health == 75);
    CHECK(copy->team[3].down);
    CHECK(copy->team[3].revive == 99);
    CHECK(copy->team[3].revives == 5);
    REQUIRE(copy->characters.size() == 16);
    CHECK(copy->characters[2].id == 40002);
    CHECK(copy->characters[2].down);
    CHECK_FALSE(copy->characters[3].down);
    CHECK(copy->characters[3].carrying);
    CHECK(copy->characters[3].position == original.characters[3].position);
    CHECK(copy->characters[3].pitch == doctest::Approx(-0.25f).epsilon(0.001));
    REQUIRE(copy->monsters.size() == 24);
    CHECK(copy->monsters[1].kind == sim::MonsterKind::crawler);
    CHECK(copy->monsters[1].action == sim::MonsterAction::leaping);
    CHECK(copy->monsters[1].target == 3);
    CHECK_FALSE(copy->monsters[1].shadow_only);
    CHECK(copy->monsters[1].on_ceiling);
    CHECK_FALSE(copy->monsters[1].climbing);
    CHECK(copy->monsters[1].yaw == doctest::Approx(-3.0f).epsilon(0.001));
    REQUIRE(copy->jobs.size() == 8);
    CHECK(copy->jobs[7].progress == 77);
    CHECK(copy->jobs[7].active);
    CHECK(copy->jobs[7].carrier == 2);
    REQUIRE(copy->events.size() == 64);
    CHECK(copy->events[0].kind == sim::EventKind::kill_cam);
    CHECK(copy->events[63].kind == sim::EventKind::warning);
    CHECK(copy->events[63].position.y == 63.0f);
    REQUIRE(copy->projectiles.size() == 64);
    CHECK(copy->projectiles[63].id == 70063);
    CHECK(copy->projectiles[63].position == original.projectiles[63].position);
}

TEST_CASE("the other messages round-trip") {
    CHECK(net::decode_hello(unframe(net::encode(net::Hello{3, "Ann"})))->name == "Ann");
    CHECK(net::decode_welcome(unframe(net::encode(net::Welcome{2})))->player_id == 2);
    CHECK(net::decode_reject(unframe(net::encode(net::Reject{"full"})))->reason == "full");
    const auto roster = net::decode_roster(unframe(net::encode(net::Roster{{1, "A"}, {4, "B"}})));
    REQUIRE(roster->size() == 2);
    CHECK((*roster)[1].name == "B");
    const auto input = net::decode_input(unframe(net::encode(sim::PlayerInput{33, 1.0f, -1.0f, 70000})));
    CHECK(input->buttons == 33);
    CHECK(input->sequence == 70000);
    CHECK(input->yaw == 1.0f);
}

TEST_CASE("invalid messages are refused") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK_FALSE(net::decode_input(unframe(net::encode(sim::PlayerInput{0, nan, 0}))));
    CHECK_FALSE(net::decode_input(unframe(net::encode(sim::PlayerInput{0x100, 0, 0}))));
    CHECK_FALSE(net::decode_welcome(unframe(net::encode(net::Welcome{9}))));
    CHECK_FALSE(net::decode_input(unframe(net::encode(net::Hello{1, "wrong type"}))));

    sim::Snapshot odd = full_snapshot();
    odd.level = static_cast<std::uint8_t>(sim::levels().size());  // one too many
    CHECK_FALSE(net::decode_snapshot(unframe(net::encode(odd))));
    odd = full_snapshot();
    odd.monsters[5].position.x = nan;
    CHECK_FALSE(net::decode_snapshot(unframe(net::encode(odd))));
    odd = full_snapshot();
    odd.monsters[5].kind = static_cast<sim::MonsterKind>(9);
    CHECK_FALSE(net::decode_snapshot(unframe(net::encode(odd))));

    auto frame = unframe(net::encode(sim::PlayerInput{}));
    frame.payload.push_back(0);
    CHECK_FALSE(net::decode_input(frame));  // too long
    frame.payload.resize(3);
    CHECK_FALSE(net::decode_input(frame));  // too short
}

TEST_CASE("random bytes never crash a decoder") {
    std::mt19937 random(1);
    for (int i = 0; i < 20000; ++i) {
        net::Frame frame;
        frame.type = static_cast<std::uint8_t>(random() % 24);
        frame.payload.resize(random() % 200);
        for (auto& byte : frame.payload) byte = static_cast<std::uint8_t>(random());
        net::decode_hello(frame);
        net::decode_input(frame);
        net::decode_welcome(frame);
        net::decode_reject(frame);
        net::decode_roster(frame);
        net::decode_snapshot(frame);
    }
}
