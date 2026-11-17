#pragma once

#include "black_mesh_clusters.h"
#include "black_mesh_geometric_error.h"
#include "black_mesh_simplification.h"

#include <cstdint>
#include <vector>

namespace black::mesh {

// One coarse representation group replaces exactly the listed child clusters.
// The parent payload may itself contain multiple bounded renderable clusters.
struct ParentRepresentation {
    std::vector<std::uint32_t> childClusterIds;
    std::vector<std::uint32_t> representedSourceTriangleIds;
    // Exact simplified source mesh retained so another LOD level can be built
    // without trying to reconstruct topology from cluster-local duplicates.
    MeshData parentMesh;
    // Exact per-parent-triangle ancestry in the original base mesh. This is
    // propagated through collapses, not approximated by group-wide ownership.
    std::vector<std::vector<std::uint32_t>> parentTriangleSourceIds;
    ClusteredMesh parentGeometry;
    SimplificationStats simplification{};
    // In source mesh coordinate units; transform conservatively before screen-space projection.
    double geometricErrorUpperBound = 0.0;
};

struct ParentRepresentationOptions {
    SimplificationOptions simplification{};
    ClusterBuildOptions parentClustering{};
    GeometricErrorOptions geometricError{};
    std::uint32_t maximumSourceTriangles = 128;
    // Spatial hierarchies may accept a conservative partial reduction or
    // preserve an irreducible patch exactly when boundary constraints block QEM.
    bool allowPartialReduction = false;
};

enum class ParentBuildError : std::uint8_t {
    none,
    invalidOptions,
    emptySource,
    invalidSourceMesh,
    emptyChildSet,
    invalidChildCluster,
    overlappingSourceTriangles,
    sourceGroupTooLarge,
    simplificationFailed,
    simplificationTargetNotReached,
    geometricErrorFailed,
    parentClusteringFailed,
};

struct ParentBuildResult {
    ParentBuildError error = ParentBuildError::none;
    SimplificationError simplificationError = SimplificationError::none;
    std::uint32_t offendingElement = 0;
    std::uint32_t sourceTriangleCount = 0;
    std::uint32_t parentTriangleCount = 0;
    std::uint32_t childClusterCount = 0;
    std::uint32_t parentClusterCount = 0;
    // In source mesh coordinate units; transform conservatively before screen-space projection.
    double geometricErrorUpperBound = 0.0;
    explicit operator bool() const noexcept { return error == ParentBuildError::none; }
};

// Builds one deterministic CPU parent group from selected lossless child
// clusters. Source triangle IDs are recovered from the original mesh, so
// duplicated per-cluster vertex storage does not disconnect shared topology.
// The output is unchanged on every failure.
ParentBuildResult BuildParentRepresentation(
    const MeshData& source,
    const ClusteredMesh& childGeometry,
    const std::vector<std::uint32_t>& childClusterIds,
    ParentRepresentation& output,
    const ParentRepresentationOptions& options = {},
    const std::vector<std::vector<std::uint32_t>>* sourceTriangleAncestry = nullptr);

const char* ParentBuildErrorMessage(ParentBuildError error) noexcept;

} // namespace black::mesh
