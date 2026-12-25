#include "ui.hpp"

#include <algorithm>
#include <cmath>

#include "client/hud.hpp"

namespace client {

using render::Key;
using Align = render::Overlay::Align;

void Ui::begin(float x, float y, float width) {
    unit_ = static_cast<float>(window_.framebuffer_size().height) / 1080.0f;
    x_ = x * unit_;
    y_ = y * unit_;
    width_ = width * unit_;
    index_ = 0;
    note_.clear();
    typed_ = window_.take_typed();
    last_cursor_ = cursor_;
    cursor_ = window_.cursor();
    if (!window_.left_mouse_down()) {
        dragging_ = false;
    }
}

Ui::Row Ui::row(std::string_view label, std::string_view note, bool enabled) {
    const float height = 58 * unit_;
    Row out;
    out.y = y_;
    out.hovered = cursor_.x >= x_ - 24 * unit_ && cursor_.x < x_ + width_ && cursor_.y >= y_ && cursor_.y < y_ + height;
    const bool moved = cursor_.x != last_cursor_.x || cursor_.y != last_cursor_.y;
    if (enabled && out.hovered && (moved || window_.left_mouse_pressed()) && !dragging_) {
        chosen_ = index_;
    }
    out.chosen = enabled && chosen_ == index_;
    out.clicked = enabled && out.hovered && window_.left_mouse_pressed();
    if (out.chosen) {
        note_ = note;
    }
    const float left = x_ - 24 * unit_;
    const float across = width_ + 24 * unit_;
    ink::plate(draw_, left, y_, across, height, unit_, 0.62f, out.chosen);
    if (out.chosen) {
        draw_.fade(left, y_, across, height, {1.0f, 0.70f, 0.25f, 0.24f}, {1.0f, 0.70f, 0.25f, 0.02f});
        draw_.rectangle(left, y_, 5 * unit_, height, ink::amber);
    }
    ink::write(draw_, x_, y_ + 8 * unit_, 40 * unit_, label, !enabled ? ink::faded(ink::dim, 0.5f) : out.chosen ? ink::white : ink::dim);
    y_ += height + 10 * unit_;
    ++index_;
    return out;
}

bool Ui::button(std::string_view label, std::string_view note, bool enabled) {
    const Row r = row(label, note, enabled);
    return r.clicked || (r.chosen && window_.key_pressed(Key::enter));
}

bool Ui::main_button(std::string_view label, std::string_view note) {
    const float y = y_;
    const Row r = row(label, note, true);
    const float left = x_ - 24 * unit_;
    const float across = width_ + 24 * unit_;
    draw_.rectangle(left, y, across, 58 * unit_, r.chosen ? render::Color{1.0f, 0.78f, 0.34f, 1.0f} : render::Color{0.80f, 0.55f, 0.19f, 1.0f}, 2 * unit_);
    draw_.text(left + across / 2, y + 1 * unit_, 58 * unit_, label, {0.08f, 0.06f, 0.03f, 1.0f}, Align::center, render::Overlay::Face::title);
    return r.clicked || (r.chosen && window_.key_pressed(Key::enter));
}

Ui::Touch Ui::area(float x, float y, float width, float height) {
    const render::MouseDelta at = window_.cursor();
    const bool here = at.x >= x && at.x < x + width && at.y >= y && at.y < y + height;
    const bool clicked = here && window_.left_mouse_pressed();
    pressed_ |= clicked;
    return {here, clicked};
}

int Ui::choice(std::string_view label, std::string_view value, std::string_view note) {
    const Row r = row(label, note, true);
    const float right = x_ + width_ - 20 * unit_;
    const render::Color color = r.chosen ? ink::white : ink::dim;
    const float middle = right - 130 * unit_;
    ink::write(draw_, middle, r.y + 11 * unit_, 34 * unit_, value, color, Align::center);
    for (const float side : {-1.0f, 1.0f}) {
        const float ax = middle + side * 118 * unit_;
        draw_.line(ax, r.y + 20 * unit_, ax + side * 9 * unit_, r.y + 29 * unit_, 3 * unit_, color);
        draw_.line(ax, r.y + 38 * unit_, ax + side * 9 * unit_, r.y + 29 * unit_, 3 * unit_, color);
    }
    if (r.clicked) {
        return cursor_.x < middle ? -1 : 1;
    }
    if (r.chosen) {
        return window_.key_pressed(Key::left) ? -1 : window_.key_pressed(Key::right) || window_.key_pressed(Key::enter) ? 1 : 0;
    }
    return 0;
}

bool Ui::slider(std::string_view label, float& value, std::string_view note) {
    const Row r = row(label, note, true);
    const float length = 260 * unit_;
    const float left = x_ + width_ - 20 * unit_ - length;
    const float y = r.y + 28 * unit_;
    const render::Color color = r.chosen ? ink::amber : ink::dim;
    draw_.rectangle(left, y - 2 * unit_, length, 4 * unit_, {1, 1, 1, 0.25f});
    draw_.rectangle(left, y - 2 * unit_, length * value, 4 * unit_, color);
    draw_.rectangle(left + length * value - 9 * unit_, y - 9 * unit_, 18 * unit_, 18 * unit_, color, 2 * unit_);
    const float before = value;
    if (r.clicked && cursor_.x > left - 20 * unit_) {
        dragging_ = true;
    }
    if (dragging_ && r.chosen) {
        value = std::clamp((cursor_.x - left) / length, 0.0f, 1.0f);
    }
    if (r.chosen && window_.key_pressed(Key::left)) value = std::max(0.0f, std::round(value * 20 - 1) / 20);
    if (r.chosen && window_.key_pressed(Key::right)) value = std::min(1.0f, std::round(value * 20 + 1) / 20);
    return value != before;
}

bool Ui::field(std::string_view label, std::string& text, std::size_t most, std::string_view note) {
    const Row r = row(label, note, true);
    const float length = 380 * unit_;
    const float left = x_ + width_ - 20 * unit_ - length;
    draw_.rectangle(left, r.y + 8 * unit_, length, 42 * unit_, {0, 0, 0, 0.45f}, 3 * unit_);
    draw_.outline(left, r.y + 8 * unit_, length, 42 * unit_, std::max(1.0f, 1.5f * unit_), r.chosen ? ink::amber : render::Color{1, 1, 1, 0.25f}, 3 * unit_);
    if (r.chosen) {
        text = (text + typed_).substr(0, most);
        if (window_.key_pressed(Key::backspace) && !text.empty()) {
            text.pop_back();
        }
    }
    const float end = ink::write(draw_, left + 14 * unit_, r.y + 12 * unit_, 33 * unit_, text, r.chosen ? ink::white : ink::dim);
    if (r.chosen && std::fmod(window_.time_seconds(), 1.0) < 0.55) {
        draw_.rectangle(left + 16 * unit_ + end, r.y + 14 * unit_, 2 * unit_, 30 * unit_, ink::white);
    }
    return r.chosen && window_.key_pressed(Key::enter);
}

void Ui::end() {
    moved_ |= chosen_ != heard_;
    pressed_ |= window_.key_pressed(Key::enter) || window_.key_pressed(Key::left) || window_.key_pressed(Key::right) ||
                (window_.left_mouse_pressed() && cursor_.x >= x_ - 24 * unit_ && cursor_.x < x_ + width_);
    heard_ = chosen_;
    if (index_ > 0) {
        if (window_.key_pressed(Key::down)) chosen_ = (chosen_ + 1) % index_;
        if (window_.key_pressed(Key::up)) chosen_ = (chosen_ + index_ - 1) % index_;
        chosen_ = std::min(chosen_, index_ - 1);
    }
    if (!note_.empty()) {
        ink::write(draw_, x_ - 20 * unit_, y_ + 8 * unit_, 27 * unit_, note_, ink::white);
    }
}

}  // namespace client
