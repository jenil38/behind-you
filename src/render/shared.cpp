#include "shared.hpp"

#include <string>

#include "frame_data.hpp"
#include "shaders.hpp"

namespace render {

Shared::Shared(int material_size)
    : randoms(make_random_table()),
      materials(material_size),
      depth_still_({"#define DEPTH_ONLY\n", shaders::surface_vertex}, {shaders::depth_fragment}),
      depth_moving_({"#define DEPTH_ONLY\n#define MOVING\n", shaders::surface_vertex},
                    {shaders::depth_fragment}),
      motion_({"#define DEPTH_ONLY\n#define MOVING\n#define MOTION\n", shaders::surface_vertex},
              {shaders::motion_fragment}) {
    constexpr int stain_size = 512;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, stains);
    glTexStorage2D(GL_TEXTURE_2D, 10, GL_RGBA8, stain_size, stain_size);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    const Shader paint({shaders::fullscreen}, {shaders::noise, shaders::stains});
    const Framebuffer target;
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, stains, 0);
    glViewport(0, 0, stain_size, stain_size);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    paint.use();
    cover();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glGenerateMipmap(GL_TEXTURE_2D);

    constexpr int block = 96;
    glBindTexture(GL_TEXTURE_3D, cloud_noise);
    glTexStorage3D(GL_TEXTURE_3D, 6, GL_R8, block, block, block);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    const Shader fill = Shader::compute({shaders::cloud_noise});
    fill.use();
    glBindImageTexture(0, cloud_noise, 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_R8);
    constexpr int slices = 16;
    for (int first = 0; first < block; first += slices) {
        fill.set("first_slice", first);
        glDispatchCompute(block / 4, block / 4, slices / 4);
        glFlush();
    }
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_TEXTURE_UPDATE_BARRIER_BIT);
    glGenerateMipmap(GL_TEXTURE_3D);
}

const Shader& Shared::surface(const SurfaceKind& kind) const {
    auto& shader = surfaces_[kind];
    if (!shader) {
        std::string features;
        const auto feature = [&](bool wanted, const char* name) {
            if (wanted) {
                features += "#define " + std::string(name) + "\n";
            }
        };
        feature(kind.moving, "MOVING");
        feature(kind.cutout, "CUTOUT");
        feature(kind.print, "PRINT");
        feature(kind.sun, "SUN");
        feature(kind.spots, "SPOTS");
        feature(kind.wet, "WET");
        feature(kind.flooded, "FLOODED");
        feature(kind.mirror, "MIRROR");
        feature(kind.mirrored, "MIRRORED");
        shader = std::make_unique<Shader>(
            Shader::Source{features, shaders::surface_vertex},
            Shader::Source{features, shaders::frame, shaders::lighting, shaders::surface_fragment});
    }
    return *shader;
}

void Shared::cover() const {
    glBindVertexArray(nothing_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

}  // namespace render
