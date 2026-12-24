#include "level_gpu.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <string>

#include "shaders.hpp"

namespace render {
namespace {

using math::Vec3;

MeshData box_mesh(const std::vector<SolidBox>& boxes) {
    MeshBuilder builder;
    builder.bevel = 0.0f;
    for (const SolidBox& box : boxes) {
        if (!box.see_through) {
            builder.box(box.center, box.half * 2.0f);
        }
    }
    return builder.take();
}

void image_2d(GLuint texture, GLenum format, int width, int height, GLint filter) {
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, format, width, height);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void cube(GLuint texture, GLenum format, int size, int levels) {
    glBindTexture(GL_TEXTURE_CUBE_MAP, texture);
    glTexStorage2D(GL_TEXTURE_CUBE_MAP, levels, format, size, size);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (const GLenum side : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) {
        glTexParameteri(GL_TEXTURE_CUBE_MAP, side, GL_CLAMP_TO_EDGE);
    }
}

void bind(GLuint unit, GLenum target, GLuint texture) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(target, texture);
}

template <typename T>
void fill(GLuint buffer, const std::vector<T>& values) {
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, buffer);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 static_cast<GLsizeiptr>(std::max<std::size_t>(values.size(), 1) * sizeof(T)),
                 values.empty() ? nullptr : values.data(), GL_STATIC_DRAW);
}

// Looking through side `side` of a cube, in the order OpenGL numbers them.
math::Mat4 cube_view(int side, Vec3 eye) {
    constexpr std::array<std::array<Vec3, 2>, 6> axes{{{{{0, 0, -1}, {0, -1, 0}}},
                                                       {{{0, 0, 1}, {0, -1, 0}}},
                                                       {{{1, 0, 0}, {0, 0, 1}}},
                                                       {{{1, 0, 0}, {0, 0, -1}}},
                                                       {{{1, 0, 0}, {0, -1, 0}}},
                                                       {{{-1, 0, 0}, {0, -1, 0}}}}};
    const auto& [right, up] = axes[static_cast<std::size_t>(side)];
    return math::inverse_rigid(math::from_axes(right, up, math::cross(right, up), eye));
}

}  // namespace

LevelGpu::LevelGpu(const LevelLook& level, const Shared& shared, float light_texel)
    : look{level.weather, level.boxes, level.lamps, {}, {}, {}, level.low, level.high, level.mirror_point,
           level.sun, level.sun_color, level.haze, level.haze_density, level.water, level.wetness,
           level.exposure},
      atlas(level.boxes, level.low, level.high, light_texel),
      mesh(level.mesh, &level.boxes, &atlas, 9.0f),
      prints(level.prints, &level.boxes, &atlas, 9.0f),
      hull(box_mesh(level.boxes), nullptr, nullptr, 0.0f),
      shared_(shared) {
    for (const SolidBox& box : level.boxes) {
        bounds.include(box.center - box.half);
        bounds.include(box.center + box.half);
    }
    const Picture& image = level.picture;
    const bool blank = image.pixels.empty();
    const std::array<std::uint8_t, 4> nothing{};
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, blank ? 1 : image.width, blank ? 1 : image.height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, blank ? nothing.data() : image.pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameterf(GL_TEXTURE_2D, 0x84FE, 8.0f);  // keeps signs readable at an angle
    plan_sky();
    plan_light();
    plan_surroundings();
}

void LevelGpu::add(int rows, float weight, std::function<void(int, int)> run, int granularity) {
    works_.push_back({rows, std::move(run), weight, granularity});
}

bool LevelGpu::prepare(double seconds) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const auto since = [](Clock::time_point from) {
        return std::chrono::duration<double>(Clock::now() - from).count();
    };
    while (current_ < works_.size() && since(start) < seconds) {
        Work& work = works_[current_];
        // A few pieces per call, going by how fast the last one went.
        const double wanted = rows_per_second_ * std::clamp(seconds / 3.0, 0.002, 0.030);
        int count = std::max(work.granularity, static_cast<int>(wanted) / work.granularity * work.granularity);
        count = std::min(count, work.rows - work.done);
        const auto before = Clock::now();
        work.run(work.done, count);
        glFinish();
        rows_per_second_ = std::min(count / std::max(since(before), 1e-5), rows_per_second_ * 4.0 + 2000.0);
        work.done += count;
        if (work.done >= work.rows) {
            ++current_;
            rows_per_second_ = 0.0;
        }
    }
    if (current_ == works_.size()) {
        works_.clear();  // frees everything that was only needed on the way
        current_ = 0;
        return true;
    }
    return false;
}

float LevelGpu::progress() const {
    float done = 0.0f;
    float total = 0.0f;
    for (const Work& work : works_) {
        total += work.weight;
        done += work.weight * static_cast<float>(work.done) / static_cast<float>(work.rows);
    }
    return total > 0.0f ? done / total : 1.0f;
}

void LevelGpu::plan_sky() {
    const bool stormy = look.weather == Weather::storm;
    if (look.weather == Weather::indoors) {
        cube(sky, GL_RGBA16F, 4, 3);
        const std::vector<float> black(4 * 4 * 4, 0.0f);
        for (int side = 0; side < 6; ++side) {
            glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(side), 0, 0, 0, 4, 4, GL_RGBA,
                            GL_FLOAT, black.data());
        }
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
        return;
    }
    const int size = stormy ? 512 : 1536;
    cube(sky, stormy ? GL_RGBA16F : GL_R11F_G11F_B10F, size, 8);
    const auto paint = std::make_shared<Shader>(Shader::Source{shaders::fullscreen}, Shader::Source{shaders::sky});
    const auto target = std::make_shared<Framebuffer>();
    for (int side = 0; side < 6; ++side) {
        add(size, stormy ? 0.1f : 1.0f, [this, paint, target, side, size, stormy](int first, int count) {
            glBindFramebuffer(GL_FRAMEBUFFER, *target);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                   GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(side), sky, 0);
            glViewport(0, 0, size, size);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);
            glDisable(GL_CULL_FACE);
            glEnable(GL_SCISSOR_TEST);
            glScissor(0, first, size, count);
            bind(0, GL_TEXTURE_3D, shared_.cloud_noise);
            paint->use();
            paint->set("side", side);
            paint->set("stormy", stormy ? 1 : 0);
            paint->set("sun", look.sun);
            shared_.cover();
            glDisable(GL_SCISSOR_TEST);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        });
    }
    add(1, 0.1f, [this](int, int) {
        bind(0, GL_TEXTURE_CUBE_MAP, sky);
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    }, 1);
}

void LevelGpu::plan_light() {
    struct Bake {
        Buffer boxes, rects, lamps;
        Texture ids;
        Texture direct_steady, direct_failing, lamps_only;
        Texture sum_steady, sum_failing;
        Texture spare_steady, spare_failing;
        Shader direct, gather, combine, fill_in, air;
        Bake()
            : direct(Shader::compute({"#define STEP_DIRECT\n", shaders::bake})),
              gather(Shader::compute({"#define STEP_GATHER\n", shaders::bake})),
              combine(Shader::compute({"#define STEP_COMBINE\n", shaders::bake})),
              fill_in(Shader::compute({"#define STEP_FILL\n", shaders::bake})),
              air(Shader::compute({"#define STEP_AIR\n", shaders::bake})) {}
    };
    const auto bake = std::make_shared<Bake>();

    struct GpuBox {
        Vec4 center, half, albedo;
    };
    std::vector<GpuBox> boxes;
    for (const SolidBox& box : look.boxes) {
        // A box with a negative size is never hit.
        const Vec3 half = box.see_through ? Vec3{-1, -1, -1} : box.half;
        boxes.push_back({pack(box.center), pack(half), pack(box.albedo)});
    }
    std::vector<std::array<std::int32_t, 4>> rects;
    std::vector<std::uint32_t> ids(static_cast<std::size_t>(atlas.width * atlas.height), 0);
    for (std::size_t face = 0; face < atlas.faces.size(); ++face) {
        const LightAtlas::Rect& rect = atlas.faces[face];
        rects.push_back({rect.x, rect.y, rect.width, rect.height});
        if (look.boxes[face / 6].see_through) {
            continue;
        }
        for (int y = 0; y < rect.height; ++y) {
            const auto row = static_cast<std::size_t>((rect.y + y) * atlas.width + rect.x);
            std::fill_n(ids.begin() + static_cast<std::ptrdiff_t>(row), rect.width, static_cast<std::uint32_t>(face + 1));
        }
    }
    struct GpuLamp {
        Vec4 center, half_u, half_v, radiance;
    };
    std::vector<GpuLamp> lamps;
    for (const Lamp& lamp : look.lamps) {
        lamps.push_back({pack(lamp.center, lamp.failing ? 1.0f : 0.0f), pack(lamp.half_u), pack(lamp.half_v),
                         pack(lamp.color * lamp.brightness)});
    }
    fill(bake->boxes, boxes);
    fill(bake->rects, rects);
    fill(bake->lamps, lamps);

    const int width = atlas.width;
    const int height = atlas.height;
    glActiveTexture(GL_TEXTURE0);
    image_2d(bake->ids, GL_R32UI, width, height, GL_NEAREST);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RED_INTEGER, GL_UNSIGNED_INT, ids.data());
    const std::vector<float> zeros(static_cast<std::size_t>(width * height) * 4, 0.0f);
    for (const GLuint texture : {GLuint(steady_), GLuint(failing_), GLuint(bake->direct_steady),
                                 GLuint(bake->direct_failing), GLuint(bake->lamps_only), GLuint(bake->sum_steady),
                                 GLuint(bake->sum_failing), GLuint(bake->spare_steady), GLuint(bake->spare_failing)}) {
        image_2d(texture, GL_RGBA16F, width, height, GL_LINEAR);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_FLOAT, zeros.data());
    }

    const int lamp_count = static_cast<int>(lamps.size());
    const int box_count = static_cast<int>(boxes.size());
    const auto begin = [this, bake, lamp_count, box_count](const Shader& step, GLuint from_a, GLuint from_b) {
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, bake->boxes);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, bake->rects);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, bake->lamps);
        bind(0, GL_TEXTURE_2D, bake->ids);
        bind(1, GL_TEXTURE_2D, from_a);
        bind(2, GL_TEXTURE_2D, from_b);
        bind(3, GL_TEXTURE_CUBE_MAP, sky);
        bind(7, GL_TEXTURE_2D, shared_.randoms);
        step.use();
        step.set("box_count", box_count);
        step.set("lamp_count", lamp_count);
        step.set("sun", look.sun);
        const Rgb& c = look.sun_color;
        step.set("sun_light", Vec3{c.r, c.g, c.b});
    };
    const auto image = [](GLuint unit, GLuint texture, GLenum access) {
        glBindImageTexture(unit, texture, 0, GL_TRUE, 0, access, GL_RGBA16F);
    };
    const auto run = [width](const Shader& step, int first, int count) {
        step.set("first_row", first);
        glDispatchCompute(static_cast<GLuint>((width + 7) / 8), static_cast<GLuint>((count + 7) / 8), 1);
        glMemoryBarrier(GL_ALL_BARRIER_BITS);
    };

    add(height, 1.0f, [=](int first, int count) {
        begin(bake->direct, 0, 0);
        image(0, bake->direct_steady, GL_WRITE_ONLY);
        image(1, bake->direct_failing, GL_WRITE_ONLY);
        image(2, bake->lamps_only, GL_WRITE_ONLY);
        bake->direct.set("rays", 48);
        run(bake->direct, first, count);
    });
    // Each round adds one more bounce. Only the last one is seen directly, so that is
    // where the effort goes.
    struct Round {
        int passes, rays, smoothing;
    };
    const std::array rounds{Round{2, 16, 1}, Round{3, 16, 1}, Round{14, 16, 2}};
    for (std::size_t i = 0; i <= rounds.size(); ++i) {
        const bool last = i == rounds.size();
        const int smoothing = i == 0 ? 0 : rounds[i - 1].smoothing;
        add(height, 0.05f, [=, this](int first, int count) {
            begin(bake->combine, 0, 0);
            bind(4, GL_TEXTURE_2D, last ? bake->lamps_only : bake->direct_steady);
            bind(5, GL_TEXTURE_2D, bake->direct_failing);
            bind(6, GL_TEXTURE_2D, bake->sum_steady);
            bind(8, GL_TEXTURE_2D, bake->sum_failing);
            image(0, steady_, GL_WRITE_ONLY);
            image(1, failing_, GL_WRITE_ONLY);
            bake->combine.set("smoothing", smoothing);
            run(bake->combine, first, count);
        });
        if (last) {
            break;
        }
        add(1, 0.01f, [=](int, int) {
            const std::array<float, 4> zero{};
            const Framebuffer target;
            glBindFramebuffer(GL_FRAMEBUFFER, target);
            for (const GLuint texture : {GLuint(bake->sum_steady), GLuint(bake->sum_failing)}) {
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
                glClearBufferfv(GL_COLOR, 0, zero.data());
            }
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        }, 1);
        for (int pass = 0; pass < rounds[i].passes; ++pass) {
            add(height, 0.25f, [=, this](int first, int count) {
                begin(bake->gather, steady_, failing_);
                image(0, bake->sum_steady, GL_READ_WRITE);
                image(1, bake->sum_failing, GL_READ_WRITE);
                bake->gather.set("rays", rounds[i].rays);
                bake->gather.set("round_number", pass);
                run(bake->gather, first, count);
            });
        }
        if (i + 1 == rounds.size()) {
            // The air needs the light of the sun on the ground as well, so it takes
            // its turn before the sun is left out of the maps.
            const Vec3 size = look.high - look.low;
            cells_ = {std::max(4, static_cast<int>(size.x / 0.8f)), std::max(3, static_cast<int>(size.y / 0.8f)),
                      std::max(4, static_cast<int>(size.z / 0.8f))};
            cell_size_ = {size.x / static_cast<float>(cells_[0]), size.y / static_cast<float>(cells_[1]),
                          size.z / static_cast<float>(cells_[2])};
            for (const Texture& texture : air_) {
                glBindTexture(GL_TEXTURE_3D, texture);
                glTexStorage3D(GL_TEXTURE_3D, 1, GL_RGBA16F, cells_[0], cells_[1], cells_[2]);
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                for (const GLenum side : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) {
                    glTexParameteri(GL_TEXTURE_3D, side, GL_CLAMP_TO_EDGE);
                }
            }
            add(cells_[1], 1.0f, [=, this](int first, int count) {
                begin(bake->air, steady_, failing_);
                for (GLuint k = 0; k < 4; ++k) {
                    glBindImageTexture(k, air_[k], 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);
                }
                bake->air.set("rays", 160);
                bake->air.set("low", look.low);
                bake->air.set("step_size", cell_size_);
                bake->air.set("first_row", first);
                glDispatchCompute(static_cast<GLuint>((cells_[0] + 3) / 4), static_cast<GLuint>(count),
                                  static_cast<GLuint>((cells_[2] + 3) / 4));
                glMemoryBarrier(GL_ALL_BARRIER_BITS);
            }, 1);
        }
    }
    for (int turn = 0; turn < 3; ++turn) {
        for (const bool back : {false, true}) {
            add(height, 0.03f, [=, this](int first, int count) {
                begin(bake->fill_in, back ? bake->spare_steady : steady_, back ? bake->spare_failing : failing_);
                image(0, back ? steady_ : bake->spare_steady, GL_WRITE_ONLY);
                image(1, back ? failing_ : bake->spare_failing, GL_WRITE_ONLY);
                run(bake->fill_in, first, count);
            });
        }
    }
}

void LevelGpu::plan_surroundings() {
    constexpr int size = 256;
    constexpr int levels = 7;
    struct Capture {
        Texture sharp;
        Texture depth;
        Framebuffer target;
        Buffer frame;
        Shader blur;
        Shader sky;
        Capture()
            : blur({shaders::fullscreen}, {shaders::prefilter}),
              sky({shaders::fullscreen}, {shaders::frame, shaders::sky_draw}) {}
    };
    const auto capture = std::make_shared<Capture>();
    glActiveTexture(GL_TEXTURE0);
    cube(capture->sharp, GL_R11F_G11F_B10F, size, 9);
    cube(surroundings, GL_R11F_G11F_B10F, size, levels);
    image_2d(capture->depth, GL_DEPTH_COMPONENT32F, size, size, GL_NEAREST);
    // Nothing mirrors anything while the pictures are taken. New textures can hold
    // leftovers of deleted ones, so make sure this one is black.
    glBindFramebuffer(GL_FRAMEBUFFER, capture->target);
    for (int i = 0; i < 6 * levels; ++i) {
        const std::array<float, 4> black{};
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(i % 6), surroundings, i / 6);
        glClearBufferfv(GL_COLOR, 0, black.data());
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    for (int side = 0; side < 6; ++side) {
        add(1, 0.1f, [this, capture, side](int, int) {
            FrameData frame;
            describe(frame);
            const math::Mat4 view = cube_view(side, look.mirror_point);
            const math::Mat4 lens = math::perspective(math::pi / 2, 1.0f, 0.1f, 4000.0f);
            frame.view_projection = lens * view;
            math::Mat4 unlens;
            unlens.at(0, 0) = 1.0f / lens.at(0, 0);
            unlens.at(1, 1) = 1.0f / lens.at(1, 1);
            unlens.at(2, 3) = -1.0f;
            unlens.at(3, 2) = 1.0f / lens.at(2, 3);
            unlens.at(3, 3) = lens.at(2, 2) / lens.at(2, 3);
            frame.from_clip = math::inverse_rigid(view) * unlens;
            frame.eye = pack(look.mirror_point);
            // The sun counts as light, not as something to be mirrored.
            frame.sun_direction = pack(look.sun, 0.0f);
            glBindBuffer(GL_UNIFORM_BUFFER, capture->frame);
            glBufferData(GL_UNIFORM_BUFFER, sizeof(frame), &frame, GL_DYNAMIC_DRAW);
            glBindBufferBase(GL_UNIFORM_BUFFER, 0, capture->frame);

            glBindFramebuffer(GL_FRAMEBUFFER, capture->target);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                   GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(side), capture->sharp, 0);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, capture->depth, 0);
            glViewport(0, 0, size, size);
            glDisable(GL_BLEND);
            glDisable(GL_CULL_FACE);
            glDisable(GL_DEPTH_TEST);
            bind(0, GL_TEXTURE_CUBE_MAP, sky);
            capture->sky.use();
            capture->sky.set("flash", 0.0f);
            shared_.cover();
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glDepthFunc(GL_LEQUAL);
            glClear(GL_DEPTH_BUFFER_BIT);
            glEnable(GL_CULL_FACE);
            glFrontFace(GL_CCW);
            bind_lighting();
            bind(unit_surroundings, GL_TEXTURE_CUBE_MAP, surroundings);  // still black
            const Shader& surface = shared_.surface({});
            surface.use();
            surface.set("clip", frame.view_projection);
            surface.set("instance_tint", Vec3{1, 1, 1});
            surface.set("instance_glow", Vec3{});
            mesh.draw(GpuMesh::Part::solid, nullptr);
            glDisable(GL_CULL_FACE);
            glDisable(GL_DEPTH_TEST);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        }, 1);
    }
    add(1, 0.05f, [this, capture](int, int) {
        bind(0, GL_TEXTURE_CUBE_MAP, capture->sharp);
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
        float sum = 0.0f;
        for (GLenum side = 0; side < 6; ++side) {
            std::array<float, 4> c{};
            glGetTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_X + side, 8, GL_RGBA, GL_FLOAT, c.data());
            sum += c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f;
        }
        average_light_ = std::max(sum / 6.0f, 1e-3f);
    }, 1);
    for (int level = 0; level < levels; ++level) {
        for (int side = 0; side < 6; ++side) {
            add(1, 0.03f, [this, capture, level, side](int, int) {
                glBindFramebuffer(GL_FRAMEBUFFER, capture->target);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                       GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(side), surroundings, level);
                glViewport(0, 0, size >> level, size >> level);
                glDisable(GL_DEPTH_TEST);
                glDisable(GL_BLEND);
                glDisable(GL_CULL_FACE);
                bind(0, GL_TEXTURE_CUBE_MAP, capture->sharp);
                capture->blur.use();
                capture->blur.set("side", side);
                capture->blur.set("roughness", static_cast<float>(level) / (levels - 1));
                shared_.cover();
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
            }, 1);
        }
    }
}

void LevelGpu::bind_lighting() const {
    bind(unit_material_color, GL_TEXTURE_2D_ARRAY, shared_.materials.color);
    bind(unit_material_surface, GL_TEXTURE_2D_ARRAY, shared_.materials.surface);
    bind(unit_map_steady, GL_TEXTURE_2D, steady_);
    bind(unit_map_failing, GL_TEXTURE_2D, failing_);
    bind(unit_volume_steady, GL_TEXTURE_3D, air_[0]);
    bind(unit_volume_steady_from, GL_TEXTURE_3D, air_[1]);
    bind(unit_volume_failing, GL_TEXTURE_3D, air_[2]);
    bind(unit_volume_failing_from, GL_TEXTURE_3D, air_[3]);
    bind(unit_randoms, GL_TEXTURE_2D, shared_.randoms);
    bind(unit_surroundings, GL_TEXTURE_CUBE_MAP, surroundings);
    bind(unit_stains, GL_TEXTURE_2D, shared_.stains);
    bind(unit_picture, GL_TEXTURE_2D, picture);
}

void LevelGpu::describe(FrameData& frame) const {
    const Vec3 size = look.high - look.low;
    frame.sun_direction = pack(look.sun, look.sun == Vec3{} ? 0.0f : 1.0f);
    frame.sun_color = pack(look.sun_color);
    frame.volume_low = pack(look.low, 1.0f);
    frame.volume_scale = {1.0f / size.x, 1.0f / size.y, 1.0f / size.z,
                          look.weather == Weather::indoors ? 1.0f : 0.0f};
    frame.haze = pack(look.haze, look.haze_density);
    frame.ground = {look.wetness, look.water, 0.0f, average_light_};
    frame.mirror_point = pack(look.mirror_point);
    frame.room_low = pack(look.low);
    frame.room_high = pack(look.high);
}

SurfaceKind LevelGpu::surface_kind() const {
    SurfaceKind kind;
    kind.sun = look.weather != Weather::indoors;  // lightning takes the sun's place at night
    kind.spots = look.weather != Weather::sunset;
    kind.wet = look.wetness > 0.0f;
    kind.flooded = look.water >= 0.0f;
    return kind;
}

}  // namespace render
