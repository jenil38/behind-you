#pragma once

#include <deque>
#include <optional>

#include "sim/movement.hpp"
#include "sim/world.hpp"

namespace client {

// Lets the player's own body answer the keys at once. It moves by the same rules as
// on the server, ahead of the server's word. That word stays final: every snapshot
// says where the body really was and which inputs it had heard by then, and only the
// inputs after those are run again from there.
class Predictor {
public:
    void apply(const sim::PlayerInput& input);
    void correct(const sim::Snapshot& view);
    // Lets a correction blend in instead of jumping.
    void advance(float seconds);

    // `part` says how much of the current tick has passed. Empty until the server has
    // said where the body is.
    std::optional<math::Vec3> position(float part) const;
    // Of the last correction, for tests.
    float last_error() const { return last_error_; }
    std::size_t unheard() const { return waiting_.size(); }
    void clear() { *this = {}; }

private:
    void step(const sim::PlayerInput& input);

    std::deque<sim::PlayerInput> waiting_;
    sim::Body body_;
    sim::Body previous_;
    math::Vec3 offset_;  // between what is shown and what is true
    float speed_ = 0.0f;
    float last_error_ = 0.0f;
    int level_ = 0;
    bool known_ = false;
};

}  // namespace client
