#pragma once

#include <cstdint>
#include <memory>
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

// The letters of one font at one size, for writing on the screen. At first it is only
// planned where in one image each of them goes. They are drawn when they are needed,
// because a whole alphabet takes longer than there is time for a frame.
class Letters {
public:
    struct Letter {
        char sign = ' ';
        int x = 0, y = 0, width = 0;  // its part of the image, with an empty border
        float advance = 0.0f;         // to the next letter
    };
    // How far each part begins to the left of its letter and above its line.
    static constexpr int before = 5;
    static constexpr int above = 3;

    Letters(Painter::Face face, int pixels);
    ~Letters();

    static constexpr int width = 1024;  // of the image
    int height() const { return height_; }
    int part_height() const;
    // A question mark for signs that there are not.
    const Letter& find(char c) const;
    // Row 0 at the top.
    std::vector<std::uint8_t> draw(const Letter& letter) const;

private:
    struct Page;

    Painter::Face face_;
    int pixels_;
    int height_ = 0;
    std::vector<Letter> letters_;  // from ' ' to '~'
    std::unique_ptr<Page> page_;   // where Windows draws them; none for our own lettering
};

}  // namespace render
