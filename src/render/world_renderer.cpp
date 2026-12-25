#include "render/world_renderer.hpp"

#include <glad/gl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <string>

#include "frame_data.hpp"
#include "gl_objects.hpp"
#include "gpu_mesh.hpp"
#include "level_gpu.hpp"
#include "shaders.hpp"
#include "shared.hpp"

namespace render {
namespace {

using math::Mat4;
using math::Vec3;

struct Settings {
    int material_size;
    float light_texel;
    int sun_size;
    int spot_size;
    int haze_steps;
    float most_pixels;  // drawn at most, as a share of the window's width
    float mirror_share;
};
Settings settings_for(Quality quality) {
    switch (quality) {
        case Quality::low: return {512, 0.15f, 1024, 512, 6, 0.60f, 0.33f};
        case Quality::medium: return {1024, 0.10f, 2048, 768, 8, 0.80f, 0.40f};
        case Quality::high: return {1024, 0.08f, 2048, 1024, 10, 1.0f, 0.5f};
        case Quality::ultra: return {2048, 0.05f, 4096, 2048, 24, 1.25f, 1.0f};
    }
    return {};
}

constexpr float near_plane = 0.05f;  // also in frame.glsl
constexpr float far_plane = 6000.0f;
constexpr int glow_levels = 6;
constexpr float least_scale = 0.45f;  // of the window's width
constexpr float lean_share = 0.75f;    // see size_share
constexpr float widest_thing = 4.5f;   // metres from its middle: the largest monster with its arms out
constexpr Rgb lightning_color{0.62f, 0.72f, 1.0f};

void bind(GLuint unit, GLenum target, GLuint texture) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(target, texture);
}

void image_2d(GLuint texture, GLenum format, Size size, GLint filter, int levels = 1) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexStorage2D(GL_TEXTURE_2D, levels, format, std::max(size.width, 1), std::max(size.height, 1));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

// For comparing distances while reading.
void shadow_parameters(GLenum target) {
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(target, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(target, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
}

// Undoes a perspective() matrix, also a shaken one.
Mat4 unlens(const Mat4& lens) {
    Mat4 out;
    out.at(0, 0) = 1.0f / lens.at(0, 0);
    out.at(1, 1) = 1.0f / lens.at(1, 1);
    out.at(0, 3) = lens.at(0, 2) / lens.at(0, 0);
    out.at(1, 3) = lens.at(1, 2) / lens.at(1, 1);
    out.at(2, 3) = -1.0f;
    out.at(3, 2) = 1.0f / lens.at(2, 3);
    out.at(3, 3) = lens.at(2, 2) / lens.at(2, 3);
    return out;
}

// From -1..1 to 0..1, which is how textures are read.
Mat4 to_texture() { return math::translation({0.5f, 0.5f, 0.5f}) * math::scaling({0.5f, 0.5f, 0.5f}); }

Mat4 facing(Vec3 direction, Vec3 eye) {
    const Vec3 back = direction * -1.0f;
    const Vec3 x = math::normalize(std::abs(back.y) < 0.99f ? math::cross({0, 1, 0}, back) : Vec3{1, 0, 0});
    return math::inverse_rigid(math::from_axes(x, math::cross(back, x), back, eye));
}

// The same view, looked at through points a little beside the middles of the pixels.
Mat4 shaken(Mat4 lens, float x, float y, Size pixels) {
    lens.at(0, 2) -= 2.0f * x / static_cast<float>(pixels.width);
    lens.at(1, 2) -= 2.0f * y / static_cast<float>(pixels.height);
    return lens;
}

// Numbers from 0 to 1 that fill the space between evenly, however many are taken.
float halton(int i, int base) {
    float out = 0.0f;
    float step = 1.0f;
    for (; i > 0; i /= base) {
        step /= static_cast<float>(base);
        out += step * static_cast<float>(i % base);
    }
    return out;
}

void attach(GLenum where, GLuint texture) {
    glFramebufferTexture2D(GL_FRAMEBUFFER, where, GL_TEXTURE_2D, texture, 0);
}
// New images can hold leftovers of deleted ones.
void blank(GLuint texture) {
    const Framebuffer target;
    const std::array<float, 4> nothing{};
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glClearBufferfv(GL_COLOR, 0, nothing.data());
}

void attach(GLuint framebuffer, std::initializer_list<GLuint> colors, GLuint depth = 0) {
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    std::array<GLenum, 2> slots{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    GLsizei count = 0;
    for (const GLuint color : colors) {
        attach(slots[static_cast<std::size_t>(count++)], color);
    }
    glDrawBuffers(count, slots.data());
    if (depth != 0) {
        attach(GL_DEPTH_ATTACHMENT, depth);
    }
}

constexpr int mirror_levels = 6;

// Images whose size follows the window.
struct Targets {
    Size window;
    Size size;  // the largest frame that will be drawn
    Texture light;
    std::array<Texture, 2> depths;  // this frame and the last one
    Texture motion;  // across the picture since the last frame, of things that move by themselves
    Texture fresh;   // where sparks and rain make the past worthless
    std::array<Texture, 2> haze;
    Texture haze_distances;
    std::array<Texture, 2> past;  // the picture built up so far, and the one before
    std::array<Texture, glow_levels> glow;
    Texture mirror, mirror_depth;
    Size mirror_size;
    std::array<Framebuffer, 2> first, main, loose;
    Framebuffer unlayered, haze_target, mirror_target;

    Targets(Size window_size, Size wanted, const Settings& settings) : window(window_size), size(wanted) {
        image_2d(light, GL_R11F_G11F_B10F, size, GL_NEAREST);
        image_2d(motion, GL_RG16F, size, GL_NEAREST);
        image_2d(fresh, GL_R8, size, GL_NEAREST);
        for (std::size_t i = 0; i < 2; ++i) {
            image_2d(depths[i], GL_DEPTH_COMPONENT32F, size, GL_NEAREST);
            attach(first[i], {motion}, depths[i]);
            attach(main[i], {light}, depths[i]);
            attach(loose[i], {light, fresh}, depths[i]);
        }
        attach(unlayered, {light});

        const Size small{size.width / 4, size.height / 4};
        for (const Texture& texture : haze) {
            image_2d(texture, GL_RGBA16F, small, GL_LINEAR);
        }
        image_2d(haze_distances, GL_R16F, small, GL_NEAREST);
        attach(haze_target, {haze[0], haze_distances});

        for (const Texture& texture : past) {
            image_2d(texture, GL_RGBA16F, window, GL_LINEAR);
        }
        for (int i = 0; i < glow_levels; ++i) {
            image_2d(glow[static_cast<std::size_t>(i)], GL_R11F_G11F_B10F, {window.width >> (i + 1), window.height >> (i + 1)},
                     GL_LINEAR);
        }
        mirror_size = {static_cast<int>(static_cast<float>(window.width) * settings.mirror_share),
                       static_cast<int>(static_cast<float>(window.height) * settings.mirror_share)};
        image_2d(mirror, GL_R11F_G11F_B10F, mirror_size, GL_LINEAR, mirror_levels);
        image_2d(mirror_depth, GL_DEPTH_COMPONENT24, mirror_size, GL_NEAREST);
        attach(mirror_target, {mirror}, mirror_depth);
        for (const GLuint texture : {GLuint(light), GLuint(motion), GLuint(fresh), GLuint(haze[0]), GLuint(haze[1]),
                                     GLuint(haze_distances), GLuint(past[0]), GLuint(past[1])}) {
            blank(texture);
        }
        for (const Texture& texture : glow) {
            blank(texture);
        }
        // Not this one, as its smaller versions are made by the driver. Clearing those as
        // well froze the graphics card now and then (Intel Iris Xe, driver 101.5542).
        const std::vector<std::uint32_t> black(static_cast<std::size_t>(mirror_size.width) * mirror_size.height, 0);
        glBindTexture(GL_TEXTURE_2D, mirror);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, mirror_size.width, mirror_size.height, GL_RGB,
                        GL_UNSIGNED_INT_10F_11F_11F_REV, black.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
};

// Measures how long the GPU takes for each part of a frame, a few frames later.
class Stopwatch {
public:
    void begin() {
        turn_ = (turn_ + 1) % turns.size();
        Turn& turn = turns[turn_];
        if (turn.used > 1) {
            GLint ready = 0;
            glGetQueryObjectiv(turn.queries[turn.used - 1], GL_QUERY_RESULT_AVAILABLE, &ready);
            if (ready) {
                std::array<GLuint64, most> times{};
                for (std::size_t i = 0; i < turn.used; ++i) {
                    glGetQueryObjectui64v(turn.queries[i], GL_QUERY_RESULT, &times[i]);
                }
                const auto smooth = [](float& value, float now) { value += (now - value) * 0.1f; };
                timings.resize(turn.used - 1);
                for (std::size_t i = 0; i + 1 < turn.used; ++i) {
                    timings[i].name = turn.names[i];
                    smooth(timings[i].milliseconds, static_cast<float>(times[i + 1] - times[i]) * 1e-6f);
                }
                last_total = static_cast<float>(times[turn.used - 1] - times[0]) * 1e-6f;
            }
        }
        turn.used = 0;
    }
    // Whatever follows is counted under this name. End with an empty one.
    void part(const char* name) {
        Turn& turn = turns[turn_];
        if (turn.used < most) {
            turn.names[turn.used] = name;
            glQueryCounter(turn.queries[turn.used++], GL_TIMESTAMP);
        }
    }
    std::vector<Timing> timings;
    float last_total = 0.0f;

private:
    static constexpr std::size_t most = 16;
    struct Turn {
        std::array<Query, most> queries;
        std::array<const char*, most> names{};
        std::size_t used = 0;
    };
    std::array<Turn, 4> turns;
    std::size_t turn_ = 0;
};

}  // namespace

struct WorldRenderer::Impl {
    Settings settings;
    Shared shared;
    std::vector<std::unique_ptr<GpuMesh>> meshes;
    std::unique_ptr<LevelGpu> next;
    std::unique_ptr<LevelGpu> level;
    std::unique_ptr<Targets> targets;
    Stopwatch stopwatch;
    bool adaptive = true;
    float scale = 1.0f;
    float frame_time = 1.0f / 60.0f;  // to aim for, in seconds
    float pace = frame_time;          // average of the last frames
    float busy = 0.7f;                // share of that time the graphics card works
    float rest = 1.0f;                // before asking for more pixels again
    // When even the coarsest picture takes too long, all steps that work on the whole
    // window get a smaller one, until the next level.
    float size_share = 1.0f;
    float struggling = 0.0f;  // seconds
    std::chrono::steady_clock::time_point last_frame = std::chrono::steady_clock::now();
    GLuint output = 0;  // framebuffer that gets the finished picture

    Texture sun_still, sun_map;  // without and with things that move
    Vec3 sun_drawn;
    const LevelGpu* sun_level = nullptr;
    struct Patch {
        int x, y, width, height;
    };
    std::vector<Patch> sun_patches;  // where things that move were drawn into sun_map
    Texture spot_maps;
    Texture drops;
    Framebuffer shadow_target, image_target;
    Buffer frame_buffer, bone_buffer, bone_before_buffer, particle_buffer;

    // What the next frame has to know about this one.
    bool has_past = false;
    int frame_number = 0;
    Mat4 last_clip;
    Mat4 last_hand_clip;
    Size last_used;

    Shader settle, shrink, grow, haze_blur, haze_draw, finish, sky_draw, rain_rings, water, water_surface, particle, rain, mark;
    Shader haze_day, haze_night;
    VertexArray nothing;

    explicit Impl(Quality quality)
        : settings(settings_for(quality)),
          shared(settings.material_size),
          settle({shaders::fullscreen}, {shaders::frame, shaders::settle}),
          shrink({shaders::fullscreen}, {shaders::shrink}),
          grow({shaders::fullscreen}, {shaders::grow}),
          haze_blur({shaders::fullscreen}, {shaders::haze_blur}),
          haze_draw({shaders::fullscreen}, {shaders::frame, shaders::haze_draw}),
          finish({shaders::fullscreen}, {shaders::frame, shaders::finish}),
          sky_draw({shaders::fullscreen}, {shaders::frame, shaders::sky_draw}),
          rain_rings({shaders::fullscreen}, {shaders::drops}),
          water({shaders::water_vertex}, {shaders::frame, shaders::lighting, shaders::water_fragment}),
          water_surface({shaders::water_vertex}, {shaders::depth_fragment}),
          particle({shaders::frame, shaders::lighting, shaders::particle_vertex}, {shaders::particle_fragment}),
          rain({shaders::frame, shaders::lighting, shaders::rain_vertex}, {shaders::rain_fragment}),
          mark({shaders::mark_vertex}, {shaders::mark_fragment}),
          haze_day({shaders::fullscreen}, {"#define SUN\n#define STEPS " + std::to_string(settings.haze_steps) + "\n",
                                           shaders::frame, shaders::lighting, shaders::haze}),
          haze_night({shaders::fullscreen}, {"#define SPOTS\n#define STEPS " + std::to_string(settings.haze_steps) + "\n",
                                             shaders::frame, shaders::lighting, shaders::haze}) {
        scale = settings.most_pixels;
        glActiveTexture(GL_TEXTURE0);
        for (const GLuint texture : {GLuint(sun_still), GLuint(sun_map)}) {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT16, settings.sun_size, settings.sun_size);
            shadow_parameters(GL_TEXTURE_2D);
        }
        glBindTexture(GL_TEXTURE_2D_ARRAY, spot_maps);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_DEPTH_COMPONENT16, settings.spot_size, settings.spot_size,
                       static_cast<GLsizei>(max_spots));
        shadow_parameters(GL_TEXTURE_2D_ARRAY);
        glBindTexture(GL_TEXTURE_2D, drops);
        glTexStorage2D(GL_TEXTURE_2D, 9, GL_RGBA8, 256, 256);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    }

    void into(GLuint texture, Size size) {
        glBindFramebuffer(GL_FRAMEBUFFER, image_target);
        attach(GL_COLOR_ATTACHMENT0, texture);
        glViewport(0, 0, size.width, size.height);
    }
    static void fill(GLuint buffer, const std::vector<Mat4>& bones, GLuint binding) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, buffer);
        glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(std::max<std::size_t>(bones.size(), 1) * sizeof(Mat4)),
                     bones.empty() ? nullptr : bones.data(), GL_STREAM_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, binding, buffer);
    }

    enum class Which { shadow, spot, view, mirror };
    static bool wanted(const Instance& instance, Which which, bool own_light) {
        switch (which) {
            case Which::shadow: return instance.casts_shadow;
            // The holder of a flashlight stands behind it.
            case Which::spot: return instance.casts_shadow && (instance.visible || !own_light);
            case Which::view: return instance.visible;
            case Which::mirror: return instance.mirrored;
        }
        return false;
    }
    static bool near_view(const Scene& scene, const Instance& instance, const Mat4& clip) {
        const Mat4& bone = scene.bones[instance.first_bone];
        const Vec3 p{bone.at(0, 3), bone.at(1, 3), bone.at(2, 3)};
        std::array<float, 4> c{};
        for (int row = 0; row < 4; ++row) {
            c[static_cast<std::size_t>(row)] =
                clip.at(row, 0) * p.x + clip.at(row, 1) * p.y + clip.at(row, 2) * p.z + clip.at(row, 3);
        }
        return c[3] > -widest_thing && std::abs(c[0]) < c[3] + widest_thing && std::abs(c[1]) < c[3] + widest_thing;
    }

    static bool far_away(const Scene& scene, const Instance& instance) {
        const Mat4& bone = scene.bones[instance.first_bone];
        return math::length(Vec3{bone.at(0, 3), bone.at(1, 3), bone.at(2, 3)} - scene.camera.position) > 7.5f;
    }

    void draw_moving(const Scene& scene, const std::vector<Instance>& instances, const Shader& shader, Which which,
                     const Mat4* clip, bool looks, bool own_light = false) const {
        for (const Instance& instance : instances) {
            if (!wanted(instance, which, own_light) || (clip && !near_view(scene, instance, *clip))) {
                continue;
            }
            shader.set("first_bone", static_cast<int>(instance.first_bone));
            if (looks) {
                shader.set("instance_tint", Vec3{instance.tint.r, instance.tint.g, instance.tint.b});
                shader.set("instance_glow", Vec3{instance.glow.r, instance.glow.g, instance.glow.b});
                shader.set("instance_outline", Vec3{instance.outline.r, instance.outline.g, instance.outline.b});
            }
            const bool rough = instance.rough != no_mesh && (which != Which::view || far_away(scene, instance));
            meshes[rough ? instance.rough : instance.mesh]->draw(GpuMesh::Part::solid, nullptr);
        }
    }

    Mat4 sun_view(Vec3 sun) const {
        // The smallest box around the level, as seen from the sun.
        const Mat4 turn = facing(sun * -1.0f, {});
        Bounds seen;
        for (int i = 0; i < 8; ++i) {
            const Bounds& b = level->bounds;
            seen.include(math::transform_point(
                turn, {i & 1 ? b.high.x : b.low.x, i & 2 ? b.high.y : 0.0f, i & 4 ? b.high.z : b.low.z}));
        }
        const Vec3 middle = (seen.low + seen.high) * 0.5f;
        const Vec3 half = (seen.high - seen.low) * 0.5f;
        return math::orthographic(half.x, half.y, -half.z - 2.0f, half.z + 2.0f) *
               math::translation(middle * -1.0f) * turn;
    }

    // The part of the sun's picture that a thing can cover.
    Patch sun_patch(const Mat4& clip, const Mat4& bone) const {
        const Vec3 middle = math::transform_point(clip, {bone.at(0, 3), bone.at(1, 3), bone.at(2, 3)});
        const auto range = [&](float at, float per_metre) {
            const float size = static_cast<float>(settings.sun_size);
            const float reach = widest_thing * std::abs(per_metre) * 0.5f * size + 2.0f;
            const float place = (at * 0.5f + 0.5f) * size;
            return std::pair{static_cast<int>(std::clamp(place - reach, 0.0f, size - 1.0f)),
                             static_cast<int>(std::clamp(place + reach, 1.0f, size))};
        };
        // Rows of a turning matrix have length 1; what is left is the scale.
        const auto length_of = [&](int row) { return math::length(Vec3{clip.at(row, 0), clip.at(row, 1), clip.at(row, 2)}); };
        const auto [x0, x1] = range(middle.x, length_of(0));
        const auto [y0, y1] = range(middle.y, length_of(1));
        return {x0, y0, std::max(x1 - x0, 1), std::max(y1 - y0, 1)};
    }

    void draw_sun_shadow(const Scene& scene, Vec3 sun, FrameData& frame) {
        const Mat4 clip = sun_view(sun);
        frame.sun_matrix = to_texture() * clip;
        glBindFramebuffer(GL_FRAMEBUFFER, shadow_target);
        glDrawBuffer(GL_NONE);
        glViewport(0, 0, settings.sun_size, settings.sun_size);
        if (sun_level != level.get() || !(sun_drawn == sun)) {
            sun_level = level.get();
            sun_drawn = sun;
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sun_still, 0);
            glClear(GL_DEPTH_BUFFER_BIT);
            const Shader& still = shared.depth(false);
            still.use();
            still.set("clip", clip);
            level->mesh.draw(GpuMesh::Part::solid, nullptr);
            sun_patches = {{0, 0, settings.sun_size, settings.sun_size}};
        }
        // Take back what the last frame added, which is only a few small patches.
        for (const Patch& p : sun_patches) {
            glCopyImageSubData(sun_still, GL_TEXTURE_2D, 0, p.x, p.y, 0, sun_map, GL_TEXTURE_2D, 0, p.x, p.y, 0, p.width, p.height, 1);
        }
        sun_patches.clear();
        std::uint32_t last_bone = ~0u;
        for (const Instance& instance : scene.instances) {
            if (instance.casts_shadow && instance.first_bone != last_bone) {
                last_bone = instance.first_bone;
                sun_patches.push_back(sun_patch(clip, scene.bones[instance.first_bone]));
            }
        }
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sun_map, 0);
        const Shader& moving = shared.depth(true);
        moving.use();
        moving.set("clip", clip);
        draw_moving(scene, scene.instances, moving, Which::shadow, nullptr, false);
    }

    std::array<Mat4, max_spots> spot_clips{};
    std::size_t spots_drawn = 0;
    Mat4 mirror_clip;
    float mirror_used = 1.0f;

    void draw_spot_shadows(const Scene& scene, FrameData& frame) {
        const std::size_t count = std::min(scene.flashlights.size(), max_spots);
        frame.counts[0] = static_cast<std::int32_t>(count);
        // The player's own light is redrawn in every frame, the others in every second one.
        const bool all = count != spots_drawn || !has_past || frame_number % 2 == 1;
        spots_drawn = count;
        glBindFramebuffer(GL_FRAMEBUFFER, shadow_target);
        glDrawBuffer(GL_NONE);
        glViewport(0, 0, settings.spot_size, settings.spot_size);
        for (std::size_t i = 0; i < count; ++i) {
            const Flashlight& light = scene.flashlights[i];
            constexpr float reach = 34.0f;
            const bool again = all || i == 0;
            const Mat4 clip = again ? math::perspective(1.12f, 1.0f, 0.12f, reach) * facing(light.direction, light.position) : spot_clips[i];
            spot_clips[i] = clip;
            frame.spots[i] = {pack(light.position, reach), pack(light.direction, light.power), to_texture() * clip};
            if (!again) {
                continue;
            }
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, spot_maps, 0, static_cast<GLint>(i));
            glClear(GL_DEPTH_BUFFER_BIT);
            const Shader& still = shared.depth(false);
            still.use();
            still.set("clip", clip);
            level->hull.draw(GpuMesh::Part::solid, nullptr);
            const Shader& moving = shared.depth(true);
            moving.use();
            moving.set("clip", clip);
            draw_moving(scene, scene.instances, moving, Which::spot, &clip, false, i == 0);
        }
    }

    void upload_frame(const FrameData& frame) {
        glBindBuffer(GL_UNIFORM_BUFFER, frame_buffer);
        glBufferData(GL_UNIFORM_BUFFER, sizeof(frame), &frame, GL_STREAM_DRAW);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, frame_buffer);
    }

    void draw_sky(const Scene& scene) {
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        bind(0, GL_TEXTURE_CUBE_MAP, level->sky);
        sky_draw.use();
        sky_draw.set("flash", level->look.weather == Weather::storm ? scene.flash : 0.0f);
        sky_draw.set("lightning", scene.lightning);
        shared.cover();
        glDepthMask(GL_TRUE);
    }

    void draw_surfaces(const Scene& scene, SurfaceKind kind, const Mat4& clip, Which which) {
        const bool mirrored = which == Which::mirror;
        const auto begin = [&](const Shader& shader) -> const Shader& {
            shader.use();
            shader.set("clip", clip);
            shader.set("instance_tint", Vec3{1, 1, 1});
            shader.set("instance_glow", Vec3{});
            if (mirrored) {
                shader.set("cut_height", std::max(level->look.water, 0.0f) + 0.005f);
            }
            return shader;
        };
        level->bind_lighting();
        begin(shared.surface(kind));
        level->mesh.draw(GpuMesh::Part::solid, &clip);
        SurfaceKind moving = kind;
        moving.moving = true;
        moving.wet = moving.flooded = moving.mirror = false;
        draw_moving(scene, scene.instances, begin(shared.surface(moving)), which, &clip, true);
    }

    void draw_mirror(const Scene& scene, FrameData& frame, const Mat4& lens, const Mat4& view) {
        const Size whole = targets->mirror_size;
        const float share = scale / settings.most_pixels;
        const Size used{std::max(static_cast<int>(static_cast<float>(whole.width) * share), 8),
                        std::max(static_cast<int>(static_cast<float>(whole.height) * share), 8)};
        mirror_used = static_cast<float>(used.width) / static_cast<float>(whole.width);
        mirror_clip = lens * view;
        // Everything turned upside down at the water, seen by an eye below it.
        const float height = std::max(level->look.water, 0.0f);
        const Mat4 flip = math::translation({0, 2 * height, 0}) * math::scaling({1, -1, 1});
        FrameData below = frame;
        const Mat4 clip = lens * view * flip;
        below.view_projection = clip;
        below.from_clip = flip * math::inverse_rigid(view) * unlens(lens);
        below.eye.y = 2 * height - frame.eye.y;
        below.target = {static_cast<float>(used.width), static_cast<float>(used.height),
                        1.0f / static_cast<float>(used.width), 1.0f / static_cast<float>(used.height)};
        upload_frame(below);
        glBindFramebuffer(GL_FRAMEBUFFER, targets->mirror_target);
        glViewport(0, 0, used.width, used.height);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_CLIP_DISTANCE0);
        glFrontFace(GL_CW);
        SurfaceKind kind = level->surface_kind();
        kind.mirrored = true;
        kind.wet = false;
        glDepthFunc(GL_LESS);
        draw_surfaces(scene, kind, clip, Which::mirror);
        glDisable(GL_CLIP_DISTANCE0);
        glFrontFace(GL_CCW);
        glDisable(GL_CULL_FACE);
        draw_sky(scene);
        glEnable(GL_CULL_FACE);
        bind(unit_mirror_image, GL_TEXTURE_2D, targets->mirror);
        glGenerateMipmap(GL_TEXTURE_2D);
    }

    void draw_particles(const Scene& scene, const Mat4& view) {
        struct GpuParticle {
            Vec4 place, stretch, color;
        };
        std::vector<GpuParticle> data;
        data.reserve(scene.particles.size());
        for (const Particle& p : scene.particles) {
            data.push_back({pack(p.position, p.size), pack(p.stretch, p.opacity),
                            pack(p.color, static_cast<float>(p.kind))});
        }
        // Far ones first, so that near ones cover them.
        const Vec3 eye = scene.camera.position;
        std::sort(data.begin(), data.end(), [&](const GpuParticle& a, const GpuParticle& b) {
            const Vec3 da = Vec3{a.place.x, a.place.y, a.place.z} - eye;
            const Vec3 db = Vec3{b.place.x, b.place.y, b.place.z} - eye;
            return math::dot(da, da) > math::dot(db, db);
        });
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, particle_buffer);
        glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(GpuParticle)), data.data(),
                     GL_STREAM_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, particle_buffer);
        particle.use();
        particle.set("eye_right", Vec3{view.at(0, 0), view.at(0, 1), view.at(0, 2)});
        particle.set("eye_up", Vec3{view.at(1, 0), view.at(1, 1), view.at(1, 2)});
        glBindVertexArray(nothing);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(data.size()));
    }

    void draw_marks(const Scene& scene, const Mat4& clip) {
        std::vector<std::array<Vec4, 2>> data;
        for (const Mark& m : scene.marks) {
            data.push_back({pack(m.position, m.size), pack(m.normal, m.seed)});
        }
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, particle_buffer);
        glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(data[0])), data.data(),
                     GL_STREAM_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, particle_buffer);
        glBlendFunc(GL_DST_COLOR, GL_ZERO);
        mark.use();
        mark.set("clip", clip);
        glBindVertexArray(nothing);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(data.size()));
    }

    void draw(const Scene& scene, Size screen);
    void adapt();
};

// Keeps the frame rate up by drawing fewer pixels when needed. Two things count: whether
// frames really come too late, and how much of its time the graphics card is busy. The
// second alone would mislead, because a card with little to do slows itself down to save
// power and then looks just as busy. So the picture gets coarser only when frames are
// late, and finer whenever there is time to spare.
void WorldRenderer::Impl::adapt() {
    using Clock = std::chrono::steady_clock;
    const Clock::time_point now = Clock::now();
    const float seconds = std::chrono::duration<float>(now - last_frame).count();
    last_frame = now;
    if (!adaptive || seconds > 0.25f) {  // it was loading, or the window was dragged
        return;
    }
    pace += (std::min(seconds, 3.0f * frame_time) - pace) * 0.06f;
    busy += (stopwatch.last_total * 0.001f / frame_time - busy) * 0.06f;
    rest = std::max(rest - seconds, 0.0f);
    const float late = pace / frame_time - 1.0f;
    if (late > 0.045f && busy > 0.6f) {  // if it is hardly busy, something else is slow
        scale *= 1.0f - std::min(late, 0.5f) * 0.06f;
        rest = 1.5f;
        struggling = scale <= least_scale ? struggling + seconds : 0.0f;
        if (struggling > 1.5f && size_share == 1.0f) {
            size_share = lean_share;
            scale = least_scale / lean_share;
        }
    } else if (rest <= 0.0f && late < 0.02f && busy < 0.80f) {
        scale *= 1.0f + (busy < 0.70f ? 0.05f : 0.012f) * seconds;
    }
    scale = std::clamp(scale, least_scale, settings.most_pixels);
}

void WorldRenderer::Impl::draw(const Scene& scene, Size screen) {
    if (!level || screen.width <= 0 || screen.height <= 0) {
        return;
    }
    GLint bound = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &bound);
    output = static_cast<GLuint>(bound);
    stopwatch.begin();
    adapt();
    const auto scaled = [&](int pixels, float by) {
        return std::max(16, static_cast<int>(std::lround(static_cast<float>(pixels) * by)));
    };
    const Size window{scaled(screen.width, size_share), scaled(screen.height, size_share)};
    const Size most{scaled(window.width, settings.most_pixels), scaled(window.height, settings.most_pixels)};
    if (!targets || targets->size.width != most.width || targets->size.height != most.height ||
        targets->window.width != window.width || targets->window.height != window.height) {
        targets.reset();
        targets = std::make_unique<Targets>(window, most, settings);
        has_past = false;
    }
    // A multiple of 8, so that the smaller images line up with it.
    const Size used{std::min(most.width, (scaled(window.width, scale) + 7) / 8 * 8),
                    std::min(most.height, (scaled(window.height, scale) + 7) / 8 * 8)};
    const float share_x = static_cast<float>(used.width) / static_cast<float>(most.width);
    const float share_y = static_cast<float>(used.height) / static_cast<float>(most.height);
    // Every frame looks through slightly different points of its pixels.
    ++frame_number;
    const auto turn = static_cast<std::size_t>(frame_number % 2);
    const float shake_x = halton(frame_number % 16 + 1, 2) - 0.5f;
    const float shake_y = halton(frame_number % 16 + 1, 3) - 0.5f;

    const Camera& camera = scene.camera;
    const float aspect = static_cast<float>(window.width) / static_cast<float>(window.height);
    const Mat4 lens = math::perspective(camera.vertical_fov, aspect, near_plane, far_plane);
    const Mat4 view = math::rotation_z(-camera.roll) * math::view_matrix(camera.position, camera.yaw, camera.pitch);
    const Mat4 still_clip = lens * view;
    const Mat4 clip = shaken(lens, shake_x, shake_y, used) * view;
    const Mat4 hand_lens = math::perspective(0.95f, aspect, 0.02f, 50.0f);
    const Mat4 still_hand_clip = hand_lens * view;
    const Mat4 hand_clip = shaken(hand_lens, shake_x, shake_y, used) * view;

    FrameData frame;
    level->describe(frame);
    frame.view_projection = clip;
    frame.from_clip = math::inverse_rigid(view) * unlens(shaken(lens, shake_x, shake_y, used));
    frame.eye = pack(camera.position, scene.time);
    frame.counts[3] = frame_number % 64;
    frame.volume_low.w = scene.failing_power;
    frame.ground.z = scene.rain;
    frame.target = {static_cast<float>(used.width), static_cast<float>(used.height),
                    1.0f / static_cast<float>(used.width), 1.0f / static_cast<float>(used.height)};
    for (std::size_t i = 0; i < std::min(scene.feet.size(), max_feet); ++i) {
        frame.feet[i] = pack(scene.feet[i], 0.24f);
        ++frame.counts[1];
    }
    for (std::size_t i = 0; i < std::min(scene.ripples.size(), max_ripples); ++i) {
        const Ripple& ripple = scene.ripples[scene.ripples.size() - 1 - i];
        frame.ripples[i] = {ripple.x, ripple.z, ripple.age, ripple.strength};
        ++frame.counts[2];
    }

    fill(bone_buffer, scene.bones, 3);
    fill(bone_before_buffer, scene.bones_before.size() == scene.bones.size() ? scene.bones_before : scene.bones, 5);

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    // Shadows. A flash of lightning is a sun that shines for a moment.
    stopwatch.part("shadows");
    const bool stormy = level->look.weather == Weather::storm;
    frame.haze.w = std::max(frame.haze.w, scene.mist);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);
    if (stormy && scene.flash > 0.01f) {
        frame.sun_direction = pack(math::normalize(scene.lightning), 1.0f);
        frame.sun_color = pack(lightning_color * (scene.flash * 9.0f));
        frame.sky_flash = pack(lightning_color * (scene.flash * 1.4f));
    }
    if (frame.sun_direction.w > 0.0f) {
        draw_sun_shadow(scene, {frame.sun_direction.x, frame.sun_direction.y, frame.sun_direction.z}, frame);
    }
    if (level->look.weather != Weather::sunset) {
        draw_spot_shadows(scene, frame);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    bind(unit_sun_shadow, GL_TEXTURE_2D, sun_map);
    bind(unit_spot_shadow, GL_TEXTURE_2D_ARRAY, spot_maps);

    if (scene.rain > 0.0f) {
        into(drops, {256, 256});
        glDisable(GL_DEPTH_TEST);
        rain_rings.use();
        rain_rings.set("time", std::fmod(scene.time, 1000.0f));
        bind(unit_randoms, GL_TEXTURE_2D, shared.randoms);
        shared.cover();
        glEnable(GL_DEPTH_TEST);
        bind(unit_drops, GL_TEXTURE_2D, drops);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    bind(unit_drops, GL_TEXTURE_2D, drops);

    stopwatch.part("mirror");
    SurfaceKind kind = level->surface_kind();
    const bool mirrors = kind.flooded || kind.wet;
    if (mirrors) {
        // Every second frame, when the shadows of the other flashlights are not redrawn.
        if (!has_past || frame_number % 2 == 0) {
            draw_mirror(scene, frame, lens, view);
        }
        frame.mirror_matrix = mirror_clip;
        frame.mirror_point.w = mirror_used;
        bind(unit_mirror_image, GL_TEXTURE_2D, targets->mirror);
        kind.mirror = kind.wet;
    }

    // First only the distances, so that the costly shading runs once per pixel, and
    // how far things have moved.
    stopwatch.part("depth");
    upload_frame(frame);
    glBindFramebuffer(GL_FRAMEBUFFER, targets->first[turn]);
    glViewport(0, 0, used.width, used.height);
    glDepthFunc(GL_LESS);
    glClear(GL_DEPTH_BUFFER_BIT);
    const std::array<float, 4> nothing_moves{1000.0f, 0.0f, 0.0f, 0.0f};
    glClearBufferfv(GL_COLOR, 0, nothing_moves.data());
    const Shader& moving = shared.motion();
    if (!scene.in_hand.empty()) {
        glDepthRange(0.0, 0.02);
        moving.use();
        moving.set("clip", hand_clip);
        moving.set("clip_now", still_hand_clip);
        moving.set("clip_before", has_past ? last_hand_clip : still_hand_clip);
        draw_moving(scene, scene.in_hand, moving, Which::view, nullptr, false);
        glDepthRange(0.0, 1.0);
    }
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    const Shader& still = shared.depth(false);
    still.use();
    still.set("clip", clip);
    level->mesh.draw(GpuMesh::Part::solid, &clip);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    moving.use();
    moving.set("clip", clip);
    moving.set("clip_now", still_clip);
    moving.set("clip_before", has_past ? last_clip : still_clip);
    draw_moving(scene, scene.instances, moving, Which::view, &clip, false);

    stopwatch.part("surfaces");
    glBindFramebuffer(GL_FRAMEBUFFER, targets->main[turn]);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    draw_surfaces(scene, kind, clip, Which::view);
    if (!scene.in_hand.empty()) {
        SurfaceKind held = level->surface_kind();
        held.moving = true;
        held.wet = held.flooded = false;
        const Shader& shader = shared.surface(held);
        shader.use();
        shader.set("clip", hand_clip);
        shader.set("first_spot", 1);
        glDepthRange(0.0, 0.02);
        draw_moving(scene, scene.in_hand, shader, Which::view, nullptr, true);
        shader.set("first_spot", 0);
        glDepthRange(0.0, 1.0);
    }

    stopwatch.part("see-through");
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    SurfaceKind cutout = level->surface_kind();
    cutout.cutout = true;
    cutout.wet = cutout.flooded = false;
    const Shader& wires = shared.surface(cutout);
    wires.use();
    wires.set("clip", clip);
    wires.set("instance_tint", Vec3{1, 1, 1});
    wires.set("instance_glow", Vec3{});
    level->mesh.draw(GpuMesh::Part::cutout, &clip);
    draw_sky(scene);

    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -4.0f);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    SurfaceKind print = level->surface_kind();
    print.print = true;
    print.wet = false;
    const Shader& paint = shared.surface(print);
    level->bind_lighting();
    paint.use();
    paint.set("clip", clip);
    paint.set("instance_tint", Vec3{1, 1, 1});
    paint.set("instance_glow", Vec3{});
    level->prints.draw(GpuMesh::Part::solid, &clip);
    if (!scene.marks.empty()) {
        draw_marks(scene, clip);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    if (kind.flooded) {
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        bind(unit_mirror_image, GL_TEXTURE_2D, targets->mirror);
        water.use();
        water.set("clip", clip);
        const LevelLook& look = level->look;
        water.set("low", look.low.x - 0.5f, look.low.z - 0.5f);
        water.set("high", look.high.x + 0.5f, look.high.z + 0.5f);
        water.set("level", look.water);
        glBindVertexArray(nothing);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, targets->loose[turn]);
    const std::array<float, 4> none{};
    glClearBufferfv(GL_COLOR, 1, none.data());
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (scene.rain > 0.0f) {
        rain.use();
        glBindVertexArray(nothing);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(9000.0f * scene.rain));
    }
    if (!scene.particles.empty()) {
        draw_particles(scene, view);
    }
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);

    stopwatch.part("haze");
    const Size small{most.width / 4, most.height / 4};
    const Size small_used{used.width / 4, used.height / 4};
    level->bind_lighting();
    bind(unit_sun_shadow, GL_TEXTURE_2D, sun_map);
    bind(unit_spot_shadow, GL_TEXTURE_2D_ARRAY, spot_maps);
    bind(0, GL_TEXTURE_2D, targets->depths[turn]);
    bind(1, GL_TEXTURE_3D, shared.cloud_noise);
    const Shader& haze = level->look.weather == Weather::sunset ? haze_day : haze_night;
    glBindFramebuffer(GL_FRAMEBUFFER, targets->haze_target);
    glViewport(0, 0, small_used.width, small_used.height);
    haze.use();
    haze.set("share", share_x, share_y);
    haze.set("forward", Vec3{-view.at(2, 0), -view.at(2, 1), -view.at(2, 2)});
    shared.cover();
    into(targets->haze[1], small_used);
    bind(0, GL_TEXTURE_2D, targets->haze[0]);
    bind(1, GL_TEXTURE_2D, targets->haze_distances);
    haze_blur.use();
    haze_blur.set("used", static_cast<float>(small_used.width), static_cast<float>(small_used.height));
    shared.cover();
    glBindFramebuffer(GL_FRAMEBUFFER, targets->unlayered);
    glViewport(0, 0, used.width, used.height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_SRC_ALPHA);
    bind(0, GL_TEXTURE_2D, targets->depths[turn]);
    bind(1, GL_TEXTURE_2D, targets->haze_distances);
    bind(2, GL_TEXTURE_2D, targets->haze[1]);
    haze_draw.use();
    haze_draw.set("used", static_cast<float>(small_used.width), static_cast<float>(small_used.height));
    shared.cover();
    glDisable(GL_BLEND);

    // Add this frame to the picture built up so far.
    stopwatch.part("settle");
    into(targets->past[turn], window);
    bind(0, GL_TEXTURE_2D, targets->light);
    bind(1, GL_TEXTURE_2D, targets->depths[turn]);
    bind(2, GL_TEXTURE_2D, targets->motion);
    bind(3, GL_TEXTURE_2D, targets->fresh);
    bind(4, GL_TEXTURE_2D, targets->past[1 - turn]);
    bind(5, GL_TEXTURE_2D, targets->depths[1 - turn]);
    settle.use();
    settle.set("to_past", (has_past ? last_clip : still_clip) * math::inverse_rigid(view) * unlens(lens));
    settle.set("jitter", shake_x, shake_y);
    settle.set("drawn", static_cast<float>(used.width), static_cast<float>(used.height));
    settle.set("drawn_before", static_cast<float>(last_used.width), static_cast<float>(last_used.height));
    settle.set("known", has_past ? 1 : 0);
    shared.cover();
    last_clip = still_clip;
    last_hand_clip = still_hand_clip;
    last_used = used;
    has_past = true;

    stopwatch.part("glow");
    shrink.use();
    for (int i = 0; i < glow_levels; ++i) {
        const Size from{window.width >> i, window.height >> i};
        into(targets->glow[static_cast<std::size_t>(i)], {window.width >> (i + 1), window.height >> (i + 1)});
        bind(0, GL_TEXTURE_2D, i == 0 ? targets->past[turn] : targets->glow[static_cast<std::size_t>(i - 1)]);
        shrink.set("texel", 1.0f / static_cast<float>(from.width), 1.0f / static_cast<float>(from.height));
        shrink.set("first", i == 0 ? 1 : 0);
        shared.cover();
    }
    glEnable(GL_BLEND);
    glBlendColor(0.5f, 0.5f, 0.5f, 0.5f);
    glBlendFunc(GL_CONSTANT_COLOR, GL_CONSTANT_COLOR);
    grow.use();
    for (int i = glow_levels - 1; i > 0; --i) {
        const Size from{window.width >> (i + 1), window.height >> (i + 1)};
        into(targets->glow[static_cast<std::size_t>(i - 1)], {window.width >> i, window.height >> i});
        bind(0, GL_TEXTURE_2D, targets->glow[static_cast<std::size_t>(i)]);
        grow.set("texel", 1.0f / static_cast<float>(from.width), 1.0f / static_cast<float>(from.height));
        grow.set("strength", 1.22f);
        shared.cover();
    }
    glDisable(GL_BLEND);

    stopwatch.part("finish");
    glBindFramebuffer(GL_FRAMEBUFFER, output);
    glViewport(0, 0, screen.width, screen.height);
    bind(0, GL_TEXTURE_2D, targets->past[turn]);
    bind(3, GL_TEXTURE_2D, targets->glow[0]);
    finish.use();
    finish.set("exposure", level->look.exposure);
    finish.set("hurt", scene.hurt);
    finish.set("dread", scene.dread);
    finish.set("gray", scene.gray);
    finish.set("fade", scene.fade);
    finish.set("night", scene.night);
    finish.set("sharpness", 0.55f + 0.5f * std::max(0.0f, 1.0f - scale));
    shared.cover();
    stopwatch.part("");
}

WorldRenderer::WorldRenderer(Quality quality) : impl_(std::make_unique<Impl>(quality)) {}
WorldRenderer::~WorldRenderer() = default;

MeshId WorldRenderer::add_mesh(const MeshData& mesh) {
    impl_->meshes.push_back(std::make_unique<GpuMesh>(mesh, nullptr, nullptr));
    return static_cast<MeshId>(impl_->meshes.size() - 1);
}

void WorldRenderer::load(const LevelLook& look) {
    impl_->next = std::make_unique<LevelGpu>(look, impl_->shared, impl_->settings.light_texel);
}
bool WorldRenderer::prepare(double seconds) {
    impl_->last_frame = {};  // this frame will take longer, but not because of its picture
    return !impl_->next || impl_->next->prepare(seconds);
}
float WorldRenderer::progress() const { return impl_->next ? impl_->next->progress() : 1.0f; }
void WorldRenderer::show() {
    if (impl_->next) {
        impl_->level = std::move(impl_->next);
        impl_->sun_level = nullptr;
        impl_->has_past = false;
        impl_->size_share = 1.0f;
        impl_->struggling = 0.0f;
    }
}
bool WorldRenderer::has_level() const { return impl_->level != nullptr; }

void WorldRenderer::draw(const Scene& scene, Size window) { impl_->draw(scene, window); }

void WorldRenderer::fix_resolution(float share) {
    impl_->adaptive = false;
    impl_->scale = std::clamp(share, least_scale, impl_->settings.most_pixels);
}
void WorldRenderer::set_frame_time(float seconds) { impl_->frame_time = std::max(seconds, 1.0f / 60.0f); }
float WorldRenderer::resolution() const { return impl_->scale * impl_->size_share; }
std::vector<Timing> WorldRenderer::timings() const { return impl_->stopwatch.timings; }

}  // namespace render
