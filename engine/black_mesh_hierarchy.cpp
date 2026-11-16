#include "black_mesh_hierarchy.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace black::mesh {
namespace {
constexpr std::uint32_t kMaxReferences = 0x7fffffffu;

bool Finite(float value) noexcept { return std::isfinite(value); }

bool RoundUpFloat(double value, float& output) noexcept {
    if (!std::isfinite(value) || value < 0.0 ||
        value > static_cast<double>((std::numeric_limits<float>::max)()))
        return false;
    output = static_cast<float>(value);
    if (static_cast<double>(output) < value)
        output = std::nextafter(output,(std::numeric_limits<float>::infinity)());
    return Finite(output);
}

bool FiniteBounds(const ClusterBounds& b) noexcept {
    if (!Finite(b.sphereRadius) || !Finite(b.maxEdgeLength) ||
        !Finite(b.geometricError) || b.sphereRadius < 0.0f ||
        b.maxEdgeLength < 0.0f || b.geometricError < 0.0f)
        return false;
    for (int axis=0; axis<3; ++axis)
        if (!Finite(b.min[axis]) || !Finite(b.max[axis]) || !Finite(b.sphereCenter[axis]))
            return false;
    return true;
}

bool OrderedBounds(const ClusterBounds& b) noexcept {
    for (int axis=0; axis<3; ++axis)
        if (b.min[axis] > b.max[axis]) return false;
    return true;
}

} // namespace

HierarchyBuildResult BuildClusterHierarchy(const ClusteredMesh& leaves,
                                           ClusterHierarchy& output,
                                           std::uint32_t fanout) {
    // Build into a private value and publish only on success. Invalid input or
    // numeric overflow must not destroy a previously valid caller result.
    ClusterHierarchy built{};
    if (fanout < 2 || fanout > 16) return {HierarchyBuildError::invalidFanout, 0};
    if (leaves.clusters.empty()) return {HierarchyBuildError::emptyClusters, 0};
    if (leaves.clusters.size() > kMaxReferences)
        return {HierarchyBuildError::tooManyReferences, 0};

    for (std::uint32_t i=0; i<leaves.clusters.size(); ++i) {
        const auto& cluster = leaves.clusters[i];
        if (cluster.vertexCount == 0 || cluster.triangleCount == 0 ||
            static_cast<std::uint64_t>(cluster.indexCount) != static_cast<std::uint64_t>(cluster.triangleCount)*3u ||
            static_cast<std::uint64_t>(cluster.vertexOffset)+cluster.vertexCount > leaves.vertices.size() ||
            static_cast<std::uint64_t>(cluster.indexOffset)+cluster.indexCount > leaves.indices.size() ||
            static_cast<std::uint64_t>(cluster.sourceTriangleOffset)+cluster.triangleCount > leaves.sourceTriangleIds.size())
            return {HierarchyBuildError::invalidClusterRange, i};
        if (!FiniteBounds(cluster.bounds)) return {HierarchyBuildError::nonFiniteBounds, i};
        if (!OrderedBounds(cluster.bounds)) return {HierarchyBuildError::invalidBounds, i};
        for (std::uint32_t j=0; j<cluster.vertexCount; ++j) {
            const auto& vertex=leaves.vertices[cluster.vertexOffset+j];
            for (int axis=0; axis<3; ++axis) {
                const float p=vertex.position[axis];
                if (!Finite(p)) return {HierarchyBuildError::nonFiniteBounds, i};
                if (p<cluster.bounds.min[axis] || p>cluster.bounds.max[axis])
                    return {HierarchyBuildError::invalidBounds, i};
            }
        }
        for (std::uint32_t j=0; j<cluster.indexCount; ++j)
            if (leaves.indices[cluster.indexOffset+j] >= cluster.vertexCount)
                return {HierarchyBuildError::invalidClusterRange, i};
        for (std::uint32_t j=0; j<cluster.triangleCount; ++j)
            if (leaves.sourceTriangleIds[cluster.sourceTriangleOffset+j] >= leaves.indices.size()/3)
                return {HierarchyBuildError::invalidClusterRange, i};
    }

    built.fanout = fanout;
    std::vector<HierarchyChild> level;
    level.reserve(leaves.clusters.size());
    for (std::uint32_t i=0; i<leaves.clusters.size(); ++i)
        level.push_back({i,HierarchyChildKind::cluster});

    std::uint32_t levelNumber = 1;
    while (level.size() > 1) {
        std::vector<HierarchyChild> next;
        next.reserve((level.size()+fanout-1)/fanout);
        for (std::size_t first=0; first<level.size(); first+=fanout) {
            const std::size_t count = (std::min)(static_cast<std::size_t>(fanout),level.size()-first);
            if (count == 1) {
                next.push_back(level[first]);
                continue;
            }
            if (built.nodes.size() >= kMaxReferences ||
                built.children.size() > kMaxReferences-count)
                return {HierarchyBuildError::tooManyReferences,0};
            HierarchyNode node{};
            node.firstChild = static_cast<std::uint32_t>(built.children.size());
            node.childCount = static_cast<std::uint32_t>(count);
            node.level = levelNumber;
            std::uint64_t totalLeaves = 0;
            for (std::size_t i=0; i<count; ++i) {
                const auto child = level[first+i];
                built.children.push_back(child);
                if (child.kind == HierarchyChildKind::cluster) {
                    ++totalLeaves;
                    const auto& b = leaves.clusters[child.index].bounds;
                    node.bounds.geometricError = (std::max)(node.bounds.geometricError,b.geometricError);
                    for (int axis=0; axis<3; ++axis) {
                        if (i==0) { node.bounds.min[axis]=b.min[axis]; node.bounds.max[axis]=b.max[axis]; }
                        else { node.bounds.min[axis]=(std::min)(node.bounds.min[axis],b.min[axis]); node.bounds.max[axis]=(std::max)(node.bounds.max[axis],b.max[axis]); }
                    }
                } else {
                    const auto& childNode = built.nodes[child.index];
                    totalLeaves += childNode.descendantClusterCount;
                    node.bounds.geometricError = (std::max)(node.bounds.geometricError,childNode.bounds.geometricError);
                    for (int axis=0; axis<3; ++axis) {
                        if (i==0) { node.bounds.min[axis]=childNode.bounds.min[axis]; node.bounds.max[axis]=childNode.bounds.max[axis]; }
                        else { node.bounds.min[axis]=(std::min)(node.bounds.min[axis],childNode.bounds.min[axis]); node.bounds.max[axis]=(std::max)(node.bounds.max[axis],childNode.bounds.max[axis]); }
                    }
                }
            }
            if (totalLeaves > UINT32_MAX) return {HierarchyBuildError::tooManyReferences,0};
            node.descendantClusterCount = static_cast<std::uint32_t>(totalLeaves);
            for (int axis=0; axis<3; ++axis) {
                const double midpoint=(static_cast<double>(node.bounds.min[axis])+node.bounds.max[axis])*0.5;
                node.bounds.sphereCenter[axis]=static_cast<float>(midpoint);
            }
            // Account for float rounding of the stored center: compute the
            // farthest AABB corner from that exact stored center in double.
            double radiusSq=0.0;
            for (int axis=0; axis<3; ++axis) {
                const double lo=std::abs(static_cast<double>(node.bounds.sphereCenter[axis])-node.bounds.min[axis]);
                const double hi=std::abs(static_cast<double>(node.bounds.max[axis])-node.bounds.sphereCenter[axis]);
                const double farthest=(std::max)(lo,hi);
                radiusSq += farthest*farthest;
            }
            const double radius=std::sqrt(radiusSq);
            if (!RoundUpFloat(radius,node.bounds.sphereRadius))
                return {HierarchyBuildError::numericOverflow,0};
            // The AABB sphere encloses every child AABB. Record a second,
            // independently useful reach metric using child spheres.
            double maxReach=0.0;
            for (std::size_t i=0; i<count; ++i) {
                const auto child=level[first+i];
                const float* c=nullptr; float r=0.0f;
                float leafCenter[3]{};
                if (child.kind==HierarchyChildKind::cluster) {
                    const auto& b=leaves.clusters[child.index].bounds;
                    // Derive a sphere from the validated leaf AABB instead
                    // of trusting a caller-provided leaf sphere. This makes
                    // the reach metric conservative even for hand-built
                    // ClusteredMesh inputs.
                    for (int axis=0; axis<3; ++axis) {
                        const double midpoint=(static_cast<double>(b.min[axis])+b.max[axis])*0.5;
                        leafCenter[axis]=static_cast<float>(midpoint);
                    }
                    double leafRadiusSq=0.0;
                    for (int axis=0; axis<3; ++axis) {
                        const double lo=std::abs(static_cast<double>(leafCenter[axis])-b.min[axis]);
                        const double hi=std::abs(static_cast<double>(b.max[axis])-leafCenter[axis]);
                        const double farthest=(std::max)(lo,hi);
                        leafRadiusSq += farthest*farthest;
                    }
                    const double leafRadius=std::sqrt(leafRadiusSq);
                    if (!RoundUpFloat(leafRadius,r))
                        return {HierarchyBuildError::numericOverflow,0};
                    c=leafCenter;
                } else {
                    const auto& b=built.nodes[child.index].bounds;
                    c=b.sphereCenter; r=b.sphereRadius;
                }
                double d2=0.0;
                for (int axis=0; axis<3; ++axis) {
                    const double d=static_cast<double>(node.bounds.sphereCenter[axis])-c[axis];
                    d2 += d*d;
                }
                maxReach=(std::max)(maxReach,std::sqrt(d2)+r);
            }
            if (!RoundUpFloat(maxReach,node.bounds.maxChildSphereReach))
                return {HierarchyBuildError::numericOverflow,0};
            const std::uint32_t nodeIndex=static_cast<std::uint32_t>(built.nodes.size());
            built.nodes.push_back(node);
            next.push_back({nodeIndex,HierarchyChildKind::node});
        }
        level.swap(next);
        ++levelNumber;
    }
    built.root=level.front();
    output = std::move(built);
    return {};
}

const char* HierarchyBuildErrorMessage(HierarchyBuildError error) noexcept {
    switch(error) {
    case HierarchyBuildError::none: return "No error";
    case HierarchyBuildError::invalidFanout: return "Hierarchy fanout must be in [2,16]";
    case HierarchyBuildError::emptyClusters: return "Clustered mesh has no leaf clusters";
    case HierarchyBuildError::invalidClusterRange: return "Cluster ranges or local indices are invalid";
    case HierarchyBuildError::nonFiniteBounds: return "Cluster bounds contain non-finite or negative metrics";
    case HierarchyBuildError::invalidBounds: return "Cluster bounds are invalid";
    case HierarchyBuildError::tooManyReferences: return "Hierarchy exceeds 31-bit reference capacity";
    case HierarchyBuildError::numericOverflow: return "Conservative hierarchy bounds exceed finite float range";
    }
    return "Unknown hierarchy build error";
}

} // namespace black::mesh