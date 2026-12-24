#include <doctest.h>

#include "math/mat4.hpp"

using math::Vec3;

namespace {
void check_near(Vec3 actual, Vec3 expected) {
    for (int axis = 0; axis < 3; ++axis) {
        CAPTURE(axis);
        CHECK(actual[axis] == doctest::Approx(expected[axis]).epsilon(0.0001).scale(1.0));
    }
}
}  // namespace

TEST_CASE("matrices apply right to left") {
    const auto m = math::translation({10, 0, 0}) * math::scaling({2, 2, 2});
    check_near(math::transform_point(m, {1, 1, 1}), {12, 2, 2});
}

TEST_CASE("rotation matrices agree with the look direction") {
    const float yaw = 0.7f;
    const float pitch = -0.4f;
    const auto m = math::rotation_y(yaw) * math::rotation_x(pitch);
    check_near(math::transform_point(m, {0, 0, -1}), math::look_direction(yaw, pitch));
    check_near(math::transform_point(m, {1, 0, 0}), math::right_direction(yaw));
}

TEST_CASE("the view matrix puts what the camera looks at straight ahead") {
    const Vec3 eye{3, 2, -5};
    const auto view = math::view_matrix(eye, 1.2f, 0.3f);
    check_near(math::transform_point(view, eye + math::look_direction(1.2f, 0.3f) * 4.0f),
               {0, 0, -4});
}

TEST_CASE("perspective maps the near and far planes to -1 and 1 and shrinks with distance") {
    const auto p = math::perspective(math::pi / 2, 2.0f, 0.1f, 100.0f);
    CHECK(math::transform_point(p, {0, 0, -0.1f}).z == doctest::Approx(-1.0f));
    CHECK(math::transform_point(p, {0, 0, -100.0f}).z == doctest::Approx(1.0f));
    CHECK(math::transform_point(p, {0, 1, -2}).y == doctest::Approx(0.5f));
    CHECK(math::transform_point(p, {0, 1, -4}).y == doctest::Approx(0.25f));
    CHECK(math::transform_point(p, {1, 0, -2}).x == doctest::Approx(0.25f));
}

TEST_CASE("angles interpolate the short way round") {
    const float degrees = math::pi / 180.0f;
    CHECK(std::abs(math::lerp_angle(179 * degrees, -179 * degrees, 0.5f)) ==
          doctest::Approx(math::pi).epsilon(0.001));
    check_near(math::normalize({}), {});
}
