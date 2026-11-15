#pragma once

#include "black_mesh_hierarchy.h"

#include <array>
#include <cstdint>
#include <vector>

namespace black::mesh {

// Plane convention: dot(normal, point) + distance >= 0 is inside.
// Coefficients need not be normalized. Exactly six finite planes are supplied;
// zero-length normals are rejected. Bounds are float AABBs from the hierarchy.
struct FrustumPlane {
    double normal[3]{};
    double distance = 0.0;
};

struct ClusterFrustum {
    std::array<FrustumPlane, 6> planes{};
};

enum class ClusterCullError : std::uint8_t {
    none,
    invalidFrustum,
    invalidHierarchy,
    nonFiniteBounds,
    invalidBounds,
};

struct ClusterCullStats {
    std::uint64_t nodeTests = 0;
    std::uint64_t rejectedNodes = 0;
    std::uint64_t leafTests = 0;
    std::uint64_t rejectedLeaves = 0;
    std::uint64_t visibleLeaves = 0;
};

struct ClusterCullResult {
    ClusterCullError error = ClusterCullError::none;
    ClusterCullStats stats{};
    explicit operator bool() const noexcept { return error == ClusterCullError::none; }
};

// Hierarchical CPU reference culler. Inputs must be immutable output from
// BuildClusters + BuildClusterHierarchy (those builders validate vertex/AABB
// containment). A node is rejected only when its complete AABB is strictly
// outside one plane. Boundary/tangent contact is retained. Output is
// deterministic and remains unchanged on failure.
ClusterCullResult CullClustersHierarchy(
    const ClusteredMesh& leaves,
    const ClusterHierarchy& hierarchy,
    const ClusterFrustum& frustum,
    std::vector<std::uint32_t>& visibleClusters);

// Flat CPU oracle using the same conservative AABB/plane predicate.
ClusterCullResult CullClustersFlat(
    const ClusteredMesh& leaves,
    const ClusterFrustum& frustum,
    std::vector<std::uint32_t>& visibleClusters);

const char* ClusterCullErrorMessage(ClusterCullError error) noexcept;

} // namespace black::mesh
