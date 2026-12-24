#pragma once

#include <string_view>
#include <vector>

#include "render/shader.hpp"
#include "render/window.hpp"

namespace render {

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

// Flat rectangles and text on top of the 3D view. Coordinates are in pixels from
// the top-left corner. Everything is collected and drawn in one call by flush().
class Overlay {
public:
    static constexpr float glyph_height = 7.0f;
    static constexpr float glyph_advance = 6.0f;  // 5 wide and 1 of space

    Overlay();
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void rectangle(float x, float y, float width, float height, Color color);
    // Built-in 5x7 font, capitals only. `scale` is the size of one font pixel.
    void text(float x, float y, float scale, std::string_view text, Color color);
    static float text_width(std::string_view text, float scale);

    void flush(Size size);

private:
    struct Point {
        float x, y;
        Color color;
    };
    Shader shader_;
    std::vector<Point> points_;
    unsigned int vertex_array_ = 0;
    unsigned int vertex_buffer_ = 0;
};

}  // namespace render
