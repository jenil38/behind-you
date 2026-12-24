#pragma once

#include <string_view>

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

private:
    unsigned int program_ = 0;
};

}  // namespace render
