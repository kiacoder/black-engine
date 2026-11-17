#pragma once

#include "mesh.h"

#include <cstdint>

namespace black::mesh {

enum class LodTransitionError : std::uint8_t {
    none,
    invalidOptions,
    invalidMesh,
    incompatibleBoundaryAttributes,
    noSharedBoundary,
    crackRemains,
};

struct LodTransitionOptions {
    double positionTolerance = 1.0e-5;
    double colorTolerance = 1.0e-5;
    double normalTolerance = 1.0e-4;
    double tangentTolerance = 1.0e-4;
    double texcoordTolerance = 1.0e-5;
    double skinWeightTolerance = 1.0e-4;
    // A fine boundary polyline may replace one coarse boundary chord when it
    // connects the same endpoints and its arc length stays within this factor
    // of the chord. This bounds the geometric seam morph and rejects long
    // detours around an unrelated mesh boundary.
    double maxBoundaryPathStretch = 1.25;
};

struct LodTransitionResult {
    LodTransitionError error = LodTransitionError::none;
    std::uint32_t insertedVerticesA = 0;
    std::uint32_t insertedVerticesB = 0;
    std::uint32_t sharedBoundaryEdges = 0;
    std::uint32_t tJunctionsBefore = 0;
    std::uint32_t tJunctionsAfter = 0;
    explicit operator bool() const noexcept { return error == LodTransitionError::none; }
};

// Symmetrically splits boundary triangles so both meshes use the union of
// their boundary vertices. Straight seams use exact edge subdivision. A
// bounded fine-boundary polyline may also replace a coarse chord, providing a
// constrained curved/non-planar seam morph. Attribute conflicts and unrelated
// boundary detours are rejected transactionally.
LodTransitionResult StitchLodBoundaries(
    const MeshData& meshA,
    const MeshData& meshB,
    MeshData& stitchedA,
    MeshData& stitchedB,
    const LodTransitionOptions& options = {});

const char* LodTransitionErrorMessage(LodTransitionError error) noexcept;

} // namespace black::mesh
