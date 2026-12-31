#include "black_mesh_culling.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace black::mesh {
namespace {

struct PreparedFrustum {
    std::array<FrustumPlane, 6> planes{};
};

bool PrepareFrustum(const ClusterFrustum& frustum, PreparedFrustum& prepared) noexcept {
    // The six planes are invariant over an entire cull. Scale once, using
    // the original operations/order, and retain the conservative predicate.
    for (std::size_t i = 0; i < frustum.planes.size(); ++i) {
        const auto& plane = frustum.planes[i];
        double scale = std::abs(plane.distance);
        for (double component : plane.normal) {
            if (!std::isfinite(component)) return false;
            scale = (std::max)(scale, std::abs(component));
        }
        if (!std::isfinite(plane.distance) || scale == 0.0) return false;
        auto& normalized = prepared.planes[i];
        for (int axis = 0; axis < 3; ++axis)
            normalized.normal[axis] = plane.normal[axis] / scale;
        if (normalized.normal[0] == 0.0 && normalized.normal[1] == 0.0 &&
            normalized.normal[2] == 0.0) return false;
        normalized.distance = plane.distance / scale;
    }
    return true;
}

bool ValidateBounds(const float minimum[3], const float maximum[3],
                    ClusterCullError& error) noexcept {
    for (int axis = 0; axis < 3; ++axis) {
        if (!std::isfinite(minimum[axis]) || !std::isfinite(maximum[axis])) {
            error = ClusterCullError::nonFiniteBounds;
            return false;
        }
        if (minimum[axis] > maximum[axis]) {
            error = ClusterCullError::invalidBounds;
            return false;
        }
    }
    return true;
}

// Plane coefficients are scaled together before evaluation. Since coordinates
// are finite floats, scaled products fit in double. The error margin biases
// uncertain classifications toward visible, never toward rejection.
bool Intersects(const float minimum[3], const float maximum[3],
                const PreparedFrustum& frustum) noexcept {
    constexpr double kRoundoff = 8.0 * std::numeric_limits<double>::epsilon();
    for (const auto& plane : frustum.planes) {
        const double* n = plane.normal;
        const double d = plane.distance;
        double maximumDistance = d;
        double magnitude = std::abs(d);
        for (int axis = 0; axis < 3; ++axis) {
            const double support = n[axis] >= 0.0
                ? static_cast<double>(maximum[axis])
                : static_cast<double>(minimum[axis]);
            const double term = n[axis] * support;
            maximumDistance += term;
            magnitude += std::abs(term);
        }
        if (maximumDistance < -kRoundoff * magnitude) return false;
    }
    return true;
}

ClusterCullResult Failure(ClusterCullError error) noexcept {
    ClusterCullResult result;
    result.error = error;
    return result;
}

bool ValidateLeaf(const ClusteredMesh& leaves, std::uint32_t index,
                  ClusterCullError& error) noexcept {
    if (index >= leaves.clusters.size()) {
        error = ClusterCullError::invalidHierarchy;
        return false;
    }
    const auto& cluster = leaves.clusters[index];
    if (static_cast<std::uint64_t>(cluster.vertexOffset) + cluster.vertexCount >
        leaves.vertices.size()) {
        error = ClusterCullError::invalidHierarchy;
        return false;
    }
    if (cluster.vertexCount == 0) {
        error = ClusterCullError::invalidHierarchy;
        return false;
    }
    if (!ValidateBounds(cluster.bounds.min, cluster.bounds.max, error))
        return false;
    // Vertex/AABB containment is validated once by BuildClusterHierarchy.
    // Re-scanning every vertex on every cull would turn the flat oracle into a
    // geometry-validation benchmark rather than a bounds-traversal benchmark.
    return true;
}

bool ContainsBounds(const float parentMin[3], const float parentMax[3],
                    const float childMin[3], const float childMax[3]) noexcept {
    for (int axis = 0; axis < 3; ++axis)
        if (parentMin[axis] > childMin[axis] || parentMax[axis] < childMax[axis])
            return false;
    return true;
}

} // namespace

ClusterCullResult CullClustersFlat(
    const ClusteredMesh& leaves, const ClusterFrustum& frustum,
    std::vector<std::uint32_t>& visibleClusters) {
    PreparedFrustum prepared;
    if (!PrepareFrustum(frustum, prepared)) return Failure(ClusterCullError::invalidFrustum);

    std::vector<std::uint32_t> result;
    result.reserve(leaves.clusters.size());
    ClusterCullResult status;
    for (std::uint32_t index = 0; index < leaves.clusters.size(); ++index) {
        if (!ValidateLeaf(leaves, index, status.error)) return Failure(status.error);
        ++status.stats.leafTests;
        const auto& bounds = leaves.clusters[index].bounds;
        if (Intersects(bounds.min, bounds.max, prepared)) {
            result.push_back(index);
            ++status.stats.visibleLeaves;
        } else {
            ++status.stats.rejectedLeaves;
        }
    }
    visibleClusters = std::move(result);
    return status;
}

ClusterCullResult CullClustersHierarchy(
    const ClusteredMesh& leaves, const ClusterHierarchy& hierarchy,
    const ClusterFrustum& frustum, std::vector<std::uint32_t>& visibleClusters) {
    PreparedFrustum prepared;
    if (!PrepareFrustum(frustum, prepared)) return Failure(ClusterCullError::invalidFrustum);
    if (leaves.clusters.empty() || hierarchy.fanout < 2 || hierarchy.fanout > 16)
        return Failure(ClusterCullError::invalidHierarchy);

    if (hierarchy.root.kind == HierarchyChildKind::cluster) {
        if (leaves.clusters.size() != 1 || !hierarchy.nodes.empty() ||
            !hierarchy.children.empty())
            return Failure(ClusterCullError::invalidHierarchy);
        std::vector<std::uint32_t> result;
        ClusterCullResult status;
        if (!ValidateLeaf(leaves, hierarchy.root.index, status.error))
            return Failure(status.error);
        ++status.stats.leafTests;
        const auto& bounds = leaves.clusters[hierarchy.root.index].bounds;
        if (Intersects(bounds.min, bounds.max, prepared)) {
            result.push_back(hierarchy.root.index);
            ++status.stats.visibleLeaves;
        } else {
            ++status.stats.rejectedLeaves;
        }
        visibleClusters = std::move(result);
        return status;
    }

    if (hierarchy.root.kind != HierarchyChildKind::node ||
        hierarchy.root.index >= hierarchy.nodes.size() ||
        hierarchy.nodes[hierarchy.root.index].descendantClusterCount != leaves.clusters.size())
        return Failure(ClusterCullError::invalidHierarchy);

    std::vector<std::uint32_t> result;
    result.reserve(leaves.clusters.size());
    ClusterCullResult status;
    std::vector<HierarchyChild> stack;
    stack.reserve(hierarchy.nodes.size() + 1);
    stack.push_back(hierarchy.root);
    std::vector<bool> visitedNodes(hierarchy.nodes.size(), false);
    std::vector<bool> visitedLeaves(leaves.clusters.size(), false);
    std::uint64_t accountedLeaves = 0;

    while (!stack.empty()) {
        const HierarchyChild current = stack.back();
        stack.pop_back();

        if (current.kind == HierarchyChildKind::cluster) {
            if (!ValidateLeaf(leaves, current.index, status.error))
                return Failure(status.error);
            if (visitedLeaves[current.index])
                return Failure(ClusterCullError::invalidHierarchy);
            visitedLeaves[current.index] = true;
            ++accountedLeaves;
            ++status.stats.leafTests;
            const auto& bounds = leaves.clusters[current.index].bounds;
            if (Intersects(bounds.min, bounds.max, prepared)) {
                result.push_back(current.index);
                ++status.stats.visibleLeaves;
            } else {
                ++status.stats.rejectedLeaves;
            }
            continue;
        }

        if (current.kind != HierarchyChildKind::node ||
            current.index >= hierarchy.nodes.size() || visitedNodes[current.index])
            return Failure(ClusterCullError::invalidHierarchy);
        visitedNodes[current.index] = true;

        const auto& node = hierarchy.nodes[current.index];
        if (node.childCount < 2 || node.childCount > hierarchy.fanout ||
            static_cast<std::uint64_t>(node.firstChild) + node.childCount >
                hierarchy.children.size() ||
            node.descendantClusterCount == 0 ||
            node.descendantClusterCount > leaves.clusters.size())
            return Failure(ClusterCullError::invalidHierarchy);
        if (!ValidateBounds(node.bounds.min, node.bounds.max, status.error))
            return Failure(status.error);

        // Validate the immediate conservative-cover relation before allowing
        // this node to reject its complete subtree.
        for (std::uint32_t i = 0; i < node.childCount; ++i) {
            const auto child = hierarchy.children[node.firstChild + i];
            const float* childMin = nullptr;
            const float* childMax = nullptr;
            if (child.kind == HierarchyChildKind::cluster) {
                if (!ValidateLeaf(leaves, child.index, status.error))
                    return Failure(status.error);
                const auto& leaf = leaves.clusters[child.index];
                childMin = leaf.bounds.min;
                childMax = leaf.bounds.max;
            } else if (child.kind == HierarchyChildKind::node) {
                if (child.index >= current.index || child.index >= hierarchy.nodes.size())
                    return Failure(ClusterCullError::invalidHierarchy);
                const auto& childNode = hierarchy.nodes[child.index];
                if (!ValidateBounds(childNode.bounds.min, childNode.bounds.max, status.error))
                    return Failure(status.error);
                childMin = childNode.bounds.min;
                childMax = childNode.bounds.max;
            } else {
                return Failure(ClusterCullError::invalidHierarchy);
            }
            if (!ContainsBounds(node.bounds.min, node.bounds.max, childMin, childMax))
                return Failure(ClusterCullError::invalidBounds);
        }

        ++status.stats.nodeTests;
        if (!Intersects(node.bounds.min, node.bounds.max, prepared)) {
            ++status.stats.rejectedNodes;
            status.stats.rejectedLeaves += node.descendantClusterCount;
            accountedLeaves += node.descendantClusterCount;
            continue;
        }

        // Reverse push preserves the stable child/leaf order.
        for (std::uint32_t i = node.childCount; i > 0; --i) {
            const auto child = hierarchy.children[node.firstChild + i - 1];
            if (child.kind == HierarchyChildKind::node) {
                if (child.index >= current.index || child.index >= hierarchy.nodes.size())
                    return Failure(ClusterCullError::invalidHierarchy);
            } else if (child.kind != HierarchyChildKind::cluster ||
                       child.index >= leaves.clusters.size()) {
                return Failure(ClusterCullError::invalidHierarchy);
            }
            stack.push_back(child);
        }
    }

    if (accountedLeaves != leaves.clusters.size())
        return Failure(ClusterCullError::invalidHierarchy);
    visibleClusters = std::move(result);
    return status;
}

const char* ClusterCullErrorMessage(ClusterCullError error) noexcept {
    switch (error) {
    case ClusterCullError::none: return "none";
    case ClusterCullError::invalidFrustum: return "invalid frustum";
    case ClusterCullError::invalidHierarchy: return "invalid hierarchy";
    case ClusterCullError::nonFiniteBounds: return "non-finite bounds";
    case ClusterCullError::invalidBounds: return "inverted bounds";
    }
    return "unknown cluster culling error";
}

} // namespace black::mesh
