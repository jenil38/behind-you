#include "math/mat4.hpp"

namespace math {

Mat4 identity() { return scaling({1.0f, 1.0f, 1.0f}); }

Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 out;
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a.at(row, k) * b.at(k, column);
            }
            out.at(row, column) = sum;
        }
    }
    return out;
}

Mat4 translation(Vec3 offset) {
    Mat4 out = identity();
    out.at(0, 3) = offset.x;
    out.at(1, 3) = offset.y;
    out.at(2, 3) = offset.z;
    return out;
}

Mat4 scaling(Vec3 factors) {
    Mat4 out;
    out.at(0, 0) = factors.x;
    out.at(1, 1) = factors.y;
    out.at(2, 2) = factors.z;
    out.at(3, 3) = 1.0f;
    return out;
}

Mat4 rotation_x(float radians) {
    Mat4 out = identity();
    out.at(1, 1) = std::cos(radians);
    out.at(1, 2) = -std::sin(radians);
    out.at(2, 1) = std::sin(radians);
    out.at(2, 2) = std::cos(radians);
    return out;
}

Mat4 rotation_y(float radians) {
    Mat4 out = identity();
    out.at(0, 0) = std::cos(radians);
    out.at(0, 2) = std::sin(radians);
    out.at(2, 0) = -std::sin(radians);
    out.at(2, 2) = std::cos(radians);
    return out;
}

Mat4 rotation_z(float radians) {
    Mat4 out = identity();
    out.at(0, 0) = std::cos(radians);
    out.at(0, 1) = -std::sin(radians);
    out.at(1, 0) = std::sin(radians);
    out.at(1, 1) = std::cos(radians);
    return out;
}

Mat4 from_axes(Vec3 x, Vec3 y, Vec3 z, Vec3 origin) {
    Mat4 out = translation(origin);
    for (int row = 0; row < 3; ++row) {
        out.at(row, 0) = x[row];
        out.at(row, 1) = y[row];
        out.at(row, 2) = z[row];
    }
    return out;
}

Mat4 inverse_rigid(const Mat4& m) {
    Mat4 turn = identity();
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            turn.at(row, column) = m.at(column, row);
        }
    }
    return turn * translation(Vec3{m.at(0, 3), m.at(1, 3), m.at(2, 3)} * -1.0f);
}

Mat4 view_matrix(Vec3 eye, float yaw, float pitch) {
    return rotation_x(-pitch) * rotation_y(-yaw) * translation(eye * -1.0f);
}

Mat4 perspective(float vertical_fov, float aspect, float near_plane, float far_plane) {
    const float focal = 1.0f / std::tan(vertical_fov * 0.5f);
    Mat4 out;
    out.at(0, 0) = focal / aspect;
    out.at(1, 1) = focal;
    out.at(2, 2) = (far_plane + near_plane) / (near_plane - far_plane);
    out.at(2, 3) = 2.0f * far_plane * near_plane / (near_plane - far_plane);
    out.at(3, 2) = -1.0f;  // w becomes the distance in front of the camera
    return out;
}

Mat4 orthographic(float half_width, float half_height, float near_plane, float far_plane) {
    Mat4 out;
    out.at(0, 0) = 1.0f / half_width;
    out.at(1, 1) = 1.0f / half_height;
    out.at(2, 2) = 2.0f / (near_plane - far_plane);
    out.at(2, 3) = (far_plane + near_plane) / (near_plane - far_plane);
    out.at(3, 3) = 1.0f;
    return out;
}

Vec3 transform_direction(const Mat4& m, Vec3 d) {
    Vec3 out;
    for (int row = 0; row < 3; ++row) {
        out[row] = m.at(row, 0) * d.x + m.at(row, 1) * d.y + m.at(row, 2) * d.z;
    }
    return out;
}

Vec3 transform_point(const Mat4& m, Vec3 p) {
    float out[4];
    for (int row = 0; row < 4; ++row) {
        out[row] = m.at(row, 0) * p.x + m.at(row, 1) * p.y + m.at(row, 2) * p.z + m.at(row, 3);
    }
    return {out[0] / out[3], out[1] / out[3], out[2] / out[3]};
}

}  // namespace math
