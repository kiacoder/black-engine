#pragma once

#include "mesh.h"

#include <cstdint>
#include <string>
#include <vector>

namespace black::mesh {

struct ClusterBuildOptions {
    // 64 is a deliberately conservative first-spike default. The upper
    // limit of 126 bounds per-cluster work; local uint16 indices can address
    // up to 65,535 unique vertices, though this builder emits at most 3*T.
    std::uint32_t maxTrianglesPerCluster = 64;
    bool spatialSort = true;
    bool fastMortonBuilder = false; // BEP004 exact stable order and bounded remap
    // Opt in only at a consumer that understands both skinning sidecar pairs.
    // Legacy GPU/BSX/LOD consumers remain fail-closed until migrated.
    bool preserveSecondarySkinning = false;
};

struct ClusterBounds {
    float min[3]{};
    float max[3]{};
    float sphereCenter[3]{};
    float sphereRadius = 0.0f;
    float maxEdgeLength = 0.0f;
    // This builder is lossless: no simplification has occurred, so its
    // geometric approximation error is exactly zero, not an estimate.
    float geometricError = 0.0f;
};

struct MeshCluster {
    std::uint32_t vertexOffset = 0;
    std::uint32_t vertexCount = 0;
    std::uint32_t indexOffset = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t sourceTriangleOffset = 0;
    std::uint32_t triangleCount = 0;
    ClusterBounds bounds{};
};

struct ClusteredMesh {
    std::vector<MeshVertex> vertices;
    // Optional attribute streams remain aligned 1:1 with vertices when present.
    std::vector<MeshNormal> normals;
    std::vector<MeshTangent> tangents;
    std::vector<MeshTexcoord> texcoords0;
    std::vector<MeshJointIndices> jointIndices;
    std::vector<MeshJointWeights> jointWeights;
    // Cluster-local indices; each value addresses [cluster.vertexOffset,
    // cluster.vertexOffset + cluster.vertexCount).
    std::vector<std::uint16_t> indices;
    std::vector<std::uint32_t> sourceTriangleIds;
    // Optional per-triangle material IDs stay aligned with sourceTriangleIds.
    std::vector<std::uint32_t> triangleMaterialIds;
    std::vector<MeshCluster> clusters;
    // Appended sidecars keep the established local vertex and cluster ABI.
    std::vector<MeshJointIndices> jointIndices1;
    std::vector<MeshJointWeights> jointWeights1;
    bool jointInverseTransposeNormals = false;
    bool dualQuaternionSkinning = false;
    bool RequiresExtendedSkinning() const noexcept {
        return !jointIndices1.empty() || !jointWeights1.empty() ||
               jointInverseTransposeNormals || dualQuaternionSkinning;
    }
};

// CPU extended-skinning consumers verify the exact per-corner correspondence
// before accepting a clustered representation. Does not imply GPU support.
bool ValidateClusterSkinningAgainstMesh(const MeshData& source,
                                        const ClusteredMesh& geometry) noexcept;

enum class ClusterBuildError {
    none,
    invalidOptions,
    emptyMesh,
    incompleteTriangleList,
    indexOutOfRange,
    nonFinitePosition,
    invalidAttributeData,
    tooManyVertices,
    tooManyIndices,
    nonManifoldEdge,
};

struct ClusterBuildResult {
    ClusterBuildError error = ClusterBuildError::none;
    std::uint32_t offendingIndex = 0;
    explicit operator bool() const noexcept { return error == ClusterBuildError::none; }
};

// Deterministic lossless spatial partitioning spike:
// 1) Morton-sort triangle centroids in the mesh AABB,
// 2) group adjacent triangles into bounded clusters,
// 3) remap each cluster to uint16 local vertex indices,
// 4) calculate conservative bounds and scale metrics.
// It does not simplify geometry or claim a nonzero LOD error.
ClusterBuildResult BuildClusters(
    const MeshData& source,
    ClusteredMesh& output,
    const ClusterBuildOptions& options = {});


// Deterministic topology-aware alternative to Morton grouping. Each emitted
// cluster is edge-connected, bounded by maxTrianglesPerCluster, lossless, and
// uses the same local-index/bounds contract as BuildClusters. Non-manifold
// source edges are rejected rather than creating ambiguous adjacency.
ClusterBuildResult BuildConnectedClusters(
    const MeshData& source,
    ClusteredMesh& output,
    const ClusterBuildOptions& options = {},
    const std::vector<std::uint32_t>* triangleRegionIds = nullptr);

const char* ClusterBuildErrorMessage(ClusterBuildError error) noexcept;

} // namespace black::mesh
