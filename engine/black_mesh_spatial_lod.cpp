#include "black_mesh_spatial_lod.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <utility>
#include <vector>

namespace black::mesh {
namespace {
using EdgeKey = std::uint64_t;

EdgeKey MakeEdge(std::uint32_t a, std::uint32_t b) noexcept {
    if (a > b) std::swap(a, b);
    return (static_cast<EdgeKey>(a) << 32) | b;
}

struct EdgeUse {
    std::uint32_t triangle = 0;
    std::uint32_t cluster = 0;
    std::uint32_t a = 0;
    std::uint32_t b = 0;
};

bool ValidSource(const MeshData& source) {
    if (source.indices.empty() || source.indices.size() % 3 != 0 ||
        source.indices.size() / 3 > std::numeric_limits<std::uint32_t>::max())
        return false;
    for (const auto& vertex : source.vertices) {
        for (float value : vertex.position) if (!std::isfinite(value)) return false;
        for (float value : vertex.color) if (!std::isfinite(value)) return false;
    }
    for (auto index : source.indices) if (index >= source.vertices.size()) return false;
    return true;
}

bool HasBoundaryEdge(const MeshData& mesh, const MeshVertex& a, const MeshVertex& b) {
    std::map<EdgeKey, std::uint32_t> counts;
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const auto x = mesh.indices[i], y = mesh.indices[i + 1], z = mesh.indices[i + 2];
        ++counts[MakeEdge(x, y)];
        ++counts[MakeEdge(y, z)];
        ++counts[MakeEdge(z, x)];
    }
    for (const auto& [edge, count] : counts) {
        if (count != 1) continue;
        const auto ia = static_cast<std::uint32_t>(edge >> 32);
        const auto ib = static_cast<std::uint32_t>(edge);
        const auto same = [](const MeshVertex& x, const MeshVertex& y) {
            return x.position[0] == y.position[0] &&
                   x.position[1] == y.position[1] &&
                   x.position[2] == y.position[2];
        };
        if ((same(mesh.vertices[ia], a) && same(mesh.vertices[ib], b)) ||
            (same(mesh.vertices[ia], b) && same(mesh.vertices[ib], a)))
            return true;
    }
    return false;
}
} // namespace

SpatialLodResult BuildSpatialParentGroups(
    const MeshData& source, const ClusteredMesh& leaves,
    std::vector<SpatialParentGroup>& output, const SpatialLodOptions& options,
    const std::vector<std::vector<std::uint32_t>>* sourceTriangleAncestry) {
    SpatialLodResult result;
    if (options.maximumTrianglesPerGroup == 0 ||
        options.maximumTrianglesPerGroup > 256 ||
        !std::isfinite(options.targetTriangleRatio) ||
        options.targetTriangleRatio <= 0.0 || options.targetTriangleRatio >= 1.0 ||
        options.parent.parentClustering.maxTrianglesPerCluster == 0 ||
        options.parent.parentClustering.maxTrianglesPerCluster > 126 ||
        options.parent.geometricError.maximumTrianglesPerMesh == 0 ||
        options.parent.geometricError.maximumTrianglesPerMesh > 256) {
        result.error = SpatialLodError::invalidOptions;
        return result;
    }
    if (!ValidSource(source) || leaves.clusters.empty()) {
        result.error = SpatialLodError::invalidSource;
        return result;
    }
    const auto triangleTotal = static_cast<std::uint32_t>(source.indices.size() / 3);
    std::vector<std::uint32_t> triangleOwner(triangleTotal, std::numeric_limits<std::uint32_t>::max());
    std::vector<std::uint32_t> weights(leaves.clusters.size(), 0);
    std::map<EdgeKey, std::vector<EdgeUse>> edgeUses;
    std::vector<std::uint32_t> queuedGeneration(weights.size(), std::numeric_limits<std::uint32_t>::max());

    for (std::uint32_t clusterId = 0; clusterId < leaves.clusters.size(); ++clusterId) {
        const auto& cluster = leaves.clusters[clusterId];
        if (cluster.triangleCount == 0 || cluster.indexCount != cluster.triangleCount * 3ull ||
            cluster.sourceTriangleOffset > leaves.sourceTriangleIds.size() ||
            cluster.triangleCount > leaves.sourceTriangleIds.size() - cluster.sourceTriangleOffset ||
            cluster.indexOffset > leaves.indices.size() ||
            cluster.indexCount > leaves.indices.size() - cluster.indexOffset ||
            cluster.vertexOffset > leaves.vertices.size() ||
            cluster.vertexCount > leaves.vertices.size() - cluster.vertexOffset) {
            result.error = SpatialLodError::invalidClusterData;
            result.offendingElement = clusterId;
            return result;
        }
        weights[clusterId] = cluster.triangleCount;
        for (std::uint32_t i = 0; i < cluster.triangleCount; ++i) {
            const auto triangle = leaves.sourceTriangleIds[cluster.sourceTriangleOffset + i];
            if (triangle >= triangleTotal || triangleOwner[triangle] != std::numeric_limits<std::uint32_t>::max()) {
                result.error = SpatialLodError::invalidClusterData;
                result.offendingElement = triangle;
                return result;
            }
            triangleOwner[triangle] = clusterId;
            const auto base = static_cast<std::size_t>(triangle) * 3;
            const auto a = source.indices[base], b = source.indices[base + 1], c = source.indices[base + 2];
            edgeUses[MakeEdge(a, b)].push_back({triangle, clusterId, a, b});
            edgeUses[MakeEdge(b, c)].push_back({triangle, clusterId, b, c});
            edgeUses[MakeEdge(c, a)].push_back({triangle, clusterId, c, a});
        }
        for (std::uint32_t i = 0; i < cluster.indexCount; ++i) {
            if (leaves.indices[cluster.indexOffset + i] >= cluster.vertexCount) {
                result.error = SpatialLodError::invalidClusterData;
                result.offendingElement = clusterId;
                return result;
            }
        }
    }
    if (std::find(triangleOwner.begin(), triangleOwner.end(),
                  std::numeric_limits<std::uint32_t>::max()) != triangleOwner.end()) {
        result.error = SpatialLodError::incompleteClusterCoverage;
        return result;
    }

    std::vector<std::set<std::uint32_t>> adjacency(leaves.clusters.size());
    std::vector<std::uint32_t> triangleParent(triangleTotal);
    for (std::uint32_t i = 0; i < triangleTotal; ++i) triangleParent[i] = i;
    const auto findRoot = [&triangleParent](std::uint32_t value) {
        while (triangleParent[value] != value) {
            triangleParent[value] = triangleParent[triangleParent[value]];
            value = triangleParent[value];
        }
        return value;
    };
    for (const auto& [edge, uses] : edgeUses) {
        (void)edge;
        if (uses.size() > 2) {
            result.error = SpatialLodError::nonManifoldSource;
            return result;
        }
        if (uses.size() == 2) {
            if (uses[0].cluster == uses[1].cluster) {
                const auto a = findRoot(uses[0].triangle);
                const auto b = findRoot(uses[1].triangle);
                if (a != b) triangleParent[b] = a;
            } else {
                adjacency[uses[0].cluster].insert(uses[1].cluster);
                adjacency[uses[1].cluster].insert(uses[0].cluster);
            }
        }
    }
    for (std::uint32_t clusterId = 0; clusterId < leaves.clusters.size(); ++clusterId) {
        const auto& cluster = leaves.clusters[clusterId];
        const auto firstTriangle = leaves.sourceTriangleIds[cluster.sourceTriangleOffset];
        const auto root = findRoot(firstTriangle);
        for (std::uint32_t i = 1; i < cluster.triangleCount; ++i) {
            const auto triangle = leaves.sourceTriangleIds[cluster.sourceTriangleOffset + i];
            if (findRoot(triangle) != root) {
                result.error = SpatialLodError::disconnectedCluster;
                result.offendingElement = clusterId;
                return result;
            }
        }
    }
    for (std::uint32_t i = 0; i < weights.size(); ++i) {
        if (weights[i] > options.maximumTrianglesPerGroup) {
            result.error = SpatialLodError::clusterExceedsGroupBudget;
            result.offendingElement = i;
            return result;
        }
    }

    std::vector<std::uint32_t> clusterGroup(weights.size(), std::numeric_limits<std::uint32_t>::max());
    std::vector<std::vector<std::uint32_t>> groups;
    for (std::uint32_t seed = 0; seed < weights.size(); ++seed) {
        if (clusterGroup[seed] != std::numeric_limits<std::uint32_t>::max()) continue;
        const auto groupId = static_cast<std::uint32_t>(groups.size());
        std::vector<std::uint32_t> group;
        std::queue<std::uint32_t> pending;
        std::uint32_t triangles = 0;
        pending.push(seed);
        queuedGeneration[seed] = groupId;
        while (!pending.empty()) {
            const auto current = pending.front();
            pending.pop();
            if (clusterGroup[current] != std::numeric_limits<std::uint32_t>::max()) continue;
            if (weights[current] > options.maximumTrianglesPerGroup - triangles) continue;
            clusterGroup[current] = groupId;
            group.push_back(current);
            triangles += weights[current];
            for (const auto neighbor : adjacency[current]) {
                if (clusterGroup[neighbor] == std::numeric_limits<std::uint32_t>::max() &&
                    queuedGeneration[neighbor] != groupId) {
                    pending.push(neighbor);
                    queuedGeneration[neighbor] = groupId;
                }
            }
        }
        std::sort(group.begin(), group.end());
        groups.push_back(std::move(group));
    }

    std::vector<SpatialParentGroup> candidate;
    candidate.reserve(groups.size());
    for (std::uint32_t groupId = 0; groupId < groups.size(); ++groupId) {
        std::uint32_t triangles = 0;
        for (const auto child : groups[groupId]) triangles += weights[child];
        if (triangles == 0) {
            result.error = SpatialLodError::parentBuildFailed;
            result.offendingElement = groupId;
            return result;
        }
        auto parentOptions = options.parent;
        parentOptions.maximumSourceTriangles = options.maximumTrianglesPerGroup;
        parentOptions.allowPartialReduction = true;
        parentOptions.geometricError.maximumTrianglesPerMesh = options.maximumTrianglesPerGroup;
        parentOptions.simplification.maximumInputTriangles = options.maximumTrianglesPerGroup;
        if (triangles > 1) {
            parentOptions.simplification.targetTriangleCount = static_cast<std::uint32_t>(
                std::floor(static_cast<double>(triangles) * options.targetTriangleRatio));
            parentOptions.simplification.targetTriangleCount =
                std::clamp(parentOptions.simplification.targetTriangleCount, 1u, triangles - 1u);
        } else {
            parentOptions.simplification.targetTriangleCount = 0;
        }
        ParentRepresentation representation;
        const auto built = BuildParentRepresentation(source, leaves, groups[groupId],
                                                      representation, parentOptions,
                                                      sourceTriangleAncestry);
        if (!built) {
            result.error = SpatialLodError::parentBuildFailed;
            result.parentError = built.error;
            result.failedGroupSourceTriangles = built.sourceTriangleCount;
            result.failedGroupParentTriangles = built.parentTriangleCount;
            result.offendingElement = groupId;
            return result;
        }
        candidate.push_back({groupId, std::move(representation), 0});
    }

    // A cross-group source edge is a seam. Both neighboring parent meshes must
    // retain the exact same endpoint positions and the edge itself.
    for (const auto& [edge, uses] : edgeUses) {
        if (uses.size() != 2) continue;
        const auto ga = clusterGroup[uses[0].cluster];
        const auto gb = clusterGroup[uses[1].cluster];
        if (ga == gb) continue;
        const auto a = static_cast<std::uint32_t>(edge >> 32);
        const auto b = static_cast<std::uint32_t>(edge);
        const auto& va = source.vertices[a];
        const auto& vb = source.vertices[b];
        if (!HasBoundaryEdge(candidate[ga].representation.parentMesh, va, vb) ||
            !HasBoundaryEdge(candidate[gb].representation.parentMesh, va, vb)) {
            result.error = SpatialLodError::boundaryCompatibilityFailed;
            result.offendingElement = static_cast<std::uint32_t>(edge & 0xffffffffu);
            return result;
        }
        ++candidate[ga].boundaryEdgeCount;
        ++candidate[gb].boundaryEdgeCount;
        ++result.seamEdgesValidated;
    }
    result.groupsBuilt = static_cast<std::uint32_t>(candidate.size());
    output = std::move(candidate);
    result.error = SpatialLodError::none;
    return result;
}


SpatialLodNeighborResult BuildSpatialLodNeighborGraph(
    const MeshData& source, const ClusteredMesh& inputGeometry,
    const std::vector<SpatialParentGroup>& groups,
    std::vector<SpatialLodNeighbor>& output) {
    SpatialLodNeighborResult result;
    if (!ValidSource(source) || inputGeometry.clusters.empty() || groups.empty()) {
        result.error = SpatialLodNeighborError::invalidSource;
        return result;
    }
    const auto triangleCount = static_cast<std::uint32_t>(source.indices.size() / 3);
    const auto invalid = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> triangleGroup(triangleCount, invalid);
    std::vector<bool> clusterAssigned(inputGeometry.clusters.size(), false);
    for (std::uint32_t groupIndex = 0; groupIndex < groups.size(); ++groupIndex) {
        const auto& children = groups[groupIndex].representation.childClusterIds;
        if (groups[groupIndex].groupId != groupIndex || children.empty()) {
            result.error = SpatialLodNeighborError::invalidGroupCoverage;
            result.offendingElement = groupIndex;
            return result;
        }
        for (const auto clusterId : children) {
            if (clusterId >= inputGeometry.clusters.size() || clusterAssigned[clusterId]) {
                result.error = SpatialLodNeighborError::invalidGroupCoverage;
                result.offendingElement = clusterId;
                return result;
            }
            clusterAssigned[clusterId] = true;
            const auto& cluster = inputGeometry.clusters[clusterId];
            if (cluster.triangleCount == 0 ||
                cluster.sourceTriangleOffset > inputGeometry.sourceTriangleIds.size() ||
                cluster.triangleCount > inputGeometry.sourceTriangleIds.size() - cluster.sourceTriangleOffset) {
                result.error = SpatialLodNeighborError::invalidClusterData;
                result.offendingElement = clusterId;
                return result;
            }
            for (std::uint32_t i = 0; i < cluster.triangleCount; ++i) {
                const auto triangle = inputGeometry.sourceTriangleIds[cluster.sourceTriangleOffset + i];
                if (triangle >= triangleCount || triangleGroup[triangle] != invalid) {
                    result.error = SpatialLodNeighborError::invalidClusterData;
                    result.offendingElement = triangle;
                    return result;
                }
                triangleGroup[triangle] = groupIndex;
            }
        }
    }
    if (std::find(clusterAssigned.begin(), clusterAssigned.end(), false) != clusterAssigned.end() ||
        std::find(triangleGroup.begin(), triangleGroup.end(), invalid) != triangleGroup.end()) {
        result.error = SpatialLodNeighborError::invalidGroupCoverage;
        return result;
    }

    struct Use { std::uint32_t group, a, b; };
    std::map<EdgeKey, std::vector<Use>> edgeUses;
    for (std::uint32_t triangle = 0; triangle < triangleCount; ++triangle) {
        const auto base = static_cast<std::size_t>(triangle) * 3;
        const auto a = source.indices[base], b = source.indices[base + 1], c = source.indices[base + 2];
        const auto group = triangleGroup[triangle];
        edgeUses[MakeEdge(a,b)].push_back({group,a,b});
        edgeUses[MakeEdge(b,c)].push_back({group,b,c});
        edgeUses[MakeEdge(c,a)].push_back({group,c,a});
    }
    std::map<std::pair<std::uint32_t,std::uint32_t>, std::vector<SpatialLodSharedEdge>> adjacency;
    for (const auto& [edge, uses] : edgeUses) {
        if (uses.size() > 2) {
            result.error = SpatialLodNeighborError::nonManifoldSource;
            result.offendingElement = static_cast<std::uint32_t>(edge);
            return result;
        }
        if (uses.size() != 2 || uses[0].group == uses[1].group) continue;
        const auto low = std::min(uses[0].group, uses[1].group);
        const auto high = std::max(uses[0].group, uses[1].group);
        adjacency[{low,high}].push_back({
            static_cast<std::uint32_t>(edge >> 32),
            static_cast<std::uint32_t>(edge)});
    }
    std::vector<SpatialLodNeighbor> candidate;
    candidate.reserve(adjacency.size());
    for (auto& [pair, edges] : adjacency) {
        std::sort(edges.begin(), edges.end(), [](const auto& a, const auto& b) {
            return a.vertexA < b.vertexA || (a.vertexA == b.vertexA && a.vertexB < b.vertexB);
        });
        result.sharedEdgeCount += static_cast<std::uint32_t>(edges.size());
        candidate.push_back({pair.first, pair.second, std::move(edges)});
    }
    output = std::move(candidate);
    return result;
}

const char* SpatialLodErrorMessage(SpatialLodError error) noexcept {
    switch (error) {
    case SpatialLodError::none: return "no error";
    case SpatialLodError::invalidOptions: return "invalid spatial LOD options";
    case SpatialLodError::invalidSource: return "invalid source mesh or empty cluster set";
    case SpatialLodError::invalidClusterData: return "invalid cluster data or duplicate triangle ownership";
    case SpatialLodError::incompleteClusterCoverage: return "lossless clusters do not cover every source triangle";
    case SpatialLodError::nonManifoldSource: return "source mesh contains a non-manifold edge";
    case SpatialLodError::clusterExceedsGroupBudget: return "a lossless cluster exceeds the spatial group triangle budget";
    case SpatialLodError::disconnectedCluster: return "a lossless cluster contains disconnected triangle components";
    case SpatialLodError::parentBuildFailed: return "one spatial parent group could not be simplified and built";
    case SpatialLodError::boundaryCompatibilityFailed: return "neighboring parent groups do not preserve a shared seam edge exactly";
    }
    return "unknown spatial LOD error";
}

} // namespace black::mesh
