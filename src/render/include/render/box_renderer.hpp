#pragma once

#include "math/mat4.hpp"
#include "render/mesh.hpp"
#include "render/shader.hpp"
#include "render/window.hpp"

namespace render {

struct Camera {
    math::Vec3 position;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float vertical_fov = 1.2f;
};

struct Material {
    math::Vec3 color{1.0f, 1.0f, 1.0f};
    float glow = 0.0f;  // 0 is lit normally, 1 ignores the lighting
    float grid = 0.0f;  // strength of the 1 metre grid lines
};

// Draws lit boxes, which is all the arena is made of.
class BoxRenderer {
public:
    BoxRenderer();

    // Clears the screen and starts a frame seen from the camera.
    void begin(Size size, const Camera& camera);
    // `transform` places a box running from -0.5 to 0.5 on each axis.
    void draw(const math::Mat4& transform, const Material& material);
    // What is drawn next appears in front of everything so far.
    void clear_depth();

private:
    Shader shader_;
    Mesh cube_;
};

}  // namespace render
