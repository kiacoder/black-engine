#pragma once

#include "mesh.h"

#include <cstdint>

namespace black::mesh {

// Conservative, CPU-only geometric deviation upper bound for two triangle
// meshes. The bound is useful for small offline cluster groups, not per-frame use.
struct GeometricErrorOptions {
    std::uint32_t maximumTrianglesPerMesh = 128;
    std::uint32_t subdivisionDepth = 3; // 0..5; each level splits every triangle into four.
    std::uint64_t maximumPointTriangleTests = 8'000'000;
};

enum class GeometricErrorStatus : std::uint8_t {
    none,
    invalidOptions,
    emptyMesh,
    incompleteTriangleList,
    indexOutOfRange,
    nonFinitePosition,
    degenerateTriangle,
    tooManyTriangles,
    workLimitExceeded,
    numericFailure,
};

struct GeometricErrorResult {
    GeometricErrorStatus status = GeometricErrorStatus::none;
    // Conservative upper bound on the symmetric Hausdorff distance between
    // the two piecewise-linear triangle surfaces, in MeshData position units.
    double upperBoundMeshUnits = 0.0;
    // Maximum distance among the actual subdivision sample points. Diagnostic only.
    double sampledMaximumMeshUnits = 0.0;
    // Maximum leaf-subtriangle diameter used as the Lipschitz covering radius.
    double maximumCoveringDiameterMeshUnits = 0.0;
    std::uint64_t pointTriangleTests = 0;
    explicit operator bool() const noexcept { return status == GeometricErrorStatus::none; }
};

// Uses exact point-to-triangle closest-point queries at the vertices of a
// uniform subdivision. Distance to a closed triangle mesh is 1-Lipschitz;
// adding each source subtriangle's diameter to its maximum sampled distance
// therefore bounds every point in that subtriangle. Both directions are
// evaluated. This is conservative but can be loose; the work is bounded.
GeometricErrorResult EstimateConservativeMeshErrorUpperBound(
    const MeshData& reference,
    const MeshData& approximation,
    const GeometricErrorOptions& options = {});

const char* GeometricErrorStatusMessage(GeometricErrorStatus status) noexcept;

} // namespace black::mesh
