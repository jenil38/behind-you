#include "client_core/snapshot_buffer.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace client {
namespace {

// Nobody runs this far in a few ticks: it was a respawn, so do not slide.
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
    } else if (snapshot.tick <= snapshots_.back().tick) {
        return;
    }
    snapshots_.push_back(std::move(snapshot));
}

void SnapshotBuffer::advance(double seconds) {
    if (snapshots_.empty()) {
        return;
    }
    display_tick_ += seconds * sim::ticks_per_second;
    // Our clock and the server's drift apart, so steer gently towards the target
    // delay. Jumping there would be visible.
    const double newest = snapshots_.back().tick;
    const double error = newest - delay_ticks - display_tick_;
    display_tick_ += std::abs(error) > snap_error_ticks
                         ? error
                         : error * std::min(1.0, seconds * correction_per_second);
    display_tick_ = std::min(display_tick_, newest);

    while (snapshots_.size() >= 2 && snapshots_[1].tick <= display_tick_) {
        snapshots_.pop_front();
    }
}

std::optional<sim::Snapshot> SnapshotBuffer::sample() const {
    if (snapshots_.empty()) {
        return std::nullopt;
    }
    const sim::Snapshot& from = snapshots_.front();
    if (snapshots_.size() < 2 || display_tick_ <= from.tick) {
        return from;
    }
    const sim::Snapshot& to = snapshots_[1];
    const auto t = static_cast<float>((display_tick_ - from.tick) / (to.tick - from.tick));

    sim::Snapshot out = from;
    for (sim::PlayerState& player : out.players) {
        const auto* next = find_id(to.players, player.id);
        if (!next || player.health == 0 || next->health == 0 ||
            math::length(next->position - player.position) > teleport_distance) {
            continue;
        }
        player.position = math::lerp(player.position, next->position, t);
        player.yaw = math::lerp_angle(player.yaw, next->yaw, t);
        player.pitch = player.pitch + (next->pitch - player.pitch) * t;
    }
    for (sim::ProjectileState& projectile : out.projectiles) {
        if (const auto* next = find_id(to.projectiles, projectile.id)) {
            projectile.position = math::lerp(projectile.position, next->position, t);
        }
    }
    return out;
}

void SnapshotBuffer::clear() { snapshots_.clear(); }

}  // namespace client
