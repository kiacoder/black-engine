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
// their boundary vertices. This is a geometric stitch for collinear shared
// boundaries; it refuses attribute conflicts and does not invent a morph.
LodTransitionResult StitchLodBoundaries(
    const MeshData& meshA,
    const MeshData& meshB,
    MeshData& stitchedA,
    MeshData& stitchedB,
    const LodTransitionOptions& options = {});

const char* LodTransitionErrorMessage(LodTransitionError error) noexcept;

} // namespace black::mesh
