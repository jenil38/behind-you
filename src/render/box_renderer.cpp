#include "render/box_renderer.hpp"

#include <glad/gl.h>

#include <algorithm>
#include <vector>

namespace render {
namespace {

using math::Vec3;

constexpr Vec3 sky{0.045f, 0.060f, 0.110f};

constexpr const char* vertex_source = R"(#version 430 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
uniform mat4 model;
uniform mat4 view_projection;
out vec3 world_position;
out vec3 world_normal;
void main() {
    vec4 world = model * vec4(position, 1.0);
    world_position = world.xyz;
    // The inverse transpose keeps normals perpendicular on stretched boxes.
    world_normal = mat3(transpose(inverse(model))) * normal;
    gl_Position = view_projection * world;
})";

constexpr const char* fragment_source = R"(#version 430 core
in vec3 world_position;
in vec3 world_normal;
uniform vec3 color;
uniform float glow;
uniform float grid;
uniform vec3 eye;
uniform vec3 sky;
out vec4 pixel;

const vec3 to_sun = normalize(vec3(0.45, 1.0, 0.30));
const vec3 sun_light = vec3(1.00, 0.93, 0.82);
const vec3 sky_light = vec3(0.34, 0.42, 0.58);
const vec3 ground_light = vec3(0.16, 0.14, 0.15);

// 1 on a grid line, 0 between. fwidth keeps lines one pixel soft at any
// distance; the fade avoids shimmer where they get too dense.
float grid_line(vec3 normal) {
    vec3 n = abs(normal);
    vec2 p = n.y > 0.5 ? world_position.xz : (n.x > 0.5 ? world_position.zy : world_position.xy);
    vec2 width = fwidth(p);
    vec2 distance_to_line = abs(fract(p - 0.5) - 0.5);
    vec2 line = 1.0 - smoothstep(vec2(0.015), vec2(0.015) + width * 1.5, distance_to_line);
    return max(line.x, line.y) * clamp(1.0 - max(width.x, width.y) * 3.0, 0.0, 1.0);
}

void main() {
    vec3 normal = normalize(world_normal);
    vec3 to_eye = normalize(eye - world_position);
    float sun = max(dot(normal, to_sun), 0.0);
    float shine = pow(max(dot(normal, normalize(to_sun + to_eye)), 0.0), 40.0) * 0.12;
    vec3 ambient = mix(ground_light, sky_light, normal.y * 0.5 + 0.5);
    vec3 surface = mix(color, color * 1.9 + 0.03, grid * grid_line(normal));
    vec3 lit = surface * (ambient + sun_light * sun) + sun_light * shine;
    lit = mix(lit, color, glow);

    float haze = 1.0 - exp(-length(eye - world_position) * 0.011);
    lit = mix(lit, sky, haze * (1.0 - glow));
    // Light adds up linearly but screens are not linear, so convert at the end.
    pixel = vec4(pow(lit, vec3(1.0 / 2.2)), 1.0);
})";

std::vector<Vertex> cube_vertices() {
    std::vector<Vertex> out;
    for (int axis = 0; axis < 3; ++axis) {
        for (const float side : {-1.0f, 1.0f}) {
            Vec3 normal;
            normal[axis] = side;
            Vec3 across;
            across[(axis + 1) % 3] = 1.0f;
            const Vec3 up = math::cross(normal, across);
            const auto corner = [&](float a, float b) {
                return Vertex{(normal + across * a + up * b) * 0.5f, normal};
            };
            // Counter-clockwise seen from outside, which marks the front face.
            for (const Vertex& v : {corner(-1, -1), corner(1, -1), corner(1, 1), corner(-1, -1),
                                    corner(1, 1), corner(-1, 1)}) {
                out.push_back(v);
            }
        }
    }
    return out;
}

}  // namespace

BoxRenderer::BoxRenderer() : shader_(vertex_source, fragment_source), cube_(cube_vertices()) {}

void BoxRenderer::begin(Size size, const Camera& camera) {
    glViewport(0, 0, size.width, size.height);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_MULTISAMPLE);
    glDisable(GL_BLEND);
    glClearColor(std::pow(sky.x, 1 / 2.2f), std::pow(sky.y, 1 / 2.2f), std::pow(sky.z, 1 / 2.2f),
                 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // A minimised window has height 0.
    const float aspect =
        static_cast<float>(std::max(size.width, 1)) / static_cast<float>(std::max(size.height, 1));
    shader_.use();
    shader_.set("view_projection",
                math::perspective(camera.vertical_fov, aspect, 0.05f, 120.0f) *
                    math::view_matrix(camera.position, camera.yaw, camera.pitch));
    shader_.set("eye", camera.position);
    shader_.set("sky", sky);
}

void BoxRenderer::draw(const math::Mat4& transform, const Material& material) {
    shader_.set("model", transform);
    shader_.set("color", material.color);
    shader_.set("glow", material.glow);
    shader_.set("grid", material.grid);
    cube_.draw();
}

void BoxRenderer::clear_depth() { glClear(GL_DEPTH_BUFFER_BIT); }

}  // namespace render
