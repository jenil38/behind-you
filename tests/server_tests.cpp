#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <memory>
#include <random>
#include <thread>
#include <vector>

#include "bot/player.hpp"
#include "client_core/net_client.hpp"
#include "host/host.hpp"
#include "server/server.hpp"

using client::NetClient;
using Status = NetClient::Status;

namespace {

struct Fixture {
    server::Server server;
    explicit Fixture(int level = 0)
        : server({.port = 0, .loopback_only = true, .first_level = level}) {}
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
math::Vec3 position_of(const sim::Snapshot& view, sim::PlayerId id) {
    for (const auto& character : view.characters) {
        if (character.look == id) return character.position;
    }
    FAIL("player is missing");
    return {};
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
    const auto before = position_of(latest(bob), ann.player_id());
    ann.send_input({.buttons = sim::button_forward, .yaw = -math::pi / 2});
    REQUIRE(until([&] {
        return math::length(position_of(latest(bob), ann.player_id()) - before) > 1.0f;
    }));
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
    cheat.queue(net::encode(sim::Snapshot{}));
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
    const auto before = position_of(latest(ann), ann.player_id());
    for (int i = 0; i < 60; ++i) pump();
    CHECK(math::length(position_of(latest(ann), ann.player_id()) - before) < 0.01f);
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

TEST_CASE_FIXTURE(Fixture, "sending inputs faster than the ticks makes nobody faster") {
    auto& ann = connect("Ann");
    auto& bob = connect("Bob");
    REQUIRE(until([&] { return ann.status() == Status::playing && bob.status() == Status::playing; }));
    REQUIRE(until([&] { return !ann.take_snapshots().empty(); }));
    pump();
    const math::Vec3 a = position_of(latest(ann), 1);
    const math::Vec3 b = position_of(latest(bob), 2);
    for (int i = 0; i < 60; ++i) {
        for (int k = 0; k < 6; ++k) ann.send_input({.buttons = sim::button_forward, .yaw = -math::pi / 2});
        bob.send_input({.buttons = sim::button_forward, .yaw = -math::pi / 2});
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        pump();
    }
    const float ann_went = position_of(latest(ann), 1).x - a.x;
    const float bob_went = position_of(latest(bob), 2).x - b.x;
    CHECK(bob_went > 4.0f);
    CHECK(ann_went == doctest::Approx(bob_went).epsilon(0.1));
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

TEST_CASE("a hunter is never sent to its victim, whatever the client asks for") {
    Fixture game(1);  // under ground, where nothing at all may give it away
    auto& ann = game.connect("Ann");
    auto& bob = game.connect("Bob");
    REQUIRE(game.until([&] {
        return ann.status() == Status::playing && bob.status() == Status::playing;
    }));
    int seen_by_the_other = 0;
    for (int i = 0; i < 40 * sim::ticks_per_second; ++i) {
        for (NetClient* client : {&ann, &bob}) {
            client->send_input({.buttons = sim::all_buttons, .yaw = static_cast<float>(i) * 0.01f});
        }
        game.pump();
        for (NetClient* client : {&ann, &bob}) {
            for (const sim::Snapshot& view : client->take_snapshots()) {
                const bool down = std::any_of(view.team.begin(), view.team.end(), [&](const auto& p) {
                    return p.id == client->player_id() && p.down;
                });
                for (const sim::MonsterState& m : view.monsters) {
                    const bool mine = m.target == client->player_id();
                    seen_by_the_other += !mine;
                    // Only a mimic that has been found out may be seen by its own prey.
                    const bool allowed = !mine || down || m.action == sim::MonsterAction::dying ||
                                         m.kind == sim::MonsterKind::mimic ||
                                         view.phase == sim::Phase::failed;
                    REQUIRE(allowed);
                }
            }
        }
    }
    CHECK(seen_by_the_other > 100);
}

TEST_CASE("computer players get work done over a real connection") {
    Fixture game;
    std::vector<std::unique_ptr<bot::Player>> bots;
    for (int i = 0; i < 3; ++i) {
        bots.push_back(std::make_unique<bot::Player>("127.0.0.1", game.server.port(), i, 5u + i));
    }
    auto& watcher = game.connect("Ann");
    bool delivered = false;
    for (int i = 0; i < 60 * sim::ticks_per_second && !delivered; ++i) {
        game.pump();
        for (auto& bot : bots) REQUIRE(bot->update());
        for (const sim::Snapshot& view : watcher.take_snapshots()) {
            delivered |= std::any_of(view.jobs.begin(), view.jobs.end(),
                                     [](const sim::JobState& job) { return job.progress == 255; });
        }
        if (i % 30 == 0) watcher.send_input({});
    }
    CHECK(delivered);
}

TEST_CASE("a hosted game fills up with computer players that make room for people") {
    host::Host game({.open_to_network = false, .bots = 3});
    std::vector<std::unique_ptr<NetClient>> people;
    const auto team_size = [&](std::size_t wanted) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
        std::size_t size = 0;
        while (std::chrono::steady_clock::now() < deadline && size != wanted) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            for (auto& person : people) {
                person->poll();
                person->send_input({});
                for (const sim::Snapshot& view : person->take_snapshots()) size = view.team.size();
            }
        }
        return size;
    };
    people.push_back(std::make_unique<NetClient>("127.0.0.1", game.port(), "Ann"));
    CHECK(team_size(4) == 4);  // three computer players came along
}

TEST_CASE("a game open to friends always keeps a place free for the next one") {
    host::Host game({.keep_place_free = true, .bots = 3});
    std::vector<std::unique_ptr<NetClient>> people;
    const auto settles_at = [&](std::size_t wanted) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
        int steady = 0;
        while (std::chrono::steady_clock::now() < deadline && steady < 60) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            for (auto& person : people) {
                person->poll();
                person->send_input({});
                for (const sim::Snapshot& view : person->take_snapshots()) steady = view.team.size() == wanted ? steady + 1 : 0;
            }
        }
        return steady >= 60;
    };
    for (const std::size_t team : {3u, 3u, 3u, 4u}) {
        people.push_back(std::make_unique<NetClient>("127.0.0.1", game.port(), "Friend"));
        CHECK(settles_at(team));
        CHECK(people.back()->status() == Status::playing);
    }
}
