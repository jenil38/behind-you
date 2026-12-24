#pragma once

#include <initializer_list>
#include <string_view>

#include "math/mat4.hpp"

namespace render {

// A linked GPU program. Each stage is given as pieces of source that are joined
// in order, which is how shaders share code. The #version line is added here.
// Throws std::runtime_error with the driver's log if anything does not compile.
class Shader {
public:
    using Source = std::initializer_list<std::string_view>;

    Shader(Source vertex, Source fragment);
    // A program that calculates instead of drawing.
    static Shader compute(Source source) { return Shader(source); }
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    void use() const;
    // These apply to the shader currently in use.
    void set(const char* name, int value) const;
    void set(const char* name, float value) const;
    void set(const char* name, float x, float y) const;
    void set(const char* name, math::Vec3 value) const;
    void set(const char* name, const math::Mat4& value) const;

private:
    explicit Shader(Source compute);
    unsigned int program_ = 0;
};

}  // namespace render
