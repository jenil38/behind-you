#pragma once

#include <glad/gl.h>

#include <utility>

namespace render {

// Owns one OpenGL object: created with it, deleted with it. Needs a Window first.
template <typename Kind>
class GlObject {
public:
    GlObject() : name_(Kind::create()) {}
    ~GlObject() {
        if (name_ != 0) {
            Kind::destroy(name_);
        }
    }
    GlObject(GlObject&& other) noexcept : name_(std::exchange(other.name_, 0)) {}
    GlObject& operator=(GlObject&& other) noexcept {
        std::swap(name_, other.name_);
        return *this;
    }
    operator GLuint() const { return name_; }

private:
    GLuint name_;
};

#define RENDER_GL_KIND(Name, Create, Delete)                    \
    struct Name##Kind {                                         \
        static GLuint create() {                                \
            GLuint name = 0;                                    \
            Create(1, &name);                                   \
            return name;                                        \
        }                                                       \
        static void destroy(GLuint name) { Delete(1, &name); }  \
    };                                                          \
    using Name = GlObject<Name##Kind>

RENDER_GL_KIND(Texture, glGenTextures, glDeleteTextures);
RENDER_GL_KIND(Buffer, glGenBuffers, glDeleteBuffers);
RENDER_GL_KIND(VertexArray, glGenVertexArrays, glDeleteVertexArrays);
RENDER_GL_KIND(Framebuffer, glGenFramebuffers, glDeleteFramebuffers);
RENDER_GL_KIND(Query, glGenQueries, glDeleteQueries);
#undef RENDER_GL_KIND

}  // namespace render
