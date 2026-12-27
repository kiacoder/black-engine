#pragma once

#include "mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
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

// Row-vector world transform with its coefficients hoisted out of the vertex
// loop. The storage order is [x row, y row, z row, translation], matching the
// renderer's existing world.at(row,column) expressions. Coefficients unused
// by that transform are deliberately ignored, as they were by the old loop.
struct MeshTransformV1 {
    std::array<float,12> coefficients{};
    static bool FromMat4(const math::Mat4& world,MeshTransformV1& output) noexcept {
        const std::array<float,12> coefficients={
            world.at(0,0),world.at(1,0),world.at(2,0),world.at(3,0),
            world.at(0,1),world.at(1,1),world.at(2,1),world.at(3,1),
            world.at(0,2),world.at(1,2),world.at(2,2),world.at(3,2)};
        for(float value:coefficients)if(!std::isfinite(value))return false;
        output.coefficients=coefficients;
        return true;
    }
};

namespace mesh_transform_detail {
inline void TransformPositionV1(const MeshVertex& input,const std::array<float,12>& m,
                                float* output) noexcept {
    const float x=input.position[0],y=input.position[1],z=input.position[2];
    output[0]=x*m[0]+y*m[1]+z*m[2]+m[3];
    output[1]=x*m[4]+y*m[5]+z*m[6]+m[7];
    output[2]=x*m[8]+y*m[9]+z*m[10]+m[11];
}

template<bool CopyAttributes,bool TrackDirty>
inline void TransformMeshVerticesV1Impl(const MeshData& source,const MeshTransformV1& transform,
                                        std::span<MeshVertex> output,std::uint32_t base,
                                        std::vector<std::uint32_t>* dirty) {
    const auto* input=source.vertices.data();
    auto* destination=output.data();
    const auto& m=transform.coefficients;
    const std::size_t count=source.vertices.size();
    for(std::size_t i=0;i<count;++i) {
        if constexpr(CopyAttributes)destination[i]=input[i];
        TransformPositionV1(input[i],m,destination[i].position);
        if constexpr(TrackDirty)dirty->push_back(base+static_cast<std::uint32_t>(i));
    }
}
} // namespace mesh_transform_detail

// Transform into an exactly sized destination span. The float expressions and
// their order match the renderer's original per-vertex loops. Initial builds
// copy the complete vertex; incremental refits can preserve destination colors
// and other attributes. Optional dirty indices are appended, not cleared.
// Source positions must already satisfy the scene/cluster finite-value contract.
inline bool TransformMeshVerticesV1(const MeshData& source,const MeshTransformV1& transform,
                                    std::span<MeshVertex> output,std::uint32_t base=0,
                                    std::vector<std::uint32_t>* dirty=nullptr,
                                    bool copyAttributes=true) {
    if(output.size()!=source.vertices.size())return false;
    for(float value:transform.coefficients)if(!std::isfinite(value))return false;
    if(dirty) {
        if(source.vertices.size()>dirty->max_size()-dirty->size()||
           static_cast<std::uint64_t>(source.vertices.size())>
               static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max())-base+1)
            return false;
        const auto required=dirty->size()+source.vertices.size();
        if(required>dirty->capacity()) {
            // Reserve before touching output, but grow geometrically. Exact
            // reserve on every batch would repeatedly copy all prior dirty
            // indices when editing many small objects in one frame.
            const auto capacity=dirty->capacity();
            const auto growth=std::min(capacity,dirty->max_size()-capacity);
            dirty->reserve(std::max(required,capacity+growth));
        }
        if(copyAttributes)mesh_transform_detail::TransformMeshVerticesV1Impl<true,true>(
            source,transform,output,base,dirty);
        else mesh_transform_detail::TransformMeshVerticesV1Impl<false,true>(
            source,transform,output,base,dirty);
    }else if(copyAttributes) {
        mesh_transform_detail::TransformMeshVerticesV1Impl<true,false>(
            source,transform,output,base,nullptr);
    }else {
        mesh_transform_detail::TransformMeshVerticesV1Impl<false,false>(
            source,transform,output,base,nullptr);
    }
    return true;
}

// Append-transform variant for initial GPU-scene construction. It retains the
// established reserve/push_back allocation behavior instead of value-
// initializing a resize destination that is immediately overwritten.
inline bool TransformMeshVerticesV1Append(const MeshData& source,
                                          const MeshTransformV1& transform,
                                          std::vector<MeshVertex>& output) {
    if(source.vertices.size()>std::numeric_limits<std::size_t>::max()-output.size())return false;
    for(float value:transform.coefficients)if(!std::isfinite(value))return false;
    if(output.capacity()-output.size()<source.vertices.size())
        output.reserve(output.size()+source.vertices.size());
    const auto& m=transform.coefficients;
    for(const auto& input:source.vertices) {
        MeshVertex vertex=input;
        mesh_transform_detail::TransformPositionV1(input,m,vertex.position);
        output.push_back(vertex);
    }
    return true;
}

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
