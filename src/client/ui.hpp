#pragma once

#include <string>
#include <utility>
#include <string_view>

#include "render/overlay.hpp"
#include "render/window.hpp"

namespace client {

// Menus. Each row is drawn and answered by the same call, every frame, so a page is
// just a few lines of code and there is nothing to keep in step. Works with the
// mouse and with the arrow keys.
class Ui {
public:
    Ui(render::Overlay& overlay, render::Window& window) : draw_(overlay), window_(window) {}

    void begin(float x, float y, float width);
    // For the one thing a page is about.
    bool main_button(std::string_view label, std::string_view note = {});
    bool button(std::string_view label, std::string_view note = {}, bool enabled = true);
    // -1, 0 or 1: how to change what is shown.
    int choice(std::string_view label, std::string_view value, std::string_view note = {});
    // True while it changes.
    bool slider(std::string_view label, float& value, std::string_view note = {});
    // True when enter is pressed in it.
    bool field(std::string_view label, std::string& text, std::size_t most, std::string_view note = {});
    void gap(float height) { y_ += height * unit_; }
    // Also writes the note of the row that is chosen.
    void end();

    struct Touch {
        bool hovered = false;
        bool clicked = false;
    };
    // Any other part of the screen that can be clicked, in pixels.
    Touch area(float x, float y, float width, float height);

    // Back to the first row, for a new page.
    void reset() { chosen_ = heard_ = 0; }
    // True once after another row was chosen, or after something was pressed.
    bool moved() { return std::exchange(moved_, false); }
    bool pressed() { return std::exchange(pressed_, false); }
    float y() const { return y_; }

private:
    struct Row {
        float y = 0.0f;
        bool chosen = false;
        bool hovered = false;
        bool clicked = false;
    };
    Row row(std::string_view label, std::string_view note, bool enabled);

    render::Overlay& draw_;
    render::Window& window_;
    float x_ = 0.0f;
    float y_ = 0.0f;
    float width_ = 0.0f;
    float unit_ = 1.0f;
    int index_ = 0;
    int chosen_ = 0;
    int heard_ = 0;
    bool moved_ = false;
    bool pressed_ = false;
    bool dragging_ = false;
    std::string note_;
    std::string typed_;
    render::MouseDelta cursor_;
    render::MouseDelta last_cursor_;
};

}  // namespace client
