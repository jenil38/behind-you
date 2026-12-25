#include <doctest.h>

#include <algorithm>

#include "client_core/snapshot_buffer.hpp"

namespace {
constexpr double tick = 1.0 / sim::ticks_per_second;

// Someone moving 0.1 along x each tick, so x reveals the displayed time.
sim::Snapshot moving(std::uint32_t t) {
    sim::Snapshot out;
    out.tick = t;
    out.characters.push_back({.id = 1, .look = 1, .position = {t * 0.1f, 0, 0}});
    out.events.push_back({sim::EventKind::shot, 1, {t * 1.0f, 0, 0}});
    return out;
}
}  // namespace

TEST_CASE("nothing to show before the first snapshot") {
    client::SnapshotBuffer buffer;
    buffer.advance(1.0);
    CHECK_FALSE(buffer.sample());
}

TEST_CASE("motion stays smooth when snapshots arrive in uneven bursts") {
    client::SnapshotBuffer buffer;
    std::uint32_t sent = 100;
    buffer.push(moving(sent));
    float previous = 0.0f;
    for (int frame = 0; frame < 600; ++frame) {
        if (frame % 2 == 1) {  // two at once, every other frame
            buffer.push(moving(++sent));
            buffer.push(moving(++sent));
        }
        buffer.advance(tick);
        const float x = buffer.sample()->characters[0].position.x;
        if (frame > 120) {
            CHECK(x - previous == doctest::Approx(0.1f).epsilon(0.08));
            CHECK(sent * 0.1f - x < 0.6f);
        }
        previous = x;
    }
}

TEST_CASE("a stall freezes the picture and recovery catches up") {
    client::SnapshotBuffer buffer;
    for (std::uint32_t t = 100; t < 110; ++t) buffer.push(moving(t));
    buffer.advance(5.0);
    CHECK(buffer.sample()->characters[0].position.x <= 10.91f);
    for (std::uint32_t t = 110; t < 500; ++t) buffer.push(moving(t));
    buffer.advance(tick);
    CHECK(buffer.sample()->characters[0].position.x == doctest::Approx(49.6f).epsilon(0.01));
}

TEST_CASE("a new level jumps instead of sliding across the old one") {
    client::SnapshotBuffer buffer;
    auto from = moving(100);
    auto to = moving(104);
    to.characters[0].position.x += 20.0f;
    buffer.push(from);
    buffer.push(to);
    buffer.advance(tick);
    const float x = buffer.sample()->characters[0].position.x;
    const bool at_an_end = x == from.characters[0].position.x || x == to.characters[0].position.x;
    CHECK(at_an_end);
}

TEST_CASE("every event is delivered once and in order, even when frames skip snapshots") {
    client::SnapshotBuffer buffer;
    std::uint32_t sent = 100;
    buffer.push(moving(sent));
    std::vector<float> received;
    for (int frame = 0; frame < 100; ++frame) {
        for (int i = 0; i < 4; ++i) buffer.push(moving(++sent));
        buffer.advance(4 * tick);
        CHECK(buffer.sample()->events.empty());
        for (const sim::Event& event : buffer.take_events()) received.push_back(event.position.x);
    }
    REQUIRE(received.size() > 380);
    for (std::size_t i = 0; i < received.size(); ++i) {
        REQUIRE(received[i] == 100.0f + static_cast<float>(i));
    }
    CHECK(buffer.take_events().empty());
}

TEST_CASE("slow motion shows every moment in turn, and then returns to the present") {
    client::SnapshotBuffer buffer;
    std::uint32_t sent = 100;
    buffer.push(moving(sent));
    const auto frame = [&](double pace) {
        buffer.push(moving(++sent));
        buffer.advance(tick, pace);
        return buffer.sample()->characters[0].position.x;
    };
    float x = 0.0f;
    for (int i = 0; i < 120; ++i) x = frame(1.0);
    std::vector<float> seen;
    buffer.take_events();
    for (int i = 0; i < 120; ++i) {
        const float now = frame(0.25);
        CHECK(now - x == doctest::Approx(0.025f).epsilon(0.02));
        x = now;
        for (const sim::Event& event : buffer.take_events()) seen.push_back(event.position.x);
    }
    CHECK(seen.size() >= 29);
    CHECK(seen.size() <= 31);
    CHECK(sent * 0.1f - x > 8.0f);
    x = frame(1.0);
    CHECK(sent * 0.1f - x < 0.5f);
    // Nothing got lost on the way: it is up to the caller what is still of interest.
    for (const sim::Event& event : buffer.take_events()) seen.push_back(event.position.x);
    for (std::size_t i = 1; i < seen.size(); ++i) REQUIRE(seen[i] == seen[i - 1] + 1.0f);
}
