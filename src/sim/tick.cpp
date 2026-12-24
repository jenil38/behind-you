#include "sim/tick.hpp"

#include <stdexcept>

namespace sim {

float tick_duration_seconds(int ticks_per_second) {
    // A bad tick rate is a setup mistake, so fail loudly. Returning 0 would
    // let the game run with time standing still.
    if (ticks_per_second <= 0) {
        throw std::invalid_argument("ticks_per_second must be positive");
    }
    return 1.0f / static_cast<float>(ticks_per_second);
}

}  // namespace sim
