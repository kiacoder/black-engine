#include "renderer.h"
#include "frame_graph.h"
#include "transient_texture_allocator.h"
#include "black_mesh_clusters.h"
#include "black_mesh_culling.h"
#include "black_mesh_lod_runtime.h"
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
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <map>
#include <memory>
#include <string>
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
    struct GeometryBatch {
        EntityHandle entity;
        MeshGpu mesh;
        MeshGpu activeMesh;
        MeshGpu lodMesh;
        std::shared_ptr<const MeshData> sourceMesh;
        std::shared_ptr<const MeshData> activeCpuMesh;
        std::unique_ptr<mesh::BlackMeshLodRuntime> lodRuntime;
        bool blackMeshLodEnabled = false;
        math::Mat4 world = math::Identity();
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
    static_assert(sizeof(GpuClusterCullInput) == 48);
    struct GpuHierarchyNodeInput {
        float boundsMin[4]{};
        float boundsMax[4]{};
        std::uint32_t meta[4]{}; // parent, level, packed node index, first child reference
        std::uint32_t children[4]{}; // child count, reserved
    };
    static_assert(sizeof(GpuHierarchyNodeInput) == 64);
    struct GpuHierarchyChildRef {
        std::uint32_t index = 0;
        std::uint32_t kind = 0; // 0 = cluster, 1 = hierarchy node
    };
    static_assert(sizeof(GpuHierarchyChildRef) == 8);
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
    rhi::PipelineHandle pipeline;
    rhi::ComputePipelineHandle computePipeline;
    rhi::ComputePipelineHandle hierarchyComputePipeline;
    rhi::ComputePipelineHandle leafComputePipeline;
    rhi::ComputePipelineHandle dispatchArgsComputePipeline;
    GpuDrivenScene gpuDrivenScene;
    bool gpuDrivenSupported = false;
    using OwnerMap = std::map<std::shared_ptr<const MeshData>, MeshGpu,
                              std::owner_less<std::shared_ptr<const MeshData>>>;
    std::vector<MeshCacheEntry> meshCache;
    std::vector<GeometryBatch> geometryBatches;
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
    std::uint64_t blackMeshLodSelectedTriangles_ = 0;
    std::uint64_t instancesSubmitted_ = 0;
    std::uint64_t bufferUpdateBytes_ = 0;
    std::uint64_t gpuIndirectRecordCpuNanoseconds_ = 0;
    std::uint32_t sceneReconciliations_ = 0;
    std::uint32_t transformRefreshes_ = 0;
    std::size_t frameArenaHighWaterBytes_ = 0;

    math::Mat4 view = math::Identity();
    math::Mat4 projection = math::Identity();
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
         shaders::kHierarchyCullHlsl, shaders::kLeafCullHlsl, shaders::kDispatchArgsHlsl},
        {"glsl", kGlslVertex, kGlslPixel, kGlslCompute,
         shaders::kHierarchyCullVulkanHlsl, shaders::kLeafCullVulkanHlsl, nullptr},
        {"glsl-gl", kGlslOglVertex, kGlslOglPixel, nullptr, nullptr, nullptr, nullptr},
        {"glsl-es", kGlslEsVertex, kGlslEsPixel, nullptr, nullptr, nullptr, nullptr},
        {"glsl-es-100", kGlslEs100Vertex, kGlslEs100Pixel, nullptr, nullptr, nullptr, nullptr},
        {"wgsl", kWgslModule, kWgslModule, nullptr, nullptr, nullptr, nullptr},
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
                        mesh::RecursiveSpatialLodErrorMessage(initializedLod.hierarchyError) + ")");
                }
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
            batch.activeCpuMesh = selectedCpuMesh;            blackMeshLodSourceLeaves_ += update.sourceLeafCount;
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

    static void ExtractGpuFrustum(const math::Mat4& matrix, mesh::ClusterFrustum& cpu,
                                  std::array<float, 24>& gpu) {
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
        DestroyGpuDrivenScene();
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
        for (const GeometryBatch& batch : geometryBatches) {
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
            !createStorage(next.frustumBuffer, sizeof(float) * 24, nullptr, storageUpload) ||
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
        directDrawCalls_ = 0;
        instancedDrawCalls_ = 0;
        gpuIndirectDrawCalls_ = 0;
        blackMeshLodEntities_ = 0;
        blackMeshLodSourceLeaves_ = 0;
        blackMeshLodSimplifiedGroups_ = 0;
        blackMeshLodSelectedTriangles_ = 0;
        instancesSubmitted_ = 0;
        bufferUpdateBytes_ = 0;
        gpuIndirectRecordCpuNanoseconds_ = 0;
        frameArena_.Reset();
        if (scene.Revision() != renderedSceneRevision) {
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
        if (!UpdateBlackMeshLod()) return false;
        if (gpuDrivenSupported &&
            (gpuDrivenScene.sceneRevision != scene.Revision() ||
             gpuDrivenScene.geometryRevision != renderGeometryRevision_)) {
            if (!BuildGpuDrivenScene(scene)) return false;
        }
        const bool gpuDrivenReady = gpuDrivenSupported && gpuDrivenScene.ready;
        const math::Mat4 viewProjection = math::Multiply(view, projection);
        mesh::ClusterFrustum cpuFrustum;
        std::array<float, 24> gpuFrustum{};
        std::vector<std::uint32_t> oracleVisibleClusters;
        std::vector<std::uint32_t> hierarchyOracleVisibleClusters;
        const bool validateGpuCulling = gpuDrivenReady && !gpuDrivenScene.oracleValidated;
        if (gpuDrivenReady) {
            ExtractGpuFrustum(viewProjection, cpuFrustum, gpuFrustum);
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
        if (gpuDrivenReady) {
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
        const bool viewProjectionChanged =
            std::memcmp(viewProjection.values.data(), cachedViewProj_.values.data(), sizeof(math::Mat4)) != 0;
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

        if (gpuDrivenReady) {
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
        if (gpuDrivenReady) {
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
        if (gpuTimingActive &&
            !device->EndGpuTimestamp(commandList, rhi::GpuTimestampScope::Frame))
            return Fail(device->LastError());
        device->EndCommandList(commandList);
        const std::uint64_t fence = device->Submit(commandList);
        if (!fence) return Fail(device->LastError());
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
        if (!device->Present(swapChain)) return Fail(device->LastError());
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
        frameDiagnostics_.gpuCullingEnabled = gpuDrivenReady;
        frameDiagnostics_.gpuCullingOracleValidated = gpuDrivenScene.oracleValidated;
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
        frameDiagnostics_.gpuIndirectCountDraw = gpuDrivenReady && device->SupportsIndirectDrawCount();
        frameDiagnostics_.blackMeshLodEntities = blackMeshLodEntities_;
        frameDiagnostics_.blackMeshLodSourceLeaves = blackMeshLodSourceLeaves_;
        frameDiagnostics_.blackMeshLodSimplifiedGroups = blackMeshLodSimplifiedGroups_;
        frameDiagnostics_.blackMeshLodSelectedTriangles = blackMeshLodSelectedTriangles_;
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
