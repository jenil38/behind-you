#pragma once

#include <array>
#include <string>

struct GLFWwindow;
struct __GLsync;

namespace render {

struct Size {
    int width = 0;
    int height = 0;
};

struct MouseDelta {
    float x = 0.0f;
    float y = 0.0f;
};

enum class Key { w, a, s, d, space, escape, r, f, e, up, down, left, right, enter, backspace, tab, f3, f11, f12, count };

struct WindowOptions {
    int width = 1280;
    int height = 720;
    const char* title = "Behind You";
    bool visible = true;
    bool in_front = true;  // otherwise it opens behind the other windows and leaves them the keyboard
};

// Owns the OS window and its OpenGL context. Only one may exist at a time, and
// it must outlive every other GL object (declare it first).
class Window {
public:
    explicit Window(const WindowOptions& options = {});
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool should_close() const;
    void poll_events();
    // Shows the finished frame, then waits for the screen to be ready for the
    // next one. Read input straight after this to keep it fresh.
    void swap_buffers();

    Size framebuffer_size() const;
    // Writes the frame drawn so far to a .bmp file. False if that is not possible.
    bool save_picture(const std::string& path) const;
    double time_seconds() const;
    // Between two pictures on the screen.
    double refresh_interval() const;

    bool focused() const;
    // As of the last call of poll_events().
    bool key_down(Key key) const { return down_[static_cast<std::size_t>(key)]; }
    // Went down between the last two calls of poll_events().
    bool key_pressed(Key key) const;
    // Any key or button of the game.
    bool anything_pressed() const;
    bool left_mouse_down() const { return left_down_; }
    bool right_mouse_down() const { return right_down_; }
    bool left_mouse_pressed() const { return click_; }
    // Of the free cursor, in pixels from the top left.
    MouseDelta cursor() const;
    // Letters typed since the last call, including pasted ones.
    std::string take_typed();

    bool fullscreen() const { return fullscreen_; }
    void set_fullscreen(bool fullscreen);
    // Waiting for the screen avoids torn pictures.
    void set_waits_for_screen(bool waits);

    // While captured the cursor is hidden and only relative movement matters.
    void capture_cursor(bool captured);
    bool cursor_captured() const { return captured_; }
    // Movement since the last call. Always zero while the cursor is free.
    MouseDelta take_mouse_delta();

private:
    GLFWwindow* handle_ = nullptr;
    bool captured_ = false;
    bool waits_ = true;
    __GLsync* in_flight_ = nullptr;  // the end of the last frame, for the graphics card
    double last_x_ = 0.0;
    double last_y_ = 0.0;
    std::array<bool, static_cast<std::size_t>(Key::count)> down_{};
    std::array<bool, static_cast<std::size_t>(Key::count)> pressed_{};
    bool left_down_ = false;
    bool right_down_ = false;
    bool click_ = false;
    bool paste_was_down_ = false;
    std::string typed_;
    bool fullscreen_ = false;
    int window_x_ = 0;  // where it was before it filled the screen
    int window_y_ = 0;
    Size window_size_;
};

}  // namespace render
