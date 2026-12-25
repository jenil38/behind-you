#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "math/mat4.hpp"
#include "math/vec3.hpp"
#include "render/mesh_builder.hpp"
#include "render/window.hpp"

namespace render {

// A flat panel that shines towards cross(half_u, half_v).
struct Lamp {
    math::Vec3 center;
    math::Vec3 half_u;
    math::Vec3 half_v;
    Rgb color;
    float brightness = 10.0f;
    bool failing = false;  // follows Scene::failing_power
};

enum class Weather : std::uint8_t { indoors, sunset, storm };

// Lettering and signs, as red, green, blue and coverage from 0 to 255. Row 0 is at
// the bottom.
struct Picture {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

// Everything the renderer has to know about a level.
struct LevelLook {
    Weather weather = Weather::indoors;
    std::vector<SolidBox> boxes;
    std::vector<Lamp> lamps;
    MeshData mesh;
    MeshData prints;  // thin layers of paint, made of Material::print
    Picture picture;  // what is printed on them
    math::Vec3 low;   // corners of the space things can move in
    math::Vec3 high;
    math::Vec3 mirror_point;  // where the surroundings that shiny things reflect are captured
    math::Vec3 sun;           // direction towards it; zero without one
    Rgb sun_color;
    Rgb haze;
    float haze_density = 0.01f;  // per metre
    float water = -1.0f;         // height of the surface; below 0 when dry
    float wetness = 0.0f;        // of the ground: 0 dry, 1 after hours of rain
    float exposure = 1.0f;
};

struct Camera {
    math::Vec3 position;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float roll = 0.0f;
    float vertical_fov = 1.2f;
};

using MeshId = std::uint32_t;
inline constexpr MeshId no_mesh = 0xffffffff;

// A mesh somewhere in the world this frame.
struct Instance {
    MeshId mesh = 0;
    std::uint32_t first_bone = 0;  // into Scene::bones
    Rgb tint;                      // multiplies the mesh's own
    Rgb glow{0, 0, 0};
    Rgb outline{0, 0, 0};  // light along its edges, so that it stands out from what is behind
    bool visible = true;
    bool casts_shadow = true;
    bool mirrored = true;  // shows up in water and puddles
    MeshId rough = no_mesh;  // a simpler version for shadows, mirror images and distance
};

struct Flashlight {
    math::Vec3 position;
    math::Vec3 direction;
    float power = 1.0f;
};

// A ring spreading over the water.
struct Ripple {
    float x = 0.0f;
    float z = 0.0f;
    float age = 0.0f;  // seconds
    float strength = 1.0f;
};

enum class ParticleKind : std::uint8_t { puff, spark, drop, flash };

struct Particle {
    math::Vec3 position;
    float size = 0.1f;
    math::Vec3 stretch;  // drawn out along this, for things that move fast
    float opacity = 1.0f;
    Rgb color;
    ParticleKind kind = ParticleKind::puff;
};

// Bullet holes and scorch marks.
struct Mark {
    math::Vec3 position;
    math::Vec3 normal;
    float size = 0.1f;
    float seed = 0.0f;
};

struct Scene {
    Camera camera;
    float time = 0.0f;  // seconds
    std::vector<math::Mat4> bones;
    std::vector<math::Mat4> bones_before;  // where each of them was one frame ago
    std::vector<Instance> instances;
    std::vector<Instance> in_hand;     // drawn over everything, with their own lens
    std::vector<Flashlight> flashlights;  // the first belongs to the camera
    std::vector<math::Vec3> feet;      // where bodies darken the ground
    std::vector<Ripple> ripples;
    std::vector<Particle> particles;
    std::vector<Mark> marks;
    float failing_power = 1.0f;  // of the lamps that can fail
    math::Vec3 lightning;        // direction towards the flash
    float flash = 0.0f;          // its strength right now
    float rain = 0.0f;
    // What the player goes through.
    float hurt = 0.0f;
    float dread = 0.0f;
    float gray = 0.0f;
    float fade = 1.0f;  // 0 is black
    float night = 0.0f;  // 1 turns the light cold and dim, as films turn day into night
    float mist = 0.0f;   // fog, per metre; the haze of the level counts when it is thicker
};

enum class Quality : std::uint8_t { low, medium, high, ultra };

struct Timing {
    const char* name = "";
    float milliseconds = 0.0f;
};

// Draws the world in three dimensions. Needs a Window first, and must go before it.
class WorldRenderer {
public:
    explicit WorldRenderer(Quality quality);
    ~WorldRenderer();
    WorldRenderer(const WorldRenderer&) = delete;
    WorldRenderer& operator=(const WorldRenderer&) = delete;

    MeshId add_mesh(const MeshData& mesh);

    // A level needs a few seconds of work on its lighting. load() only starts it;
    // prepare() does some of it, for about this long, and is true once all is done.
    // show() then switches to it.
    void load(const LevelLook& look);
    bool prepare(double seconds);
    float progress() const;
    void show();
    bool has_level() const;

    void draw(const Scene& scene, Size window);

    // Leave this on to keep the frame rate up by drawing fewer pixels when needed.
    // From now on always draws this share of the window's width, however long it takes.
    void fix_resolution(float share);
    // How long a frame is meant to take, if the screen is slower than 60 per second.
    void set_frame_time(float seconds);
    float resolution() const;  // share of the window's width that is drawn
    std::vector<Timing> timings() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace render
