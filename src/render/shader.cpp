#include "render/shader.hpp"

#include <glad/gl.h>

#include <stdexcept>
#include <string>

namespace render {
namespace {

GLuint compile(GLenum type, std::string_view source) {
    const GLuint shader = glCreateShader(type);
    const char* text = source.data();
    const auto length = static_cast<GLint>(source.size());
    glShaderSource(shader, 1, &text, &length);
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        glDeleteShader(shader);
        throw std::runtime_error(
            std::string(type == GL_VERTEX_SHADER ? "Vertex" : "Fragment") + " shader: " + log);
    }
    return shader;
}

}  // namespace

Shader::Shader(std::string_view vertex_source, std::string_view fragment_source) {
    const GLuint vertex = compile(GL_VERTEX_SHADER, vertex_source);
    GLuint fragment = 0;
    try {
        fragment = compile(GL_FRAGMENT_SHADER, fragment_source);
    } catch (...) {
        glDeleteShader(vertex);
        throw;
    }

    program_ = glCreateProgram();
    glAttachShader(program_, vertex);
    glAttachShader(program_, fragment);
    glLinkProgram(program_);
    glDeleteShader(vertex);
    glDeleteShader(fragment);

    GLint ok = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetProgramInfoLog(program_, sizeof(log), nullptr, log);
        glDeleteProgram(program_);
        throw std::runtime_error(std::string("Shader link: ") + log);
    }
}

Shader::~Shader() { glDeleteProgram(program_); }

void Shader::use() const { glUseProgram(program_); }

void Shader::set(const char* name, float value) const {
    glUniform1f(glGetUniformLocation(program_, name), value);
}
void Shader::set(const char* name, math::Vec3 value) const {
    glUniform3f(glGetUniformLocation(program_, name), value.x, value.y, value.z);
}
void Shader::set(const char* name, const math::Mat4& value) const {
    glUniformMatrix4fv(glGetUniformLocation(program_, name), 1, GL_FALSE, value.m.data());
}

}  // namespace render
