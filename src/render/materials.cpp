#include "materials.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "render/material.hpp"
#include "render/shader.hpp"
#include "shaders.hpp"

namespace render {
namespace {

constexpr GLenum max_anisotropy = 0x84FF;  // core only since OpenGL 4.6, but
constexpr GLenum anisotropy = 0x84FE;      // supported everywhere for decades

bool has_extension(std::string_view wanted) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const auto* name = glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i));
        if (name && wanted == reinterpret_cast<const char*>(name)) {
            return true;
        }
    }
    return false;
}

std::string material_constants() {
    std::string out;
    for (std::size_t i = 0; i < material_info.size(); ++i) {
        out += "const int " + std::string(material_info[i].name) + " = " + std::to_string(i) + ";\n";
    }
    return out;
}

}  // namespace

Texture make_random_table() {
    constexpr int size = 256;
    std::mt19937 random(2024);
    std::vector<std::uint32_t> pixels(size * size);
    for (std::uint32_t& pixel : pixels) {
        pixel = static_cast<std::uint32_t>(random());
    }
    Texture texture;
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, size, size);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glActiveTexture(GL_TEXTURE0);
    return texture;
}

MaterialTextures::MaterialTextures(int size) {
    const Texture randoms = make_random_table();
    const auto layers = static_cast<GLsizei>(material_info.size());
    const auto levels = static_cast<GLsizei>(std::bit_width(static_cast<unsigned>(size)));
    const bool can_sharpen = has_extension("GL_EXT_texture_filter_anisotropic") ||
                             has_extension("GL_ARB_texture_filter_anisotropic");
    for (const auto& [texture, format] :
         {std::pair<GLuint, GLenum>{color, GL_SRGB8_ALPHA8}, {surface, GL_RGBA8}}) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, levels, format, size, size, layers);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (can_sharpen) {
            // Keeps floors sharp when seen at a shallow angle.
            GLfloat most = 1.0f;
            glGetFloatv(max_anisotropy, &most);
            glTexParameterf(GL_TEXTURE_2D_ARRAY, anisotropy, std::min(most, 8.0f));
        }
    }

    // Heights need more than eight bits, so they get a texture of their own.
    const Texture heights;
    glBindTexture(GL_TEXTURE_2D, heights);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, size, size);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    const std::string names = material_constants();
    const Shader paint({shaders::fullscreen}, {names, shaders::noise, shaders::materials});
    const Shader pack({shaders::fullscreen}, {shaders::material_normals});
    const Framebuffer target;
    const VertexArray nothing;
    glBindVertexArray(nothing);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glViewport(0, 0, size, size);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    for (GLint layer = 0; layer < layers; ++layer) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, color, 0, layer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, heights, 0);
        const GLenum both[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, both);
        paint.use();
        paint.set("material", layer);
        // In strips, so that no single command keeps a slow GPU busy for long.
        glEnable(GL_SCISSOR_TEST);
        constexpr int strips = 8;
        for (int strip = 0; strip < strips; ++strip) {
            glScissor(0, size * strip / strips, size, size / strips);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glFlush();
        }
        glDisable(GL_SCISSOR_TEST);

        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, 0, 0);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, surface, 0, layer);
        glDrawBuffers(1, both);
        glBindTexture(GL_TEXTURE_2D, heights);
        pack.use();
        pack.set("texel_metres", material_info[static_cast<std::size_t>(layer)].tile /
                                     static_cast<float>(size));
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glDisable(GL_FRAMEBUFFER_SRGB);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for (const GLuint texture : {GLuint(color), GLuint(surface)}) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    }
}

}  // namespace render
