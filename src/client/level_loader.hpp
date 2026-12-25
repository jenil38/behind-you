#pragma once

#include <future>

#include "render/world_renderer.hpp"

namespace client {

// Gets levels ready to be seen: shapes them on another thread, then lets the
// graphics card work out the light, a little in every frame.
class LevelLoader {
public:
    // Until there is one, levels are only shaped. A new one has nothing to show yet.
    void use(render::WorldRenderer* renderer);

    // Begins with this level unless it is there or on its way already.
    void prepare(int level);
    // Shows it as soon as it is ready. True once it is on the screen.
    bool show(int level);
    // Call every frame; takes about this long while there is something to do.
    void work(double seconds);

    int shown() const { return shown_; }
    int coming() const { return coming_; }  // -1 if nothing is on its way
    float progress() const;

private:
    render::WorldRenderer* renderer_ = nullptr;
    std::future<render::LevelLook> shaping_;
    int shown_ = -1;
    int coming_ = -1;
    bool uploaded_ = false;
    bool ready_ = false;
};

}  // namespace client
