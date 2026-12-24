#pragma once

#include <array>

#include "math/vec3.hpp"

namespace math {

// Column-major, the layout OpenGL expects: element (row, column) is m[column * 4 + row].
struct Mat4 {
    std::array<float, 16> m{};
    float& at(int row, int column) { return m[static_cast<std::size_t>(column * 4 + row)]; }
    float at(int row, int column) const { return m[static_cast<std::size_t>(column * 4 + row)]; }
};

Mat4 identity();
Mat4 operator*(const Mat4& a, const Mat4& b);  // applies b first, then a
Mat4 translation(Vec3 offset);
Mat4 scaling(Vec3 factors);
Mat4 rotation_x(float radians);
Mat4 rotation_y(float radians);
Mat4 rotation_z(float radians);
// Moves the origin to `origin` and the axes to x, y and z.
Mat4 from_axes(Vec3 x, Vec3 y, Vec3 z, Vec3 origin);
// The way back, for matrices that only turn and move.
Mat4 inverse_rigid(const Mat4& m);

// Camera at eye, turned by yaw then pitch: the inverse of the camera's own transform.
Mat4 view_matrix(Vec3 eye, float yaw, float pitch);
// Maps the visible region to OpenGL's clip space, depth -1 (near) to 1 (far).
Mat4 perspective(float vertical_fov, float aspect, float near_plane, float far_plane);
// The same for light that falls in parallel: a box, seen from its front.
Mat4 orthographic(float half_width, float half_height, float near_plane, float far_plane);

// Transforms a point, including the perspective divide.
Vec3 transform_point(const Mat4& m, Vec3 p);
// Turns a direction, ignoring any movement.
Vec3 transform_direction(const Mat4& m, Vec3 d);

}  // namespace math
