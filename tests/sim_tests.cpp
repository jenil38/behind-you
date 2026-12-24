#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include <stdexcept>

#include "sim/tick.hpp"

TEST_CASE("tick duration is the inverse of the rate") {
    CHECK(sim::tick_duration_seconds(50) == doctest::Approx(0.02f));
}

TEST_CASE("a tick rate that is not positive is rejected") {
    CHECK_THROWS_AS(sim::tick_duration_seconds(0), std::invalid_argument);
    CHECK_THROWS_AS(sim::tick_duration_seconds(-5), std::invalid_argument);
}
