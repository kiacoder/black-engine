#pragma once

#include "black_mesh_clusters.h"

#include <cstdint>
#include <vector>

namespace black::mesh {

// References are typed explicitly; a node never relies on a magic high bit
// or on vector-index ranges being disjoint.
enum class HierarchyChildKind : std::uint8_t { cluster = 0, node = 1 };

struct HierarchyChild {
    std::uint32_t index = 0;
    HierarchyChildKind kind = HierarchyChildKind::cluster;
};

// Bounds cover the component-wise union of all descendant leaf-cluster AABBs.
// sphereRadius encloses every AABB corner from the stored float center.
// maxChildSphereReach is max(distance(parent sphere center, child bound
// sphere center) + child bound sphere radius), a conservative immediate-child
// reach measure. Leaf spheres are derived from leaf AABBs; internal children
// use their already conservative node sphere. It measures spatial reach, not
// geometric deviation, edge length, or LOD error.
// geometricError is the maximum inherited conservative approximation-error
// upper bound among descendant leaves, in mesh-space units. This hierarchy
// node has no proxy geometry and grouping performs no simplification, so it
// adds exactly zero merge error; lossless Spike-A leaves therefore stay zero.
struct HierarchyBounds {
    float min[3]{};
    float max[3]{};
    float sphereCenter[3]{};
    float sphereRadius = 0.0f;
    float maxChildSphereReach = 0.0f;
    float geometricError = 0.0f;
};

struct HierarchyNode {
    std::uint32_t firstChild = 0;
    std::uint32_t childCount = 0;
    std::uint32_t descendantClusterCount = 0;
    std::uint32_t level = 0;
    HierarchyBounds bounds{};
};

struct ClusterHierarchy {
    std::vector<HierarchyNode> nodes;
    std::vector<HierarchyChild> children;
    HierarchyChild root{};
    std::uint32_t fanout = 4;
};

enum class HierarchyBuildError : std::uint8_t {
    none,
    invalidFanout,
    emptyClusters,
    invalidClusterRange,
    nonFiniteBounds,
    invalidBounds,
    tooManyReferences,
    numericOverflow,
};

struct HierarchyBuildResult {
    HierarchyBuildError error = HierarchyBuildError::none;
    std::uint32_t offendingCluster = 0;
    explicit operator bool() const noexcept { return error == HierarchyBuildError::none; }
};

// Bottom-up deterministic hierarchy over immutable Spike-A leaf clusters.
// Nodes only group references: no triangles or vertices are changed, and no
// additional geometric approximation is introduced. The hierarchy's
// geometricError is therefore the maximum inherited leaf error (zero for
// Spike-A's lossless leaves). Spatial sphere reach is reported separately.
HierarchyBuildResult BuildClusterHierarchy(
    const ClusteredMesh& leaves,
    ClusterHierarchy& output,
    std::uint32_t fanout = 4);

// BEP005: immutable partition provenance and incremental CPU refit.
// Build from a validated source and its lossless Morton partition.
// Refit takes absolute new source positions (not accumulated deltas).
struct ClusterRefitIndexV1 {
    std::vector<std::uint32_t> sourceVertex; // per clustered vertex
    std::vector<std::uint32_t> sourceOffsets,sourceClusters;
    std::vector<std::uint32_t> clusterParents,nodeParents;
    std::uint32_t sourceVertexCount=0;
};
struct ClusterRefitStatsV1 {
    std::uint32_t dirtyClusters=0,dirtyNodes=0,updatedVertices=0;
    std::vector<std::uint32_t> clusterIds,nodeIds;
};
bool BuildClusterRefitIndexV1(const MeshData& source,const ClusteredMesh& leaves,
    const ClusterHierarchy& hierarchy,ClusterRefitIndexV1& output);
bool RefitClusterPositionsV1(const MeshData& source,const ClusterRefitIndexV1& index,
    const std::vector<std::uint32_t>& dirtySourceVertices,ClusteredMesh& leaves,
    ClusterHierarchy& hierarchy,ClusterRefitStatsV1& stats);

const char* HierarchyBuildErrorMessage(HierarchyBuildError error) noexcept;

} // namespace black::mesh