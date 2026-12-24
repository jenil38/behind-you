#include <doctest.h>
#include <glad/gl.h>

#include <array>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <vector>

#include "client/hud.hpp"
#include "client/scene.hpp"
#include "render/box_renderer.hpp"
#include "render/overlay.hpp"
#include "render/shader.hpp"
#include "render/window.hpp"

namespace {

using Pixel = std::array<unsigned char, 3>;

// A hidden window's own framebuffer has undefined contents, so draw off-screen.
struct Offscreen {
    render::Size size;
    GLuint framebuffer = 0;
    std::array<GLuint, 2> buffers{};
    explicit Offscreen(render::Size s) : size(s) {
        glGenFramebuffers(1, &framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glGenRenderbuffers(2, buffers.data());
        attach(buffers[0], GL_RGBA8, GL_COLOR_ATTACHMENT0);
        attach(buffers[1], GL_DEPTH_COMPONENT24, GL_DEPTH_ATTACHMENT);
        REQUIRE(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    }
    ~Offscreen() {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteRenderbuffers(2, buffers.data());
    }
    void attach(GLuint buffer, GLenum format, GLenum point) const {
        glBindRenderbuffer(GL_RENDERBUFFER, buffer);
        glRenderbufferStorage(GL_RENDERBUFFER, format, size.width, size.height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, point, GL_RENDERBUFFER, buffer);
    }
    // From the top-left corner, like the overlay.
    Pixel at(int x, int y) const {
        Pixel pixel{};
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(x, size.height - 1 - y, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, pixel.data());
        return pixel;
    }
    // Set ARENA_TEST_IMAGES to a folder to look at what the tests drew.
    void save(const std::string& name) const {
        char folder[512];
        std::size_t length = 0;
        if (getenv_s(&length, folder, "ARENA_TEST_IMAGES") != 0 || length == 0) return;
        std::vector<char> pixels(static_cast<std::size_t>(size.width * size.height * 3));
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, size.width, size.height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
        std::ofstream file(std::string(folder) + "/" + name + ".ppm", std::ios::binary);
        file << "P6\n" << size.width << ' ' << size.height << "\n255\n";
        for (int row = size.height - 1; row >= 0; --row) {
            file.write(pixels.data() + row * size.width * 3, size.width * 3);
        }
    }
};

struct Fixture {
    render::Window window{{.width = 64, .height = 64, .visible = false}};
    Offscreen target{{960, 540}};
    render::BoxRenderer boxes;
    render::Overlay overlay;
};

std::string name_of(sim::PlayerId id) { return id == 1 ? "Jen" : "Bot " + std::to_string(id); }

sim::Snapshot face_off() {
    sim::Snapshot out;
    out.phase = sim::Phase::playing;
    out.players.push_back({.id = 1, .health = 75, .kills = 3, .position = {-16, 0.9f, 17}});
    out.players.push_back(
        {.id = 2, .health = 100, .kills = 5, .position = {-16, 0.9f, 12}, .yaw = math::pi});
    out.players.push_back(
        {.id = 3, .health = 100, .position = {-13, 0.9f, 9}, .yaw = 2.0f, .pitch = 0.3f});
    out.projectiles.push_back({1, 2, {-15, 1.5f, 13}});
    return out;
}

render::Camera eye_of(const sim::PlayerState& player) {
    return {player.position + math::Vec3{0, sim::eye_height, 0}, player.yaw, player.pitch};
}

}  // namespace

TEST_CASE_FIXTURE(Fixture, "boxes appear where the camera looks and nearer ones hide others") {
    const render::Material red{{1, 0, 0}, 1.0f};
    const render::Material green{{0, 1, 0}, 1.0f};
    boxes.begin(target.size, {});
    boxes.draw(math::translation({0, 0, -3}), red);
    boxes.draw(math::translation({0, 0, -6}), green);  // drawn later but further away
    boxes.draw(math::translation({3, 0, -6}), green);
    CHECK(target.at(480, 270) == Pixel{255, 0, 0});
    CHECK(target.at(480 + 197, 270) == Pixel{0, 255, 0});
    CHECK(target.at(480 - 197, 270)[1] < 100);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE_FIXTURE(Fixture, "surfaces facing the sun are brighter") {
    const render::Material grey{{0.5f, 0.5f, 0.5f}};
    boxes.begin(target.size, {{0, 3, 0}, 0, -math::pi / 2 + 0.01f});
    boxes.draw(math::identity(), grey);
    const int top = target.at(480, 270)[0];
    boxes.begin(target.size, {{0, 0, -3}, math::pi, 0});
    boxes.draw(math::identity(), grey);
    CHECK(top > target.at(480, 270)[0] + 40);
}

TEST_CASE_FIXTURE(Fixture, "overlay rectangles and text land on the right pixels") {
    boxes.begin(target.size, {});
    overlay.rectangle(10, 20, 5, 5, {1, 1, 1, 1});
    overlay.text(100, 100, 2, "L", {1, 1, 1, 1});
    overlay.flush(target.size);
    CHECK(target.at(12, 22)[0] == 255);
    CHECK(target.at(16, 22)[0] < 100);
    CHECK(target.at(100, 100)[0] == 255);  // the upright
    CHECK(target.at(108, 100)[0] < 100);   // open top right
    CHECK(target.at(108, 113)[0] == 255);  // the foot
}

TEST_CASE_FIXTURE(Fixture, "the scene shows opponents, and its entities come and go") {
    client::Scene scene;
    const std::size_t arena_only = scene.entity_count();
    auto snapshot = face_off();
    scene.update(snapshot, 1, 0.016f);
    CHECK(scene.entity_count() == arena_only + 3);  // two opponents, one shot

    const auto camera = eye_of(snapshot.players[0]);
    scene.draw(boxes, camera, target.size, true);
    const Pixel body = target.at(480, 330);
    CHECK(body[2] > body[0] + 50);  // player 2 is blue

    client::Hud hud;
    hud.on_hit({1, 2, false}, 1, name_of);
    hud.on_hit({2, 3, true}, 1, name_of);
    hud.draw(overlay, target.size, snapshot, 1, name_of, true);
    overlay.flush(target.size);
    target.save("playing");

    snapshot.players.resize(1);
    snapshot.projectiles.clear();
    scene.update(snapshot, 1, 0.016f);
    CHECK(scene.entity_count() > arena_only);  // sparks
    for (int i = 0; i < 60; ++i) scene.update(snapshot, 1, 0.016f);
    CHECK(scene.entity_count() == arena_only);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE_FIXTURE(Fixture, "every other screen draws without errors") {
    client::Scene scene;
    client::Hud hud;
    auto snapshot = face_off();
    const auto show = [&](const std::string& name, const render::Camera& camera, bool captured) {
        scene.update(snapshot, 1, 0.016f);
        scene.draw(boxes, camera, target.size, false);
        hud.draw(overlay, target.size, snapshot, 1, name_of, captured);
        overlay.flush(target.size);
        target.save(name);
    };
    show("overview", {{-17, 11, 19}, -0.72f, -0.45f}, false);

    hud.on_hit({2, 1, true}, 1, name_of);
    hud.update(0.1f);
    snapshot.players[0].health = 0;
    snapshot.players[0].respawn_ticks = 130;
    show("eliminated", eye_of(snapshot.players[0]), true);

    snapshot.phase = sim::Phase::finished;
    snapshot.phase_ticks = 300;
    snapshot.winner = 2;
    show("finished", eye_of(snapshot.players[0]), true);

    boxes.begin(target.size, {});
    client::Hud::draw_message(overlay, target.size, "NOT CONNECTED",
                              {"No server is running at 127.0.0.1:7777", "PRESS R TO TRY AGAIN"});
    overlay.flush(target.size);
    target.save("message");
    CHECK(glGetError() == GL_NO_ERROR);

    boxes.begin({0, 0}, {});  // a minimised window
    overlay.flush({0, 0});
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE_FIXTURE(Fixture, "a broken shader reports the driver's message") {
    CHECK_THROWS_AS(render::Shader("#version 430 core\nvoid main() {}", "nonsense"),
                    std::runtime_error);
}
