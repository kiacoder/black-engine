#include "black_mesh_clusters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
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

const char* ClusterBuildErrorMessage(ClusterBuildError error) noexcept {
    switch (error) {
    case ClusterBuildError::none: return "No error";
    case ClusterBuildError::invalidOptions: return "Cluster triangle limit must be in [1,126]";
    case ClusterBuildError::emptyMesh: return "Mesh must contain vertices and indices";
    case ClusterBuildError::incompleteTriangleList: return "Index count must be divisible by three";
    case ClusterBuildError::indexOutOfRange: return "Triangle references a vertex outside the source mesh";
    case ClusterBuildError::nonFinitePosition: return "Vertex position contains NaN or infinity";
    case ClusterBuildError::tooManyVertices: return "Mesh exceeds the 32-bit vertex/offset limit";
    case ClusterBuildError::tooManyIndices: return "Mesh exceeds the 32-bit index/offset limit";
    }
    return "Unknown cluster build error";
}

} // namespace black::mesh
