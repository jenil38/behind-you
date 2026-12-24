#include "render/window.hpp"

#include <glad/gl.h>
// glad must come before GLFW, which would otherwise include the system GL header.
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

#define NOMINMAX
#include <windows.h>
#include <timeapi.h>

namespace render {
namespace {

// The fastest connected monitor, since the window can be moved between them.
int highest_refresh_rate() {
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    int highest = 60;
    for (int i = 0; i < count; ++i) {
        if (const GLFWvidmode* mode = glfwGetVideoMode(monitors[i])) {
            highest = std::max(highest, mode->refreshRate);
        }
    }
    return highest;
}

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
    glfwWindowHint(GLFW_VISIBLE, options.visible ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_SAMPLES, 4);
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
    glfwMakeContextCurrent(handle_);
    if (!gladLoadGL(glfwGetProcAddress)) {
        glfwDestroyWindow(handle_);
        glfwTerminate();
        throw std::runtime_error("Could not load the OpenGL functions");
    }
    glfwSwapInterval(1);
    refresh_interval_ = 1.0 / highest_refresh_rate();
    timeBeginPeriod(1);  // sleep in steps of 1 ms, not 16

#ifndef NDEBUG
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(on_gl_message, nullptr);
#endif
}

Window::~Window() {
    timeEndPeriod(1);
    glfwDestroyWindow(handle_);
    glfwTerminate();
}

bool Window::should_close() const { return glfwWindowShouldClose(handle_) != 0; }
void Window::poll_events() { glfwPollEvents(); }

void Window::swap_buffers() {
    glfwSwapBuffers(handle_);
    // Some drivers (Intel's here) wait for the refresh in a busy loop, using a
    // whole CPU core. Sleep through most of the wait and leave them the last bit.
    constexpr double margin = 0.003;
    const double wait = last_refresh_ + refresh_interval_ - margin - glfwGetTime();
    if (wait > 0.0) {
        std::this_thread::sleep_for(std::chrono::duration<double>(wait));
    }
    glFinish();
    last_refresh_ = glfwGetTime();
}

Size Window::framebuffer_size() const {
    Size size;
    glfwGetFramebufferSize(handle_, &size.width, &size.height);
    return size;
}

double Window::time_seconds() const { return glfwGetTime(); }
bool Window::focused() const { return glfwGetWindowAttrib(handle_, GLFW_FOCUSED) != 0; }
bool Window::key_down(Key key) const { return glfwGetKey(handle_, to_glfw(key)) == GLFW_PRESS; }

bool Window::left_mouse_down() const {
    return glfwGetMouseButton(handle_, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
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
