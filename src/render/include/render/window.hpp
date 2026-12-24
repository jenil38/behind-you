#pragma once

struct GLFWwindow;

namespace render {

struct Size {
    int width = 0;
    int height = 0;
};

struct MouseDelta {
    float x = 0.0f;
    float y = 0.0f;
};

enum class Key { w, a, s, d, space, escape, r };

struct WindowOptions {
    int width = 1280;
    int height = 720;
    const char* title = "Arena";
    bool visible = true;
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
    double time_seconds() const;

    bool focused() const;
    bool key_down(Key key) const;
    bool left_mouse_down() const;

    // While captured the cursor is hidden and only relative movement matters.
    void capture_cursor(bool captured);
    bool cursor_captured() const { return captured_; }
    // Movement since the last call. Always zero while the cursor is free.
    MouseDelta take_mouse_delta();

private:
    GLFWwindow* handle_ = nullptr;
    bool captured_ = false;
    double last_x_ = 0.0;
    double last_y_ = 0.0;
    double refresh_interval_ = 0.0;
    double last_refresh_ = 0.0;
};

}  // namespace render
