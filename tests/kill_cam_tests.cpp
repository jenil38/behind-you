#include <doctest.h>

#include <cmath>
#include <random>
#include <vector>

#include "client_core/kill_cam.hpp"
#include "sim/navigation.hpp"

using math::Vec3;

namespace {

bool inside_something(const sim::Level& level, Vec3 point) {
    const sim::Aabb lens{point, {0.1f, 0.1f, 0.1f}};
    for (const sim::LevelBox& solid : level.boxes) {
        if (sim::overlaps(lens, solid.box)) return true;
    }
    return false;
}

}  // namespace

TEST_CASE("the second camera sees every monster, and its face, anywhere in every level") {
    std::minstd_rand random(5);
    const auto between = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); };
    constexpr float tallest[] = {1.8f, 0.7f, 1.8f, 2.9f};
    for (int index = 0; index < static_cast<int>(sim::levels().size()); ++index) {
        const sim::Level& level = sim::levels()[static_cast<std::size_t>(index)];
        CAPTURE(level.name);
        int tried = 0;
        int blocked = 0;
        int cramped = 0;
        int from_behind = 0;
        int beside_someone = 0;
        while (tried < 400) {
            sim::MonsterState monster;
            monster.id = 7;
            monster.kind = static_cast<sim::MonsterKind>(tried % 4);
            const float half = tallest[tried % 4] / 2;
            const sim::NavGrid& floor = monster.kind == sim::MonsterKind::warden ? sim::navigation(index).wide : sim::navigation(index).floor;
            Vec3 at{between(level.low.x, level.high.x), 0.0f, between(level.low.z, level.high.z)};
            at.y = floor.height_at(at);
            const float angle = between(-math::pi, math::pi);
            const Vec3 feet = at + Vec3{std::sin(angle), 0, std::cos(angle)} * between(1.2f, 10.0f);
            const Vec3 killer = feet + Vec3{0, sim::player_half.y, 0};
            monster.position = at + Vec3{0, half, 0};
            monster.yaw = between(-math::pi, math::pi);
            if (!floor.can_stand(at) || !floor.can_stand(feet) || std::abs(floor.height_at(feet) - at.y) > 0.1f ||
                !sim::clear_line(level, killer + Vec3{0, sim::eye_height, 0}, monster.position)) {
                continue;
            }
            ++tried;
            client::KillCam cam;
            const Vec3 others[] = {killer};
            cam.begin(level, monster, killer, others);
            REQUIRE(cam.running());
            bool clear = true;
            float closest = 100.0f;
            float apart = 100.0f;
            while (cam.running()) {
                const client::KillCam::View view = cam.view(monster.position);
                clear &= !inside_something(level, view.position) && sim::clear_line(level, view.position, monster.position);
                closest = std::min(closest, math::length(view.position - monster.position));
                apart = std::min(apart, math::length(view.position - killer));
                const Vec3 to = math::normalize(monster.position - view.position);
                CHECK(math::dot(to, math::look_direction(view.yaw, view.pitch)) > 0.93f);
                cam.advance(0.2f);
            }
            blocked += !clear;
            cramped += closest < 1.2f;
            beside_someone += apart < 0.8f;
            const Vec3 seen_from = cam.view(monster.position).position - monster.position;
            from_behind += math::dot(math::normalize(Vec3{seen_from.x, 0, seen_from.z}), math::look_direction(monster.yaw, 0)) < 0.0f;
        }
        CHECK(blocked == 0);
        CHECK(cramped <= 8);
        CHECK(beside_someone <= 8);
        CHECK(from_behind <= 12);  // with its face to a wall there is no other way
    }
}

TEST_CASE("the second camera looks up at what is still on the ceiling, and follows it down") {
    const sim::Level& level = sim::levels()[1];
    REQUIRE(level.ceiling > 3.0f);
    sim::MonsterState crawler{.id = 7, .kind = sim::MonsterKind::crawler, .position = {-10, level.ceiling - 0.35f, 0}};
    client::KillCam cam;
    cam.begin(level, crawler, {-5, 0.9f, 0}, {});
    for (; cam.running(); cam.advance(0.1f)) {
        const client::KillCam::View view = cam.view(crawler.position);
        const Vec3 to = math::normalize(crawler.position - view.position);
        const Vec3 look = math::look_direction(view.yaw, view.pitch);
        CHECK(std::abs(std::asin(to.y) - std::asin(look.y)) < 0.45f * view.vertical_fov);  // inside the picture
        crawler.position.y = std::max(crawler.position.y - 0.18f, 0.35f);
    }
    CHECK(crawler.position.y == doctest::Approx(0.35f));
}

TEST_CASE("the second camera keeps the head of a leaping monster in the picture") {
    const sim::Level& level = sim::levels()[0];
    for (const float up : {0.0f, 0.4f, 0.8f, 1.2f}) {
        CAPTURE(up);
        const Vec3 feet = level.player_spawns.front();
        const sim::MonsterState mimic{.id = 7, .kind = sim::MonsterKind::mimic, .position = feet + Vec3{0, 0.9f + up, 0}};
        client::KillCam cam;
        cam.begin(level, mimic, feet + Vec3{3, 0.9f, 0}, {});
        cam.advance(0.3f);
        const client::KillCam::View view = cam.view(mimic.position);
        const Vec3 head = math::normalize(mimic.position + Vec3{0, 0.85f, 0} - view.position);
        CHECK(std::asin(head.y) - view.pitch < 0.39f * view.vertical_fov);  // below the black bar
    }
}

TEST_CASE("time runs slowly during a kill-cam, but not for long") {
    client::KillCam cam;
    CHECK_FALSE(cam.running());
    CHECK(cam.pace() == 1.0f);
    CHECK(cam.veil() == 0.0f);
    cam.begin(sim::levels()[0], {.id = 3, .position = {-20, 0.9f, -1}}, {-16, 0.9f, -1}, {});
    float world = 0.0f;
    float real = 0.0f;
    while (cam.running()) {
        CHECK(cam.pace() < 0.5f);
        world += cam.pace() / 60.0f;
        real += 1.0f / 60.0f;
        cam.advance(1.0f / 60.0f);
    }
    CHECK(real == doctest::Approx(sim::kill_cam_seconds).epsilon(0.02));
    // A dead monster is gone after 1.6 seconds, and sinks into the ground after one.
    CHECK(world > 0.5f);
    CHECK(world < 0.95f);
    CHECK(cam.veil() > 0.9f);  // black at the cut back
    cam.advance(0.5f);
    CHECK(cam.veil() == 0.0f);
}

TEST_CASE("a kill-cam can be skipped, and ends as softly as otherwise") {
    client::KillCam cam;
    cam.begin(sim::levels()[1], {.id = 3, .position = {-10, 0.9f, 0}}, {-6, 0.9f, 0}, {});
    cam.advance(0.5f);
    cam.skip();
    CHECK(cam.running());
    CHECK(cam.veil() < 0.05f);
    cam.advance(0.17f);
    CHECK_FALSE(cam.running());
    CHECK(cam.veil() > 0.9f);
    cam.skip();  // too late to matter
    CHECK_FALSE(cam.running());
}
