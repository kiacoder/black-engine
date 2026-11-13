#pragma once

#include <array>

namespace black::math {

struct Vec3 {
    float x;
    float y;
    float z;
};

// Matrix convention: row-major storage, row-vector multiplication (v * M).
// View space is right-handed; perspective depth maps to the Direct3D [0, 1] range.
struct Mat4 {
    std::array<float, 16> values{};

    float& at(int row, int column) noexcept { return values[static_cast<unsigned>(row * 4 + column)]; }
    float at(int row, int column) const noexcept { return values[static_cast<unsigned>(row * 4 + column)]; }
};

Mat4 Identity() noexcept;
Mat4 Multiply(const Mat4& left, const Mat4& right) noexcept;
Vec3 TransformPoint(Vec3 point, const Mat4& matrix) noexcept;
Mat4 LookAtRH(Vec3 eye, Vec3 target, Vec3 up) noexcept;
Mat4 PerspectiveFovRH(float verticalFovRadians, float aspect, float nearPlane, float farPlane) noexcept;

} // namespace black::math
