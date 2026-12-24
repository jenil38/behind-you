#pragma once

#include <deque>
#include <optional>

#include "sim/world.hpp"

namespace client {

// Smooths motion by drawing the world slightly in the past. Snapshots do not
// arrive evenly; staying a few ticks behind means there are nearly always two
// to blend between, so a late one goes unnoticed.
class SnapshotBuffer {
public:
    static constexpr double delay_ticks = 3.0;

    void push(sim::Snapshot snapshot);
    void advance(double seconds);
    // The world at the current display time. Empty before the first snapshot.
    std::optional<sim::Snapshot> sample() const;
    void clear();

private:
    std::deque<sim::Snapshot> snapshots_;
    double display_tick_ = 0.0;
};

}  // namespace client
