#pragma once

#include "black_mesh_hierarchy.h"
#include "black_mesh_recursive_spatial_lod.h"

#include <cstdint>
#include <span>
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

// Conservative prerequisite for mixed native static PBR frontiers: a node
// may be coarsened without stitching only when its oriented, authored
// corner-key boundary exactly matches its original source patch. This is
// a boundary certificate, not an interior geometry or shading error bound.
enum class NativePbrNodeBoundaryStatusV1 : std::uint8_t {
    exact,
    budgetExceeded,
    nonManifoldOrDegenerate,
    boundaryMismatch,
};
struct NativePbrNodeBoundaryProofV1 {
    NativePbrNodeBoundaryStatusV1 status=NativePbrNodeBoundaryStatusV1::budgetExceeded;
    std::uint32_t sourceTriangles=0;
    std::uint32_t coarseTriangles=0;
    std::uint32_t sourceBoundaryEdges=0;
    std::uint32_t coarseBoundaryEdges=0;
    bool operator==(const NativePbrNodeBoundaryProofV1&)const noexcept=default;
    explicit operator bool()const noexcept{return status==NativePbrNodeBoundaryStatusV1::exact;}
};
struct NativePbrBoundaryLimitsV1 {
    // Additional edge-comparison work, after the existing source/atlas
    // validation. Upper bounds are deliberately fixed; larger nodes fail open.
    std::uint32_t maxComparedTrianglesPerNode=16384;
    std::uint32_t maxComparedTrianglesTotal=262144;
};
// Output indexed by hierarchy node ID. Rejects invalid/unsupported sources
// transactionally; a valid scan can mark individual nodes uncertified. Static
// position/color/normal/UV and optional tangent streams only; no skin or
// per-triangle material IDs. Uncertified nodes must refine to lossless or be
// stitched by a separate qualified path, not assumed watertight.
bool CertifyGpuLodStaticPbrNodeBoundariesV1(const MeshData& source,
    const GpuLodHierarchy& hierarchy,std::vector<NativePbrNodeBoundaryProofV1>& output,
    const NativePbrBoundaryLimitsV1& limits={}) noexcept;

struct CertifiedPbrFrontierV1 {
    std::vector<std::uint32_t> clusters;
    std::vector<std::uint8_t> coarseStates;
    std::uint32_t coarseNodes=0;
    std::uint32_t baseClusters=0;
    std::uint64_t selectedTriangles=0;
};
// Bounded CPU selector for an immutable, previously source-validated atlas
// and its trusted boundary certificates. Visits roots, chooses a certified
// coarse node by hysteresis or descends, and proves exact source ancestry
// partition before publishing. Does not stitch, render or claim GPU residency.
// Invalid input/coverage or allocation failure leaves output unchanged.
bool SelectCertifiedPbrFrontierV1(const GpuLodHierarchy& hierarchy,
    std::span<const NativePbrNodeBoundaryProofV1> certificates,
    std::span<const double> projectedErrorPixels,
    std::span<const std::uint8_t> previousCoarseStates,
    double refineThresholdPixels,double coarsenThresholdPixels,
    CertifiedPbrFrontierV1& output) noexcept;

const char* GpuLodHierarchyErrorMessage(GpuLodHierarchyError error) noexcept;

} // namespace black::mesh
