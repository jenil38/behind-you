#pragma once

#include <map>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include "render/lettering.hpp"
#include "render/shader.hpp"
#include "render/window.hpp"

namespace render {

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

// Flat shapes and text on top of the 3D view. Coordinates are in pixels from the
// top-left corner. Everything is collected first and drawn by flush().
class Overlay {
public:
    enum class Align { left, center, right };
    using Face = Painter::Face;

    Overlay();
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    // Everything drawn from now on gets this much more transparent.
    void set_opacity(float share) { opacity_ = share; }

    // `softness` blurs the edge over that many pixels to either side.
    void rectangle(float x, float y, float width, float height, Color color, float radius = 0.0f, float softness = 0.0f);
    void outline(float x, float y, float width, float height, float thickness, Color color, float radius = 0.0f);
    // From one colour at the left to another at the right.
    void fade(float x, float y, float width, float height, Color left, Color right);
    void diamond(float x, float y, float radius, Color color);
    void line(float ax, float ay, float bx, float by, float thickness, Color color);
    // Part of a circle, clockwise. `from` and `share` count full turns, from the top.
    void arc(float x, float y, float radius, float thickness, Color color, float from = 0.0f, float share = 1.0f);

    // Darkness over a rectangle, except around a light that reaches so far.
    void dusk(float x, float y, float width, float height, float light_x, float light_y, float reach, Color color);
    // What an old film does to a picture: dark corners and restless grain, over everything.
    void film(Size size, float strength, float time);

    // `height` is that of the line. Returns the width.
    float text(float x, float y, float height, std::string_view words, Color color, Align align = Align::left,
               Face face = Face::condensed);
    float text_width(float height, std::string_view words, Face face = Face::condensed);

    void flush(Size size);

private:
    struct Point {
        float x, y;
        float local_x, local_y;
        float shape[4];
        Color color;
        float kind;
    };
    struct Font;
    struct Batch {
        std::size_t first = 0;
        unsigned int texture = 0;  // 0: does not matter
    };
    struct Spot {
        float x, y;
    };

    // A rectangle around a middle, turned so that its x axis is (cos, sin).
    void shape(float kind, Spot middle, Spot half, Spot turn, float reach, const float (&shape)[4], Color left, Color right);
    Font& font(Face face, int height);

    Shader shader_;
    float opacity_ = 1.0f;
    std::vector<Point> points_;
    std::vector<Batch> batches_;
    // Letters look sharp only at the size they were drawn for, so each size in use
    // has its own.
    std::map<std::pair<Face, int>, std::unique_ptr<Font>> fonts_;
    unsigned int vertex_array_ = 0;
    unsigned int vertex_buffer_ = 0;
};

}  // namespace render
