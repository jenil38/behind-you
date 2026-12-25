#include <doctest.h>
#include <glad/gl.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "client/hud.hpp"
#include "client/level_look.hpp"
#include "client/stage.hpp"
#include "render/lettering.hpp"
#include "render/overlay.hpp"
#include "render/shader.hpp"
#include "render/window.hpp"
#include "render/world_renderer.hpp"

namespace {

// A hidden window's own framebuffer has undefined contents, so draw off-screen.
class Offscreen {
public:
    explicit Offscreen(render::Size size) : size_(size) {
        glGenFramebuffers(1, &framebuffer_);
        glGenRenderbuffers(1, &color_);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
        glBindRenderbuffer(GL_RENDERBUFFER, color_);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size.width, size.height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color_);
        REQUIRE(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    }
    ~Offscreen() {
        glDeleteFramebuffers(1, &framebuffer_);
        glDeleteRenderbuffers(1, &color_);
    }
    Offscreen(const Offscreen&) = delete;
    Offscreen& operator=(const Offscreen&) = delete;

    void use() const { glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_); }
    render::Size size() const { return size_; }
    // Bottom row first.
    std::vector<unsigned char> pixels() const {
        std::vector<unsigned char> out(static_cast<std::size_t>(size_.width * size_.height * 3));
        use();
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, size_.width, size_.height, GL_RGB, GL_UNSIGNED_BYTE, out.data());
        return out;
    }

private:
    render::Size size_;
    GLuint framebuffer_ = 0;
    GLuint color_ = 0;
};

double brightness(const std::vector<unsigned char>& pixels) {
    double sum = 0.0;
    for (const unsigned char v : pixels) sum += v;
    return sum / static_cast<double>(pixels.size());
}
// The largest change of any part of the picture. Averages over blocks, because film
// grain and rain change single pixels all the time.
double difference(const std::vector<unsigned char>& a, const std::vector<unsigned char>& b, render::Size size) {
    constexpr int block = 40;
    double most = 0.0;
    for (int top = 0; top + block <= size.height; top += block) {
        for (int left = 0; left + block <= size.width; left += block) {
            double sum = 0.0;
            for (int y = top; y < top + block; ++y) {
                for (int x = left * 3; x < (left + block) * 3; ++x) {
                    const auto i = static_cast<std::size_t>(y * size.width * 3 + x);
                    sum += static_cast<double>(a[i]) - static_cast<double>(b[i]);
                }
            }
            most = std::max(most, std::abs(sum) / (block * block * 3));
        }
    }
    return most;
}

render::Window& hidden_window() {
    static render::Window window({.width = 320, .height = 180, .title = "Tests", .visible = false});
    return window;
}

}  // namespace

TEST_CASE("A broken shader is reported with the driver's message") {
    hidden_window();
    CHECK_THROWS_AS(render::Shader({"void main() { nonsense }"}, {"void main() {}"}), std::runtime_error);
}

TEST_CASE("Every level can be drawn, with people and monsters in it") {
    hidden_window();
    const client::ModelsPtr models = client::make_models();
    render::WorldRenderer renderer(render::Quality::low);
    renderer.fix_resolution(0.6f);
    client::Stage stage(renderer, *models);
    const Offscreen picture({640, 360});

    for (int level = 0; level < static_cast<int>(sim::levels().size()); ++level) {
        CAPTURE(level);
        renderer.load(client::make_look(level));
        while (!renderer.prepare(0.05)) {
        }
        renderer.show();
        stage.clear();

        sim::Snapshot view;
        view.level = static_cast<std::uint8_t>(level);
        view.phase = sim::Phase::playing;
        view.self = 1;
        const math::Vec3 at = sim::levels()[static_cast<std::size_t>(level)].player_spawns[0] + math::Vec3{0, sim::player_half.y, 0};
        view.characters.push_back({.id = 1, .look = 1, .position = at});
        client::Self self;
        self.yaw = -math::pi / 2;
        // Lamps come on and the picture settles during the first frames.
        const auto draw = [&](int frames) {
            for (int i = 0; i < frames; ++i) {
                stage.update(view, {}, self, 1.0f / 60.0f);
                picture.use();
                renderer.draw(stage.scene(), picture.size());
            }
            CHECK(glGetError() == GL_NO_ERROR);
            return picture.pixels();
        };
        const auto empty = draw(90);
        CHECK(brightness(empty) > 4.0);
        CHECK(brightness(empty) < 200.0);
        const auto again = draw(12);

        view.monsters.push_back({.id = 9, .kind = sim::MonsterKind::stalker, .action = sim::MonsterAction::hunting, .target = 2, .position = at + math::Vec3{2.2f, 0, 0.4f}});
        const auto with_monster = draw(12);
        CHECK(difference(again, with_monster, picture.size()) > 2 * difference(empty, again, picture.size()));
    }
}

TEST_CASE("Texts and shapes land where they are put") {
    hidden_window();
    const Offscreen picture({200, 100});
    picture.use();
    glViewport(0, 0, 200, 100);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    render::Overlay overlay;
    overlay.rectangle(100, 0, 100, 50, {1, 0, 0, 1});
    overlay.flush(picture.size());
    const auto pixels = picture.pixels();
    const auto red = [&](int x, int y) { return pixels[static_cast<std::size_t>(((99 - y) * 200 + x) * 3)]; };
    CHECK(red(150, 25) > 250);
    CHECK(red(50, 25) < 5);
    CHECK(red(150, 75) < 5);
}

TEST_CASE("Every letter has a part of the image to itself and fits into it") {
    using render::Letters;
    using Face = render::Painter::Face;
    for (const Face face : {Face::condensed, Face::plain, Face::title}) {
        for (const int pixels : {4, 11, 36, 158}) {
            CAPTURE(static_cast<int>(face));
            CAPTURE(pixels);
            const Letters letters(face, pixels);
            int right = 0;
            int row = 0;
            for (char c = ' '; c <= '~'; ++c) {
                CAPTURE(c);
                const Letters::Letter& letter = letters.find(c);
                if (letter.sign == c) {  // small letters of the titles are the capitals again
                    CHECK(letter.x >= (letter.y == row ? right : 0));
                    CHECK(letter.y >= row);
                    right = letter.x + letter.width;
                    row = letter.y;
                }
                CHECK(letter.x + letter.width <= Letters::width);
                CHECK(letter.y + letters.part_height() <= letters.height());
                CHECK(letter.advance + 2 * Letters::before <= static_cast<float>(letter.width));
                const std::vector<std::uint8_t> drawn = letters.draw(letter);
                REQUIRE(drawn.size() == static_cast<std::size_t>(letter.width) * static_cast<std::size_t>(letters.part_height()));
                int cut = 0;
                for (std::size_t y = 0; y < drawn.size(); y += static_cast<std::size_t>(letter.width)) {
                    cut += drawn[y] + drawn[y + static_cast<std::size_t>(letter.width) - 1];
                }
                if (face != Face::plain || pixels < 100) {  // on the screen, that one is never so large
                    CHECK(cut == 0);  // nothing sticks out at the sides
                }
                if (pixels > 10 && std::isalnum(static_cast<unsigned char>(c))) {
                    CHECK(*std::max_element(drawn.begin(), drawn.end()) > 100);
                }
            }
            CHECK(letters.find('\x01').sign == '?');
            CHECK(letters.find(static_cast<char>(0xe9)).sign == '?');
        }
    }
}
