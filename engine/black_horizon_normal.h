#pragma once
// BH-001C.2: normal-space contract for the engine's row-vector Mat4.
// Correct for rotation, nonuniform scales and reflection; translation ignored.
#include "black_horizon.h"
#include "black_math.h"

namespace black::horizon {

// Returns false and leaves outWorldNormal unchanged when world has non-finite
// entries, a singular/near-singular linear part, or invalid input normals.
// Output is a unit vector using worldNormal = normalize(localNormal * inverse(A)^T)
// where A is the upper-left 3x3 in the row-vector world transform.
bool TransformNormal(const Float3& localNormal, const math::Mat4& world,
                     Float3& outWorldNormal) noexcept;

// Opt-in GPU vertex constant: three float4 rows of inverse-transpose(A).
// Each row stores xyz and a reserved zero w. 48 bytes, std430/std140 safe.
struct alignas(16) GpuNormalMatrixV1 {
    float rows[3][4]{};
};
static_assert(sizeof(GpuNormalMatrixV1) == 48);
static_assert(alignof(GpuNormalMatrixV1) == 16);
bool PackNormalMatrixV1(const math::Mat4& world,
                        GpuNormalMatrixV1& output) noexcept;

} // namespace black::horizon
