#pragma once

#include "black_mesh_parent_representation.h"

#include <cstdint>
#include <vector>

namespace black::mesh {

struct SpatialParentGroup {
    std::uint32_t groupId = 0;
    ParentRepresentation representation;
    std::uint32_t boundaryEdgeCount = 0;
};

struct SpatialLodOptions {
    ParentRepresentationOptions parent{};
    std::uint32_t maximumTrianglesPerGroup = 128;
    double targetTriangleRatio = 0.5;
};

enum class SpatialLodError : std::uint8_t {
    none,
    invalidOptions,
    invalidSource,
    invalidClusterData,
    incompleteClusterCoverage,
    nonManifoldSource,
    clusterExceedsGroupBudget,
    disconnectedCluster,
    parentBuildFailed,
    boundaryCompatibilityFailed,
};

struct SpatialLodResult {
    SpatialLodError error = SpatialLodError::none;
    std::uint32_t offendingElement = 0;
    std::uint32_t groupsBuilt = 0;
    std::uint32_t seamEdgesValidated = 0;
    ParentBuildError parentError = ParentBuildError::none;
    SimplificationError simplificationError = SimplificationError::none;
    std::uint32_t failedGroupSourceTriangles = 0;
    std::uint32_t failedGroupParentTriangles = 0;
    explicit operator bool() const noexcept { return error == SpatialLodError::none; }
};

// Builds deterministic, edge-connected parent groups from a complete lossless
// cluster set. Group seams are preserved exactly: open-boundary vertices are
// locked by QEM, then every cross-group source edge is checked in both parents.
SpatialLodResult BuildSpatialParentGroups(
    const MeshData& source,
    const ClusteredMesh& losslessLeaves,
    std::vector<SpatialParentGroup>& output,
    const SpatialLodOptions& options = {},
    const std::vector<std::vector<std::uint32_t>>* sourceTriangleAncestry = nullptr,
    const std::vector<std::uint32_t>* sourceTriangleRegionIds = nullptr);


struct SpatialLodSharedEdge {
    std::uint32_t vertexA = 0;
    std::uint32_t vertexB = 0;
};

struct SpatialLodNeighbor {
    std::uint32_t groupA = 0;
    std::uint32_t groupB = 0;
    std::vector<SpatialLodSharedEdge> sharedEdges;
};

enum class SpatialLodNeighborError : std::uint8_t {
    none,
    invalidSource,
    invalidClusterData,
    invalidGroupCoverage,
    nonManifoldSource,
};

struct SpatialLodNeighborResult {
    SpatialLodNeighborError error = SpatialLodNeighborError::none;
    std::uint32_t offendingElement = 0;
    std::uint32_t sharedEdgeCount = 0;
    explicit operator bool() const noexcept { return error == SpatialLodNeighborError::none; }
};

// Builds actual adjacency from source triangles and input cluster ownership.
// Group IDs are array indices; edge endpoints are source vertex IDs.
SpatialLodNeighborResult BuildSpatialLodNeighborGraph(
    const MeshData& source,
    const ClusteredMesh& inputGeometry,
    const std::vector<SpatialParentGroup>& groups,
    std::vector<SpatialLodNeighbor>& output);

const char* SpatialLodErrorMessage(SpatialLodError error) noexcept;

} // namespace black::mesh
