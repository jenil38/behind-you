#include "render/overlay.hpp"

#include <glad/gl.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "gl_objects.hpp"
#include "shaders.hpp"

namespace render {
namespace {

enum Kind { solid, hollow, part_of_circle, letter, darkness, grain };

}  // namespace

struct Overlay::Font {
    Letters letters;
    Texture image;

    Font(Face face, int height) : letters(face, height) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, image);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_R8, letters.width, letters.height);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, letters.width, letters.height, GL_RED, GL_UNSIGNED_BYTE,
                        letters.cover.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        letters.cover = {};
    }
    const Letters::Letter& find(char c) const {
        return letters.letters[static_cast<std::size_t>((c >= ' ' && c <= '~' ? c : '?') - ' ')];
    }
};

Overlay::Overlay() : shader_({shaders::overlay_vertex}, {shaders::overlay_fragment}) {
    glGenVertexArrays(1, &vertex_array_);
    glGenBuffers(1, &vertex_buffer_);
    glBindVertexArray(vertex_array_);
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    const auto part = [](GLuint index, GLint count, std::size_t offset) {
        glVertexAttribPointer(index, count, GL_FLOAT, GL_FALSE, sizeof(Point), reinterpret_cast<const void*>(offset));
        glEnableVertexAttribArray(index);
    };
    part(0, 2, offsetof(Point, x));
    part(1, 2, offsetof(Point, local_x));
    part(2, 4, offsetof(Point, shape));
    part(3, 4, offsetof(Point, color));
    part(4, 1, offsetof(Point, kind));
    glBindVertexArray(0);
}

Overlay::~Overlay() {
    glDeleteBuffers(1, &vertex_buffer_);
    glDeleteVertexArrays(1, &vertex_array_);
}

void Overlay::shape(float kind, Spot middle, Spot half, Spot turn, float reach, const float (&shape)[4], Color left, Color right) {
    if (batches_.empty()) {
        batches_.push_back({});
    }
    left.a *= opacity_;
    right.a *= opacity_;
    const auto corner = [&](float sx, float sy) {
        const float x = sx * (half.x + reach);
        const float y = sy * (half.y + reach);
        Point p{middle.x + x * turn.x - y * turn.y, middle.y + x * turn.y + y * turn.x, x, y, {}, sx < 0 ? left : right, kind};
        std::copy(std::begin(shape), std::end(shape), std::begin(p.shape));
        return p;
    };
    const Point a = corner(-1, -1);
    const Point b = corner(1, -1);
    const Point c = corner(1, 1);
    const Point d = corner(-1, 1);
    points_.insert(points_.end(), {a, b, c, a, c, d});
}

void Overlay::rectangle(float x, float y, float width, float height, Color color, float radius, float softness) {
    const Spot half{width / 2, height / 2};
    const float shape_of[4] = {half.x, half.y, std::min(radius, std::min(half.x, half.y)), softness};
    shape(solid, {x + half.x, y + half.y}, half, {1, 0}, softness + 1.0f, shape_of, color, color);
}

void Overlay::outline(float x, float y, float width, float height, float thickness, Color color, float radius) {
    const Spot half{width / 2, height / 2};
    const float shape_of[4] = {half.x, half.y, radius, thickness};
    shape(hollow, {x + half.x, y + half.y}, half, {1, 0}, 1.0f, shape_of, color, color);
}

void Overlay::fade(float x, float y, float width, float height, Color left, Color right) {
    const Spot half{width / 2, height / 2};
    const float shape_of[4] = {half.x, half.y, 0, 0};
    shape(solid, {x + half.x, y + half.y}, half, {1, 0}, 0.5f, shape_of, left, right);
}

void Overlay::diamond(float x, float y, float radius, Color color) {
    constexpr float diagonal = 0.70710678f;
    const Spot half{radius * diagonal, radius * diagonal};
    const float shape_of[4] = {half.x, half.y, 1.0f, 0};
    shape(solid, {x, y}, half, {diagonal, diagonal}, 1.0f, shape_of, color, color);
}

void Overlay::line(float ax, float ay, float bx, float by, float thickness, Color color) {
    const float length = std::hypot(bx - ax, by - ay);
    const Spot turn = length > 0.001f ? Spot{(bx - ax) / length, (by - ay) / length} : Spot{1, 0};
    const Spot half{(length + thickness) / 2, thickness / 2};
    const float shape_of[4] = {half.x, half.y, thickness / 2, 0};
    shape(solid, {(ax + bx) / 2, (ay + by) / 2}, half, turn, 1.0f, shape_of, color, color);
}

void Overlay::arc(float x, float y, float radius, float thickness, Color color, float from, float share) {
    if (share <= 0.0f) {
        return;
    }
    const Spot half{radius + thickness / 2, radius + thickness / 2};
    const float shape_of[4] = {radius, thickness / 2, from - std::floor(from), share};
    shape(part_of_circle, {x, y}, half, {1, 0}, 1.0f, shape_of, color, color);
}

void Overlay::dusk(float x, float y, float width, float height, float light_x, float light_y, float reach, Color color) {
    const Spot half{width / 2, height / 2};
    const float shape_of[4] = {light_x - x - half.x, light_y - y - half.y, reach, 0};
    shape(darkness, {x + half.x, y + half.y}, half, {1, 0}, 0.0f, shape_of, color, color);
}

void Overlay::film(Size size, float strength, float time) {
    const Spot half{static_cast<float>(size.width) / 2, static_cast<float>(size.height) / 2};
    // Another grain 24 times a second, as in the cinema.
    const float shape_of[4] = {half.x, half.y, std::fmod(std::floor(time * 24.0f), 61.0f), strength};
    shape(grain, half, half, {1, 0}, 0.0f, shape_of, {0, 0, 0, 1}, {0, 0, 0, 1});
}

Overlay::Font& Overlay::font(Face face, int height) {
    // Sizes change while a window is being resized. Forget the old ones then, but
    // never while waiting points still refer to them.
    if (fonts_.size() > 40 && points_.empty()) {
        fonts_.clear();
    }
    auto& found = fonts_[{face, height}];
    if (!found) {
        found = std::make_unique<Font>(face, height);
    }
    return *found;
}

float Overlay::text_width(float height, std::string_view words, Face face) {
    const auto pixels = std::max(static_cast<int>(height + 0.5f), 4);
    const Font& used = font(face, pixels);
    float width = 0.0f;
    for (const char c : words) {
        width += used.find(c).advance * static_cast<float>(pixels);
    }
    return width;
}

float Overlay::text(float x, float y, float height, std::string_view words, Color color, Align align, Face face) {
    color.a *= opacity_;
    const auto pixels = std::max(static_cast<int>(height + 0.5f), 4);
    const Font& used = font(face, pixels);
    const float width = text_width(height, words, face);
    // On whole pixels, or the letters would blur.
    x = std::round(align == Align::left ? x : align == Align::center ? x - width / 2 : x - width);
    y = std::round(y);
    const GLuint texture = used.image;
    if (batches_.empty() || (batches_.back().texture != 0 && batches_.back().texture != texture)) {
        batches_.push_back({points_.size(), texture});
    }
    batches_.back().texture = texture;
    const auto line = static_cast<float>(pixels);
    for (const char c : words) {
        const Letters::Letter& l = used.find(c);
        const float left = x + l.left * line;
        const float top = y + l.top * line;
        const float right = left + l.width * line;
        const float bottom = top + l.height * line;
        const auto corner = [&](float px, float py, float u, float v) {
            return Point{px, py, u, v, {}, color, letter};
        };
        const Point a = corner(left, top, l.u0, l.v0);
        const Point b = corner(right, top, l.u1, l.v0);
        const Point c2 = corner(right, bottom, l.u1, l.v1);
        const Point d = corner(left, bottom, l.u0, l.v1);
        points_.insert(points_.end(), {a, b, c2, a, c2, d});
        x += l.advance * line;
    }
    return width;
}

void Overlay::flush(Size size) {
    if (size.width > 0 && size.height > 0 && !points_.empty()) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glViewport(0, 0, size.width, size.height);
        shader_.use();
        shader_.set("size", static_cast<float>(size.width), static_cast<float>(size.height));
        glBindVertexArray(vertex_array_);
        glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(points_.size() * sizeof(Point)), points_.data(),
                     GL_STREAM_DRAW);
        glActiveTexture(GL_TEXTURE0);
        for (std::size_t i = 0; i < batches_.size(); ++i) {
            const std::size_t end = i + 1 < batches_.size() ? batches_[i + 1].first : points_.size();
            glBindTexture(GL_TEXTURE_2D, batches_[i].texture);
            glDrawArrays(GL_TRIANGLES, static_cast<GLint>(batches_[i].first),
                         static_cast<GLsizei>(end - batches_[i].first));
        }
        glDisable(GL_BLEND);
    }
    points_.clear();
    batches_.clear();
}

}  // namespace render
