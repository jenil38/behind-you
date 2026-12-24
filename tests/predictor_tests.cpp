#include <doctest.h>

#include <algorithm>
#include <deque>
#include <random>

#include "client_core/predictor.hpp"

namespace {

// A server that hears every input, and is heard, a few ticks late.
struct Delayed {
    sim::World world{7};
    client::Predictor predictor;
    std::deque<sim::PlayerInput> on_the_way;
    std::deque<sim::Snapshot> on_the_way_back;
    std::uint32_t sequence = 0;
    std::size_t delay;

    explicit Delayed(std::size_t ticks) : delay(ticks) {
        world.add_player();
        world.add_player();
    }
    void tick(sim::PlayerInput input) {
        input.sequence = ++sequence;
        predictor.apply(input);
        on_the_way.push_back(input);
        if (on_the_way.size() > delay) {
            world.set_input(1, on_the_way.front());
            on_the_way.pop_front();
        }
        world.step();
        on_the_way_back.push_back(world.view_for(1));
        if (on_the_way_back.size() > delay) {
            predictor.correct(on_the_way_back.front());
            on_the_way_back.pop_front();
        }
    }
    math::Vec3 truth() const {
        const sim::Snapshot view = world.view_for(1);
        return std::find_if(view.characters.begin(), view.characters.end(), [&](const auto& c) { return c.id == view.self; })->position;
    }
};

}  // namespace

TEST_CASE("the own body moves at once and the server ends up agreeing exactly") {
    Delayed game(6);
    std::mt19937 random(3);
    sim::PlayerInput input;
    float worst = 0.0f;
    for (int i = 0; i < 6 * sim::ticks_per_second; ++i) {  // all of it before any monster
        if (i % 20 == 0) {
            input.buttons = static_cast<std::uint16_t>(random() % (sim::button_jump * 2));
            input.yaw = static_cast<float>(random() % 628) / 100.0f - 3.14f;
        }
        if (i < 30) {
            input.buttons = sim::button_forward;  // away from the other player first
            input.yaw = -math::pi / 2;
        }
        game.tick(input);
        if (i > 40) worst = std::max(worst, game.predictor.last_error());
    }
    CHECK(worst < 1e-4f);
    CHECK(game.predictor.unheard() >= 6);
}

TEST_CASE("the first step shows before the server knows about it") {
    Delayed game(10);
    for (int i = 0; i < 60; ++i) game.tick({});
    const math::Vec3 before = *game.predictor.position(1.0f);
    for (int i = 0; i < 5; ++i) game.tick({sim::button_forward, -math::pi / 2, 0});
    CHECK(game.predictor.position(1.0f)->x > before.x + 0.1f);
    CHECK(game.truth().x == doctest::Approx(before.x).epsilon(0.001));
}

TEST_CASE("the server has the last word, without a jolt") {
    client::Predictor predictor;
    sim::Snapshot view;
    view.self = 5;
    view.on_ground = true;
    view.characters.push_back({.id = 5, .look = 1, .position = {-20.0f, 0.901f, 0.0f}});
    predictor.correct(view);
    view.characters[0].position.z = 0.5f;  // something the client could not foresee
    predictor.correct(view);
    CHECK(predictor.position(1.0f)->z == doctest::Approx(0.0f));
    predictor.advance(0.5f);
    CHECK(predictor.position(1.0f)->z == doctest::Approx(0.5f).epsilon(0.02));
    view.characters[0].position = {20.0f, 0.901f, 3.0f};  // far away: no sliding
    predictor.correct(view);
    CHECK(predictor.position(1.0f)->x == doctest::Approx(20.0f));
}
