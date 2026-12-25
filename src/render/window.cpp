#include "render/window.hpp"

#include <glad/gl.h>
// glad must come before GLFW, which would otherwise include the system GL header.
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#define NOMINMAX
#include <windows.h>
// After windows.h
#include <dwmapi.h>
#include <timeapi.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>

namespace render {
namespace {

std::string glfw_error(const std::string& what) {
    const char* detail = nullptr;
    glfwGetError(&detail);
    return detail ? what + ": " + detail : what;
}

void GLAD_API_PTR on_gl_message(GLenum, GLenum type, GLuint, GLenum severity, GLsizei,
                                const GLchar* message, const void*) {
    if (type == GL_DEBUG_TYPE_ERROR || severity == GL_DEBUG_SEVERITY_HIGH) {
        std::cerr << "OpenGL: " << message << '\n';
    }
}

int to_glfw(Key key) {
    switch (key) {
        case Key::w: return GLFW_KEY_W;
        case Key::a: return GLFW_KEY_A;
        case Key::s: return GLFW_KEY_S;
        case Key::d: return GLFW_KEY_D;
        case Key::space: return GLFW_KEY_SPACE;
        case Key::escape: return GLFW_KEY_ESCAPE;
        case Key::r: return GLFW_KEY_R;
        case Key::f: return GLFW_KEY_F;
        case Key::e: return GLFW_KEY_E;
        case Key::up: return GLFW_KEY_UP;
        case Key::down: return GLFW_KEY_DOWN;
        case Key::left: return GLFW_KEY_LEFT;
        case Key::right: return GLFW_KEY_RIGHT;
        case Key::enter: return GLFW_KEY_ENTER;
        case Key::backspace: return GLFW_KEY_BACKSPACE;
        case Key::tab: return GLFW_KEY_TAB;
        case Key::f3: return GLFW_KEY_F3;
        case Key::f11: return GLFW_KEY_F11;
        case Key::f12: return GLFW_KEY_F12;
        case Key::count: break;
    }
    return GLFW_KEY_UNKNOWN;
}

}  // namespace

Window::Window(const WindowOptions& options) {
    if (!glfwInit()) {
        throw std::runtime_error(glfw_error("Could not start GLFW"));
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, options.visible && options.in_front ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_DEPTH_BITS, 0);
#ifndef NDEBUG
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif

    handle_ = glfwCreateWindow(options.width, options.height, options.title, nullptr, nullptr);
    if (!handle_) {
        // The destructor does not run when a constructor throws, so clean up here.
        const std::string message = glfw_error("Could not open an OpenGL 4.3 window");
        glfwTerminate();
        throw std::runtime_error(message);
    }
    glfwSetWindowUserPointer(handle_, this);
    glfwSetCharCallback(handle_, [](GLFWwindow* handle, unsigned int letter) {
        if (letter >= ' ' && letter <= '~') {
            static_cast<Window*>(glfwGetWindowUserPointer(handle))->typed_ += static_cast<char>(letter);
        }
    });
    // A quick tap counts even if it is over before the next frame begins.
    glfwSetInputMode(handle_, GLFW_STICKY_KEYS, GLFW_TRUE);
    glfwSetInputMode(handle_, GLFW_STICKY_MOUSE_BUTTONS, GLFW_TRUE);
    glfwMakeContextCurrent(handle_);
    if (!gladLoadGL(glfwGetProcAddress)) {
        glfwDestroyWindow(handle_);
        glfwTerminate();
        throw std::runtime_error("Could not load the OpenGL functions");
    }
    glfwSwapInterval(0);  // see swap_buffers()
    if (options.visible && !options.in_front) {
        SetWindowPos(glfwGetWin32Window(handle_), HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    timeBeginPeriod(1);  // sleep in steps of 1 ms, not 16

#ifndef NDEBUG
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(on_gl_message, nullptr);
#endif
}

Window::~Window() {
    timeEndPeriod(1);
    glDeleteSync(in_flight_);
    glfwDestroyWindow(handle_);
    glfwTerminate();
}

bool Window::should_close() const { return glfwWindowShouldClose(handle_) != 0; }

void Window::poll_events() {
    if (glfwGetWindowAttrib(handle_, GLFW_ICONIFIED)) {
        glfwWaitEventsTimeout(0.015);  // nothing to show, so nothing to hurry for
    } else {
        glfwPollEvents();
    }
    for (std::size_t i = 0; i < down_.size(); ++i) {
        const bool now = glfwGetKey(handle_, to_glfw(static_cast<Key>(i))) == GLFW_PRESS;
        pressed_[i] = now && !down_[i];
        down_[i] = now;
    }
    const bool left = glfwGetMouseButton(handle_, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    click_ = left && !left_down_;
    left_down_ = left;
    right_down_ = glfwGetMouseButton(handle_, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    const auto held = [&](int key) { return glfwGetKey(handle_, key) == GLFW_PRESS; };
    const bool paste = (held(GLFW_KEY_LEFT_CONTROL) || held(GLFW_KEY_RIGHT_CONTROL)) && held(GLFW_KEY_V);
    if (paste && !paste_was_down_) {
        if (const char* pasted = glfwGetClipboardString(handle_)) {
            for (const char* c = pasted; *c != 0 && typed_.size() < 200; ++c) {
                if (*c >= ' ' && *c <= '~') {
                    typed_ += *c;
                }
            }
        }
    }
    paste_was_down_ = paste;
}

void Window::swap_buffers() {
    glfwSwapBuffers(handle_);
    if (waits_) {
        // Wait for Windows to put the picture on the screen instead of having the driver
        // wait for the screen itself. A driver shows a frame that is a moment too late
        // only at the next refresh: the graphics card idles, slows down to save power,
        // and then every frame is late. That halved the frame rate.
        DwmFlush();
    }
    // Stay at most one frame ahead of the graphics card, so what is shown is fresh.
    if (in_flight_) {
        glClientWaitSync(in_flight_, GL_SYNC_FLUSH_COMMANDS_BIT, 100'000'000);
        glDeleteSync(in_flight_);
    }
    in_flight_ = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
}

Size Window::framebuffer_size() const {
    Size size;
    glfwGetFramebufferSize(handle_, &size.width, &size.height);
    return size;
}

bool Window::save_picture(const std::string& path) const {
    const Size size = framebuffer_size();
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(size.width) * size.height * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadPixels(0, 0, size.width, size.height, GL_BGRA, GL_UNSIGNED_BYTE, pixels.data());
    BITMAPINFOHEADER picture{};
    picture.biSize = sizeof(picture);
    picture.biWidth = size.width;
    picture.biHeight = size.height;
    picture.biPlanes = 1;
    picture.biBitCount = 32;
    BITMAPFILEHEADER file{};
    file.bfType = 0x4d42;  // "BM"
    file.bfOffBits = sizeof(file) + sizeof(picture);
    file.bfSize = file.bfOffBits + static_cast<DWORD>(pixels.size());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(&file), sizeof(file));
    out.write(reinterpret_cast<const char*>(&picture), sizeof(picture));
    out.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    return out.good();
}

double Window::time_seconds() const { return glfwGetTime(); }

double Window::refresh_interval() const {
    const GLFWvidmode* mode = glfwGetVideoMode(glfwGetPrimaryMonitor());
    return 1.0 / (mode && mode->refreshRate > 0 ? mode->refreshRate : 60);
}

bool Window::focused() const { return glfwGetWindowAttrib(handle_, GLFW_FOCUSED) != 0; }
bool Window::key_pressed(Key key) const { return pressed_[static_cast<std::size_t>(key)]; }

bool Window::anything_pressed() const {
    // The keys of the program itself come last and do not count.
    return click_ || std::any_of(pressed_.begin(), pressed_.begin() + static_cast<std::ptrdiff_t>(Key::f3), [](bool now) { return now; });
}

MouseDelta Window::cursor() const {
    double x = 0.0;
    double y = 0.0;
    glfwGetCursorPos(handle_, &x, &y);
    // Screen coordinates and pixels differ on some displays.
    int width = 1;
    int height = 1;
    glfwGetWindowSize(handle_, &width, &height);
    const Size size = framebuffer_size();
    return {static_cast<float>(x * size.width / std::max(width, 1)), static_cast<float>(y * size.height / std::max(height, 1))};
}

std::string Window::take_typed() { return std::exchange(typed_, {}); }

void Window::set_fullscreen(bool fullscreen) {
    if (fullscreen == fullscreen_) {
        return;
    }
    fullscreen_ = fullscreen;
    if (fullscreen) {
        // The screen that shows the middle of the window.
        glfwGetWindowPos(handle_, &window_x_, &window_y_);
        glfwGetWindowSize(handle_, &window_size_.width, &window_size_.height);
        const int middle_x = window_x_ + window_size_.width / 2;
        const int middle_y = window_y_ + window_size_.height / 2;
        int count = 0;
        GLFWmonitor** monitors = glfwGetMonitors(&count);
        GLFWmonitor* chosen = glfwGetPrimaryMonitor();
        for (int i = 0; i < count; ++i) {
            int x = 0;
            int y = 0;
            glfwGetMonitorPos(monitors[i], &x, &y);
            const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
            if (mode && middle_x >= x && middle_x < x + mode->width && middle_y >= y && middle_y < y + mode->height) {
                chosen = monitors[i];
            }
        }
        if (const GLFWvidmode* mode = chosen ? glfwGetVideoMode(chosen) : nullptr) {
            // A window without a frame that covers everything. The extra line keeps
            // drivers from taking over the screen, which would tear the picture.
            int x = 0;
            int y = 0;
            glfwGetMonitorPos(chosen, &x, &y);
            glfwSetWindowAttrib(handle_, GLFW_DECORATED, GLFW_FALSE);
            glfwSetWindowMonitor(handle_, nullptr, x, y, mode->width, mode->height + 1, 0);
        }
    } else {
        glfwSetWindowAttrib(handle_, GLFW_DECORATED, GLFW_TRUE);
        glfwSetWindowMonitor(handle_, nullptr, window_x_, window_y_, window_size_.width, window_size_.height, 0);
    }
}

void Window::set_waits_for_screen(bool waits) {
    waits_ = waits;
}

void Window::capture_cursor(bool captured) {
    if (captured == captured_) {
        return;
    }
    captured_ = captured;
    glfwSetInputMode(handle_, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    if (glfwRawMouseMotionSupported()) {
        glfwSetInputMode(handle_, GLFW_RAW_MOUSE_MOTION, captured ? GLFW_TRUE : GLFW_FALSE);
    }
    glfwGetCursorPos(handle_, &last_x_, &last_y_);
}

MouseDelta Window::take_mouse_delta() {
    if (!captured_) {
        return {};
    }
    double x = 0.0;
    double y = 0.0;
    glfwGetCursorPos(handle_, &x, &y);
    const MouseDelta delta{static_cast<float>(x - last_x_), static_cast<float>(y - last_y_)};
    last_x_ = x;
    last_y_ = y;
    return delta;
}

}  // namespace render
