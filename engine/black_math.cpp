#include "black_math.h"

#include <cmath>
#include <limits>

namespace black::math {
namespace {

Vec3 Cross(Vec3 a, Vec3 b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float Dot(Vec3 a, Vec3 b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
bool Finite(Vec3 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
bool NormalizeChecked(Vec3 v, Vec3& out) noexcept {
    if (!Finite(v)) return false;
    const float length = std::sqrt(Dot(v, v));
    if (std::isfinite(length) && length > 0.0f) {
        const Vec3 normalized{v.x / length, v.y / length, v.z / length};
        if (Finite(normalized) && std::abs(Dot(normalized, normalized) - 1.0f) < 1.0e-4f) {
            out = normalized;
            return true;
        }
    }
    // Robust fallback for finite vectors whose squared magnitude overflows
    // or underflows in float. Normalize in double before narrowing.
    const double robust = std::hypot(double(v.x), double(v.y), double(v.z));
    if (!std::isfinite(robust) || robust <= 0.0) return false;
    out = {float(v.x / robust), float(v.y / robust), float(v.z / robust)};
    return Finite(out);
}
bool NormalizeDifference(Vec3 a, Vec3 b, Vec3& out) noexcept {
    const Vec3 delta{a.x - b.x, a.y - b.y, a.z - b.z};
    if (NormalizeChecked(delta, out)) return true;
    const double x = double(a.x) - b.x, y = double(a.y) - b.y, z = double(a.z) - b.z;
    const double length = std::hypot(x, y, z);
    if (!std::isfinite(length) || length <= 0.0) return false;
    out = {float(x / length), float(y / length), float(z / length)};
    return Finite(out);
}
bool BuildView(Vec3 eye, Vec3 forward, Vec3 up, Mat4& output) noexcept {
    if (!Finite(eye) || !Finite(forward) || !Finite(up)) return false;
    Vec3 unitUp{}, right{};
    const bool usableUp = NormalizeChecked(up, unitUp);
    constexpr float minCrossSquared = 1.0e-12f;
    Vec3 cross = usableUp ? Cross(unitUp, forward) : Vec3{};
    if (!usableUp || Dot(cross, cross) <= minCrossSquared) {
        const float ax = std::abs(forward.x), ay = std::abs(forward.y), az = std::abs(forward.z);
        const Vec3 fallback = ax <= ay && ax <= az ? Vec3{1,0,0} :
                              ay <= az ? Vec3{0,1,0} : Vec3{0,0,1};
        cross = Cross(fallback, forward);
    }
    if (!NormalizeChecked(cross, right)) return false;
    const Vec3 correctedUp = Cross(forward, right);
    if (!Finite(correctedUp)) return false;
    Mat4 result = Identity();
    result.at(0, 0) = right.x; result.at(0, 1) = correctedUp.x; result.at(0, 2) = forward.x;
    result.at(1, 0) = right.y; result.at(1, 1) = correctedUp.y; result.at(1, 2) = forward.y;
    result.at(2, 0) = right.z; result.at(2, 1) = correctedUp.z; result.at(2, 2) = forward.z;
    result.at(3, 0) = -Dot(right, eye);
    result.at(3, 1) = -Dot(correctedUp, eye);
    result.at(3, 2) = -Dot(forward, eye);
    if (!Finite({result.at(3,0), result.at(3,1), result.at(3,2)})) return false;
    output = result;
    return true;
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

bool TryTransformPoint(Vec3 point, const Mat4& matrix, Vec3& output) noexcept {
    const float x = point.x * matrix.at(0, 0) + point.y * matrix.at(1, 0) + point.z * matrix.at(2, 0) + matrix.at(3, 0);
    const float y = point.x * matrix.at(0, 1) + point.y * matrix.at(1, 1) + point.z * matrix.at(2, 1) + matrix.at(3, 1);
    const float z = point.x * matrix.at(0, 2) + point.y * matrix.at(1, 2) + point.z * matrix.at(2, 2) + matrix.at(3, 2);
    const float w = point.x * matrix.at(0, 3) + point.y * matrix.at(1, 3) + point.z * matrix.at(2, 3) + matrix.at(3, 3);
    if (!Finite({x,y,z}) || !std::isfinite(w) || std::abs(w) <= kMinHomogeneousW) return false;
    const Vec3 candidate = w == 1.0f ? Vec3{x,y,z} : Vec3{x/w,y/w,z/w};
    if (!Finite(candidate)) return false;
    output = candidate;
    return true;
}

Vec3 TransformPoint(Vec3 point, const Mat4& matrix) noexcept {
    Vec3 result{};
    if (TryTransformPoint(point, matrix, result)) return result;
    const float invalid = std::numeric_limits<float>::quiet_NaN();
    return {invalid,invalid,invalid};
}

bool TryLookAtRH(Vec3 eye, Vec3 target, Vec3 up, Mat4& output) noexcept {
    if (!Finite(eye) || !Finite(target) || !Finite(up)) return false;
    Vec3 forward{};
    return NormalizeDifference(eye, target, forward) && BuildView(eye, forward, up, output);
}

bool TryLookToRH(Vec3 eye, Vec3 direction, Vec3 up, Mat4& output) noexcept {
    Vec3 forward{};
    return NormalizeChecked({-direction.x,-direction.y,-direction.z}, forward) &&
           BuildView(eye, forward, up, output);
}

Mat4 LookAtRH(Vec3 eye, Vec3 target, Vec3 up) noexcept {
    Mat4 result = Identity();
    (void)TryLookAtRH(eye,target,up,result);
    return result;
}

Mat4 LookToRH(Vec3 eye, Vec3 direction, Vec3 up) noexcept {
    Mat4 result = Identity();
    (void)TryLookToRH(eye,direction,up,result);
    return result;
}

bool TryPerspectiveFovRH(float verticalFovRadians, float aspect, float nearPlane,
                         float farPlane, Mat4& output) noexcept {
    if (!std::isfinite(verticalFovRadians) || !std::isfinite(aspect) ||
        !std::isfinite(nearPlane) || !std::isfinite(farPlane) ||
        !(verticalFovRadians > 0.0f && verticalFovRadians < 3.14159265358979323846f) ||
        !(aspect > 0.0f) || !(nearPlane > 0.0f) || !(farPlane > nearPlane)) return false;
    Mat4 result{};
    const float yScale = 1.0f / std::tan(verticalFovRadians * 0.5f);
    const float xScale = yScale / aspect;
    result.at(0, 0) = xScale;
    result.at(1, 1) = yScale;
    result.at(2, 2) = farPlane / (nearPlane - farPlane);
    result.at(2, 3) = -1.0f;
    result.at(3, 2) = (nearPlane * farPlane) / (nearPlane - farPlane);
    // Keep normal-range arithmetic identical; recover representable depth
    // coefficients when the intermediate product overflows or underflows.
    if (!std::isfinite(result.at(3, 2)) || result.at(3, 2) == 0.0f) {
        const double depth = (double(nearPlane) * farPlane) / (double(nearPlane) - farPlane);
        if (!std::isfinite(depth) || std::abs(depth) > (std::numeric_limits<float>::max)()) return false;
        result.at(3, 2) = static_cast<float>(depth);
    }
    if (!std::isfinite(xScale) || !std::isfinite(yScale) ||
        !std::isfinite(result.at(2, 2)) ||
        !(xScale > 0.0f) || !(yScale > 0.0f) ||
        !(result.at(2, 2) < 0.0f) || !(result.at(3, 2) < 0.0f)) return false;
    output = result;
    return true;
}

Mat4 PerspectiveFovRH(float verticalFovRadians, float aspect, float nearPlane, float farPlane) noexcept {
    Mat4 result{};
    (void)TryPerspectiveFovRH(verticalFovRadians, aspect, nearPlane, farPlane, result);
    return result;
}

} // namespace black::math
