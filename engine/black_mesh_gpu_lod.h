#pragma once

#include "black_mesh_hierarchy.h"
#include "black_mesh_recursive_spatial_lod.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace black::mesh {

// CPU-side, persistent multi-resolution tree prepared for GPU traversal.
// Geometry contains the lossless base clusters followed by every simplified
// parent representation. A node's child list refines toward the base mesh;
// coarseClusterIds are the alternative representation rendered when the
// node's projected geometric error is acceptable.
struct GpuLodHierarchyNode {
    std::uint32_t level = 0;
    ClusterBounds bounds{};
    double localGeometricError = 0.0;
    double cumulativeGeometricError = 0.0;
    std::vector<HierarchyChild> children;
    std::vector<std::uint32_t> coarseClusterIds;
};

struct GpuLodHierarchy {
    ClusteredMesh geometry;
    std::vector<GpuLodHierarchyNode> nodes;
    // One or more roots are allowed. They partition the full source mesh.
    std::vector<std::uint32_t> rootNodes;
    std::uint32_t baseClusterCount = 0;
    // Canonical original-source ancestry for every atlas cluster. Offsets has
    // geometry.clusters.size()+1 entries; each range contains original source
    // triangle IDs covered by that cluster. This makes the GPU hierarchy
    // self-contained after preprocessing instead of requiring recursive/QEM
    // internals for validation/oracle reconstruction.
    std::uint32_t sourceTriangleCount = 0;
    std::vector<std::uint64_t> clusterSourceTriangleOffsets;
    std::vector<std::uint32_t> clusterSourceTriangleIds;
    // Per node: the source recursive-spatial (level, group) this node was
    // built from, so consumers can map atlas clusters back to the original
    // representation ancestry. Index parallel to nodes.
    std::vector<std::pair<std::uint32_t, std::uint32_t>> nodeSourceGroups;
};

enum class GpuLodHierarchyError : std::uint8_t {
    none,
    invalidHierarchy,
    invalidLinks,
    invalidClusterGeometry,
    invalidGroupCoverage,
    invalidBounds,
    numericOverflow,
    allocationFailed,
};

struct GpuLodHierarchyBuildResult {
    GpuLodHierarchyError error = GpuLodHierarchyError::none;
    std::uint32_t offendingLevel = 0;
    std::uint32_t offendingGroup = 0;
    explicit operator bool() const noexcept { return error == GpuLodHierarchyError::none; }
};

// Combines the base mesh and every spatial parent representation into one
// immutable cluster atlas, then links parent nodes to finer groups/clusters.
// The output is replaced only after the complete hierarchy validates.
GpuLodHierarchyBuildResult BuildGpuLodHierarchy(
    const RecursiveSpatialLodHierarchy& source,
    const std::vector<RecursiveSpatialLodGroupLink>& links,
    GpuLodHierarchy& output,
    bool preserveSecondarySkinning = false);

// Extended atlas validation is CPU-only until page upload/rendering support
// exists. Legacy consumers must continue to use the default fail-closed mode.
bool ValidateGpuLodHierarchy(const GpuLodHierarchy& hierarchy,
                             bool preserveSecondarySkinning = false);

// Registration admission: the validated base atlas must represent the exact
// original triangle corners, winding and optional authored vertex streams.
// Equal triangle counts alone do not establish source identity.
bool ValidateGpuLodHierarchySource(const MeshData& source,
                                   const GpuLodHierarchy& hierarchy,
                                   bool preserveSecondarySkinning = false) noexcept;

const char* GpuLodHierarchyErrorMessage(GpuLodHierarchyError error) noexcept;

} // namespace black::mesh
