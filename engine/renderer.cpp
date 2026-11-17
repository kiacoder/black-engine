#include "renderer.h"
#include "frame_graph.h"
#include "transient_texture_allocator.h"
#include "black_mesh_clusters.h"
#include "black_mesh_culling.h"
#include "black_mesh_gpu_lod.h"
#include "black_mesh_lod_runtime.h"
#if !defined(BLACK_PLATFORM_WASM)
#include "env.h"
#endif
#include "shaders/black_mesh_topdown_sources.h"

#include "frame_arena.h"
#include "mesh.h"
#include "rhi/rhi_capabilities.h"
#include "rhi/rhi_device.h"

#if !defined(BLACK_PLATFORM_WASM)
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <limits>
#include <map>
#include <iostream>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace black {

// The renderer is backend-agnostic: it speaks only the frozen RHI contract
// (engine/rhi/rhi_device.h). All D3D12-specific knowledge lives in the
// backend (engine/rhi/rhi_d3d12.cpp). Scene reconciliation, mesh caching and
// the revision check are renderer policy; resource lifetime and GPU sync are
// device contract (fence-safe deferred destruction).
struct Renderer::Impl {
    struct MeshGpu {
        rhi::BufferHandle vertices{};
        rhi::BufferHandle indices{};
        std::uint32_t indexCount = 0;
    };
    struct MeshCacheEntry {
        std::weak_ptr<const MeshData> owner;
        MeshGpu gpu;
    };
    struct GpuClusterCullInput {
        float boundsMin[4]{};
        float boundsMax[4]{};
        std::uint32_t draw[4]{};
    };
    static_assert(std::is_standard_layout_v<GpuClusterCullInput>);
    static_assert(sizeof(GpuClusterCullInput) == 48);
    static_assert(offsetof(GpuClusterCullInput, boundsMin) == 0);
    static_assert(offsetof(GpuClusterCullInput, boundsMax) == 16);
    static_assert(offsetof(GpuClusterCullInput, draw) == 32);
    static_assert((sizeof(GpuClusterCullInput) % 16) == 0);
    struct GpuHierarchyNodeInput {
        float boundsMin[4]{};
        float boundsMax[4]{};
        std::uint32_t meta[4]{}; // parent, level, packed node index, first child reference
        std::uint32_t children[4]{}; // child count, reserved
    };
    static_assert(std::is_standard_layout_v<GpuHierarchyNodeInput>);
    static_assert(sizeof(GpuHierarchyNodeInput) == 64);
    static_assert(offsetof(GpuHierarchyNodeInput, boundsMin) == 0);
    static_assert(offsetof(GpuHierarchyNodeInput, boundsMax) == 16);
    static_assert(offsetof(GpuHierarchyNodeInput, meta) == 32);
    static_assert(offsetof(GpuHierarchyNodeInput, children) == 48);
    static_assert((sizeof(GpuHierarchyNodeInput) % 16) == 0);
    struct GpuHierarchyChildRef {
        std::uint32_t index = 0;
        std::uint32_t kind = 0; // 0 = cluster, 1 = hierarchy node
    };
    static_assert(std::is_standard_layout_v<GpuHierarchyChildRef>);
    static_assert(sizeof(GpuHierarchyChildRef) == 8);
    static_assert(offsetof(GpuHierarchyChildRef, index) == 0);
    static_assert(offsetof(GpuHierarchyChildRef, kind) == 4);
    // GPU LOD atlas node record (64 bytes). Node bounds/error are transformed
    // from local space when an entity transform changes, so selection needs only camera parameters:
    //   boundsMin: xyz world AABB min, w = world sphere center x
    //   boundsMax: xyz world AABB max, w = world sphere center y
    //   misc:      world sphere center z, world radius, cumulative error
    //              (world-scaled), unused
    //   meta:      packedParent, firstChildRef, childCount, nextFrontierCapacity
    struct GpuLodNodeInput {
        float boundsMin[4]{};
        float boundsMax[4]{};
        float misc[4]{};
        std::uint32_t meta[4]{};
    };
    static_assert(std::is_standard_layout_v<GpuLodNodeInput>);
    static_assert(sizeof(GpuLodNodeInput) == 64);
    static_assert(offsetof(GpuLodNodeInput, boundsMin) == 0);
    static_assert(offsetof(GpuLodNodeInput, boundsMax) == 16);
    static_assert(offsetof(GpuLodNodeInput, misc) == 32);
    static_assert(offsetof(GpuLodNodeInput, meta) == 48);
    static_assert((sizeof(GpuLodNodeInput) % 16) == 0);

    static constexpr std::uint32_t kMaxLodViews =
        1u + static_cast<std::uint32_t>(Renderer::kMaxAdditionalLodViews);
    static constexpr std::size_t kLodParamVec4Count =
        1u + static_cast<std::size_t>(kMaxLodViews) * 2u;
    static constexpr std::size_t kLodParamFloatCount = kLodParamVec4Count * 4u;
    struct LodViewState {
        math::Vec3 cameraPosition{};
        float projectionScale = 0.0f;
        float nearPlane = 0.0f;
    };

    // Immutable atlas payload shared by entities that reference the exact same
    // MeshData owner and therefore build the same deterministic LOD topology.
    // Only local-space geometry + child references live here; all world-space
    // bounds, frontier/counter state and draw outputs remain per entity.
    struct SharedLodAtlasGeometry {
        std::shared_ptr<const MeshData> sourceMesh;
        rhi::BufferHandle vertices{};
        rhi::BufferHandle indices{};
        rhi::BufferHandle childRefBuffer{};
        // Immutable CPU mirrors are shared alongside the immutable GPU payload.
        // Per-instance atlases keep only transformed world records and mutable
        // traversal/output state.
        std::vector<GpuLodNodeInput> localNodeInputs;
        std::vector<GpuClusterCullInput> localClusterInputs;
        std::vector<GpuHierarchyChildRef> childRefs;
        std::vector<std::uint32_t> clusterTriangleCounts;
        std::vector<std::uint64_t> clusterSourceTriangleOffsets;
        std::vector<std::uint32_t> clusterSourceTriangleIds;
        std::vector<std::uint32_t> rootNodes;
        std::vector<std::uint32_t> levelCounts;
        std::uint64_t immutableBytes = 0;
        std::uint64_t cpuImmutableBytes = 0;
        std::uint32_t vertexCount = 0;
        std::uint32_t indexCount = 0;
        std::uint32_t childRefCount = 0;
        std::uint32_t clusterCount = 0;
        std::uint32_t nodeCount = 0;
        std::uint32_t baseClusterCount = 0;
        float refineThresholdPixels = 0.0f;
    };

    // Per-entity persistent multi-resolution cluster atlas. Geometry and
    // local-space bounds are built once per batch lifetime. Entity transforms
    // update only compact world-space node/cluster bounds records; per-frame
    // LOD selection happens entirely on the GPU.
    struct BatchLodAtlas {
        std::shared_ptr<SharedLodAtlasGeometry> sharedGeometry;
        rhi::BufferHandle vertices{};
        rhi::BufferHandle indices{};
        rhi::BufferHandle clusterBuffer{};
        rhi::BufferHandle nodeBuffer{};
        rhi::BufferHandle childRefBuffer{};
        std::vector<rhi::BufferHandle> frontierBuffers;
        std::vector<std::uint32_t> levelCounts;
        rhi::BufferHandle selectedClustersBuffer{};
        rhi::BufferHandle argsBuffer{};
        rhi::BufferHandle drawCountBuffer{};
        rhi::BufferHandle dispatchArgsBuffer{};
        rhi::BufferHandle paramsBuffer{};
        rhi::BufferHandle frustumBuffer{};
        rhi::BufferHandle readbackBuffer{};
        // CPU-side build scratch plus per-instance transformed records.
        // Immutable scratch is moved into sharedGeometry once the atlas payload
        // is published; only world-space records remain resident per entity.
        std::vector<GpuLodNodeInput> localNodeInputs;
        std::vector<GpuLodNodeInput> nodeInputs;
        std::vector<GpuClusterCullInput> localClusterInputs;
        std::vector<GpuClusterCullInput> clusterInputs;
        std::vector<GpuHierarchyChildRef> childRefs;
        std::vector<std::uint32_t> clusterTriangleCounts;
        // Flat CSR ancestry for the CPU oracle. Offsets has clusterCount + 1
        // entries; this avoids one heap allocation/vector object per cluster.
        std::vector<std::uint64_t> clusterSourceTriangleOffsets;
        std::vector<std::uint32_t> clusterSourceTriangleIds;
        std::vector<std::uint32_t> rootNodes;
        math::Mat4 world = math::Identity();
        std::uint32_t clusterCount = 0;
        std::uint32_t nodeCount = 0;
        std::uint32_t baseClusterCount = 0;
        std::uint32_t lastSelectedClusters = 0;
        std::uint64_t lastSelectedTriangles = 0;
        float refineThresholdPixels = 2.0f;
        bool ready = false;
        bool oracleValidated = false;
    };
    struct GeometryBatch {
        EntityHandle entity;
        MeshGpu mesh;
        MeshGpu activeMesh;
        MeshGpu lodMesh;
        std::shared_ptr<const MeshData> sourceMesh;
        std::shared_ptr<const MeshData> activeCpuMesh;
        std::unique_ptr<mesh::BlackMeshLodRuntime> lodRuntime;
        std::unique_ptr<BatchLodAtlas> lodAtlas;
        bool blackMeshLodEnabled = false;
        bool atlasDriven = false;
        math::Mat4 world = math::Identity();
    };

    struct GpuDrivenScene {
        MeshGpu mesh;
        mesh::ClusteredMesh clustered;
        mesh::ClusterHierarchy hierarchy;
        rhi::BufferHandle clusterBuffer{};
        rhi::BufferHandle hierarchyBuffer{};
        rhi::BufferHandle hierarchyChildrenBuffer{};
        std::vector<rhi::BufferHandle> hierarchyFrontierBuffers;
        std::vector<std::uint32_t> hierarchyLevelCounts;
        rhi::BufferHandle visibleClustersBuffer{};
        rhi::BufferHandle nodeVisibilityBuffer{};
        rhi::BufferHandle frustumBuffer{};
        rhi::BufferHandle argumentsBuffer{};
        rhi::BufferHandle dispatchArgsBuffer{};
        rhi::BufferHandle drawCountBuffer{};
        rhi::BufferHandle readbackBuffer{};
        rhi::BufferHandle nodeReadbackBuffer{};
        std::uint64_t sceneRevision = 0;
        std::uint64_t geometryRevision = 0;
        std::uint32_t clusterCount = 0;
        std::uint32_t fanout = 4;
        std::uint32_t lastVisibleCount = 0;
        std::uint32_t lastVisibleNodeCount = 0;
        std::uint32_t lastVisitedNodeCount = 0;
        std::uint32_t rootNodeIndex = UINT32_MAX;
        std::uint32_t rootClusterIndex = UINT32_MAX;
        bool ready = false;
        bool oracleValidated = false;
    };

    std::unique_ptr<rhi::IDevice> device;
    TransientTextureAllocator transientTextures;
    bool offscreenFrameGraphEnabled = false;
    rhi::SwapChainHandle swapChain;
    rhi::TextureHandle depth;
    rhi::ShaderHandle vertexShader;
    rhi::ShaderHandle pixelShader;
    rhi::ShaderHandle computeShader;
    rhi::ShaderHandle hierarchyComputeShader;
    rhi::ShaderHandle leafComputeShader;
    rhi::ShaderHandle dispatchArgsComputeShader;
    rhi::ShaderHandle lodSelectComputeShader;
    rhi::PipelineHandle pipeline;
    rhi::ComputePipelineHandle computePipeline;
    rhi::ComputePipelineHandle hierarchyComputePipeline;
    rhi::ComputePipelineHandle leafComputePipeline;
    rhi::ComputePipelineHandle dispatchArgsComputePipeline;
    rhi::ComputePipelineHandle lodSelectComputePipeline;
    GpuDrivenScene gpuDrivenScene;
    bool gpuDrivenSupported = false;
    using OwnerMap = std::map<std::shared_ptr<const MeshData>, MeshGpu,
                              std::owner_less<std::shared_ptr<const MeshData>>>;
    std::vector<MeshCacheEntry> meshCache;
    std::vector<std::weak_ptr<SharedLodAtlasGeometry>> sharedLodGeometryCache_;
    std::vector<GeometryBatch> geometryBatches;
    const Scene* renderedSceneIdentity_ = nullptr;
    std::uint64_t renderedSceneRevision = 0;
    std::uint64_t renderedStructureRevision = 0;
    std::uint64_t renderedMeshRevision = 0;
    std::uint64_t renderedLodRevision = 0;
    std::uint64_t renderGeometryRevision_ = 1;
    std::uint64_t renderedTransformRevision = 0;
    // Map of entity slot index -> index inside geometryBatches_ for O(dirty) refresh (§4.16).
    std::vector<std::uint32_t> entityToBatch_;
    std::vector<std::uint32_t> dirtyEntityScratch_;
    struct InstancedRun {
        MeshGpu mesh;
        std::uint32_t firstInstance;
        std::uint32_t count;
    };
    static constexpr std::size_t kInstanceRingSlots = 3;
    std::vector<InstancedRun> cachedInstancedRuns_;
    std::size_t cachedValidInstanceCount_ = 0;
    math::Mat4 cachedViewProj_ = math::Identity();
    FrameArena frameArena_;
    std::array<rhi::BufferHandle, kInstanceRingSlots> instanceRingBuffers_{};
    std::array<std::size_t, kInstanceRingSlots> instanceRingCapacities_{};
    std::array<std::uint64_t, kInstanceRingSlots> instanceRingFenceValues_{};
    std::array<std::uint64_t, kInstanceRingSlots> instanceRingStructureRevisions_{};
    std::array<std::uint64_t, kInstanceRingSlots> instanceRingMeshRevisions_{};
    std::array<std::uint64_t, kInstanceRingSlots> instanceRingTransformRevisions_{};
    std::array<std::uint64_t, kInstanceRingSlots> instanceRingViewRevisions_{};
    std::array<bool, kInstanceRingSlots> instanceRingInitialized_{};
    std::array<std::vector<std::uint8_t>, kInstanceRingSlots> instanceRingDirtyMasks_{};
    std::uint64_t viewProjectionRevision_ = 0;
    std::size_t instanceRingCursor_ = 0;
    bool instanceBufferDirty_ = true;
    bool instanceFullUploadNeeded_ = true;
    std::uint64_t frameSerial_ = 0;
    RendererDiagnostics frameDiagnostics_{};
    std::uint32_t directDrawCalls_ = 0;
    std::uint32_t instancedDrawCalls_ = 0;
    std::uint32_t gpuIndirectDrawCalls_ = 0;
    std::uint32_t blackMeshLodEntities_ = 0;
    std::uint32_t blackMeshLodSourceLeaves_ = 0;
    std::uint32_t blackMeshLodSimplifiedGroups_ = 0;
    std::uint64_t blackMeshLodSourceTriangles_ = 0;
    std::uint64_t blackMeshLodSelectedTriangles_ = 0;
    std::uint32_t blackMeshLodAtlasBuilds_ = 0;
    std::uint32_t blackMeshLodAtlasTransformUpdates_ = 0;
    std::uint32_t blackMeshLodSharedGeometryBuilds_ = 0;
    std::uint32_t blackMeshLodSharedGeometryReuseHits_ = 0;
    std::uint64_t blackMeshLodSharedGeometryResidentBytes_ = 0;
    std::uint64_t blackMeshLodSharedGeometryUploadBytesAvoided_ = 0;
    std::uint64_t blackMeshLodSharedCpuResidentBytes_ = 0;
    std::uint64_t blackMeshLodSharedCpuBytesAvoided_ = 0;
    std::uint64_t instancesSubmitted_ = 0;
    std::uint64_t bufferUpdateBytes_ = 0;
    std::uint64_t gpuIndirectRecordCpuNanoseconds_ = 0;
    std::uint32_t sceneReconciliations_ = 0;
    std::uint32_t transformRefreshes_ = 0;
    std::size_t frameArenaHighWaterBytes_ = 0;
    // Last transform/LOD-view revisions covered by an atlas oracle validation.
    std::uint64_t atlasValidationTransformRevision = 0;
    std::uint64_t atlasValidationLodViewRevision = 0;

    math::Mat4 view = math::Identity();
    math::Mat4 projection = math::Identity();
    std::array<RendererLodView, Renderer::kMaxAdditionalLodViews> additionalLodViews{};
    std::size_t additionalLodViewCount = 0;
    std::uint64_t lodViewRevision = 0;
    std::string gpuHint; // v1.4 adapter hint, applied at Initialize
    rhi::ApiVersion d3dGeneration = {12, 0}; // v1.5 D3D generation selector
    bool vsync = true; // v1.5 vsync preference, applied at Initialize
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::string adapterName = "Unknown adapter";
    mutable std::string lastError; // written by const Fail (errors are data)
    bool initialized = false;

    // Canonical engine shading sources, one per backend-ingested language
    // (IDevice::ShaderLanguage). Same transform semantics on every backend:
    // the engine uploads a row-major 64-byte WVP block and the draw draws
    // colored triangles with depth-test LESS.
    struct ShaderSource {
        std::string_view language;
        const char* vertex;
        const char* pixel;
        const char* compute;
        const char* computeHierarchy;
        const char* computeLeaf;
        const char* computeDispatchArgs;
        const char* computeLodSelect;
    };
    static constexpr char kHlslVertex[] = R"(
struct VertexInput {
    float3 position : POSITION;
    float3 color : COLOR;
    float4 instRow0 : INSTANCE_WVP0;
    float4 instRow1 : INSTANCE_WVP1;
    float4 instRow2 : INSTANCE_WVP2;
    float4 instRow3 : INSTANCE_WVP3;
};
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    bool hasInstance = (input.instRow3.w != 0.0f) || (input.instRow0.x != 0.0f) ||
                       (input.instRow1.y != 0.0f) || (input.instRow2.z != 0.0f);
    float4x4 wvp = hasInstance
        ? float4x4(input.instRow0, input.instRow1, input.instRow2, input.instRow3)
        : worldViewProjection;
    output.position = mul(float4(input.position, 1.0), wvp);
    output.color = input.color;
    return output;
}
float4 PSMain(PixelInput input) : SV_TARGET {
    return float4(input.color, 1.0);
}
)";
    static constexpr char kHlslPixel[] = R"(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
float4 PSMain(PixelInput input) : SV_TARGET {
    return float4(input.color, 1.0);
}
)";
    static constexpr char kHlslCompute[] = R"(// Black-Mesh: conservative GPU hierarchy + leaf frustum culling.
struct ClusterCullInput { float4 boundsMin; float4 boundsMax; uint4 draw; };
struct HierarchyNodeInput { float4 boundsMin; float4 boundsMax; uint4 meta; };
struct DrawIndexedArgs { uint indexCountPerInstance; uint instanceCount; uint firstIndex; int vertexOffset; uint firstInstance; };
StructuredBuffer<ClusterCullInput> clusters : register(t0);
StructuredBuffer<float4> frustumPlanes : register(t1);
StructuredBuffer<uint> params : register(t2);
StructuredBuffer<HierarchyNodeInput> hierarchyNodes : register(t3);
RWStructuredBuffer<DrawIndexedArgs> args : register(u0);
bool IntersectsFrustum(float3 boundsMin, float3 boundsMax) {
    [unroll] for (uint p = 0; p < 6; ++p) {
        float3 positive = float3(
            frustumPlanes[p].x >= 0.0 ? boundsMax.x : boundsMin.x,
            frustumPlanes[p].y >= 0.0 ? boundsMax.y : boundsMin.y,
            frustumPlanes[p].z >= 0.0 ? boundsMax.z : boundsMin.z);
        if (dot(frustumPlanes[p].xyz, positive) + frustumPlanes[p].w < 0.0) return false;
    }
    return true;
}
[numthreads(64, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint id = dispatchId.x;
    if (id >= params[0]) return;
    ClusterCullInput cluster = clusters[id];
    bool visible = true;
    uint parent = cluster.draw.w;
    uint visited = 0;
    while (parent != 0xffffffffu && visited < params[1]) {
        uint safeParent = parent < params[1] ? parent : 0u;
        if (parent >= params[1]) { visible = false; break; }
        HierarchyNodeInput node = hierarchyNodes[safeParent];
        if (!IntersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz)) {
            visible = false;
            break;
        }
        parent = node.meta.x;
        ++visited;
    }
    if (parent != 0xffffffffu && visited >= params[1]) visible = false;
    if (visible) visible = IntersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz);
    DrawIndexedArgs command;
    command.indexCountPerInstance = visible ? cluster.draw.x : 0;
    command.instanceCount = visible ? 1 : 0;
    command.firstIndex = cluster.draw.y;
    command.vertexOffset = (int)cluster.draw.z;
    command.firstInstance = 0;
    args[id] = command;
})";
    // GLSL variants compiled to SPIR-V at build time (engine/shaders/*.vert
    // must stay in sync with these strings — the Vulkan backend matches them
    // by content to its build-time-compiled modules).
    static constexpr char kGlslVertex[] = R"(#version 450
layout(push_constant) uniform Push { mat4 worldViewProjection; } pushConstants;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 0) out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : pushConstants.worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";
    static constexpr char kGlslPixel[] = R"(#version 450
layout(location = 0) in vec3 fragColor;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)";
    static constexpr char kGlslCompute[] = R"(#version 450
// Black-Mesh: conservative GPU hierarchy + leaf frustum culling.
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
struct ClusterCullInput { vec4 boundsMin; vec4 boundsMax; uvec4 draw; };
struct HierarchyNodeInput { vec4 boundsMin; vec4 boundsMax; uvec4 meta; };
struct DrawIndexedArgs {
    uint indexCountPerInstance; uint instanceCount; uint firstIndex;
    int vertexOffset; uint firstInstance;
};
layout(std430, set = 0, binding = 0) readonly buffer Clusters { ClusterCullInput clusters[]; };
layout(std430, set = 0, binding = 1) readonly buffer Frustum { vec4 planes[6]; };
layout(std430, set = 0, binding = 2) writeonly buffer Arguments { DrawIndexedArgs args[]; };
layout(std430, set = 0, binding = 3) readonly buffer Params { uint counts[2]; };
layout(std430, set = 0, binding = 4) readonly buffer Hierarchy { HierarchyNodeInput nodes[]; };
bool intersectsFrustum(vec3 boundsMin, vec3 boundsMax) {
    for (uint p = 0; p < 6; ++p) {
        vec3 positive = mix(boundsMin, boundsMax, greaterThanEqual(planes[p].xyz, vec3(0.0)));
        if (dot(planes[p].xyz, positive) + planes[p].w < 0.0) return false;
    }
    return true;
}
void main() {
    uint id = gl_GlobalInvocationID.x;
    if (id >= counts[0]) return;
    ClusterCullInput cluster = clusters[id];
    bool visible = true;
    uint parent = cluster.draw.w;
    uint visited = 0;
    while (parent != 0xffffffffu && visited < counts[1]) {
        uint safeParent = parent < counts[1] ? parent : 0u;
        if (parent >= counts[1]) { visible = false; break; }
        HierarchyNodeInput node = nodes[safeParent];
        if (!intersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz)) {
            visible = false;
            break;
        }
        parent = node.meta.x;
        ++visited;
    }
    if (parent != 0xffffffffu && visited >= counts[1]) visible = false;
    if (visible) visible = intersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz);
    args[id].indexCountPerInstance = visible ? cluster.draw.x : 0u;
    args[id].instanceCount = visible ? 1u : 0u;
    args[id].firstIndex = cluster.draw.y;
    args[id].vertexOffset = int(cluster.draw.z);
    args[id].firstInstance = 0u;
})";
    // OpenGL dialect: std140 uniform block instead of push constants; the
    // matrix/column-major derivation matches the Vulkan variant.
    static constexpr char kGlslOglVertex[] = R"(#version 460 core
layout(std140, binding = 0) uniform Transform { mat4 worldViewProjection; };
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 0) out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";
    static constexpr char kGlslOglPixel[] = R"(#version 460 core
layout(location = 0) in vec3 fragColor;
out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)";
    // WebGL2 (ESSL 300) dialect — v1 Classic tier. WASm target only.
    static constexpr char kGlslEsVertex[] = R"(#version 300 es
precision highp float;
layout(std140) uniform Transform { mat4 worldViewProjection; };
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";
    static constexpr char kGlslEsPixel[] = R"(#version 300 es
precision highp float;
in vec3 fragColor;
out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)";
    // WebGPU (WGSL) dialect — v1 Modern tier. WASM target only. One module
    // serves both stages (VSMain/FSMain): the vertex and pixel entries carry
    // the same text, and the WebGPU backend enforces that. The matrix/column-
    // major derivation matches the std140 GL rows.
    static constexpr char kWgslModule[] = R"(struct Transform {
    worldViewProjection : mat4x4<f32>,
}
@group(0) @binding(0) var<uniform> transform : Transform;
struct VertexOutput {
    @builtin(position) position : vec4<f32>,
    @location(0) color : vec3<f32>,
}
@vertex
fn VSMain(@location(0) position : vec3<f32>, @location(1) color : vec3<f32>) -> VertexOutput {
    var output : VertexOutput;
    output.position = transform.worldViewProjection * vec4<f32>(position, 1.0);
    output.color = color;
    return output;
}
@fragment
fn FSMain(@location(0) color : vec3<f32>) -> @location(0) vec4<f32> {
    return vec4<f32>(color, 1.0);
}
)";
    // WebGL1 (ESSL 100) dialect — v1 Minimal tier. WASM target only. One
    // module serves both stages; the vertex and pixel entries carry the same
    // text (the shader pair is compiled per stage from the same module).
    static constexpr char kGlslEs100Vertex[] = R"(
precision highp float;
uniform mat4 worldViewProjection;
attribute vec3 position;
attribute vec3 color;
varying vec3 fragColor;
void main() {
    gl_Position = worldViewProjection * vec4(position, 1.0);
    fragColor = color;
}
)";
    static constexpr char kGlslEs100Pixel[] = R"(
precision highp float;
varying vec3 fragColor;
void main() {
    gl_FragColor = vec4(fragColor, 1.0);
}
)";
    static constexpr ShaderSource kShaderSources[] = {
        {"hlsl", kHlslVertex, kHlslPixel, kHlslCompute,
         shaders::kHierarchyCullHlsl, shaders::kLeafCullHlsl, shaders::kDispatchArgsHlsl,
         shaders::kLodSelectHlsl},
        {"glsl", kGlslVertex, kGlslPixel, kGlslCompute,
         shaders::kHierarchyCullVulkanHlsl, shaders::kLeafCullGlsl, nullptr,
         shaders::kLodSelectGlsl},
        {"glsl-gl", kGlslOglVertex, kGlslOglPixel, nullptr, nullptr, nullptr, nullptr, nullptr},
        {"glsl-es", kGlslEsVertex, kGlslEsPixel, nullptr, nullptr, nullptr, nullptr, nullptr},
        {"glsl-es-100", kGlslEs100Vertex, kGlslEs100Pixel, nullptr, nullptr, nullptr, nullptr, nullptr},
        {"wgsl", kWgslModule, kWgslModule, nullptr, nullptr, nullptr, nullptr, nullptr},
    };

    bool Init(HWND hwnd, std::uint32_t w, std::uint32_t h, rhi::Api api) {
        width = w;
        height = h;
        rhi::DeviceDesc desc;
        desc.gpuHint = gpuHint.empty() ? nullptr : gpuHint.c_str();
        desc.direct3DGeneration = d3dGeneration;
        desc.nativeWindow = hwnd;
        desc.surfaceWidth = w;
        desc.surfaceHeight = h;
        desc.vsync = vsync;
        desc.debugName = L"BlackEngine";
        std::string error;
        device = rhi::CreateDevice(api, desc, error);
        if (!device) return Fail(error);
        adapterName = device->AdapterName();

        swapChain = device->CreateSwapChain(desc);
        if (!swapChain) return Fail(device->LastError());
        rhi::TextureDesc depthDesc;
        depthDesc.width = w;
        depthDesc.height = h;
        depthDesc.format = rhi::TextureFormat::Depth32_Float;
        depthDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
        depth = device->CreateTexture(depthDesc);
        if (!depth) return Fail(device->LastError());
        rhi::TextureDesc colorDesc;
        colorDesc.width = w;
        colorDesc.height = h;
        colorDesc.format = rhi::TextureFormat::RGBA8_Unorm;
        colorDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                           static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
        std::string frameGraphOverride;
#if defined(_MSC_VER)
        char* frameGraphOverrideRaw = nullptr;
        std::size_t frameGraphOverrideLength = 0;
        _dupenv_s(&frameGraphOverrideRaw, &frameGraphOverrideLength, "BLACK_ENGINE_FRAME_GRAPH");
        if (frameGraphOverrideRaw) frameGraphOverride = frameGraphOverrideRaw;
        std::free(frameGraphOverrideRaw);
#else
        if (const char* value = std::getenv("BLACK_ENGINE_FRAME_GRAPH")) frameGraphOverride = value;
#endif
        const bool backendSupportsOffscreenGraph = device->BackendName() == "Direct3D 12" || device->Api() == rhi::Api::Vulkan;
        offscreenFrameGraphEnabled = backendSupportsOffscreenGraph &&
            frameGraphOverride != "0";
        if (offscreenFrameGraphEnabled) {
            std::string allocatorError;
            if (!transientTextures.Initialize(*device, colorDesc, 3, allocatorError)) return Fail(allocatorError);
        }

        const std::string_view language = device->ShaderLanguage();
        const ShaderSource* source = nullptr;
        for (const auto& candidate : kShaderSources) {
            if (candidate.language == language) { source = &candidate; break; }
        }
        if (!source) return Fail("backend requested an unknown shading language: " + std::string(language));
        vertexShader = device->CreateShader(rhi::ShaderStage::Vertex, source->vertex,
                                            std::strlen(source->vertex), "VSMain", "vs_5_0");
        pixelShader = device->CreateShader(rhi::ShaderStage::Pixel, source->pixel,
                                           std::strlen(source->pixel), "PSMain", "ps_5_0");
        if (!vertexShader || !pixelShader) return Fail(device->LastError());
        rhi::PipelineDesc pipelineDesc;
        pipelineDesc.vertexShader = vertexShader;
        pipelineDesc.pixelShader = pixelShader;
        pipelineDesc.renderTargetCount = 1;
        pipelineDesc.renderTargetFormats[0] = rhi::TextureFormat::RGBA8_Unorm;
        pipelineDesc.depthFormat = rhi::TextureFormat::Depth32_Float;
        pipelineDesc.depthTest = true;
        pipelineDesc.depthWrite = true;
        pipeline = device->CreatePipeline(pipelineDesc);
        if (!pipeline) return Fail(device->LastError());
        std::string gpuCullingOverride;
#if defined(_MSC_VER)
        char* gpuCullingOverrideRaw = nullptr;
        std::size_t gpuCullingOverrideLength = 0;
        _dupenv_s(&gpuCullingOverrideRaw, &gpuCullingOverrideLength, "BLACK_ENGINE_GPU_CULLING");
        if (gpuCullingOverrideRaw) gpuCullingOverride = gpuCullingOverrideRaw;
        std::free(gpuCullingOverrideRaw);
#else
        if (const char* value = std::getenv("BLACK_ENGINE_GPU_CULLING")) gpuCullingOverride = value;
#endif
        gpuDrivenSupported = gpuCullingOverride != "0" &&
                             device->SupportsCompute() && device->SupportsStorageBuffers() &&
                             device->SupportsIndirectDraw() && device->SupportsIndirectDrawCount() &&
                             source->compute != nullptr;
        if (gpuDrivenSupported) {
            computeShader = device->CreateShader(rhi::ShaderStage::Compute, source->compute,
                                                 std::strlen(source->compute), "main",
                                                 language == "hlsl" ? "cs_5_0" : "comp");
            if (!computeShader) return Fail(device->LastError());
            const rhi::ComputeStorageBindingDesc bindings[] = {
                {0, rhi::StorageBufferAccess::ReadOnly},
                {1, rhi::StorageBufferAccess::ReadOnly},
                {2, rhi::StorageBufferAccess::WriteOnly},
                {3, rhi::StorageBufferAccess::ReadOnly},
                {4, rhi::StorageBufferAccess::ReadOnly},
            };
            rhi::ComputePipelineDesc computeDesc;
            computeDesc.computeShader = computeShader;
            computeDesc.storageBindings = bindings;
            computeDesc.storageBindingCount = static_cast<std::uint32_t>(std::size(bindings));
            computePipeline = device->CreateComputePipeline(computeDesc);
            if (!computePipeline) return Fail(device->LastError());

            if (!source->computeHierarchy || !source->computeLeaf)
                return Fail("GPU-driven backend is missing the top-down hierarchy/leaf shader pair");
            hierarchyComputeShader = device->CreateShader(
                rhi::ShaderStage::Compute, source->computeHierarchy,
                std::strlen(source->computeHierarchy), "main",
                language == "hlsl" ? "cs_5_0" : "comp");
            leafComputeShader = device->CreateShader(
                rhi::ShaderStage::Compute, source->computeLeaf,
                std::strlen(source->computeLeaf), "main",
                language == "hlsl" ? "cs_5_0" : "comp");
            if (!hierarchyComputeShader || !leafComputeShader) return Fail(device->LastError());

            const rhi::ComputeStorageBindingDesc hierarchyBindings[] = {
                {0, rhi::StorageBufferAccess::ReadOnly},
                {1, rhi::StorageBufferAccess::ReadOnly},
                {2, rhi::StorageBufferAccess::ReadOnly},
                {3, rhi::StorageBufferAccess::ReadOnly},
                {4, rhi::StorageBufferAccess::ReadWrite},
                {5, rhi::StorageBufferAccess::ReadWrite},
                {6, rhi::StorageBufferAccess::WriteOnly},
            };
            rhi::ComputePipelineDesc hierarchyDesc;
            hierarchyDesc.computeShader = hierarchyComputeShader;
            hierarchyDesc.storageBindings = hierarchyBindings;
            hierarchyDesc.storageBindingCount = static_cast<std::uint32_t>(std::size(hierarchyBindings));
            hierarchyComputePipeline = device->CreateComputePipeline(hierarchyDesc);
            if (!hierarchyComputePipeline) return Fail(device->LastError());

            const rhi::ComputeStorageBindingDesc leafBindings[] = {
                {0, rhi::StorageBufferAccess::ReadOnly},
                {1, rhi::StorageBufferAccess::ReadOnly},
                {2, rhi::StorageBufferAccess::ReadOnly},
                {3, rhi::StorageBufferAccess::WriteOnly},
                {4, rhi::StorageBufferAccess::ReadWrite},
            };
            rhi::ComputePipelineDesc leafDesc;
            leafDesc.computeShader = leafComputeShader;
            leafDesc.storageBindings = leafBindings;
            leafDesc.storageBindingCount = static_cast<std::uint32_t>(std::size(leafBindings));
            leafComputePipeline = device->CreateComputePipeline(leafDesc);
            if (!leafComputePipeline) return Fail(device->LastError());
            if (source->computeDispatchArgs && device->SupportsIndirectDispatch()) {
                dispatchArgsComputeShader = device->CreateShader(
                    rhi::ShaderStage::Compute, source->computeDispatchArgs,
                    std::strlen(source->computeDispatchArgs), "main", "cs_5_0");
                if (!dispatchArgsComputeShader) return Fail(device->LastError());
                const rhi::ComputeStorageBindingDesc dispatchArgsBindings[] = {
                    {0, rhi::StorageBufferAccess::ReadOnly},
                    {1, rhi::StorageBufferAccess::WriteOnly},
                };
                rhi::ComputePipelineDesc dispatchArgsDesc;
                dispatchArgsDesc.computeShader = dispatchArgsComputeShader;
                dispatchArgsDesc.storageBindings = dispatchArgsBindings;
                dispatchArgsDesc.storageBindingCount =
                    static_cast<std::uint32_t>(std::size(dispatchArgsBindings));
                dispatchArgsComputePipeline = device->CreateComputePipeline(dispatchArgsDesc);
                if (!dispatchArgsComputePipeline) return Fail(device->LastError());
            }

            // GPU LOD selection (atlas path). Fail closed when the backend has
            // no canonical selection shader — a silent CPU downgrade would be
            // dishonest about what the GPU is actually doing.
            if (!source->computeLodSelect)
                return Fail("GPU-driven backend is missing the LOD selection shader");
            lodSelectComputeShader = device->CreateShader(
                rhi::ShaderStage::Compute, source->computeLodSelect,
                std::strlen(source->computeLodSelect), "main",
                language == "hlsl" ? "cs_5_0" : "comp");
            if (!lodSelectComputeShader) return Fail(device->LastError());
            const rhi::ComputeStorageBindingDesc lodSelectBindings[] = {
                {0, rhi::StorageBufferAccess::ReadOnly},
                {1, rhi::StorageBufferAccess::ReadOnly},
                {2, rhi::StorageBufferAccess::ReadOnly},
                {3, rhi::StorageBufferAccess::ReadOnly},
                {4, rhi::StorageBufferAccess::ReadWrite},
                {5, rhi::StorageBufferAccess::ReadWrite},
            };
            rhi::ComputePipelineDesc lodSelectDesc;
            lodSelectDesc.computeShader = lodSelectComputeShader;
            lodSelectDesc.storageBindings = lodSelectBindings;
            lodSelectDesc.storageBindingCount =
                static_cast<std::uint32_t>(std::size(lodSelectBindings));
            lodSelectComputePipeline = device->CreateComputePipeline(lodSelectDesc);
            if (!lodSelectComputePipeline) return Fail(device->LastError());
        }
        initialized = true;
        return true;
    }

    bool CreateMeshGpu(const MeshData& mesh, MeshGpu& gpu) {
        // The Scene guarantees validated indexed triangle lists (mesh.h
        // contract); the renderer trusts that boundary and does not re-validate.
        // 4.1 frame-level validation: D3D12 and Vulkan honor DeviceLocal
        // buffers (placement arena / sub-allocated slabs + staging ring,
        // contract v1.7 — measured faster to upload, pixel-identical). The other
        // backends would silently downgrade to host-visible memory — a dishonest
        // default — so they keep the explicit HostVisible request until their
        // staging lands (open tasks §4.1).
        const bool deviceLocalArena = device->Api() == rhi::Api::Direct3D ||
                                      device->Api() == rhi::Api::Vulkan;
        rhi::BufferDesc vertexDesc;
        vertexDesc.sizeBytes = mesh.vertices.size() * sizeof(MeshVertex);
        vertexDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
        vertexDesc.residency = deviceLocalArena ? rhi::MemoryResidency::DeviceLocal
                                                : rhi::MemoryResidency::HostVisible;
        vertexDesc.initialData = mesh.vertices.data();
        gpu.vertices = device->CreateBuffer(vertexDesc);
        if (!gpu.vertices) return Fail(device->LastError());
        rhi::BufferDesc indexDesc;
        indexDesc.sizeBytes = mesh.indices.size() * sizeof(std::uint32_t);
        indexDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Index);
        indexDesc.residency = deviceLocalArena ? rhi::MemoryResidency::DeviceLocal
                                               : rhi::MemoryResidency::HostVisible;
        indexDesc.initialData = mesh.indices.data();
        gpu.indices = device->CreateBuffer(indexDesc);
        if (!gpu.indices) {
            const std::string error = device->LastError();
            device->Destroy(gpu.vertices);
            gpu.vertices = {};
            return Fail(error);
        }
        gpu.indexCount = static_cast<std::uint32_t>(mesh.indices.size());
        return true;
    }

    // --- GPU LOD atlas (per entity traversal state + shared immutable asset) --
    // Immutable geometry/child references remain in local space and may be
    // shared by entities with the same MeshData owner. World-space node and
    // cluster bounds remain per entity and are refreshed compactly when its
    // transform changes; immutable geometry is not rebuilt for transforms.
    void DestroyBatchLodAtlas(BatchLodAtlas& atlas) {
        if (device) {
            // Immutable geometry is reference-counted across atlas instances.
            // Only the last live user retires the shared GPU buffers.
            if (atlas.sharedGeometry && atlas.sharedGeometry.use_count() == 1u) {
                if (atlas.sharedGeometry->vertices) device->Destroy(atlas.sharedGeometry->vertices);
                if (atlas.sharedGeometry->indices) device->Destroy(atlas.sharedGeometry->indices);
                if (atlas.sharedGeometry->childRefBuffer)
                    device->Destroy(atlas.sharedGeometry->childRefBuffer);
                if (blackMeshLodSharedGeometryResidentBytes_ >=
                    atlas.sharedGeometry->immutableBytes) {
                    blackMeshLodSharedGeometryResidentBytes_ -=
                        atlas.sharedGeometry->immutableBytes;
                } else {
                    blackMeshLodSharedGeometryResidentBytes_ = 0;
                }
                if (blackMeshLodSharedCpuResidentBytes_ >=
                    atlas.sharedGeometry->cpuImmutableBytes) {
                    blackMeshLodSharedCpuResidentBytes_ -=
                        atlas.sharedGeometry->cpuImmutableBytes;
                } else {
                    blackMeshLodSharedCpuResidentBytes_ = 0;
                }
            }
            if (atlas.clusterBuffer) device->Destroy(atlas.clusterBuffer);
            if (atlas.nodeBuffer) device->Destroy(atlas.nodeBuffer);
            for (rhi::BufferHandle frontier : atlas.frontierBuffers)
                if (frontier) device->Destroy(frontier);
            if (atlas.selectedClustersBuffer) device->Destroy(atlas.selectedClustersBuffer);
            if (atlas.argsBuffer) device->Destroy(atlas.argsBuffer);
            if (atlas.drawCountBuffer) device->Destroy(atlas.drawCountBuffer);
            if (atlas.dispatchArgsBuffer) device->Destroy(atlas.dispatchArgsBuffer);
            if (atlas.paramsBuffer) device->Destroy(atlas.paramsBuffer);
            if (atlas.frustumBuffer) device->Destroy(atlas.frustumBuffer);
            if (atlas.readbackBuffer) device->Destroy(atlas.readbackBuffer);
        }
        atlas = {};
    }

    // Replicates BlackMeshLodRuntime's conservative linear-scale bound
    // (sqrt of 1-norm x infinity-norm) in double precision.
    static double WorldScaleBound(const math::Mat4& world) {
        double maximumRowSum = 0.0;
        double maximumColumnSum = 0.0;
        for (int row = 0; row < 3; ++row) {
            double rowSum = 0.0;
            double columnSum = 0.0;
            for (int column = 0; column < 3; ++column) {
                rowSum += std::abs(static_cast<double>(world.at(row, column)));
                columnSum += std::abs(static_cast<double>(world.at(column, row)));
            }
            maximumRowSum = (std::max)(maximumRowSum, rowSum);
            maximumColumnSum = (std::max)(maximumColumnSum, columnSum);
        }
        return std::sqrt(maximumRowSum * maximumColumnSum);
    }

    static void WorldAabb(const float localMin[3], const float localMax[3],
                          const math::Mat4& world, float outMin[3], float outMax[3]) {
        float minX = (std::numeric_limits<float>::max)();
        float minY = minX, minZ = minX;
        float maxX = -minX, maxY = -minX, maxZ = -minX;
        for (int corner = 0; corner < 8; ++corner) {
            const float local[3] = {
                (corner & 1u) ? localMax[0] : localMin[0],
                (corner & 2u) ? localMax[1] : localMin[1],
                (corner & 4u) ? localMax[2] : localMin[2]};
            const math::Vec3 transformed =
                math::TransformPoint({local[0], local[1], local[2]}, world);
            minX = (std::min)(minX, transformed.x);
            minY = (std::min)(minY, transformed.y);
            minZ = (std::min)(minZ, transformed.z);
            maxX = (std::max)(maxX, transformed.x);
            maxY = (std::max)(maxY, transformed.y);
            maxZ = (std::max)(maxZ, transformed.z);
        }
        outMin[0] = minX; outMin[1] = minY; outMin[2] = minZ;
        outMax[0] = maxX; outMax[1] = maxY; outMax[2] = maxZ;
    }

    static bool TransformLodNodeInput(const GpuLodNodeInput& local,
                                      const math::Mat4& world, double worldScale,
                                      GpuLodNodeInput& output) {
        output = local;
        float worldMin[3], worldMax[3];
        WorldAabb(local.boundsMin, local.boundsMax, world, worldMin, worldMax);
        const math::Vec3 center = math::TransformPoint(
            {local.boundsMin[3], local.boundsMax[3], local.misc[0]}, world);
        const float radius = static_cast<float>(static_cast<double>(local.misc[1]) * worldScale);
        const float error = static_cast<float>(static_cast<double>(local.misc[2]) * worldScale);
        if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z) ||
            !std::isfinite(radius) || radius < 0.0f ||
            !std::isfinite(error) || error < 0.0f)
            return false;
        for (int axis = 0; axis < 3; ++axis) {
            if (!std::isfinite(worldMin[axis]) || !std::isfinite(worldMax[axis]))
                return false;
            output.boundsMin[axis] = worldMin[axis];
            output.boundsMax[axis] = worldMax[axis];
        }
        output.boundsMin[3] = center.x;
        output.boundsMax[3] = center.y;
        output.misc[0] = center.z;
        output.misc[1] = radius;
        output.misc[2] = error;
        return true;
    }

    static bool TransformClusterInput(const GpuClusterCullInput& local,
                                       const math::Mat4& world,
                                       GpuClusterCullInput& output) {
        output = local;
        WorldAabb(local.boundsMin, local.boundsMax, world,
                  output.boundsMin, output.boundsMax);
        for (int axis = 0; axis < 3; ++axis) {
            if (!std::isfinite(output.boundsMin[axis]) ||
                !std::isfinite(output.boundsMax[axis]))
                return false;
        }
        return true;
    }

    bool UpdateBatchLodAtlasTransform(BatchLodAtlas& atlas, const math::Mat4& world) {
#if !defined(BLACK_PLATFORM_WASM)
        const bool traceFailRec = EnvAnsi("BLACK_ENGINE_TRACE_FAILREC") == "1";
#else
        const bool traceFailRec = false;
#endif
        if (traceFailRec) std::cerr << "UTRACE transform begin" << std::endl;
        const double worldScale = WorldScaleBound(world);
        if (traceFailRec) std::cerr << "UTRACE worldScale=" << worldScale << std::endl;
        if (!std::isfinite(worldScale) || worldScale <= 0.0) {
            if (traceFailRec) std::cerr << "UTRACE reject degenerate" << std::endl;
            return Fail("Black-Mesh GPU atlas world transform is degenerate");
        }
        if (!atlas.sharedGeometry ||
            atlas.sharedGeometry->localNodeInputs.size() != atlas.nodeCount ||
            atlas.sharedGeometry->localClusterInputs.size() != atlas.clusterCount)
            return Fail("Black-Mesh GPU atlas local transform records are inconsistent");

        for (std::size_t i = 0; i < atlas.nodeInputs.size(); ++i) {
            if (!TransformLodNodeInput(atlas.sharedGeometry->localNodeInputs[i], world,
                                       worldScale, atlas.nodeInputs[i]))
                return Fail("Black-Mesh GPU atlas transformed node is not finite");
        }
        for (std::size_t i = 0; i < atlas.clusterInputs.size(); ++i) {
            if (!TransformClusterInput(atlas.sharedGeometry->localClusterInputs[i], world,
                                       atlas.clusterInputs[i]))
                return Fail("Black-Mesh GPU atlas transformed cluster bounds are not finite");
        }

        // Geometry stays in local space. Only the compact node/cluster bounds
        // change when an entity moves or scales. Never wait for the previous
        // frame to stop using those records: create replacement DeviceLocal
        // buffers, stage the new contents, atomically publish the handles, and
        // retire the old buffers through the RHI's fence-safe destruction path.
        // This keeps transform updates transactional and avoids a full-GPU
        // idle wait on every moving Black-Mesh entity.
        const std::uint16_t storageUpload =
            static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        auto createReplacement = [&](std::uint64_t bytes, const void* initial) {
            rhi::BufferDesc desc;
            desc.sizeBytes = bytes;
            desc.usage = storageUpload;
            desc.residency = rhi::MemoryResidency::DeviceLocal;
            desc.initialData = initial;
            return device->CreateBuffer(desc);
        };
        const std::uint64_t nodeBytes =
            atlas.nodeInputs.size() * sizeof(GpuLodNodeInput);
        const std::uint64_t clusterBytes =
            atlas.clusterInputs.size() * sizeof(GpuClusterCullInput);
        rhi::BufferHandle nextNodeBuffer =
            createReplacement(nodeBytes, atlas.nodeInputs.data());
        if (!nextNodeBuffer) return Fail(device->LastError());
        rhi::BufferHandle nextClusterBuffer =
            createReplacement(clusterBytes, atlas.clusterInputs.data());
        if (!nextClusterBuffer) {
            device->Destroy(nextNodeBuffer);
            return Fail(device->LastError());
        }

        const rhi::BufferHandle previousNodeBuffer = atlas.nodeBuffer;
        const rhi::BufferHandle previousClusterBuffer = atlas.clusterBuffer;
        atlas.nodeBuffer = nextNodeBuffer;
        atlas.clusterBuffer = nextClusterBuffer;
        if (previousNodeBuffer) device->Destroy(previousNodeBuffer);
        if (previousClusterBuffer) device->Destroy(previousClusterBuffer);

        bufferUpdateBytes_ += nodeBytes + clusterBytes;
        atlas.world = world;
        atlas.oracleValidated = false;
        ++blackMeshLodAtlasTransformUpdates_;
        return true;
    }

    // Builds the persistent GPU atlas once. Entity transforms update only the
    // compact bounds records; geometry buffers remain in local space.
    bool EnsureBatchLodAtlas(GeometryBatch& batch) {
#if !defined(BLACK_PLATFORM_WASM)
        const bool traceFailRec = EnvAnsi("BLACK_ENGINE_TRACE_FAILREC") == "1";
#else
        const bool traceFailRec = false;
#endif
        if (traceFailRec)
            std::cerr << "ETRACE atlas=" << static_cast<bool>(batch.lodAtlas)
                      << " ready=" << (batch.lodAtlas ? batch.lodAtlas->ready : false)
                      << std::endl;
        if (batch.lodAtlas && batch.lodAtlas->ready) {
            if (std::memcmp(batch.lodAtlas->world.values.data(), batch.world.values.data(),
                            sizeof(math::Mat4)) == 0) {
                if (traceFailRec) std::cerr << "ETRACE world unchanged" << std::endl;
                return true;
            }
            if (traceFailRec) std::cerr << "ETRACE update existing atlas" << std::endl;
            const bool updated = UpdateBatchLodAtlasTransform(*batch.lodAtlas, batch.world);
            if (traceFailRec)
                std::cerr << "ETRACE update existing result=" << updated << std::endl;
            return updated;
        }
        if (traceFailRec) std::cerr << "ETRACE rebuilding atlas" << std::endl;
        auto atlas = std::make_unique<BatchLodAtlas>();
        // The intermediate CPU hierarchy is build-time scratch. The atlas
        // retains only the compact CPU mirror data needed for validation plus
        // the uploaded GPU buffers; keeping a second full hierarchy per entity
        // would needlessly duplicate large geometry/ancestry allocations.
        mesh::GpuLodHierarchy hierarchy;
        const auto built = mesh::BuildGpuLodHierarchy(
            batch.lodRuntime->Hierarchy(), batch.lodRuntime->Links(), hierarchy);
        if (!built) {
            return Fail(std::string("Black-Mesh GPU atlas build failed: ") +
                        mesh::GpuLodHierarchyErrorMessage(built.error));
        }
        mesh::GpuLodHierarchy& h = hierarchy;
        const math::Mat4& world = batch.world;
        const double worldScale = WorldScaleBound(world);
        if (!std::isfinite(worldScale) || worldScale <= 0.0)
            return Fail("Black-Mesh GPU atlas world transform is degenerate");
        atlas->world = world;
        atlas->baseClusterCount = h.baseClusterCount;
        atlas->refineThresholdPixels =
            static_cast<float>(batch.lodRuntime->Options().frontier.refineThresholdPixels);

        auto failAtlas = [&](const std::string& message) {
            DestroyBatchLodAtlas(*atlas);
            return Fail(message);
        };

        // Geometry remains in mesh-local space. The atlas draw supplies the
        // entity WVP, so transform changes never require re-uploading vertices.
        // Expand cluster-local 16-bit indices once for the shared RHI index path.
        std::vector<std::uint32_t> atlasIndices;
        try {
            atlasIndices.reserve(h.geometry.indices.size());
            for (std::uint16_t index : h.geometry.indices)
                atlasIndices.push_back(index);
        } catch (const std::bad_alloc&) {
            return failAtlas("Black-Mesh GPU atlas index allocation failed");
        }

        // BFS packing with one frontier per depth, mirroring the lossless
        // hierarchy path so child nodes always land on the next frontier.
        struct LevelRange { std::uint32_t first; std::uint32_t count; };
        std::vector<std::uint32_t> parentOf(h.nodes.size(), UINT32_MAX);
        for (std::uint32_t nodeIndex = 0; nodeIndex < h.nodes.size(); ++nodeIndex) {
            for (const auto& child : h.nodes[nodeIndex].children) {
                if (child.kind != mesh::HierarchyChildKind::node) continue;
                if (child.index >= h.nodes.size() || parentOf[child.index] != UINT32_MAX)
                    return failAtlas("Black-Mesh GPU atlas contains an invalid or duplicate node parent");
                parentOf[child.index] = nodeIndex;
            }
        }
        std::vector<std::uint32_t> order;
        std::vector<std::uint32_t> nodeDepth;
        {
            std::vector<std::uint8_t> visited(h.nodes.size(), 0);
            std::vector<std::pair<std::uint32_t, std::uint32_t>> queue;
            for (const std::uint32_t root : h.rootNodes) {
                if (root >= h.nodes.size() || visited[root])
                    return failAtlas("Black-Mesh GPU atlas root list is invalid");
                visited[root] = 1u;
                queue.emplace_back(root, 0u);
            }
            if (queue.empty()) return failAtlas("Black-Mesh GPU atlas has no root nodes");
            for (std::size_t cursor = 0; cursor < queue.size(); ++cursor) {
                const auto [nodeIndex, nodeDepthValue] = queue[cursor];
                order.push_back(nodeIndex);
                nodeDepth.push_back(nodeDepthValue);
                for (const auto& child : h.nodes[nodeIndex].children) {
                    if (child.kind != mesh::HierarchyChildKind::node) continue;
                    if (child.index >= h.nodes.size() || visited[child.index])
                        return failAtlas("Black-Mesh GPU atlas BFS found a cycle or invalid child");
                    visited[child.index] = 1u;
                    queue.emplace_back(child.index, nodeDepthValue + 1u);
                }
            }
            if (order.size() != h.nodes.size())
                return failAtlas("Black-Mesh GPU atlas BFS could not reach every node");
        }
        std::vector<std::uint32_t> nodeRemap(h.nodes.size(), UINT32_MAX);
        for (std::uint32_t packed = 0; packed < order.size(); ++packed)
            nodeRemap[order[packed]] = packed;
        // Root IDs in the CPU atlas use the original level-major node order.
        // The GPU node buffer is BFS-packed, so every root must be remapped.
        atlas->rootNodes.reserve(h.rootNodes.size());
        for (const std::uint32_t root : h.rootNodes) {
            if (root >= nodeRemap.size() || nodeRemap[root] == UINT32_MAX)
                return failAtlas("Black-Mesh GPU atlas root could not be remapped");
            atlas->rootNodes.push_back(nodeRemap[root]);
        }
        std::vector<LevelRange> levelRanges;
        for (std::uint32_t packed = 0; packed < order.size(); ++packed) {
            const std::uint32_t packedDepth = nodeDepth[packed];
            if (levelRanges.empty() || levelRanges.back().count == 0 ||
                nodeDepth[levelRanges.back().first] != packedDepth)
                levelRanges.push_back({packed, 1u});
            else
                ++levelRanges.back().count;
        }
        atlas->levelCounts.reserve(levelRanges.size());
        for (const LevelRange& range : levelRanges) atlas->levelCounts.push_back(range.count);

        atlas->localNodeInputs.resize(h.nodes.size());
        atlas->nodeInputs.resize(h.nodes.size());
        atlas->childRefs.reserve(h.nodes.size() * 2u);
        for (std::uint32_t packed = 0; packed < order.size(); ++packed) {
            const std::uint32_t oldIndex = order[packed];
            const mesh::GpuLodHierarchyNode& node = h.nodes[oldIndex];
            GpuLodNodeInput& localInput = atlas->localNodeInputs[packed];
            for (int axis = 0; axis < 3; ++axis) {
                localInput.boundsMin[axis] = node.bounds.min[axis];
                localInput.boundsMax[axis] = node.bounds.max[axis];
            }
            localInput.boundsMin[3] = node.bounds.sphereCenter[0];
            localInput.boundsMax[3] = node.bounds.sphereCenter[1];
            localInput.misc[0] = node.bounds.sphereCenter[2];
            localInput.misc[1] = node.bounds.sphereRadius;
            localInput.misc[2] = static_cast<float>(node.cumulativeGeometricError);
            const std::uint32_t oldParent = parentOf[oldIndex];
            localInput.meta[0] = oldParent == UINT32_MAX ? UINT32_MAX : nodeRemap[oldParent];
            localInput.meta[1] = static_cast<std::uint32_t>(atlas->childRefs.size());
            localInput.meta[2] = static_cast<std::uint32_t>(node.children.size() +
                                                            node.coarseClusterIds.size());
            const std::uint32_t packedDepth = nodeDepth[packed];
            localInput.meta[3] = packedDepth + 1u < levelRanges.size()
                ? levelRanges[packedDepth + 1u].count : 0u;
            if (localInput.meta[0] != UINT32_MAX && localInput.meta[0] >= packed)
                return failAtlas("Black-Mesh GPU atlas packed a child before its parent");
            if (!TransformLodNodeInput(localInput, world, worldScale, atlas->nodeInputs[packed]))
                return failAtlas("Black-Mesh GPU atlas node bounds are not finite");
            for (const auto& child : node.children) {
                if (child.kind == mesh::HierarchyChildKind::node) {
                    const std::uint32_t remapped = nodeRemap[child.index];
                    if (remapped == UINT32_MAX || remapped <= packed)
                        return failAtlas("Black-Mesh GPU atlas child node was not packed after its parent");
                    atlas->childRefs.push_back({remapped, 1u});
                } else {
                    if (child.index >= h.geometry.clusters.size())
                        return failAtlas("Black-Mesh GPU atlas references an invalid cluster child");
                    atlas->childRefs.push_back(
                        {child.index, child.index < h.baseClusterCount ? 0u : 2u});
                }
            }
            // Coarse representation clusters: emitted when the selection pass
            // keeps the node coarse (child kind 2).
            for (const std::uint32_t coarseId : node.coarseClusterIds) {
                if (coarseId < h.baseClusterCount || coarseId >= h.geometry.clusters.size())
                    return failAtlas("Black-Mesh GPU atlas references an invalid coarse cluster");
                atlas->childRefs.push_back({coarseId, 2u});
            }
        }

        // Final packed-record self-audit before any GPU upload. The CPU
        // hierarchy validator proves topology in source-node order; this
        // independently proves that BFS remapping preserved that topology and
        // that every counted frontier/child span is safe in packed GPU order.
        if (levelRanges.empty() || atlas->rootNodes.size() != levelRanges.front().count)
            return failAtlas("Black-Mesh GPU atlas packed root frontier is inconsistent");
        for (std::uint32_t rootOffset = 0; rootOffset < atlas->rootNodes.size(); ++rootOffset) {
            const std::uint32_t packedRoot = atlas->rootNodes[rootOffset];
            if (packedRoot != levelRanges.front().first + rootOffset ||
                packedRoot >= atlas->localNodeInputs.size() ||
                atlas->localNodeInputs[packedRoot].meta[0] != UINT32_MAX)
                return failAtlas("Black-Mesh GPU atlas packed root remap is inconsistent");
        }
        for (std::uint32_t packed = 0; packed < atlas->localNodeInputs.size(); ++packed) {
            const GpuLodNodeInput& input = atlas->localNodeInputs[packed];
            const std::uint32_t depth = nodeDepth[packed];
            if (depth >= levelRanges.size())
                return failAtlas("Black-Mesh GPU atlas packed node depth is invalid");
            const std::uint32_t expectedNextCapacity =
                depth + 1u < levelRanges.size() ? levelRanges[depth + 1u].count : 0u;
            if (input.meta[3] != expectedNextCapacity)
                return failAtlas("Black-Mesh GPU atlas next-frontier capacity is inconsistent");
            if (depth == 0u) {
                if (input.meta[0] != UINT32_MAX)
                    return failAtlas("Black-Mesh GPU atlas root unexpectedly has a parent");
            } else {
                if (input.meta[0] >= packed || nodeDepth[input.meta[0]] + 1u != depth)
                    return failAtlas("Black-Mesh GPU atlas packed parent/depth mapping is inconsistent");
            }
            const std::uint64_t childEnd =
                static_cast<std::uint64_t>(input.meta[1]) + input.meta[2];
            if (childEnd > atlas->childRefs.size())
                return failAtlas("Black-Mesh GPU atlas packed child span is out of range");
            for (std::uint32_t childOffset = 0; childOffset < input.meta[2]; ++childOffset) {
                const GpuHierarchyChildRef& ref =
                    atlas->childRefs[input.meta[1] + childOffset];
                if (ref.kind == 1u) {
                    if (depth + 1u >= levelRanges.size())
                        return failAtlas("Black-Mesh GPU atlas leaf references a node child");
                    const LevelRange& next = levelRanges[depth + 1u];
                    if (ref.index < next.first ||
                        ref.index >= static_cast<std::uint64_t>(next.first) + next.count)
                        return failAtlas("Black-Mesh GPU atlas node child escapes the next frontier");
                } else if (ref.kind == 0u) {
                    if (ref.index >= h.baseClusterCount)
                        return failAtlas("Black-Mesh GPU atlas base child references a coarse cluster");
                } else if (ref.kind == 2u) {
                    if (ref.index < h.baseClusterCount || ref.index >= h.geometry.clusters.size())
                        return failAtlas("Black-Mesh GPU atlas coarse child references an invalid cluster");
                } else {
                    return failAtlas("Black-Mesh GPU atlas child reference kind is invalid");
                }
            }
        }

        // The high bit is reserved as a GPU-side overflow poison marker.
        // Reject impossible-to-encode capacities before creating counted buffers.
        constexpr std::size_t kGpuCountLimit = 0x7fffffffu;
        if (h.geometry.clusters.size() > kGpuCountLimit || h.nodes.size() > kGpuCountLimit)
            return failAtlas("Black-Mesh GPU atlas exceeds the 31-bit counted-buffer capacity");

        // Cluster records: world bounds + draw fields + owning node.
        atlas->clusterCount = static_cast<std::uint32_t>(h.geometry.clusters.size());
        atlas->nodeCount = static_cast<std::uint32_t>(h.nodes.size());
        std::vector<std::uint32_t> clusterOwner(atlas->clusterCount, UINT32_MAX);
        for (std::uint32_t packed = 0; packed < order.size(); ++packed) {
            const mesh::GpuLodHierarchyNode& node = h.nodes[order[packed]];
            for (const auto& child : node.children) {
                if (child.kind == mesh::HierarchyChildKind::cluster)
                    clusterOwner[child.index] = packed;
            }
            for (const std::uint32_t coarseId : node.coarseClusterIds)
                clusterOwner[coarseId] = packed;
        }
        atlas->localClusterInputs.resize(atlas->clusterCount);
        atlas->clusterInputs.resize(atlas->clusterCount);
        atlas->clusterTriangleCounts.resize(atlas->clusterCount);
        atlas->clusterSourceTriangleOffsets.resize(
            static_cast<std::size_t>(atlas->clusterCount) + 1u, 0u);
        atlas->clusterSourceTriangleIds.reserve(h.geometry.sourceTriangleIds.size());
        try {
            for (std::uint32_t i = 0; i < atlas->clusterCount; ++i) {
                atlas->clusterSourceTriangleOffsets[i] =
                    static_cast<std::uint64_t>(atlas->clusterSourceTriangleIds.size());
                const mesh::MeshCluster& cluster = h.geometry.clusters[i];
                auto& localInput = atlas->localClusterInputs[i];
                for (int axis = 0; axis < 3; ++axis) {
                    localInput.boundsMin[axis] = cluster.bounds.min[axis];
                    localInput.boundsMax[axis] = cluster.bounds.max[axis];
                }
                localInput.draw[0] = cluster.indexCount;
                localInput.draw[1] = cluster.indexOffset;
                localInput.draw[2] = cluster.vertexOffset;
                localInput.draw[3] = clusterOwner[i];
                if (!TransformClusterInput(localInput, world, atlas->clusterInputs[i]))
                    return failAtlas("Black-Mesh GPU atlas cluster bounds are not finite");
                atlas->clusterTriangleCounts[i] = cluster.triangleCount;
                // Oracle ancestry: base clusters carry source-triangle ids
                // directly; coarse clusters map through the owning node's
                // source representation parent-triangle ancestry.
                if (clusterOwner[i] == UINT32_MAX)
                    return failAtlas("Black-Mesh GPU atlas cluster has no owning node");
                if (i < h.baseClusterCount) {
                    if (static_cast<std::uint64_t>(cluster.sourceTriangleOffset) +
                            cluster.triangleCount > h.geometry.sourceTriangleIds.size())
                        return failAtlas("Black-Mesh GPU atlas base-cluster ancestry is out of range");
                    const auto first = h.geometry.sourceTriangleIds.begin() +
                        cluster.sourceTriangleOffset;
                    atlas->clusterSourceTriangleIds.insert(
                        atlas->clusterSourceTriangleIds.end(), first, first + cluster.triangleCount);
                } else {
                    if (clusterOwner[i] >= order.size())
                        return failAtlas("Black-Mesh GPU atlas coarse cluster node is inconsistent");
                    // nodeSourceGroups is indexed by the atlas's original node
                    // order; clusterOwner stores the packed BFS index.
                    const std::uint32_t sourceNode = order[clusterOwner[i]];
                    const auto [sourceLevel, sourceGroup] = h.nodeSourceGroups[sourceNode];
                    if (sourceLevel == 0 || sourceLevel > h.nodes[sourceNode].level)
                        return failAtlas("Black-Mesh GPU atlas coarse cluster node is inconsistent");
                    const auto& representation =
                        batch.lodRuntime->Hierarchy()
                            .levels[sourceLevel - 1].groups[sourceGroup].representation;
                    if (static_cast<std::uint64_t>(cluster.sourceTriangleOffset) +
                            cluster.triangleCount >
                        h.geometry.sourceTriangleIds.size())
                        return failAtlas("Black-Mesh GPU atlas coarse cluster ancestry is out of range");
                    for (std::uint32_t t = 0; t < cluster.triangleCount; ++t) {
                        // AppendClusteredMesh rebased sourceTriangleOffset into
                        // the atlas-wide array; the VALUES are still the owning
                        // parent-mesh-local triangle ids.
                        const std::uint32_t parentTriangle =
                            h.geometry.sourceTriangleIds[cluster.sourceTriangleOffset + t];
                        if (parentTriangle >= representation.parentTriangleSourceIds.size())
                            return failAtlas("Black-Mesh GPU atlas coarse cluster maps outside the representation ancestry");
                        const auto& ancestry = representation.parentTriangleSourceIds[parentTriangle];
                        atlas->clusterSourceTriangleIds.insert(
                            atlas->clusterSourceTriangleIds.end(), ancestry.begin(), ancestry.end());
                    }
                }
                atlas->clusterSourceTriangleOffsets[i + 1u] =
                    static_cast<std::uint64_t>(atlas->clusterSourceTriangleIds.size());
            }
        } catch (const std::bad_alloc&) {
            return failAtlas("Black-Mesh GPU atlas ancestry allocation failed");
        }

        // GPU uploads. Atlas geometry/records are DeviceLocal and never
        // touched again until the next rebuild.
        auto createStorage = [&](rhi::BufferHandle& output, std::uint64_t bytes,
                                 const void* initial, std::uint16_t usage) -> bool {
            rhi::BufferDesc desc;
            desc.sizeBytes = bytes;
            desc.usage = usage;
            desc.residency = rhi::MemoryResidency::DeviceLocal;
            desc.initialData = initial;
            output = device->CreateBuffer(desc);
            return static_cast<bool>(output);
        };
        const std::uint16_t storageUpload = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
                                            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        const std::uint16_t atlasGeometryUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Vertex) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        const std::uint16_t atlasIndexUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Index) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        const bool deviceLocalArena = device->Api() == rhi::Api::Direct3D ||
                                      device->Api() == rhi::Api::Vulkan;

        // Reuse the immutable atlas payload for entities that share the exact
        // same MeshData owner and deterministic LOD topology. Mutable
        // per-instance node/cluster bounds and traversal state remain private.
        bool reusedSharedPayload = false;
        for (auto it = sharedLodGeometryCache_.begin(); it != sharedLodGeometryCache_.end();) {
            auto candidate = it->lock();
            if (!candidate) {
                it = sharedLodGeometryCache_.erase(it);
                continue;
            }
            const bool sameOwner = candidate->sourceMesh && batch.sourceMesh &&
                !candidate->sourceMesh.owner_before(batch.sourceMesh) &&
                !batch.sourceMesh.owner_before(candidate->sourceMesh);
            const bool compatible = sameOwner &&
                candidate->vertexCount == h.geometry.vertices.size() &&
                candidate->indexCount == atlasIndices.size() &&
                candidate->childRefCount == atlas->childRefs.size() &&
                candidate->clusterCount == atlas->clusterCount &&
                candidate->nodeCount == atlas->nodeCount &&
                candidate->baseClusterCount == atlas->baseClusterCount &&
                candidate->refineThresholdPixels == atlas->refineThresholdPixels;
            if (compatible) {
                atlas->sharedGeometry = std::move(candidate);
                reusedSharedPayload = true;
                ++blackMeshLodSharedGeometryReuseHits_;
                blackMeshLodSharedGeometryUploadBytesAvoided_ +=
                    atlas->sharedGeometry->immutableBytes;
                blackMeshLodSharedCpuBytesAvoided_ +=
                    atlas->sharedGeometry->cpuImmutableBytes;
                break;
            }
            ++it;
        }

        if (!atlas->sharedGeometry) {
            try {
                atlas->sharedGeometry = std::make_shared<SharedLodAtlasGeometry>();
            } catch (const std::bad_alloc&) {
                return failAtlas("Black-Mesh shared atlas geometry allocation failed");
            }
            atlas->sharedGeometry->sourceMesh = batch.sourceMesh;
            atlas->sharedGeometry->vertexCount =
                static_cast<std::uint32_t>(h.geometry.vertices.size());
            atlas->sharedGeometry->indexCount =
                static_cast<std::uint32_t>(atlasIndices.size());
            atlas->sharedGeometry->childRefCount =
                static_cast<std::uint32_t>(atlas->childRefs.size());
            atlas->sharedGeometry->clusterCount = atlas->clusterCount;
            atlas->sharedGeometry->nodeCount = atlas->nodeCount;
            atlas->sharedGeometry->baseClusterCount = atlas->baseClusterCount;
            atlas->sharedGeometry->refineThresholdPixels = atlas->refineThresholdPixels;

            rhi::BufferDesc vertexDesc;
            vertexDesc.sizeBytes = h.geometry.vertices.size() * sizeof(MeshVertex);
            vertexDesc.usage = atlasGeometryUsage;
            vertexDesc.residency = deviceLocalArena ? rhi::MemoryResidency::DeviceLocal
                                                    : rhi::MemoryResidency::HostVisible;
            vertexDesc.initialData = h.geometry.vertices.data();
            atlas->sharedGeometry->vertices = device->CreateBuffer(vertexDesc);
            if (!atlas->sharedGeometry->vertices)
                return failAtlas(device->LastError());

            rhi::BufferDesc indexDesc;
            indexDesc.sizeBytes = atlasIndices.size() * sizeof(std::uint32_t);
            indexDesc.usage = atlasIndexUsage;
            indexDesc.residency = deviceLocalArena ? rhi::MemoryResidency::DeviceLocal
                                                   : rhi::MemoryResidency::HostVisible;
            indexDesc.initialData = atlasIndices.data();
            atlas->sharedGeometry->indices = device->CreateBuffer(indexDesc);
            if (!atlas->sharedGeometry->indices)
                return failAtlas(device->LastError());

            if (!createStorage(
                    atlas->sharedGeometry->childRefBuffer,
                    static_cast<std::uint64_t>((std::max)(
                        1u, static_cast<std::uint32_t>(atlas->childRefs.size()))) *
                        sizeof(GpuHierarchyChildRef),
                    atlas->childRefs.empty() ? nullptr : atlas->childRefs.data(),
                    storageUpload))
                return failAtlas(device->LastError());

            atlas->sharedGeometry->immutableBytes =
                vertexDesc.sizeBytes + indexDesc.sizeBytes +
                static_cast<std::uint64_t>((std::max)(
                    1u, static_cast<std::uint32_t>(atlas->childRefs.size()))) *
                    sizeof(GpuHierarchyChildRef);

            atlas->sharedGeometry->localNodeInputs = std::move(atlas->localNodeInputs);
            atlas->sharedGeometry->localClusterInputs = std::move(atlas->localClusterInputs);
            atlas->sharedGeometry->childRefs = std::move(atlas->childRefs);
            atlas->sharedGeometry->clusterTriangleCounts =
                std::move(atlas->clusterTriangleCounts);
            atlas->sharedGeometry->clusterSourceTriangleOffsets =
                std::move(atlas->clusterSourceTriangleOffsets);
            atlas->sharedGeometry->clusterSourceTriangleIds =
                std::move(atlas->clusterSourceTriangleIds);
            atlas->sharedGeometry->rootNodes = std::move(atlas->rootNodes);
            atlas->sharedGeometry->levelCounts = std::move(atlas->levelCounts);
            atlas->sharedGeometry->cpuImmutableBytes =
                static_cast<std::uint64_t>(atlas->sharedGeometry->localNodeInputs.size()) *
                    sizeof(GpuLodNodeInput) +
                static_cast<std::uint64_t>(atlas->sharedGeometry->localClusterInputs.size()) *
                    sizeof(GpuClusterCullInput) +
                static_cast<std::uint64_t>(atlas->sharedGeometry->childRefs.size()) *
                    sizeof(GpuHierarchyChildRef) +
                static_cast<std::uint64_t>(atlas->sharedGeometry->clusterTriangleCounts.size()) *
                    sizeof(std::uint32_t) +
                static_cast<std::uint64_t>(
                    atlas->sharedGeometry->clusterSourceTriangleOffsets.size()) *
                    sizeof(std::uint64_t) +
                static_cast<std::uint64_t>(
                    atlas->sharedGeometry->clusterSourceTriangleIds.size()) *
                    sizeof(std::uint32_t) +
                static_cast<std::uint64_t>(
                    atlas->sharedGeometry->rootNodes.size()) *
                    sizeof(std::uint32_t) +
                static_cast<std::uint64_t>(
                    atlas->sharedGeometry->levelCounts.size()) *
                    sizeof(std::uint32_t);

            blackMeshLodSharedGeometryResidentBytes_ +=
                atlas->sharedGeometry->immutableBytes;
            blackMeshLodSharedCpuResidentBytes_ +=
                atlas->sharedGeometry->cpuImmutableBytes;
            ++blackMeshLodSharedGeometryBuilds_;
            sharedLodGeometryCache_.push_back(atlas->sharedGeometry);
        }

        if (reusedSharedPayload) {
            std::vector<GpuLodNodeInput>().swap(atlas->localNodeInputs);
            std::vector<GpuClusterCullInput>().swap(atlas->localClusterInputs);
            std::vector<GpuHierarchyChildRef>().swap(atlas->childRefs);
            std::vector<std::uint32_t>().swap(atlas->clusterTriangleCounts);
            std::vector<std::uint64_t>().swap(atlas->clusterSourceTriangleOffsets);
            std::vector<std::uint32_t>().swap(atlas->clusterSourceTriangleIds);
            std::vector<std::uint32_t>().swap(atlas->rootNodes);
            std::vector<std::uint32_t>().swap(atlas->levelCounts);
        }

        atlas->vertices = atlas->sharedGeometry->vertices;
        atlas->indices = atlas->sharedGeometry->indices;
        atlas->childRefBuffer = atlas->sharedGeometry->childRefBuffer;

        std::vector<std::uint32_t> zeroFrontier;
        const std::uint16_t frontierUsage = storageUpload |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
        // Every hierarchy level writes its children into the next frontier.
        // Allocate one extra sentinel frontier for the final level as well;
        // the traversal loop always binds frontierBuffers[level + 1].
        atlas->frontierBuffers.reserve(levelRanges.size() + 1u);
        for (std::size_t level = 0; level <= levelRanges.size(); ++level) {
            const std::uint32_t capacity = level < levelRanges.size()
                ? levelRanges[level].count : 1u;
            std::vector<std::uint32_t> initial(capacity + 1u, 0u);
            if (level == 0) {
                initial[0] = static_cast<std::uint32_t>(
                    atlas->sharedGeometry->rootNodes.size());
                std::copy(atlas->sharedGeometry->rootNodes.begin(),
                          atlas->sharedGeometry->rootNodes.end(), initial.begin() + 1);
            }
            rhi::BufferHandle frontier{};
            if (!createStorage(frontier, initial.size() * sizeof(std::uint32_t),
                               initial.data(), frontierUsage))
                return failAtlas(device->LastError());
            atlas->frontierBuffers.push_back(frontier);
        }
        const std::uint16_t selectedUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        std::vector<std::uint32_t> zeroSelected(atlas->clusterCount + 1u, 0u);
        if (!createStorage(atlas->clusterBuffer,
                           static_cast<std::uint64_t>((std::max)(1u, atlas->clusterCount)) *
                               sizeof(GpuClusterCullInput),
                           atlas->clusterInputs.empty() ? nullptr : atlas->clusterInputs.data(), storageUpload) ||
            !createStorage(atlas->nodeBuffer,
                           static_cast<std::uint64_t>((std::max)(1u, atlas->nodeCount)) *
                               sizeof(GpuLodNodeInput),
                           atlas->nodeInputs.empty() ? nullptr : atlas->nodeInputs.data(),
                           storageUpload) ||
            !createStorage(atlas->selectedClustersBuffer,
                           zeroSelected.size() * sizeof(std::uint32_t), zeroSelected.data(),
                           selectedUsage))
            return failAtlas(device->LastError());
        const std::uint16_t argsUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
        const std::uint32_t initialDrawCount = 0u;
        const std::uint16_t drawCountUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
        if (!createStorage(atlas->argsBuffer,
                           static_cast<std::uint64_t>((std::max)(1u, atlas->clusterCount)) *
                               sizeof(rhi::DrawIndexedIndirectArgs),
                           nullptr, argsUsage) ||
            !createStorage(atlas->drawCountBuffer, sizeof(initialDrawCount),
                           &initialDrawCount, drawCountUsage))
            return failAtlas(device->LastError());
        if (dispatchArgsComputePipeline) {
            rhi::DispatchIndirectArgs initialDispatchArgs{1u, 1u, 1u};
            const std::uint16_t dispatchArgsUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
                static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs);
            if (!createStorage(atlas->dispatchArgsBuffer, sizeof(initialDispatchArgs),
                               &initialDispatchArgs, dispatchArgsUsage))
                return failAtlas(device->LastError());
        }
        {
            // Per-frame selection parameters: camera position, thresholds,
            // projection scale. Updated every frame via UpdateBuffer.
            std::array<float, kLodParamFloatCount> initialParams{};
            if (!createStorage(atlas->paramsBuffer, initialParams.size() * sizeof(float),
                               initialParams.data(), storageUpload))
                return failAtlas(device->LastError());
            std::array<float, 28> initialFrustum{};
            if (!createStorage(atlas->frustumBuffer, initialFrustum.size() * sizeof(float),
                               initialFrustum.data(), storageUpload))
                return failAtlas(device->LastError());
        }
        rhi::BufferDesc readbackDesc;
        readbackDesc.sizeBytes = zeroSelected.size() * sizeof(std::uint32_t);
        readbackDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        readbackDesc.residency = rhi::MemoryResidency::Readback;
        atlas->readbackBuffer = device->CreateBuffer(readbackDesc);
        if (!atlas->readbackBuffer) return failAtlas(device->LastError());
        atlas->ready = true;
        batch.lodAtlas = std::move(atlas);
        ++blackMeshLodAtlasBuilds_;
        return true;
    }

    bool ReconcileScene(const Scene& scene) {
        ++sceneReconciliations_;
        auto entities = scene.Enumerate();
        std::vector<GeometryBatch> nextBatches;
        nextBatches.reserve(entities.size());
        std::vector<MeshCacheEntry> nextCache;
        nextCache.reserve(entities.size());
        std::vector<MeshGpu> createdMeshes;
        createdMeshes.reserve(entities.size());
        std::vector<MeshGpu> expiredExistingMeshes;
        expiredExistingMeshes.reserve(meshCache.size());
        OwnerMap existingByOwner;
        OwnerMap nextByOwner;
        for (const auto& entry : meshCache) {
            if (auto owner = entry.owner.lock()) {
                auto [existing, inserted] = existingByOwner.emplace(std::move(owner), entry.gpu);
                if (!inserted && entry.gpu.vertices != existing->second.vertices) {
                    expiredExistingMeshes.push_back(entry.gpu);
                }
            } else if (entry.gpu.vertices) {
                // Expired weak owners cannot be looked up by ownership key, but
                // their GPU buffers still belong to the old cache and must retire.
                expiredExistingMeshes.push_back(entry.gpu);
            }
        }
        auto rollbackCreatedMeshes = [&] {
            for (const auto& gpu : createdMeshes) {
                device->Destroy(gpu.vertices);
                device->Destroy(gpu.indices);
            }
        };
        for (const auto& entity : entities) {
            const auto& owner = entity.instance.mesh;
            MeshGpu gpuMesh;
            auto existing = existingByOwner.find(owner);
            if (existing != existingByOwner.end()) {
                gpuMesh = existing->second;
                auto [candidate, inserted] = nextByOwner.emplace(owner, gpuMesh);
                if (inserted) nextCache.push_back({owner, candidate->second});
            } else {
                auto pending = nextByOwner.find(owner);
                if (pending != nextByOwner.end()) {
                    gpuMesh = pending->second;
                } else {
                    if (!CreateMeshGpu(*owner, gpuMesh)) {
                        rollbackCreatedMeshes();
                        return false;
                    }
                    createdMeshes.push_back(gpuMesh);
                    nextByOwner.emplace(owner, gpuMesh);
                    nextCache.push_back({owner, gpuMesh});
                }
            }
            GeometryBatch batch;
            batch.entity = entity.handle;
            batch.mesh = gpuMesh;
            batch.activeMesh = gpuMesh;
            batch.sourceMesh = owner;
            batch.activeCpuMesh = owner;
            batch.blackMeshLodEnabled = scene.IsBlackMeshLodEnabled(entity.handle);
            batch.world = entity.instance.world;

            // Preserve expensive Black-Mesh state across unrelated structural
            // scene edits. ReconcileScene rebuilds the batch vector whenever
            // entities are added/removed or LOD flags change; an unchanged
            // entity with the same mesh owner must not rebuild its CPU
            // hierarchy and GPU atlas just because a neighbor disappeared.
            if (renderedSceneIdentity_ == &scene && batch.blackMeshLodEnabled &&
                entity.handle.index < entityToBatch_.size()) {
                const std::uint32_t oldIndex = entityToBatch_[entity.handle.index];
                if (oldIndex < geometryBatches.size()) {
                    auto& oldBatch = geometryBatches[oldIndex];
                    const bool sameOwner = oldBatch.sourceMesh && owner &&
                        !oldBatch.sourceMesh.owner_before(owner) &&
                        !owner.owner_before(oldBatch.sourceMesh);
                    if (oldBatch.entity == entity.handle &&
                        oldBatch.blackMeshLodEnabled && sameOwner) {
                        batch.lodRuntime = std::move(oldBatch.lodRuntime);
                        batch.lodAtlas = std::move(oldBatch.lodAtlas);
                        batch.lodMesh = oldBatch.lodMesh;
                        oldBatch.lodMesh = {};
                    }
                }
            }
            nextBatches.push_back(std::move(batch));
        }
        // Both maps are keyed by shared ownership identity, matching the cache's
        // existing owner_before semantics. Only resources absent from the fully
        // prepared next map are retired, and only after all new uploads succeed.
        for (const auto& [owner, gpu] : existingByOwner) {
            if (nextByOwner.find(owner) == nextByOwner.end()) {
                device->Destroy(gpu.vertices);
                device->Destroy(gpu.indices);
            }
        }
        for (const auto& gpu : expiredExistingMeshes) {
            device->Destroy(gpu.vertices);
            device->Destroy(gpu.indices);
        }
        for (auto& oldBatch : geometryBatches) {
            if (oldBatch.lodMesh.vertices) device->Destroy(oldBatch.lodMesh.vertices);
            if (oldBatch.lodMesh.indices) device->Destroy(oldBatch.lodMesh.indices);
            if (oldBatch.lodAtlas) DestroyBatchLodAtlas(*oldBatch.lodAtlas);
        }
        meshCache.swap(nextCache);
        geometryBatches.swap(nextBatches);
        entityToBatch_.assign(scene.SlotCapacity(), UINT32_MAX);
        for (std::uint32_t b = 0; b < static_cast<std::uint32_t>(geometryBatches.size()); ++b) {
            const std::uint32_t idx = geometryBatches[b].entity.index;
            if (idx < entityToBatch_.size()) entityToBatch_[idx] = b;
        }
        const_cast<Scene&>(scene).ClearDirtyTransforms();
        instanceRingInitialized_.fill(false);
        for (auto& dirtyMask : instanceRingDirtyMasks_) dirtyMask.assign(scene.SlotCapacity(), 0);
        instanceRingStructureRevisions_.fill(0);
        instanceRingMeshRevisions_.fill(0);
        instanceRingTransformRevisions_.fill(0);
        instanceRingViewRevisions_.fill(0);
        viewProjectionRevision_ = 0;
        instanceBufferDirty_ = true;
        instanceFullUploadNeeded_ = true;
        renderedSceneIdentity_ = &scene;
        renderedSceneRevision = scene.Revision();
        renderedStructureRevision = scene.StructureRevision();
        renderedMeshRevision = scene.MeshRevision();
        renderedLodRevision = scene.LodRevision();
        ++renderGeometryRevision_;
        renderedTransformRevision = scene.TransformRevision();
        return true;
    }

    bool RefreshTransforms(const Scene& scene) {
        ++transformRefreshes_;
        if (scene.StructureRevision() != renderedStructureRevision ||
            scene.MeshRevision() != renderedMeshRevision ||
            scene.LodRevision() != renderedLodRevision ||
            scene.Size() != geometryBatches.size())
            return Fail("Transform-only refresh invalidated by scene structure or mesh change");
        // O(dirty) transform refresh (§4.16): touch ONLY mutated entity indices.
        // Keep the scene's dirty set intact until every affected cached
        // transform has been refreshed successfully. If validation fails
        // halfway through, the next render can retry without losing indices.
        scene.GetDirtyTransforms(dirtyEntityScratch_);
        if (!dirtyEntityScratch_.empty()) instanceBufferDirty_ = true;
        for (const std::uint32_t entityIdx : dirtyEntityScratch_) {
            if (entityIdx >= entityToBatch_.size() || entityToBatch_[entityIdx] == UINT32_MAX) continue;
            for (auto& dirtyMask : instanceRingDirtyMasks_) {
                if (entityIdx < dirtyMask.size()) dirtyMask[entityIdx] = 1;
            }
            const std::uint32_t batchIdx = entityToBatch_[entityIdx];
            if (batchIdx >= geometryBatches.size()) continue;
            auto& batch = geometryBatches[batchIdx];
            if (!scene.GetTransform(batch.entity, batch.world))
                return Fail("Transform-only refresh found a stale entity handle");
        }
        const_cast<Scene&>(scene).ClearDirtyTransforms();
        renderedSceneRevision = scene.Revision();
        renderedTransformRevision = scene.TransformRevision();
        return true;
    }

    bool UpdateBlackMeshLod() {
        blackMeshLodEntities_ = 0;
        blackMeshLodSourceLeaves_ = 0;
        blackMeshLodSimplifiedGroups_ = 0;
        blackMeshLodSourceTriangles_ = 0;
        blackMeshLodSelectedTriangles_ = 0;
        for (auto& batch : geometryBatches) {
            if (!batch.blackMeshLodEnabled) {
                batch.activeMesh = batch.mesh;
                batch.activeCpuMesh = batch.sourceMesh;
                continue;
            }
            ++blackMeshLodEntities_;
            if (!batch.lodRuntime) {
                try {
                    batch.lodRuntime = std::make_unique<mesh::BlackMeshLodRuntime>();
                } catch (const std::bad_alloc&) {
                    return Fail("Black-Mesh runtime allocation failed");
                }
                const auto initializedLod = batch.lodRuntime->Initialize(batch.sourceMesh);
                if (!initializedLod) {
                    batch.lodRuntime.reset();
                    return Fail(std::string("Black-Mesh runtime initialization failed: ") +
                        mesh::BlackMeshLodRuntimeErrorMessage(initializedLod.error) + " (" +
                        mesh::RecursiveSpatialLodErrorMessage(initializedLod.hierarchyError) +
                        "; spatial=" + mesh::SpatialLodErrorMessage(initializedLod.spatialError) +
                        "; parent=" + mesh::ParentBuildErrorMessage(initializedLod.parentError) +
                        "; simplification=" +
                        mesh::SimplificationErrorMessage(initializedLod.simplificationError) +
                        "; level=" + std::to_string(initializedLod.offendingLevel) +
                        "; group-source-triangles=" +
                        std::to_string(initializedLod.failedGroupSourceTriangles) +
                        "; group-parent-triangles=" +
                        std::to_string(initializedLod.failedGroupParentTriangles) + ")");
                }
            }
            batch.atlasDriven = gpuDrivenSupported;
            if (batch.atlasDriven) {
                // GPU-driven atlas path: LOD selection happens entirely on the
                // GPU each frame; the CPU runtime owns only the persistent
                // hierarchy/links built once above. No per-frame CPU frontier
                // stitch/merge/upload. Selected-triangle diagnostics come from
                // the validated GPU readback.
                const auto& atlasHierarchy = batch.lodRuntime->Hierarchy();
                blackMeshLodSourceTriangles_ += atlasHierarchy.baseTriangleCount;
                blackMeshLodSourceLeaves_ +=
                    static_cast<std::uint32_t>(atlasHierarchy.levels.front().groups.size());
                for (std::size_t level = 1; level < atlasHierarchy.levels.size(); ++level)
                    blackMeshLodSimplifiedGroups_ +=
                        static_cast<std::uint32_t>(atlasHierarchy.levels[level].groups.size());
                batch.activeMesh = batch.mesh;
                batch.activeCpuMesh = batch.sourceMesh;
                continue;
            }
            const auto update = batch.lodRuntime->Update(batch.world, view, projection, height);
            if (!update) {
                return Fail(std::string("Black-Mesh runtime update failed: ") +
                    mesh::BlackMeshLodRuntimeErrorMessage(update.error));
            }
            const auto& selectedCpuMesh = batch.lodRuntime->SelectedMesh();
            const bool needsLodUpload = update.geometryChanged || batch.activeCpuMesh != selectedCpuMesh;
            if (needsLodUpload) {
                // GPU-driven rendering builds one world-space cluster mesh from
                // the selected CPU representations below. Uploading this entity's
                // selected mesh separately would immediately duplicate that upload.
                if (gpuDrivenSupported) {
                    if (batch.lodMesh.vertices) device->Destroy(batch.lodMesh.vertices);
                    if (batch.lodMesh.indices) device->Destroy(batch.lodMesh.indices);
                    batch.lodMesh = {};
                } else {
                    MeshGpu nextLodMesh;
                    if (!CreateMeshGpu(*batch.lodRuntime->SelectedMesh(), nextLodMesh)) return false;
                    if (batch.lodMesh.vertices) device->Destroy(batch.lodMesh.vertices);
                    if (batch.lodMesh.indices) device->Destroy(batch.lodMesh.indices);
                    batch.lodMesh = nextLodMesh;
                }
                ++renderGeometryRevision_;
                instanceBufferDirty_ = true;
                instanceFullUploadNeeded_ = true;
            }
            if (gpuDrivenSupported) {
                // The GPU-driven scene consumes activeCpuMesh, not this per-entity
                // vertex/index handle. Keep the original GPU mesh for the safe
                // direct-render fallback without creating a second LOD upload.
                batch.activeMesh = batch.mesh;
            } else {
                if (!batch.lodMesh.vertices || !batch.lodMesh.indices)
                    return Fail("Black-Mesh runtime selected geometry without a GPU upload");
                batch.activeMesh = batch.lodMesh;
            }
            batch.activeCpuMesh = selectedCpuMesh;
            blackMeshLodSourceTriangles_ += batch.lodRuntime->Hierarchy().baseTriangleCount;
            blackMeshLodSourceLeaves_ += update.sourceLeafCount;
            blackMeshLodSimplifiedGroups_ += update.simplifiedGroupCount;
            blackMeshLodSelectedTriangles_ += update.triangleCount;
        }
        return true;
    }
    void DestroyGpuDrivenScene() {
        if (!device) { gpuDrivenScene = {}; return; }
        if (gpuDrivenScene.mesh.vertices) device->Destroy(gpuDrivenScene.mesh.vertices);
        if (gpuDrivenScene.mesh.indices) device->Destroy(gpuDrivenScene.mesh.indices);
        if (gpuDrivenScene.clusterBuffer) device->Destroy(gpuDrivenScene.clusterBuffer);
        if (gpuDrivenScene.hierarchyBuffer) device->Destroy(gpuDrivenScene.hierarchyBuffer);
        if (gpuDrivenScene.hierarchyChildrenBuffer) device->Destroy(gpuDrivenScene.hierarchyChildrenBuffer);
        for (rhi::BufferHandle frontier : gpuDrivenScene.hierarchyFrontierBuffers)
            if (frontier) device->Destroy(frontier);
        if (gpuDrivenScene.visibleClustersBuffer) device->Destroy(gpuDrivenScene.visibleClustersBuffer);
        if (gpuDrivenScene.nodeVisibilityBuffer) device->Destroy(gpuDrivenScene.nodeVisibilityBuffer);
        if (gpuDrivenScene.frustumBuffer) device->Destroy(gpuDrivenScene.frustumBuffer);
        if (gpuDrivenScene.argumentsBuffer) device->Destroy(gpuDrivenScene.argumentsBuffer);
        if (gpuDrivenScene.dispatchArgsBuffer) device->Destroy(gpuDrivenScene.dispatchArgsBuffer);
        if (gpuDrivenScene.drawCountBuffer) device->Destroy(gpuDrivenScene.drawCountBuffer);
        if (gpuDrivenScene.readbackBuffer) device->Destroy(gpuDrivenScene.readbackBuffer);
        if (gpuDrivenScene.nodeReadbackBuffer) device->Destroy(gpuDrivenScene.nodeReadbackBuffer);
        gpuDrivenScene = {};
    }

    // CPU mirror of the kLodSelect shader, operating on the same world-space
    // node records in float32 so the GPU selection and the oracle share one
    // numeric regime. Stateless single-threshold policy (hysteresis is a
    // follow-up increment; GPU selection is upload-free, so boundary flips
    // between representations carry no rebuild cost).
    static bool ValidateGpuLodEveryCameraChange() {
#if !defined(BLACK_PLATFORM_WASM)
        static const bool enabled = EnvAnsi("BLACK_ENGINE_VALIDATE_GPU_LOD") == "1";
        return enabled;
#else
        return false;
#endif
    }

    static bool ComputeLodViewState(const math::Mat4& viewMatrix,
                                    const math::Mat4& projectionMatrix,
                                    std::uint32_t viewportHeightPixels,
                                    LodViewState& output) {
        math::Vec3 cameraPosition{};
        double verticalFov = 0.0;
        double nearPlane = 0.0;
        if (viewportHeightPixels == 0u ||
            !mesh::BlackMeshLodRuntime::ComputeCameraState(
                viewMatrix, projectionMatrix, cameraPosition, verticalFov, nearPlane))
            return false;
        const double projectionScale =
            static_cast<double>(viewportHeightPixels) /
            (2.0 * std::tan(verticalFov * 0.5));
        if (!std::isfinite(projectionScale) || projectionScale <= 0.0 ||
            !std::isfinite(nearPlane) || nearPlane <= 0.0)
            return false;
        output.cameraPosition = cameraPosition;
        output.projectionScale = static_cast<float>(projectionScale);
        output.nearPlane = static_cast<float>(nearPlane);
        return std::isfinite(output.projectionScale) && output.projectionScale > 0.0f &&
               std::isfinite(output.nearPlane) && output.nearPlane > 0.0f;
    }

    static void MirrorAtlasSelection(
        const BatchLodAtlas& atlas,
        const std::array<LodViewState, kMaxLodViews>& lodViews,
        std::uint32_t lodViewCount, float refineThreshold,
        std::vector<std::uint32_t>& selected) {
        selected.clear();
        std::vector<std::uint32_t> stack(
            atlas.sharedGeometry->rootNodes.begin(),
            atlas.sharedGeometry->rootNodes.end());
        while (!stack.empty()) {
            const std::uint32_t packed = stack.back();
            stack.pop_back();
            const GpuLodNodeInput& node = atlas.nodeInputs[packed];
            float maximumPixels = 0.0f;
            for (std::uint32_t viewIndex = 0; viewIndex < lodViewCount; ++viewIndex) {
                const LodViewState& lodView = lodViews[viewIndex];
                const float dx = node.boundsMin[3] - lodView.cameraPosition.x;
                const float dy = node.boundsMax[3] - lodView.cameraPosition.y;
                const float dz = node.misc[0] - lodView.cameraPosition.z;
                const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
                const float nearest =
                    (std::max)(distance - node.misc[1], lodView.nearPlane);
                const float pixels =
                    node.misc[2] * lodView.projectionScale / nearest;
                maximumPixels = (std::max)(maximumPixels, pixels);
            }
            const bool descend = maximumPixels > refineThreshold;
            const std::uint32_t firstChild = node.meta[1];
            const std::uint32_t childCount = node.meta[2];
            for (std::uint32_t i = 0; i < childCount; ++i) {
                const GpuHierarchyChildRef& ref =
                    atlas.sharedGeometry->childRefs[firstChild + i];
                if (descend && ref.kind == 1u) {
                    stack.push_back(ref.index);
                } else if ((descend && ref.kind == 0u) || (!descend && ref.kind == 2u)) {
                    selected.push_back(ref.index);
                }
            }
        }
        std::sort(selected.begin(), selected.end());
    }

    static void ExtractGpuFrustum(const math::Mat4& matrix, mesh::ClusterFrustum& cpu,
                                  std::array<float, 28>& gpu) {
        const float raw[6][4] = {
            {matrix.at(0,0)+matrix.at(0,3), matrix.at(1,0)+matrix.at(1,3),
             matrix.at(2,0)+matrix.at(2,3), matrix.at(3,0)+matrix.at(3,3)},
            {matrix.at(0,3)-matrix.at(0,0), matrix.at(1,3)-matrix.at(1,0),
             matrix.at(2,3)-matrix.at(2,0), matrix.at(3,3)-matrix.at(3,0)},
            {matrix.at(0,1)+matrix.at(0,3), matrix.at(1,1)+matrix.at(1,3),
             matrix.at(2,1)+matrix.at(2,3), matrix.at(3,1)+matrix.at(3,3)},
            {matrix.at(0,3)-matrix.at(0,1), matrix.at(1,3)-matrix.at(1,1),
             matrix.at(2,3)-matrix.at(2,1), matrix.at(3,3)-matrix.at(3,1)},
            {matrix.at(0,2), matrix.at(1,2), matrix.at(2,2), matrix.at(3,2)},
            {matrix.at(0,3)-matrix.at(0,2), matrix.at(1,3)-matrix.at(1,2),
             matrix.at(2,3)-matrix.at(2,2), matrix.at(3,3)-matrix.at(3,2)},
        };
        for (std::size_t p = 0; p < 6; ++p) {
            const float scale = (std::max)({std::abs(raw[p][0]), std::abs(raw[p][1]),
                std::abs(raw[p][2]), std::abs(raw[p][3]), 1.0e-20f});
            const float distance = raw[p][3] + scale * 1.0e-5f;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                gpu[p * 4 + axis] = raw[p][axis];
                cpu.planes[p].normal[axis] = static_cast<double>(raw[p][axis]);
            }
            gpu[p * 4 + 3] = distance;
            cpu.planes[p].distance = static_cast<double>(distance);
        }
    }

    bool BuildGpuDrivenScene(const Scene& scene) {
#if !defined(BLACK_PLATFORM_WASM)
        const bool traceFailRec = EnvAnsi("BLACK_ENGINE_TRACE_FAILREC") == "1";
#else
        const bool traceFailRec = false;
#endif
        if (traceFailRec) std::cerr << "BTRACE DestroyGpuDrivenScene begin" << std::endl;
        DestroyGpuDrivenScene();
        if (traceFailRec) std::cerr << "BTRACE DestroyGpuDrivenScene end" << std::endl;
        std::uint32_t hierarchyFanout = 4;
        char configuredFanout[16]{};
        const DWORD configuredFanoutLength =
            GetEnvironmentVariableA("BLACK_ENGINE_GPU_CULLING_FANOUT",
                                    configuredFanout, static_cast<DWORD>(sizeof(configuredFanout)));
        if (configuredFanoutLength >= sizeof(configuredFanout))
            return Fail("BLACK_ENGINE_GPU_CULLING_FANOUT exceeds the supported input length");
        if (configuredFanoutLength != 0) {
            if (*configuredFanout) {
                char* end = nullptr;
                const unsigned long parsed = std::strtoul(configuredFanout, &end, 10);
                if (end == configuredFanout || *end != 0 || parsed < 2 || parsed > 16)
                    return Fail("BLACK_ENGINE_GPU_CULLING_FANOUT must be an integer from 2 through 16");
                hierarchyFanout = static_cast<std::uint32_t>(parsed);
            }
        }
        MeshData worldMesh;
        bool anyAtlasBatch = false;
        for (GeometryBatch& batch : geometryBatches) {
            // Atlas-driven entities render through their persistent GPU LOD
            // atlas; they are NOT merged into the world mesh (that would
            // reintroduce the per-frame CPU frontier merge/upload).
            if (batch.atlasDriven) {
                anyAtlasBatch = true;
                if (traceFailRec) std::cerr << "BTRACE EnsureBatchLodAtlas begin" << std::endl;
                if (!EnsureBatchLodAtlas(batch)) {
                    if (traceFailRec)
                        std::cerr << "BTRACE EnsureBatchLodAtlas failed: "
                                  << lastError << std::endl;
                    return false;
                }
                if (traceFailRec) std::cerr << "BTRACE EnsureBatchLodAtlas end" << std::endl;
                continue;
            }
            if (!batch.activeCpuMesh) continue;
            const MeshData& source = *batch.activeCpuMesh;
            if (source.vertices.size() > UINT32_MAX - worldMesh.vertices.size() ||
                source.indices.size() > UINT32_MAX - worldMesh.indices.size())
                return Fail("Black-Mesh GPU scene exceeds the 32-bit geometry address limit");
            const std::uint32_t baseVertex = static_cast<std::uint32_t>(worldMesh.vertices.size());
            worldMesh.vertices.reserve(worldMesh.vertices.size() + source.vertices.size());
            for (const MeshVertex& input : source.vertices) {
                MeshVertex vertex = input;
                const float x = input.position[0], y = input.position[1], z = input.position[2];
                const auto& world = batch.world;
                vertex.position[0] = x * world.at(0,0) + y * world.at(1,0) + z * world.at(2,0) + world.at(3,0);
                vertex.position[1] = x * world.at(0,1) + y * world.at(1,1) + z * world.at(2,1) + world.at(3,1);
                vertex.position[2] = x * world.at(0,2) + y * world.at(1,2) + z * world.at(2,2) + world.at(3,2);
                worldMesh.vertices.push_back(vertex);
            }
            worldMesh.indices.reserve(worldMesh.indices.size() + source.indices.size());
            for (std::uint32_t index : source.indices) worldMesh.indices.push_back(baseVertex + index);
        }
        if (worldMesh.vertices.empty() || worldMesh.indices.empty()) {
            if (!anyAtlasBatch) {
                gpuDrivenScene.sceneRevision = scene.Revision();
                gpuDrivenScene.geometryRevision = renderGeometryRevision_;
                return true;
            }
            // Atlas-only scene: there is no world-mesh geometry to cull. Leave
            // gpuDrivenScene not ready (no world buffers); the per-entity atlas
            // selection + indirect draws below are the only submissions.
            DestroyGpuDrivenScene();
            gpuDrivenScene.sceneRevision = scene.Revision();
            gpuDrivenScene.geometryRevision = renderGeometryRevision_;
            return true;
        }

        mesh::ClusteredMesh clustered;
        mesh::ClusterBuildOptions options;
        options.maxTrianglesPerCluster = 64;
        options.spatialSort = true;
        const mesh::ClusterBuildResult built = mesh::BuildClusters(worldMesh, clustered, options);
        if (!built) return Fail(std::string("Black-Mesh cluster build failed: ") +
                                mesh::ClusterBuildErrorMessage(built.error));
        if (clustered.clusters.empty()) return Fail("Black-Mesh cluster builder returned no clusters");
        mesh::ClusterHierarchy hierarchy;
        const mesh::HierarchyBuildResult hierarchyBuilt =
            mesh::BuildClusterHierarchy(clustered, hierarchy, hierarchyFanout);
        if (!hierarchyBuilt)
            return Fail(std::string("Black-Mesh hierarchy build failed: ") +
                        mesh::HierarchyBuildErrorMessage(hierarchyBuilt.error));

        MeshData clusterMesh;
        clusterMesh.vertices = clustered.vertices;
        clusterMesh.indices.reserve(clustered.indices.size());
        for (std::uint16_t index : clustered.indices) clusterMesh.indices.push_back(index);
        GpuDrivenScene next;
        auto destroyNext = [&] {
            if (next.mesh.vertices) device->Destroy(next.mesh.vertices);
            if (next.mesh.indices) device->Destroy(next.mesh.indices);
            if (next.clusterBuffer) device->Destroy(next.clusterBuffer);
            if (next.hierarchyBuffer) device->Destroy(next.hierarchyBuffer);
            if (next.hierarchyChildrenBuffer) device->Destroy(next.hierarchyChildrenBuffer);
            for (rhi::BufferHandle frontier : next.hierarchyFrontierBuffers)
                if (frontier) device->Destroy(frontier);
            if (next.visibleClustersBuffer) device->Destroy(next.visibleClustersBuffer);
            if (next.nodeVisibilityBuffer) device->Destroy(next.nodeVisibilityBuffer);
            if (next.frustumBuffer) device->Destroy(next.frustumBuffer);
            if (next.argumentsBuffer) device->Destroy(next.argumentsBuffer);
            if (next.dispatchArgsBuffer) device->Destroy(next.dispatchArgsBuffer);
            if (next.drawCountBuffer) device->Destroy(next.drawCountBuffer);
            if (next.readbackBuffer) device->Destroy(next.readbackBuffer);
            if (next.nodeReadbackBuffer) device->Destroy(next.nodeReadbackBuffer);
            next = {};
        };
        auto failNext = [&](const std::string& message) {
            destroyNext();
            return Fail(message);
        };
        if (!CreateMeshGpu(clusterMesh, next.mesh)) {
            destroyNext();
            return false;
        }

        std::vector<std::uint32_t> clusterParents(clustered.clusters.size(), UINT32_MAX);
        std::vector<std::uint32_t> nodeParents(hierarchy.nodes.size(), UINT32_MAX);
        for (std::uint32_t nodeIndex = 0; nodeIndex < hierarchy.nodes.size(); ++nodeIndex) {
            const mesh::HierarchyNode& node = hierarchy.nodes[nodeIndex];
            for (std::uint32_t childIndex = 0; childIndex < node.childCount; ++childIndex) {
                const mesh::HierarchyChild child = hierarchy.children[node.firstChild + childIndex];
                if (child.kind == mesh::HierarchyChildKind::cluster) {
                    if (child.index >= clusterParents.size() || clusterParents[child.index] != UINT32_MAX)
                        return failNext("Black-Mesh hierarchy contains an invalid or duplicate leaf parent");
                    clusterParents[child.index] = nodeIndex;
                } else {
                    if (child.index >= nodeParents.size() || nodeParents[child.index] != UINT32_MAX)
                        return failNext("Black-Mesh hierarchy contains an invalid or duplicate node parent");
                    nodeParents[child.index] = nodeIndex;
                }
            }
        }
        if (clustered.clusters.size() > 1) {
            if (hierarchy.root.kind != mesh::HierarchyChildKind::node ||
                hierarchy.root.index >= hierarchy.nodes.size() ||
                std::find(clusterParents.begin(), clusterParents.end(), UINT32_MAX) != clusterParents.end())
                return failNext("Black-Mesh GPU hierarchy is missing a leaf-to-root link");
            for (std::uint32_t i = 0; i < nodeParents.size(); ++i) {
                const bool isRoot = i == hierarchy.root.index;
                if ((isRoot && nodeParents[i] != UINT32_MAX) ||
                    (!isRoot && nodeParents[i] == UINT32_MAX))
                    return failNext("Black-Mesh GPU hierarchy contains a disconnected node");
            }
        }
        // Build a breadth-first GPU order. Unlike sorting by stored height,
// BFS guarantees every node child is written to exactly the next frontier,
// including unbalanced subtrees.
        std::vector<std::uint32_t> nodeOrder;
        std::vector<std::uint32_t> nodeDepth;
        nodeOrder.reserve(hierarchy.nodes.size());
        nodeDepth.reserve(hierarchy.nodes.size());
        if (hierarchy.root.kind == mesh::HierarchyChildKind::node) {
            std::vector<std::pair<std::uint32_t, std::uint32_t>> queue;
            std::vector<std::uint8_t> visited(hierarchy.nodes.size(), 0);
            queue.emplace_back(hierarchy.root.index, 0u);
            for (std::size_t cursor = 0; cursor < queue.size(); ++cursor) {
                const auto [nodeIndex, bfsDepth] = queue[cursor];
                if (nodeIndex >= hierarchy.nodes.size() || visited[nodeIndex])
                    return failNext("Black-Mesh hierarchy BFS found an invalid or repeated node");
                visited[nodeIndex] = 1;
                nodeOrder.push_back(nodeIndex);
                nodeDepth.push_back(bfsDepth);
                const mesh::HierarchyNode& node = hierarchy.nodes[nodeIndex];
                for (std::uint32_t childOffset = 0; childOffset < node.childCount; ++childOffset) {
                    const mesh::HierarchyChild child =
                        hierarchy.children[node.firstChild + childOffset];
                    if (child.kind == mesh::HierarchyChildKind::node) {
                        if (child.index >= hierarchy.nodes.size() || visited[child.index])
                            return failNext("Black-Mesh hierarchy BFS found a cycle or invalid child");
                        queue.emplace_back(child.index, bfsDepth + 1u);
                    }
                }
            }
            if (nodeOrder.size() != hierarchy.nodes.size())
                return failNext("Black-Mesh hierarchy BFS could not reach every node from the root");
        } else if (!hierarchy.nodes.empty()) {
            return failNext("Black-Mesh cluster root unexpectedly owns hierarchy nodes");
        }
        std::vector<std::uint32_t> nodeRemap(hierarchy.nodes.size(), UINT32_MAX);
        for (std::uint32_t packed = 0; packed < nodeOrder.size(); ++packed)
            nodeRemap[nodeOrder[packed]] = packed;
        struct HierarchyLevelRange { std::uint32_t first; std::uint32_t count; std::uint32_t level; };
        std::vector<HierarchyLevelRange> hierarchyLevelRanges;
        for (std::uint32_t packed = 0; packed < nodeOrder.size(); ++packed) {
            const std::uint32_t bfsDepth = nodeDepth[packed];
            if (hierarchyLevelRanges.empty() || hierarchyLevelRanges.back().level != bfsDepth)
                hierarchyLevelRanges.push_back({packed, 1, bfsDepth});
            else
                ++hierarchyLevelRanges.back().count;
        }
        std::vector<GpuHierarchyNodeInput> hierarchyInputs(hierarchy.nodes.size());
        std::vector<GpuHierarchyChildRef> hierarchyChildRefs;
        hierarchyChildRefs.reserve(hierarchy.children.size());
        for (std::uint32_t packed = 0; packed < nodeOrder.size(); ++packed) {
            const std::uint32_t oldIndex = nodeOrder[packed];
            const mesh::HierarchyNode& node = hierarchy.nodes[oldIndex];
            GpuHierarchyNodeInput& input = hierarchyInputs[packed];
            for (int axis = 0; axis < 3; ++axis) {
                input.boundsMin[axis] = node.bounds.min[axis];
                input.boundsMax[axis] = node.bounds.max[axis];
            }
            const std::uint32_t oldParent = nodeParents[oldIndex];
            input.meta[0] = oldParent == UINT32_MAX ? UINT32_MAX : nodeRemap[oldParent];
            input.meta[1] = node.level;
            input.meta[2] = packed;
            input.meta[3] = static_cast<std::uint32_t>(hierarchyChildRefs.size());
            input.children[0] = node.childCount;
            if (input.meta[0] != UINT32_MAX && input.meta[0] >= packed)
                return failNext("Black-Mesh top-down packing placed a child before its parent");
            for (std::uint32_t childOffset = 0; childOffset < node.childCount; ++childOffset) {
                const mesh::HierarchyChild child =
                    hierarchy.children[node.firstChild + childOffset];
                if (child.kind == mesh::HierarchyChildKind::node) {
                    if (child.index >= nodeRemap.size() || nodeRemap[child.index] == UINT32_MAX ||
                        nodeRemap[child.index] <= packed)
                        return failNext("Black-Mesh hierarchy child was not packed after its parent");
                    hierarchyChildRefs.push_back({nodeRemap[child.index], 1u});
                } else {
                    if (child.index >= clustered.clusters.size())
                        return failNext("Black-Mesh hierarchy references an invalid leaf cluster");
                    hierarchyChildRefs.push_back({child.index, 0u});
                }
            }
        }
        std::vector<GpuClusterCullInput> clusterInputs(clustered.clusters.size());
        for (std::size_t i = 0; i < clustered.clusters.size(); ++i) {
            const mesh::MeshCluster& cluster = clustered.clusters[i];
            auto& input = clusterInputs[i];
            for (int axis = 0; axis < 3; ++axis) {
                input.boundsMin[axis] = cluster.bounds.min[axis];
                input.boundsMax[axis] = cluster.bounds.max[axis];
            }
            input.draw[0] = cluster.indexCount;
            input.draw[1] = cluster.indexOffset;
            input.draw[2] = cluster.vertexOffset;
            input.draw[3] = clusterParents[i] == UINT32_MAX ? UINT32_MAX : nodeRemap[clusterParents[i]];
        }
        const std::uint32_t clusterCount = static_cast<std::uint32_t>(clustered.clusters.size());
        const std::uint32_t nodeCount = static_cast<std::uint32_t>(hierarchy.nodes.size());
        const std::uint64_t argsBytes = static_cast<std::uint64_t>(clusterCount) *
                                        sizeof(rhi::DrawIndexedIndirectArgs);
        auto createStorage = [&](rhi::BufferHandle& output, std::uint64_t bytes,
                                 const void* initial, std::uint16_t usage) -> bool {
            rhi::BufferDesc desc;
            desc.sizeBytes = bytes;
            desc.usage = usage;
            desc.residency = rhi::MemoryResidency::DeviceLocal;
            desc.initialData = initial;
            output = device->CreateBuffer(desc);
            return static_cast<bool>(output);
        };
        const std::uint16_t storageUpload = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
                                            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        const std::uint16_t nodeVisibilityUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        const std::uint32_t rootNodeIndex =
            hierarchy.root.kind == mesh::HierarchyChildKind::node
                ? nodeRemap[hierarchy.root.index] : UINT32_MAX;
        const std::uint32_t rootClusterIndex =
            hierarchy.root.kind == mesh::HierarchyChildKind::cluster
                ? hierarchy.root.index : UINT32_MAX;
        std::vector<std::uint32_t> zeroNodeVisibility((std::max)(1u, nodeCount), 0u);
        if (!createStorage(next.clusterBuffer, clusterInputs.size() * sizeof(GpuClusterCullInput),
                           clusterInputs.data(), storageUpload) ||
            !createStorage(next.hierarchyBuffer,
                           static_cast<std::uint64_t>((std::max)(1u, nodeCount)) * sizeof(GpuHierarchyNodeInput),
                           hierarchyInputs.empty() ? nullptr : hierarchyInputs.data(), storageUpload) ||
            !createStorage(next.hierarchyChildrenBuffer,
                           static_cast<std::uint64_t>((std::max)(1u, static_cast<std::uint32_t>(hierarchyChildRefs.size()))) *
                               sizeof(GpuHierarchyChildRef),
                           hierarchyChildRefs.empty() ? nullptr : hierarchyChildRefs.data(), storageUpload) ||
            !createStorage(next.frustumBuffer, sizeof(float) * 28, nullptr, storageUpload) ||
            !createStorage(next.nodeVisibilityBuffer,
                           static_cast<std::uint64_t>(zeroNodeVisibility.size()) * sizeof(std::uint32_t),
                           zeroNodeVisibility.data(), nodeVisibilityUsage))
            return failNext(device->LastError());

        next.hierarchyLevelCounts.reserve(hierarchyLevelRanges.size());
        for (const HierarchyLevelRange& range : hierarchyLevelRanges)
            next.hierarchyLevelCounts.push_back(range.count);

        const std::uint16_t frontierUsage = storageUpload |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
        next.hierarchyFrontierBuffers.reserve(hierarchyLevelRanges.size() + 1);
        for (std::size_t level = 0; level <= hierarchyLevelRanges.size(); ++level) {
            const std::uint32_t capacity = level < hierarchyLevelRanges.size()
                ? hierarchyLevelRanges[level].count : 1u;
            std::vector<std::uint32_t> initialFrontier(static_cast<std::size_t>(capacity) + 1, 0u);
            if (level == 0 && rootNodeIndex != UINT32_MAX) {
                initialFrontier[0] = 1u;
                initialFrontier[1] = rootNodeIndex;
            }
            rhi::BufferHandle frontier{};
            if (!createStorage(frontier, initialFrontier.size() * sizeof(std::uint32_t),
                               initialFrontier.data(), frontierUsage))
                return failNext(device->LastError());
            next.hierarchyFrontierBuffers.push_back(frontier);
        }

        std::vector<std::uint32_t> initialVisibleClusters(static_cast<std::size_t>(clusterCount) + 1, 0u);
        if (rootClusterIndex != UINT32_MAX) {
            initialVisibleClusters[0] = 1u;
            initialVisibleClusters[1] = rootClusterIndex;
        }
        if (!createStorage(next.visibleClustersBuffer,
                           initialVisibleClusters.size() * sizeof(std::uint32_t),
                           initialVisibleClusters.data(), storageUpload))
            return failNext(device->LastError());

        const std::uint16_t argsUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
        const std::uint32_t initialDrawCount = 0u;
        const std::uint16_t drawCountUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
        if (!createStorage(next.argumentsBuffer, argsBytes, nullptr, argsUsage) ||
            !createStorage(next.drawCountBuffer, sizeof(initialDrawCount), &initialDrawCount, drawCountUsage))
            return failNext(device->LastError());

        if (dispatchArgsComputePipeline) {
            rhi::DispatchIndirectArgs initialDispatchArgs{1u, 1u, 1u};
            const std::uint16_t dispatchArgsUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
                static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs);
            if (!createStorage(next.dispatchArgsBuffer, sizeof(initialDispatchArgs),
                               &initialDispatchArgs, dispatchArgsUsage))
                return failNext(device->LastError());
        }

        rhi::BufferDesc readbackDesc;
        readbackDesc.sizeBytes = argsBytes + sizeof(std::uint32_t);
        readbackDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        readbackDesc.residency = rhi::MemoryResidency::Readback;
        next.readbackBuffer = device->CreateBuffer(readbackDesc);
        if (!next.readbackBuffer) return failNext(device->LastError());
        rhi::BufferDesc nodeReadbackDesc;
        nodeReadbackDesc.sizeBytes = (static_cast<std::uint64_t>((std::max)(1u, nodeCount)) +
            hierarchyLevelRanges.size()) * sizeof(std::uint32_t);
        nodeReadbackDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        nodeReadbackDesc.residency = rhi::MemoryResidency::Readback;
        next.nodeReadbackBuffer = device->CreateBuffer(nodeReadbackDesc);
        if (!next.nodeReadbackBuffer) return failNext(device->LastError());
        next.clustered = std::move(clustered);
        next.hierarchy = std::move(hierarchy);
        next.clusterCount = clusterCount;
        next.rootNodeIndex = rootNodeIndex;
        next.rootClusterIndex = rootClusterIndex;
        if (rootClusterIndex != UINT32_MAX && rootClusterIndex >= clusterCount)
            return failNext("Black-Mesh root cluster index is invalid");
        next.fanout = hierarchyFanout;
        next.sceneRevision = scene.Revision();
        next.geometryRevision = renderGeometryRevision_;
        next.ready = true;
        gpuDrivenScene = std::move(next);
        return true;
    }

    bool Render(const Scene& scene) {
        if (!initialized) return Fail("Renderer not initialized");
#if !defined(BLACK_PLATFORM_WASM)
        const bool traceFailRec = EnvAnsi("BLACK_ENGINE_TRACE_FAILREC") == "1";
#else
        const bool traceFailRec = false;
#endif
        if (traceFailRec)
            std::cerr << "RTRACE start sceneRev=" << scene.Revision()
                      << " renderedRev=" << renderedSceneRevision << std::endl;
        directDrawCalls_ = 0;
        instancedDrawCalls_ = 0;
        gpuIndirectDrawCalls_ = 0;
        blackMeshLodEntities_ = 0;
        blackMeshLodSourceLeaves_ = 0;
        blackMeshLodSimplifiedGroups_ = 0;
        blackMeshLodSourceTriangles_ = 0;
        blackMeshLodSelectedTriangles_ = 0;
        instancesSubmitted_ = 0;
        bufferUpdateBytes_ = 0;
        gpuIndirectRecordCpuNanoseconds_ = 0;
        frameArena_.Reset();
        if (renderedSceneIdentity_ != &scene) {
            if (!ReconcileScene(scene)) return false;
        } else if (scene.Revision() != renderedSceneRevision) {
            if (scene.StructureRevision() != renderedStructureRevision ||
                scene.MeshRevision() != renderedMeshRevision ||
                scene.LodRevision() != renderedLodRevision) {
                if (!ReconcileScene(scene)) return false;
            } else if (scene.TransformRevision() != renderedTransformRevision) {
                if (!RefreshTransforms(scene)) return false;
            } else {
                return Fail("Scene revision changed without a classified change");
            }
        }
        if (traceFailRec) std::cerr << "RTRACE scene-sync done" << std::endl;
        if (traceFailRec) std::cerr << "RTRACE UpdateBlackMeshLod begin" << std::endl;
        if (!UpdateBlackMeshLod()) return false;
        if (traceFailRec) std::cerr << "RTRACE UpdateBlackMeshLod end" << std::endl;
        if (gpuDrivenSupported &&
            (gpuDrivenScene.sceneRevision != scene.Revision() ||
             gpuDrivenScene.geometryRevision != renderGeometryRevision_)) {
            if (traceFailRec) std::cerr << "RTRACE BuildGpuDrivenScene begin" << std::endl;
            if (!BuildGpuDrivenScene(scene)) {
                if (traceFailRec)
                    std::cerr << "RTRACE BuildGpuDrivenScene failed: "
                              << lastError << std::endl;
                return false;
            }
            if (traceFailRec) std::cerr << "RTRACE BuildGpuDrivenScene end" << std::endl;
        }
        const bool gpuDrivenReady = gpuDrivenSupported && gpuDrivenScene.ready;
        // The world-mesh GPU path needs real buffers; atlas-only scenes keep
        // gpuDrivenScene not ready and render purely through the atlases.
        const bool worldMeshReady = gpuDrivenReady && gpuDrivenScene.mesh.vertices;
        const math::Mat4 viewProjection = math::Multiply(view, projection);
        const bool viewProjectionChanged =
            std::memcmp(viewProjection.values.data(), cachedViewProj_.values.data(), sizeof(math::Mat4)) != 0;
        mesh::ClusterFrustum cpuFrustum;
        std::array<float, 28> gpuFrustum{};
        std::vector<std::uint32_t> oracleVisibleClusters;
        std::vector<std::uint32_t> hierarchyOracleVisibleClusters;
        const bool validateGpuCulling = worldMeshReady && !gpuDrivenScene.oracleValidated;
        if (worldMeshReady) {
            ExtractGpuFrustum(viewProjection, cpuFrustum, gpuFrustum);
            float gpuClusterCapacityBits = 0.0f;
            static_assert(sizeof(gpuClusterCapacityBits) == sizeof(gpuDrivenScene.clusterCount));
            std::memcpy(&gpuClusterCapacityBits, &gpuDrivenScene.clusterCount,
                        sizeof(gpuClusterCapacityBits));
            gpuFrustum[24] = gpuClusterCapacityBits; // compacted visible payload capacity
            gpuFrustum[25] = gpuClusterCapacityBits; // cluster-record capacity
            gpuFrustum[26] = gpuClusterCapacityBits; // indirect-argument capacity
            if (validateGpuCulling) {
                const mesh::ClusterCullResult flatOracle = mesh::CullClustersFlat(
                    gpuDrivenScene.clustered, cpuFrustum, oracleVisibleClusters);
                if (!flatOracle) return Fail(std::string("Black-Mesh CPU flat oracle failed: ") +
                    mesh::ClusterCullErrorMessage(flatOracle.error));
                const mesh::ClusterCullResult hierarchyOracle = mesh::CullClustersHierarchy(
                    gpuDrivenScene.clustered, gpuDrivenScene.hierarchy, cpuFrustum,
                    hierarchyOracleVisibleClusters);
                if (!hierarchyOracle) return Fail(std::string("Black-Mesh CPU hierarchy oracle failed: ") +
                    mesh::ClusterCullErrorMessage(hierarchyOracle.error));
                std::sort(hierarchyOracleVisibleClusters.begin(), hierarchyOracleVisibleClusters.end());
                if (hierarchyOracleVisibleClusters != oracleVisibleClusters)
                    return Fail("Black-Mesh CPU hierarchy and flat culling oracles disagree");
            }
            if (!device->UpdateBuffer(gpuDrivenScene.frustumBuffer, 0, gpuFrustum.data(), sizeof(gpuFrustum)))
                return Fail(device->LastError());
            const std::uint32_t zeroCounter = 0u;
            if (validateGpuCulling) {
                std::vector<std::uint32_t> zeroVisibility(
                    (std::max)(1u, static_cast<std::uint32_t>(gpuDrivenScene.hierarchy.nodes.size())), 0u);
                if (!device->UpdateBuffer(gpuDrivenScene.nodeVisibilityBuffer, 0, zeroVisibility.data(),
                                          zeroVisibility.size() * sizeof(std::uint32_t)))
                    return Fail(device->LastError());
            }
            if (!device->UpdateBuffer(gpuDrivenScene.drawCountBuffer, 0, &zeroCounter, sizeof(zeroCounter)) ||
                !device->UpdateBuffer(gpuDrivenScene.visibleClustersBuffer, 0, &zeroCounter, sizeof(zeroCounter)))
                return Fail(device->LastError());
            for (rhi::BufferHandle frontier : gpuDrivenScene.hierarchyFrontierBuffers) {
                if (!device->UpdateBuffer(frontier, 0, &zeroCounter, sizeof(zeroCounter)))
                    return Fail(device->LastError());
            }
            if (gpuDrivenScene.rootNodeIndex != UINT32_MAX) {
                const std::uint32_t rootFrontier[2] = {1u, gpuDrivenScene.rootNodeIndex};
                if (!device->UpdateBuffer(gpuDrivenScene.hierarchyFrontierBuffers[0], 0,
                                          rootFrontier, sizeof(rootFrontier)))
                    return Fail(device->LastError());
            } else if (gpuDrivenScene.rootClusterIndex != UINT32_MAX) {
                const std::uint32_t rootCluster[2] = {1u, gpuDrivenScene.rootClusterIndex};
                if (!device->UpdateBuffer(gpuDrivenScene.visibleClustersBuffer, 0,
                                          rootCluster, sizeof(rootCluster)))
                    return Fail(device->LastError());
            }
        }

        // --- GPU LOD atlas per-frame selection state --------------------------
        std::vector<BatchLodAtlas*> activeAtlases;
        for (GeometryBatch& batch : geometryBatches)
            if (batch.atlasDriven && batch.lodAtlas && batch.lodAtlas->ready)
                activeAtlases.push_back(batch.lodAtlas.get());
        std::array<LodViewState, kMaxLodViews> atlasLodViews{};
        std::uint32_t atlasLodViewCount = 0;
        bool atlasValidate = false;
        if (!activeAtlases.empty()) {
            if (!ComputeLodViewState(view, projection, height, atlasLodViews[0]))
                return Fail("Black-Mesh GPU atlas selection received an invalid primary camera");
            atlasLodViewCount = 1u;
            for (std::size_t i = 0; i < additionalLodViewCount; ++i) {
                const RendererLodView& additional = additionalLodViews[i];
                const std::uint32_t viewportHeightPixels =
                    additional.viewportHeightPixels != 0u
                    ? additional.viewportHeightPixels : height;
                if (!ComputeLodViewState(
                        additional.view, additional.projection, viewportHeightPixels,
                        atlasLodViews[atlasLodViewCount]))
                    return Fail("Black-Mesh GPU atlas selection received an invalid auxiliary camera");
                ++atlasLodViewCount;
            }
            // Re-validate against the CPU mirror whenever the camera/view set
            // or an entity transform moved, or when a new atlas has not been
            // validated yet. Auxiliary views can only request more detail.
            // GPU readback + CPU coverage validation is deliberately opt-in
            // for ordinary primary-camera motion, but changing the LOD-view set
            // always validates once so diagnostics never report stale selection.
            atlasValidate = viewProjectionChanged && ValidateGpuLodEveryCameraChange();
            for (const BatchLodAtlas* atlas : activeAtlases)
                if (!atlas->oracleValidated) atlasValidate = true;
            if (atlasValidationTransformRevision != scene.TransformRevision())
                atlasValidate = true;
            if (atlasValidationLodViewRevision != lodViewRevision)
                atlasValidate = true;
            mesh::ClusterFrustum atlasCpuFrustum;
            std::array<float, 28> atlasGpuFrustum{};
            ExtractGpuFrustum(viewProjection, atlasCpuFrustum, atlasGpuFrustum);
            const std::uint32_t zeroCounter = 0u;
            for (BatchLodAtlas* atlas : activeAtlases) {
                float nodeCountBits = 0.0f;
                float clusterCountBits = 0.0f;
                static_assert(sizeof(nodeCountBits) == sizeof(atlas->nodeCount));
                std::memcpy(&nodeCountBits, &atlas->nodeCount, sizeof(nodeCountBits));
                std::memcpy(&clusterCountBits, &atlas->clusterCount, sizeof(clusterCountBits));
                atlasGpuFrustum[24] = clusterCountBits; // selected payload capacity
                atlasGpuFrustum[25] = clusterCountBits; // cluster-record capacity
                atlasGpuFrustum[26] = clusterCountBits; // indirect-argument capacity
                if (!device->UpdateBuffer(atlas->frustumBuffer, 0, atlasGpuFrustum.data(),
                                          atlasGpuFrustum.size() * sizeof(float)))
                    return Fail(device->LastError());
                float viewCountBits = 0.0f;
                static_assert(sizeof(viewCountBits) == sizeof(atlasLodViewCount));
                std::memcpy(&viewCountBits, &atlasLodViewCount, sizeof(viewCountBits));
                std::array<float, kLodParamFloatCount> params{};
                params[0] = atlas->refineThresholdPixels;
                params[1] = viewCountBits;
                params[2] = nodeCountBits;
                params[3] = clusterCountBits;
                for (std::uint32_t viewIndex = 0;
                     viewIndex < atlasLodViewCount; ++viewIndex) {
                    const LodViewState& lodView = atlasLodViews[viewIndex];
                    const std::size_t base = 4u + static_cast<std::size_t>(viewIndex) * 8u;
                    params[base + 0u] = lodView.cameraPosition.x;
                    params[base + 1u] = lodView.cameraPosition.y;
                    params[base + 2u] = lodView.cameraPosition.z;
                    params[base + 3u] = lodView.projectionScale;
                    params[base + 4u] = lodView.nearPlane;
                }
                if (!device->UpdateBuffer(atlas->paramsBuffer, 0, params.data(),
                                          params.size() * sizeof(float)))
                    return Fail(device->LastError());
                if (!device->UpdateBuffer(atlas->drawCountBuffer, 0, &zeroCounter,
                                          sizeof(zeroCounter)))
                    return Fail(device->LastError());
                std::uint32_t zeroSelected[1] = {0u};
                if (!device->UpdateBuffer(atlas->selectedClustersBuffer, 0, zeroSelected,
                                          sizeof(zeroSelected)))
                    return Fail(device->LastError());
                for (std::size_t level = 1; level < atlas->frontierBuffers.size(); ++level) {
                    if (!device->UpdateBuffer(atlas->frontierBuffers[level], 0, &zeroCounter,
                                              sizeof(zeroCounter)))
                        return Fail(device->LastError());
                }
                // Frontier zero is immutable: its root list was uploaded
                // once when the atlas was built. Only child frontiers need
                // their counters reset each frame.
            }
            if (atlasValidate) {
                atlasValidationTransformRevision = scene.TransformRevision();
                atlasValidationLodViewRevision = lodViewRevision;
            }
        }

        FrameGraph graph;
        FrameGraphResource colorResource{}, depthResource{}, swapChainResource{};
        FrameGraphPass scenePass{}, compositePass{};
        CompiledFrameGraph compiledGraph;
        rhi::TextureHandle frameColor{};
        bool transientLeaseActive = false;
        struct TransientLeaseGuard {
            TransientTextureAllocator* allocator;
            rhi::TextureHandle* texture;
            bool* active;
            ~TransientLeaseGuard() {
                if (allocator && texture && active && *active) allocator->CancelAcquire(*texture);
            }
        } transientLeaseGuard{&transientTextures, &frameColor, &transientLeaseActive};
        if (offscreenFrameGraphEnabled) {
            rhi::TextureDesc colorDesc;
            colorDesc.width = width;
            colorDesc.height = height;
            colorDesc.format = rhi::TextureFormat::RGBA8_Unorm;
            colorDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                              static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
            rhi::TextureDesc depthGraphDesc;
            depthGraphDesc.width = width;
            depthGraphDesc.height = height;
            depthGraphDesc.format = rhi::TextureFormat::Depth32_Float;
            depthGraphDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
            rhi::TextureDesc swapChainGraphDesc = colorDesc;
            swapChainGraphDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::CopyDestination);

            std::string allocatorError;
            if (!transientTextures.Acquire(frameColor, allocatorError)) return Fail(allocatorError);
            transientLeaseActive = true;

            FrameGraphResourceDesc colorResourceDesc;
            colorResourceDesc.texture = colorDesc;
            colorResourceDesc.transient = true;
            colorResource = graph.CreateResource("scene-color", colorResourceDesc);
            FrameGraphResourceDesc depthResourceDesc;
            depthResourceDesc.texture = depthGraphDesc;
            depthResourceDesc.imported = false;
            depthResourceDesc.transient = false;
            depthResource = graph.CreateResource("scene-depth", depthResourceDesc);
            FrameGraphResourceDesc swapChainResourceDesc;
            swapChainResourceDesc.texture = swapChainGraphDesc;
            swapChainResourceDesc.imported = true;
            swapChainResourceDesc.transient = false;
            swapChainResourceDesc.hasInitialUsage = true;
            swapChainResourceDesc.initialUsage = FrameGraphUsage::Present;
            swapChainResource = graph.CreateResource("swap-chain", swapChainResourceDesc);
            scenePass = graph.AddPass("scene", {
                {colorResource, FrameGraphUsage::ColorAttachmentWrite},
                {depthResource, FrameGraphUsage::DepthAttachmentWrite}});
            compositePass = graph.AddPass("composite-copy", {
                {colorResource, FrameGraphUsage::CopySource},
                {swapChainResource, FrameGraphUsage::CopyDestination}}, {scenePass});
            std::string graphError;
            if (!graph.Compile(compiledGraph, graphError)) return Fail(graphError);
            if (compiledGraph.executionOrder.size() != 2 ||
                compiledGraph.executionOrder[0] != scenePass ||
                compiledGraph.executionOrder[1] != compositePass)
                return Fail("FrameGraph produced an unexpected pass order");
        }

        const rhi::CommandListHandle commandList = device->BeginCommandList();
        if (!commandList) return Fail(device->LastError());
        const bool gpuTimingActive = device->SupportsGpuTimestamps();
        if (gpuTimingActive &&
            !device->BeginGpuTimestamp(commandList, rhi::GpuTimestampScope::Frame))
            return Fail(device->LastError());
        if (worldMeshReady) {
            if (gpuTimingActive &&
                !device->BeginGpuTimestamp(commandList, rhi::GpuTimestampScope::Compute))
                return Fail(device->LastError());
            const std::uint32_t nodeCount =
                static_cast<std::uint32_t>(gpuDrivenScene.hierarchy.nodes.size());
            const std::uint64_t clusterBytes = static_cast<std::uint64_t>(gpuDrivenScene.clusterCount) *
                                               sizeof(GpuClusterCullInput);
            const std::uint64_t hierarchyBytes =
                static_cast<std::uint64_t>((std::max)(1u, nodeCount)) * sizeof(GpuHierarchyNodeInput);
            const std::uint64_t childReferenceBytes =
                static_cast<std::uint64_t>((std::max)(1u,
                    static_cast<std::uint32_t>(gpuDrivenScene.hierarchy.children.size()))) *
                    sizeof(GpuHierarchyChildRef);
            const std::uint64_t visibilityBytes =
                static_cast<std::uint64_t>((std::max)(1u, nodeCount)) * sizeof(std::uint32_t);
            const std::uint64_t visibleClusterBytes =
                (static_cast<std::uint64_t>(gpuDrivenScene.clusterCount) + 1u) * sizeof(std::uint32_t);
            const std::uint64_t argsBytes = static_cast<std::uint64_t>(gpuDrivenScene.clusterCount) *
                                            sizeof(rhi::DrawIndexedIndirectArgs);
            if (!device->TransitionBuffer(commandList, gpuDrivenScene.clusterBuffer, rhi::BufferState::StorageRead) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.hierarchyBuffer, rhi::BufferState::StorageRead) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.hierarchyChildrenBuffer, rhi::BufferState::StorageRead) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.frustumBuffer, rhi::BufferState::StorageRead) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.argumentsBuffer, rhi::BufferState::StorageWrite) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.nodeVisibilityBuffer, rhi::BufferState::StorageWrite) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.drawCountBuffer, rhi::BufferState::StorageWrite))
                return Fail(device->LastError());

            // Each dispatch consumes only the compacted visible-node frontier
            // produced by the previous depth. Child references preserve tree
            // topology; invisible parents never enqueue their descendants.
            for (std::size_t level = 0; level < gpuDrivenScene.hierarchyLevelCounts.size(); ++level) {
                const std::uint32_t levelCapacity = gpuDrivenScene.hierarchyLevelCounts[level];
                const std::uint32_t nextCapacity = level + 1 < gpuDrivenScene.hierarchyLevelCounts.size()
                    ? gpuDrivenScene.hierarchyLevelCounts[level + 1] : 1u;
                const std::uint64_t activeBytes =
                    (static_cast<std::uint64_t>(levelCapacity) + 1u) * sizeof(std::uint32_t);
                const std::uint64_t nextBytes =
                    (static_cast<std::uint64_t>(nextCapacity) + 1u) * sizeof(std::uint32_t);
                const rhi::BufferHandle activeFrontier = gpuDrivenScene.hierarchyFrontierBuffers[level];
                const rhi::BufferHandle nextFrontier = gpuDrivenScene.hierarchyFrontierBuffers[level + 1];
                if (dispatchArgsComputePipeline && gpuDrivenScene.dispatchArgsBuffer) {
                    const rhi::DispatchIndirectArgs dispatchArgsSize{1u, 1u, 1u};
                    if (!device->TransitionBuffer(commandList, activeFrontier, rhi::BufferState::StorageRead) ||
                        !device->TransitionBuffer(commandList, gpuDrivenScene.dispatchArgsBuffer,
                                                  rhi::BufferState::StorageWrite) ||
                        !device->BindComputePipeline(commandList, dispatchArgsComputePipeline) ||
                        !device->BindStorageBuffer(commandList, 0, activeFrontier, 0, activeBytes) ||
                        !device->BindStorageBuffer(commandList, 1, gpuDrivenScene.dispatchArgsBuffer, 0,
                                                   sizeof(dispatchArgsSize)) ||
                        !device->Dispatch(commandList, 1, 1, 1) ||
                        !device->TransitionBuffer(commandList, gpuDrivenScene.dispatchArgsBuffer,
                                                  rhi::BufferState::IndirectArgument))
                        return Fail(device->LastError());
                }
                if (!device->TransitionBuffer(commandList, activeFrontier, rhi::BufferState::StorageRead) ||
                    !device->TransitionBuffer(commandList, nextFrontier, rhi::BufferState::StorageWrite) ||
                    !device->TransitionBuffer(commandList, gpuDrivenScene.visibleClustersBuffer,
                                              rhi::BufferState::StorageReadWrite) ||
                    !device->TransitionBuffer(commandList, gpuDrivenScene.nodeVisibilityBuffer,
                                              rhi::BufferState::StorageWrite) ||
                    !device->BindComputePipeline(commandList, hierarchyComputePipeline) ||
                    !device->BindStorageBuffer(commandList, 0, activeFrontier, 0, activeBytes) ||
                    !device->BindStorageBuffer(commandList, 1, gpuDrivenScene.hierarchyBuffer, 0, hierarchyBytes) ||
                    !device->BindStorageBuffer(commandList, 2, gpuDrivenScene.hierarchyChildrenBuffer, 0,
                                               childReferenceBytes) ||
                    !device->BindStorageBuffer(commandList, 3, gpuDrivenScene.frustumBuffer, 0, sizeof(gpuFrustum)) ||
                    !device->BindStorageBuffer(commandList, 4, nextFrontier, 0, nextBytes) ||
                    !device->BindStorageBuffer(commandList, 5, gpuDrivenScene.visibleClustersBuffer, 0,
                                               visibleClusterBytes) ||
                    !device->BindStorageBuffer(commandList, 6, gpuDrivenScene.nodeVisibilityBuffer, 0,
                                               visibilityBytes) ||
                    !(dispatchArgsComputePipeline && gpuDrivenScene.dispatchArgsBuffer
                        ? device->DispatchIndirect(commandList, gpuDrivenScene.dispatchArgsBuffer, 0)
                        : device->Dispatch(commandList, (levelCapacity + 63u) / 64u, 1, 1)))
                    return Fail(device->LastError());
            }

            if (dispatchArgsComputePipeline && gpuDrivenScene.dispatchArgsBuffer) {
                const rhi::DispatchIndirectArgs dispatchArgsSize{1u, 1u, 1u};
                if (!device->TransitionBuffer(commandList, gpuDrivenScene.visibleClustersBuffer,
                                              rhi::BufferState::StorageRead) ||
                    !device->TransitionBuffer(commandList, gpuDrivenScene.dispatchArgsBuffer,
                                              rhi::BufferState::StorageWrite) ||
                    !device->BindComputePipeline(commandList, dispatchArgsComputePipeline) ||
                    !device->BindStorageBuffer(commandList, 0, gpuDrivenScene.visibleClustersBuffer, 0,
                                               visibleClusterBytes) ||
                    !device->BindStorageBuffer(commandList, 1, gpuDrivenScene.dispatchArgsBuffer, 0,
                                               sizeof(dispatchArgsSize)) ||
                    !device->Dispatch(commandList, 1, 1, 1) ||
                    !device->TransitionBuffer(commandList, gpuDrivenScene.dispatchArgsBuffer,
                                              rhi::BufferState::IndirectArgument))
                    return Fail(device->LastError());
            }
            if (!device->TransitionBuffer(commandList, gpuDrivenScene.visibleClustersBuffer,
                                          rhi::BufferState::StorageRead) ||
                !device->BindComputePipeline(commandList, leafComputePipeline) ||
                !device->BindStorageBuffer(commandList, 0, gpuDrivenScene.visibleClustersBuffer, 0,
                                           visibleClusterBytes) ||
                !device->BindStorageBuffer(commandList, 1, gpuDrivenScene.clusterBuffer, 0, clusterBytes) ||
                !device->BindStorageBuffer(commandList, 2, gpuDrivenScene.frustumBuffer, 0, sizeof(gpuFrustum)) ||
                !device->BindStorageBuffer(commandList, 3, gpuDrivenScene.argumentsBuffer, 0, argsBytes) ||
                !device->BindStorageBuffer(commandList, 4, gpuDrivenScene.drawCountBuffer, 0,
                                           sizeof(std::uint32_t)) ||
                !(dispatchArgsComputePipeline && gpuDrivenScene.dispatchArgsBuffer
                    ? device->DispatchIndirect(commandList, gpuDrivenScene.dispatchArgsBuffer, 0)
                    : device->Dispatch(commandList, (gpuDrivenScene.clusterCount + 63u) / 64u, 1, 1)) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.argumentsBuffer, rhi::BufferState::IndirectArgument) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.drawCountBuffer, rhi::BufferState::IndirectArgument))
                return Fail(device->LastError());
            if (gpuTimingActive &&
                !device->EndGpuTimestamp(commandList, rhi::GpuTimestampScope::Compute))
                return Fail(device->LastError());
        }

        // --- GPU LOD atlas selection + leaf passes (D3D12/Vulkan) --------------
        // Per depth: dispatch-args derive the frontier dispatch size, then the
        // selection pass keeps a node's coarse clusters or descends into its
        // children by projected error. The leaf pass frustum-culls the selected
        // clusters and writes the indirect draw arguments.
        if (!activeAtlases.empty()) {
            const bool ownComputeScope = !worldMeshReady;
            if (ownComputeScope && gpuTimingActive &&
                !device->BeginGpuTimestamp(commandList, rhi::GpuTimestampScope::Compute))
                return Fail(device->LastError());
            for (BatchLodAtlas* atlas : activeAtlases) {
                const std::uint64_t clusterBytes =
                    static_cast<std::uint64_t>((std::max)(1u, atlas->clusterCount)) *
                    sizeof(GpuClusterCullInput);
                const std::uint64_t nodeBytes =
                    static_cast<std::uint64_t>((std::max)(1u, atlas->nodeCount)) *
                    sizeof(GpuLodNodeInput);
                const std::uint64_t childRefBytes =
                    static_cast<std::uint64_t>((std::max)(1u,
                        static_cast<std::uint32_t>(
                            atlas->sharedGeometry->childRefs.size()))) *
                    sizeof(GpuHierarchyChildRef);
                const std::uint64_t paramsBytes =
                    sizeof(float) * kLodParamFloatCount;
                const std::uint64_t selectedBytes =
                    (static_cast<std::uint64_t>(atlas->clusterCount) + 1u) * sizeof(std::uint32_t);
                const std::uint64_t argsBytes =
                    static_cast<std::uint64_t>((std::max)(1u, atlas->clusterCount)) *
                    sizeof(rhi::DrawIndexedIndirectArgs);
                if (!device->TransitionBuffer(commandList, atlas->clusterBuffer, rhi::BufferState::StorageRead) ||
                    !device->TransitionBuffer(commandList, atlas->nodeBuffer, rhi::BufferState::StorageRead) ||
                    !device->TransitionBuffer(commandList, atlas->childRefBuffer, rhi::BufferState::StorageRead) ||
                    !device->TransitionBuffer(commandList, atlas->paramsBuffer, rhi::BufferState::StorageRead) ||
                    !device->TransitionBuffer(commandList, atlas->frustumBuffer, rhi::BufferState::StorageRead) ||
                    !device->TransitionBuffer(commandList, atlas->argsBuffer, rhi::BufferState::StorageWrite) ||
                    !device->TransitionBuffer(commandList, atlas->drawCountBuffer, rhi::BufferState::StorageWrite))
                    return Fail(device->LastError());
                for (std::size_t level = 0;
                     level < atlas->sharedGeometry->levelCounts.size(); ++level) {
                    const std::uint32_t levelCapacity =
                        atlas->sharedGeometry->levelCounts[level];
                    const std::uint32_t nextCapacity =
                        level + 1 < atlas->sharedGeometry->levelCounts.size()
                        ? atlas->sharedGeometry->levelCounts[level + 1] : 1u;
                    const std::uint64_t activeBytes =
                        (static_cast<std::uint64_t>(levelCapacity) + 1u) * sizeof(std::uint32_t);
                    const std::uint64_t nextBytes =
                        (static_cast<std::uint64_t>(nextCapacity) + 1u) * sizeof(std::uint32_t);
                    const rhi::BufferHandle activeFrontier = atlas->frontierBuffers[level];
                    const rhi::BufferHandle nextFrontier = atlas->frontierBuffers[level + 1];
                    if (dispatchArgsComputePipeline && atlas->dispatchArgsBuffer) {
                        const rhi::DispatchIndirectArgs dispatchArgsSize{1u, 1u, 1u};
                        if (!device->TransitionBuffer(commandList, activeFrontier, rhi::BufferState::StorageRead) ||
                            !device->TransitionBuffer(commandList, atlas->dispatchArgsBuffer,
                                                      rhi::BufferState::StorageWrite) ||
                            !device->BindComputePipeline(commandList, dispatchArgsComputePipeline) ||
                            !device->BindStorageBuffer(commandList, 0, activeFrontier, 0, activeBytes) ||
                            !device->BindStorageBuffer(commandList, 1, atlas->dispatchArgsBuffer, 0,
                                                       sizeof(dispatchArgsSize)) ||
                            !device->Dispatch(commandList, 1, 1, 1) ||
                            !device->TransitionBuffer(commandList, atlas->dispatchArgsBuffer,
                                                      rhi::BufferState::IndirectArgument))
                            return Fail(device->LastError());
                    }
                    if (!device->TransitionBuffer(commandList, activeFrontier, rhi::BufferState::StorageRead) ||
                        !device->TransitionBuffer(commandList, nextFrontier, rhi::BufferState::StorageWrite) ||
                        !device->TransitionBuffer(commandList, atlas->selectedClustersBuffer,
                                                  rhi::BufferState::StorageReadWrite) ||
                        !device->BindComputePipeline(commandList, lodSelectComputePipeline) ||
                        !device->BindStorageBuffer(commandList, 0, activeFrontier, 0, activeBytes) ||
                        !device->BindStorageBuffer(commandList, 1, atlas->nodeBuffer, 0, nodeBytes) ||
                        !device->BindStorageBuffer(commandList, 2, atlas->childRefBuffer, 0, childRefBytes) ||
                        !device->BindStorageBuffer(commandList, 3, atlas->paramsBuffer, 0, paramsBytes) ||
                        !device->BindStorageBuffer(commandList, 4, nextFrontier, 0, nextBytes) ||
                        !device->BindStorageBuffer(commandList, 5, atlas->selectedClustersBuffer, 0,
                                                   selectedBytes) ||
                        !(dispatchArgsComputePipeline && atlas->dispatchArgsBuffer
                            ? device->DispatchIndirect(commandList, atlas->dispatchArgsBuffer, 0)
                            : device->Dispatch(commandList, (levelCapacity + 63u) / 64u, 1, 1)))
                        return Fail(device->LastError());
                }
                if (dispatchArgsComputePipeline && atlas->dispatchArgsBuffer) {
                    const rhi::DispatchIndirectArgs dispatchArgsSize{1u, 1u, 1u};
                    if (!device->TransitionBuffer(commandList, atlas->selectedClustersBuffer,
                                                  rhi::BufferState::StorageRead) ||
                        !device->TransitionBuffer(commandList, atlas->dispatchArgsBuffer,
                                                  rhi::BufferState::StorageWrite) ||
                        !device->BindComputePipeline(commandList, dispatchArgsComputePipeline) ||
                        !device->BindStorageBuffer(commandList, 0, atlas->selectedClustersBuffer, 0,
                                                   selectedBytes) ||
                        !device->BindStorageBuffer(commandList, 1, atlas->dispatchArgsBuffer, 0,
                                                   sizeof(dispatchArgsSize)) ||
                        !device->Dispatch(commandList, 1, 1, 1) ||
                        !device->TransitionBuffer(commandList, atlas->dispatchArgsBuffer,
                                                  rhi::BufferState::IndirectArgument))
                        return Fail(device->LastError());
                }
                if (!device->TransitionBuffer(commandList, atlas->selectedClustersBuffer,
                                              rhi::BufferState::StorageRead) ||
                    !device->BindComputePipeline(commandList, leafComputePipeline) ||
                    !device->BindStorageBuffer(commandList, 0, atlas->selectedClustersBuffer, 0,
                                               selectedBytes) ||
                    !device->BindStorageBuffer(commandList, 1, atlas->clusterBuffer, 0, clusterBytes) ||
                    !device->BindStorageBuffer(commandList, 2, atlas->frustumBuffer, 0,
                                               sizeof(float) * 28) ||
                    !device->BindStorageBuffer(commandList, 3, atlas->argsBuffer, 0, argsBytes) ||
                    !device->BindStorageBuffer(commandList, 4, atlas->drawCountBuffer, 0,
                                               sizeof(std::uint32_t)) ||
                    !(dispatchArgsComputePipeline && atlas->dispatchArgsBuffer
                        ? device->DispatchIndirect(commandList, atlas->dispatchArgsBuffer, 0)
                        : device->Dispatch(commandList, (atlas->clusterCount + 63u) / 64u, 1, 1)) ||
                    !device->TransitionBuffer(commandList, atlas->argsBuffer, rhi::BufferState::IndirectArgument) ||
                    !device->TransitionBuffer(commandList, atlas->drawCountBuffer, rhi::BufferState::IndirectArgument))
                    return Fail(device->LastError());
            }
            if (ownComputeScope && gpuTimingActive &&
                !device->EndGpuTimestamp(commandList, rhi::GpuTimestampScope::Compute))
                return Fail(device->LastError());
        }
        std::unique_ptr<FrameGraphExecution> graphExecution;
        if (offscreenFrameGraphEnabled) {
            std::vector<rhi::TextureHandle> graphResources(graph.ResourceCount());
            graphResources[colorResource.index] = frameColor;
            graphResources[depthResource.index] = depth;
            graphExecution = std::make_unique<FrameGraphExecution>(
                *device, commandList, compiledGraph, std::move(graphResources));
        }
        const float clearColor[4] = {0.025f, 0.035f, 0.055f, 1.0f};
        if (offscreenFrameGraphEnabled) {
            std::string graphError;
            if (!graphExecution->BeginPass(scenePass, graphError)) return Fail(graphError);
            if (!device->BeginTextureRenderPass(commandList, frameColor, depth, clearColor))
                return Fail(device->LastError());
        } else {
            if (!device->BeginRenderPass(commandList, swapChain, depth, clearColor))
                return Fail(device->LastError());
        }
        device->SetViewport(commandList, width, height);
        device->SetPipeline(commandList, pipeline);

        // Auto-instancing (§4.13) + FrameArena (§4.6a):
        // Pack all WVP matrices into a linear frame-arena slab and group
        // consecutive identical MeshGpu draws into a single DrawIndexedInstanced
        // call on Tier 2+ backends (collapsing 20,000 draws -> 1 draw).
        if (viewProjectionChanged) {
            cachedViewProj_ = viewProjection;
            ++viewProjectionRevision_;
            instanceBufferDirty_ = true;
            instanceFullUploadNeeded_ = true;
        }
        const std::size_t batchCount = geometryBatches.size();
        const bool canHardwareInstance = batchCount > 1 &&
            rhi::HasFeature(rhi::TierFeatures(device->CapabilityTier()), rhi::Feature::Instancing) &&
            device->SupportsInstanceStream() && device->SupportsBufferUpdates() &&
            device->SupportsCompletionWait();

        if (worldMeshReady) {
            device->BindInstanceBuffer(commandList, {}, 0);
            device->SetPushConstants(commandList, viewProjection.values.data(), 64);
            device->BindVertexBuffer(commandList, gpuDrivenScene.mesh.vertices, sizeof(MeshVertex));
            device->BindIndexBuffer(commandList, gpuDrivenScene.mesh.indices);
            if (gpuTimingActive &&
                !device->BeginGpuTimestamp(commandList, rhi::GpuTimestampScope::IndirectDraw))
                return Fail(device->LastError());
            const auto indirectRecordBegin = std::chrono::steady_clock::now();
            const bool indirectDrawRecorded = device->SupportsIndirectDrawCount()
                ? (device->TransitionBuffer(commandList, gpuDrivenScene.drawCountBuffer,
                                            rhi::BufferState::IndirectArgument) &&
                   device->DrawIndexedIndirectCount(commandList, gpuDrivenScene.argumentsBuffer, 0,
                       gpuDrivenScene.drawCountBuffer, 0, gpuDrivenScene.clusterCount,
                       sizeof(rhi::DrawIndexedIndirectArgs)))
                : device->DrawIndexedIndirect(commandList, gpuDrivenScene.argumentsBuffer, 0,
                       gpuDrivenScene.clusterCount, sizeof(rhi::DrawIndexedIndirectArgs));
            const auto indirectRecordEnd = std::chrono::steady_clock::now();
            gpuIndirectRecordCpuNanoseconds_ = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    indirectRecordEnd - indirectRecordBegin).count());
            if (!indirectDrawRecorded) return Fail(device->LastError());
            if (gpuTimingActive &&
                !device->EndGpuTimestamp(commandList, rhi::GpuTimestampScope::IndirectDraw))
                return Fail(device->LastError());
            gpuIndirectDrawCalls_ = 1;
            instancesSubmitted_ = gpuDrivenScene.clusterCount;
            // Atlas draws: one indirect count draw per atlas-driven entity.
            // Geometry is local-space; each draw supplies that entity's WVP.
            for (BatchLodAtlas* atlas : activeAtlases) {
                device->BindInstanceBuffer(commandList, {}, 0);
                const math::Mat4 atlasWvp = math::Multiply(atlas->world, viewProjection);
                device->SetPushConstants(commandList, atlasWvp.values.data(), 64);
                device->BindVertexBuffer(commandList, atlas->vertices, sizeof(MeshVertex));
                device->BindIndexBuffer(commandList, atlas->indices);
                if (!device->TransitionBuffer(commandList, atlas->drawCountBuffer,
                                              rhi::BufferState::IndirectArgument))
                    return Fail(device->LastError());
                if (!device->DrawIndexedIndirectCount(commandList, atlas->argsBuffer, 0,
                        atlas->drawCountBuffer, 0, atlas->clusterCount,
                        sizeof(rhi::DrawIndexedIndirectArgs)))
                    return Fail(device->LastError());
                ++gpuIndirectDrawCalls_;
                instancesSubmitted_ += atlas->lastSelectedClusters;
            }
        } else if (!activeAtlases.empty()) {
            // Atlas-only scene: no world-mesh geometry; the atlas indirect
            // draws are the only submissions. Timestamp scopes are frame-wide:
            // one IndirectDraw pair covers every atlas draw in this frame.
            if (gpuTimingActive &&
                !device->BeginGpuTimestamp(commandList, rhi::GpuTimestampScope::IndirectDraw))
                return Fail(device->LastError());
            const auto indirectRecordBegin = std::chrono::steady_clock::now();
            for (BatchLodAtlas* atlas : activeAtlases) {
                device->BindInstanceBuffer(commandList, {}, 0);
                const math::Mat4 atlasWvp = math::Multiply(atlas->world, viewProjection);
                device->SetPushConstants(commandList, atlasWvp.values.data(), 64);
                device->BindVertexBuffer(commandList, atlas->vertices, sizeof(MeshVertex));
                device->BindIndexBuffer(commandList, atlas->indices);
                if (!device->TransitionBuffer(commandList, atlas->drawCountBuffer,
                                              rhi::BufferState::IndirectArgument) ||
                    !device->DrawIndexedIndirectCount(commandList, atlas->argsBuffer, 0,
                        atlas->drawCountBuffer, 0, atlas->clusterCount,
                        sizeof(rhi::DrawIndexedIndirectArgs)))
                    return Fail(device->LastError());
                ++gpuIndirectDrawCalls_;
                instancesSubmitted_ += atlas->lastSelectedClusters;
            }
            const auto indirectRecordEnd = std::chrono::steady_clock::now();
            gpuIndirectRecordCpuNanoseconds_ = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    indirectRecordEnd - indirectRecordBegin).count());
            if (gpuTimingActive &&
                !device->EndGpuTimestamp(commandList, rhi::GpuTimestampScope::IndirectDraw))
                return Fail(device->LastError());
        } else if (canHardwareInstance) {
            // Dirty transforms are tracked per entity and per ring slot by
            // RefreshTransforms. Do not expand the global "some data changed"
            // flag into a full-ring invalidation: that would turn one transform
            // edit into O(scene size) uploads on every slot.
            const std::size_t activeSlot = instanceRingCursor_;
            if (instanceRingFenceValues_[activeSlot] > device->CompletedValue() &&
                !device->WaitForValue(instanceRingFenceValues_[activeSlot]))
                return Fail(device->LastError());
            rhi::BufferHandle activeInstanceBuffer = instanceRingBuffers_[activeSlot];
            const bool slotStructureChanged = !instanceRingInitialized_[activeSlot] ||
                instanceRingStructureRevisions_[activeSlot] != scene.StructureRevision() ||
                instanceRingMeshRevisions_[activeSlot] != scene.MeshRevision() ||
                instanceRingViewRevisions_[activeSlot] != viewProjectionRevision_;
            if (instanceRingDirtyMasks_[activeSlot].size() != entityToBatch_.size())
                instanceRingDirtyMasks_[activeSlot].assign(entityToBatch_.size(), std::uint8_t{1});
            const bool slotNeedsFullUpload = slotStructureChanged || !instanceRingInitialized_[activeSlot];
            if (viewProjectionChanged) {
                std::fill(instanceRingDirtyMasks_[activeSlot].begin(),
                          instanceRingDirtyMasks_[activeSlot].end(), std::uint8_t{0});
            }
            if (instanceBufferDirty_ || !activeInstanceBuffer || slotNeedsFullUpload) {
                if (instanceFullUploadNeeded_ || !activeInstanceBuffer || slotNeedsFullUpload) {
                    math::Mat4* packedWvps = frameArena_.AllocateArray<math::Mat4>(batchCount);
                    if (!packedWvps && batchCount)
                        return Fail("FrameArena instance transform allocation failed");
                    std::size_t validCount = 0;
                    cachedInstancedRuns_.clear();
                    cachedInstancedRuns_.reserve(batchCount);

                    for (std::size_t i = 0; i < batchCount; ++i) {
                        const auto& batch = geometryBatches[i];
                        if (!batch.activeMesh.vertices) continue;
                        packedWvps[validCount] = math::Multiply(batch.world, viewProjection);
                        if (!cachedInstancedRuns_.empty() &&
                            cachedInstancedRuns_.back().mesh.vertices == batch.activeMesh.vertices &&
                            cachedInstancedRuns_.back().mesh.indices == batch.activeMesh.indices) {
                            cachedInstancedRuns_.back().count++;
                        } else {
                            cachedInstancedRuns_.push_back({batch.activeMesh, static_cast<std::uint32_t>(validCount), 1u});
                        }
                        ++validCount;
                    }
                    cachedValidInstanceCount_ = validCount;

                    if (validCount > 0) {
                        const std::size_t bytesNeeded = validCount * sizeof(math::Mat4);
                        if (instanceRingCapacities_[activeSlot] < bytesNeeded || !activeInstanceBuffer) {
                            if (activeInstanceBuffer) device->Destroy(activeInstanceBuffer);
                            rhi::BufferDesc instDesc;
                            instDesc.sizeBytes = bytesNeeded;
                            instDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
                            instDesc.residency = rhi::MemoryResidency::HostVisible;
                            instDesc.persistentMap = true;
                            instDesc.initialData = packedWvps;
                            activeInstanceBuffer = device->CreateBuffer(instDesc);
                            if (!activeInstanceBuffer) return Fail(device->LastError());
                            instanceRingBuffers_[activeSlot] = activeInstanceBuffer;
                            instanceRingCapacities_[activeSlot] = bytesNeeded;
                        } else {
                            if (!device->UpdateBuffer(activeInstanceBuffer, 0, packedWvps, bytesNeeded))
                                return Fail(device->LastError());
                            bufferUpdateBytes_ += bytesNeeded;
                        }
                    }
                    instanceFullUploadNeeded_ = false;
                    std::fill(instanceRingDirtyMasks_[activeSlot].begin(),
                              instanceRingDirtyMasks_[activeSlot].end(), std::uint8_t{0});
                } else if (cachedValidInstanceCount_ > 0) {
                    // Catch this slot up using its private dirty mask; the per-slot
                    // fence above proves the storage is writable.
                    for (std::uint32_t entityIdx = 0;
                         entityIdx < instanceRingDirtyMasks_[activeSlot].size(); ++entityIdx) {
                        if (!instanceRingDirtyMasks_[activeSlot][entityIdx]) continue;
                        if (entityIdx >= entityToBatch_.size()) continue;
                        const std::uint32_t batchIdx = entityToBatch_[entityIdx];
                        if (batchIdx >= geometryBatches.size()) continue;
                        const auto& batch = geometryBatches[batchIdx];
                        if (!batch.activeMesh.vertices) continue;
                        const math::Mat4 updatedWvp = math::Multiply(batch.world, viewProjection);
                        const std::uint64_t byteOffset = static_cast<std::uint64_t>(batchIdx) * sizeof(math::Mat4);
                        if (!device->UpdateBuffer(activeInstanceBuffer, byteOffset,
                                                  updatedWvp.values.data(), sizeof(math::Mat4)))
                            return Fail(device->LastError());
                        bufferUpdateBytes_ += sizeof(math::Mat4);
                        instanceRingDirtyMasks_[activeSlot][entityIdx] = 0;
                    }
                }
                instanceRingInitialized_[activeSlot] = true;
                instanceRingStructureRevisions_[activeSlot] = scene.StructureRevision();
                instanceRingMeshRevisions_[activeSlot] = scene.MeshRevision();
                instanceRingTransformRevisions_[activeSlot] = scene.TransformRevision();
                instanceRingViewRevisions_[activeSlot] = viewProjectionRevision_;
                instanceBufferDirty_ = false;
            } else if (cachedValidInstanceCount_ > 0) {
                // Apply the active slot's accumulated dirty transforms before binding.
                for (std::uint32_t entityIdx = 0;
                     entityIdx < instanceRingDirtyMasks_[activeSlot].size(); ++entityIdx) {
                    if (!instanceRingDirtyMasks_[activeSlot][entityIdx]) continue;
                    if (entityIdx >= entityToBatch_.size()) continue;
                    const std::uint32_t batchIdx = entityToBatch_[entityIdx];
                    if (batchIdx >= geometryBatches.size()) continue;
                    const auto& batch = geometryBatches[batchIdx];
                    if (!batch.activeMesh.vertices) continue;
                    const math::Mat4 updatedWvp = math::Multiply(batch.world, viewProjection);
                    const std::uint64_t byteOffset = static_cast<std::uint64_t>(batchIdx) * sizeof(math::Mat4);
                    if (!device->UpdateBuffer(activeInstanceBuffer, byteOffset,
                                              updatedWvp.values.data(), sizeof(math::Mat4)))
                        return Fail(device->LastError());
                    bufferUpdateBytes_ += sizeof(math::Mat4);
                    instanceRingDirtyMasks_[activeSlot][entityIdx] = 0;
                }
                instanceRingTransformRevisions_[activeSlot] = scene.TransformRevision();
            }

            if (cachedValidInstanceCount_ > 0 && activeInstanceBuffer) {
                const math::Mat4 zeroMatrix{};
                device->SetPushConstants(commandList, zeroMatrix.values.data(), 64);
                device->BindInstanceBuffer(commandList, activeInstanceBuffer, sizeof(math::Mat4));

                rhi::BufferHandle lastVertexBuffer{};
                rhi::BufferHandle lastIndexBuffer{};
                for (const auto& run : cachedInstancedRuns_) {
                    if (run.mesh.vertices != lastVertexBuffer) {
                        device->BindVertexBuffer(commandList, run.mesh.vertices, sizeof(MeshVertex));
                        lastVertexBuffer = run.mesh.vertices;
                    }
                    if (run.mesh.indices != lastIndexBuffer) {
                        device->BindIndexBuffer(commandList, run.mesh.indices);
                        lastIndexBuffer = run.mesh.indices;
                    }
                    device->DrawIndexedInstanced(commandList, run.mesh.indexCount,
                                                 run.count, run.firstInstance);
                    ++instancedDrawCalls_;
                    instancesSubmitted_ += run.count;
                }
                device->BindInstanceBuffer(commandList, {}, 0);
            }
        } else {
            device->BindInstanceBuffer(commandList, {}, 0);
            rhi::BufferHandle lastVertexBuffer{};
            rhi::BufferHandle lastIndexBuffer{};
            std::uint32_t lastVertexStride = 0;
            for (const auto& batch : geometryBatches) {
                if (!batch.activeMesh.vertices) continue;
                const math::Mat4 worldViewProjection = math::Multiply(batch.world, viewProjection);
                device->SetPushConstants(commandList, worldViewProjection.values.data(), 64);
                if (batch.activeMesh.vertices != lastVertexBuffer
                    || sizeof(MeshVertex) != lastVertexStride) {
                    device->BindVertexBuffer(commandList, batch.activeMesh.vertices, sizeof(MeshVertex));
                    lastVertexBuffer = batch.activeMesh.vertices;
                    lastVertexStride = sizeof(MeshVertex);
                }
                if (batch.activeMesh.indices != lastIndexBuffer) {
                    device->BindIndexBuffer(commandList, batch.activeMesh.indices);
                    lastIndexBuffer = batch.activeMesh.indices;
                }
                device->DrawIndexed(commandList, batch.activeMesh.indexCount);
                ++directDrawCalls_;
                ++instancesSubmitted_;
            }
        }
        frameArenaHighWaterBytes_ = (std::max)(frameArenaHighWaterBytes_, frameArena_.UsedBytes());
        device->EndRenderPass(commandList);
        if (offscreenFrameGraphEnabled) {
            std::string graphError;
            if (!graphExecution->EndPass(scenePass, graphError)) return Fail(graphError);
            if (!graphExecution->BeginPass(compositePass, graphError)) return Fail(graphError);
            if (!device->CopyTextureToSwapChain(commandList, frameColor, swapChain))
                return Fail(device->LastError());
            if (!graphExecution->EndPass(compositePass, graphError)) return Fail(graphError);
            if (!graphExecution->Complete(graphError)) return Fail(graphError);
        }
        if (worldMeshReady) {
            if (validateGpuCulling) {
                if (!device->TransitionBuffer(commandList, gpuDrivenScene.argumentsBuffer, rhi::BufferState::CopySource) ||
                    !device->CopyBuffer(commandList, gpuDrivenScene.argumentsBuffer, 0,
                                        gpuDrivenScene.readbackBuffer, 0,
                                        static_cast<std::uint64_t>(gpuDrivenScene.clusterCount) *
                                            sizeof(rhi::DrawIndexedIndirectArgs)) ||
                    !device->TransitionBuffer(commandList, gpuDrivenScene.drawCountBuffer,
                                              rhi::BufferState::CopySource) ||
                    !device->CopyBuffer(commandList, gpuDrivenScene.drawCountBuffer, 0,
                                        gpuDrivenScene.readbackBuffer,
                                        static_cast<std::uint64_t>(gpuDrivenScene.clusterCount) *
                                            sizeof(rhi::DrawIndexedIndirectArgs),
                                        sizeof(std::uint32_t)) ||
                    !device->TransitionBuffer(commandList, gpuDrivenScene.readbackBuffer, rhi::BufferState::HostRead))
                    return Fail(device->LastError());
                const std::uint32_t nodeCount =
                    static_cast<std::uint32_t>(gpuDrivenScene.hierarchy.nodes.size());
                if (nodeCount != 0) {
                    if (!device->TransitionBuffer(commandList, gpuDrivenScene.nodeVisibilityBuffer,
                                                  rhi::BufferState::CopySource) ||
                        !device->TransitionBuffer(commandList, gpuDrivenScene.nodeReadbackBuffer,
                                                  rhi::BufferState::CopyDestination) ||
                        !device->CopyBuffer(commandList, gpuDrivenScene.nodeVisibilityBuffer, 0,
                                            gpuDrivenScene.nodeReadbackBuffer, 0,
                                            static_cast<std::uint64_t>(nodeCount) * sizeof(std::uint32_t)))
                        return Fail(device->LastError());
                    for (std::size_t level = 0; level < gpuDrivenScene.hierarchyLevelCounts.size(); ++level) {
                        if (!device->TransitionBuffer(commandList,
                                gpuDrivenScene.hierarchyFrontierBuffers[level], rhi::BufferState::CopySource) ||
                            !device->CopyBuffer(commandList, gpuDrivenScene.hierarchyFrontierBuffers[level], 0,
                                gpuDrivenScene.nodeReadbackBuffer,
                                (static_cast<std::uint64_t>(nodeCount) + level) * sizeof(std::uint32_t),
                                sizeof(std::uint32_t)))
                            return Fail(device->LastError());
                    }
                    if (!device->TransitionBuffer(commandList, gpuDrivenScene.nodeReadbackBuffer,
                                                  rhi::BufferState::HostRead))
                        return Fail(device->LastError());
                }
                if (!device->TransitionBuffer(commandList, gpuDrivenScene.argumentsBuffer,
                                              rhi::BufferState::Undefined))
                    return Fail(device->LastError());
            } else if (!device->TransitionBuffer(commandList, gpuDrivenScene.argumentsBuffer,
                                                  rhi::BufferState::Undefined)) {
                return Fail(device->LastError());
            }
            if (gpuDrivenScene.dispatchArgsBuffer &&
                !device->TransitionBuffer(commandList, gpuDrivenScene.dispatchArgsBuffer,
                                              rhi::BufferState::Undefined))
                return Fail(device->LastError());
            if (!device->TransitionBuffer(commandList, gpuDrivenScene.drawCountBuffer, rhi::BufferState::Undefined))
                return Fail(device->LastError());
            if (!device->TransitionBuffer(commandList, gpuDrivenScene.clusterBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.hierarchyBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.hierarchyChildrenBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.visibleClustersBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.nodeVisibilityBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, gpuDrivenScene.frustumBuffer, rhi::BufferState::Undefined))
                return Fail(device->LastError());
            for (rhi::BufferHandle frontier : gpuDrivenScene.hierarchyFrontierBuffers) {
                if (!device->TransitionBuffer(commandList, frontier, rhi::BufferState::Undefined))
                    return Fail(device->LastError());
            }
        }
        // Atlas buffers: return everything to Undefined for the next frame's
        // transitions. On validation frames the selected-cluster list is
        // copied to a readback buffer first (mirroring the world-mesh oracle
        // copy pattern above).
        for (BatchLodAtlas* atlas : activeAtlases) {
            if (!device->TransitionBuffer(commandList, atlas->argsBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, atlas->drawCountBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, atlas->clusterBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, atlas->nodeBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, atlas->childRefBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, atlas->paramsBuffer, rhi::BufferState::Undefined) ||
                !device->TransitionBuffer(commandList, atlas->frustumBuffer, rhi::BufferState::Undefined))
                return Fail(device->LastError());
            if (atlasValidate) {
                // The readback buffer is HostRead after the previous oracle
                // frame. Re-enter CopyDestination before writing this frame's
                // selected-cluster snapshot.
                if (!device->TransitionBuffer(commandList, atlas->readbackBuffer,
                                              rhi::BufferState::CopyDestination) ||
                    !device->TransitionBuffer(commandList, atlas->selectedClustersBuffer,
                                              rhi::BufferState::CopySource) ||
                    !device->CopyBuffer(commandList, atlas->selectedClustersBuffer, 0,
                                        atlas->readbackBuffer, 0,
                                        (static_cast<std::uint64_t>(atlas->clusterCount) + 1u) *
                                            sizeof(std::uint32_t)) ||
                    !device->TransitionBuffer(commandList, atlas->readbackBuffer,
                                              rhi::BufferState::HostRead) ||
                    !device->TransitionBuffer(commandList, atlas->selectedClustersBuffer,
                                              rhi::BufferState::Undefined))
                    return Fail(device->LastError());
            } else if (!device->TransitionBuffer(commandList, atlas->selectedClustersBuffer,
                                                 rhi::BufferState::Undefined)) {
                return Fail(device->LastError());
            }
            if (atlas->dispatchArgsBuffer &&
                !device->TransitionBuffer(commandList, atlas->dispatchArgsBuffer,
                                          rhi::BufferState::Undefined))
                return Fail(device->LastError());
            for (rhi::BufferHandle frontier : atlas->frontierBuffers) {
                if (!device->TransitionBuffer(commandList, frontier, rhi::BufferState::Undefined))
                    return Fail(device->LastError());
            }
        }
        if (gpuTimingActive &&
            !device->EndGpuTimestamp(commandList, rhi::GpuTimestampScope::Frame))
            return Fail(device->LastError());
        device->EndCommandList(commandList);
        const std::uint64_t fence = device->Submit(commandList);
        if (!fence) return Fail(device->LastError());

        // A successful submission owns an acquired swapchain image until
        // Present. Post-submit validation/readback can still fail; never strand
        // that image on an early return (Vulkan would poison the next acquire).
        // The guard intentionally ignores cleanup-Present errors because the
        // original validation/backend error is the diagnostic that caused the
        // frame to abort.
        struct SubmittedFramePresentGuard {
            rhi::IDevice* device = nullptr;
            rhi::SwapChainHandle swapChain{};
            bool active = true;
            ~SubmittedFramePresentGuard() {
                if (active && device) (void)device->Present(swapChain);
            }
        } submittedFramePresentGuard{device.get(), swapChain, true};

        if (offscreenFrameGraphEnabled) {
            transientTextures.MarkSubmitted(frameColor, fence);
            transientLeaseActive = false;
        }
        if (!gpuDrivenReady && canHardwareInstance && cachedValidInstanceCount_ > 0) {
            instanceRingFenceValues_[instanceRingCursor_] = fence;
            instanceRingCursor_ = (instanceRingCursor_ + 1) % kInstanceRingSlots;
        }
        if (validateGpuCulling) {
            if (!device->WaitForValue(fence)) return Fail(device->LastError());
            std::vector<rhi::DrawIndexedIndirectArgs> gpuArguments(gpuDrivenScene.clusterCount);
            const std::uint64_t bytes = static_cast<std::uint64_t>(gpuArguments.size()) *
                                        sizeof(rhi::DrawIndexedIndirectArgs);
            if (!device->ReadBuffer(gpuDrivenScene.readbackBuffer, 0, gpuArguments.data(), bytes))
                return Fail(device->LastError());
            std::uint32_t visibleCount = 0;
            if (!device->ReadBuffer(gpuDrivenScene.readbackBuffer, bytes, &visibleCount,
                                    sizeof(visibleCount)))
                return Fail(device->LastError());
            if (visibleCount > gpuDrivenScene.clusterCount)
                return Fail("Black-Mesh GPU draw counter exceeded the cluster command capacity");

            const std::uint32_t nodeCount =
                static_cast<std::uint32_t>(gpuDrivenScene.hierarchy.nodes.size());
            std::vector<std::uint32_t> gpuNodeVisibility(nodeCount);
            if (nodeCount != 0 &&
                !device->ReadBuffer(gpuDrivenScene.nodeReadbackBuffer, 0,
                                    gpuNodeVisibility.data(),
                                    static_cast<std::uint64_t>(nodeCount) * sizeof(std::uint32_t)))
                return Fail(device->LastError());
            gpuDrivenScene.lastVisibleNodeCount = static_cast<std::uint32_t>(
                std::count_if(gpuNodeVisibility.begin(), gpuNodeVisibility.end(),
                              [](std::uint32_t visible) { return visible != 0; }));
            gpuDrivenScene.lastVisitedNodeCount = 0;
            for (std::size_t level = 0; level < gpuDrivenScene.hierarchyLevelCounts.size(); ++level) {
                std::uint32_t frontierCount = 0;
                if (!device->ReadBuffer(gpuDrivenScene.nodeReadbackBuffer,
                        (static_cast<std::uint64_t>(nodeCount) + level) * sizeof(std::uint32_t),
                        &frontierCount, sizeof(frontierCount)))
                    return Fail(device->LastError());
                if (frontierCount > gpuDrivenScene.hierarchyLevelCounts[level])
                    return Fail("Black-Mesh compacted frontier exceeded its per-level capacity");
                gpuDrivenScene.lastVisitedNodeCount += frontierCount;
            }

            std::vector<std::uint32_t> clusterByFirstIndex(
                gpuDrivenScene.clustered.indices.size(), UINT32_MAX);
            for (std::uint32_t i = 0; i < gpuDrivenScene.clusterCount; ++i) {
                const std::uint32_t firstIndex = gpuDrivenScene.clustered.clusters[i].indexOffset;
                if (firstIndex >= clusterByFirstIndex.size() ||
                    clusterByFirstIndex[firstIndex] != UINT32_MAX)
                    return Fail("Black-Mesh cluster index offsets are not uniquely addressable");
                clusterByFirstIndex[firstIndex] = i;
            }
            std::vector<std::uint8_t> gpuVisible(gpuDrivenScene.clusterCount, 0);
            for (std::uint32_t slot = 0; slot < visibleCount; ++slot) {
                const rhi::DrawIndexedIndirectArgs& actual = gpuArguments[slot];
                if (actual.firstIndex >= clusterByFirstIndex.size())
                    return Fail("Black-Mesh compacted draw references an out-of-range first index");
                const std::uint32_t clusterIndex = clusterByFirstIndex[actual.firstIndex];
                if (clusterIndex == UINT32_MAX || gpuVisible[clusterIndex])
                    return Fail("Black-Mesh compacted draw contains an unknown or duplicate cluster");
                const mesh::MeshCluster& cluster = gpuDrivenScene.clustered.clusters[clusterIndex];
                if (actual.indexCountPerInstance != cluster.indexCount ||
                    actual.instanceCount != 1u ||
                    actual.vertexOffset != static_cast<std::int32_t>(cluster.vertexOffset) ||
                    actual.firstInstance != 0u)
                    return Fail("Black-Mesh compacted indirect command is malformed at slot " +
                                std::to_string(slot));
                gpuVisible[clusterIndex] = 1;
            }
            for (std::uint32_t i = 0; i < gpuDrivenScene.clusterCount; ++i) {
                const bool expectedVisible = std::binary_search(oracleVisibleClusters.begin(),
                                                                 oracleVisibleClusters.end(), i);
                if (expectedVisible && !gpuVisible[i])
                    return Fail("Black-Mesh GPU compacted culling rejected CPU-visible cluster " +
                                std::to_string(i));
            }
            gpuDrivenScene.lastVisibleCount = visibleCount;
            gpuDrivenScene.oracleValidated = true;
        }
        if (atlasValidate) {
            if (!device->WaitForValue(fence)) return Fail(device->LastError());
            std::vector<std::uint32_t> gpuSelected;
            std::vector<std::uint32_t> mirrorSelected;
            for (GeometryBatch& batch : geometryBatches) {
                if (!batch.atlasDriven || !batch.lodAtlas || !batch.lodAtlas->ready) continue;
                BatchLodAtlas& atlas = *batch.lodAtlas;
                const std::uint32_t selectedCount =
                    static_cast<std::uint32_t>(atlas.clusterCount + 1u);
                gpuSelected.assign(atlas.clusterCount + 1u, 0u);
                std::uint32_t count = 0;
                if (!device->ReadBuffer(atlas.readbackBuffer, 0, gpuSelected.data(),
                                        static_cast<std::uint64_t>(selectedCount) *
                                            sizeof(std::uint32_t)))
                    return Fail(device->LastError());
                count = gpuSelected[0];
                if (count > atlas.clusterCount)
                    return Fail("Black-Mesh GPU atlas selection exceeded the cluster capacity");
                const std::uint32_t* selectedIds = gpuSelected.data() + 1;
                std::vector<std::uint32_t> sortedIds(selectedIds, selectedIds + count);
                std::sort(sortedIds.begin(), sortedIds.end());
                for (const std::uint32_t clusterId : sortedIds) {
                    if (clusterId >= atlas.clusterCount)
                        return Fail("Black-Mesh GPU atlas selected an out-of-range cluster");
                }
                for (std::size_t i = 1; i < sortedIds.size(); ++i) {
                    if (sortedIds[i] == sortedIds[i - 1])
                        return Fail("Black-Mesh GPU atlas selected a cluster twice");
                }
                // Partition oracle: the selected clusters must cover every
                // original source triangle exactly once.
                std::vector<std::uint8_t> seen(batch.lodRuntime->Hierarchy().baseTriangleCount, 0u);
                std::uint64_t covered = 0;
                std::uint64_t selectedTriangles = 0;
                for (const std::uint32_t clusterId : sortedIds) {
                    const std::uint64_t first =
                        atlas.sharedGeometry->clusterSourceTriangleOffsets[clusterId];
                    const std::uint64_t last =
                        atlas.sharedGeometry->clusterSourceTriangleOffsets[clusterId + 1u];
                    if (first > last ||
                        last > atlas.sharedGeometry->clusterSourceTriangleIds.size())
                        return Fail("Black-Mesh GPU atlas ancestry range is invalid");
                    for (std::uint64_t ancestryIndex = first; ancestryIndex < last; ++ancestryIndex) {
                        const std::uint32_t triangle =
                            atlas.sharedGeometry->clusterSourceTriangleIds[
                                static_cast<std::size_t>(ancestryIndex)];
                        if (triangle >= seen.size())
                            return Fail("Black-Mesh GPU atlas ancestry references an invalid source triangle");
                        if (seen[triangle])
                            return Fail("Black-Mesh GPU atlas selection covers a source triangle twice");
                        seen[triangle] = 1u;
                        ++covered;
                    }
                    selectedTriangles +=
                        atlas.sharedGeometry->clusterTriangleCounts[clusterId];
                }
                if (covered != seen.size()) {
                    std::string detail = "Black-Mesh GPU atlas selection misses source triangles (" +
                        std::to_string(covered) + "/" + std::to_string(seen.size()) + "); selected";
                    for (const std::uint32_t clusterId : sortedIds) {
                        detail += " " + std::to_string(clusterId) + ":" +
                            std::to_string(
                                atlas.sharedGeometry->clusterSourceTriangleOffsets[clusterId + 1u] -
                                atlas.sharedGeometry->clusterSourceTriangleOffsets[clusterId]);
                    }
                    return Fail(detail);
                }
                // Exact-set mirror comparison (float32 shared numeric regime).
                MirrorAtlasSelection(
                    atlas, atlasLodViews, atlasLodViewCount,
                    atlas.refineThresholdPixels, mirrorSelected);
                if (mirrorSelected != sortedIds) {
                    return Fail("Black-Mesh GPU atlas selection disagrees with the CPU mirror " +
                                std::to_string(sortedIds.size()) + "/" +
                                std::to_string(mirrorSelected.size()) + " clusters");
                }
                atlas.lastSelectedClusters = count;
                atlas.lastSelectedTriangles = selectedTriangles;
                // Validation frames are also real rendered frames. Publish the
                // freshly validated selection immediately instead of reporting
                // zero until the following steady-state frame.
                blackMeshLodSelectedTriangles_ += selectedTriangles;
                atlas.oracleValidated = true;
            }
        } else {
            // Steady state: report the last validated selection size.
            for (const BatchLodAtlas* atlas : activeAtlases)
                blackMeshLodSelectedTriangles_ += atlas->lastSelectedTriangles;
        }
        const bool presented = device->Present(swapChain);
        submittedFramePresentGuard.active = false;
        if (!presented) return Fail(device->LastError());
        frameDiagnostics_.frameSerial = ++frameSerial_;
        frameDiagnostics_.directDrawCalls = directDrawCalls_;
        frameDiagnostics_.instancedDrawCalls = instancedDrawCalls_;
        frameDiagnostics_.instancesSubmitted = instancesSubmitted_;
        frameDiagnostics_.bufferUpdateBytes = bufferUpdateBytes_;
        frameDiagnostics_.sceneReconciliations = sceneReconciliations_;
        frameDiagnostics_.transformRefreshes = transformRefreshes_;
        frameDiagnostics_.frameArenaUsedBytes = frameArena_.UsedBytes();
        frameDiagnostics_.frameArenaCapacityBytes = frameArena_.CapacityBytes();
        frameDiagnostics_.frameArenaHighWaterBytes = frameArenaHighWaterBytes_;
        const bool atlasActive = !activeAtlases.empty();
        const bool atlasAllValidated = atlasActive &&
            std::all_of(activeAtlases.begin(), activeAtlases.end(),
                        [](const BatchLodAtlas* atlas) { return atlas->oracleValidated; });
        frameDiagnostics_.gpuCullingEnabled = worldMeshReady || atlasActive;
        frameDiagnostics_.gpuCullingOracleValidated =
            (worldMeshReady && gpuDrivenScene.oracleValidated) ||
            (!worldMeshReady && atlasAllValidated);
        frameDiagnostics_.gpuCullingFanout = gpuDrivenReady ? gpuDrivenScene.fanout : 0;
        frameDiagnostics_.gpuCullingClusterCount = gpuDrivenReady ? gpuDrivenScene.clusterCount : 0;
        frameDiagnostics_.gpuCullingVisibleClusters =
            gpuDrivenReady && gpuDrivenScene.oracleValidated ? gpuDrivenScene.lastVisibleCount : 0;
        frameDiagnostics_.gpuCullingNodeCount = gpuDrivenReady
            ? static_cast<std::uint32_t>(gpuDrivenScene.hierarchy.nodes.size()) : 0;
        frameDiagnostics_.gpuCullingVisibleNodes =
            gpuDrivenReady && gpuDrivenScene.oracleValidated ? gpuDrivenScene.lastVisibleNodeCount : 0;
        frameDiagnostics_.gpuCullingVisitedNodes =
            gpuDrivenReady && gpuDrivenScene.oracleValidated ? gpuDrivenScene.lastVisitedNodeCount : 0;
        frameDiagnostics_.gpuCullingRejectedNodes =
            gpuDrivenReady && gpuDrivenScene.oracleValidated
                ? frameDiagnostics_.gpuCullingNodeCount - gpuDrivenScene.lastVisibleNodeCount : 0;
        frameDiagnostics_.gpuCullingLevelDispatches =
            gpuDrivenReady ? static_cast<std::uint32_t>(gpuDrivenScene.hierarchyLevelCounts.size()) : 0;
        frameDiagnostics_.gpuIndirectRecordCpuNanoseconds = gpuIndirectRecordCpuNanoseconds_;
        frameDiagnostics_.gpuIndirectDrawCalls = gpuIndirectDrawCalls_;
        frameDiagnostics_.gpuIndirectCountDraw =
            (worldMeshReady || atlasActive) && device->SupportsIndirectDrawCount();
        frameDiagnostics_.blackMeshLodEntities = blackMeshLodEntities_;
        frameDiagnostics_.blackMeshLodSourceLeaves = blackMeshLodSourceLeaves_;
        frameDiagnostics_.blackMeshLodSimplifiedGroups = blackMeshLodSimplifiedGroups_;
        frameDiagnostics_.blackMeshLodSourceTriangles = blackMeshLodSourceTriangles_;
        frameDiagnostics_.blackMeshLodSelectedTriangles = blackMeshLodSelectedTriangles_;
        frameDiagnostics_.blackMeshLodAtlasClusters = 0;
        frameDiagnostics_.blackMeshLodSelectedClusters = 0;
        for (const BatchLodAtlas* atlas : activeAtlases) {
            frameDiagnostics_.blackMeshLodAtlasClusters += atlas->clusterCount;
            frameDiagnostics_.blackMeshLodSelectedClusters +=
                atlasAllValidated ? atlas->lastSelectedClusters : 0;
        }
        frameDiagnostics_.blackMeshLodAtlasBuilds = blackMeshLodAtlasBuilds_;
        frameDiagnostics_.blackMeshLodAtlasTransformUpdates = blackMeshLodAtlasTransformUpdates_;
        frameDiagnostics_.blackMeshLodSharedGeometryBuilds = blackMeshLodSharedGeometryBuilds_;
        frameDiagnostics_.blackMeshLodSharedGeometryReuseHits =
            blackMeshLodSharedGeometryReuseHits_;
        frameDiagnostics_.blackMeshLodSharedGeometryResidentBytes =
            blackMeshLodSharedGeometryResidentBytes_;
        frameDiagnostics_.blackMeshLodSharedGeometryUploadBytesAvoided =
            blackMeshLodSharedGeometryUploadBytesAvoided_;
        frameDiagnostics_.blackMeshLodSharedCpuResidentBytes =
            blackMeshLodSharedCpuResidentBytes_;
        frameDiagnostics_.blackMeshLodSharedCpuBytesAvoided =
            blackMeshLodSharedCpuBytesAvoided_;
        frameDiagnostics_.blackMeshLodViewCount =
            activeAtlases.empty() ? 0u : atlasLodViewCount;
        frameDiagnostics_.transientTextureBytes = transientTextures.AllocatedBytes();
        frameDiagnostics_.transientTexturePerSlotBytes = transientTextures.PerTextureBytes();
        frameDiagnostics_.transientTextureAlignmentBytes = transientTextures.AlignmentBytes();
        frameDiagnostics_.transientTextureSlots = transientTextures.SlotCount();
        frameDiagnostics_.frameGraphEnabled = offscreenFrameGraphEnabled;
        frameDiagnostics_.gpuTimingAvailable = device->SupportsGpuTimestamps();
        frameDiagnostics_.gpuTimestampCount = static_cast<std::uint32_t>(
            device->CollectGpuTimestamps(frameDiagnostics_.gpuTimestampResults.data(),
                                         frameDiagnostics_.gpuTimestampResults.size()));
        frameDiagnostics_.gpuTimeNanoseconds = device->LastGpuTimeNanoseconds();
        frameDiagnostics_.gpuTimestampSerial = device->LastGpuTimestampSerial();
        frameDiagnostics_.lastSubmittedSerial = device->LastSubmittedSerial();
        return true;
    }

    bool Resize(std::uint32_t w, std::uint32_t h) {
        if (!w || !h) return true;
        if (offscreenFrameGraphEnabled) transientTextures.Reset();
        if (!device->ResizeSwapChain(w, h)) return Fail(device->LastError());
        width = w;
        height = h;
        // Recreate the depth target at the new extent; the old one is retired
        // fence-safely by the device.
        device->Destroy(depth);
        rhi::TextureDesc depthDesc;
        depthDesc.width = w;
        depthDesc.height = h;
        depthDesc.format = rhi::TextureFormat::Depth32_Float;
        depthDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
        depth = device->CreateTexture(depthDesc);
        if (!depth) return Fail(device->LastError());
        rhi::TextureDesc colorDesc;
        colorDesc.width = w;
        colorDesc.height = h;
        colorDesc.format = rhi::TextureFormat::RGBA8_Unorm;
        colorDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                           static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
        if (offscreenFrameGraphEnabled) {
            std::string allocatorError;
            if (!transientTextures.Initialize(*device, colorDesc, 3, allocatorError)) return Fail(allocatorError);
        }
        return true;
    }

    // Fatal failures show one dialog (app-facing UX); runtime errors return
    // false and the app stops rendering, exactly like the verified build.
    bool Fail(const std::string& message) const {
        lastError = message; // errors are data (LastError), on every platform
#if defined(BLACK_PLATFORM_WASM)
        // No dialogs in the browser; the host reads LastError().
#else
        const int length = MultiByteToWideChar(CP_UTF8, 0, message.c_str(),
                                               static_cast<int>(message.size()), nullptr, 0);
        std::wstring wide;
        if (length > 0) {
            wide.resize(static_cast<size_t>(length));
            MultiByteToWideChar(CP_UTF8, 0, message.c_str(), static_cast<int>(message.size()),
                                wide.data(), length);
        }
        if (EnvAnsi("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS") != "1")
            MessageBoxW(nullptr, wide.c_str(), L"Black Engine — startup/runtime error", MB_OK | MB_ICONERROR);
#endif
        return false;
    }
};

Renderer::Renderer() : impl_(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;

bool Renderer::Initialize(HWND hwnd, std::uint32_t width, std::uint32_t height, rhi::Api api) {
    return impl_->Init(hwnd, width, height, api);
}

bool Renderer::Resize(std::uint32_t width, std::uint32_t height) {
    return impl_->Resize(width, height);
}

bool Renderer::Render(const Scene& scene) { return impl_->Render(scene); }

const std::string& Renderer::LastError() const { return impl_->lastError; }

void Renderer::SetGpuHint(const char* gpuHint) { impl_->gpuHint = gpuHint ? gpuHint : ""; }

void Renderer::SetDirect3DGeneration(rhi::ApiVersion generation) { impl_->d3dGeneration = generation; }

void Renderer::SetVsync(bool vsync) { impl_->vsync = vsync; }

void Renderer::SetView(const math::Mat4& view) noexcept { impl_->view = view; }

void Renderer::SetProjection(const math::Mat4& projection) noexcept { impl_->projection = projection; }

bool Renderer::SetAdditionalLodViews(const RendererLodView* views,
                                     std::size_t count) noexcept {
    if (count > kMaxAdditionalLodViews || (count != 0u && !views)) return false;
    for (std::size_t i = 0; i < count; ++i)
        impl_->additionalLodViews[i] = views[i];
    impl_->additionalLodViewCount = count;
    ++impl_->lodViewRevision;
    return true;
}

void Renderer::ClearAdditionalLodViews() noexcept {
    if (impl_->additionalLodViewCount == 0u) return;
    impl_->additionalLodViewCount = 0u;
    ++impl_->lodViewRevision;
}

RendererDiagnostics Renderer::Diagnostics() const {
    RendererDiagnostics diagnostics = impl_->frameDiagnostics_;
    diagnostics.width = impl_->width;
    diagnostics.height = impl_->height;
    diagnostics.backendName = impl_->device ? std::string(impl_->device->BackendName()) : "none";
    const std::string& narrow = impl_->adapterName;
#if defined(BLACK_PLATFORM_WASM)
    for (unsigned char c : narrow) diagnostics.adapterName.push_back(static_cast<wchar_t>(c));
#else
    const int length = MultiByteToWideChar(CP_UTF8, 0, narrow.c_str(),
                                           static_cast<int>(narrow.size()), nullptr, 0);
    if (length > 0) {
        diagnostics.adapterName.resize(static_cast<size_t>(length));
        MultiByteToWideChar(CP_UTF8, 0, narrow.c_str(), static_cast<int>(narrow.size()),
                            diagnostics.adapterName.data(), length);
    }
#endif
    return diagnostics;
}

} // namespace black
