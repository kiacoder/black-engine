#include "renderer.h"

#include "frame_arena.h"
#include "mesh.h"
#include "rhi/rhi_capabilities.h"
#include "rhi/rhi_device.h"

#if !defined(BLACK_PLATFORM_WASM)
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <cstring>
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
        math::Mat4 world = math::Identity();
    };
    struct MeshCacheEntry {
        std::weak_ptr<const MeshData> owner;
        MeshGpu gpu;
    };

    std::unique_ptr<rhi::IDevice> device;
    rhi::SwapChainHandle swapChain;
    rhi::TextureHandle depth;
    rhi::ShaderHandle vertexShader;
    rhi::ShaderHandle pixelShader;
    rhi::PipelineHandle pipeline;
    using OwnerMap = std::map<std::shared_ptr<const MeshData>, MeshGpu,
                              std::owner_less<std::shared_ptr<const MeshData>>>;
    std::vector<MeshCacheEntry> meshCache;
    std::vector<GeometryBatch> geometryBatches;
    std::uint64_t renderedSceneRevision = 0;
    std::uint64_t renderedStructureRevision = 0;
    std::uint64_t renderedMeshRevision = 0;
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
    std::size_t instanceRingCursor_ = 0;
    bool instanceBufferDirty_ = true;
    bool instanceFullUploadNeeded_ = true;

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
        {"hlsl", kHlslVertex, kHlslPixel},
        {"glsl", kGlslVertex, kGlslPixel},
        {"glsl-gl", kGlslOglVertex, kGlslOglPixel},
        {"glsl-es", kGlslEsVertex, kGlslEsPixel},
        {"glsl-es-100", kGlslEs100Vertex, kGlslEs100Pixel},
        {"wgsl", kWgslModule, kWgslModule},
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
            nextBatches.push_back({entity.handle, gpuMesh, entity.instance.world});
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
        meshCache.swap(nextCache);
        geometryBatches.swap(nextBatches);
        entityToBatch_.assign(scene.SlotCapacity(), UINT32_MAX);
        for (std::uint32_t b = 0; b < static_cast<std::uint32_t>(geometryBatches.size()); ++b) {
            const std::uint32_t idx = geometryBatches[b].entity.index;
            if (idx < entityToBatch_.size()) entityToBatch_[idx] = b;
        }
        const_cast<Scene&>(scene).ClearDirtyTransforms();
        instanceBufferDirty_ = true;
        instanceFullUploadNeeded_ = true;
        renderedSceneRevision = scene.Revision();
        renderedStructureRevision = scene.StructureRevision();
        renderedMeshRevision = scene.MeshRevision();
        renderedTransformRevision = scene.TransformRevision();
        return true;
    }

    bool RefreshTransforms(const Scene& scene) {
        if (scene.StructureRevision() != renderedStructureRevision ||
            scene.MeshRevision() != renderedMeshRevision ||
            scene.Size() != geometryBatches.size())
            return Fail("Transform-only refresh invalidated by scene structure or mesh change");
        // O(dirty) transform refresh (§4.16): touch ONLY mutated entity indices.
        const_cast<Scene&>(scene).ConsumeDirtyTransforms(dirtyEntityScratch_);
        if (!dirtyEntityScratch_.empty()) instanceBufferDirty_ = true;
        for (const std::uint32_t entityIdx : dirtyEntityScratch_) {
            if (entityIdx >= entityToBatch_.size()) continue;
            const std::uint32_t batchIdx = entityToBatch_[entityIdx];
            if (batchIdx >= geometryBatches.size()) continue;
            auto& batch = geometryBatches[batchIdx];
            if (!scene.GetTransform(batch.entity, batch.world))
                return Fail("Transform-only refresh found a stale entity handle");
        }
        renderedSceneRevision = scene.Revision();
        renderedTransformRevision = scene.TransformRevision();
        return true;
    }

    bool Render(const Scene& scene) {
        if (!initialized) return Fail("Renderer not initialized");
        frameArena_.Reset();
        if (scene.Revision() != renderedSceneRevision) {
            if (scene.StructureRevision() != renderedStructureRevision ||
                scene.MeshRevision() != renderedMeshRevision) {
                if (!ReconcileScene(scene)) return false;
            } else if (scene.TransformRevision() != renderedTransformRevision) {
                if (!RefreshTransforms(scene)) return false;
            } else {
                return Fail("Scene revision changed without a classified change");
            }
        }
        const rhi::CommandListHandle commandList = device->BeginCommandList();
        if (!commandList) return Fail(device->LastError());
        const float clearColor[4] = {0.025f, 0.035f, 0.055f, 1.0f};
        if (!device->BeginRenderPass(commandList, swapChain, depth, clearColor))
            return Fail(device->LastError());
        device->SetViewport(commandList, width, height);
        device->SetPipeline(commandList, pipeline);

        // Auto-instancing (§4.13) + FrameArena (§4.6a):
        // Pack all WVP matrices into a linear frame-arena slab and group
        // consecutive identical MeshGpu draws into a single DrawIndexedInstanced
        // call on Tier 2+ backends (collapsing 20,000 draws -> 1 draw).
        const math::Mat4 viewProjection = math::Multiply(view, projection);
        if (std::memcmp(viewProjection.values.data(), cachedViewProj_.values.data(), sizeof(math::Mat4)) != 0) {
            cachedViewProj_ = viewProjection;
            instanceBufferDirty_ = true;
            instanceFullUploadNeeded_ = true;
        }
        const std::size_t batchCount = geometryBatches.size();
        const bool canHardwareInstance =
            batchCount > 1 &&
            rhi::HasFeature(rhi::TierFeatures(device->CapabilityTier()),
                            rhi::Feature::Instancing);

        if (canHardwareInstance) {
            rhi::BufferHandle activeInstanceBuffer = instanceRingBuffers_[instanceRingCursor_];
            if (instanceBufferDirty_ || !activeInstanceBuffer) {
                if (instanceFullUploadNeeded_ || !activeInstanceBuffer) {
                    math::Mat4* packedWvps = frameArena_.AllocateArray<math::Mat4>(batchCount);
                    std::size_t validCount = 0;
                    cachedInstancedRuns_.clear();
                    cachedInstancedRuns_.reserve(batchCount);

                    for (std::size_t i = 0; i < batchCount; ++i) {
                        const auto& batch = geometryBatches[i];
                        if (!batch.mesh.vertices) continue;
                        packedWvps[validCount] = math::Multiply(batch.world, viewProjection);
                        if (!cachedInstancedRuns_.empty() &&
                            cachedInstancedRuns_.back().mesh.vertices == batch.mesh.vertices &&
                            cachedInstancedRuns_.back().mesh.indices == batch.mesh.indices) {
                            cachedInstancedRuns_.back().count++;
                        } else {
                            cachedInstancedRuns_.push_back({batch.mesh, static_cast<std::uint32_t>(validCount), 1u});
                        }
                        ++validCount;
                    }
                    cachedValidInstanceCount_ = validCount;

                    if (validCount > 0) {
                        const std::size_t bytesNeeded = validCount * sizeof(math::Mat4);
                        for (std::size_t slot = 0; slot < kInstanceRingSlots; ++slot) {
                            if (instanceRingCapacities_[slot] < bytesNeeded) {
                                if (instanceRingBuffers_[slot]) {
                                    device->Destroy(instanceRingBuffers_[slot]);
                                    instanceRingBuffers_[slot] = {};
                                }
                                rhi::BufferDesc instDesc;
                                instDesc.sizeBytes = bytesNeeded;
                                instDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
                                instDesc.residency = rhi::MemoryResidency::HostVisible;
                                instDesc.persistentMap = true;
                                instDesc.initialData = packedWvps;
                                instanceRingBuffers_[slot] = device->CreateBuffer(instDesc);
                                if (!instanceRingBuffers_[slot]) return Fail(device->LastError());
                                instanceRingCapacities_[slot] = bytesNeeded;
                            } else {
                                if (!device->UpdateBuffer(instanceRingBuffers_[slot], 0, packedWvps, bytesNeeded))
                                    return Fail(device->LastError());
                            }
                        }
                        activeInstanceBuffer = instanceRingBuffers_[instanceRingCursor_];
                    }
                    instanceFullUploadNeeded_ = false;
                } else if (!dirtyEntityScratch_.empty() && cachedValidInstanceCount_ > 0) {
                    // O(dirty) in-place patch across the persistent ring slots:
                    // only mutated entity matrices are touched (zero vkAllocateMemory,
                    // zero 1.28 MB full-buffer re-upload when 1 entity moves).
                    for (const std::uint32_t entityIdx : dirtyEntityScratch_) {
                        if (entityIdx >= entityToBatch_.size()) continue;
                        const std::uint32_t batchIdx = entityToBatch_[entityIdx];
                        if (batchIdx >= geometryBatches.size()) continue;
                        const auto& batch = geometryBatches[batchIdx];
                        if (!batch.mesh.vertices) continue;
                        const math::Mat4 updatedWvp = math::Multiply(batch.world, viewProjection);
                        const std::uint64_t byteOffset = static_cast<std::uint64_t>(batchIdx) * sizeof(math::Mat4);
                        for (std::size_t slot = 0; slot < kInstanceRingSlots; ++slot) {
                            if (!device->UpdateBuffer(instanceRingBuffers_[slot], byteOffset,
                                                      updatedWvp.values.data(), sizeof(math::Mat4)))
                                return Fail(device->LastError());
                        }
                    }
                    dirtyEntityScratch_.clear();
                }
                instanceBufferDirty_ = false;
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
                }
                device->BindInstanceBuffer(commandList, {}, 0);
            }
        } else {
            device->BindInstanceBuffer(commandList, {}, 0);
            rhi::BufferHandle lastVertexBuffer{};
            rhi::BufferHandle lastIndexBuffer{};
            std::uint32_t lastVertexStride = 0;
            for (const auto& batch : geometryBatches) {
                if (!batch.mesh.vertices) continue;
                const math::Mat4 worldViewProjection = math::Multiply(batch.world, viewProjection);
                device->SetPushConstants(commandList, worldViewProjection.values.data(), 64);
                if (batch.mesh.vertices != lastVertexBuffer
                    || sizeof(MeshVertex) != lastVertexStride) {
                    device->BindVertexBuffer(commandList, batch.mesh.vertices, sizeof(MeshVertex));
                    lastVertexBuffer = batch.mesh.vertices;
                    lastVertexStride = sizeof(MeshVertex);
                }
                if (batch.mesh.indices != lastIndexBuffer) {
                    device->BindIndexBuffer(commandList, batch.mesh.indices);
                    lastIndexBuffer = batch.mesh.indices;
                }
                device->DrawIndexed(commandList, batch.mesh.indexCount);
            }
        }
        device->EndRenderPass(commandList);
        device->EndCommandList(commandList);
        const std::uint64_t fence = device->Submit(commandList);
        if (!fence) return Fail(device->LastError());
        if (!device->Present(swapChain)) return Fail(device->LastError());
        return true;
    }

    bool Resize(std::uint32_t w, std::uint32_t h) {
        if (!w || !h) return true;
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
    RendererDiagnostics diagnostics;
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
