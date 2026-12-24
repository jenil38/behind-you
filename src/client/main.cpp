#include <array>
#include <exception>
#include <iostream>

#include "render/frame.hpp"
#include "render/mesh.hpp"
#include "render/shader.hpp"
#include "render/window.hpp"

namespace {

constexpr const char* vertex_source = R"(#version 430 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
out vec3 vertex_color;
void main() {
    gl_Position = vec4(position, 1.0);
    vertex_color = color;
})";

constexpr const char* fragment_source = R"(#version 430 core
in vec3 vertex_color;
out vec4 pixel;
void main() { pixel = vec4(vertex_color, 1.0); })";

constexpr std::array triangle{
    render::Vertex{{-0.5f, -0.5f, 0.0f}, {1.0f, 0.0f, 0.0f}},
    render::Vertex{{0.5f, -0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}},
    render::Vertex{{0.0f, 0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}},
};

}  // namespace

int main() try {
    render::Window window;
    const render::Shader shader(vertex_source, fragment_source);
    const render::Mesh mesh(triangle);

    while (!window.should_close()) {
        window.poll_events();
        render::begin_frame(window.framebuffer_size(), 0.08f, 0.09f, 0.12f);
        shader.use();
        mesh.draw();
        window.swap_buffers();
    }
} catch (const std::exception& error) {
    std::cerr << "Fatal: " << error.what() << '\n';
    return 1;
}
