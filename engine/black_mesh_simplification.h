#pragma once

#include "mesh.h"

#include <cstdint>

namespace black::mesh {

// First-party CPU QEM simplification prototype. Position+color remain the
// renderer ABI; optional normal/tangent/UV sidecars are interpolated during
// endpoint collapses and per-triangle material IDs follow surviving faces.
// This is not yet a production LOD builder:
// quadric cost and maximum collapsed-edge length are diagnostics, NOT a
// conservative Hausdorff/geometric-error bound suitable for GPU LOD selection.
struct SimplificationOptions {
    std::uint32_t targetTriangleCount = 0;
    // Zero means no explicit QEM-cost cutoff.
    double maximumQuadricCost = 0.0;
    // Protect all vertices on open boundaries and reject non-manifold input.
    bool preserveOpenBoundaries = true;
    // Bound CPU work and temporary allocations for editor/tool use.
    std::uint32_t maximumInputTriangles = 4096;
};

enum class SimplificationError : std::uint8_t {
    none,
    invalidOptions,
    emptyMesh,
    incompleteTriangleList,
    indexOutOfRange,
    nonFiniteVertex,
    invalidAttributeData,
    degenerateTriangle,
    nonManifoldInput,
    numericFailure,
};

struct SimplificationStats {
    std::uint32_t inputTriangles = 0;
    std::uint32_t outputTriangles = 0;
    std::uint32_t collapsedVertices = 0;
    std::uint32_t protectedBoundaryVertices = 0;
    std::uint32_t rejectedFlipCandidates = 0;
    std::uint32_t rejectedMaterialBoundaryCandidates = 0;
    double maximumAcceptedQuadricCost = 0.0;
    double maximumCollapsedEdgeLength = 0.0;
    bool targetReached = false;
};

struct SimplificationResult {
    SimplificationError error = SimplificationError::none;
    std::uint32_t offendingElement = 0;
    SimplificationStats stats{};
    explicit operator bool() const noexcept { return error == SimplificationError::none; }
};

// Deterministic endpoint-collapse QEM baseline. Candidate edges are processed
// by ascending combined quadric cost with stable vertex-index tie breaking.
// Boundary vertices are locked, non-manifold edges are rejected, and a
// collapse is accepted only if it passes the manifold link and face-flip
// checks. Output is unchanged on validation failure; stats retain the input and work completed.
SimplificationResult SimplifyMeshQem(
    const MeshData& source,
    MeshData& output,
    const SimplificationOptions& options,
    std::vector<std::vector<std::uint32_t>>* outputTriangleProvenance = nullptr,
    const std::vector<std::vector<std::uint32_t>>* inputTriangleProvenance = nullptr);

const char* SimplificationErrorMessage(SimplificationError error) noexcept;

} // namespace black::mesh
