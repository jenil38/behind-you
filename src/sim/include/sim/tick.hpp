#pragma once

namespace sim {

// Length of one simulation step in seconds.
// Throws std::invalid_argument if ticks_per_second is not positive.
float tick_duration_seconds(int ticks_per_second);

}  // namespace sim
