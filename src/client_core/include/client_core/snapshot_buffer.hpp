#pragma once

#include <deque>
#include <optional>
#include <vector>

#include "sim/world.hpp"

namespace client {

// Smooths motion by drawing the world slightly in the past. Snapshots do not
// arrive evenly; staying a few ticks behind means there are nearly always two
// to blend between, so a late one goes unnoticed.
class SnapshotBuffer {
public:
    static constexpr double delay_ticks = 3.0;

    void push(sim::Snapshot snapshot);
    // With a `pace` below 1 the display falls behind the server, to look closer at a
    // moment. Back at 1 it returns to the present at once.
    void advance(double seconds, double pace = 1.0);
    // The world at the current display time. Empty before the first snapshot. Its
    // events are left out: they belong to moments, not to a blend of two.
    std::optional<sim::Snapshot> sample() const;
    // Everything that has happened since the last call, up to the display time.
    std::vector<sim::Event> take_events();
    void clear();

private:
    std::deque<sim::Snapshot> snapshots_;
    std::vector<sim::Event> events_;
    double display_tick_ = 0.0;
};

}  // namespace client
