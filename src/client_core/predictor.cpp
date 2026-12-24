#include "client_core/predictor.hpp"

#include <algorithm>
#include <cmath>

namespace client {
namespace {

constexpr float jump_instead = 1.5f;   // metres: this was no small mistake but a new place
constexpr float blend_rate = 11.0f;    // per second
constexpr std::size_t most_waiting = 2 * sim::ticks_per_second;

}  // namespace

void Predictor::step(const sim::PlayerInput& input) {
    previous_ = body_;
    sim::move_body(body_, {input.buttons, input.yaw, speed_, {}}, sim::levels()[static_cast<std::size_t>(level_)]);
}

void Predictor::apply(const sim::PlayerInput& input) {
    if (!known_) {
        return;
    }
    waiting_.push_back(input);
    if (waiting_.size() > most_waiting) {
        waiting_.pop_front();  // the server has gone quiet
    }
    step(input);
}

void Predictor::correct(const sim::Snapshot& view) {
    const auto self = std::find_if(view.characters.begin(), view.characters.end(),
                                   [&](const sim::CharacterState& c) { return c.id == view.self; });
    if (self == view.characters.end()) {
        clear();
        return;
    }
    while (!waiting_.empty() && waiting_.front().sequence <= view.heard) {
        waiting_.pop_front();
    }
    const math::Vec3 before = body_.position;
    const bool new_place = !known_ || level_ != view.level;
    known_ = true;
    level_ = view.level;
    speed_ = sim::walking_speed(self->down, self->carrying);
    body_ = {self->position, view.velocity, view.on_ground};
    previous_ = body_;
    for (const sim::PlayerInput& input : waiting_) {
        step(input);
    }
    const math::Vec3 error = before - body_.position;
    last_error_ = new_place ? 0.0f : math::length(error);
    offset_ += error;
    if (new_place || math::length(offset_) > jump_instead) {
        offset_ = {};
    }
}

void Predictor::advance(float seconds) { offset_ = offset_ * std::exp(-blend_rate * seconds); }

std::optional<math::Vec3> Predictor::position(float part) const {
    if (!known_) {
        return std::nullopt;
    }
    return math::lerp(previous_.position, body_.position, std::clamp(part, 0.0f, 1.0f)) + offset_;
}

}  // namespace client
