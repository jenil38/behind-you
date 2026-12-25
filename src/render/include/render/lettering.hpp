#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "render/world_renderer.hpp"

namespace render {

// Draws words and simple shapes into an image, with the fonts that come with Windows
// and the lettering that was made for this game.
class Painter {
public:
    enum class Face { condensed, plain, stencil, title };  // `title` is our own
    struct Ink {
        std::uint32_t color = 0xffffff;  // 0xRRGGBB
        float cover = 1.0f;
    };

    Painter(int width, int height);

    // `height` is that of the line in pixels; x and y are its top left corner. Returns
    // the width drawn.
    int text(int x, int y, int height, std::string_view words, Ink ink, Face face = Face::condensed);
    static int text_width(int height, std::string_view words, Face face = Face::condensed);
    void rectangle(int x, int y, int width, int height, Ink ink);
    void frame(int x, int y, int width, int height, int thickness, Ink ink);
    // Slanted bars, as on barriers and edges.
    void stripes(int x, int y, int width, int height, int bar, Ink ink);
    // A triangle through three points.
    void triangle(float ax, float ay, float bx, float by, float cx, float cy, Ink ink);
    void disc(float x, float y, float radius, Ink ink);
    // Nothing is drawn outside this area from now on.
    void clip(int x, int y, int width, int height);

    int width() const { return width_; }
    int height() const { return height_; }
    Picture take() const;  // turned the right way up for OpenGL

private:
    void put(int x, int y, Ink ink, float share);

    int width_;
    int height_;
    int left_ = 0;
    int top_ = 0;
    int right_;
    int bottom_;
    std::vector<std::uint8_t> pixels_;
};

// The letters of one font in one image, for writing on the screen.
struct Letters {
    struct Letter {
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0;  // where it is in the image
        float left = 0, top = 0, width = 0, height = 0;  // of the drawn part, in line heights
        float advance = 0;                               // to the next letter
    };
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> cover;  // row 0 at the top
    std::vector<Letter> letters;      // from ' ' to '~'
    // Includes a soft shadow-sized border around each letter.
    explicit Letters(Painter::Face face, int pixels);
};

}  // namespace render
