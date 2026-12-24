#pragma once

#include <string_view>

#include "math/mat4.hpp"

namespace render {

// A linked vertex + fragment shader pair. Throws std::runtime_error with the
// driver's log if the source does not compile or link.
class Shader {
public:
    Shader(std::string_view vertex_source, std::string_view fragment_source);
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    void use() const;
    // These apply to the shader currently in use.
    void set(const char* name, float value) const;
    void set(const char* name, math::Vec3 value) const;
    void set(const char* name, const math::Mat4& value) const;

private:
    unsigned int program_ = 0;
};

}  // namespace render
