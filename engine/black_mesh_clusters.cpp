#include "black_mesh_clusters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <queue>
#include <unordered_map>
#include <utility>

namespace black::mesh {
namespace {

struct TriangleKey {
    std::uint32_t triangle = 0;
    std::uint32_t morton = 0;
};

std::uint32_t Expand10(std::uint32_t v) noexcept {
    v &= 0x3ffu;
    v = (v | (v << 16)) & 0x030000FFu;
    v = (v | (v << 8)) & 0x0300F00Fu;
    v = (v | (v << 4)) & 0x030C30C3u;
    v = (v | (v << 2)) & 0x09249249u;
    return v;
}

std::uint32_t Quantize(float value, float minimum, float extent) noexcept {
    if (!(extent > 0.0f)) return 0;
    const float normalized = (std::clamp)((value - minimum) / extent, 0.0f, 1.0f);
    return static_cast<std::uint32_t>(normalized * 1023.0f + 0.5f);
}

std::array<float, 3> Position(const MeshVertex& v) noexcept {
    return {v.position[0], v.position[1], v.position[2]};
}

float DistanceSquared(const float a[3], const float b[3]) noexcept {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x*x + y*y + z*z;
}

float EdgeLength(const MeshVertex& a, const MeshVertex& b) noexcept {
    return std::sqrt(DistanceSquared(a.position, b.position));
}

void AppendVertexAttributes(const MeshData& source, std::uint32_t sourceIndex,
                            ClusteredMesh& output) {
    if (!source.normals.empty()) output.normals.push_back(source.normals[sourceIndex]);
    if (!source.tangents.empty()) output.tangents.push_back(source.tangents[sourceIndex]);
    if (!source.texcoords0.empty()) output.texcoords0.push_back(source.texcoords0[sourceIndex]);
    if (!source.jointIndices.empty()) output.jointIndices.push_back(source.jointIndices[sourceIndex]);
    if (!source.jointWeights.empty()) output.jointWeights.push_back(source.jointWeights[sourceIndex]);
}

void AppendTriangleAttributes(const MeshData& source, std::uint32_t sourceTriangle,
                              ClusteredMesh& output) {
    if (!source.triangleMaterialIds.empty())
        output.triangleMaterialIds.push_back(source.triangleMaterialIds[sourceTriangle]);
}

} // namespace

ClusterBuildResult BuildClusters(const MeshData& source, ClusteredMesh& output,
                                 const ClusterBuildOptions& options) {
    output = {};
    if (options.maxTrianglesPerCluster == 0 || options.maxTrianglesPerCluster > 126)
        return {ClusterBuildError::invalidOptions, 0};
    if (source.vertices.empty() || source.indices.empty())
        return {ClusterBuildError::emptyMesh, 0};
    if (source.indices.size() % 3 != 0)
        return {ClusterBuildError::incompleteTriangleList, 0};
    if (!ValidateMeshAttributeStreams(source))
        return {ClusterBuildError::invalidAttributeData, 0};
    if (source.vertices.size() > UINT32_MAX)
        return {ClusterBuildError::tooManyVertices, 0};
    if (source.indices.size() > UINT32_MAX)
        return {ClusterBuildError::tooManyIndices, 0};

    float meshMin[3] = { (std::numeric_limits<float>::max)(),
                         (std::numeric_limits<float>::max)(),
                         (std::numeric_limits<float>::max)() };
    float meshMax[3] = { (std::numeric_limits<float>::lowest)(),
                         (std::numeric_limits<float>::lowest)(),
                         (std::numeric_limits<float>::lowest)() };
    for (const MeshVertex& vertex : source.vertices) {
        for (int axis = 0; axis < 3; ++axis) {
            const float p = vertex.position[axis];
            if (!std::isfinite(p)) return {ClusterBuildError::nonFinitePosition, 0};
            if (options.spatialSort) {
                meshMin[axis] = (std::min)(meshMin[axis], p);
                meshMax[axis] = (std::max)(meshMax[axis], p);
            }
        }
    }

    const std::size_t triangleCount = source.indices.size() / 3;
    std::vector<TriangleKey> order;
    order.reserve(triangleCount);
    const float extent[3] = {meshMax[0]-meshMin[0], meshMax[1]-meshMin[1], meshMax[2]-meshMin[2]};
    for (std::uint32_t tri = 0; tri < triangleCount; ++tri) {
        const std::uint32_t i0 = source.indices[tri*3], i1 = source.indices[tri*3+1], i2 = source.indices[tri*3+2];
        if (i0 >= source.vertices.size()) return {ClusterBuildError::indexOutOfRange, tri*3};
        if (i1 >= source.vertices.size()) return {ClusterBuildError::indexOutOfRange, tri*3+1};
        if (i2 >= source.vertices.size()) return {ClusterBuildError::indexOutOfRange, tri*3+2};
        std::uint32_t code = 0;
        if (options.spatialSort) {
            const auto a = Position(source.vertices[i0]);
            const auto b = Position(source.vertices[i1]);
            const auto c = Position(source.vertices[i2]);
            const float cx = (a[0]+b[0]+c[0]) / 3.0f;
            const float cy = (a[1]+b[1]+c[1]) / 3.0f;
            const float cz = (a[2]+b[2]+c[2]) / 3.0f;
            const std::uint32_t qx = Quantize(cx, meshMin[0], extent[0]);
            const std::uint32_t qy = Quantize(cy, meshMin[1], extent[1]);
            const std::uint32_t qz = Quantize(cz, meshMin[2], extent[2]);
            code = (Expand10(qx)<<2) | (Expand10(qy)<<1) | Expand10(qz);
        }
        order.push_back({tri, code});
    }
    if (options.spatialSort) {
        std::stable_sort(order.begin(), order.end(), [](const TriangleKey& a, const TriangleKey& b) {
            return a.morton < b.morton;
        });
    }

    output.clusters.reserve((triangleCount + options.maxTrianglesPerCluster - 1) / options.maxTrianglesPerCluster);
    output.sourceTriangleIds.reserve(triangleCount);
    for (std::size_t first = 0; first < order.size(); first += options.maxTrianglesPerCluster) {
        const std::size_t count = (std::min)(static_cast<std::size_t>(options.maxTrianglesPerCluster), order.size()-first);
        MeshCluster cluster{};
        cluster.vertexOffset = static_cast<std::uint32_t>(output.vertices.size());
        cluster.indexOffset = static_cast<std::uint32_t>(output.indices.size());
        cluster.sourceTriangleOffset = static_cast<std::uint32_t>(output.sourceTriangleIds.size());
        cluster.triangleCount = static_cast<std::uint32_t>(count);
        cluster.indexCount = static_cast<std::uint32_t>(count * 3);
        cluster.bounds.geometricError = 0.0f;

        for (int axis=0; axis<3; ++axis) {
            cluster.bounds.min[axis] = (std::numeric_limits<float>::max)();
            cluster.bounds.max[axis] = (std::numeric_limits<float>::lowest)();
        }
        std::unordered_map<std::uint32_t, std::uint16_t> remap;
        remap.reserve(count * 3);
        for (std::size_t n=0; n<count; ++n) {
            const std::uint32_t tri = order[first+n].triangle;
            output.sourceTriangleIds.push_back(tri);
            AppendTriangleAttributes(source, tri, output);
            for (int corner=0; corner<3; ++corner) {
                const std::uint32_t globalIndex = source.indices[tri*3 + corner];
                auto it = remap.find(globalIndex);
                std::uint16_t localIndex = 0;
                if (it == remap.end()) {
                    if (remap.size() >= 65535) return {ClusterBuildError::tooManyVertices, tri*3+corner};
                    localIndex = static_cast<std::uint16_t>(remap.size());
                    remap.emplace(globalIndex, localIndex);
                    const MeshVertex& vertex = source.vertices[globalIndex];
                    output.vertices.push_back(vertex);
                    AppendVertexAttributes(source, globalIndex, output);
                    for (int axis=0; axis<3; ++axis) {
                        cluster.bounds.min[axis] = (std::min)(cluster.bounds.min[axis], vertex.position[axis]);
                        cluster.bounds.max[axis] = (std::max)(cluster.bounds.max[axis], vertex.position[axis]);
                    }
                } else {
                    localIndex = it->second;
                }
                output.indices.push_back(localIndex);
            }
            const MeshVertex& a = source.vertices[source.indices[tri*3]];
            const MeshVertex& b = source.vertices[source.indices[tri*3+1]];
            const MeshVertex& c = source.vertices[source.indices[tri*3+2]];
            cluster.bounds.maxEdgeLength = (std::max)(cluster.bounds.maxEdgeLength,
                (std::max)({EdgeLength(a,b), EdgeLength(b,c), EdgeLength(c,a)}));
        }
        cluster.vertexCount = static_cast<std::uint32_t>(remap.size());
        for (int axis=0; axis<3; ++axis)
            cluster.bounds.sphereCenter[axis] = (cluster.bounds.min[axis] + cluster.bounds.max[axis]) * 0.5f;
        float radiusSq = 0.0f;
        for (std::uint32_t i=0; i<cluster.vertexCount; ++i) {
            const MeshVertex& v = output.vertices[cluster.vertexOffset+i];
            radiusSq = (std::max)(radiusSq, DistanceSquared(v.position, cluster.bounds.sphereCenter));
        }
        cluster.bounds.sphereRadius = std::sqrt(radiusSq);
        output.clusters.push_back(cluster);
    }
    return {};
}


ClusterBuildResult BuildConnectedClusters(
    const MeshData& source, ClusteredMesh& output,
    const ClusterBuildOptions& options,
    const std::vector<std::uint32_t>* triangleRegionIds) {
    if (options.maxTrianglesPerCluster == 0 || options.maxTrianglesPerCluster > 126)
        return {ClusterBuildError::invalidOptions, 0};
    if (source.vertices.empty() || source.indices.empty())
        return {ClusterBuildError::emptyMesh, 0};
    if (source.indices.size() % 3 != 0)
        return {ClusterBuildError::incompleteTriangleList, 0};
    if (!ValidateMeshAttributeStreams(source))
        return {ClusterBuildError::invalidAttributeData, 0};
    if (source.vertices.size() > UINT32_MAX)
        return {ClusterBuildError::tooManyVertices, 0};
    if (source.indices.size() > UINT32_MAX)
        return {ClusterBuildError::tooManyIndices, 0};
    for (std::uint32_t vertex = 0; vertex < source.vertices.size(); ++vertex)
        for (int axis = 0; axis < 3; ++axis)
            if (!std::isfinite(source.vertices[vertex].position[axis]))
                return {ClusterBuildError::nonFinitePosition, vertex};

    const auto triangleCount = static_cast<std::uint32_t>(source.indices.size() / 3);
    if (triangleRegionIds && triangleRegionIds->size() != triangleCount)
        return {ClusterBuildError::invalidOptions, 0};
    using EdgeKey = std::uint64_t;
    const auto edgeKey = [](std::uint32_t a, std::uint32_t b) {
        if (a > b) std::swap(a, b);
        return (static_cast<EdgeKey>(a) << 32) | b;
    };
    std::map<EdgeKey, std::vector<std::uint32_t>> edgeUses;
    for (std::uint32_t triangle = 0; triangle < triangleCount; ++triangle) {
        const auto base = static_cast<std::size_t>(triangle) * 3;
        const auto a = source.indices[base], b = source.indices[base + 1], c = source.indices[base + 2];
        if (a >= source.vertices.size()) return {ClusterBuildError::indexOutOfRange, static_cast<std::uint32_t>(base)};
        if (b >= source.vertices.size()) return {ClusterBuildError::indexOutOfRange, static_cast<std::uint32_t>(base + 1)};
        if (c >= source.vertices.size()) return {ClusterBuildError::indexOutOfRange, static_cast<std::uint32_t>(base + 2)};
        edgeUses[edgeKey(a,b)].push_back(triangle);
        edgeUses[edgeKey(b,c)].push_back(triangle);
        edgeUses[edgeKey(c,a)].push_back(triangle);
    }

    std::vector<std::vector<std::uint32_t>> adjacency(triangleCount);
    for (const auto& [edge, uses] : edgeUses) {
        if (uses.size() > 2)
            return {ClusterBuildError::nonManifoldEdge, static_cast<std::uint32_t>(edge)};
        if (uses.size() == 2) {
            if (triangleRegionIds &&
                (*triangleRegionIds)[uses[0]] != (*triangleRegionIds)[uses[1]])
                continue;
            adjacency[uses[0]].push_back(uses[1]);
            adjacency[uses[1]].push_back(uses[0]);
        }
    }
    std::vector<TriangleKey> seedOrder;
    seedOrder.reserve(triangleCount);
    float meshMin[3] = {(std::numeric_limits<float>::max)(),
                        (std::numeric_limits<float>::max)(),
                        (std::numeric_limits<float>::max)()};
    float meshMax[3] = {(std::numeric_limits<float>::lowest)(),
                        (std::numeric_limits<float>::lowest)(),
                        (std::numeric_limits<float>::lowest)()};
    for (const auto& vertex : source.vertices)
        for (int axis = 0; axis < 3; ++axis) {
            meshMin[axis] = (std::min)(meshMin[axis], vertex.position[axis]);
            meshMax[axis] = (std::max)(meshMax[axis], vertex.position[axis]);
        }
    const float extent[3] = {meshMax[0]-meshMin[0], meshMax[1]-meshMin[1], meshMax[2]-meshMin[2]};
    for (std::uint32_t triangle = 0; triangle < triangleCount; ++triangle) {
        std::uint32_t morton = 0;
        if (options.spatialSort) {
            const auto base = static_cast<std::size_t>(triangle) * 3;
            const auto& a = source.vertices[source.indices[base]];
            const auto& b = source.vertices[source.indices[base+1]];
            const auto& c = source.vertices[source.indices[base+2]];
            const auto qx = Quantize((a.position[0]+b.position[0]+c.position[0])/3.0f, meshMin[0], extent[0]);
            const auto qy = Quantize((a.position[1]+b.position[1]+c.position[1])/3.0f, meshMin[1], extent[1]);
            const auto qz = Quantize((a.position[2]+b.position[2]+c.position[2])/3.0f, meshMin[2], extent[2]);
            morton = (Expand10(qx)<<2) | (Expand10(qy)<<1) | Expand10(qz);
        }
        seedOrder.push_back({triangle,morton});
    }
    if (options.spatialSort)
        std::stable_sort(seedOrder.begin(), seedOrder.end(), [](const auto& a, const auto& b) {
            return a.morton < b.morton;
        });
    std::vector<std::uint32_t> spatialRank(triangleCount);
    for (std::uint32_t rank = 0; rank < seedOrder.size(); ++rank)
        spatialRank[seedOrder[rank].triangle] = rank;
    for (auto& neighbors : adjacency) {
        std::sort(neighbors.begin(), neighbors.end(), [&](auto a, auto b) {
            return spatialRank[a] < spatialRank[b];
        });
        neighbors.erase(std::unique(neighbors.begin(), neighbors.end()), neighbors.end());
    }

    // Precompute edge-connected component sizes under the same region-aware
    // adjacency used for cluster growth. Greedy cap-sized groups can leave a
    // pathological tiny tail (e.g. 35 triangles at cap 16 -> 16/16/3).
    // Keeping a remaining count per component lets each group target the
    // balanced average of the clusters still required by the hard cap.
    std::vector<std::uint32_t> componentId(triangleCount, UINT32_MAX);
    std::vector<std::uint32_t> componentRemaining;
    for (std::uint32_t triangle = 0; triangle < triangleCount; ++triangle) {
        if (componentId[triangle] != UINT32_MAX) continue;
        const auto id = static_cast<std::uint32_t>(componentRemaining.size());
        std::vector<std::uint32_t> pending{triangle};
        componentId[triangle] = id;
        std::uint32_t size = 0;
        while (!pending.empty()) {
            const auto current = pending.back();
            pending.pop_back();
            ++size;
            for (const auto neighbor : adjacency[current]) {
                if (componentId[neighbor] == UINT32_MAX) {
                    componentId[neighbor] = id;
                    pending.push_back(neighbor);
                }
            }
        }
        componentRemaining.push_back(size);
    }

    std::vector<std::vector<std::uint32_t>> groups;
    std::vector<bool> assigned(triangleCount, false);
    std::vector<std::uint32_t> queuedGeneration(triangleCount, UINT32_MAX);
    for (const auto& seedKey : seedOrder) {
        const auto seed = seedKey.triangle;
        if (assigned[seed]) continue;
        const auto generation = static_cast<std::uint32_t>(groups.size());
        const auto component = componentId[seed];
        const auto remaining = componentRemaining[component];
        const auto clustersNeeded =
            (remaining + options.maxTrianglesPerCluster - 1u) /
            options.maxTrianglesPerCluster;
        // Preserve the established greedy partition through the body of a
        // large component. Only the final three-or-fewer cap-sized groups are
        // balanced; that targets tiny-tail pathology without globally
        // perturbing spatial cluster boundaries and parent simplification.
        const auto balanceWindow =
            static_cast<std::uint64_t>(options.maxTrianglesPerCluster) * 3u;
        const auto targetTriangles = static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(remaining) <= balanceWindow
                ? (static_cast<std::uint64_t>(remaining) + clustersNeeded - 1u) /
                      clustersNeeded
                : options.maxTrianglesPerCluster);

        std::queue<std::uint32_t> pending;
        std::vector<std::uint32_t> group;
        pending.push(seed);
        queuedGeneration[seed] = generation;
        while (!pending.empty() && group.size() < targetTriangles) {
            const auto triangle = pending.front();
            pending.pop();
            if (assigned[triangle]) continue;
            assigned[triangle] = true;
            group.push_back(triangle);
            for (const auto neighbor : adjacency[triangle]) {
                if (!assigned[neighbor] && queuedGeneration[neighbor] != generation) {
                    queuedGeneration[neighbor] = generation;
                    pending.push(neighbor);
                }
            }
        }
        componentRemaining[component] -= static_cast<std::uint32_t>(group.size());
        std::sort(group.begin(), group.end());
        groups.push_back(std::move(group));
    }

    ClusteredMesh candidate;
    candidate.clusters.reserve(groups.size());
    candidate.sourceTriangleIds.reserve(triangleCount);
    candidate.indices.reserve(source.indices.size());
    for (const auto& group : groups) {
        MeshCluster cluster{};
        cluster.vertexOffset = static_cast<std::uint32_t>(candidate.vertices.size());
        cluster.indexOffset = static_cast<std::uint32_t>(candidate.indices.size());
        cluster.sourceTriangleOffset = static_cast<std::uint32_t>(candidate.sourceTriangleIds.size());
        cluster.triangleCount = static_cast<std::uint32_t>(group.size());
        cluster.indexCount = cluster.triangleCount * 3;
        cluster.bounds.geometricError = 0.0f;
        for (int axis = 0; axis < 3; ++axis) {
            cluster.bounds.min[axis] = (std::numeric_limits<float>::max)();
            cluster.bounds.max[axis] = (std::numeric_limits<float>::lowest)();
        }
        std::unordered_map<std::uint32_t, std::uint16_t> remap;
        remap.reserve(group.size() * 3);
        for (const auto triangle : group) {
            candidate.sourceTriangleIds.push_back(triangle);
            AppendTriangleAttributes(source, triangle, candidate);
            const auto base = static_cast<std::size_t>(triangle) * 3;
            for (int corner = 0; corner < 3; ++corner) {
                const auto globalIndex = source.indices[base + corner];
                auto it = remap.find(globalIndex);
                std::uint16_t localIndex = 0;
                if (it == remap.end()) {
                    if (remap.size() >= 65535)
                        return {ClusterBuildError::tooManyVertices, static_cast<std::uint32_t>(base + corner)};
                    localIndex = static_cast<std::uint16_t>(remap.size());
                    remap.emplace(globalIndex, localIndex);
                    const auto& vertex = source.vertices[globalIndex];
                    candidate.vertices.push_back(vertex);
                    AppendVertexAttributes(source, globalIndex, candidate);
                    for (int axis = 0; axis < 3; ++axis) {
                        cluster.bounds.min[axis] = (std::min)(cluster.bounds.min[axis], vertex.position[axis]);
                        cluster.bounds.max[axis] = (std::max)(cluster.bounds.max[axis], vertex.position[axis]);
                    }
                } else {
                    localIndex = it->second;
                }
                candidate.indices.push_back(localIndex);
            }
            const auto& a = source.vertices[source.indices[base]];
            const auto& b = source.vertices[source.indices[base + 1]];
            const auto& c = source.vertices[source.indices[base + 2]];
            cluster.bounds.maxEdgeLength = (std::max)(cluster.bounds.maxEdgeLength,
                (std::max)({EdgeLength(a,b), EdgeLength(b,c), EdgeLength(c,a)}));
        }
        cluster.vertexCount = static_cast<std::uint32_t>(remap.size());
        for (int axis = 0; axis < 3; ++axis)
            cluster.bounds.sphereCenter[axis] = (cluster.bounds.min[axis] + cluster.bounds.max[axis]) * 0.5f;
        float radiusSquared = 0.0f;
        for (std::uint32_t i = 0; i < cluster.vertexCount; ++i) {
            const auto& vertex = candidate.vertices[cluster.vertexOffset + i];
            radiusSquared = (std::max)(radiusSquared, DistanceSquared(vertex.position, cluster.bounds.sphereCenter));
        }
        cluster.bounds.sphereRadius = std::sqrt(radiusSquared);
        candidate.clusters.push_back(cluster);
    }
    output = std::move(candidate);
    return {};
}

const char* ClusterBuildErrorMessage(ClusterBuildError error) noexcept {
    switch (error) {
    case ClusterBuildError::none: return "No error";
    case ClusterBuildError::invalidOptions: return "Cluster triangle limit must be in [1,126]";
    case ClusterBuildError::emptyMesh: return "Mesh must contain vertices and indices";
    case ClusterBuildError::incompleteTriangleList: return "Index count must be divisible by three";
    case ClusterBuildError::indexOutOfRange: return "Triangle references a vertex outside the source mesh";
    case ClusterBuildError::nonFinitePosition: return "Vertex position contains NaN or infinity";
    case ClusterBuildError::invalidAttributeData: return "Optional mesh attribute streams are misaligned or non-finite";
    case ClusterBuildError::tooManyVertices: return "Mesh exceeds the 32-bit vertex/offset limit";
    case ClusterBuildError::tooManyIndices: return "Mesh exceeds the 32-bit index/offset limit";
    case ClusterBuildError::nonManifoldEdge: return "Source mesh contains an edge shared by more than two triangles";
    }
    return "Unknown cluster build error";
}

} // namespace black::mesh
