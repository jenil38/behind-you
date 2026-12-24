#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>
#include <glad/gl.h>

#include <array>
#include <stdexcept>

#include "render/frame.hpp"
#include "render/mesh.hpp"
#include "render/shader.hpp"
#include "render/window.hpp"

namespace {

constexpr const char* vertex_source = R"(#version 430 core
layout(location = 0) in vec3 position;
void main() { gl_Position = vec4(position, 1.0); })";

constexpr const char* white = R"(#version 430 core
out vec4 pixel;
void main() { pixel = vec4(1.0); })";

// A hidden window's own framebuffer has undefined contents, so draw off-screen.
struct Offscreen {
    static constexpr int size = 64;
    GLuint framebuffer = 0;
    GLuint color = 0;
    Offscreen() {
        glGenFramebuffers(1, &framebuffer);
        glGenRenderbuffers(1, &color);
        glBindRenderbuffer(GL_RENDERBUFFER, color);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size, size);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
        REQUIRE(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    }
    ~Offscreen() {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteRenderbuffers(1, &color);
    }
    static int red_at(int x, int y) {
        std::array<unsigned char, 4> pixel{};
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel[0];
    }
};

}  // namespace

TEST_CASE("a triangle covers the centre and leaves the corner clear") {
    const render::Window window({.width = 64, .height = 64, .visible = false});
    const Offscreen target;
    const render::Shader shader(vertex_source, white);
    const std::array triangle{
        render::Vertex{{-0.5f, -0.5f, 0.0f}, {}},
        render::Vertex{{0.5f, -0.5f, 0.0f}, {}},
        render::Vertex{{0.0f, 0.5f, 0.0f}, {}},
    };
    const render::Mesh mesh(triangle);

    render::begin_frame({Offscreen::size, Offscreen::size}, 0.0f, 0.0f, 0.0f);
    shader.use();
    mesh.draw();

    CHECK(target.red_at(32, 32) == 255);
    CHECK(target.red_at(2, 2) == 0);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("a broken shader reports the driver's message") {
    const render::Window window({.width = 64, .height = 64, .visible = false});
    CHECK_THROWS_AS(render::Shader(vertex_source, "#version 430 core\nnonsense"),
                    std::runtime_error);
}
