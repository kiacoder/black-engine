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

// H1.0D.2: normal-map vertex transform block. The first three float4 rows
// preserve the accepted inverse-transpose normal matrix ABI; the final three
// carry the forward world linear transform for tangent directions. The w
// component of tangentRows[0] stores sign(det(world3x3)) so reflected
// instances flip tangent handedness.
struct alignas(16) GpuTangentFrameV1 {
    float normalRows[3][4]{};
    float tangentRows[3][4]{};
};
static_assert(sizeof(GpuTangentFrameV1) == 96);
static_assert(alignof(GpuTangentFrameV1) == 16);

bool PackTangentFrameV1(const math::Mat4& world,
                        GpuTangentFrameV1& output) noexcept;

// CPU oracle for glTF tangent-space normal mapping. sampledNormalRgb is the
// LINEAR texture sample in [0,1]. glTF normalScale multiplies X/Y only before
// tangent-space normalization. Tangent w and a reflected world determinant
// jointly determine bitangent handedness. Failure leaves output untouched.
bool PerturbNormalTangentSpaceV1(
    const Float3& localNormal,
    const std::array<float,4>& localTangent,
    const math::Mat4& world,
    const Float3& sampledNormalRgb,
    float normalScale,
    Float3& output) noexcept;

} // namespace black::horizon
