#include <doctest.h>

#include <chrono>
#include <functional>
#include <memory>
#include <random>
#include <thread>
#include <vector>

#include "client_core/net_client.hpp"
#include "server/server.hpp"

using client::NetClient;
using Status = NetClient::Status;

namespace {

struct Fixture {
    server::Server server{{.port = 0, .loopback_only = true}};
    std::vector<std::unique_ptr<NetClient>> clients;

    NetClient& connect(const std::string& name) {
        clients.push_back(std::make_unique<NetClient>("127.0.0.1", server.port(), name));
        return *clients.back();
    }
    net::Socket raw() { return net::Socket::connect("127.0.0.1", server.port()); }

    void pump() {
        server.tick();
        for (auto& client : clients) client->poll();
    }
    bool until(const std::function<bool()>& done) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (std::chrono::steady_clock::now() < deadline) {
            pump();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }
};

sim::Snapshot latest(NetClient& client) {
    auto snapshots = client.take_snapshots();
    REQUIRE_FALSE(snapshots.empty());
    return snapshots.back();
}

}  // namespace

TEST_CASE_FIXTURE(Fixture, "two clients join, see each other and see movement") {
    auto& ann = connect("Ann");
    auto& bob = connect("  Bob\n\x01 ");
    REQUIRE(until([&] {
        return ann.status() == Status::playing && bob.status() == Status::playing &&
               ann.name_of(bob.player_id()) == "Bob";
    }));
    CHECK(ann.player_id() != bob.player_id());
    CHECK(bob.name_of(ann.player_id()) == "Ann");

    for (int i = 0; i < 5; ++i) pump();
    const auto position = [&](NetClient& viewer) {
        for (const auto& player : latest(viewer).players) {
            if (player.id == ann.player_id()) return player.position;
        }
        FAIL("Ann is missing");
        return math::Vec3{};
    };
    const auto before = position(bob);
    ann.send_input({.buttons = sim::button_forward});
    REQUIRE(until([&] { return math::length(position(bob) - before) > 1.0f; }));
}

TEST_CASE_FIXTURE(Fixture, "a fifth player is told the game is full; a slot frees up on leaving") {
    for (int i = 0; i < 4; ++i) connect("P" + std::to_string(i));
    REQUIRE(until([&] { return server.player_count() == 4; }));
    auto& fifth = connect("Fifth");
    REQUIRE(until([&] { return fifth.status() == Status::closed; }));
    CHECK(fifth.close_reason() == "The game is full");

    clients.erase(clients.begin());
    REQUIRE(until([&] { return server.player_count() == 3; }));
    auto& sixth = connect("Sixth");
    CHECK(until([&] { return sixth.status() == Status::playing; }));
}

TEST_CASE_FIXTURE(Fixture, "a different version is refused with a reason") {
    net::Connection old{raw()};
    old.queue(net::encode(net::Hello{999, "Old"}));
    old.flush();
    net::Frame frame;
    REQUIRE(until([&] {
        old.receive(4096);
        return old.next_frame(frame) == net::FrameDecoder::Result::frame;
    }));
    CHECK(net::decode_reject(frame)->reason == "Different game version");
    CHECK(until([&] { return server.connection_count() == 0; }));
}

TEST_CASE_FIXTURE(Fixture, "hostile connections are dropped without disturbing the players") {
    auto& ann = connect("Ann");
    REQUIRE(until([&] { return ann.status() == Status::playing; }));

    std::mt19937 random(7);
    for (int round = 0; round < 60; ++round) {
        net::Socket attacker = raw();
        if (round % 2 == 0) {
            attacker.send(net::encode(net::Hello{net::protocol_version, "Mallory"}));
        }
        std::vector<std::uint8_t> junk(1 + random() % 3000);
        for (auto& byte : junk) byte = static_cast<std::uint8_t>(random());
        junk[0] = 0;  // an impossible length, so it is certain to be refused
        if (junk.size() > 1) junk[1] = 0xff;
        attacker.send(junk);
        // Keep it open: the server, not the attacker, has to end this.
        if (junk.size() > 1) {
            REQUIRE(until([&] { return server.connection_count() == 1; }));
        }
    }
    CHECK(until([&] { return server.connection_count() == 1; }));
    CHECK(server.player_count() == 1);
    CHECK(ann.status() == Status::playing);
}

TEST_CASE_FIXTURE(Fixture, "a client cannot send the server's own messages") {
    net::Connection cheat{raw()};
    cheat.queue(net::encode(net::Hello{net::protocol_version, "Cheat"}));
    cheat.flush();
    REQUIRE(until([&] { return server.player_count() == 1; }));
    cheat.queue(net::encode(sim::HitEvent{1, 2, true}));
    cheat.flush();
    CHECK(until([&] { return server.player_count() == 0; }));
}

TEST_CASE_FIXTURE(Fixture, "silent connections time out") {
    const net::Socket silent = raw();
    auto& ann = connect("Ann");
    REQUIRE(until([&] { return server.connection_count() == 2 && server.player_count() == 1; }));
    for (int i = 0; i < 6 * sim::ticks_per_second; ++i) pump();
    CHECK(server.connection_count() == 1);  // never said hello
    for (int i = 0; i < 6 * sim::ticks_per_second; ++i) pump();
    CHECK(server.player_count() == 0);  // joined, then said nothing
    CHECK(until([&] { return ann.status() == Status::closed; }));
}

TEST_CASE_FIXTURE(Fixture, "a player whose connection stalls stops running") {
    auto& ann = connect("Ann");
    REQUIRE(until([&] { return ann.status() == Status::playing; }));
    ann.send_input({.buttons = sim::button_left});
    for (int i = 0; i < 60; ++i) pump();
    const auto before = latest(ann).players[0].position;
    for (int i = 0; i < 60; ++i) pump();
    CHECK(math::length(latest(ann).players[0].position - before) < 0.01f);
}

TEST_CASE_FIXTURE(Fixture, "a client that never reads is dropped, not buffered for ever") {
    net::Connection lazy{raw()};
    lazy.queue(net::encode(net::Hello{net::protocol_version, "Lazy"}));
    lazy.flush();
    REQUIRE(until([&] { return server.player_count() == 1; }));
    for (int i = 0; i < 200000 && server.player_count() == 1; ++i) {
        if (i % 60 == 0) {
            lazy.queue(net::encode(sim::PlayerInput{}));
            lazy.flush();
        }
        server.tick();
    }
    CHECK(server.player_count() == 0);
}

TEST_CASE("connecting where nothing listens fails with a clear error") {
    std::uint16_t port = 0;
    {
        const net::Listener temporary(0, true);
        port = temporary.port();
        CHECK_THROWS_AS(net::Listener(port, true), net::NetError);
    }
    CHECK_THROWS_AS(NetClient("127.0.0.1", port, "Ann"), net::NetError);
}
