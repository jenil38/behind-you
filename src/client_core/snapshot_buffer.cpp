#include "client_core/snapshot_buffer.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace client {
namespace {

// Nobody gets this far in a tick: it was a new level, so do not slide.
constexpr float teleport_distance = 3.0f;
constexpr double snap_error_ticks = 15.0;
constexpr double correction_per_second = 2.0;

template <typename State>
const State* find_id(const std::vector<State>& states, decltype(State::id) id) {
    const auto found =
        std::find_if(states.begin(), states.end(), [&](const State& s) { return s.id == id; });
    return found == states.end() ? nullptr : &*found;
}

}  // namespace

void SnapshotBuffer::push(sim::Snapshot snapshot) {
    if (snapshots_.empty()) {
        display_tick_ = snapshot.tick - delay_ticks;
        events_ = snapshot.events;
    } else if (snapshot.tick <= snapshots_.back().tick) {
        return;
    }
    snapshots_.push_back(std::move(snapshot));
}

void SnapshotBuffer::advance(double seconds, double pace) {
    if (snapshots_.empty()) {
        return;
    }
    display_tick_ += seconds * pace * sim::ticks_per_second;
    // Our clock and the server's drift apart, so steer gently towards the target
    // delay. Jumping there would be visible.
    const double newest = snapshots_.back().tick;
    const double error = newest - delay_ticks - display_tick_;
    if (pace == 1.0) {
        display_tick_ += std::abs(error) > snap_error_ticks
                             ? error
                             : error * std::min(1.0, seconds * correction_per_second);
    }
    display_tick_ = std::min(display_tick_, newest);

    while (snapshots_.size() >= 2 && snapshots_[1].tick <= display_tick_) {
        snapshots_.pop_front();
        const std::vector<sim::Event>& reached = snapshots_.front().events;
        events_.insert(events_.end(), reached.begin(), reached.end());
    }
}

std::optional<sim::Snapshot> SnapshotBuffer::sample() const {
    if (snapshots_.empty()) {
        return std::nullopt;
    }
    sim::Snapshot out = snapshots_.front();
    out.events.clear();
    if (snapshots_.size() < 2 || display_tick_ <= out.tick) {
        return out;
    }
    const sim::Snapshot& to = snapshots_[1];
    const auto t = static_cast<float>((display_tick_ - out.tick) / (to.tick - out.tick));

    // Blends whatever is in both snapshots.
    const auto blend = [t](auto& states, const auto& later) {
        for (auto& state : states) {
            const auto* next = find_id(later, state.id);
            if (!next || math::length(next->position - state.position) > teleport_distance) {
                continue;
            }
            state.position = math::lerp(state.position, next->position, t);
            if constexpr (requires { state.yaw; }) {
                state.yaw = math::lerp_angle(state.yaw, next->yaw, t);
            }
            if constexpr (requires { state.pitch; }) {
                state.pitch = math::lerp_angle(state.pitch, next->pitch, t);
            }
        }
    };
    blend(out.characters, to.characters);
    blend(out.monsters, to.monsters);
    blend(out.projectiles, to.projectiles);
    return out;
}

std::vector<sim::Event> SnapshotBuffer::take_events() { return std::exchange(events_, {}); }

void SnapshotBuffer::clear() {
    snapshots_.clear();
    events_.clear();
}

}  // namespace client
