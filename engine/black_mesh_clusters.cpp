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

// Stable radix preserves the original tie order, not merely the Morton key.
void StableMortonRadix(std::vector<TriangleKey>& keys) {
    std::vector<TriangleKey> scratch(keys.size());
    for(unsigned shift=0;shift<32;shift+=8){
        std::array<std::size_t,256> offsets{};
        for(const auto& k:keys)++offsets[(k.morton>>shift)&255u];
        std::size_t sum=0;
        for(auto& n:offsets){const auto count=n;n=sum;sum+=count;}
        for(const auto& k:keys)scratch[offsets[(k.morton>>shift)&255u]++]=k;
        keys.swap(scratch);
    }
}
// 126 triangles => <=378 unique vertices; fixed table below 37% load.
struct ClusterLocalRemap {
    struct Slot {std::uint32_t key=0,stamp=0;std::uint16_t value=0;};
    std::array<Slot,1024> slots{};
    std::uint32_t stamp=0,count=0;
    void Begin() noexcept {if(++stamp==0){for(auto& s:slots)s.stamp=0;stamp=1;}count=0;}
    bool FindOrInsert(std::uint32_t key,std::uint16_t& value) noexcept {
        std::uint32_t hash=key;
        hash^=hash>>16;hash*=0x7feb352du;hash^=hash>>15;
        std::size_t i=hash&1023u;
        while(slots[i].stamp==stamp){
            if(slots[i].key==key){value=slots[i].value;return false;}
            i=(i+1)&1023u;
        }
        value=static_cast<std::uint16_t>(count++);
        slots[i]={key,stamp,value};return true;
    }
};

struct ResidualSeedKey {
    std::uint32_t degree = 0;
    std::uint32_t spatialRank = 0;
    std::uint32_t triangle = 0;
};

struct ResidualSeedGreater {
    bool operator()(const ResidualSeedKey& a,const ResidualSeedKey& b) const noexcept {
        if (a.degree != b.degree) return a.degree > b.degree;
        if (a.spatialRank != b.spatialRank) return a.spatialRank > b.spatialRank;
        return a.triangle > b.triangle;
    }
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
    if (!source.jointIndices1.empty()) output.jointIndices1.push_back(source.jointIndices1[sourceIndex]);
    if (!source.jointWeights1.empty()) output.jointWeights1.push_back(source.jointWeights1[sourceIndex]);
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
    // Existing consumers opt in only once they can retain both sidecars.
    if ((!options.preserveSecondarySkinning &&
         (!source.jointIndices1.empty() || !source.jointWeights1.empty())) ||
        !ValidateMeshAttributeStreams(source))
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
        if(options.fastMortonBuilder&&order.size()>=256)StableMortonRadix(order);
        else std::stable_sort(order.begin(), order.end(), [](const TriangleKey& a, const TriangleKey& b) {
            return a.morton < b.morton;
        });
    }

    if(options.preserveSecondarySkinning) {
        output.jointInverseTransposeNormals=source.jointInverseTransposeNormals;
        output.dualQuaternionSkinning=source.dualQuaternionSkinning;
    }
    output.clusters.reserve((triangleCount + options.maxTrianglesPerCluster - 1) / options.maxTrianglesPerCluster);
    output.sourceTriangleIds.reserve(triangleCount);
    ClusterLocalRemap localRemap;
    if(options.fastMortonBuilder){
        output.indices.reserve(source.indices.size());
        output.vertices.reserve((std::min)(source.vertices.size(),source.indices.size()));
        if(!source.triangleMaterialIds.empty())output.triangleMaterialIds.reserve(triangleCount);
    }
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
        if(options.fastMortonBuilder)localRemap.Begin();else remap.reserve(count * 3);
        for (std::size_t n=0; n<count; ++n) {
            const std::uint32_t tri = order[first+n].triangle;
            output.sourceTriangleIds.push_back(tri);
            AppendTriangleAttributes(source, tri, output);
            for (int corner=0; corner<3; ++corner) {
                const std::uint32_t globalIndex = source.indices[tri*3 + corner];
                std::uint16_t localIndex = 0;
                bool inserted=false;
                if(options.fastMortonBuilder)inserted=localRemap.FindOrInsert(globalIndex,localIndex);
                else{
                    auto it=remap.find(globalIndex);
                    if(it==remap.end()){
                        if(remap.size()>=65535)return {ClusterBuildError::tooManyVertices,tri*3+corner};
                        localIndex=static_cast<std::uint16_t>(remap.size());
                        remap.emplace(globalIndex,localIndex);inserted=true;
                    }else localIndex=it->second;
                }
                if(inserted){
                    const MeshVertex& vertex = source.vertices[globalIndex];
                    output.vertices.push_back(vertex);
                    AppendVertexAttributes(source, globalIndex, output);
                    for (int axis=0; axis<3; ++axis) {
                        cluster.bounds.min[axis] = (std::min)(cluster.bounds.min[axis], vertex.position[axis]);
                        cluster.bounds.max[axis] = (std::max)(cluster.bounds.max[axis], vertex.position[axis]);
                    }
                }
                output.indices.push_back(localIndex);
            }
            const MeshVertex& a = source.vertices[source.indices[tri*3]];
            const MeshVertex& b = source.vertices[source.indices[tri*3+1]];
            const MeshVertex& c = source.vertices[source.indices[tri*3+2]];
            cluster.bounds.maxEdgeLength = (std::max)(cluster.bounds.maxEdgeLength,
                (std::max)({EdgeLength(a,b), EdgeLength(b,c), EdgeLength(c,a)}));
        }
        cluster.vertexCount = options.fastMortonBuilder?localRemap.count:static_cast<std::uint32_t>(remap.size());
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
    // Existing consumers opt in only once they can retain both sidecars.
    if ((!options.preserveSecondarySkinning &&
         (!source.jointIndices1.empty() || !source.jointWeights1.empty())) ||
        !ValidateMeshAttributeStreams(source))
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
    std::vector<std::uint32_t> groupGeneration(triangleCount, UINT32_MAX);

    // Choose each new group seed from the boundary of the *current residual
    // graph* rather than blindly taking the next Morton seed. Interior seeds
    // can punch holes through thin strips or grids, fragmenting the unassigned
    // remainder into tiny islands that no tail balancer can repair later.
    // A lazy min-heap keeps this O(E log V): lowest residual degree wins, then
    // the original Morton rank and triangle id provide deterministic spatial
    // tie-breaking.
    std::vector<std::uint32_t> residualDegree(triangleCount);
    std::priority_queue<
        ResidualSeedKey,std::vector<ResidualSeedKey>,ResidualSeedGreater>
        residualSeeds;
    for (std::uint32_t triangle = 0; triangle < triangleCount; ++triangle) {
        residualDegree[triangle] =
            static_cast<std::uint32_t>(adjacency[triangle].size());
        residualSeeds.push({
            residualDegree[triangle],spatialRank[triangle],triangle});
    }

    std::uint32_t assignedCount = 0;
    while (assignedCount < triangleCount) {
        while (!residualSeeds.empty()) {
            const auto& top = residualSeeds.top();
            if (assigned[top.triangle] ||
                top.degree != residualDegree[top.triangle]) {
                residualSeeds.pop();
                continue;
            }
            break;
        }
        if (residualSeeds.empty())
            return {ClusterBuildError::invalidOptions, 0};

        const auto seed = residualSeeds.top().triangle;
        residualSeeds.pop();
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

        std::vector<std::uint32_t> pending;
        std::vector<std::uint32_t> group;
        pending.push_back(seed);
        queuedGeneration[seed] = generation;
        const auto seedRank = spatialRank[seed];
        while (!pending.empty() && group.size() < targetTriangles) {
            // The cap is at most 126 triangles, so dynamically rescoring the
            // connected frontier is bounded. Prefer candidates that already
            // share the most edges with this group (compactness), then peel
            // from the residual boundary, then stay close to the seed's
            // Morton rank. This avoids FIFO wedges that can cut a 2D surface
            // into tiny residual islands.
            std::size_t bestPosition = pending.size();
            std::uint32_t bestShared = 0;
            std::uint32_t bestDegree = UINT32_MAX;
            std::uint32_t bestRankDistance = UINT32_MAX;
            std::uint32_t bestRank = UINT32_MAX;
            std::uint32_t bestTriangle = UINT32_MAX;
            for (std::size_t i = 0; i < pending.size(); ++i) {
                const auto candidate = pending[i];
                if (assigned[candidate]) continue;
                std::uint32_t shared = 0;
                for (const auto neighbor : adjacency[candidate])
                    if (groupGeneration[neighbor] == generation) ++shared;
                const auto rank = spatialRank[candidate];
                const auto rankDistance =
                    rank > seedRank ? rank - seedRank : seedRank - rank;
                if (bestPosition == pending.size() ||
                    shared > bestShared ||
                    (shared == bestShared &&
                     (residualDegree[candidate] < bestDegree ||
                      (residualDegree[candidate] == bestDegree &&
                       (rankDistance < bestRankDistance ||
                        (rankDistance == bestRankDistance &&
                         (rank < bestRank ||
                          (rank == bestRank && candidate < bestTriangle)))))))) {
                    bestPosition = i;
                    bestShared = shared;
                    bestDegree = residualDegree[candidate];
                    bestRankDistance = rankDistance;
                    bestRank = rank;
                    bestTriangle = candidate;
                }
            }
            if (bestPosition == pending.size()) break;
            const auto triangle = pending[bestPosition];
            pending[bestPosition] = pending.back();
            pending.pop_back();
            if (assigned[triangle]) continue;

            assigned[triangle] = true;
            groupGeneration[triangle] = generation;
            ++assignedCount;
            group.push_back(triangle);

            // Removing this triangle exposes more of the residual boundary.
            // Publish updated lazy-heap keys for each still-unassigned
            // neighbor before queueing it for connected growth.
            for (const auto neighbor : adjacency[triangle]) {
                if (!assigned[neighbor]) {
                    if (residualDegree[neighbor] > 0) --residualDegree[neighbor];
                    residualSeeds.push({
                        residualDegree[neighbor],spatialRank[neighbor],neighbor});
                    if (queuedGeneration[neighbor] != generation) {
                        queuedGeneration[neighbor] = generation;
                        pending.push_back(neighbor);
                    }
                }
            }
        }
        componentRemaining[component] -= static_cast<std::uint32_t>(group.size());
        std::sort(group.begin(), group.end());
        groups.push_back(std::move(group));
    }

    // Residual-boundary growth avoids most fragmentation, but a complex 2D
    // surface can still leave a tiny connected island between already-sealed
    // groups. First absorb a small group into an adjacent group when the union
    // fits the cap. Otherwise rebalance across that shared boundary by moving
    // donor triangles one at a time, only when both groups remain connected.
    if (groups.size() > 1) {
        std::vector<std::uint32_t> triangleGroup(triangleCount, UINT32_MAX);
        for (std::uint32_t groupIndex = 0; groupIndex < groups.size(); ++groupIndex)
            for (const auto triangle : groups[groupIndex])
                triangleGroup[triangle] = groupIndex;

        const auto groupConnectedWithout =
            [&](std::uint32_t groupIndex,std::uint32_t removed) {
                const auto& group = groups[groupIndex];
                if (group.size() <= 2) return true;
                std::uint32_t start = UINT32_MAX;
                for (const auto triangle : group)
                    if (triangle != removed) { start = triangle; break; }
                if (start == UINT32_MAX) return true;

                std::vector<std::uint32_t> pending{start};
                std::vector<std::uint32_t> visited;
                visited.reserve(group.size());
                while (!pending.empty()) {
                    const auto triangle = pending.back();
                    pending.pop_back();
                    if (triangle == removed ||
                        std::find(visited.begin(),visited.end(),triangle) !=
                            visited.end())
                        continue;
                    visited.push_back(triangle);
                    for (const auto neighbor : adjacency[triangle]) {
                        if (neighbor == removed ||
                            triangleGroup[neighbor] != groupIndex)
                            continue;
                        if (std::find(visited.begin(),visited.end(),neighbor) ==
                                visited.end() &&
                            std::find(pending.begin(),pending.end(),neighbor) ==
                                pending.end())
                            pending.push_back(neighbor);
                    }
                }
                return visited.size() + 1 == group.size();
            };

        const auto minimumUsefulFill =
            (options.maxTrianglesPerCluster + 1u) / 2u;
        bool changed = true;
        while (changed) {
            changed = false;
            for (std::uint32_t groupIndex = 0; groupIndex < groups.size();
                 ++groupIndex) {
                auto& sourceGroup = groups[groupIndex];
                if (sourceGroup.empty() ||
                    sourceGroup.size() >= minimumUsefulFill)
                    continue;

                std::map<std::uint32_t,std::uint32_t> sharedEdges;
                for (const auto triangle : sourceGroup)
                    for (const auto neighbor : adjacency[triangle]) {
                        const auto neighborGroup = triangleGroup[neighbor];
                        if (neighborGroup == UINT32_MAX ||
                            neighborGroup == groupIndex ||
                            groups[neighborGroup].empty())
                            continue;
                        ++sharedEdges[neighborGroup];
                    }
                if (sharedEdges.empty()) continue;

                std::uint32_t targetGroup = UINT32_MAX;
                std::uint32_t targetSharedEdges = 0;
                std::size_t targetSize = 0;
                for (const auto& [candidateGroup,shared] : sharedEdges) {
                    const auto candidateSize = groups[candidateGroup].size();
                    if (targetGroup == UINT32_MAX ||
                        shared > targetSharedEdges ||
                        (shared == targetSharedEdges &&
                         (candidateSize > targetSize ||
                          (candidateSize == targetSize &&
                           candidateGroup < targetGroup)))) {
                        targetGroup = candidateGroup;
                        targetSharedEdges = shared;
                        targetSize = candidateSize;
                    }
                }
                if (targetGroup == UINT32_MAX) continue;

                auto& target = groups[targetGroup];
                if (sourceGroup.size() + target.size() <=
                    options.maxTrianglesPerCluster) {
                    target.insert(
                        target.end(),sourceGroup.begin(),sourceGroup.end());
                    std::sort(target.begin(),target.end());
                    for (const auto triangle : sourceGroup)
                        triangleGroup[triangle] = targetGroup;
                    sourceGroup.clear();
                    changed = true;
                    break;
                }

                bool transferredAny = false;
                while (sourceGroup.size() < minimumUsefulFill) {
                    std::uint32_t donorGroup = UINT32_MAX;
                    std::uint32_t transfer = UINT32_MAX;
                    std::uint32_t transferSharedEdges = 0;
                    std::size_t donorSize = 0;
                    std::uint32_t transferRank = UINT32_MAX;

                    // Re-evaluate every adjacent donor after each move. The
                    // small group can therefore grow around articulation
                    // points instead of depending on one full neighbor.
                    for (const auto sourceTriangle : sourceGroup)
                        for (const auto neighbor : adjacency[sourceTriangle]) {
                            const auto candidateGroup = triangleGroup[neighbor];
                            if (candidateGroup == UINT32_MAX ||
                                candidateGroup == groupIndex ||
                                groups[candidateGroup].size() <=
                                    minimumUsefulFill)
                                continue;

                            std::uint32_t sharedWithSource = 0;
                            for (const auto candidateNeighbor :
                                 adjacency[neighbor])
                                if (triangleGroup[candidateNeighbor] ==
                                    groupIndex)
                                    ++sharedWithSource;
                            if (sharedWithSource == 0 ||
                                !groupConnectedWithout(candidateGroup,neighbor))
                                continue;

                            const auto candidateSize =
                                groups[candidateGroup].size();
                            const auto rank = spatialRank[neighbor];
                            if (transfer == UINT32_MAX ||
                                sharedWithSource > transferSharedEdges ||
                                (sharedWithSource == transferSharedEdges &&
                                 (candidateSize > donorSize ||
                                  (candidateSize == donorSize &&
                                   (rank < transferRank ||
                                    (rank == transferRank &&
                                     (candidateGroup < donorGroup ||
                                      (candidateGroup == donorGroup &&
                                       neighbor < transfer)))))))) {
                                donorGroup = candidateGroup;
                                transfer = neighbor;
                                transferSharedEdges = sharedWithSource;
                                donorSize = candidateSize;
                                transferRank = rank;
                            }
                        }

                    if (transfer == UINT32_MAX) break;
                    auto& donor = groups[donorGroup];
                    donor.erase(std::find(donor.begin(),donor.end(),transfer));
                    sourceGroup.push_back(transfer);
                    triangleGroup[transfer] = groupIndex;
                    transferredAny = true;
                }
                if (transferredAny) {
                    std::sort(sourceGroup.begin(),sourceGroup.end());
                    changed = true;
                    break;
                }
            }
        }
        groups.erase(
            std::remove_if(groups.begin(),groups.end(),
                           [](const auto& group){ return group.empty(); }),
            groups.end());
    }

    ClusteredMesh candidate;
    if(options.preserveSecondarySkinning) {
        candidate.jointInverseTransposeNormals=source.jointInverseTransposeNormals;
        candidate.dualQuaternionSkinning=source.dualQuaternionSkinning;
    }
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

bool ValidateClusterSkinningAgainstMesh(const MeshData& source,
                                        const ClusteredMesh& geometry) noexcept {
    if(source.indices.size()%3!=0 || !ValidateMeshAttributeStreams(source)) return false;
    const auto aligned=[&](std::size_t count,bool present) {
        return count==(present?geometry.vertices.size():0u);
    };
    if(!aligned(geometry.jointIndices.size(),!source.jointIndices.empty()) ||
       !aligned(geometry.jointWeights.size(),!source.jointWeights.empty()) ||
       !aligned(geometry.jointIndices1.size(),!source.jointIndices1.empty()) ||
       !aligned(geometry.jointWeights1.size(),!source.jointWeights1.empty()) ||
       geometry.jointInverseTransposeNormals!=source.jointInverseTransposeNormals ||
       geometry.dualQuaternionSkinning!=source.dualQuaternionSkinning) return false;
    for(const auto& cluster:geometry.clusters) {
        if(cluster.indexCount!=static_cast<std::size_t>(cluster.triangleCount)*3 ||
           cluster.vertexOffset>geometry.vertices.size() ||
           cluster.vertexCount>geometry.vertices.size()-cluster.vertexOffset ||
           cluster.indexOffset>geometry.indices.size() ||
           cluster.indexCount>geometry.indices.size()-cluster.indexOffset ||
           cluster.sourceTriangleOffset>geometry.sourceTriangleIds.size() ||
           cluster.triangleCount>geometry.sourceTriangleIds.size()-cluster.sourceTriangleOffset) return false;
        for(std::size_t i=0;i<cluster.triangleCount;++i) {
            const auto triangle=geometry.sourceTriangleIds[cluster.sourceTriangleOffset+i];
            if(triangle>=source.indices.size()/3) return false;
            for(std::size_t corner=0;corner<3;++corner) {
                const auto src=source.indices[static_cast<std::size_t>(triangle)*3+corner];
                const auto local=geometry.indices[static_cast<std::size_t>(cluster.indexOffset)+3*i+corner];
                if(src>=source.vertices.size() || local>=cluster.vertexCount) return false;
                const auto dst=static_cast<std::size_t>(cluster.vertexOffset)+local;
                if(!source.jointIndices.empty() &&
                   (geometry.jointIndices[dst]!=source.jointIndices[src] ||
                    geometry.jointWeights[dst]!=source.jointWeights[src])) return false;
                if(!source.jointIndices1.empty() &&
                   (geometry.jointIndices1[dst]!=source.jointIndices1[src] ||
                    geometry.jointWeights1[dst]!=source.jointWeights1[src])) return false;
            }
        }
    }
    return true;
}

} // namespace black::mesh
