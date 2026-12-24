#include "level_loader.hpp"

#include <chrono>

#include "client/level_look.hpp"

namespace client {

void LevelLoader::use(render::WorldRenderer* renderer) {
    renderer_ = renderer;
    shown_ = -1;
    if (uploaded_) {
        coming_ = -1;  // that was to the old one
        uploaded_ = false;
        ready_ = false;
    }
}

void LevelLoader::prepare(int level) {
    if (level == coming_ || (level == shown_ && coming_ < 0)) {
        return;
    }
    if (level == shown_) {  // still there, so whatever was on its way is not needed
        coming_ = -1;
        uploaded_ = ready_ = false;
        return;
    }
    if (shaping_.valid()) {
        shaping_.wait();  // one at a time
    }
    coming_ = level;
    uploaded_ = false;
    ready_ = false;
    shaping_ = std::async(std::launch::async, [level] { return make_look(level); });
}

void LevelLoader::work(double seconds) {
    if (coming_ < 0 || ready_ || !renderer_) {
        return;
    }
    if (!uploaded_) {
        if (shaping_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            renderer_->load(shaping_.get());
            uploaded_ = true;
        }
        return;
    }
    ready_ = renderer_->prepare(seconds);
}

bool LevelLoader::show(int level) {
    if (level == coming_ && ready_) {
        renderer_->show();
        shown_ = level;
        coming_ = -1;
        ready_ = false;
        uploaded_ = false;
    }
    return shown_ == level;
}

float LevelLoader::progress() const {
    return coming_ < 0 ? 1.0f : !uploaded_ ? 0.05f : ready_ ? 1.0f : 0.15f + 0.85f * renderer_->progress();
}

}  // namespace client
