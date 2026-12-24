#include <iostream>

#include "sim/tick.hpp"

int main() {
    constexpr int ticks_per_second = 30;
    std::cout << "Arena client: one tick lasts "
              << sim::tick_duration_seconds(ticks_per_second) << " s\n";
}
