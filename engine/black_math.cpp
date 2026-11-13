#include "black_math.h"

#include <cmath>

namespace black::math {
namespace {

Vec3 Subtract(Vec3 a, Vec3 b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 Cross(Vec3 a, Vec3 b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float Dot(Vec3 a, Vec3 b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 Normalize(Vec3 v) noexcept {
    const float length = std::sqrt(Dot(v, v));
    return length > 0.0f ? Vec3{v.x / length, v.y / length, v.z / length} : Vec3{};
}

} // namespace

Mat4 Identity() noexcept {
    Mat4 result{};
    for (int i = 0; i < 4; ++i) result.at(i, i) = 1.0f;
    return result;
}

Mat4 Multiply(const Mat4& left, const Mat4& right) noexcept {
    Mat4 result{};
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            for (int k = 0; k < 4; ++k) result.at(row, column) += left.at(row, k) * right.at(k, column);
        }
    }
    return result;
}

Vec3 TransformPoint(Vec3 point, const Mat4& matrix) noexcept {
    const float x = point.x * matrix.at(0, 0) + point.y * matrix.at(1, 0) + point.z * matrix.at(2, 0) + matrix.at(3, 0);
    const float y = point.x * matrix.at(0, 1) + point.y * matrix.at(1, 1) + point.z * matrix.at(2, 1) + matrix.at(3, 1);
    const float z = point.x * matrix.at(0, 2) + point.y * matrix.at(1, 2) + point.z * matrix.at(2, 2) + matrix.at(3, 2);
    const float w = point.x * matrix.at(0, 3) + point.y * matrix.at(1, 3) + point.z * matrix.at(2, 3) + matrix.at(3, 3);
    if (w == 0.0f || w == 1.0f) return {x, y, z};
    return {x / w, y / w, z / w};
}

Mat4 LookAtRH(Vec3 eye, Vec3 target, Vec3 up) noexcept {
    const Vec3 forward = Normalize(Subtract(eye, target));
    const Vec3 right = Normalize(Cross(up, forward));
    const Vec3 correctedUp = Cross(forward, right);
    Mat4 result = Identity();
    result.at(0, 0) = right.x; result.at(0, 1) = correctedUp.x; result.at(0, 2) = forward.x;
    result.at(1, 0) = right.y; result.at(1, 1) = correctedUp.y; result.at(1, 2) = forward.y;
    result.at(2, 0) = right.z; result.at(2, 1) = correctedUp.z; result.at(2, 2) = forward.z;
    result.at(3, 0) = -Dot(right, eye);
    result.at(3, 1) = -Dot(correctedUp, eye);
    result.at(3, 2) = -Dot(forward, eye);
    return result;
}

Mat4 PerspectiveFovRH(float verticalFovRadians, float aspect, float nearPlane, float farPlane) noexcept {
    Mat4 result{};
    if (!(verticalFovRadians > 0.0f && verticalFovRadians < 3.14159265358979323846f) ||
        !(aspect > 0.0f) || !(nearPlane > 0.0f) || !(farPlane > nearPlane)) return result;
    const float yScale = 1.0f / std::tan(verticalFovRadians * 0.5f);
    const float xScale = yScale / aspect;
    result.at(0, 0) = xScale;
    result.at(1, 1) = yScale;
    result.at(2, 2) = farPlane / (nearPlane - farPlane);
    result.at(2, 3) = -1.0f;
    result.at(3, 2) = (nearPlane * farPlane) / (nearPlane - farPlane);
    return result;
}

} // namespace black::math
