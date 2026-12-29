#pragma once

#include <array>
#include <cstdio>
#include <cstdlib>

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

    // Checked matrix coordinates: row and column must each be in [0, 3].
    // Invalid access is a programming error and fails fast in every build,
    // including NDEBUG and exception-disabled browser targets. Never flatten
    // invalid coordinates: (0, 4), for example, must not alias (1, 0).
    float& at(int row, int column) noexcept { return values[CheckedIndex(row, column)]; }
    float at(int row, int column) const noexcept { return values[CheckedIndex(row, column)]; }

private:
    static unsigned CheckedIndex(int row, int column) noexcept {
        const auto r = static_cast<unsigned>(row);
        const auto c = static_cast<unsigned>(column);
        if (r >= 4u || c >= 4u) {
            std::fprintf(stderr, "BlackMath Mat4::at: index out of bounds (row=%d, column=%d)\n", row, column);
            std::fflush(stderr);
            std::abort();
        }
        // Both components are bounded, so the unsigned arithmetic cannot overflow.
        return r * 4u + c;
    }
};

Mat4 Identity() noexcept;
Mat4 Multiply(const Mat4& left, const Mat4& right) noexcept;
// Checked projective transform. Invalid/nonfinite or near-zero homogeneous
// w (|w| <= kMinHomogeneousW) is rejected without changing output. Negative
// finite w is accepted: clip visibility is a separate caller policy.
inline constexpr float kMinHomogeneousW = 1.0e-6f;
bool TryTransformPoint(Vec3 point, const Mat4& matrix, Vec3& output) noexcept;
// Compatibility API returns a nonfinite sentinel (three quiet NaNs) on failure.
Vec3 TransformPoint(Vec3 point, const Mat4& matrix) noexcept;

// A valid direction and eye yield a right-handed orthonormal view; zero or
// near-parallel up uses the least-aligned cardinal axis deterministically.
// Invalid/coincident directions or nonfinite inputs leave output unchanged.
bool TryLookAtRH(Vec3 eye, Vec3 target, Vec3 up, Mat4& output) noexcept;
bool TryLookToRH(Vec3 eye, Vec3 direction, Vec3 up, Mat4& output) noexcept;
// Compatibility wrappers return identity for an invalid camera request.
Mat4 LookAtRH(Vec3 eye, Vec3 target, Vec3 up) noexcept;
Mat4 LookToRH(Vec3 eye, Vec3 direction, Vec3 up) noexcept;
// Checked forward-Z projection. Invalid inputs or nonrepresentable coefficients
// leave output unchanged. The compatibility wrapper returns a zero matrix on failure.
bool TryPerspectiveFovRH(float verticalFovRadians, float aspect, float nearPlane,
                         float farPlane, Mat4& output) noexcept;
Mat4 PerspectiveFovRH(float verticalFovRadians, float aspect, float nearPlane, float farPlane) noexcept;

} // namespace black::math
