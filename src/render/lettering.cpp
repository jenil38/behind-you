#include "render/lettering.hpp"

#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <map>
#include <string>
#include <utility>

#include "title_face.hpp"

namespace render {
namespace {

// Lets Windows draw a line of text, white on black, and reads it back.
class Canvas {
public:
    Canvas(int width, int height) : width_(std::max(width, 1)), height_(std::max(height, 1)) {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = width_;
        info.bmiHeader.biHeight = -height_;  // first row at the top
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        device_ = CreateCompatibleDC(nullptr);
        bitmap_ = CreateDIBSection(device_, &info, DIB_RGB_COLORS, &bits_, nullptr, 0);
        SelectObject(device_, bitmap_);
        SetTextColor(device_, RGB(255, 255, 255));
        SetBkMode(device_, TRANSPARENT);
    }
    ~Canvas() {
        DeleteDC(device_);
        DeleteObject(bitmap_);
        for (const auto& [key, font] : fonts_) {
            DeleteObject(font);
        }
    }
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    void choose(Painter::Face face, int height) {
        assert(face != Painter::Face::title);  // Windows does not know that one
        auto& font = fonts_[{face, height}];
        if (!font) {
            const char* name = face == Painter::Face::condensed ? "Bahnschrift Condensed"
                               : face == Painter::Face::stencil ? "Stencil"
                                                                : "Segoe UI Semibold";
            font = CreateFontA(height, 0, 0, 0, face == Painter::Face::condensed ? FW_SEMIBOLD : FW_NORMAL, FALSE,
                               FALSE, FALSE, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                               DEFAULT_PITCH | FF_SWISS, name);
        }
        SelectObject(device_, font);
    }
    SIZE measure(std::string_view words) const {
        SIZE size{};
        GetTextExtentPoint32A(device_, words.data(), static_cast<int>(words.size()), &size);
        return size;
    }
    void write(int x, int y, std::string_view words) {
        TextOutA(device_, x, y, words.data(), static_cast<int>(words.size()));
        GdiFlush();
    }
    void clear() {
        std::fill_n(static_cast<std::uint32_t*>(bits_), static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_), 0u);
    }
    std::uint8_t cover(int x, int y) const {
        return static_cast<std::uint8_t>(static_cast<const std::uint32_t*>(bits_)[y * width_ + x] & 255u);
    }

private:
    int width_;
    int height_;
    HDC device_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    void* bits_ = nullptr;
    std::map<std::pair<Painter::Face, int>, HFONT> fonts_;
};

}  // namespace

Painter::Painter(int width, int height)
    : width_(width),
      height_(height),
      right_(width),
      bottom_(height),
      pixels_(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 0) {}

void Painter::clip(int x, int y, int width, int height) {
    left_ = std::max(x, 0);
    top_ = std::max(y, 0);
    right_ = std::min(x + width, width_);
    bottom_ = std::min(y + height, height_);
}

void Painter::put(int x, int y, Ink ink, float share) {
    if (x < left_ || y < top_ || x >= right_ || y >= bottom_) {
        return;
    }
    std::uint8_t* pixel = &pixels_[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x)) * 4];
    const float cover = std::clamp(ink.cover * share, 0.0f, 1.0f);
    const float below = static_cast<float>(pixel[3]) / 255.0f * (1.0f - cover);
    const float total = cover + below;
    if (total <= 0.0f) {
        return;
    }
    for (int i = 0; i < 3; ++i) {
        const auto wanted = static_cast<float>((ink.color >> (16 - 8 * i)) & 255u);
        pixel[i] = static_cast<std::uint8_t>((wanted * cover + static_cast<float>(pixel[i]) * below) / total + 0.5f);
    }
    pixel[3] = static_cast<std::uint8_t>(total * 255.0f + 0.5f);
}

int Painter::text_width(int height, std::string_view words, Face face) {
    if (face == Face::title) {
        float width = 0.0f;
        for (const char c : words) {
            width += title_face::advance(c) * static_cast<float>(height);
        }
        return static_cast<int>(width + 0.5f);
    }
    Canvas canvas(1, 1);
    canvas.choose(face, height);
    return canvas.measure(words).cx;
}

int Painter::text(int x, int y, int height, std::string_view words, Ink ink, Face face) {
    const int width = text_width(height, words, face);
    if (face == Face::title) {
        float at = static_cast<float>(x);
        for (const char c : words) {
            const float next = at + title_face::advance(c) * static_cast<float>(height);
            const int wide = static_cast<int>(next - at) + 2;
            const std::vector<std::uint8_t> letter = title_face::draw(c, height, 1, 0, wide, height);
            for (int row = 0; row < height; ++row) {
                for (int column = 0; column < wide; ++column) {
                    if (const std::uint8_t cover = letter[static_cast<std::size_t>(row * wide + column)]) {
                        put(static_cast<int>(at) + column - 1, y + row, ink, static_cast<float>(cover) / 255.0f);
                    }
                }
            }
            at = next;
        }
        return width;
    }
    Canvas canvas(width + 4, height + 4);
    canvas.choose(face, height);
    canvas.clear();
    canvas.write(1, 0, words);
    for (int row = 0; row < height + 4; ++row) {
        for (int column = 0; column < width + 4; ++column) {
            if (const std::uint8_t cover = canvas.cover(column, row)) {
                put(x + column - 1, y + row, ink, static_cast<float>(cover) / 255.0f);
            }
        }
    }
    return width;
}

void Painter::rectangle(int x, int y, int width, int height, Ink ink) {
    for (int row = y; row < y + height; ++row) {
        for (int column = x; column < x + width; ++column) {
            put(column, row, ink, 1.0f);
        }
    }
}

void Painter::frame(int x, int y, int width, int height, int thickness, Ink ink) {
    rectangle(x, y, width, thickness, ink);
    rectangle(x, y + height - thickness, width, thickness, ink);
    rectangle(x, y + thickness, thickness, height - 2 * thickness, ink);
    rectangle(x + width - thickness, y + thickness, thickness, height - 2 * thickness, ink);
}

void Painter::stripes(int x, int y, int width, int height, int bar, Ink ink) {
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            const float at = std::fmod(static_cast<float>(column + row), static_cast<float>(2 * bar));
            const float edge = std::min({at, static_cast<float>(bar) - at + 1.0f, 1.0f});
            put(x + column, y + row, ink, std::max(edge, 0.0f));
        }
    }
}

void Painter::triangle(float ax, float ay, float bx, float by, float cx, float cy, Ink ink) {
    const auto side = [](float px, float py, float qx, float qy, float x, float y) {
        const float length = std::hypot(qx - px, qy - py);
        return ((qx - px) * (y - py) - (qy - py) * (x - px)) / std::max(length, 1e-3f);
    };
    const float turn = side(ax, ay, bx, by, cx, cy) < 0.0f ? -1.0f : 1.0f;
    for (int y = static_cast<int>(std::min({ay, by, cy})) - 1; y <= static_cast<int>(std::max({ay, by, cy})) + 1; ++y) {
        for (int x = static_cast<int>(std::min({ax, bx, cx})) - 1; x <= static_cast<int>(std::max({ax, bx, cx})) + 1; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            const float py = static_cast<float>(y) + 0.5f;
            const float inside = std::min({turn * side(ax, ay, bx, by, px, py), turn * side(bx, by, cx, cy, px, py),
                                           turn * side(cx, cy, ax, ay, px, py)});
            put(x, y, ink, std::clamp(inside + 0.5f, 0.0f, 1.0f));
        }
    }
}

void Painter::disc(float x, float y, float radius, Ink ink) {
    for (int row = static_cast<int>(y - radius) - 1; row <= static_cast<int>(y + radius) + 1; ++row) {
        for (int column = static_cast<int>(x - radius) - 1; column <= static_cast<int>(x + radius) + 1; ++column) {
            const float d = std::hypot(static_cast<float>(column) + 0.5f - x, static_cast<float>(row) + 0.5f - y);
            put(column, row, ink, std::clamp(radius - d + 0.5f, 0.0f, 1.0f));
        }
    }
}

Picture Painter::take() const {
    Picture picture{width_, height_, {}};
    picture.pixels.resize(pixels_.size());
    const std::size_t row = static_cast<std::size_t>(width_) * 4;
    for (std::size_t y = 0; y < static_cast<std::size_t>(height_); ++y) {
        std::copy_n(pixels_.begin() + static_cast<std::ptrdiff_t>(y * row), row,
                    picture.pixels.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(height_) - 1 - y) * row));
    }
    return picture;
}

Letters::Letters(Painter::Face face, int pixels) : width(1024) {
    const bool own = face == Painter::Face::title;
    Canvas canvas(width, pixels * 2);
    if (!own) {
        canvas.choose(face, pixels);
    }
    constexpr int border = 3;
    const auto line = static_cast<float>(pixels);
    int x = 0;
    int y = 0;
    std::vector<std::uint8_t> rows;
    const int row_height = pixels + 2 * border;
    rows.resize(static_cast<std::size_t>(width * row_height), 0);
    for (char c = ' '; c <= '~'; ++c) {
        if (own && c >= 'a' && c <= 'z') {
            letters.push_back(letters[static_cast<std::size_t>(c - 'a' + 'A' - ' ')]);
            continue;
        }
        const std::string_view one(&c, 1);
        const float exact = own ? title_face::advance(c) * line : static_cast<float>(canvas.measure(one).cx);
        const int advance = static_cast<int>(std::ceil(exact));
        const int box = advance + 2 * border + 4;  // slanted parts may stick out
        if (x + box > width) {
            x = 0;
            y += row_height;
            rows.resize(static_cast<std::size_t>(width * (y + row_height)), 0);
        }
        std::vector<std::uint8_t> drawn;
        if (own) {
            drawn = title_face::draw(c, pixels, border + 2, border, box, row_height);
        } else {
            canvas.clear();
            canvas.write(border + 2, border, one);
        }
        for (int row = 0; row < row_height; ++row) {
            for (int column = 0; column < box; ++column) {
                rows[static_cast<std::size_t>((y + row) * width + x + column)] =
                    own ? drawn[static_cast<std::size_t>(row * box + column)] : canvas.cover(column, row);
            }
        }
        Letter letter;
        letter.u0 = static_cast<float>(x) / static_cast<float>(width);
        letter.u1 = static_cast<float>(x + box) / static_cast<float>(width);
        letter.v0 = static_cast<float>(y);  // made relative once the height is known
        letter.v1 = static_cast<float>(y + row_height);
        letter.left = static_cast<float>(-border - 2) / line;
        letter.top = static_cast<float>(-border) / line;
        letter.width = static_cast<float>(box) / line;
        letter.height = static_cast<float>(row_height) / line;
        letter.advance = exact / line;
        letters.push_back(letter);
        x += box;
    }
    height = y + row_height;
    for (Letter& letter : letters) {
        letter.v0 /= static_cast<float>(height);
        letter.v1 /= static_cast<float>(height);
    }
    cover = std::move(rows);
}

}  // namespace render
