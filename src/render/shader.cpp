#include "render/shader.hpp"

#include <glad/gl.h>

#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace render {
namespace {

struct Stage {
    GLenum type;
    const char* name;
    Shader::Source source;
};

GLuint compile(const Stage& stage) {
    std::vector<const char*> text{"#version 430 core\n"};
    std::vector<GLint> lengths{-1};
    for (const std::string_view piece : stage.source) {
        text.push_back(piece.data());
        lengths.push_back(static_cast<GLint>(piece.size()));
    }
    const GLuint shader = glCreateShader(stage.type);
    glShaderSource(shader, static_cast<GLsizei>(text.size()), text.data(), lengths.data());
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        glDeleteShader(shader);
        // The log counts lines per piece: "2:15" is line 15 of the second one.
        throw std::runtime_error(std::string(stage.name) + " shader: " + log);
    }
    return shader;
}

GLuint link(std::span<const Stage> stages) {
    const GLuint program = glCreateProgram();
    try {
        for (const Stage& stage : stages) {
            const GLuint shader = compile(stage);
            glAttachShader(program, shader);
            glDeleteShader(shader);  // the program keeps it alive as long as needed
        }
    } catch (...) {
        glDeleteProgram(program);
        throw;
    }
    glLinkProgram(program);

    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        glDeleteProgram(program);
        throw std::runtime_error(std::string("Shader link: ") + log);
    }
    return program;
}

}  // namespace

Shader::Shader(Source vertex, Source fragment) {
    const Stage stages[] = {{GL_VERTEX_SHADER, "Vertex", vertex},
                            {GL_FRAGMENT_SHADER, "Fragment", fragment}};
    program_ = link(stages);
}

Shader::Shader(Source compute) {
    const Stage stages[] = {{GL_COMPUTE_SHADER, "Compute", compute}};
    program_ = link(stages);
}

Shader::~Shader() { glDeleteProgram(program_); }

void Shader::use() const { glUseProgram(program_); }

void Shader::set(const char* name, int value) const {
    glUniform1i(glGetUniformLocation(program_, name), value);
}
void Shader::set(const char* name, float value) const {
    glUniform1f(glGetUniformLocation(program_, name), value);
}
void Shader::set(const char* name, float x, float y) const {
    glUniform2f(glGetUniformLocation(program_, name), x, y);
}
void Shader::set(const char* name, math::Vec3 value) const {
    glUniform3f(glGetUniformLocation(program_, name), value.x, value.y, value.z);
}
void Shader::set(const char* name, const math::Mat4& value) const {
    glUniformMatrix4fv(glGetUniformLocation(program_, name), 1, GL_FALSE, value.m.data());
}

}  // namespace render
