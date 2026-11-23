#include "renderer.h"
#include "frame_graph.h"
#include "transient_texture_allocator.h"
#include "black_mesh_clusters.h"
#include "black_mesh_culling.h"
#include "black_mesh_gpu_lod.h"
#include "black_mesh_lod_runtime.h"
#include "black_mesh_virtual_geometry_runtime.h"
#include "black_mesh_hzb_gpu.h"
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

#include "black_horizon_gpu.h"
#include "black_horizon_atmosphere.h"
#include "black_horizon_material.h"
#include "black_horizon_normal.h"
#include "black_horizon_textured_pbr.h"
#include "material_asset.h"
#include "shaders/black_horizon_matrix_sources.h"
#include "shaders/black_horizon_atmosphere_transmittance_sources.h"
#include "shaders/black_horizon_atmosphere_multiscatter_sources.h"
#include "shaders/black_horizon_atmosphere_skyview_sources.h"
#include "shaders/black_horizon_atmosphere_background_sources.h"
#include "shaders/black_horizon_material_sources.h"
#include "shaders/black_horizon_normal_mapped_pbr_sources.h"
#include "shaders/black_horizon_emissive_pbr_sources.h"
#include "shaders/black_horizon_preview_sources.h"
#include "shaders/black_horizon_sampled_sources.h"
#include "shaders/black_horizon_uv_normal_sources.h"
#include "shaders/black_horizon_uv_textured_pbr_sources.h"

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
#include <iterator>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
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
        rhi::BufferHandle normals{};   // BH-001D; separate optional float3 stream
        rhi::BufferHandle texcoords0{}; // H1.0B; separate optional float2 UV0 stream
        rhi::BufferHandle tangents{};  // H1.0D.2; separate optional float4 tangent stream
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
        std::uint64_t rasterGeometryBytes = 0;
        std::uint64_t cpuImmutableBytes = 0;
        bool rasterGeometryRetired = false;
        std::uint32_t vertexCount = 0;
        std::uint32_t indexCount = 0;
        std::uint32_t childRefCount = 0;
        std::uint32_t clusterCount = 0;
        std::uint32_t nodeCount = 0;
        std::uint32_t baseClusterCount = 0;
        std::uint32_t sourceTriangleCount = 0;
        float refineThresholdPixels = 0.0f;
    };

    // Per-entity persistent multi-resolution cluster atlas. Geometry and
    // local-space bounds are built once per batch lifetime. Entity transforms
    // update only compact world-space node/cluster bounds records; per-frame
    // LOD selection happens entirely on the GPU.
    struct BatchLodAtlas {
        // Stable scene identity used by asynchronous HZB feedback. Keeping it
        // on the atlas removes per-query scans through geometryBatches.
        EntityHandle ownerEntity{};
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
        struct VisibilityFeedbackSlot {
            rhi::BufferHandle buffer{};
            std::uint64_t submissionSerial = 0;
            std::uint64_t selectionEpoch = 0;
            bool pending = false;
        };
        std::array<VisibilityFeedbackSlot, 2> visibilityFeedback{};
        std::vector<std::uint32_t> latestVisibilityClusters;
        std::uint64_t latestVisibilitySerial = 0;
        std::uint64_t latestVisibilityEpoch = 0;
        std::uint32_t visibilityFeedbackCursor = 0;
        std::uint32_t visibilityFeedbackCaptureSlot = UINT32_MAX;
        std::uint32_t visibilityFeedbackDroppedFrames = 0;
        rhi::BufferHandle streamedArgsBuffer{};
        std::uint64_t streamedArgsCapacityBytes = 0;
        std::vector<mesh::BlackMeshResidentDrawBatch> streamedDrawPlan;
        std::uint32_t streamedDrawClusters = 0;
        std::uint64_t streamedDrawEpoch = 0;
        bool streamedDrawReady = false;
        bool streamedDrawPinnedFallback = false;
        std::vector<std::uint32_t> hzbOccludedClusters;
        std::uint64_t hzbOcclusionEpoch = 0;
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
        // Exact residency owned by this atlas instance, excluding shared
        // immutable geometry/CPU mirrors.
        std::uint64_t mutableGpuBytes = 0;
        std::uint64_t readbackBytes = 0;
        std::uint64_t mutableCpuBytes = 0;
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
        std::shared_ptr<const mesh::GpuLodHierarchy> preprocessedHierarchy;
        std::unique_ptr<mesh::BlackMeshLodRuntime> lodRuntime;
        std::unique_ptr<BatchLodAtlas> lodAtlas;
        rhi::TextureHandle materialBaseColor{};
        rhi::TextureHandle materialMetallicRoughness{};
        rhi::TextureHandle materialNormal{};
        rhi::TextureHandle materialEmissive{};
        rhi::BufferHandle materialParameters{};
        // bits 0-1 base U/V, 2-3 MR U/V, 4-5 normal U/V,
        // 6-7 emissive U/V.
        std::uint8_t materialSamplerMode = 0;
        bool blackMeshLodEnabled = false;
        bool atlasDriven = false;
        bool texturedMaterialReady = false;
        bool normalMappedMaterialReady = false;
        bool emissiveMaterialReady = false;
        bool emissiveNormalMappedMaterialReady = false;
        bool materialDoubleSided = false;
        horizon::AlphaModeV1 materialAlphaMode =
            horizon::AlphaModeV1::Opaque;
        math::Vec3 materialSortCenterLocal{};
        // [0] positive determinant, [1] reflected/negative determinant.
        std::array<rhi::PipelineHandle,2> materialTexturedPipelines{};
        std::array<rhi::PipelineHandle,2> materialNormalMappedPipelines{};
        std::array<rhi::PipelineHandle,2> materialEmissivePipelines{};
        std::array<rhi::PipelineHandle,2>
            materialEmissiveNormalMappedPipelines{};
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
    bool hdrSceneGraphEnabled = false; // BLACK_ENGINE_HDR_SCENE=1 opt-in
    float hdrSceneExposure = 1.0f;
    rhi::ShaderHandle hdrCompositePixelShader{};
    rhi::PipelineHandle hdrCompositePipeline{};
    rhi::BufferHandle hdrCompositeVertices{};
    rhi::BufferHandle hdrCompositeIndices{};
    rhi::SwapChainHandle swapChain;
    rhi::TextureHandle depth;
    rhi::ShaderHandle vertexShader;
    rhi::ShaderHandle pixelShader;
    rhi::ShaderHandle computeShader;
    rhi::ShaderHandle hierarchyComputeShader;
    rhi::ShaderHandle leafComputeShader;
    rhi::ShaderHandle dispatchArgsComputeShader;
    rhi::ShaderHandle lodSelectComputeShader;
    rhi::ShaderHandle pageRequestComputeShader;
    rhi::PipelineHandle pipeline;
    rhi::PipelineDesc baseGraphicsPipelineDesc_{};
    rhi::ShaderHandle litVertexShader{};
    rhi::ShaderHandle litPixelShader{};
    rhi::PipelineHandle litPipeline{};
    rhi::ShaderHandle texturedVertexShader{};
    rhi::ShaderHandle texturedPixelShader{};
    std::array<rhi::PipelineHandle,16> texturedPipelines{};
    rhi::ShaderHandle normalMappedVertexShader{};
    rhi::ShaderHandle normalMappedPixelShader{};
    std::array<rhi::PipelineHandle,64> normalMappedPipelines{};
    rhi::ShaderHandle emissivePixelShader{};
    rhi::ShaderHandle emissiveNormalMappedPixelShader{};
    std::array<rhi::PipelineHandle,64> emissivePipelines{};
    std::array<rhi::PipelineHandle,256> emissiveNormalMappedPipelines{};
    // H1.0F.3: sparse raster-policy cache. Eager arrays above remain the
    // positive-determinant, double-sided/no-cull variants. This map creates
    // only actually-used single-sided or reflected variants.
    std::map<std::uint32_t,rhi::PipelineHandle>
        horizonMaterialRasterPipelines_;
    rhi::PipelineDesc horizonMaterialPipelineBaseDesc{};
    enum class HorizonMaterialPipelineFamily : std::uint8_t {
        Textured,
        NormalMapped,
        Emissive,
        EmissiveNormalMapped,
    };
    rhi::TextureHandle blackHorizonFallbackEnvironment{};
    bool blackHorizonClassicEnabled = false;
    horizon::SceneLightingV1 activeSceneLighting_{};
    horizon::DirectionalLight activeDirectionalLight_ =
        activeSceneLighting_.sun.directional;
    horizon::SceneAtmosphereV1 activeSceneAtmosphere_{};

    struct AtmosphereGpuState {
        rhi::TextureHandle transmittance{};
        rhi::TextureHandle transmittanceDepth{};
        rhi::TextureHandle multipleScattering{};
        rhi::TextureHandle multipleScatteringDepth{};
        rhi::TextureHandle skyView{};
        rhi::TextureHandle skyViewDepth{};

        rhi::ShaderHandle transmittancePixel{};
        rhi::ShaderHandle multipleScatteringPixel{};
        rhi::ShaderHandle skyViewPixel{};
        rhi::ShaderHandle backgroundPixel{};
        rhi::PipelineHandle transmittancePipeline{};
        rhi::PipelineHandle multipleScatteringPipeline{};
        rhi::PipelineHandle skyViewPipeline{};
        rhi::PipelineHandle backgroundPipeline{};

        rhi::BufferHandle indices{};
        static constexpr std::size_t kRingSlots=3;
        std::array<rhi::BufferHandle,kRingSlots> atmosphereUniforms{};
        std::array<rhi::BufferHandle,kRingSlots> fullscreenVertices{};
        std::array<std::uint64_t,kRingSlots> fences{};
        std::array<std::uint64_t,kRingSlots>
            atmosphereUniformRevisions{UINT64_MAX,UINT64_MAX,UINT64_MAX};
        std::array<float,kRingSlots> atmosphereUniformAltitudes{
            std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::quiet_NaN()};
        std::size_t ringCursor=0;
        rhi::BufferHandle activeAtmosphereUniform{};
        rhi::BufferHandle activeFullscreenVertices{};

        std::uint64_t transmittanceAtmosphereRevision=UINT64_MAX;
        std::uint64_t multipleAtmosphereRevision=UINT64_MAX;
        std::uint64_t skyAtmosphereRevision=UINT64_MAX;
        std::uint64_t skyLightingRevision=UINT64_MAX;
        float skyCameraAltitudeMeters=
            std::numeric_limits<float>::quiet_NaN();
        float activeCameraAltitudeMeters=0.0f;

        std::uint32_t transmittanceBuilds=0;
        std::uint32_t multipleScatteringBuilds=0;
        std::uint32_t skyViewBuilds=0;
        bool ready=false;
        bool frameEnabled=false;
        bool transmittanceDirty=false;
        bool multipleScatteringDirty=false;
        bool skyViewDirty=false;
    } atmosphereGpu_;

    rhi::ComputePipelineHandle computePipeline;
    rhi::ComputePipelineHandle hierarchyComputePipeline;
    rhi::ComputePipelineHandle leafComputePipeline;
    rhi::ComputePipelineHandle dispatchArgsComputePipeline;
    rhi::ComputePipelineHandle lodSelectComputePipeline;
    rhi::ComputePipelineHandle pageRequestComputePipeline;
    GpuDrivenScene gpuDrivenScene;
    bool gpuDrivenSupported = false;
    using OwnerMap = std::map<std::shared_ptr<const MeshData>, MeshGpu,
                              std::owner_less<std::shared_ptr<const MeshData>>>;
    using PreprocessedHierarchyMap = std::map<
        std::shared_ptr<const MeshData>,
        std::shared_ptr<const mesh::GpuLodHierarchy>,
        std::owner_less<std::shared_ptr<const MeshData>>>;
    PreprocessedHierarchyMap preprocessedHierarchies_;
    struct MaterialGpuCacheEntry {
        std::weak_ptr<const horizon::MaterialAssetV1> owner;
        rhi::TextureHandle baseColor{};
        rhi::TextureHandle metallicRoughness{};
        rhi::TextureHandle normalMap{};
        rhi::TextureHandle emissive{};
        rhi::BufferHandle parameters{};
    };
    std::vector<MaterialGpuCacheEntry> materialGpuCache_;
    // H1.0G: one shared Scene-light UBO per in-flight frame. The material
    // block stays immutable; animated time-of-day updates only the current
    // ring slot after its previous submission fence has completed.
    static constexpr std::size_t kSceneLightingRingSlots = 3;
    std::array<rhi::BufferHandle,kSceneLightingRingSlots>
        sceneLightingRingBuffers_{};
    std::array<std::uint64_t,kSceneLightingRingSlots>
        sceneLightingRingFenceValues_{};
    std::array<std::uint64_t,kSceneLightingRingSlots>
        sceneLightingRingRevisions_{UINT64_MAX,UINT64_MAX,UINT64_MAX};
    std::size_t sceneLightingRingCursor_ = 0;
    rhi::BufferHandle activeSceneLightingBuffer_{};
    struct StreamingBinding {
        struct PageRequestFeedbackSlot {
            rhi::BufferHandle buffer{};
            std::uint64_t submissionSerial = 0;
            std::uint64_t selectionEpoch = 0;
            bool pending = false;
        };
        std::shared_ptr<const MeshData> sourceMesh;
        std::unique_ptr<mesh::BlackMeshVirtualGeometryRuntime> runtime;
        std::vector<std::uint32_t> demandClusters;
        std::vector<std::uint32_t> pinnedFallbackClusters;
        mesh::BlackMeshRefinementPrefetchMap refinementPrefetchMap;
        std::vector<std::uint32_t> latestRefinementPrefetchPages;
        std::vector<std::uint32_t> zeroPageFlags;
        std::vector<std::uint32_t> residentPageFlags;
        std::vector<std::uint32_t> latestGpuPageRequests;
        rhi::BufferHandle clusterToPageBuffer{};
        rhi::BufferHandle pageFlagsBuffer{};
        rhi::BufferHandle pageRequestsBuffer{};
        std::array<PageRequestFeedbackSlot, 2> pageRequestFeedback{};
        std::uint32_t clusterCount = 0;
        std::uint32_t pageCount = 0;
        std::uint32_t pageRequestFeedbackCursor = 0;
        std::uint32_t pageRequestCaptureSlot = UINT32_MAX;
        std::uint32_t pageRequestDroppedFrames = 0;
        std::uint64_t pageRequestGpuBytes = 0;
        std::uint64_t latestGpuPageRequestSerial = 0;
        std::uint64_t latestGpuPageRequestEpoch = 0;
        std::uint64_t lastConsumedGpuPageRequestSerial = 0;
        std::uint64_t lastFeedbackSerial = 0;
        std::uint64_t rendererFailureCount = 0;
        bool pageRequestDispatchedThisFrame = false;
    };
    using StreamingBindingMap = std::map<
        std::shared_ptr<const MeshData>, StreamingBinding,
        std::owner_less<std::shared_ptr<const MeshData>>>;
    StreamingBindingMap streamingBindings_;
    std::vector<MeshCacheEntry> meshCache;
    std::vector<std::weak_ptr<SharedLodAtlasGeometry>> sharedLodGeometryCache_;
    std::vector<GeometryBatch> geometryBatches;
    // H1.0F.4: reused per-frame draw-order buffers. Opaque/MASK remain in
    // scene order; BLEND classic-material batches are sorted back-to-front.
    std::vector<std::size_t> classicDrawOrder_;
    std::vector<std::size_t> transparentDrawOrder_;
    const Scene* renderedSceneIdentity_ = nullptr;
    std::uint64_t renderedSceneRevision = 0;
    std::uint64_t renderedStructureRevision = 0;
    std::uint64_t renderedMeshRevision = 0;
    std::uint64_t renderedLodRevision = 0;
    std::uint64_t renderedLightingRevision = 0;
    std::uint64_t renderedAtmosphereRevision = 0;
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
    std::uint32_t blackHorizonLitDrawCalls_ = 0;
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
    std::uint64_t blackMeshLodRetiredRasterBytes_ = 0;
    std::uint64_t blackMeshLodSharedGeometryUploadBytesAvoided_ = 0;
    std::uint64_t blackMeshLodSharedCpuResidentBytes_ = 0;
    std::uint64_t blackMeshLodSharedCpuBytesAvoided_ = 0;
    std::uint64_t blackMeshLodMutableGpuResidentBytes_ = 0;
    std::uint64_t blackMeshLodReadbackResidentBytes_ = 0;
    std::uint64_t blackMeshLodMutableCpuResidentBytes_ = 0;
    std::uint32_t blackMeshLodPreprocessedHierarchyUses_ = 0;
    std::uint64_t instancesSubmitted_ = 0;
    std::uint64_t bufferUpdateBytes_ = 0;
    std::uint64_t gpuIndirectRecordCpuNanoseconds_ = 0;
    std::uint32_t sceneReconciliations_ = 0;
    std::uint32_t transformRefreshes_ = 0;
    std::size_t frameArenaHighWaterBytes_ = 0;
    // Last transform/LOD-view revisions covered by an atlas oracle validation.
    std::uint64_t atlasValidationTransformRevision = 0;
    std::uint64_t atlasValidationLodViewRevision = 0;
    std::uint64_t blackMeshSelectionEpoch_ = 0;
    std::uint64_t blackMeshSelectionTransformRevision_ = UINT64_MAX;
    std::uint64_t blackMeshSelectionLodViewRevision_ = UINT64_MAX;

    struct PendingHzbQueryRef {
        EntityHandle entity{};
        std::uint32_t clusterId = 0;
    };
    std::unique_ptr<mesh::BlackMeshGpuHzb> blackMeshHzb_;
    std::vector<PendingHzbQueryRef> pendingHzbQueryRefs_;
    std::uint64_t blackMeshHzbHistoryEpoch_ = 0;
    std::uint64_t blackMeshHzbHistorySerial_ = 0;
    std::uint64_t blackMeshHzbPendingQuerySerial_ = 0;
    std::uint64_t blackMeshHzbPendingQueryEpoch_ = 0;
    std::uint32_t blackMeshHzbQueriesThisFrame_ = 0;
    std::uint32_t blackMeshHzbOccludedThisFrame_ = 0;
    std::uint32_t blackMeshHzbFailOpenThisFrame_ = 0;
    std::uint32_t blackMeshHzbDroppedQueryFrames_ = 0;
    std::uint64_t blackMeshHzbFailureCount_ = 0;
    bool blackMeshHzbHistoryValid_ = false;
    bool blackMeshHzbHistoryUsedThisFrame_ = false;

    math::Mat4 view = math::Identity();
    math::Mat4 projection = math::Identity();
    std::array<RendererLodView, Renderer::kMaxAdditionalLodViews> additionalLodViews{};
    std::size_t additionalLodViewCount = 0;
    std::uint64_t lodViewRevision = 0;
    std::string gpuHint; // v1.4 adapter hint, applied at Initialize
    rhi::ApiVersion d3dGeneration = {12, 0}; // v1.5 D3D generation selector
    bool vsync = true; // v1.5 vsync preference, applied at Initialize
    bool verificationReadbackEnabled = false;
    bool blackMeshVisibilityFeedbackEnabled = false;
    std::vector<std::uint8_t> verificationPixels;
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
        const char* computePageRequests;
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
         shaders::kLodSelectHlsl, shaders::kPageRequestsHlsl},
        {"glsl", kGlslVertex, kGlslPixel, kGlslCompute,
         shaders::kHierarchyCullVulkanHlsl, shaders::kLeafCullGlsl, nullptr,
         shaders::kLodSelectGlsl, shaders::kPageRequestsGlsl},
        {"glsl-gl", kGlslOglVertex, kGlslOglPixel, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
        {"glsl-es", kGlslEsVertex, kGlslEsPixel, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
        {"glsl-es-100", kGlslEs100Vertex, kGlslEs100Pixel, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
        {"wgsl", kWgslModule, kWgslModule, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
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
        if (device->BackendName() == "Direct3D 12" ||
            device->Api() == rhi::Api::Vulkan)
            depthDesc.usage |= static_cast<std::uint16_t>(
                rhi::TextureUsage::CopySource);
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
        const bool backendSupportsOffscreenGraph =
            device->BackendName() == "Direct3D 12" || device->Api() == rhi::Api::Vulkan;
        offscreenFrameGraphEnabled = backendSupportsOffscreenGraph &&
            frameGraphOverride != "0";
        hdrSceneGraphEnabled = EnvAnsi("BLACK_ENGINE_HDR_SCENE") == "1";
        if (hdrSceneGraphEnabled && !offscreenFrameGraphEnabled)
            return Fail("BLACK_ENGINE_HDR_SCENE requires a native D3D12/Vulkan frame graph");
        if (hdrSceneGraphEnabled) {
            const std::string requestedExposure = EnvAnsi("BLACK_ENGINE_HDR_EXPOSURE");
            if (!requestedExposure.empty()) {
                char* end = nullptr;
                const float value = std::strtof(requestedExposure.c_str(), &end);
                if (!end || end == requestedExposure.c_str() || *end != '\0' ||
                    !std::isfinite(value) || value < 0.01f || value > 32.0f)
                    return Fail("BLACK_ENGINE_HDR_EXPOSURE must be a finite number from 0.01 to 32");
                hdrSceneExposure = value;
            }
            colorDesc.format = rhi::TextureFormat::RGBA16_Float;
            colorDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                              static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
        }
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
        pipelineDesc.renderTargetFormats[0] = hdrSceneGraphEnabled
            ? rhi::TextureFormat::RGBA16_Float
            : rhi::TextureFormat::RGBA8_Unorm;
        pipelineDesc.depthFormat = rhi::TextureFormat::Depth32_Float;
        pipelineDesc.depthTest = true;
        pipelineDesc.depthWrite = true;
        pipeline = device->CreatePipeline(pipelineDesc);
        if (!pipeline) return Fail(device->LastError());
        baseGraphicsPipelineDesc_=pipelineDesc;

        if (hdrSceneGraphEnabled) {
            // A real scene-wide sampled HDR post-process path, not a
            // center-texel-only shader. The full-screen triangle uses the
            // existing position/color vertex ABI and 64-byte WVP.
            const char* toneSource = language == "hlsl"
                ? horizon::shaders::kHdrSceneCompositePixelHlsl
                : horizon::shaders::kHdrSceneCompositePixelGlsl;
            hdrCompositePixelShader = device->CreateShader(
                rhi::ShaderStage::Pixel, toneSource, std::strlen(toneSource),
                "PSMain", "ps_5_0");
            if (!hdrCompositePixelShader)
                return Fail("HDR scene composite shader: " + device->LastError());
            rhi::PipelineDesc post = pipelineDesc;
            post.renderTargetFormats[0] = rhi::TextureFormat::RGBA8_Unorm;
            post.pixelShader = hdrCompositePixelShader;
            post.depthTest = false;
            post.depthWrite = false;
            post.sampledColorTextureV1 = true;
            hdrCompositePipeline = device->CreatePipeline(post);
            if (!hdrCompositePipeline)
                return Fail("HDR scene composite pipeline: " + device->LastError());

            std::array<MeshVertex, 3> triangle{};
            triangle[0].position[0] = -1.0f;
            triangle[0].position[1] = -1.0f;
            triangle[1].position[0] = 3.0f;
            triangle[1].position[1] = -1.0f;
            triangle[2].position[0] = -1.0f;
            triangle[2].position[1] = 3.0f;
            for (auto& vertex : triangle) vertex.color[0] = hdrSceneExposure;
            const std::array<std::uint32_t, 3> indices{0u,1u,2u};
            rhi::BufferDesc vertexBufferDesc{};
            vertexBufferDesc.sizeBytes = sizeof(triangle);
            vertexBufferDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
            vertexBufferDesc.residency = rhi::MemoryResidency::HostVisible;
            vertexBufferDesc.initialData = triangle.data();
            hdrCompositeVertices = device->CreateBuffer(vertexBufferDesc);
            rhi::BufferDesc indexBufferDesc{};
            indexBufferDesc.sizeBytes = sizeof(indices);
            indexBufferDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Index);
            indexBufferDesc.residency = rhi::MemoryResidency::HostVisible;
            indexBufferDesc.initialData = indices.data();
            hdrCompositeIndices = device->CreateBuffer(indexBufferDesc);
            if (!hdrCompositeVertices || !hdrCompositeIndices)
                return Fail("HDR composite fullscreen geometry: " + device->LastError());
        }

        // BH-001D preview: explicitly opt-in, classic meshes with authored normals
        // only. Atlas, virtual page and GPU-driven submissions remain unlit.
        blackHorizonClassicEnabled = EnvAnsi("BLACK_ENGINE_BLACK_HORIZON") == "1";
        if (blackHorizonClassicEnabled) {
            if (device->BackendName() != "Direct3D 12" && device->Api() != rhi::Api::Vulkan)
                return Fail("Black-Horizon classic preview requires native D3D12 or Vulkan");
            if (language != "hlsl" && language != "glsl")
                return Fail("Black-Horizon preview requires HLSL or GLSL shader support");
            const char* litVs = language == "hlsl"
                ? horizon::shaders::kMatrixVertexHlsl
                : horizon::shaders::kMatrixVertexGlsl;
            const char* litPs = language == "hlsl"
                ? horizon::shaders::kPreviewPixelHlsl
                : horizon::shaders::kPreviewPixelGlsl;
            litVertexShader = device->CreateShader(
                rhi::ShaderStage::Vertex, litVs, std::strlen(litVs), "VSMain", "vs_5_0");
            litPixelShader = device->CreateShader(
                rhi::ShaderStage::Pixel, litPs, std::strlen(litPs), "PSMain", "ps_5_0");
            if (!litVertexShader || !litPixelShader)
                return Fail("Black-Horizon shader creation: " + device->LastError());
            rhi::PipelineDesc litDesc = pipelineDesc;
            litDesc.vertexShader = litVertexShader;
            litDesc.pixelShader = litPixelShader;
            litDesc.directionalLightingV1 = true;
            litDesc.normalStreamV1 = true;
            litDesc.normalMatrixV1 = true;
            litDesc.materialV1 = true;
            litPipeline = device->CreatePipeline(litDesc);
            if (!litPipeline)
                return Fail("Black-Horizon pipeline creation: " + device->LastError());

            // H1.0B.4 scene material submission is linear-HDR only. The
            // legacy lit preview remains available when the HDR graph is off.
            if (hdrSceneGraphEnabled) {
                horizonMaterialPipelineBaseDesc = pipelineDesc;
                const char* texturedVs = language == "hlsl"
                    ? horizon::shaders::kUvNormalVertexHlsl
                    : horizon::shaders::kUvNormalVertexGlsl;
                const char* texturedPs = language == "hlsl"
                    ? horizon::shaders::kUvTexturedPbrPixelHlsl
                    : horizon::shaders::kUvTexturedPbrPixelGlsl;
                texturedVertexShader = device->CreateShader(
                    rhi::ShaderStage::Vertex, texturedVs, std::strlen(texturedVs),
                    "VSMain", "vs_5_0");
                texturedPixelShader = device->CreateShader(
                    rhi::ShaderStage::Pixel, texturedPs, std::strlen(texturedPs),
                    "PSMain", "ps_5_0");
                if (!texturedVertexShader || !texturedPixelShader)
                    return Fail("Black-Horizon textured shader creation: " + device->LastError());
                // H1.0C.3: base color and packed metallic/roughness may
                // carry independent U/V addressing. Pre-create the bounded
                // 4x4 sampler cross-product; no mutable sampler descriptors.
                for (std::uint32_t samplerMode = 0; samplerMode < 16; ++samplerMode) {
                    const std::uint32_t baseMode=samplerMode&3u;
                    const std::uint32_t mrMode=(samplerMode>>2u)&3u;
                    const auto baseU = (baseMode & 1u)
                        ? rhi::GraphicsTextureAddressV1::Repeat
                        : rhi::GraphicsTextureAddressV1::Clamp;
                    const auto baseV = (baseMode & 2u)
                        ? rhi::GraphicsTextureAddressV1::Repeat
                        : rhi::GraphicsTextureAddressV1::Clamp;
                    const auto mrU = (mrMode & 1u)
                        ? rhi::GraphicsTextureAddressV1::Repeat
                        : rhi::GraphicsTextureAddressV1::Clamp;
                    const auto mrV = (mrMode & 2u)
                        ? rhi::GraphicsTextureAddressV1::Repeat
                        : rhi::GraphicsTextureAddressV1::Clamp;
                    const rhi::GraphicsResourceBindingV1 materialBindings[5] = {
                        {3,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,baseU,baseV},
                        {4,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,mrU,mrV},
                        {5,rhi::GraphicsResourceKindV1::UniformBuffer,
                           rhi::GraphicsResourceStageV1::Fragment},
                        {7,rhi::GraphicsResourceKindV1::SampledTextureCube,
                           rhi::GraphicsResourceStageV1::Fragment},
                        {9,rhi::GraphicsResourceKindV1::UniformBuffer,
                           rhi::GraphicsResourceStageV1::Fragment}
                    };
                    const rhi::GraphicsResourceLayoutV1 materialLayout{
                        1, materialBindings, 5};
                    rhi::PipelineDesc texturedDesc = pipelineDesc;
                    texturedDesc.vertexShader = texturedVertexShader;
                    texturedDesc.pixelShader = texturedPixelShader;
                    // Lighting for this shader is packed in UBO @5.
                    texturedDesc.directionalLightingV1 = false;
                    texturedDesc.normalStreamV1 = true;
                    texturedDesc.texcoordStreamV1 = true;
                    texturedDesc.normalMatrixV1 = true;
                    texturedDesc.materialV1 = false;
                    texturedDesc.graphicsResourceLayoutV1 = &materialLayout;
                    // glTF triangle fronts are counter-clockwise. These
                    // no-cull variants are the double-sided material family.
                    texturedDesc.frontFaceV1 =
                        rhi::GraphicsFrontFaceV1::CounterClockwise;
                    texturedPipelines[samplerMode] = device->CreatePipeline(texturedDesc);
                    if (!texturedPipelines[samplerMode])
                        return Fail("Black-Horizon textured sampler pipeline creation: " +
                                    device->LastError());
                }

                // H1.0D.2: normal-mapped materials add an authored
                // tangent stream plus a third independently addressed 2D
                // texture. Keep the accepted C.3 path intact and build a
                // separate bounded 4x4x4 sampler cross-product.
                const char* normalMappedVs = language == "hlsl"
                    ? horizon::shaders::kNormalMappedPbrVertexHlsl
                    : horizon::shaders::kNormalMappedPbrVertexGlsl;
                const char* normalMappedPs = language == "hlsl"
                    ? horizon::shaders::kNormalMappedPbrPixelHlsl
                    : horizon::shaders::kNormalMappedPbrPixelGlsl;
                normalMappedVertexShader = device->CreateShader(
                    rhi::ShaderStage::Vertex, normalMappedVs,
                    std::strlen(normalMappedVs), "VSMain", "vs_5_0");
                normalMappedPixelShader = device->CreateShader(
                    rhi::ShaderStage::Pixel, normalMappedPs,
                    std::strlen(normalMappedPs), "PSMain", "ps_5_0");
                if (!normalMappedVertexShader || !normalMappedPixelShader)
                    return Fail("Black-Horizon normal-mapped shader creation: " +
                                device->LastError());

                for (std::uint32_t samplerMode=0;samplerMode<64;++samplerMode) {
                    const auto address=[](std::uint32_t mode,std::uint32_t bit) {
                        return (mode & bit)
                            ? rhi::GraphicsTextureAddressV1::Repeat
                            : rhi::GraphicsTextureAddressV1::Clamp;
                    };
                    const std::uint32_t baseMode=samplerMode&3u;
                    const std::uint32_t mrMode=(samplerMode>>2u)&3u;
                    const std::uint32_t normalMode=(samplerMode>>4u)&3u;
                    const rhi::GraphicsResourceBindingV1 materialBindings[6] = {
                        {3,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,
                           address(baseMode,1u),address(baseMode,2u)},
                        {4,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,
                           address(mrMode,1u),address(mrMode,2u)},
                        {5,rhi::GraphicsResourceKindV1::UniformBuffer,
                           rhi::GraphicsResourceStageV1::Fragment},
                        {6,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,
                           address(normalMode,1u),address(normalMode,2u)},
                        {7,rhi::GraphicsResourceKindV1::SampledTextureCube,
                           rhi::GraphicsResourceStageV1::Fragment},
                        {9,rhi::GraphicsResourceKindV1::UniformBuffer,
                           rhi::GraphicsResourceStageV1::Fragment}
                    };
                    const rhi::GraphicsResourceLayoutV1 materialLayout{
                        1,materialBindings,6};
                    rhi::PipelineDesc normalMappedDesc=pipelineDesc;
                    normalMappedDesc.vertexShader=normalMappedVertexShader;
                    normalMappedDesc.pixelShader=normalMappedPixelShader;
                    normalMappedDesc.directionalLightingV1=false;
                    normalMappedDesc.normalStreamV1=true;
                    normalMappedDesc.texcoordStreamV1=true;
                    normalMappedDesc.tangentStreamV1=true;
                    normalMappedDesc.normalMatrixV1=false;
                    normalMappedDesc.tangentFrameV1=true;
                    normalMappedDesc.materialV1=false;
                    normalMappedDesc.graphicsResourceLayoutV1=&materialLayout;
                    normalMappedDesc.frontFaceV1=
                        rhi::GraphicsFrontFaceV1::CounterClockwise;
                    normalMappedPipelines[samplerMode]=
                        device->CreatePipeline(normalMappedDesc);
                    if (!normalMappedPipelines[samplerMode])
                        return Fail(
                            "Black-Horizon normal-mapped sampler pipeline creation: " +
                            device->LastError());
                }

                // H1.0E.2b: emissive texture is an independent sRGB
                // resource at binding 8. Preserve authored wrap state without
                // changing the accepted C.3/D.2 pipeline families.
                const char* emissivePs = language == "hlsl"
                    ? horizon::shaders::kUvEmissivePbrPixelHlsl
                    : horizon::shaders::kUvEmissivePbrPixelGlsl;
                const char* emissiveNormalPs = language == "hlsl"
                    ? horizon::shaders::kNormalEmissivePbrPixelHlsl
                    : horizon::shaders::kNormalEmissivePbrPixelGlsl;
                emissivePixelShader = device->CreateShader(
                    rhi::ShaderStage::Pixel,emissivePs,
                    std::strlen(emissivePs),"PSMain","ps_5_0");
                emissiveNormalMappedPixelShader = device->CreateShader(
                    rhi::ShaderStage::Pixel,emissiveNormalPs,
                    std::strlen(emissiveNormalPs),"PSMain","ps_5_0");
                if (!emissivePixelShader || !emissiveNormalMappedPixelShader)
                    return Fail("Black-Horizon emissive shader creation: " +
                                device->LastError());

                for (std::uint32_t samplerMode=0;samplerMode<64;++samplerMode) {
                    const auto address=[](std::uint32_t mode,std::uint32_t bit) {
                        return (mode & bit)
                            ? rhi::GraphicsTextureAddressV1::Repeat
                            : rhi::GraphicsTextureAddressV1::Clamp;
                    };
                    const std::uint32_t baseMode=samplerMode&3u;
                    const std::uint32_t mrMode=(samplerMode>>2u)&3u;
                    const std::uint32_t emissiveMode=(samplerMode>>4u)&3u;
                    const rhi::GraphicsResourceBindingV1 bindings[6] = {
                        {3,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,
                           address(baseMode,1u),address(baseMode,2u)},
                        {4,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,
                           address(mrMode,1u),address(mrMode,2u)},
                        {5,rhi::GraphicsResourceKindV1::UniformBuffer,
                           rhi::GraphicsResourceStageV1::Fragment},
                        {7,rhi::GraphicsResourceKindV1::SampledTextureCube,
                           rhi::GraphicsResourceStageV1::Fragment},
                        {8,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,
                           address(emissiveMode,1u),address(emissiveMode,2u)},
                        {9,rhi::GraphicsResourceKindV1::UniformBuffer,
                           rhi::GraphicsResourceStageV1::Fragment}
                    };
                    const rhi::GraphicsResourceLayoutV1 layout{1,bindings,6};
                    rhi::PipelineDesc desc=pipelineDesc;
                    desc.vertexShader=texturedVertexShader;
                    desc.pixelShader=emissivePixelShader;
                    desc.directionalLightingV1=false;
                    desc.normalStreamV1=true;
                    desc.texcoordStreamV1=true;
                    desc.normalMatrixV1=true;
                    desc.materialV1=false;
                    desc.graphicsResourceLayoutV1=&layout;
                    desc.frontFaceV1=
                        rhi::GraphicsFrontFaceV1::CounterClockwise;
                    emissivePipelines[samplerMode]=device->CreatePipeline(desc);
                    if (!emissivePipelines[samplerMode])
                        return Fail(
                            "Black-Horizon emissive sampler pipeline creation: " +
                            device->LastError());
                }

                for (std::uint32_t samplerMode=0;samplerMode<256;++samplerMode) {
                    const auto address=[](std::uint32_t mode,std::uint32_t bit) {
                        return (mode & bit)
                            ? rhi::GraphicsTextureAddressV1::Repeat
                            : rhi::GraphicsTextureAddressV1::Clamp;
                    };
                    const std::uint32_t baseMode=samplerMode&3u;
                    const std::uint32_t mrMode=(samplerMode>>2u)&3u;
                    const std::uint32_t normalMode=(samplerMode>>4u)&3u;
                    const std::uint32_t emissiveMode=(samplerMode>>6u)&3u;
                    const rhi::GraphicsResourceBindingV1 bindings[7] = {
                        {3,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,
                           address(baseMode,1u),address(baseMode,2u)},
                        {4,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,
                           address(mrMode,1u),address(mrMode,2u)},
                        {5,rhi::GraphicsResourceKindV1::UniformBuffer,
                           rhi::GraphicsResourceStageV1::Fragment},
                        {6,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,
                           address(normalMode,1u),address(normalMode,2u)},
                        {7,rhi::GraphicsResourceKindV1::SampledTextureCube,
                           rhi::GraphicsResourceStageV1::Fragment},
                        {8,rhi::GraphicsResourceKindV1::SampledTexture2D,
                           rhi::GraphicsResourceStageV1::Fragment,
                           address(emissiveMode,1u),address(emissiveMode,2u)},
                        {9,rhi::GraphicsResourceKindV1::UniformBuffer,
                           rhi::GraphicsResourceStageV1::Fragment}
                    };
                    const rhi::GraphicsResourceLayoutV1 layout{1,bindings,7};
                    rhi::PipelineDesc desc=pipelineDesc;
                    desc.vertexShader=normalMappedVertexShader;
                    desc.pixelShader=emissiveNormalMappedPixelShader;
                    desc.directionalLightingV1=false;
                    desc.normalStreamV1=true;
                    desc.texcoordStreamV1=true;
                    desc.tangentStreamV1=true;
                    desc.normalMatrixV1=false;
                    desc.tangentFrameV1=true;
                    desc.materialV1=false;
                    desc.graphicsResourceLayoutV1=&layout;
                    desc.frontFaceV1=
                        rhi::GraphicsFrontFaceV1::CounterClockwise;
                    emissiveNormalMappedPipelines[samplerMode]=
                        device->CreatePipeline(desc);
                    if (!emissiveNormalMappedPipelines[samplerMode])
                        return Fail(
                            "Black-Horizon emissive normal-map pipeline creation: " +
                            device->LastError());
                }

                // The direct-only H1.0B shader keeps the environment term at
                // zero, but the typed layout still requires a valid Cube.
                // Use one immutable black cube until real IBL lands.
                rhi::TextureDesc cubeDesc{};
                cubeDesc.width = cubeDesc.height = 1;
                cubeDesc.dimension = rhi::TextureDimensionV1::Cube;
                cubeDesc.mipLevels = 1;
                cubeDesc.format = rhi::TextureFormat::RGBA16_Float;
                cubeDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                                 static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
                blackHorizonFallbackEnvironment = device->CreateTexture(cubeDesc);
                rhi::TextureDesc cubeDepthDesc{};
                cubeDepthDesc.width = cubeDepthDesc.height = 1;
                cubeDepthDesc.format = rhi::TextureFormat::Depth32_Float;
                cubeDepthDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
                const auto cubeDepth = device->CreateTexture(cubeDepthDesc);
                if (!blackHorizonFallbackEnvironment || !cubeDepth)
                    return Fail("Black-Horizon fallback environment allocation: " + device->LastError());
                const float black[4] = {0,0,0,1};
                auto prepareEnvironment = device->BeginCommandList();
                bool environmentReady = prepareEnvironment &&
                    device->TransitionTexture(prepareEnvironment,cubeDepth,
                                              rhi::TextureState::DepthAttachment) &&
                    device->TransitionTexture(prepareEnvironment,
                                              blackHorizonFallbackEnvironment,
                                              rhi::TextureState::ColorAttachment);
                for (std::uint32_t face=0; face<6 && environmentReady; ++face) {
                    environmentReady = device->BeginTextureCubeFacePass(
                        prepareEnvironment,blackHorizonFallbackEnvironment,
                        cubeDepth,face,0,black);
                    if (environmentReady) device->EndRenderPass(prepareEnvironment);
                }
                environmentReady = environmentReady &&
                    device->TransitionTexture(prepareEnvironment,
                        blackHorizonFallbackEnvironment,rhi::TextureState::ShaderRead);
                if (prepareEnvironment) device->EndCommandList(prepareEnvironment);
                const auto environmentFence = environmentReady
                    ? device->Submit(prepareEnvironment) : 0u;
                device->Destroy(cubeDepth);
                if (!environmentReady || !environmentFence)
                    return Fail("Black-Horizon fallback environment preparation: " +
                                device->LastError());
            }
        }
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
        gpuDrivenSupported = !blackHorizonClassicEnabled && gpuCullingOverride != "0" &&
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

            if (!source->computePageRequests)
                return Fail("GPU-driven backend is missing the page-request compaction shader");
            pageRequestComputeShader = device->CreateShader(
                rhi::ShaderStage::Compute, source->computePageRequests,
                std::strlen(source->computePageRequests), "main",
                language == "hlsl" ? "cs_5_0" : "comp");
            if (!pageRequestComputeShader) return Fail(device->LastError());
            const rhi::ComputeStorageBindingDesc pageRequestBindings[] = {
                {0, rhi::StorageBufferAccess::ReadOnly},
                {1, rhi::StorageBufferAccess::ReadOnly},
                {2, rhi::StorageBufferAccess::ReadWrite},
                {3, rhi::StorageBufferAccess::ReadWrite},
            };
            rhi::ComputePipelineDesc pageRequestDesc;
            pageRequestDesc.computeShader = pageRequestComputeShader;
            pageRequestDesc.storageBindings = pageRequestBindings;
            pageRequestDesc.storageBindingCount =
                static_cast<std::uint32_t>(std::size(pageRequestBindings));
            pageRequestComputePipeline =
                device->CreateComputePipeline(pageRequestDesc);
            if (!pageRequestComputePipeline) return Fail(device->LastError());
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
        // Preserve the legacy MeshVertex ABI. Normal sidecars are uploaded
        // only for this explicit opt-in preview and only when authored.
        if (blackHorizonClassicEnabled && mesh.normals.size() == mesh.vertices.size()) {
            rhi::BufferDesc normalDesc{};
            normalDesc.sizeBytes = mesh.normals.size() * sizeof(MeshNormal);
            normalDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
            normalDesc.residency = vertexDesc.residency;
            normalDesc.initialData = mesh.normals.data();
            gpu.normals = device->CreateBuffer(normalDesc);
            if (!gpu.normals) {
                const std::string error = device->LastError();
                device->Destroy(gpu.vertices);
                device->Destroy(gpu.indices);
                gpu = {};
                return Fail("Black-Horizon normal upload: " + error);
            }
        }
        if (blackHorizonClassicEnabled &&
            mesh.texcoords0.size() == mesh.vertices.size()) {
            rhi::BufferDesc uvDesc{};
            uvDesc.sizeBytes = mesh.texcoords0.size() * sizeof(MeshTexcoord);
            uvDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
            uvDesc.residency = vertexDesc.residency;
            uvDesc.initialData = mesh.texcoords0.data();
            gpu.texcoords0 = device->CreateBuffer(uvDesc);
            if (!gpu.texcoords0) {
                const std::string error = device->LastError();
                device->Destroy(gpu.vertices);
                device->Destroy(gpu.indices);
                if (gpu.normals) device->Destroy(gpu.normals);
                gpu = {};
                return Fail("Black-Horizon UV0 upload: " + error);
            }
        }
        if (blackHorizonClassicEnabled &&
            mesh.tangents.size() == mesh.vertices.size()) {
            rhi::BufferDesc tangentDesc{};
            tangentDesc.sizeBytes = mesh.tangents.size() * sizeof(MeshTangent);
            tangentDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
            tangentDesc.residency = vertexDesc.residency;
            tangentDesc.initialData = mesh.tangents.data();
            gpu.tangents = device->CreateBuffer(tangentDesc);
            if (!gpu.tangents) {
                const std::string error = device->LastError();
                device->Destroy(gpu.vertices);
                device->Destroy(gpu.indices);
                if (gpu.normals) device->Destroy(gpu.normals);
                if (gpu.texcoords0) device->Destroy(gpu.texcoords0);
                if (gpu.tangents) device->Destroy(gpu.tangents);
                gpu = {};
                return Fail("Black-Horizon tangent upload: " + error);
            }
        }
        gpu.indexCount = static_cast<std::uint32_t>(mesh.indices.size());
        return true;
    }

    bool UploadMaterialImageGpu(
        const horizon::MaterialImageRgba8V1& image,
        rhi::TextureHandle& output,
        bool generateColorMips = true,
        bool normalVectorMips = false) {
        output = {};
        if (!image.width || !horizon::ValidateMaterialImageRgba8V1(image))
            return Fail("Black-Horizon material image upload received invalid image");

        std::vector<horizon::MaterialMipLevelRgba8V1> mipChain;
        std::vector<std::uint64_t> mipOffsets;
        std::vector<std::uint32_t> mipRowPitches;
        std::vector<std::uint8_t> uploadBytes;
        try {
            if (generateColorMips) {
                const bool built = normalVectorMips
                    ? horizon::BuildNormalMapMipChainRgba8V1(image,mipChain)
                    : horizon::BuildMaterialMipChainRgba8V1(image,mipChain);
                if (!built || mipChain.empty())
                    return Fail(normalVectorMips
                        ? "Black-Horizon normal-map mip generation failed"
                        : "Black-Horizon material mip generation failed");
            } else {
                mipChain.push_back({image.width,image.height,image.rgba});
            }
            mipOffsets.resize(mipChain.size());
            mipRowPitches.resize(mipChain.size());
            std::uint64_t totalBytes=0;
            for (std::size_t mip=0;mip<mipChain.size();++mip) {
                const auto& level=mipChain[mip];
                const std::uint32_t tightPitch=level.width*4u;
                const std::uint32_t rowPitch=(tightPitch+255u)&~255u;
                totalBytes=(totalBytes+511ull)&~511ull;
                mipOffsets[mip]=totalBytes;
                mipRowPitches[mip]=rowPitch;
                totalBytes+=static_cast<std::uint64_t>(rowPitch)*level.height;
            }
            uploadBytes.resize(static_cast<std::size_t>(totalBytes));
            for (std::size_t mip=0;mip<mipChain.size();++mip) {
                const auto& level=mipChain[mip];
                const std::uint32_t tightPitch=level.width*4u;
                for (std::uint32_t y=0;y<level.height;++y) {
                    std::memcpy(uploadBytes.data()+mipOffsets[mip]+
                                    static_cast<std::size_t>(y)*mipRowPitches[mip],
                                level.rgba.data()+static_cast<std::size_t>(y)*tightPitch,
                                tightPitch);
                }
            }
        } catch (const std::bad_alloc&) {
            return Fail("Black-Horizon material mip/staging allocation failed");
        }

        rhi::TextureDesc textureDesc{};
        textureDesc.width = image.width;
        textureDesc.height = image.height;
        textureDesc.mipLevels=static_cast<std::uint8_t>(mipChain.size());
        textureDesc.format = image.encoding == horizon::ColorEncodingV1::SRGB
            ? rhi::TextureFormat::RGBA8_SRGB
            : rhi::TextureFormat::RGBA8_Unorm;
        textureDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                            static_cast<std::uint16_t>(rhi::TextureUsage::Sampled) |
                            static_cast<std::uint16_t>(rhi::TextureUsage::CopyDestination);
        rhi::TextureHandle texture = device->CreateTexture(textureDesc);
        if (!texture)
            return Fail("Black-Horizon material texture: " + device->LastError());

        rhi::BufferDesc uploadDesc{};
        uploadDesc.sizeBytes = uploadBytes.size();
        uploadDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
        uploadDesc.residency = rhi::MemoryResidency::HostVisible;
        uploadDesc.initialData = uploadBytes.data();
        rhi::BufferHandle upload = device->CreateBuffer(uploadDesc);
        if (!upload) {
            const std::string uploadError = device->LastError();
            device->Destroy(texture);
            return Fail("Black-Horizon material staging buffer: " + uploadError);
        }

        auto copy = device->BeginCommandList();
        bool copied = copy &&
            device->TransitionTexture(copy, texture, rhi::TextureState::CopyDestination);
        for (std::uint32_t mip=0;copied && mip<mipChain.size();++mip)
            copied=device->CopyBufferToTexture2DMipV1(
                copy,upload,mipOffsets[mip],mipRowPitches[mip],texture,mip);
        copied=copied &&
            device->TransitionTexture(copy, texture, rhi::TextureState::ShaderRead);
        if (copy) device->EndCommandList(copy);
        const std::uint64_t fence = copied ? device->Submit(copy) : 0u;
        if (!copied || !fence) {
            const std::string uploadError = device->LastError();
            device->Destroy(upload);
            device->Destroy(texture);
            return Fail("Black-Horizon material GPU upload: " + uploadError);
        }
        device->Destroy(upload);
        output=texture;
        return true;
    }


    rhi::PipelineHandle ResolveMaterialRasterPipeline(
        HorizonMaterialPipelineFamily family,std::uint8_t samplerMode,
        bool doubleSided,bool reflected,bool blend) {
        const bool normalMapped =
            family==HorizonMaterialPipelineFamily::NormalMapped ||
            family==HorizonMaterialPipelineFamily::EmissiveNormalMapped;
        const bool emissive =
            family==HorizonMaterialPipelineFamily::Emissive ||
            family==HorizonMaterialPipelineFamily::EmissiveNormalMapped;

        if (family==HorizonMaterialPipelineFamily::Textured)
            samplerMode&=15u;
        else if (family==HorizonMaterialPipelineFamily::NormalMapped)
            samplerMode&=63u;
        else if (family==HorizonMaterialPipelineFamily::Emissive)
            samplerMode=static_cast<std::uint8_t>(
                (samplerMode & 0x0fu) | ((samplerMode >> 2u) & 0x30u));

        // Double-sided materials never need transform-parity PSOs:
        // culling is disabled, and the rasterizer's actual front/back result
        // must reach SV_IsFrontFace/gl_FrontFacing unchanged so the shader can
        // flip only true back-face shading normals. Transform parity only
        // compensates single-sided culling.
        if (doubleSided && !blend) {
            switch(family) {
            case HorizonMaterialPipelineFamily::Textured:
                return texturedPipelines[samplerMode & 15u];
            case HorizonMaterialPipelineFamily::NormalMapped:
                return normalMappedPipelines[samplerMode & 63u];
            case HorizonMaterialPipelineFamily::Emissive:
                return emissivePipelines[samplerMode & 63u];
            case HorizonMaterialPipelineFamily::EmissiveNormalMapped:
                return emissiveNormalMappedPipelines[samplerMode];
            }
        }

        const bool rasterReflected=!doubleSided && reflected;
        const std::uint32_t key=
            std::uint32_t(samplerMode) |
            (std::uint32_t(family) << 8u) |
            (doubleSided ? (1u << 10u) : 0u) |
            (rasterReflected ? (1u << 11u) : 0u) |
            (blend ? (1u << 12u) : 0u);
        if (const auto found=horizonMaterialRasterPipelines_.find(key);
            found!=horizonMaterialRasterPipelines_.end())
            return found->second;

        const auto address=[](std::uint32_t mode,std::uint32_t bit) {
            return (mode & bit)
                ? rhi::GraphicsTextureAddressV1::Repeat
                : rhi::GraphicsTextureAddressV1::Clamp;
        };
        const std::uint32_t baseMode=samplerMode & 3u;
        const std::uint32_t mrMode=(samplerMode >> 2u) & 3u;
        const std::uint32_t normalMode=normalMapped
            ? ((samplerMode >> 4u) & 3u) : 0u;
        const std::uint32_t emissiveMode=emissive
            ? ((samplerMode >> (normalMapped ? 6u : 4u)) & 3u) : 0u;

        std::array<rhi::GraphicsResourceBindingV1,7> bindings{};
        std::uint32_t count=0;
        bindings[count++]={3,rhi::GraphicsResourceKindV1::SampledTexture2D,
            rhi::GraphicsResourceStageV1::Fragment,
            address(baseMode,1u),address(baseMode,2u)};
        bindings[count++]={4,rhi::GraphicsResourceKindV1::SampledTexture2D,
            rhi::GraphicsResourceStageV1::Fragment,
            address(mrMode,1u),address(mrMode,2u)};
        bindings[count++]={5,rhi::GraphicsResourceKindV1::UniformBuffer,
            rhi::GraphicsResourceStageV1::Fragment};
        if (normalMapped) {
            bindings[count++]={6,rhi::GraphicsResourceKindV1::SampledTexture2D,
                rhi::GraphicsResourceStageV1::Fragment,
                address(normalMode,1u),address(normalMode,2u)};
        }
        bindings[count++]={7,rhi::GraphicsResourceKindV1::SampledTextureCube,
            rhi::GraphicsResourceStageV1::Fragment};
        if (emissive) {
            bindings[count++]={8,rhi::GraphicsResourceKindV1::SampledTexture2D,
                rhi::GraphicsResourceStageV1::Fragment,
                address(emissiveMode,1u),address(emissiveMode,2u)};
        }
        bindings[count++]={9,rhi::GraphicsResourceKindV1::UniformBuffer,
            rhi::GraphicsResourceStageV1::Fragment};
        const rhi::GraphicsResourceLayoutV1 layout{1,bindings.data(),count};

        rhi::PipelineDesc desc=horizonMaterialPipelineBaseDesc;
        desc.vertexShader=normalMapped
            ? normalMappedVertexShader : texturedVertexShader;
        desc.pixelShader=normalMapped
            ? (emissive ? emissiveNormalMappedPixelShader
                        : normalMappedPixelShader)
            : (emissive ? emissivePixelShader : texturedPixelShader);
        desc.directionalLightingV1=false;
        desc.normalStreamV1=true;
        desc.texcoordStreamV1=true;
        desc.tangentStreamV1=normalMapped;
        desc.normalMatrixV1=!normalMapped;
        desc.tangentFrameV1=normalMapped;
        desc.materialV1=false;
        desc.graphicsResourceLayoutV1=&layout;
        desc.cullModeV1=doubleSided
            ? rhi::GraphicsCullModeV1::None
            : rhi::GraphicsCullModeV1::Back;
        desc.frontFaceV1=rasterReflected
            ? rhi::GraphicsFrontFaceV1::Clockwise
            : rhi::GraphicsFrontFaceV1::CounterClockwise;
        if (blend) {
            desc.blendModeV1=rhi::GraphicsBlendModeV1::Alpha;
            desc.depthTest=true;
            desc.depthWrite=false;
        }

        const auto created=device->CreatePipeline(desc);
        if (!created) {
            Fail("Black-Horizon material raster pipeline creation: " +
                 device->LastError());
            return {};
        }
        horizonMaterialRasterPipelines_.emplace(key,created);
        return created;
    }

    void PruneMaterialGpuCache() {
        for (auto it = materialGpuCache_.begin(); it != materialGpuCache_.end();) {
            if (!it->owner.expired()) {
                ++it;
                continue;
            }
            if (it->baseColor) device->Destroy(it->baseColor);
            if (it->metallicRoughness) device->Destroy(it->metallicRoughness);
            if (it->normalMap) device->Destroy(it->normalMap);
            if (it->emissive) device->Destroy(it->emissive);
            if (it->parameters) device->Destroy(it->parameters);
            it = materialGpuCache_.erase(it);
        }
    }


    static horizon::TexturedPbrMaterialV1 MaterialParametersFromAsset(
        const horizon::MaterialAssetV1& owner) noexcept {
        horizon::TexturedPbrMaterialV1 material{};
        material.baseColorFactor = {
            owner.baseColorFactor[0],
            owner.baseColorFactor[1],
            owner.baseColorFactor[2]};
        material.metallic = owner.metallicFactor;
        material.perceptualRoughness = owner.roughnessFactor;
        material.normalScale = owner.normalScale;
        material.emissiveFactor = owner.emissiveFactor;
        material.baseColorAlpha = owner.baseColorFactor[3];
        material.alphaMode = owner.alphaMode;
        material.alphaCutoff = owner.alphaCutoff;
        material.doubleSided = owner.doubleSided;
        material.diagnosticEnvironmentWeight = 0.0f;
        return material;
    }

    bool PackMaterialParametersForLight(
        const horizon::MaterialAssetV1& owner,
        const horizon::DirectionalLight& light,
        horizon::GpuTexturedPbrV1& output) const noexcept {
        const auto material=MaterialParametersFromAsset(owner);
        return horizon::PackTexturedPbrV1(
            material,light,{0,0,1},output);
    }

    bool ApplySceneLighting(const Scene& scene) {
        const auto next=scene.LightingV1();
        if (!horizon::Validate(next))
            return Fail("Black-Horizon scene lighting is invalid");

        activeSceneLighting_=next;
        activeDirectionalLight_=next.sun.directional;
        if (!next.sun.enabled)
            activeDirectionalLight_.illuminanceLux=0.0f;
        renderedLightingRevision=scene.LightingRevision();
        return true;
    }

    bool PrepareSceneLightingBuffer() {
        activeSceneLightingBuffer_={};
        if (!blackHorizonClassicEnabled &&
            !activeSceneAtmosphere_.enabled)
            return true;
        if (!device || !device->SupportsBufferUpdates())
            return Fail(
                "Black-Horizon scene lighting requires updateable uniform buffers");

        horizon::GpuDirectionalLightingV1 packed{};
        if (!horizon::PackSceneLightingV1(
                activeSceneLighting_,packed))
            return Fail("Black-Horizon scene lighting GPU packing failed");

        const std::size_t slot=sceneLightingRingCursor_;
        const std::uint64_t priorFence=sceneLightingRingFenceValues_[slot];
        if (priorFence!=0u && device->CompletedValue()<priorFence) {
            if (!device->SupportsCompletionWait() ||
                !device->WaitForValue(priorFence))
                return Fail(
                    "Black-Horizon scene lighting ring wait failed: " +
                    device->LastError());
        }

        auto& buffer=sceneLightingRingBuffers_[slot];
        if (!buffer) {
            std::array<std::uint8_t,256> initial{};
            std::memcpy(initial.data(),&packed,sizeof(packed));
            rhi::BufferDesc desc{};
            desc.sizeBytes=initial.size();
            desc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Uniform);
            desc.residency=rhi::MemoryResidency::HostVisible;
            desc.initialData=initial.data();
            desc.persistentMap=true;
            desc.debugName=L"Black-Horizon Scene Lighting Ring";
            buffer=device->CreateBuffer(desc);
            if (!buffer)
                return Fail(
                    "Black-Horizon scene lighting buffer allocation: " +
                    device->LastError());
            sceneLightingRingRevisions_[slot]=renderedLightingRevision;
        } else if (
            sceneLightingRingRevisions_[slot]!=renderedLightingRevision) {
            if (!device->UpdateBuffer(
                    buffer,0,&packed,sizeof(packed)))
                return Fail(
                    "Black-Horizon scene lighting ring update: " +
                    device->LastError());
            bufferUpdateBytes_+=sizeof(packed);
            sceneLightingRingRevisions_[slot]=renderedLightingRevision;
        }

        activeSceneLightingBuffer_=buffer;
        return true;
    }


    bool ApplySceneAtmosphere(const Scene& scene) {
        const auto next=scene.AtmosphereV1();
        if (!horizon::Validate(next))
            return Fail("Black-Horizon scene atmosphere is invalid");
        activeSceneAtmosphere_=next;
        renderedAtmosphereRevision=scene.AtmosphereRevision();
        return true;
    }

    bool EnsureAtmosphereGpuResources() {
        if (atmosphereGpu_.ready) return true;
        if (!device || !hdrSceneGraphEnabled || !offscreenFrameGraphEnabled)
            return Fail(
                "Black-Horizon atmosphere requires the native HDR FrameGraph");
        if (device->BackendName()!="Direct3D 12" &&
            device->Api()!=rhi::Api::Vulkan)
            return Fail(
                "Black-Horizon atmosphere requires native D3D12 or Vulkan");

        const std::string_view language=device->ShaderLanguage();
        if (language!="hlsl" && language!="glsl")
            return Fail(
                "Black-Horizon atmosphere requires HLSL or GLSL shader support");

        const auto makeColor=[&](std::uint32_t w,std::uint32_t h) {
            rhi::TextureDesc desc{};
            desc.width=w;
            desc.height=h;
            desc.format=rhi::TextureFormat::RGBA16_Float;
            desc.usage=
                static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
            return device->CreateTexture(desc);
        };
        const auto makeDepth=[&](std::uint32_t w,std::uint32_t h) {
            rhi::TextureDesc desc{};
            desc.width=w;
            desc.height=h;
            desc.format=rhi::TextureFormat::Depth32_Float;
            desc.usage=
                static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
            return device->CreateTexture(desc);
        };

        atmosphereGpu_.transmittance=makeColor(
            horizon::kAtmosphereTransmittanceLutWidthV1,
            horizon::kAtmosphereTransmittanceLutHeightV1);
        atmosphereGpu_.transmittanceDepth=makeDepth(
            horizon::kAtmosphereTransmittanceLutWidthV1,
            horizon::kAtmosphereTransmittanceLutHeightV1);
        atmosphereGpu_.multipleScattering=makeColor(
            horizon::kAtmosphereMultipleScatteringLutWidthV1,
            horizon::kAtmosphereMultipleScatteringLutHeightV1);
        atmosphereGpu_.multipleScatteringDepth=makeDepth(
            horizon::kAtmosphereMultipleScatteringLutWidthV1,
            horizon::kAtmosphereMultipleScatteringLutHeightV1);
        atmosphereGpu_.skyView=makeColor(
            horizon::kAtmosphereSkyViewLutWidthV1,
            horizon::kAtmosphereSkyViewLutHeightV1);
        atmosphereGpu_.skyViewDepth=makeDepth(
            horizon::kAtmosphereSkyViewLutWidthV1,
            horizon::kAtmosphereSkyViewLutHeightV1);
        if (!atmosphereGpu_.transmittance ||
            !atmosphereGpu_.transmittanceDepth ||
            !atmosphereGpu_.multipleScattering ||
            !atmosphereGpu_.multipleScatteringDepth ||
            !atmosphereGpu_.skyView ||
            !atmosphereGpu_.skyViewDepth)
            return Fail(
                "Black-Horizon atmosphere LUT allocation: "+
                device->LastError());

        const char* transmittanceSource=language=="hlsl"
            ? horizon::shaders::kAtmosphereTransmittancePixelHlsl
            : horizon::shaders::kAtmosphereTransmittancePixelGlsl;
        const char* multipleSource=language=="hlsl"
            ? horizon::shaders::kAtmosphereMultipleScatteringPixelHlsl
            : horizon::shaders::kAtmosphereMultipleScatteringPixelGlsl;
        const char* skySource=language=="hlsl"
            ? horizon::shaders::kAtmosphereSkyViewPixelHlsl
            : horizon::shaders::kAtmosphereSkyViewPixelGlsl;
        const char* backgroundSource=language=="hlsl"
            ? horizon::shaders::kAtmosphereBackgroundPixelHlsl
            : horizon::shaders::kAtmosphereBackgroundPixelGlsl;

        atmosphereGpu_.transmittancePixel=device->CreateShader(
            rhi::ShaderStage::Pixel,transmittanceSource,
            std::strlen(transmittanceSource),"PSMain","ps_5_0");
        atmosphereGpu_.multipleScatteringPixel=device->CreateShader(
            rhi::ShaderStage::Pixel,multipleSource,
            std::strlen(multipleSource),"PSMain","ps_5_0");
        atmosphereGpu_.skyViewPixel=device->CreateShader(
            rhi::ShaderStage::Pixel,skySource,
            std::strlen(skySource),"PSMain","ps_5_0");
        atmosphereGpu_.backgroundPixel=device->CreateShader(
            rhi::ShaderStage::Pixel,backgroundSource,
            std::strlen(backgroundSource),"PSMain","ps_5_0");
        if (!atmosphereGpu_.transmittancePixel ||
            !atmosphereGpu_.multipleScatteringPixel ||
            !atmosphereGpu_.skyViewPixel ||
            !atmosphereGpu_.backgroundPixel)
            return Fail(
                "Black-Horizon atmosphere shader creation: "+
                device->LastError());

        rhi::GraphicsResourceBindingV1 transBinding{
            10,rhi::GraphicsResourceKindV1::UniformBuffer,
            rhi::GraphicsResourceStageV1::Fragment};
        const rhi::GraphicsResourceLayoutV1 transLayout{
            1,&transBinding,1};
        if (!rhi::IsGraphicsUniformOnlyLayoutV1(transLayout))
            return Fail("Black-Horizon transmittance layout validation");

        rhi::GraphicsResourceBindingV1 multipleBindings[2]{
            {10,rhi::GraphicsResourceKindV1::UniformBuffer,
                rhi::GraphicsResourceStageV1::Fragment},
            {11,rhi::GraphicsResourceKindV1::SampledTexture2D,
                rhi::GraphicsResourceStageV1::Fragment,
                rhi::GraphicsTextureAddressV1::Clamp,
                rhi::GraphicsTextureAddressV1::Clamp}
        };
        const rhi::GraphicsResourceLayoutV1 multipleLayout{
            1,multipleBindings,2};
        if (!rhi::IsGraphicsTextureUniformLayoutV1(multipleLayout))
            return Fail(
                "Black-Horizon multiple-scattering layout validation");

        rhi::GraphicsResourceBindingV1 skyBindings[4]{
            {9,rhi::GraphicsResourceKindV1::UniformBuffer,
                rhi::GraphicsResourceStageV1::Fragment},
            {10,rhi::GraphicsResourceKindV1::UniformBuffer,
                rhi::GraphicsResourceStageV1::Fragment},
            {11,rhi::GraphicsResourceKindV1::SampledTexture2D,
                rhi::GraphicsResourceStageV1::Fragment,
                rhi::GraphicsTextureAddressV1::Clamp,
                rhi::GraphicsTextureAddressV1::Clamp},
            {12,rhi::GraphicsResourceKindV1::SampledTexture2D,
                rhi::GraphicsResourceStageV1::Fragment,
                rhi::GraphicsTextureAddressV1::Clamp,
                rhi::GraphicsTextureAddressV1::Clamp}
        };
        const rhi::GraphicsResourceLayoutV1 skyLayout{
            1,skyBindings,4};
        if (!rhi::IsGraphicsAtmosphereSkyViewLayoutV1(skyLayout))
            return Fail("Black-Horizon sky-view layout validation");

        rhi::GraphicsResourceBindingV1 backgroundBindings[4]{
            {9,rhi::GraphicsResourceKindV1::UniformBuffer,
                rhi::GraphicsResourceStageV1::Fragment},
            {10,rhi::GraphicsResourceKindV1::UniformBuffer,
                rhi::GraphicsResourceStageV1::Fragment},
            {11,rhi::GraphicsResourceKindV1::SampledTexture2D,
                rhi::GraphicsResourceStageV1::Fragment,
                rhi::GraphicsTextureAddressV1::Clamp,
                rhi::GraphicsTextureAddressV1::Clamp},
            {13,rhi::GraphicsResourceKindV1::SampledTexture2D,
                rhi::GraphicsResourceStageV1::Fragment,
                rhi::GraphicsTextureAddressV1::Clamp,
                rhi::GraphicsTextureAddressV1::Clamp}
        };
        const rhi::GraphicsResourceLayoutV1 backgroundLayout{
            1,backgroundBindings,4};
        if (!rhi::IsGraphicsAtmosphereBackgroundLayoutV1(
                backgroundLayout))
            return Fail("Black-Horizon atmosphere background layout validation");

        const auto makePipeline=[&](
            rhi::ShaderHandle pixel,
            const rhi::GraphicsResourceLayoutV1& layout) {
            rhi::PipelineDesc desc=baseGraphicsPipelineDesc_;
            desc.renderTargetFormats[0]=rhi::TextureFormat::RGBA16_Float;
            desc.pixelShader=pixel;
            desc.graphicsResourceLayoutV1=&layout;
            desc.sampledColorTextureV1=false;
            desc.depthTest=false;
            desc.depthWrite=false;
            return device->CreatePipeline(desc);
        };
        atmosphereGpu_.transmittancePipeline=makePipeline(
            atmosphereGpu_.transmittancePixel,transLayout);
        atmosphereGpu_.multipleScatteringPipeline=makePipeline(
            atmosphereGpu_.multipleScatteringPixel,multipleLayout);
        atmosphereGpu_.skyViewPipeline=makePipeline(
            atmosphereGpu_.skyViewPixel,skyLayout);
        atmosphereGpu_.backgroundPipeline=makePipeline(
            atmosphereGpu_.backgroundPixel,backgroundLayout);
        if (!atmosphereGpu_.transmittancePipeline ||
            !atmosphereGpu_.multipleScatteringPipeline ||
            !atmosphereGpu_.skyViewPipeline ||
            !atmosphereGpu_.backgroundPipeline)
            return Fail(
                "Black-Horizon atmosphere pipeline creation: "+
                device->LastError());

        const std::array<std::uint32_t,3> indices{0u,1u,2u};
        rhi::BufferDesc indexDesc{};
        indexDesc.sizeBytes=sizeof(indices);
        indexDesc.usage=
            static_cast<std::uint16_t>(rhi::BufferUsage::Index);
        indexDesc.residency=rhi::MemoryResidency::HostVisible;
        indexDesc.initialData=indices.data();
        atmosphereGpu_.indices=device->CreateBuffer(indexDesc);
        if (!atmosphereGpu_.indices)
            return Fail(
                "Black-Horizon atmosphere fullscreen index buffer: "+
                device->LastError());

        atmosphereGpu_.ready=true;
        return true;
    }

    bool BuildAtmosphereFullscreenVertices(
        std::array<MeshVertex,3>& output) const noexcept {
        const float xScale=projection.at(0,0);
        const float yScale=projection.at(1,1);
        if (!std::isfinite(xScale) || !std::isfinite(yScale) ||
            std::abs(xScale)<=1.0e-7f ||
            std::abs(yScale)<=1.0e-7f)
            return false;
        const math::Vec3 right{
            view.at(0,0),view.at(1,0),view.at(2,0)};
        const math::Vec3 up{
            view.at(0,1),view.at(1,1),view.at(2,1)};
        const math::Vec3 backward{
            view.at(0,2),view.at(1,2),view.at(2,2)};
        const std::array<std::array<float,2>,3> ndc{{
            {-1.0f,-1.0f},{3.0f,-1.0f},{-1.0f,3.0f}
        }};
        output={};
        for (std::size_t i=0;i<output.size();++i) {
            const float x=ndc[i][0];
            const float y=ndc[i][1];
            output[i].position[0]=x;
            output[i].position[1]=y;
            output[i].position[2]=0.0f;
            const float vx=x/xScale;
            const float vy=y/yScale;
            output[i].color[0]=
                right.x*vx+up.x*vy-backward.x;
            output[i].color[1]=
                right.y*vx+up.y*vy-backward.y;
            output[i].color[2]=
                right.z*vx+up.z*vy-backward.z;
            for (float c : output[i].color)
                if (!std::isfinite(c)) return false;
        }
        return true;
    }

    bool PrepareAtmosphereFrame() {
        atmosphereGpu_.frameEnabled=false;
        atmosphereGpu_.activeAtmosphereUniform={};
        atmosphereGpu_.activeFullscreenVertices={};
        if (!activeSceneAtmosphere_.enabled) return true;
        if (!EnsureAtmosphereGpuResources()) return false;

        LodViewState cameraState{};
        if (!ComputeLodViewState(
                view,projection,height,cameraState))
            return Fail(
                "Black-Horizon atmosphere requires a valid renderer camera");
        const float cameraAltitude=
            cameraState.cameraPosition.y-
            activeSceneAtmosphere_.worldGroundY;
        const float thickness=
            activeSceneAtmosphere_.settings.atmosphereRadiusMeters-
            activeSceneAtmosphere_.settings.planetRadiusMeters;
        if (!std::isfinite(cameraAltitude) ||
            cameraAltitude<0.0f || cameraAltitude>=thickness)
            return Fail(
                "Black-Horizon atmosphere camera altitude must be inside the atmosphere");
        atmosphereGpu_.activeCameraAltitudeMeters=cameraAltitude;

        const std::size_t slot=atmosphereGpu_.ringCursor;
        const std::uint64_t priorFence=atmosphereGpu_.fences[slot];
        if (priorFence!=0u && device->CompletedValue()<priorFence) {
            if (!device->SupportsCompletionWait() ||
                !device->WaitForValue(priorFence))
                return Fail(
                    "Black-Horizon atmosphere ring wait failed: "+
                    device->LastError());
        }

        horizon::GpuAtmosphereV1 packed{};
        if (!horizon::PackAtmosphereViewV1(
                activeSceneAtmosphere_.settings,
                cameraAltitude,packed))
            return Fail(
                "Black-Horizon atmosphere/view GPU packing failed");

        auto& uniform=atmosphereGpu_.atmosphereUniforms[slot];
        const bool uniformChanged=
            atmosphereGpu_.atmosphereUniformRevisions[slot]!=
                renderedAtmosphereRevision ||
            atmosphereGpu_.atmosphereUniformAltitudes[slot]!=
                cameraAltitude;
        if (!uniform) {
            std::array<std::uint8_t,256> initial{};
            std::memcpy(initial.data(),&packed,sizeof(packed));
            rhi::BufferDesc desc{};
            desc.sizeBytes=initial.size();
            desc.usage=
                static_cast<std::uint16_t>(rhi::BufferUsage::Uniform);
            desc.residency=rhi::MemoryResidency::HostVisible;
            desc.initialData=initial.data();
            desc.persistentMap=true;
            desc.debugName=L"Black-Horizon Atmosphere Ring";
            uniform=device->CreateBuffer(desc);
            if (!uniform)
                return Fail(
                    "Black-Horizon atmosphere UBO allocation: "+
                    device->LastError());
        } else if (uniformChanged) {
            if (!device->UpdateBuffer(
                    uniform,0,&packed,sizeof(packed)))
                return Fail(
                    "Black-Horizon atmosphere UBO update: "+
                    device->LastError());
            bufferUpdateBytes_+=sizeof(packed);
        }
        atmosphereGpu_.atmosphereUniformRevisions[slot]=
            renderedAtmosphereRevision;
        atmosphereGpu_.atmosphereUniformAltitudes[slot]=
            cameraAltitude;

        std::array<MeshVertex,3> fullscreen{};
        if (!BuildAtmosphereFullscreenVertices(fullscreen))
            return Fail(
                "Black-Horizon atmosphere could not derive camera view rays");
        auto& vertices=atmosphereGpu_.fullscreenVertices[slot];
        if (!vertices) {
            rhi::BufferDesc desc{};
            desc.sizeBytes=sizeof(fullscreen);
            desc.usage=
                static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
            desc.residency=rhi::MemoryResidency::HostVisible;
            desc.initialData=fullscreen.data();
            desc.persistentMap=true;
            desc.debugName=L"Black-Horizon Atmosphere Fullscreen Ring";
            vertices=device->CreateBuffer(desc);
            if (!vertices)
                return Fail(
                    "Black-Horizon atmosphere fullscreen buffer allocation: "+
                    device->LastError());
        } else {
            if (!device->UpdateBuffer(
                    vertices,0,fullscreen.data(),sizeof(fullscreen)))
                return Fail(
                    "Black-Horizon atmosphere fullscreen buffer update: "+
                    device->LastError());
            bufferUpdateBytes_+=sizeof(fullscreen);
        }

        atmosphereGpu_.activeAtmosphereUniform=uniform;
        atmosphereGpu_.activeFullscreenVertices=vertices;
        atmosphereGpu_.transmittanceDirty=
            atmosphereGpu_.transmittanceAtmosphereRevision!=
                renderedAtmosphereRevision;
        atmosphereGpu_.multipleScatteringDirty=
            atmosphereGpu_.transmittanceDirty ||
            atmosphereGpu_.multipleAtmosphereRevision!=
                renderedAtmosphereRevision;
        atmosphereGpu_.skyViewDirty=
            atmosphereGpu_.multipleScatteringDirty ||
            atmosphereGpu_.skyAtmosphereRevision!=
                renderedAtmosphereRevision ||
            atmosphereGpu_.skyLightingRevision!=
                renderedLightingRevision ||
            atmosphereGpu_.skyCameraAltitudeMeters!=cameraAltitude;
        atmosphereGpu_.frameEnabled=true;
        return true;
    }

    bool ResolveMaterialGpu(
        const std::shared_ptr<const horizon::MaterialAssetV1>& owner,
        rhi::TextureHandle& baseColor,
        rhi::TextureHandle& metallicRoughness,
        rhi::TextureHandle& normalMap,
        rhi::TextureHandle& emissive,
        rhi::BufferHandle& parameters) {
        baseColor = {};
        metallicRoughness = {};
        normalMap = {};
        emissive = {};
        parameters = {};
        if (!owner || !texturedPipelines[0] || !blackHorizonFallbackEnvironment)
            return true;
        if (!horizon::ValidateMaterialAssetV1(*owner))
            return Fail("Black-Horizon material cache received invalid material asset");
        if (!owner->baseColor.width)
            return true;

        PruneMaterialGpuCache();
        for (const auto& cached : materialGpuCache_) {
            auto cachedOwner = cached.owner.lock();
            const bool sameOwner = cachedOwner &&
                !cachedOwner.owner_before(owner) && !owner.owner_before(cachedOwner);
            if (sameOwner) {
                baseColor = cached.baseColor;
                metallicRoughness = cached.metallicRoughness;
                normalMap = cached.normalMap;
                emissive = cached.emissive;
                parameters = cached.parameters;
                return true;
            }
        }

        rhi::TextureHandle texture{};
        if (!UploadMaterialImageGpu(owner->baseColor,texture))
            return false;

        horizon::MaterialImageRgba8V1 fallbackMetallicRoughness{};
        fallbackMetallicRoughness.width=1;
        fallbackMetallicRoughness.height=1;
        fallbackMetallicRoughness.encoding=horizon::ColorEncodingV1::Linear;
        fallbackMetallicRoughness.rgba={255,255,255,255};
        const auto& metallicRoughnessImage = owner->metallicRoughness.width
            ? owner->metallicRoughness : fallbackMetallicRoughness;
        rhi::TextureHandle metallicRoughnessTexture{};
        if (!UploadMaterialImageGpu(metallicRoughnessImage,metallicRoughnessTexture)) {
            device->Destroy(texture);
            return false;
        }

        // H1.0D.3: normal-map mips use the vector-aware CPU policy rather
        // than the color/scalar filter, so every generated lower level is
        // decoded, area-averaged and renormalized deterministically.
        rhi::TextureHandle normalTexture{};
        if (owner->normalMap.width &&
            !UploadMaterialImageGpu(
                owner->normalMap,normalTexture,true,true)) {
            device->Destroy(metallicRoughnessTexture);
            device->Destroy(texture);
            return false;
        }

        rhi::TextureHandle emissiveTexture{};
        if (owner->emissive.width &&
            !UploadMaterialImageGpu(owner->emissive,emissiveTexture)) {
            if (normalTexture) device->Destroy(normalTexture);
            device->Destroy(metallicRoughnessTexture);
            device->Destroy(texture);
            return false;
        }

        horizon::GpuTexturedPbrV1 gpuParams{};
        if (!PackMaterialParametersForLight(
                *owner,activeDirectionalLight_,gpuParams)) {
            if (emissiveTexture) device->Destroy(emissiveTexture);
            if (normalTexture) device->Destroy(normalTexture);
            device->Destroy(metallicRoughnessTexture);
            device->Destroy(texture);
            return Fail("Black-Horizon material parameter packing failed");
        }
        rhi::BufferDesc parameterDesc{};
        parameterDesc.sizeBytes = sizeof(gpuParams);
        parameterDesc.usage = static_cast<std::uint16_t>(rhi::BufferUsage::Uniform);
        parameterDesc.residency = rhi::MemoryResidency::HostVisible;
        parameterDesc.initialData = &gpuParams;
        // H1.0G: material parameters are immutable after creation.
        // Live Scene lighting is supplied by the separate frame-ring UBO @9.
        parameterDesc.persistentMap = false;
        rhi::BufferHandle parameterBuffer = device->CreateBuffer(parameterDesc);
        if (!parameterBuffer) {
            const std::string error = device->LastError();
            if (emissiveTexture) device->Destroy(emissiveTexture);
            if (normalTexture) device->Destroy(normalTexture);
            device->Destroy(metallicRoughnessTexture);
            device->Destroy(texture);
            return Fail("Black-Horizon material parameter buffer: " + error);
        }

        materialGpuCache_.push_back(
            {owner, texture, metallicRoughnessTexture, normalTexture,
             emissiveTexture, parameterBuffer});
        baseColor = texture;
        metallicRoughness = metallicRoughnessTexture;
        normalMap = normalTexture;
        emissive = emissiveTexture;
        parameters = parameterBuffer;
        return true;
    }

    // --- GPU LOD atlas (per entity traversal state + shared immutable asset) --
    // Immutable geometry/child references remain in local space and may be
    // shared by entities with the same MeshData owner. World-space node and
    // cluster bounds remain per entity and are refreshed compactly when its
    // transform changes; immutable geometry is not rebuilt for transforms.
    void DestroyBatchLodAtlas(BatchLodAtlas& atlas) {
        const auto subtractResident = [](std::uint64_t& total,std::uint64_t bytes) {
            total = total >= bytes ? total - bytes : 0u;
        };
        subtractResident(blackMeshLodMutableGpuResidentBytes_, atlas.mutableGpuBytes);
        subtractResident(blackMeshLodReadbackResidentBytes_, atlas.readbackBytes);
        subtractResident(blackMeshLodMutableCpuResidentBytes_, atlas.mutableCpuBytes);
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
                if (atlas.sharedGeometry->rasterGeometryRetired) {
                    if (atlas.sharedGeometry->rasterGeometryBytes <=
                        blackMeshLodRetiredRasterBytes_)
                        blackMeshLodRetiredRasterBytes_ -=
                            atlas.sharedGeometry->rasterGeometryBytes;
                    else
                        blackMeshLodRetiredRasterBytes_ = 0u;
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
            if (atlas.streamedArgsBuffer) device->Destroy(atlas.streamedArgsBuffer);
            for (auto& slot : atlas.visibilityFeedback)
                if (slot.buffer) device->Destroy(slot.buffer);
        }
        atlas = {};
    }

    bool EnsureVisibilityFeedbackBuffers(BatchLodAtlas& atlas) {
        if (!blackMeshVisibilityFeedbackEnabled) return true;
        if (atlas.visibilityFeedback[0].buffer &&
            atlas.visibilityFeedback[1].buffer)
            return true;

        const std::uint64_t bytes =
            (static_cast<std::uint64_t>(atlas.clusterCount) + 1u) *
            sizeof(std::uint32_t);
        std::uint64_t createdBytes = 0;
        for (auto& slot : atlas.visibilityFeedback) {
            if (slot.buffer) continue;
            rhi::BufferDesc desc;
            desc.sizeBytes = bytes;
            desc.usage = static_cast<std::uint16_t>(
                rhi::BufferUsage::CopyDestination);
            desc.residency = rhi::MemoryResidency::Readback;
            slot.buffer = device->CreateBuffer(desc);
            if (!slot.buffer) {
                for (auto& cleanup : atlas.visibilityFeedback) {
                    if (cleanup.buffer) {
                        device->Destroy(cleanup.buffer);
                        cleanup = {};
                    }
                }
                return Fail(device->LastError());
            }
            createdBytes += bytes;
        }
        atlas.readbackBytes += createdBytes;
        blackMeshLodReadbackResidentBytes_ += createdBytes;
        return true;
    }

    bool HarvestVisibilityFeedback(BatchLodAtlas& atlas) {
        if (!blackMeshVisibilityFeedbackEnabled) return true;
        const auto completed = device->CompletedValue();
        for (auto& slot : atlas.visibilityFeedback) {
            if (!slot.pending || slot.submissionSerial == 0u ||
                completed < slot.submissionSerial)
                continue;
            std::vector<std::uint32_t> payload(
                static_cast<std::size_t>(atlas.clusterCount) + 1u, 0u);
            const std::uint64_t bytes =
                static_cast<std::uint64_t>(payload.size()) *
                sizeof(std::uint32_t);
            if (!device->ReadBuffer(slot.buffer, 0u, payload.data(), bytes))
                return Fail(device->LastError());
            const std::uint32_t count = payload[0];
            if (count > atlas.clusterCount)
                return Fail("Black-Mesh visibility feedback exceeded cluster capacity");
            std::vector<std::uint32_t> selected(
                payload.begin() + 1,
                payload.begin() + 1 + static_cast<std::ptrdiff_t>(count));
            std::sort(selected.begin(), selected.end());
            for (std::size_t i = 0; i < selected.size(); ++i) {
                if (selected[i] >= atlas.clusterCount)
                    return Fail("Black-Mesh visibility feedback contains an invalid cluster id");
                if (i != 0u && selected[i] == selected[i - 1u])
                    return Fail("Black-Mesh visibility feedback contains a duplicate cluster id");
            }
            if (slot.submissionSerial >= atlas.latestVisibilitySerial) {
                atlas.latestVisibilityClusters = std::move(selected);
                atlas.latestVisibilitySerial = slot.submissionSerial;
                atlas.latestVisibilityEpoch = slot.selectionEpoch;
            }
            slot.pending = false;
            slot.submissionSerial = 0u;
            slot.selectionEpoch = 0u;
        }
        return true;
    }

    void SelectVisibilityFeedbackCaptureSlot(
        BatchLodAtlas& atlas, std::uint64_t selectionEpoch) {
        atlas.visibilityFeedbackCaptureSlot = UINT32_MAX;
        if (!blackMeshVisibilityFeedbackEnabled) return;
        for (std::uint32_t attempt = 0;
             attempt < atlas.visibilityFeedback.size(); ++attempt) {
            const std::uint32_t slot =
                (atlas.visibilityFeedbackCursor + attempt) %
                static_cast<std::uint32_t>(atlas.visibilityFeedback.size());
            if (atlas.visibilityFeedback[slot].pending) continue;
            atlas.visibilityFeedbackCaptureSlot = slot;
            atlas.visibilityFeedback[slot].selectionEpoch = selectionEpoch;
            atlas.visibilityFeedbackCursor =
                (slot + 1u) %
                static_cast<std::uint32_t>(atlas.visibilityFeedback.size());
            return;
        }
        ++atlas.visibilityFeedbackDroppedFrames;
    }


    void InvalidateBlackMeshHzbHistory() noexcept {
        blackMeshHzbHistoryValid_ = false;
        blackMeshHzbHistoryEpoch_ = 0u;
        blackMeshHzbHistorySerial_ = 0u;
        blackMeshHzbHistoryUsedThisFrame_ = false;
        for (auto& batch : geometryBatches) {
            if (!batch.lodAtlas) continue;
            batch.lodAtlas->hzbOccludedClusters.clear();
            batch.lodAtlas->hzbOcclusionEpoch = 0u;
        }
    }

    bool EnsureBlackMeshHzbResources() {
        if (!device || width == 0u || height == 0u ||
            (device->Api() != rhi::Api::Direct3D &&
             device->Api() != rhi::Api::Vulkan))
            return false;
        if (blackMeshHzb_ && blackMeshHzb_->Valid() &&
            blackMeshHzb_->Width() == width &&
            blackMeshHzb_->Height() == height)
            return true;

        if (blackMeshHzb_) blackMeshHzb_->Reset();
        auto next = std::make_unique<mesh::BlackMeshGpuHzb>();
        std::string error;
        if (!next->Initialize(*device, width, height, false, error)) {
            ++blackMeshHzbFailureCount_;
            blackMeshHzb_.reset();
            InvalidateBlackMeshHzbHistory();
            return false;
        }
        blackMeshHzb_ = std::move(next);
        pendingHzbQueryRefs_.clear();
        blackMeshHzbPendingQuerySerial_ = 0u;
        blackMeshHzbPendingQueryEpoch_ = 0u;
        InvalidateBlackMeshHzbHistory();
        return true;
    }

    static bool ProjectClusterToHzbRect(
        const GpuClusterCullInput& cluster,
        const math::Mat4& viewProjection,
        rhi::Api api,
        std::uint32_t viewportWidth,
        std::uint32_t viewportHeight,
        mesh::BlackMeshHzbRect& rect) noexcept {
        if (!viewportWidth || !viewportHeight)
            return false;

        float minNdcX = (std::numeric_limits<float>::max)();
        float minNdcY = (std::numeric_limits<float>::max)();
        float minDepth = (std::numeric_limits<float>::max)();
        float maxNdcX = -(std::numeric_limits<float>::max)();
        float maxNdcY = -(std::numeric_limits<float>::max)();

        for (std::uint32_t corner = 0u; corner < 8u; ++corner) {
            const float px = (corner & 1u)
                ? cluster.boundsMax[0] : cluster.boundsMin[0];
            const float py = (corner & 2u)
                ? cluster.boundsMax[1] : cluster.boundsMin[1];
            const float pz = (corner & 4u)
                ? cluster.boundsMax[2] : cluster.boundsMin[2];
            const float cx =
                px * viewProjection.at(0, 0) +
                py * viewProjection.at(1, 0) +
                pz * viewProjection.at(2, 0) +
                viewProjection.at(3, 0);
            const float cy =
                px * viewProjection.at(0, 1) +
                py * viewProjection.at(1, 1) +
                pz * viewProjection.at(2, 1) +
                viewProjection.at(3, 1);
            const float cz =
                px * viewProjection.at(0, 2) +
                py * viewProjection.at(1, 2) +
                pz * viewProjection.at(2, 2) +
                viewProjection.at(3, 2);
            const float cw =
                px * viewProjection.at(0, 3) +
                py * viewProjection.at(1, 3) +
                pz * viewProjection.at(2, 3) +
                viewProjection.at(3, 3);
            if (!std::isfinite(cx) || !std::isfinite(cy) ||
                !std::isfinite(cz) || !std::isfinite(cw) ||
                cw <= 1.0e-6f)
                return false;

            const float x = cx / cw;
            const float y = cy / cw;
            const float z = cz / cw;
            if (!std::isfinite(x) || !std::isfinite(y) ||
                !std::isfinite(z) ||
                x < -1.0f || x > 1.0f ||
                y < -1.0f || y > 1.0f ||
                z < 0.0f || z > 1.0f)
                return false;
            minNdcX = (std::min)(minNdcX, x);
            maxNdcX = (std::max)(maxNdcX, x);
            minNdcY = (std::min)(minNdcY, y);
            maxNdcY = (std::max)(maxNdcY, y);
            minDepth = (std::min)(minDepth, z);
        }

        const double x0 =
            (static_cast<double>(minNdcX) * 0.5 + 0.5) *
            viewportWidth;
        const double x1 =
            (static_cast<double>(maxNdcX) * 0.5 + 0.5) *
            viewportWidth;
        double y0 = 0.0;
        double y1 = 0.0;
        if (api == rhi::Api::Vulkan) {
            y0 = (static_cast<double>(minNdcY) * 0.5 + 0.5) *
                 viewportHeight;
            y1 = (static_cast<double>(maxNdcY) * 0.5 + 0.5) *
                 viewportHeight;
        } else {
            y0 = (1.0 - static_cast<double>(maxNdcY)) * 0.5 *
                 viewportHeight;
            y1 = (1.0 - static_cast<double>(minNdcY)) * 0.5 *
                 viewportHeight;
        }

        const auto minX = static_cast<std::int64_t>(std::floor(x0));
        const auto minY = static_cast<std::int64_t>(std::floor(y0));
        const auto maxX = static_cast<std::int64_t>(std::ceil(x1));
        const auto maxY = static_cast<std::int64_t>(std::ceil(y1));
        if (minX < 0 || minY < 0 ||
            maxX > static_cast<std::int64_t>(viewportWidth) ||
            maxY > static_cast<std::int64_t>(viewportHeight) ||
            minX >= maxX || minY >= maxY)
            return false;

        rect.minX = static_cast<std::uint32_t>(minX);
        rect.minY = static_cast<std::uint32_t>(minY);
        rect.maxX = static_cast<std::uint32_t>(maxX);
        rect.maxY = static_cast<std::uint32_t>(maxY);
        rect.nearestDepth = minDepth;
        rect.depthBias = 1.0e-5f;
        return true;
    }

    void HarvestBlackMeshHzbQueries(
        std::uint64_t selectionEpoch) {
        if (!blackMeshHzb_ ||
            blackMeshHzbPendingQuerySerial_ == 0u ||
            device->CompletedValue() <
                blackMeshHzbPendingQuerySerial_)
            return;

        std::vector<mesh::BlackMeshGpuHzbQueryResult> results;
        std::string error;
        const auto count =
            static_cast<std::uint32_t>(
                pendingHzbQueryRefs_.size());
        const bool read =
            count != 0u &&
            blackMeshHzb_->ReadbackOcclusionResults(
                count, results, error);
        if (!read || results.size() != pendingHzbQueryRefs_.size()) {
            ++blackMeshHzbFailureCount_;
        } else if (blackMeshHzbPendingQueryEpoch_ == selectionEpoch) {
            // HZB refs carry stable EntityHandle identity because the atlas may
            // be replaced while GPU feedback is in flight. Resolve that stable
            // identity once per entity instead of linearly scanning all
            // geometry batches for every one of hundreds of thousands of
            // cluster queries.
            const auto entityKey = [](EntityHandle entity) noexcept {
                return (static_cast<std::uint64_t>(entity.generation) << 32u) |
                    static_cast<std::uint64_t>(entity.index);
            };
            std::unordered_map<std::uint64_t, BatchLodAtlas*> atlasByEntity;
            atlasByEntity.reserve(geometryBatches.size());
            for (auto& batch : geometryBatches) {
                if (batch.atlasDriven && batch.lodAtlas &&
                    batch.lodAtlas->ready) {
                    atlasByEntity.emplace(
                        entityKey(batch.entity), batch.lodAtlas.get());
                }
            }
            const auto findAtlas = [&](EntityHandle entity) -> BatchLodAtlas* {
                const auto it = atlasByEntity.find(entityKey(entity));
                return it != atlasByEntity.end() ? it->second : nullptr;
            };

            // Query refs are emitted atlas-by-atlas, so contiguous runs share
            // the same entity. Clear each atlas once per feedback batch with
            // only one hash lookup per entity run.
            std::vector<BatchLodAtlas*> touched;
            touched.reserve(atlasByEntity.size());
            EntityHandle previousEntity{};
            bool havePreviousEntity = false;
            for (const auto& ref : pendingHzbQueryRefs_) {
                if (havePreviousEntity && ref.entity == previousEntity)
                    continue;
                previousEntity = ref.entity;
                havePreviousEntity = true;
                BatchLodAtlas* atlas = findAtlas(ref.entity);
                if (!atlas) continue;
                atlas->hzbOccludedClusters.clear();
                atlas->hzbOcclusionEpoch = selectionEpoch;
                touched.push_back(atlas);
            }

            BatchLodAtlas* currentAtlas = nullptr;
            EntityHandle currentEntity{};
            bool haveCurrentEntity = false;
            for (std::size_t i = 0; i < results.size(); ++i) {
                const auto& ref = pendingHzbQueryRefs_[i];
                if (!haveCurrentEntity || ref.entity != currentEntity) {
                    currentEntity = ref.entity;
                    haveCurrentEntity = true;
                    currentAtlas = findAtlas(ref.entity);
                }
                if (!currentAtlas ||
                    results[i].visibility !=
                        mesh::BlackMeshHzbVisibility::occluded)
                    continue;
                currentAtlas->hzbOccludedClusters.push_back(ref.clusterId);
            }
            blackMeshHzbOccludedThisFrame_ = 0u;
            for (BatchLodAtlas* atlas : touched) {
                auto& ids = atlas->hzbOccludedClusters;
                std::sort(ids.begin(), ids.end());
                ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
                blackMeshHzbOccludedThisFrame_ +=
                    static_cast<std::uint32_t>(ids.size());
            }
        }

        pendingHzbQueryRefs_.clear();
        blackMeshHzbPendingQuerySerial_ = 0u;
        blackMeshHzbPendingQueryEpoch_ = 0u;
    }

    void PrepareBlackMeshHzbQueries(
        const std::vector<BatchLodAtlas*>& activeAtlases,
        std::uint64_t selectionEpoch,
        const math::Mat4& viewProjection,
        std::vector<mesh::BlackMeshHzbRect>& queries,
        std::vector<PendingHzbQueryRef>& refs) {
        queries.clear();
        refs.clear();
        blackMeshHzbQueriesThisFrame_ = 0u;
        blackMeshHzbFailOpenThisFrame_ = 0u;
        blackMeshHzbHistoryUsedThisFrame_ = false;

        if (!blackMeshHzb_ || !blackMeshHzb_->Valid() ||
            !blackMeshHzbHistoryValid_ ||
            blackMeshHzbHistoryEpoch_ != selectionEpoch)
            return;
        if (blackMeshHzbPendingQuerySerial_ != 0u) {
            ++blackMeshHzbDroppedQueryFrames_;
            return;
        }

        try {
            for (BatchLodAtlas* atlas : activeAtlases) {
                if (!atlas || atlas->latestVisibilityEpoch != selectionEpoch)
                    continue;
                for (const auto clusterId :
                     atlas->latestVisibilityClusters) {
                    if (clusterId >= atlas->clusterInputs.size()) {
                        ++blackMeshHzbFailOpenThisFrame_;
                        continue;
                    }
                    mesh::BlackMeshHzbRect rect;
                    if (!ProjectClusterToHzbRect(
                            atlas->clusterInputs[clusterId],
                            viewProjection, device->Api(),
                            width, height, rect)) {
                        ++blackMeshHzbFailOpenThisFrame_;
                        continue;
                    }
                    queries.push_back(rect);
                    // Store stable entity identity, not a raw/owning atlas
                    // pointer. The atlas already carries its owning handle, so
                    // this is O(1) instead of scanning geometryBatches for
                    // every visible cluster. If reconciliation later replaces
                    // the atlas, harvest resolves the handle against the
                    // current atlas and safely discards stale entities.
                    if (atlas->ownerEntity) {
                        refs.push_back({atlas->ownerEntity, clusterId});
                    } else {
                        queries.pop_back();
                        ++blackMeshHzbFailOpenThisFrame_;
                    }
                }
            }
        } catch (const std::bad_alloc&) {
            queries.clear();
            refs.clear();
            ++blackMeshHzbFailureCount_;
            blackMeshHzbHistoryUsedThisFrame_ = false;
            return;
        }
        blackMeshHzbQueriesThisFrame_ =
            static_cast<std::uint32_t>(queries.size());
        blackMeshHzbHistoryUsedThisFrame_ = !queries.empty();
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
            batch.lodAtlas->ownerEntity = batch.entity;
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
        atlas->ownerEntity = batch.entity;
        // Prefer a validated preprocessed hierarchy registered for this exact
        // MeshData owner. Otherwise preserve the existing recursive/QEM build
        // fallback. The local build is scratch only; the atlas keeps compact
        // mirrors plus uploaded GPU buffers.
        mesh::GpuLodHierarchy builtHierarchy;
        const mesh::GpuLodHierarchy* hierarchy =
            batch.preprocessedHierarchy.get();
        const bool usedPreprocessedHierarchy = hierarchy != nullptr;
        if (!hierarchy) {
            if (!batch.lodRuntime)
                return Fail("Black-Mesh GPU atlas has neither preprocessed hierarchy nor CPU runtime");
            const auto built = mesh::BuildGpuLodHierarchy(
                batch.lodRuntime->Hierarchy(), batch.lodRuntime->Links(),
                builtHierarchy);
            if (!built) {
                return Fail(std::string("Black-Mesh GPU atlas build failed: ") +
                            mesh::GpuLodHierarchyErrorMessage(built.error));
            }
            hierarchy = &builtHierarchy;
        }
        const mesh::GpuLodHierarchy& h = *hierarchy;
        const math::Mat4& world = batch.world;
        const double worldScale = WorldScaleBound(world);
        if (!std::isfinite(worldScale) || worldScale <= 0.0)
            return Fail("Black-Mesh GPU atlas world transform is degenerate");
        atlas->world = world;
        atlas->baseClusterCount = h.baseClusterCount;
        atlas->refineThresholdPixels = batch.lodRuntime
            ? static_cast<float>(
                  batch.lodRuntime->Options().frontier.refineThresholdPixels)
            : 2.0f;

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
        if (h.clusterSourceTriangleOffsets.size() !=
                static_cast<std::size_t>(atlas->clusterCount) + 1u ||
            h.clusterSourceTriangleOffsets.empty() ||
            h.clusterSourceTriangleOffsets.back() !=
                h.clusterSourceTriangleIds.size())
            return failAtlas(
                "Black-Mesh GPU hierarchy ancestry CSR is inconsistent");
        try {
            atlas->clusterSourceTriangleOffsets =
                h.clusterSourceTriangleOffsets;
            atlas->clusterSourceTriangleIds =
                h.clusterSourceTriangleIds;
            for (std::uint32_t i = 0; i < atlas->clusterCount; ++i) {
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
                if (clusterOwner[i] == UINT32_MAX)
                    return failAtlas(
                        "Black-Mesh GPU atlas cluster has no owning node");
                if (!TransformClusterInput(
                        localInput, world, atlas->clusterInputs[i]))
                    return failAtlas(
                        "Black-Mesh GPU atlas cluster bounds are not finite");
                atlas->clusterTriangleCounts[i] = cluster.triangleCount;
            }
        } catch (const std::bad_alloc&) {
            return failAtlas(
                "Black-Mesh GPU atlas ancestry allocation failed");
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
                candidate->sourceTriangleCount == h.sourceTriangleCount &&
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
            atlas->sharedGeometry->sourceTriangleCount = h.sourceTriangleCount;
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

            atlas->sharedGeometry->rasterGeometryBytes =
                vertexDesc.sizeBytes + indexDesc.sizeBytes;
            atlas->sharedGeometry->immutableBytes =
                atlas->sharedGeometry->rasterGeometryBytes +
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
        std::uint64_t mutableGpuBytes = 0;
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
            const auto frontierBytes =
                static_cast<std::uint64_t>(initial.size()) * sizeof(std::uint32_t);
            if (!createStorage(frontier, frontierBytes,
                               initial.data(), frontierUsage))
                return failAtlas(device->LastError());
            atlas->frontierBuffers.push_back(frontier);
            mutableGpuBytes += frontierBytes;
        }
        const std::uint16_t selectedUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        std::vector<std::uint32_t> zeroSelected(atlas->clusterCount + 1u, 0u);
        const std::uint64_t clusterBufferBytes =
            static_cast<std::uint64_t>((std::max)(1u, atlas->clusterCount)) *
            sizeof(GpuClusterCullInput);
        const std::uint64_t nodeBufferBytes =
            static_cast<std::uint64_t>((std::max)(1u, atlas->nodeCount)) *
            sizeof(GpuLodNodeInput);
        const std::uint64_t selectedBufferBytes =
            static_cast<std::uint64_t>(zeroSelected.size()) * sizeof(std::uint32_t);
        if (!createStorage(atlas->clusterBuffer, clusterBufferBytes,
                           atlas->clusterInputs.empty() ? nullptr : atlas->clusterInputs.data(), storageUpload) ||
            !createStorage(atlas->nodeBuffer, nodeBufferBytes,
                           atlas->nodeInputs.empty() ? nullptr : atlas->nodeInputs.data(),
                           storageUpload) ||
            !createStorage(atlas->selectedClustersBuffer,
                           selectedBufferBytes, zeroSelected.data(),
                           selectedUsage))
            return failAtlas(device->LastError());
        mutableGpuBytes += clusterBufferBytes + nodeBufferBytes + selectedBufferBytes;
        const std::uint16_t argsUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
        const std::uint32_t initialDrawCount = 0u;
        const std::uint16_t drawCountUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
        const std::uint64_t argsBufferBytes =
            static_cast<std::uint64_t>((std::max)(1u, atlas->clusterCount)) *
            sizeof(rhi::DrawIndexedIndirectArgs);
        const std::uint64_t drawCountBufferBytes = sizeof(initialDrawCount);
        if (!createStorage(atlas->argsBuffer, argsBufferBytes,
                           nullptr, argsUsage) ||
            !createStorage(atlas->drawCountBuffer, drawCountBufferBytes,
                           &initialDrawCount, drawCountUsage))
            return failAtlas(device->LastError());
        mutableGpuBytes += argsBufferBytes + drawCountBufferBytes;
        if (dispatchArgsComputePipeline) {
            rhi::DispatchIndirectArgs initialDispatchArgs{1u, 1u, 1u};
            const std::uint16_t dispatchArgsUsage = static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
                static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs);
            const std::uint64_t dispatchArgsBytes = sizeof(initialDispatchArgs);
            if (!createStorage(atlas->dispatchArgsBuffer, dispatchArgsBytes,
                               &initialDispatchArgs, dispatchArgsUsage))
                return failAtlas(device->LastError());
            mutableGpuBytes += dispatchArgsBytes;
        }
        {
            // Per-frame selection parameters: camera position, thresholds,
            // projection scale. Updated every frame via UpdateBuffer.
            std::array<float, kLodParamFloatCount> initialParams{};
            const std::uint64_t paramsBytes =
                static_cast<std::uint64_t>(initialParams.size()) * sizeof(float);
            if (!createStorage(atlas->paramsBuffer, paramsBytes,
                               initialParams.data(), storageUpload))
                return failAtlas(device->LastError());
            std::array<float, 28> initialFrustum{};
            const std::uint64_t frustumBytes =
                static_cast<std::uint64_t>(initialFrustum.size()) * sizeof(float);
            if (!createStorage(atlas->frustumBuffer, frustumBytes,
                               initialFrustum.data(), storageUpload))
                return failAtlas(device->LastError());
            mutableGpuBytes += paramsBytes + frustumBytes;
        }
        atlas->readbackBytes = 0;
        if (ValidateGpuLodEveryCameraChange()) {
            rhi::BufferDesc readbackDesc;
            readbackDesc.sizeBytes =
                static_cast<std::uint64_t>(zeroSelected.size()) * sizeof(std::uint32_t);
            readbackDesc.usage =
                static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
            readbackDesc.residency = rhi::MemoryResidency::Readback;
            atlas->readbackBuffer = device->CreateBuffer(readbackDesc);
            if (!atlas->readbackBuffer) return failAtlas(device->LastError());
            atlas->readbackBytes = readbackDesc.sizeBytes;
        }

        atlas->mutableGpuBytes = mutableGpuBytes;
        atlas->mutableCpuBytes =
            static_cast<std::uint64_t>(atlas->nodeInputs.size()) *
                sizeof(GpuLodNodeInput) +
            static_cast<std::uint64_t>(atlas->clusterInputs.size()) *
                sizeof(GpuClusterCullInput);
        blackMeshLodMutableGpuResidentBytes_ += atlas->mutableGpuBytes;
        blackMeshLodReadbackResidentBytes_ += atlas->readbackBytes;
        blackMeshLodMutableCpuResidentBytes_ += atlas->mutableCpuBytes;
        atlas->ready = true;
        batch.lodAtlas = std::move(atlas);
        ++blackMeshLodAtlasBuilds_;
        if (usedPreprocessedHierarchy)
            ++blackMeshLodPreprocessedHierarchyUses_;
        return true;
    }

    bool SetBlackMeshPreprocessedHierarchy(
        const std::shared_ptr<const MeshData>& meshOwner,
        std::shared_ptr<const mesh::GpuLodHierarchy> hierarchy) {
        if (!meshOwner || !Scene::ValidateMeshData(*meshOwner))
            return Fail("Black-Mesh preprocessed registration requires a valid mesh owner");
        if (hierarchy) {
            const auto sourceTriangles =
                static_cast<std::uint64_t>(meshOwner->indices.size() / 3u);
            if (!mesh::ValidateGpuLodHierarchy(*hierarchy) ||
                hierarchy->sourceTriangleCount != sourceTriangles) {
                return Fail(
                    "Black-Mesh preprocessed hierarchy is invalid or does not match the mesh triangle count");
            }
        }
        // Page mappings are hierarchy-specific. Invalidate the old stream only
        // after the replacement hierarchy has passed validation, and restore
        // any retired atlas raster fallback before changing topology.
        if (!ClearBlackMeshStreamingSource(meshOwner))
            return false;
        if (hierarchy)
            preprocessedHierarchies_[meshOwner] = hierarchy;
        else
            preprocessedHierarchies_.erase(meshOwner);

        for (auto& batch : geometryBatches) {
            const bool sameOwner = batch.sourceMesh &&
                !batch.sourceMesh.owner_before(meshOwner) &&
                !meshOwner.owner_before(batch.sourceMesh);
            if (!sameOwner) continue;
            if (batch.lodAtlas) {
                DestroyBatchLodAtlas(*batch.lodAtlas);
                batch.lodAtlas.reset();
            }
            batch.lodRuntime.reset();
            batch.preprocessedHierarchy = hierarchy;
            batch.atlasDriven = false;
            batch.activeMesh = batch.mesh;
            batch.activeCpuMesh = batch.sourceMesh;
        }
        ++renderGeometryRevision_;
        instanceBufferDirty_ = true;
        instanceFullUploadNeeded_ = true;
        return true;
    }


    void DestroyStreamingPageRequestResources(
        StreamingBinding& binding) noexcept {
        if (!device) return;
        if (binding.clusterToPageBuffer)
            device->Destroy(binding.clusterToPageBuffer);
        if (binding.pageFlagsBuffer)
            device->Destroy(binding.pageFlagsBuffer);
        if (binding.pageRequestsBuffer)
            device->Destroy(binding.pageRequestsBuffer);
        const std::uint64_t readbackBytes =
            binding.pageCount == 0u ? 0u :
            (static_cast<std::uint64_t>(binding.pageCount) + 1u) *
                sizeof(std::uint32_t);
        for (auto& slot : binding.pageRequestFeedback) {
            if (slot.buffer) {
                device->Destroy(slot.buffer);
                if (readbackBytes <= blackMeshLodReadbackResidentBytes_)
                    blackMeshLodReadbackResidentBytes_ -= readbackBytes;
                else
                    blackMeshLodReadbackResidentBytes_ = 0u;
            }
            slot = {};
        }
        binding.clusterToPageBuffer = {};
        binding.pageFlagsBuffer = {};
        binding.pageRequestsBuffer = {};
        binding.zeroPageFlags.clear();
        binding.residentPageFlags.clear();
        binding.latestGpuPageRequests.clear();
        binding.pageRequestGpuBytes = 0u;
        binding.pageRequestCaptureSlot = UINT32_MAX;
        binding.pageRequestDispatchedThisFrame = false;
    }

    bool InitializeStreamingPageRequestResources(
        StreamingBinding& binding,
        const mesh::BlackMeshPageLayout& layout) {
        if (!device || !pageRequestComputePipeline)
            return Fail(
                "Black-Mesh GPU page-request pipeline is unavailable");
        if (layout.pages.empty() || layout.clusterToPage.empty() ||
            layout.pages.size() >
                static_cast<std::size_t>(
                    (std::numeric_limits<std::uint32_t>::max)()) ||
            layout.clusterToPage.size() >
                static_cast<std::size_t>(
                    (std::numeric_limits<std::uint32_t>::max)()))
            return Fail(
                "Black-Mesh GPU page-request topology exceeds uint32 limits");

        binding.clusterCount =
            static_cast<std::uint32_t>(layout.clusterToPage.size());
        binding.pageCount =
            static_cast<std::uint32_t>(layout.pages.size());

        std::vector<std::uint32_t> table;
        std::vector<std::uint32_t> zeroRequests;
        try {
            table.reserve(
                static_cast<std::size_t>(binding.clusterCount) + 2u +
                binding.pageCount);
            table.push_back(binding.clusterCount);
            table.push_back(binding.pageCount);
            table.insert(
                table.end(),
                layout.clusterToPage.begin(),
                layout.clusterToPage.end());
            binding.zeroPageFlags.assign(binding.pageCount, 0u);
            binding.residentPageFlags.assign(binding.pageCount, 0u);
            table.resize(
                static_cast<std::size_t>(binding.clusterCount) + 2u +
                binding.pageCount, 0u);
            zeroRequests.assign(
                static_cast<std::size_t>(binding.pageCount) + 1u, 0u);
        } catch (const std::bad_alloc&) {
            return Fail(
                "Black-Mesh GPU page-request resource allocation failed");
        }

        const std::uint64_t tableBytes =
            static_cast<std::uint64_t>(table.size()) *
            sizeof(std::uint32_t);
        const std::uint64_t flagBytes =
            static_cast<std::uint64_t>(binding.zeroPageFlags.size()) *
            sizeof(std::uint32_t);
        const std::uint64_t requestBytes =
            static_cast<std::uint64_t>(zeroRequests.size()) *
            sizeof(std::uint32_t);

        const std::uint16_t storageCopyDestination =
            static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(
                rhi::BufferUsage::CopyDestination);
        rhi::BufferDesc tableDesc;
        tableDesc.sizeBytes = tableBytes;
        tableDesc.usage = storageCopyDestination;
        tableDesc.residency = rhi::MemoryResidency::DeviceLocal;
        tableDesc.initialData = table.data();
        tableDesc.debugName = L"BlackMeshClusterToPage";
        binding.clusterToPageBuffer = device->CreateBuffer(tableDesc);
        if (!binding.clusterToPageBuffer)
            return Fail(device->LastError());

        rhi::BufferDesc flagsDesc;
        flagsDesc.sizeBytes = flagBytes;
        flagsDesc.usage = storageCopyDestination;
        flagsDesc.residency = rhi::MemoryResidency::DeviceLocal;
        flagsDesc.initialData = binding.zeroPageFlags.data();
        flagsDesc.debugName = L"BlackMeshPageRequestFlags";
        binding.pageFlagsBuffer = device->CreateBuffer(flagsDesc);
        if (!binding.pageFlagsBuffer) {
            DestroyStreamingPageRequestResources(binding);
            return Fail(device->LastError());
        }

        rhi::BufferDesc requestsDesc;
        requestsDesc.sizeBytes = requestBytes;
        requestsDesc.usage =
            static_cast<std::uint16_t>(rhi::BufferUsage::Storage) |
            static_cast<std::uint16_t>(
                rhi::BufferUsage::CopySource) |
            static_cast<std::uint16_t>(
                rhi::BufferUsage::CopyDestination);
        requestsDesc.residency = rhi::MemoryResidency::DeviceLocal;
        requestsDesc.initialData = zeroRequests.data();
        requestsDesc.debugName = L"BlackMeshPageRequests";
        binding.pageRequestsBuffer =
            device->CreateBuffer(requestsDesc);
        if (!binding.pageRequestsBuffer) {
            DestroyStreamingPageRequestResources(binding);
            return Fail(device->LastError());
        }

        for (auto& slot : binding.pageRequestFeedback) {
            rhi::BufferDesc readbackDesc;
            readbackDesc.sizeBytes = requestBytes;
            readbackDesc.usage =
                static_cast<std::uint16_t>(
                    rhi::BufferUsage::CopyDestination);
            readbackDesc.residency =
                rhi::MemoryResidency::Readback;
            readbackDesc.debugName =
                L"BlackMeshPageRequestReadback";
            slot.buffer = device->CreateBuffer(readbackDesc);
            if (!slot.buffer) {
                DestroyStreamingPageRequestResources(binding);
                return Fail(device->LastError());
            }
            blackMeshLodReadbackResidentBytes_ += requestBytes;
        }

        binding.pageRequestGpuBytes =
            tableBytes + flagBytes + requestBytes;
        return true;
    }

    void HarvestGpuPageRequestFeedback(
        StreamingBinding& binding) {
        if (!device || binding.pageCount == 0u) return;
        const auto completed = device->CompletedValue();
        for (auto& slot : binding.pageRequestFeedback) {
            if (!slot.pending || slot.submissionSerial == 0u ||
                completed < slot.submissionSerial)
                continue;

            std::vector<std::uint32_t> payload;
            try {
                payload.assign(
                    static_cast<std::size_t>(binding.pageCount) + 1u,
                    0u);
            } catch (const std::bad_alloc&) {
                ++binding.rendererFailureCount;
                return;
            }
            const std::uint64_t bytes =
                static_cast<std::uint64_t>(payload.size()) *
                sizeof(std::uint32_t);
            if (!device->ReadBuffer(
                    slot.buffer, 0u, payload.data(), bytes)) {
                ++binding.rendererFailureCount;
                slot.pending = false;
                slot.submissionSerial = 0u;
                slot.selectionEpoch = 0u;
                continue;
            }

            const std::uint32_t encodedCount = payload[0];
            constexpr std::uint32_t kOverflowBit = 0x80000000u;
            if ((encodedCount & kOverflowBit) != 0u ||
                encodedCount > binding.pageCount) {
                ++binding.rendererFailureCount;
                slot.pending = false;
                slot.submissionSerial = 0u;
                slot.selectionEpoch = 0u;
                continue;
            }

            std::vector<std::uint32_t> pages(
                payload.begin() + 1,
                payload.begin() + 1 +
                    static_cast<std::ptrdiff_t>(encodedCount));
            std::sort(pages.begin(), pages.end());
            bool valid = true;
            for (std::size_t i = 0; i < pages.size(); ++i) {
                if (pages[i] >= binding.pageCount ||
                    (i != 0u && pages[i] == pages[i - 1u])) {
                    valid = false;
                    break;
                }
            }
            if (!valid) {
                ++binding.rendererFailureCount;
            } else if (
                slot.submissionSerial >=
                binding.latestGpuPageRequestSerial) {
                binding.latestGpuPageRequests = std::move(pages);
                binding.latestGpuPageRequestSerial =
                    slot.submissionSerial;
                binding.latestGpuPageRequestEpoch =
                    slot.selectionEpoch;
            }

            slot.pending = false;
            slot.submissionSerial = 0u;
            slot.selectionEpoch = 0u;
        }
    }

    void PrepareGpuPageRequestFrame(
        std::uint64_t selectionEpoch) {
        if (EnvAnsi("BLACK_ENGINE_DISABLE_GPU_PAGE_REQUESTS") == "1") {
            for (auto& [owner, binding] : streamingBindings_) {
                (void)owner;
                binding.pageRequestCaptureSlot = UINT32_MAX;
                binding.pageRequestDispatchedThisFrame = false;
            }
            return;
        }
        const std::uint32_t zero = 0u;
        for (auto& [owner, binding] : streamingBindings_) {
            (void)owner;
            binding.pageRequestCaptureSlot = UINT32_MAX;
            binding.pageRequestDispatchedThisFrame = false;
            if (!binding.clusterToPageBuffer ||
                !binding.pageFlagsBuffer ||
                !binding.pageRequestsBuffer ||
                binding.zeroPageFlags.empty() ||
                binding.residentPageFlags.size() != binding.pageCount)
                continue;

            std::uint32_t selectedSlot = UINT32_MAX;
            for (std::uint32_t attempt = 0;
                 attempt < binding.pageRequestFeedback.size();
                 ++attempt) {
                const std::uint32_t slot =
                    (binding.pageRequestFeedbackCursor + attempt) %
                    static_cast<std::uint32_t>(
                        binding.pageRequestFeedback.size());
                if (binding.pageRequestFeedback[slot].pending)
                    continue;
                selectedSlot = slot;
                binding.pageRequestFeedbackCursor =
                    (slot + 1u) %
                    static_cast<std::uint32_t>(
                        binding.pageRequestFeedback.size());
                break;
            }
            if (selectedSlot == UINT32_MAX) {
                ++binding.pageRequestDroppedFrames;
                continue;
            }

            const std::uint64_t flagBytes =
                static_cast<std::uint64_t>(
                    binding.zeroPageFlags.size()) *
                sizeof(std::uint32_t);
            if (binding.runtime) {
                for (std::uint32_t page = 0;
                     page < binding.pageCount; ++page) {
                    binding.residentPageFlags[page] =
                        binding.runtime->IsPageReady(page) ? 1u : 0u;
                }
            } else {
                std::fill(binding.residentPageFlags.begin(),
                          binding.residentPageFlags.end(), 0u);
            }
            const std::uint64_t residencyOffset =
                (static_cast<std::uint64_t>(binding.clusterCount) + 2u) *
                sizeof(std::uint32_t);
            const std::uint64_t residencyBytes =
                static_cast<std::uint64_t>(binding.pageCount) *
                sizeof(std::uint32_t);
            if (!device->UpdateBuffer(
                    binding.clusterToPageBuffer, residencyOffset,
                    binding.residentPageFlags.data(), residencyBytes) ||
                !device->UpdateBuffer(
                    binding.pageFlagsBuffer, 0u,
                    binding.zeroPageFlags.data(), flagBytes) ||
                !device->UpdateBuffer(
                    binding.pageRequestsBuffer, 0u,
                    &zero, sizeof(zero))) {
                ++binding.rendererFailureCount;
                continue;
            }

            binding.pageRequestCaptureSlot = selectedSlot;
            binding.pageRequestFeedback[selectedSlot].
                selectionEpoch = selectionEpoch;
        }
    }

    bool SetBlackMeshStreamingSource(
        const std::shared_ptr<const MeshData>& meshOwner,
        std::wstring bsxPath,
        std::shared_ptr<const mesh::BlackMeshPageLayout> pageLayout,
        std::vector<mesh::BlackMeshPageFileRange> ranges,
        std::uint64_t cpuBudgetBytes,
        std::uint64_t gpuBudgetBytes) {
        if (!initialized || !device)
            return Fail("Black-Mesh streaming source requires an initialized renderer");
        if (!meshOwner || !Scene::ValidateMeshData(*meshOwner) ||
            !pageLayout || bsxPath.empty() || ranges.empty() ||
            cpuBudgetBytes == 0u || gpuBudgetBytes == 0u)
            return Fail("Black-Mesh streaming source configuration is invalid");

        const auto hierarchyIt = preprocessedHierarchies_.find(meshOwner);
        if (hierarchyIt == preprocessedHierarchies_.end() ||
            !hierarchyIt->second)
            return Fail("Black-Mesh streaming source requires a registered preprocessed hierarchy");
        if (pageLayout->clusterToPage.size() !=
            hierarchyIt->second->geometry.clusters.size())
            return Fail("Black-Mesh streaming page topology does not match the registered hierarchy");
        std::vector<std::uint32_t> pinnedFallbackClusters;
        const auto fallbackProof =
            mesh::BuildBlackMeshPinnedFallbackClusterSet(
                *hierarchyIt->second, *pageLayout,
                pinnedFallbackClusters);
        if (!fallbackProof || pinnedFallbackClusters.empty())
            return Fail("Black-Mesh streaming source has no exact pinned fallback frontier");

        mesh::BlackMeshRefinementPrefetchMap refinementPrefetchMap;
        const auto refinementMapResult =
            mesh::BuildBlackMeshRefinementPrefetchMap(
                *hierarchyIt->second, *pageLayout,
                refinementPrefetchMap);
        if (!refinementMapResult)
            return Fail(
                "Black-Mesh streaming source cannot build hierarchy refinement prefetch mapping");
        if (ranges.size() != pageLayout->pages.size())
            return Fail("Black-Mesh streaming range count does not match page topology");

        mesh::BlackMeshVirtualGeometryRuntime::Options options;
        options.cpuBudgetBytes = cpuBudgetBytes;
        options.gpuBudgetBytes = gpuBudgetBytes;
        options.maxUploadsPerPump = 2u;
        // Production prediction follows actual LOD hierarchy topology instead
        // of treating stable page IDs as if they were spatial coordinates.
        options.prefetchRadiusPages = 0u;

        auto nextRuntime =
            std::make_unique<mesh::BlackMeshVirtualGeometryRuntime>();
        std::string error;
        if (!nextRuntime->Initialize(
                *device, std::move(bsxPath), *pageLayout, std::move(ranges),
                options, error))
            return Fail(error.empty()
                ? "Black-Mesh streaming runtime initialization failed"
                : error);

        StreamingBinding next;
        next.sourceMesh = meshOwner;
        next.runtime = std::move(nextRuntime);
        next.pinnedFallbackClusters =
            std::move(pinnedFallbackClusters);
        next.refinementPrefetchMap =
            std::move(refinementPrefetchMap);
        if (!InitializeStreamingPageRequestResources(
                next, *pageLayout)) {
            if (next.runtime) next.runtime->Stop();
            DestroyStreamingPageRequestResources(next);
            return false;
        }
        // Replacement is transactional: keep the old stream alive until the
        // new runtime has initialized, then restore any retired atlas raster
        // fallback before releasing old page resources.
        if (!ClearBlackMeshStreamingSource(meshOwner)) {
            if (next.runtime) next.runtime->Stop();
            DestroyStreamingPageRequestResources(next);
            return false;
        }
        streamingBindings_[meshOwner] = std::move(next);
        blackMeshVisibilityFeedbackEnabled = true;
        return true;
    }

    bool ClearBlackMeshStreamingSource(
        const std::shared_ptr<const MeshData>& meshOwner) {
        if (!meshOwner) return true;
        const auto it = streamingBindings_.find(meshOwner);
        if (it == streamingBindings_.end()) return true;
        if (!RestoreSharedAtlasRasterGeometry(meshOwner))
            return false;
        for (auto& batch : geometryBatches) {
            const bool sameOwner = batch.sourceMesh &&
                !batch.sourceMesh.owner_before(meshOwner) &&
                !meshOwner.owner_before(batch.sourceMesh);
            if (sameOwner && batch.lodAtlas)
                ReleaseStreamedDrawResources(*batch.lodAtlas);
        }
        if (it->second.runtime) it->second.runtime->Stop();
        DestroyStreamingPageRequestResources(it->second);
        streamingBindings_.erase(it);
        return true;
    }

    void UpdateBlackMeshStreaming(std::uint64_t frameSerial) {
        if (streamingBindings_.empty()) return;

        for (auto& [owner, binding] : streamingBindings_) {
            (void)owner;
            HarvestGpuPageRequestFeedback(binding);
            if (binding.runtime)
                binding.runtime->Pump(frameSerial);
        }

        for (auto& [owner, binding] : streamingBindings_) {
            if (!binding.runtime) continue;

            // I/O demand consumes the GPU-compacted unique page list directly.
            // Cluster feedback remains only for exact streamed draw planning.
            const bool newGpuPageRequests =
                binding.latestGpuPageRequestSerial >
                binding.lastConsumedGpuPageRequestSerial;
            // Keep the current GPU-requested working set hot every frame. A
            // newly published request set may seed speculative prefetch; later
            // frames only touch/request those exact pages, preventing visible
            // pages from becoming LRU victims behind speculative neighbors.
            if (binding.latestGpuPageRequestSerial != 0u) {
                if (!binding.runtime->SetActivePages(
                        binding.latestGpuPageRequests,
                        frameSerial)) {
                    ++binding.rendererFailureCount;
                }
                if (newGpuPageRequests) {
                    for (const auto pageId :
                         binding.latestGpuPageRequests) {
                        const auto requested =
                            binding.runtime->RequestPage(
                                pageId, frameSerial, true);
                        if (requested ==
                                mesh::BlackMeshVirtualGeometryRuntime::
                                    RequestResult::invalidPage ||
                            requested ==
                                mesh::BlackMeshVirtualGeometryRuntime::
                                    RequestResult::failed)
                            ++binding.rendererFailureCount;
                    }
                    binding.lastConsumedGpuPageRequestSerial =
                        binding.latestGpuPageRequestSerial;
                }
            }

            std::uint64_t newestFeedbackSerial =
                binding.lastFeedbackSerial;
            bool sawNewFeedback = false;
            std::vector<std::uint32_t> merged;
            try {
                for (const auto& batch : geometryBatches) {
                    const bool sameOwner = batch.sourceMesh &&
                        !batch.sourceMesh.owner_before(owner) &&
                        !owner.owner_before(batch.sourceMesh);
                    if (!sameOwner || !batch.atlasDriven ||
                        !batch.lodAtlas || !batch.lodAtlas->ready ||
                        batch.lodAtlas->latestVisibilitySerial == 0u)
                        continue;
                    newestFeedbackSerial = (std::max)(
                        newestFeedbackSerial,
                        batch.lodAtlas->latestVisibilitySerial);
                    if (batch.lodAtlas->latestVisibilitySerial >
                        binding.lastFeedbackSerial)
                        sawNewFeedback = true;
                    merged.insert(
                        merged.end(),
                        batch.lodAtlas->
                            latestVisibilityClusters.begin(),
                        batch.lodAtlas->
                            latestVisibilityClusters.end());
                }

                if (sawNewFeedback) {
                    std::sort(merged.begin(), merged.end());
                    merged.erase(
                        std::unique(
                            merged.begin(), merged.end()),
                        merged.end());

                    std::vector<std::uint32_t> predictedPages;
                    for (const auto clusterId : merged) {
                        if (clusterId + 1u >=
                            binding.refinementPrefetchMap.
                                clusterOffsets.size()) {
                            ++binding.rendererFailureCount;
                            continue;
                        }
                        const auto first =
                            binding.refinementPrefetchMap.
                                clusterOffsets[clusterId];
                        const auto last =
                            binding.refinementPrefetchMap.
                                clusterOffsets[clusterId + 1u];
                        if (first > last ||
                            last >
                                binding.refinementPrefetchMap.
                                    pageIds.size()) {
                            ++binding.rendererFailureCount;
                            continue;
                        }
                        predictedPages.insert(
                            predictedPages.end(),
                            binding.refinementPrefetchMap.pageIds.begin() +
                                static_cast<std::ptrdiff_t>(first),
                            binding.refinementPrefetchMap.pageIds.begin() +
                                static_cast<std::ptrdiff_t>(last));
                    }
                    std::sort(
                        predictedPages.begin(),
                        predictedPages.end());
                    predictedPages.erase(
                        std::unique(
                            predictedPages.begin(),
                            predictedPages.end()),
                        predictedPages.end());
                    binding.latestRefinementPrefetchPages =
                        predictedPages;
                    if (!binding.runtime->PrefetchPages(
                            predictedPages, frameSerial))
                        ++binding.rendererFailureCount;

                    binding.demandClusters = std::move(merged);
                    binding.lastFeedbackSerial =
                        newestFeedbackSerial;
                }
            } catch (const std::bad_alloc&) {
                ++binding.rendererFailureCount;
            }

            binding.runtime->Pump(frameSerial);
        }
    }


    void ReleaseStreamedDrawResources(BatchLodAtlas& atlas) noexcept {
        atlas.streamedDrawReady = false;
        atlas.streamedDrawClusters = 0u;
        atlas.streamedDrawEpoch = 0u;
        atlas.streamedDrawPinnedFallback = false;
        atlas.streamedDrawPlan.clear();
        if (!atlas.streamedArgsBuffer) {
            atlas.streamedArgsCapacityBytes = 0u;
            return;
        }
        if (device) device->Destroy(atlas.streamedArgsBuffer);
        atlas.streamedArgsBuffer = {};
        if (atlas.streamedArgsCapacityBytes <= atlas.mutableGpuBytes)
            atlas.mutableGpuBytes -= atlas.streamedArgsCapacityBytes;
        else
            atlas.mutableGpuBytes = 0u;
        if (atlas.streamedArgsCapacityBytes <=
            blackMeshLodMutableGpuResidentBytes_)
            blackMeshLodMutableGpuResidentBytes_ -=
                atlas.streamedArgsCapacityBytes;
        else
            blackMeshLodMutableGpuResidentBytes_ = 0u;
        atlas.streamedArgsCapacityBytes = 0u;
    }


    bool RestoreSharedAtlasRasterGeometry(
        const std::shared_ptr<const MeshData>& meshOwner) {
        if (!meshOwner || !device) return false;
        const auto hierarchyIt = preprocessedHierarchies_.find(meshOwner);
        if (hierarchyIt == preprocessedHierarchies_.end() ||
            !hierarchyIt->second)
            return Fail(
                "Black-Mesh atlas raster restore requires a preprocessed hierarchy");
        const auto& hierarchy = *hierarchyIt->second;

        std::vector<std::uint32_t> expandedIndices;
        try {
            expandedIndices.reserve(hierarchy.geometry.indices.size());
            for (const std::uint16_t index : hierarchy.geometry.indices)
                expandedIndices.push_back(index);
        } catch (const std::bad_alloc&) {
            return Fail("Black-Mesh atlas raster restore index allocation failed");
        }

        const bool deviceLocalArena =
            device->Api() == rhi::Api::Direct3D ||
            device->Api() == rhi::Api::Vulkan;
        for (auto& batch : geometryBatches) {
            const bool sameOwner = batch.sourceMesh &&
                !batch.sourceMesh.owner_before(meshOwner) &&
                !meshOwner.owner_before(batch.sourceMesh);
            if (!sameOwner || !batch.lodAtlas ||
                !batch.lodAtlas->sharedGeometry)
                continue;
            auto* shared = batch.lodAtlas->sharedGeometry.get();
            // Restoring the first atlas sharing this payload flips the shared
            // flag; later same-mesh entities therefore skip duplicate uploads.
            if (!shared->rasterGeometryRetired)
                continue;
            if (shared->vertices || shared->indices ||
                shared->vertexCount != hierarchy.geometry.vertices.size() ||
                shared->indexCount != expandedIndices.size())
                return Fail("Black-Mesh retired atlas raster metadata is inconsistent");

            rhi::BufferDesc vertexDesc;
            vertexDesc.sizeBytes =
                hierarchy.geometry.vertices.size() * sizeof(MeshVertex);
            vertexDesc.usage =
                static_cast<std::uint16_t>(rhi::BufferUsage::Vertex) |
                static_cast<std::uint16_t>(
                    rhi::BufferUsage::CopyDestination);
            vertexDesc.residency = deviceLocalArena
                ? rhi::MemoryResidency::DeviceLocal
                : rhi::MemoryResidency::HostVisible;
            vertexDesc.initialData = hierarchy.geometry.vertices.data();
            auto vertices = device->CreateBuffer(vertexDesc);
            if (!vertices) return Fail(device->LastError());

            rhi::BufferDesc indexDesc;
            indexDesc.sizeBytes =
                expandedIndices.size() * sizeof(std::uint32_t);
            indexDesc.usage =
                static_cast<std::uint16_t>(rhi::BufferUsage::Index) |
                static_cast<std::uint16_t>(
                    rhi::BufferUsage::CopyDestination);
            indexDesc.residency = deviceLocalArena
                ? rhi::MemoryResidency::DeviceLocal
                : rhi::MemoryResidency::HostVisible;
            indexDesc.initialData = expandedIndices.data();
            auto indices = device->CreateBuffer(indexDesc);
            if (!indices) {
                device->Destroy(vertices);
                return Fail(device->LastError());
            }

            if (vertexDesc.sizeBytes + indexDesc.sizeBytes !=
                shared->rasterGeometryBytes) {
                device->Destroy(indices);
                device->Destroy(vertices);
                return Fail("Black-Mesh retired atlas raster byte count changed");
            }

            shared->vertices = vertices;
            shared->indices = indices;
            shared->rasterGeometryRetired = false;
            shared->immutableBytes += shared->rasterGeometryBytes;
            blackMeshLodSharedGeometryResidentBytes_ +=
                shared->rasterGeometryBytes;
            if (shared->rasterGeometryBytes <=
                blackMeshLodRetiredRasterBytes_)
                blackMeshLodRetiredRasterBytes_ -=
                    shared->rasterGeometryBytes;
            else
                blackMeshLodRetiredRasterBytes_ = 0u;
        }

        for (auto& batch : geometryBatches) {
            const bool sameOwner = batch.sourceMesh &&
                !batch.sourceMesh.owner_before(meshOwner) &&
                !meshOwner.owner_before(batch.sourceMesh);
            if (!sameOwner || !batch.lodAtlas ||
                !batch.lodAtlas->sharedGeometry)
                continue;
            batch.lodAtlas->vertices =
                batch.lodAtlas->sharedGeometry->vertices;
            batch.lodAtlas->indices =
                batch.lodAtlas->sharedGeometry->indices;
        }
        return true;
    }

    void RetireReadySharedAtlasRasterGeometry(
        std::uint64_t selectionEpoch) {
        if (!device) return;
        for (auto& [owner, binding] : streamingBindings_) {
            if (!binding.runtime || !binding.runtime->FallbackReady())
                continue;

            bool sawAtlas = false;
            bool allSafe = true;
            for (const auto& batch : geometryBatches) {
                const bool sameOwner = batch.sourceMesh &&
                    !batch.sourceMesh.owner_before(owner) &&
                    !owner.owner_before(batch.sourceMesh);
                if (!sameOwner || !batch.atlasDriven || !batch.lodAtlas ||
                    !batch.lodAtlas->ready)
                    continue;
                sawAtlas = true;
                const auto& atlas = *batch.lodAtlas;
                const bool streamedCurrent =
                    atlas.streamedDrawReady &&
                    (atlas.streamedDrawPinnedFallback ||
                     atlas.streamedDrawEpoch == selectionEpoch);
                if (!streamedCurrent) {
                    allSafe = false;
                    break;
                }
            }
            if (!sawAtlas || !allSafe) continue;

            // The shared retired flag itself de-duplicates same-mesh entities:
            // after the first entity retires the payload, later users skip it.
            for (auto& batch : geometryBatches) {
                const bool sameOwner = batch.sourceMesh &&
                    !batch.sourceMesh.owner_before(owner) &&
                    !owner.owner_before(batch.sourceMesh);
                if (!sameOwner || !batch.lodAtlas ||
                    !batch.lodAtlas->sharedGeometry)
                    continue;
                auto* shared = batch.lodAtlas->sharedGeometry.get();
                if (shared->rasterGeometryRetired) {
                    batch.lodAtlas->vertices = {};
                    batch.lodAtlas->indices = {};
                    continue;
                }
                if (!shared->vertices || !shared->indices ||
                    shared->rasterGeometryBytes == 0u) {
                    ++binding.rendererFailureCount;
                    continue;
                }

                device->Destroy(shared->vertices);
                device->Destroy(shared->indices);
                shared->vertices = {};
                shared->indices = {};
                shared->rasterGeometryRetired = true;
                if (shared->rasterGeometryBytes <=
                    shared->immutableBytes)
                    shared->immutableBytes -=
                        shared->rasterGeometryBytes;
                else
                    shared->immutableBytes = 0u;
                if (shared->rasterGeometryBytes <=
                    blackMeshLodSharedGeometryResidentBytes_)
                    blackMeshLodSharedGeometryResidentBytes_ -=
                        shared->rasterGeometryBytes;
                else
                    blackMeshLodSharedGeometryResidentBytes_ = 0u;
                blackMeshLodRetiredRasterBytes_ +=
                    shared->rasterGeometryBytes;

                for (auto& aliasBatch : geometryBatches) {
                    if (aliasBatch.lodAtlas &&
                        aliasBatch.lodAtlas->sharedGeometry.get() == shared) {
                        aliasBatch.lodAtlas->vertices = {};
                        aliasBatch.lodAtlas->indices = {};
                    }
                }
            }
        }
    }

    bool EnsureStreamedArgsCapacity(
        BatchLodAtlas& atlas, std::uint64_t requiredBytes) {
        if (requiredBytes == 0u) return true;
        if (atlas.streamedArgsBuffer &&
            atlas.streamedArgsCapacityBytes >= requiredBytes)
            return true;

        rhi::BufferDesc desc;
        desc.sizeBytes = requiredBytes;
        desc.usage =
            static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs) |
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        desc.residency = rhi::MemoryResidency::DeviceLocal;
        desc.debugName = L"BlackMeshStreamedIndirectArgs";
        const auto next = device->CreateBuffer(desc);
        if (!next) return false;

        if (atlas.streamedArgsBuffer) {
            device->Destroy(atlas.streamedArgsBuffer);
            if (atlas.streamedArgsCapacityBytes <= atlas.mutableGpuBytes)
                atlas.mutableGpuBytes -= atlas.streamedArgsCapacityBytes;
            else
                atlas.mutableGpuBytes = 0u;
            if (atlas.streamedArgsCapacityBytes <=
                blackMeshLodMutableGpuResidentBytes_)
                blackMeshLodMutableGpuResidentBytes_ -=
                    atlas.streamedArgsCapacityBytes;
            else
                blackMeshLodMutableGpuResidentBytes_ = 0u;
        }

        atlas.streamedArgsBuffer = next;
        atlas.streamedArgsCapacityBytes = requiredBytes;
        atlas.mutableGpuBytes += requiredBytes;
        blackMeshLodMutableGpuResidentBytes_ += requiredBytes;
        return true;
    }

    void PrepareStreamedDrawPlans(
        std::uint64_t selectionEpoch, std::uint64_t frameSerial) {
        for (auto& batch : geometryBatches) {
            if (!batch.atlasDriven || !batch.lodAtlas ||
                !batch.lodAtlas->ready)
                continue;
            auto& atlas = *batch.lodAtlas;
            atlas.streamedDrawReady = false;
            atlas.streamedDrawClusters = 0u;
            atlas.streamedDrawEpoch = 0u;
            atlas.streamedDrawPinnedFallback = false;
            atlas.streamedDrawPlan.clear();

            const auto bindingIt = streamingBindings_.find(batch.sourceMesh);
            if (bindingIt == streamingBindings_.end() ||
                !bindingIt->second.runtime)
                continue;

            auto& binding = bindingIt->second;
            std::vector<mesh::BlackMeshResidentDrawBatch> plan;
            bool pinnedFallback = false;
            auto planResult = mesh::BlackMeshDrawPlanResult::missingResidency;

            const bool fineEligible =
                atlas.latestVisibilitySerial != 0u &&
                atlas.latestVisibilityEpoch == selectionEpoch;
            if (fineEligible) {
                const std::vector<std::uint32_t>* fineClusters =
                    &atlas.latestVisibilityClusters;
                std::vector<std::uint32_t> hzbFiltered;
                if (atlas.hzbOcclusionEpoch == selectionEpoch &&
                    !atlas.hzbOccludedClusters.empty()) {
                    try {
                        hzbFiltered.reserve(
                            atlas.latestVisibilityClusters.size());
                        std::set_difference(
                            atlas.latestVisibilityClusters.begin(),
                            atlas.latestVisibilityClusters.end(),
                            atlas.hzbOccludedClusters.begin(),
                            atlas.hzbOccludedClusters.end(),
                            std::back_inserter(hzbFiltered));
                        fineClusters = &hzbFiltered;
                    } catch (const std::bad_alloc&) {
                        // Fail open: keep the full fine frontier.
                        ++blackMeshHzbFailureCount_;
                    }
                }
                planResult = binding.runtime->BuildResidentDrawPlan(
                    *fineClusters, frameSerial, plan);
                if (planResult ==
                        mesh::BlackMeshDrawPlanResult::invalidCluster ||
                    planResult ==
                        mesh::BlackMeshDrawPlanResult::allocationFailed)
                    ++binding.rendererFailureCount;
            }

            // A complete current fine frontier is preferred. If it is stale or
            // not fully resident, the proven pinned root/coarse frontier is a
            // no-hole streamed fallback independent of the current camera.
            if (planResult != mesh::BlackMeshDrawPlanResult::ready &&
                binding.runtime->FallbackReady() &&
                !binding.pinnedFallbackClusters.empty()) {
                plan.clear();
                planResult = binding.runtime->BuildResidentDrawPlan(
                    binding.pinnedFallbackClusters, frameSerial, plan);
                pinnedFallback =
                    planResult == mesh::BlackMeshDrawPlanResult::ready;
                if (!pinnedFallback &&
                    (planResult ==
                         mesh::BlackMeshDrawPlanResult::invalidCluster ||
                     planResult ==
                         mesh::BlackMeshDrawPlanResult::allocationFailed))
                    ++binding.rendererFailureCount;
            }

            if (planResult != mesh::BlackMeshDrawPlanResult::ready)
                continue;

            std::uint64_t argumentCount = 0u;
            for (const auto& page : plan)
                argumentCount += page.arguments.size();
            if (argumentCount >
                (std::numeric_limits<std::uint64_t>::max)() /
                    sizeof(rhi::DrawIndexedIndirectArgs)) {
                ++binding.rendererFailureCount;
                continue;
            }
            const std::uint64_t requiredBytes =
                argumentCount * sizeof(rhi::DrawIndexedIndirectArgs);

            if (requiredBytes != 0u) {
                if (!EnsureStreamedArgsCapacity(atlas, requiredBytes)) {
                    ++binding.rendererFailureCount;
                    continue;
                }
                std::vector<rhi::DrawIndexedIndirectArgs> flattened;
                try {
                    flattened.reserve(
                        static_cast<std::size_t>(argumentCount));
                    for (const auto& page : plan)
                        flattened.insert(
                            flattened.end(),
                            page.arguments.begin(), page.arguments.end());
                } catch (const std::bad_alloc&) {
                    ++binding.rendererFailureCount;
                    continue;
                }
                if (!device->UpdateBuffer(
                        atlas.streamedArgsBuffer, 0u,
                        flattened.data(), requiredBytes)) {
                    ++binding.rendererFailureCount;
                    continue;
                }
            }

            atlas.streamedDrawClusters =
                static_cast<std::uint32_t>(argumentCount);
            atlas.streamedDrawEpoch = pinnedFallback ? 0u : selectionEpoch;
            atlas.streamedDrawPinnedFallback = pinnedFallback;
            atlas.streamedDrawPlan = std::move(plan);
            atlas.streamedDrawReady = true;
        }
    }

    bool ReconcileScene(const Scene& scene) {
        ++sceneReconciliations_;
        PruneMaterialGpuCache();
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
                if (gpu.normals) device->Destroy(gpu.normals);
                if (gpu.texcoords0) device->Destroy(gpu.texcoords0);
                if (gpu.tangents) device->Destroy(gpu.tangents);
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
            if (owner->material) {
                if (!ResolveMaterialGpu(owner->material,
                                        batch.materialBaseColor,
                                        batch.materialMetallicRoughness,
                                        batch.materialNormal,
                                        batch.materialEmissive,
                                        batch.materialParameters)) {
                    rollbackCreatedMeshes();
                    return false;
                }
                const std::uint8_t baseMode =
                    (owner->material->wrapU == horizon::TextureAddressV1::Repeat ? 1u : 0u) |
                    (owner->material->wrapV == horizon::TextureAddressV1::Repeat ? 2u : 0u);
                const std::uint8_t mrMode =
                    (owner->material->metallicRoughnessWrapU ==
                        horizon::TextureAddressV1::Repeat ? 1u : 0u) |
                    (owner->material->metallicRoughnessWrapV ==
                        horizon::TextureAddressV1::Repeat ? 2u : 0u);
                const std::uint8_t normalMode =
                    (owner->material->normalWrapU ==
                        horizon::TextureAddressV1::Repeat ? 1u : 0u) |
                    (owner->material->normalWrapV ==
                        horizon::TextureAddressV1::Repeat ? 2u : 0u);
                const std::uint8_t emissiveMode =
                    (owner->material->emissiveWrapU ==
                        horizon::TextureAddressV1::Repeat ? 1u : 0u) |
                    (owner->material->emissiveWrapV ==
                        horizon::TextureAddressV1::Repeat ? 2u : 0u);
                batch.materialSamplerMode=static_cast<std::uint8_t>(
                    baseMode | (mrMode << 2u) | (normalMode << 4u) |
                    (emissiveMode << 6u));
                batch.materialDoubleSided=owner->material->doubleSided;
                batch.materialAlphaMode=owner->material->alphaMode;
                if (!owner->vertices.empty()) {
                    float minX=owner->vertices[0].position[0];
                    float minY=owner->vertices[0].position[1];
                    float minZ=owner->vertices[0].position[2];
                    float maxX=minX, maxY=minY, maxZ=minZ;
                    for (const auto& vertex : owner->vertices) {
                        minX=(std::min)(minX,vertex.position[0]);
                        minY=(std::min)(minY,vertex.position[1]);
                        minZ=(std::min)(minZ,vertex.position[2]);
                        maxX=(std::max)(maxX,vertex.position[0]);
                        maxY=(std::max)(maxY,vertex.position[1]);
                        maxZ=(std::max)(maxZ,vertex.position[2]);
                    }
                    batch.materialSortCenterLocal={
                        (minX+maxX)*0.5f,(minY+maxY)*0.5f,
                        (minZ+maxZ)*0.5f};
                }
                const bool blendMaterial=
                    batch.materialAlphaMode==horizon::AlphaModeV1::Blend;

                // Pre-resolve both transform parities during scene
                // reconciliation. Transform-only edits can then switch winding
                // at draw time without creating PSOs while recording commands.
                for (std::size_t parity=0;parity<2;++parity) {
                    const bool reflected=parity!=0;
                    batch.materialTexturedPipelines[parity]=
                        ResolveMaterialRasterPipeline(
                            HorizonMaterialPipelineFamily::Textured,
                            batch.materialSamplerMode,
                            batch.materialDoubleSided,reflected,
                            blendMaterial);
                    if (!batch.materialTexturedPipelines[parity]) {
                        rollbackCreatedMeshes();
                        return false;
                    }
                    if (batch.materialNormal && gpuMesh.tangents) {
                        batch.materialNormalMappedPipelines[parity]=
                            ResolveMaterialRasterPipeline(
                                HorizonMaterialPipelineFamily::NormalMapped,
                                batch.materialSamplerMode,
                                batch.materialDoubleSided,reflected,
                                blendMaterial);
                        if (!batch.materialNormalMappedPipelines[parity]) {
                            rollbackCreatedMeshes();
                            return false;
                        }
                    }
                    if (batch.materialEmissive) {
                        batch.materialEmissivePipelines[parity]=
                            ResolveMaterialRasterPipeline(
                                HorizonMaterialPipelineFamily::Emissive,
                                batch.materialSamplerMode,
                                batch.materialDoubleSided,reflected,
                                blendMaterial);
                        if (!batch.materialEmissivePipelines[parity]) {
                            rollbackCreatedMeshes();
                            return false;
                        }
                    }
                    if (batch.materialNormal && batch.materialEmissive &&
                        gpuMesh.tangents) {
                        batch.materialEmissiveNormalMappedPipelines[parity]=
                            ResolveMaterialRasterPipeline(
                                HorizonMaterialPipelineFamily::
                                    EmissiveNormalMapped,
                                batch.materialSamplerMode,
                                batch.materialDoubleSided,reflected,
                                blendMaterial);
                        if (!batch.materialEmissiveNormalMappedPipelines[parity]) {
                            rollbackCreatedMeshes();
                            return false;
                        }
                    }
                }

                const auto both=[](const auto& pipelines) {
                    return static_cast<bool>(pipelines[0]) &&
                           static_cast<bool>(pipelines[1]);
                };
                batch.texturedMaterialReady = batch.materialBaseColor &&
                    batch.materialMetallicRoughness && batch.materialParameters &&
                    gpuMesh.normals && gpuMesh.texcoords0 &&
                    both(batch.materialTexturedPipelines);
                batch.normalMappedMaterialReady =
                    batch.texturedMaterialReady && batch.materialNormal &&
                    gpuMesh.tangents &&
                    both(batch.materialNormalMappedPipelines);
                batch.emissiveMaterialReady =
                    batch.texturedMaterialReady && batch.materialEmissive &&
                    both(batch.materialEmissivePipelines);
                batch.emissiveNormalMappedMaterialReady =
                    batch.normalMappedMaterialReady && batch.materialEmissive &&
                    both(batch.materialEmissiveNormalMappedPipelines);
            }
            if (const auto preprocessed = preprocessedHierarchies_.find(owner);
                preprocessed != preprocessedHierarchies_.end())
                batch.preprocessedHierarchy = preprocessed->second;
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
                if (gpu.normals) device->Destroy(gpu.normals);
                if (gpu.texcoords0) device->Destroy(gpu.texcoords0);
                if (gpu.tangents) device->Destroy(gpu.tangents);
            }
        }
        for (const auto& gpu : expiredExistingMeshes) {
            device->Destroy(gpu.vertices);
            device->Destroy(gpu.indices);
            if (gpu.normals) device->Destroy(gpu.normals);
            if (gpu.texcoords0) device->Destroy(gpu.texcoords0);
            if (gpu.tangents) device->Destroy(gpu.tangents);
        }
        for (auto& oldBatch : geometryBatches) {
            if (oldBatch.lodMesh.vertices) device->Destroy(oldBatch.lodMesh.vertices);
            if (oldBatch.lodMesh.indices) device->Destroy(oldBatch.lodMesh.indices);
            if (oldBatch.lodMesh.normals) device->Destroy(oldBatch.lodMesh.normals);
            if (oldBatch.lodMesh.texcoords0) device->Destroy(oldBatch.lodMesh.texcoords0);
            if (oldBatch.lodMesh.tangents) device->Destroy(oldBatch.lodMesh.tangents);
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
        renderedLightingRevision = scene.LightingRevision();
        renderedAtmosphereRevision = scene.AtmosphereRevision();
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
        const bool geometryTransformChanged=!dirtyEntityScratch_.empty();
        const_cast<Scene&>(scene).ClearDirtyTransforms();
        renderedSceneRevision = scene.Revision();
        renderedTransformRevision = scene.TransformRevision();
        if (geometryTransformChanged) ++renderGeometryRevision_;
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
            batch.atlasDriven = gpuDrivenSupported;

            // Preprocessed asset path: the GPU hierarchy already contains the
            // cluster atlas, ancestry and node topology. Skip recursive/QEM
            // preprocessing entirely on GPU-driven backends.
            if (batch.atlasDriven && batch.preprocessedHierarchy) {
                const auto& hierarchy = *batch.preprocessedHierarchy;
                blackMeshLodSourceTriangles_ += hierarchy.sourceTriangleCount;
                blackMeshLodSourceLeaves_ += hierarchy.baseClusterCount;
                blackMeshLodSimplifiedGroups_ +=
                    static_cast<std::uint32_t>(hierarchy.nodes.size());
                batch.activeMesh = batch.mesh;
                batch.activeCpuMesh = batch.sourceMesh;
                continue;
            }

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
            if (batch.atlasDriven) {
                // Source-mesh fallback: CPU preprocessing still builds the
                // hierarchy once, while per-frame selection stays on the GPU.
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
                    if (batch.lodMesh.normals) device->Destroy(batch.lodMesh.normals);
                    if (batch.lodMesh.texcoords0) device->Destroy(batch.lodMesh.texcoords0);
                    if (batch.lodMesh.tangents) device->Destroy(batch.lodMesh.tangents);
                    batch.lodMesh = {};
                } else {
                    MeshGpu nextLodMesh;
                    if (!CreateMeshGpu(*batch.lodRuntime->SelectedMesh(), nextLodMesh)) return false;
                    if (batch.lodMesh.vertices) device->Destroy(batch.lodMesh.vertices);
                    if (batch.lodMesh.indices) device->Destroy(batch.lodMesh.indices);
                    if (batch.lodMesh.normals) device->Destroy(batch.lodMesh.normals);
                    if (batch.lodMesh.texcoords0) device->Destroy(batch.lodMesh.texcoords0);
                    if (batch.lodMesh.tangents) device->Destroy(batch.lodMesh.tangents);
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
        if (gpuDrivenScene.mesh.normals) device->Destroy(gpuDrivenScene.mesh.normals);
        if (gpuDrivenScene.mesh.texcoords0) device->Destroy(gpuDrivenScene.mesh.texcoords0);
        if (gpuDrivenScene.mesh.tangents) device->Destroy(gpuDrivenScene.mesh.tangents);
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
            if (next.mesh.normals) device->Destroy(next.mesh.normals);
            if (next.mesh.texcoords0) device->Destroy(next.mesh.texcoords0);
            if (next.mesh.tangents) device->Destroy(next.mesh.tangents);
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
        using CpuProfileClock = std::chrono::steady_clock;
#if !defined(BLACK_PLATFORM_WASM)
        const bool traceFailRec = EnvAnsi("BLACK_ENGINE_TRACE_FAILREC") == "1";
        const bool cpuProfileEnabled =
            EnvAnsi("BLACK_ENGINE_CPU_PROFILE") == "1";
#else
        const bool traceFailRec = false;
        const bool cpuProfileEnabled = false;
#endif
        const auto cpuProfileNow = [&]() {
            return cpuProfileEnabled
                ? CpuProfileClock::now()
                : CpuProfileClock::time_point{};
        };
        const auto cpuProfileNsSince = [&](CpuProfileClock::time_point start) {
            if (!cpuProfileEnabled) return std::uint64_t{0};
            return static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    CpuProfileClock::now() - start).count());
        };
        const auto cpuFrameProfileStart = cpuProfileNow();
        std::uint64_t cpuSceneSyncNs = 0u;
        std::uint64_t cpuLodUpdateNs = 0u;
        std::uint64_t cpuGpuSceneBuildNs = 0u;
        std::uint64_t cpuPreCommandNs = 0u;
        std::uint64_t cpuWorldMeshPrepNs = 0u;
        std::uint64_t cpuAtlasCollectNs = 0u;
        std::uint64_t cpuVisibilityFeedbackNs = 0u;
        std::uint64_t cpuHzbResourceNs = 0u;
        std::uint64_t cpuRetireRasterNs = 0u;
        std::uint64_t cpuLodViewSetupNs = 0u;
        std::uint64_t cpuAtlasUploadNs = 0u;
        std::uint64_t cpuFrameGraphPrepNs = 0u;
        std::uint64_t cpuFrameGraphAcquireNs = 0u;
        std::uint64_t cpuPreCommandOtherNs = 0u;
        std::uint64_t cpuStreamingNs = 0u;
        std::uint64_t cpuPageRequestNs = 0u;
        std::uint64_t cpuDrawPlanNs = 0u;
        std::uint64_t cpuHzbHarvestNs = 0u;
        std::uint64_t cpuHzbQueryPrepNs = 0u;
        std::uint64_t cpuHzbQuerySubmitNs = 0u;
        std::uint64_t cpuMainCommandNs = 0u;
        std::uint64_t cpuPostSubmitNs = 0u;
        std::uint64_t cpuHzbBuildNs = 0u;
        if (traceFailRec)
            std::cerr << "RTRACE start sceneRev=" << scene.Revision()
                      << " renderedRev=" << renderedSceneRevision << std::endl;
        directDrawCalls_ = 0;
        blackHorizonLitDrawCalls_ = 0;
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
#if !defined(BLACK_PLATFORM_WASM)
        if (EnvAnsi("BLACK_ENGINE_HZB_PREINIT") == "1" &&
            !blackMeshHzb_ && device && width != 0u && height != 0u &&
            (device->Api() == rhi::Api::Direct3D ||
             device->Api() == rhi::Api::Vulkan))
            (void)EnsureBlackMeshHzbResources();
#endif
        const auto cpuSceneSyncStart = cpuProfileNow();
        const bool sceneIdentityChanged=renderedSceneIdentity_ != &scene;
        const bool lightingChanged=sceneIdentityChanged ||
            scene.LightingRevision()!=renderedLightingRevision;
        const bool atmosphereChanged=sceneIdentityChanged ||
            scene.AtmosphereRevision()!=renderedAtmosphereRevision;
        if (lightingChanged && !ApplySceneLighting(scene)) return false;
        if (atmosphereChanged && !ApplySceneAtmosphere(scene)) return false;

        if (sceneIdentityChanged) {
            if (!ReconcileScene(scene)) return false;
        } else if (scene.Revision() != renderedSceneRevision) {
            if (scene.StructureRevision() != renderedStructureRevision ||
                scene.MeshRevision() != renderedMeshRevision ||
                scene.LodRevision() != renderedLodRevision) {
                if (!ReconcileScene(scene)) return false;
            } else if (scene.TransformRevision() != renderedTransformRevision) {
                if (!RefreshTransforms(scene)) return false;
            } else if (lightingChanged || atmosphereChanged) {
                // Lighting/atmosphere-only edits update environment state
                // without touching geometry ownership, materials or meshes.
                renderedSceneRevision=scene.Revision();
            } else {
                return Fail("Scene revision changed without a classified change");
            }
        }
        cpuSceneSyncNs = cpuProfileNsSince(cpuSceneSyncStart);
        if (!PrepareSceneLightingBuffer()) return false;
        if (!PrepareAtmosphereFrame()) return false;
        if (traceFailRec) std::cerr << "RTRACE scene-sync done" << std::endl;
        if (traceFailRec) std::cerr << "RTRACE UpdateBlackMeshLod begin" << std::endl;
        const auto cpuLodUpdateStart = cpuProfileNow();
        if (!UpdateBlackMeshLod()) return false;
        cpuLodUpdateNs = cpuProfileNsSince(cpuLodUpdateStart);
        if (traceFailRec) std::cerr << "RTRACE UpdateBlackMeshLod end" << std::endl;
        const auto cpuGpuSceneBuildStart = cpuProfileNow();
        if (gpuDrivenSupported &&
            gpuDrivenScene.geometryRevision != renderGeometryRevision_) {
            if (traceFailRec) std::cerr << "RTRACE BuildGpuDrivenScene begin" << std::endl;
            if (!BuildGpuDrivenScene(scene)) {
                if (traceFailRec)
                    std::cerr << "RTRACE BuildGpuDrivenScene failed: "
                              << lastError << std::endl;
                return false;
            }
            if (traceFailRec) std::cerr << "RTRACE BuildGpuDrivenScene end" << std::endl;
        }
        cpuGpuSceneBuildNs = cpuProfileNsSince(cpuGpuSceneBuildStart);
        const auto cpuPreCommandStart = cpuProfileNow();
        const auto cpuWorldMeshPrepStart = cpuProfileNow();
        const bool gpuDrivenReady = gpuDrivenSupported && gpuDrivenScene.ready;
        // The world-mesh GPU path needs real buffers; atlas-only scenes keep
        // gpuDrivenScene not ready and render purely through the atlases.
        const bool worldMeshReady = gpuDrivenReady && gpuDrivenScene.mesh.vertices;
        const math::Mat4 viewProjection = math::Multiply(view, projection);
        const bool viewProjectionChanged =
            std::memcmp(viewProjection.values.data(), cachedViewProj_.values.data(), sizeof(math::Mat4)) != 0;
        if (viewProjectionChanged ||
            blackMeshSelectionTransformRevision_ != scene.TransformRevision() ||
            blackMeshSelectionLodViewRevision_ != lodViewRevision) {
            ++blackMeshSelectionEpoch_;
            if (blackMeshSelectionEpoch_ == 0u) ++blackMeshSelectionEpoch_;
            blackMeshSelectionTransformRevision_ = scene.TransformRevision();
            blackMeshSelectionLodViewRevision_ = lodViewRevision;
        }
        const std::uint64_t currentBlackMeshSelectionEpoch =
            blackMeshSelectionEpoch_;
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
        cpuWorldMeshPrepNs = cpuProfileNsSince(cpuWorldMeshPrepStart);

        // --- GPU LOD atlas per-frame selection state --------------------------
        const auto cpuAtlasCollectStart = cpuProfileNow();
        std::vector<BatchLodAtlas*> activeAtlases;
        for (GeometryBatch& batch : geometryBatches)
            if (batch.atlasDriven && batch.lodAtlas && batch.lodAtlas->ready)
                activeAtlases.push_back(batch.lodAtlas.get());
        cpuAtlasCollectNs = cpuProfileNsSince(cpuAtlasCollectStart);
        std::array<LodViewState, kMaxLodViews> atlasLodViews{};
        std::uint32_t atlasLodViewCount = 0;
        bool atlasValidate = false;
        std::vector<mesh::BlackMeshHzbRect> hzbQueriesThisFrame;
        std::vector<PendingHzbQueryRef> hzbQueryRefsThisFrame;
        blackMeshHzbQueriesThisFrame_ = 0u;
        blackMeshHzbOccludedThisFrame_ = 0u;
        blackMeshHzbFailOpenThisFrame_ = 0u;
        blackMeshHzbHistoryUsedThisFrame_ = false;
        if (!activeAtlases.empty()) {
            const auto cpuVisibilityFeedbackStart = cpuProfileNow();
            for (BatchLodAtlas* atlas : activeAtlases) {
                if (!EnsureVisibilityFeedbackBuffers(*atlas) ||
                    !HarvestVisibilityFeedback(*atlas))
                    return false;
                SelectVisibilityFeedbackCaptureSlot(
                    *atlas, currentBlackMeshSelectionEpoch);
            }
            cpuVisibilityFeedbackNs =
                cpuProfileNsSince(cpuVisibilityFeedbackStart);

            const auto cpuHzbResourceStart = cpuProfileNow();
            bool blackMeshHzbEnabled = true;
            bool deferBlackMeshHzbInit = false;
#if !defined(BLACK_PLATFORM_WASM)
            blackMeshHzbEnabled =
                EnvAnsi("BLACK_ENGINE_DISABLE_BLACK_MESH_HZB") != "1";
            deferBlackMeshHzbInit =
                EnvAnsi("BLACK_ENGINE_HZB_DEFER_INIT_AFTER_PRESENT") == "1";
#else
            blackMeshHzbEnabled = false;
#endif
            if (!streamingBindings_.empty() && blackMeshHzbEnabled &&
                (!deferBlackMeshHzbInit || blackMeshHzb_))
                (void)EnsureBlackMeshHzbResources();
            else {
                if (blackMeshHzb_) {
                    blackMeshHzb_->Reset();
                    blackMeshHzb_.reset();
                }
                pendingHzbQueryRefs_.clear();
                blackMeshHzbPendingQuerySerial_ = 0u;
                blackMeshHzbPendingQueryEpoch_ = 0u;
                InvalidateBlackMeshHzbHistory();
            }
            if (blackMeshHzbHistoryValid_ &&
                blackMeshHzbHistoryEpoch_ !=
                    currentBlackMeshSelectionEpoch)
                InvalidateBlackMeshHzbHistory();
            cpuHzbResourceNs = cpuProfileNsSince(cpuHzbResourceStart);
            const auto cpuHzbHarvestStart = cpuProfileNow();
            HarvestBlackMeshHzbQueries(
                currentBlackMeshSelectionEpoch);
            cpuHzbHarvestNs = cpuProfileNsSince(cpuHzbHarvestStart);

            const auto cpuStreamingStart = cpuProfileNow();
            UpdateBlackMeshStreaming(frameSerial_ + 1u);
            cpuStreamingNs = cpuProfileNsSince(cpuStreamingStart);
            const auto cpuPageRequestStart = cpuProfileNow();
            PrepareGpuPageRequestFrame(
                currentBlackMeshSelectionEpoch);
            cpuPageRequestNs = cpuProfileNsSince(cpuPageRequestStart);
            const auto cpuDrawPlanStart = cpuProfileNow();
            PrepareStreamedDrawPlans(
                currentBlackMeshSelectionEpoch, frameSerial_ + 1u);
            cpuDrawPlanNs = cpuProfileNsSince(cpuDrawPlanStart);
            const auto cpuRetireRasterStart = cpuProfileNow();
            RetireReadySharedAtlasRasterGeometry(
                currentBlackMeshSelectionEpoch);
            cpuRetireRasterNs = cpuProfileNsSince(cpuRetireRasterStart);
            const auto cpuHzbQueryPrepStart = cpuProfileNow();
            PrepareBlackMeshHzbQueries(
                activeAtlases,
                currentBlackMeshSelectionEpoch,
                viewProjection,
                hzbQueriesThisFrame,
                hzbQueryRefsThisFrame);
            cpuHzbQueryPrepNs = cpuProfileNsSince(cpuHzbQueryPrepStart);
            const auto cpuLodViewSetupStart = cpuProfileNow();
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
            // CPU mirror validation is a developer/test mode. Production
            // runtime performs no atlas readback or fence wait when it is off.
            // When enabled, re-validate whenever camera/view state or an entity
            // transform changes, or when a new atlas has not yet been checked.
            // Auxiliary views can only request more detail.
            const bool atlasValidationEnabled =
                ValidateGpuLodEveryCameraChange();
            if (atlasValidationEnabled) {
                atlasValidate = viewProjectionChanged;
                for (const BatchLodAtlas* atlas : activeAtlases)
                    if (!atlas->oracleValidated) atlasValidate = true;
                if (atlasValidationTransformRevision != scene.TransformRevision())
                    atlasValidate = true;
                if (atlasValidationLodViewRevision != lodViewRevision)
                    atlasValidate = true;
            }
            mesh::ClusterFrustum atlasCpuFrustum;
            std::array<float, 28> atlasGpuFrustum{};
            ExtractGpuFrustum(viewProjection, atlasCpuFrustum, atlasGpuFrustum);
            cpuLodViewSetupNs = cpuProfileNsSince(cpuLodViewSetupStart);
            const auto cpuAtlasUploadStart = cpuProfileNow();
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
            cpuAtlasUploadNs = cpuProfileNsSince(cpuAtlasUploadStart);
        }

        const auto cpuFrameGraphPrepStart = cpuProfileNow();
        FrameGraph graph;
        FrameGraphResource colorResource{}, depthResource{}, swapChainResource{};
        FrameGraphResource atmosphereTransmittanceResource{};
        FrameGraphResource atmosphereTransmittanceDepthResource{};
        FrameGraphResource atmosphereMultipleResource{};
        FrameGraphResource atmosphereMultipleDepthResource{};
        FrameGraphResource atmosphereSkyResource{};
        FrameGraphResource atmosphereSkyDepthResource{};
        FrameGraphPass atmosphereTransmittancePass{};
        FrameGraphPass atmosphereMultiplePass{};
        FrameGraphPass atmosphereSkyPass{};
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
            colorDesc.format = hdrSceneGraphEnabled
                ? rhi::TextureFormat::RGBA16_Float : rhi::TextureFormat::RGBA8_Unorm;
            colorDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                static_cast<std::uint16_t>(hdrSceneGraphEnabled
                    ? rhi::TextureUsage::Sampled : rhi::TextureUsage::CopySource);
            rhi::TextureDesc depthGraphDesc;
            depthGraphDesc.width = width;
            depthGraphDesc.height = height;
            depthGraphDesc.format = rhi::TextureFormat::Depth32_Float;
            depthGraphDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
            rhi::TextureDesc swapChainGraphDesc = colorDesc;
            swapChainGraphDesc.format = rhi::TextureFormat::RGBA8_Unorm;
            swapChainGraphDesc.usage = static_cast<std::uint16_t>(hdrSceneGraphEnabled
                ? rhi::TextureUsage::RenderTarget : rhi::TextureUsage::CopyDestination);

            std::string allocatorError;
            const auto cpuFrameGraphAcquireStart = cpuProfileNow();
            if (!transientTextures.Acquire(frameColor, allocatorError)) return Fail(allocatorError);
            cpuFrameGraphAcquireNs = cpuProfileNsSince(cpuFrameGraphAcquireStart);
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

            std::vector<FrameGraphPass> expectedOrder;
            if (atmosphereGpu_.frameEnabled) {
                const auto atmosphereColorDesc=[](
                    std::uint32_t w,std::uint32_t h) {
                    FrameGraphResourceDesc desc{};
                    desc.texture.width=w;
                    desc.texture.height=h;
                    desc.texture.format=rhi::TextureFormat::RGBA16_Float;
                    desc.texture.usage=
                        static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                        static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
                    desc.imported=true;
                    desc.transient=false;
                    desc.hasInitialUsage=true;
                    desc.initialUsage=FrameGraphUsage::ShaderRead;
                    return desc;
                };
                const auto atmosphereDepthDesc=[](
                    std::uint32_t w,std::uint32_t h) {
                    FrameGraphResourceDesc desc{};
                    desc.texture.width=w;
                    desc.texture.height=h;
                    desc.texture.format=rhi::TextureFormat::Depth32_Float;
                    desc.texture.usage=
                        static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
                    desc.imported=true;
                    desc.transient=false;
                    desc.hasInitialUsage=true;
                    desc.initialUsage=FrameGraphUsage::DepthAttachmentWrite;
                    return desc;
                };

                atmosphereTransmittanceResource=graph.CreateResource(
                    "atmosphere-transmittance",
                    atmosphereColorDesc(
                        horizon::kAtmosphereTransmittanceLutWidthV1,
                        horizon::kAtmosphereTransmittanceLutHeightV1));
                atmosphereTransmittanceDepthResource=graph.CreateResource(
                    "atmosphere-transmittance-depth",
                    atmosphereDepthDesc(
                        horizon::kAtmosphereTransmittanceLutWidthV1,
                        horizon::kAtmosphereTransmittanceLutHeightV1));
                atmosphereMultipleResource=graph.CreateResource(
                    "atmosphere-multiple-scattering",
                    atmosphereColorDesc(
                        horizon::kAtmosphereMultipleScatteringLutWidthV1,
                        horizon::kAtmosphereMultipleScatteringLutHeightV1));
                atmosphereMultipleDepthResource=graph.CreateResource(
                    "atmosphere-multiple-scattering-depth",
                    atmosphereDepthDesc(
                        horizon::kAtmosphereMultipleScatteringLutWidthV1,
                        horizon::kAtmosphereMultipleScatteringLutHeightV1));
                atmosphereSkyResource=graph.CreateResource(
                    "atmosphere-sky-view",
                    atmosphereColorDesc(
                        horizon::kAtmosphereSkyViewLutWidthV1,
                        horizon::kAtmosphereSkyViewLutHeightV1));
                atmosphereSkyDepthResource=graph.CreateResource(
                    "atmosphere-sky-view-depth",
                    atmosphereDepthDesc(
                        horizon::kAtmosphereSkyViewLutWidthV1,
                        horizon::kAtmosphereSkyViewLutHeightV1));
                if (!atmosphereTransmittanceResource ||
                    !atmosphereTransmittanceDepthResource ||
                    !atmosphereMultipleResource ||
                    !atmosphereMultipleDepthResource ||
                    !atmosphereSkyResource ||
                    !atmosphereSkyDepthResource)
                    return Fail("FrameGraph could not declare atmosphere resources");

                if (atmosphereGpu_.transmittanceDirty) {
                    atmosphereTransmittancePass=graph.AddPass(
                        "atmosphere-transmittance",{
                            {atmosphereTransmittanceResource,
                             FrameGraphUsage::ColorAttachmentWrite},
                            {atmosphereTransmittanceDepthResource,
                             FrameGraphUsage::DepthAttachmentWrite}});
                    expectedOrder.push_back(atmosphereTransmittancePass);
                }
                if (atmosphereGpu_.multipleScatteringDirty) {
                    atmosphereMultiplePass=graph.AddPass(
                        "atmosphere-multiple-scattering",{
                            {atmosphereTransmittanceResource,
                             FrameGraphUsage::ShaderRead},
                            {atmosphereMultipleResource,
                             FrameGraphUsage::ColorAttachmentWrite},
                            {atmosphereMultipleDepthResource,
                             FrameGraphUsage::DepthAttachmentWrite}});
                    expectedOrder.push_back(atmosphereMultiplePass);
                }
                if (atmosphereGpu_.skyViewDirty) {
                    atmosphereSkyPass=graph.AddPass(
                        "atmosphere-sky-view",{
                            {atmosphereTransmittanceResource,
                             FrameGraphUsage::ShaderRead},
                            {atmosphereMultipleResource,
                             FrameGraphUsage::ShaderRead},
                            {atmosphereSkyResource,
                             FrameGraphUsage::ColorAttachmentWrite},
                            {atmosphereSkyDepthResource,
                             FrameGraphUsage::DepthAttachmentWrite}});
                    expectedOrder.push_back(atmosphereSkyPass);
                }
            }

            std::vector<FrameGraphUse> sceneUses{
                {colorResource,FrameGraphUsage::ColorAttachmentWrite},
                {depthResource,FrameGraphUsage::DepthAttachmentWrite}};
            if (atmosphereGpu_.frameEnabled) {
                sceneUses.push_back({
                    atmosphereTransmittanceResource,
                    FrameGraphUsage::ShaderRead});
                sceneUses.push_back({
                    atmosphereSkyResource,
                    FrameGraphUsage::ShaderRead});
            }
            scenePass=graph.AddPass("scene",std::move(sceneUses));
            expectedOrder.push_back(scenePass);

            if (hdrSceneGraphEnabled) {
                compositePass = graph.AddPass("hdr-tone-map", {
                    {colorResource, FrameGraphUsage::ShaderRead},
                    {swapChainResource, FrameGraphUsage::ColorAttachmentWrite}}, {scenePass});
            } else {
                compositePass = graph.AddPass("composite-copy", {
                    {colorResource, FrameGraphUsage::CopySource},
                    {swapChainResource, FrameGraphUsage::CopyDestination}}, {scenePass});
            }
            expectedOrder.push_back(compositePass);

            std::string graphError;
            if (!graph.Compile(compiledGraph, graphError)) return Fail(graphError);
            if (compiledGraph.executionOrder!=expectedOrder)
                return Fail("FrameGraph produced an unexpected atmosphere/scene pass order");
        }
        cpuFrameGraphPrepNs = cpuProfileNsSince(cpuFrameGraphPrepStart);

        cpuPreCommandNs = cpuProfileNsSince(cpuPreCommandStart);
        const std::uint64_t cpuPreCommandAccountedNs =
            cpuWorldMeshPrepNs + cpuAtlasCollectNs +
            cpuVisibilityFeedbackNs + cpuHzbResourceNs +
            cpuHzbHarvestNs + cpuStreamingNs + cpuPageRequestNs +
            cpuDrawPlanNs + cpuRetireRasterNs + cpuHzbQueryPrepNs +
            cpuLodViewSetupNs + cpuAtlasUploadNs + cpuFrameGraphPrepNs;
        cpuPreCommandOtherNs =
            cpuPreCommandNs >= cpuPreCommandAccountedNs
                ? cpuPreCommandNs - cpuPreCommandAccountedNs
                : 0u;
        const auto cpuHzbQuerySubmitStart = cpuProfileNow();
        if (blackMeshHzb_ && !hzbQueriesThisFrame.empty()) {
            const rhi::CommandListHandle hzbQueryCommands =
                device->BeginCommandList();
            bool queryRecorded =
                static_cast<bool>(hzbQueryCommands);
            std::string hzbError;
            if (queryRecorded)
                queryRecorded =
                    blackMeshHzb_->RecordOcclusionQueries(
                        hzbQueryCommands,
                        hzbQueriesThisFrame,
                        true, hzbError);
            if (hzbQueryCommands)
                device->EndCommandList(hzbQueryCommands);
            const std::uint64_t querySerial =
                queryRecorded
                    ? device->Submit(hzbQueryCommands)
                    : 0u;
            if (querySerial != 0u) {
                pendingHzbQueryRefs_ =
                    std::move(hzbQueryRefsThisFrame);
                blackMeshHzbPendingQuerySerial_ = querySerial;
                blackMeshHzbPendingQueryEpoch_ =
                    currentBlackMeshSelectionEpoch;
            } else {
                ++blackMeshHzbFailureCount_;
                blackMeshHzbHistoryUsedThisFrame_ = false;
            }
        }
        cpuHzbQuerySubmitNs = cpuProfileNsSince(cpuHzbQuerySubmitStart);

        const auto cpuMainCommandStart = cpuProfileNow();
        const rhi::CommandListHandle commandList = device->BeginCommandList();
        if (!commandList) return Fail(device->LastError());
        const bool gpuTimingActive = device->SupportsGpuTimestamps() &&
            EnvAnsi("BLACK_ENGINE_DISABLE_GPU_TIMESTAMPS") != "1";
        const bool indirectDispatchEnabled =
            EnvAnsi("BLACK_ENGINE_DISABLE_INDIRECT_DISPATCH") != "1";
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
                if (indirectDispatchEnabled && dispatchArgsComputePipeline && gpuDrivenScene.dispatchArgsBuffer) {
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
                    !(indirectDispatchEnabled && dispatchArgsComputePipeline && gpuDrivenScene.dispatchArgsBuffer
                        ? device->DispatchIndirect(commandList, gpuDrivenScene.dispatchArgsBuffer, 0)
                        : device->Dispatch(commandList, (levelCapacity + 63u) / 64u, 1, 1)))
                    return Fail(device->LastError());
            }

            if (indirectDispatchEnabled && dispatchArgsComputePipeline && gpuDrivenScene.dispatchArgsBuffer) {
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
                !(indirectDispatchEnabled && dispatchArgsComputePipeline && gpuDrivenScene.dispatchArgsBuffer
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
        if (!activeAtlases.empty() &&
            EnvAnsi("BLACK_ENGINE_DISABLE_ATLAS_GPU_SELECTION") != "1") {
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
                    if (indirectDispatchEnabled && dispatchArgsComputePipeline && atlas->dispatchArgsBuffer) {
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
                        !(indirectDispatchEnabled && dispatchArgsComputePipeline && atlas->dispatchArgsBuffer
                            ? device->DispatchIndirect(commandList, atlas->dispatchArgsBuffer, 0)
                            : device->Dispatch(commandList, (levelCapacity + 63u) / 64u, 1, 1)))
                        return Fail(device->LastError());
                }
                if (indirectDispatchEnabled && dispatchArgsComputePipeline && atlas->dispatchArgsBuffer) {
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
                const auto pageRequestBindingIt =
                    streamingBindings_.find(
                        atlas->sharedGeometry->sourceMesh);
                if (pageRequestBindingIt !=
                        streamingBindings_.end()) {
                    auto& binding =
                        pageRequestBindingIt->second;
                    if (binding.pageRequestCaptureSlot !=
                            UINT32_MAX &&
                        binding.clusterToPageBuffer &&
                        binding.pageFlagsBuffer &&
                        binding.pageRequestsBuffer) {
                        const std::uint64_t pageTableBytes =
                            (static_cast<std::uint64_t>(
                                binding.clusterCount) + 2u +
                             binding.pageCount) *
                            sizeof(std::uint32_t);
                        const std::uint64_t pageFlagBytes =
                            static_cast<std::uint64_t>(
                                binding.pageCount) *
                            sizeof(std::uint32_t);
                        const std::uint64_t pageRequestBytes =
                            (static_cast<std::uint64_t>(
                                binding.pageCount) + 1u) *
                            sizeof(std::uint32_t);
                        if (!device->TransitionBuffer(
                                commandList,
                                atlas->selectedClustersBuffer,
                                rhi::BufferState::StorageRead) ||
                            !device->TransitionBuffer(
                                commandList,
                                binding.clusterToPageBuffer,
                                rhi::BufferState::StorageRead) ||
                            !device->TransitionBuffer(
                                commandList,
                                binding.pageFlagsBuffer,
                                rhi::BufferState::StorageReadWrite) ||
                            !device->TransitionBuffer(
                                commandList,
                                binding.pageRequestsBuffer,
                                rhi::BufferState::StorageReadWrite) ||
                            !device->BindComputePipeline(
                                commandList,
                                pageRequestComputePipeline) ||
                            !device->BindStorageBuffer(
                                commandList, 0,
                                atlas->selectedClustersBuffer,
                                0, selectedBytes) ||
                            !device->BindStorageBuffer(
                                commandList, 1,
                                binding.clusterToPageBuffer,
                                0, pageTableBytes) ||
                            !device->BindStorageBuffer(
                                commandList, 2,
                                binding.pageFlagsBuffer,
                                0, pageFlagBytes) ||
                            !device->BindStorageBuffer(
                                commandList, 3,
                                binding.pageRequestsBuffer,
                                0, pageRequestBytes) ||
                            !device->Dispatch(
                                commandList,
                                (atlas->clusterCount + 63u) / 64u,
                                1u, 1u))
                            return Fail(device->LastError());
                        binding.pageRequestDispatchedThisFrame =
                            true;
                    }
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
                    !(indirectDispatchEnabled && dispatchArgsComputePipeline && atlas->dispatchArgsBuffer
                        ? device->DispatchIndirect(commandList, atlas->dispatchArgsBuffer, 0)
                        : device->Dispatch(commandList, (atlas->clusterCount + 63u) / 64u, 1, 1)) ||
                    !device->TransitionBuffer(commandList, atlas->argsBuffer, rhi::BufferState::IndirectArgument) ||
                    !device->TransitionBuffer(commandList, atlas->drawCountBuffer, rhi::BufferState::IndirectArgument))
                    return Fail(device->LastError());
            }
            for (auto& [owner, binding] : streamingBindings_) {
                (void)owner;
                if (!binding.pageRequestDispatchedThisFrame ||
                    binding.pageRequestCaptureSlot == UINT32_MAX)
                    continue;
                const auto slotIndex =
                    binding.pageRequestCaptureSlot;
                auto& slot =
                    binding.pageRequestFeedback[slotIndex];
                const std::uint64_t requestBytes =
                    (static_cast<std::uint64_t>(
                        binding.pageCount) + 1u) *
                    sizeof(std::uint32_t);
                if (!device->TransitionBuffer(
                        commandList,
                        binding.pageRequestsBuffer,
                        rhi::BufferState::CopySource) ||
                    !device->TransitionBuffer(
                        commandList, slot.buffer,
                        rhi::BufferState::CopyDestination) ||
                    !device->CopyBuffer(
                        commandList,
                        binding.pageRequestsBuffer, 0u,
                        slot.buffer, 0u, requestBytes) ||
                    !device->TransitionBuffer(
                        commandList, slot.buffer,
                        rhi::BufferState::HostRead) ||
                    !device->TransitionBuffer(
                        commandList,
                        binding.pageRequestsBuffer,
                        rhi::BufferState::Undefined) ||
                    !device->TransitionBuffer(
                        commandList,
                        binding.pageFlagsBuffer,
                        rhi::BufferState::Undefined) ||
                    !device->TransitionBuffer(
                        commandList,
                        binding.clusterToPageBuffer,
                        rhi::BufferState::Undefined))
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
            if (atmosphereGpu_.frameEnabled) {
                graphResources[atmosphereTransmittanceResource.index]=
                    atmosphereGpu_.transmittance;
                graphResources[atmosphereTransmittanceDepthResource.index]=
                    atmosphereGpu_.transmittanceDepth;
                graphResources[atmosphereMultipleResource.index]=
                    atmosphereGpu_.multipleScattering;
                graphResources[atmosphereMultipleDepthResource.index]=
                    atmosphereGpu_.multipleScatteringDepth;
                graphResources[atmosphereSkyResource.index]=
                    atmosphereGpu_.skyView;
                graphResources[atmosphereSkyDepthResource.index]=
                    atmosphereGpu_.skyViewDepth;
            }
            graphExecution = std::make_unique<FrameGraphExecution>(
                *device, commandList, compiledGraph, std::move(graphResources));
        }
        if (atmosphereGpu_.frameEnabled) {
            if (!graphExecution)
                return Fail(
                    "Black-Horizon atmosphere has no FrameGraph execution");
            const math::Mat4 identity=math::Identity();
            const float atmosphereClear[4]={0,0,0,1};
            std::string graphError;

            if (atmosphereGpu_.transmittanceDirty) {
                if (!graphExecution->BeginPass(
                        atmosphereTransmittancePass,graphError))
                    return Fail(graphError);
                if (!device->BeginTextureRenderPass(
                        commandList,
                        atmosphereGpu_.transmittance,
                        atmosphereGpu_.transmittanceDepth,
                        atmosphereClear))
                    return Fail(device->LastError());
                device->SetViewport(
                    commandList,
                    horizon::kAtmosphereTransmittanceLutWidthV1,
                    horizon::kAtmosphereTransmittanceLutHeightV1);
                device->SetPipeline(
                    commandList,atmosphereGpu_.transmittancePipeline);
                device->SetPushConstants(
                    commandList,identity.values.data(),64);
                if (!device->BindGraphicsUniformBufferV1(
                        commandList,10u,
                        atmosphereGpu_.activeAtmosphereUniform))
                    return Fail(device->LastError());
                device->BindVertexBuffer(
                    commandList,
                    atmosphereGpu_.activeFullscreenVertices,
                    sizeof(MeshVertex));
                device->BindIndexBuffer(
                    commandList,atmosphereGpu_.indices);
                device->DrawIndexed(commandList,3);
                device->EndRenderPass(commandList);
                if (!graphExecution->EndPass(
                        atmosphereTransmittancePass,graphError))
                    return Fail(graphError);
                atmosphereGpu_.transmittanceAtmosphereRevision=
                    renderedAtmosphereRevision;
                ++atmosphereGpu_.transmittanceBuilds;
            }

            if (atmosphereGpu_.multipleScatteringDirty) {
                if (!graphExecution->BeginPass(
                        atmosphereMultiplePass,graphError))
                    return Fail(graphError);
                if (!device->BeginTextureRenderPass(
                        commandList,
                        atmosphereGpu_.multipleScattering,
                        atmosphereGpu_.multipleScatteringDepth,
                        atmosphereClear))
                    return Fail(device->LastError());
                device->SetViewport(
                    commandList,
                    horizon::kAtmosphereMultipleScatteringLutWidthV1,
                    horizon::kAtmosphereMultipleScatteringLutHeightV1);
                device->SetPipeline(
                    commandList,atmosphereGpu_.multipleScatteringPipeline);
                device->SetPushConstants(
                    commandList,identity.values.data(),64);
                if (!device->BindGraphicsUniformBufferV1(
                        commandList,10u,
                        atmosphereGpu_.activeAtmosphereUniform) ||
                    !device->BindGraphicsTexture2DV1(
                        commandList,11u,
                        atmosphereGpu_.transmittance))
                    return Fail(device->LastError());
                device->BindVertexBuffer(
                    commandList,
                    atmosphereGpu_.activeFullscreenVertices,
                    sizeof(MeshVertex));
                device->BindIndexBuffer(
                    commandList,atmosphereGpu_.indices);
                device->DrawIndexed(commandList,3);
                device->EndRenderPass(commandList);
                if (!graphExecution->EndPass(
                        atmosphereMultiplePass,graphError))
                    return Fail(graphError);
                atmosphereGpu_.multipleAtmosphereRevision=
                    renderedAtmosphereRevision;
                ++atmosphereGpu_.multipleScatteringBuilds;
            }

            if (atmosphereGpu_.skyViewDirty) {
                if (!graphExecution->BeginPass(
                        atmosphereSkyPass,graphError))
                    return Fail(graphError);
                if (!device->BeginTextureRenderPass(
                        commandList,
                        atmosphereGpu_.skyView,
                        atmosphereGpu_.skyViewDepth,
                        atmosphereClear))
                    return Fail(device->LastError());
                device->SetViewport(
                    commandList,
                    horizon::kAtmosphereSkyViewLutWidthV1,
                    horizon::kAtmosphereSkyViewLutHeightV1);
                device->SetPipeline(
                    commandList,atmosphereGpu_.skyViewPipeline);
                device->SetPushConstants(
                    commandList,identity.values.data(),64);
                if (!device->BindGraphicsUniformBufferV1(
                        commandList,9u,activeSceneLightingBuffer_) ||
                    !device->BindGraphicsUniformBufferV1(
                        commandList,10u,
                        atmosphereGpu_.activeAtmosphereUniform) ||
                    !device->BindGraphicsTexture2DV1(
                        commandList,11u,
                        atmosphereGpu_.transmittance) ||
                    !device->BindGraphicsTexture2DV1(
                        commandList,12u,
                        atmosphereGpu_.multipleScattering))
                    return Fail(device->LastError());
                device->BindVertexBuffer(
                    commandList,
                    atmosphereGpu_.activeFullscreenVertices,
                    sizeof(MeshVertex));
                device->BindIndexBuffer(
                    commandList,atmosphereGpu_.indices);
                device->DrawIndexed(commandList,3);
                device->EndRenderPass(commandList);
                if (!graphExecution->EndPass(
                        atmosphereSkyPass,graphError))
                    return Fail(graphError);
                atmosphereGpu_.skyAtmosphereRevision=
                    renderedAtmosphereRevision;
                atmosphereGpu_.skyLightingRevision=
                    renderedLightingRevision;
                atmosphereGpu_.skyCameraAltitudeMeters=
                    atmosphereGpu_.activeCameraAltitudeMeters;
                ++atmosphereGpu_.skyViewBuilds;
            }
        }
        const float clearColor[4] = {0.025f, 0.035f, 0.055f, 1.0f};
        if ((device->BackendName() == "Direct3D 12" ||
             device->Api() == rhi::Api::Vulkan) &&
            !device->TransitionTexture(
                commandList, depth,
                rhi::TextureState::DepthAttachment))
            return Fail(device->LastError());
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
        if (atmosphereGpu_.frameEnabled) {
            const math::Mat4 identity=math::Identity();
            device->SetPipeline(
                commandList,atmosphereGpu_.backgroundPipeline);
            device->SetPushConstants(
                commandList,identity.values.data(),64);
            if (!device->BindGraphicsUniformBufferV1(
                    commandList,9u,activeSceneLightingBuffer_) ||
                !device->BindGraphicsUniformBufferV1(
                    commandList,10u,
                    atmosphereGpu_.activeAtmosphereUniform) ||
                !device->BindGraphicsTexture2DV1(
                    commandList,11u,
                    atmosphereGpu_.transmittance) ||
                !device->BindGraphicsTexture2DV1(
                    commandList,13u,atmosphereGpu_.skyView))
                return Fail(device->LastError());
            device->BindVertexBuffer(
                commandList,
                atmosphereGpu_.activeFullscreenVertices,
                sizeof(MeshVertex));
            device->BindIndexBuffer(
                commandList,atmosphereGpu_.indices);
            device->DrawIndexed(commandList,3);
        }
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
        const bool canHardwareInstance = !blackHorizonClassicEnabled && batchCount > 1 &&
            rhi::HasFeature(rhi::TierFeatures(device->CapabilityTier()), rhi::Feature::Instancing) &&
            device->SupportsInstanceStream() && device->SupportsBufferUpdates() &&
            device->SupportsCompletionWait();

        const auto drawAtlasOrStreamed =
            [&](BatchLodAtlas* atlas) -> bool {
                device->BindInstanceBuffer(commandList, {}, 0);
                const math::Mat4 atlasWvp =
                    math::Multiply(atlas->world, viewProjection);
                device->SetPushConstants(
                    commandList, atlasWvp.values.data(), 64);

                const bool useStreamed =
                    atlas->streamedDrawReady &&
                    (atlas->streamedDrawPinnedFallback ||
                     atlas->streamedDrawEpoch ==
                        currentBlackMeshSelectionEpoch);
                if (useStreamed) {
                    if (atlas->streamedDrawClusters == 0u)
                        return true;
                    if (!atlas->streamedArgsBuffer ||
                        !device->TransitionBuffer(
                            commandList, atlas->streamedArgsBuffer,
                            rhi::BufferState::IndirectArgument))
                        return false;

                    std::uint64_t argumentOffset = 0u;
                    for (const auto& page : atlas->streamedDrawPlan) {
                        const auto count = static_cast<std::uint32_t>(
                            page.arguments.size());
                        if (count == 0u) continue;
                        device->BindVertexBuffer(
                            commandList, page.vertices,
                            sizeof(MeshVertex));
                        device->BindIndexBuffer(
                            commandList, page.indices);
                        if (!device->DrawIndexedIndirect(
                                commandList,
                                atlas->streamedArgsBuffer,
                                argumentOffset,
                                count,
                                sizeof(rhi::DrawIndexedIndirectArgs)))
                            return false;
                        argumentOffset +=
                            static_cast<std::uint64_t>(count) *
                            sizeof(rhi::DrawIndexedIndirectArgs);
                        ++gpuIndirectDrawCalls_;
                        instancesSubmitted_ += count;
                    }
                    return true;
                }

                device->BindVertexBuffer(
                    commandList, atlas->vertices,
                    sizeof(MeshVertex));
                device->BindIndexBuffer(
                    commandList, atlas->indices);
                if (!device->TransitionBuffer(
                        commandList, atlas->drawCountBuffer,
                        rhi::BufferState::IndirectArgument) ||
                    !device->DrawIndexedIndirectCount(
                        commandList, atlas->argsBuffer, 0,
                        atlas->drawCountBuffer, 0,
                        atlas->clusterCount,
                        sizeof(rhi::DrawIndexedIndirectArgs)))
                    return false;
                ++gpuIndirectDrawCalls_;
                instancesSubmitted_ += atlas->lastSelectedClusters;
                return true;
            };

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
            // Atlas entities atomically choose the streamed page plan only
            // when its completed feedback epoch still matches this frame.
            // Otherwise the monolithic atlas remains the exact fallback.
            for (BatchLodAtlas* atlas : activeAtlases)
                if (!drawAtlasOrStreamed(atlas))
                    return Fail(device->LastError());
        } else if (!activeAtlases.empty()) {
            // Atlas-only scene: no world-mesh geometry; the atlas indirect
            // draws are the only submissions. Timestamp scopes are frame-wide:
            // one IndirectDraw pair covers every atlas draw in this frame.
            if (gpuTimingActive &&
                !device->BeginGpuTimestamp(commandList, rhi::GpuTimestampScope::IndirectDraw))
                return Fail(device->LastError());
            const auto indirectRecordBegin = std::chrono::steady_clock::now();
            for (BatchLodAtlas* atlas : activeAtlases)
                if (!drawAtlasOrStreamed(atlas))
                    return Fail(device->LastError());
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

            classicDrawOrder_.clear();
            transparentDrawOrder_.clear();
            if (classicDrawOrder_.capacity()<geometryBatches.size())
                classicDrawOrder_.reserve(geometryBatches.size());
            if (transparentDrawOrder_.capacity()<geometryBatches.size())
                transparentDrawOrder_.reserve(geometryBatches.size());
            for (std::size_t batchIndex=0;
                 batchIndex<geometryBatches.size();++batchIndex) {
                const auto& candidate=geometryBatches[batchIndex];
                if (!candidate.activeMesh.vertices) continue;
                const bool transparentClassicMaterial=
                    candidate.materialAlphaMode==horizon::AlphaModeV1::Blend &&
                    candidate.sourceMesh && candidate.sourceMesh->material &&
                    !candidate.atlasDriven && !candidate.blackMeshLodEnabled;
                if (transparentClassicMaterial)
                    transparentDrawOrder_.push_back(batchIndex);
                else
                    classicDrawOrder_.push_back(batchIndex);
            }
            const auto viewDepth=[&](std::size_t batchIndex) {
                const auto& candidate=geometryBatches[batchIndex];
                const auto worldCenter=math::TransformPoint(
                    candidate.materialSortCenterLocal,candidate.world);
                return math::TransformPoint(worldCenter,view).z;
            };
            std::stable_sort(
                transparentDrawOrder_.begin(),transparentDrawOrder_.end(),
                [&](std::size_t left,std::size_t right) {
                    const float leftZ=viewDepth(left);
                    const float rightZ=viewDepth(right);
                    const bool leftFinite=std::isfinite(leftZ);
                    const bool rightFinite=std::isfinite(rightZ);
                    if (leftFinite!=rightFinite) return leftFinite;
                    if (leftFinite && rightFinite &&
                        std::abs(leftZ-rightZ)>1.0e-6f)
                        // Right-handed view: farther objects have a more
                        // negative view-space Z. Draw them first.
                        return leftZ<rightZ;
                    return left<right;
                });
            classicDrawOrder_.insert(
                classicDrawOrder_.end(),transparentDrawOrder_.begin(),
                transparentDrawOrder_.end());

            for (const std::size_t batchIndex : classicDrawOrder_) {
                const auto& batch=geometryBatches[batchIndex];
                const math::Mat4 worldViewProjection = math::Multiply(batch.world, viewProjection);
                // BH-001D/H1.0B preview: classic draws only. Atlas and
                // Black-Mesh LOD representations keep the established fallback.
                const bool litDraw = blackHorizonClassicEnabled && litPipeline &&
                    batch.activeMesh.normals && !batch.atlasDriven;
                const double wa=batch.world.at(0,0);
                const double wb=batch.world.at(0,1);
                const double wc=batch.world.at(0,2);
                const double wd=batch.world.at(1,0);
                const double we=batch.world.at(1,1);
                const double wf=batch.world.at(1,2);
                const double wg=batch.world.at(2,0);
                const double wh=batch.world.at(2,1);
                const double wi=batch.world.at(2,2);
                const double worldDet=
                    wa*(we*wi-wf*wh)-wb*(wd*wi-wf*wg)+
                    wc*(wd*wh-we*wg);
                const std::size_t rasterParity=
                    std::isfinite(worldDet) && worldDet<0.0 ? 1u : 0u;
                const rhi::PipelineHandle texturedPipeline =
                    batch.materialTexturedPipelines[rasterParity];
                const rhi::PipelineHandle normalMappedPipeline =
                    batch.materialNormalMappedPipelines[rasterParity];
                const rhi::PipelineHandle emissivePipeline =
                    batch.materialEmissivePipelines[rasterParity];
                const rhi::PipelineHandle emissiveNormalMappedPipeline =
                    batch.materialEmissiveNormalMappedPipelines[rasterParity];
                const bool emissiveNormalMappedDraw =
                    litDraw && emissiveNormalMappedPipeline &&
                    batch.emissiveNormalMappedMaterialReady &&
                    batch.activeMesh.texcoords0 && batch.activeMesh.tangents &&
                    !batch.blackMeshLodEnabled;
                const bool emissiveDraw = litDraw && emissivePipeline &&
                    batch.emissiveMaterialReady && batch.activeMesh.texcoords0 &&
                    !batch.blackMeshLodEnabled;
                const bool normalMappedDraw = litDraw && normalMappedPipeline &&
                    batch.normalMappedMaterialReady && batch.activeMesh.texcoords0 &&
                    batch.activeMesh.tangents && !batch.blackMeshLodEnabled;
                const bool texturedDraw = litDraw && texturedPipeline &&
                    batch.texturedMaterialReady && batch.activeMesh.texcoords0 &&
                    !batch.blackMeshLodEnabled;
                if (emissiveNormalMappedDraw) {
                    horizon::GpuTangentFrameV1 gpuFrame{};
                    if (horizon::PackTangentFrameV1(batch.world,gpuFrame)) {
                        ++blackHorizonLitDrawCalls_;
                        device->SetPipeline(
                            commandList,emissiveNormalMappedPipeline);
                        device->SetPushConstants(
                            commandList,worldViewProjection.values.data(),64);
                        if (!device->SetTangentFrameV1(
                                commandList,&gpuFrame,sizeof(gpuFrame)) ||
                            !device->BindNormalBuffer(
                                commandList,batch.activeMesh.normals,sizeof(MeshNormal)) ||
                            !device->BindTexcoordBufferV1(
                                commandList,batch.activeMesh.texcoords0,sizeof(MeshTexcoord)) ||
                            !device->BindTangentBufferV1(
                                commandList,batch.activeMesh.tangents,sizeof(MeshTangent)) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,3,batch.materialBaseColor) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,4,batch.materialMetallicRoughness) ||
                            !device->BindGraphicsUniformBufferV1(
                                commandList,5,batch.materialParameters) ||
                            !device->BindGraphicsUniformBufferV1(
                                commandList,9,activeSceneLightingBuffer_) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,6,batch.materialNormal) ||
                            !device->BindGraphicsCubeV1(
                                commandList,7,blackHorizonFallbackEnvironment) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,8,batch.materialEmissive))
                            return Fail(
                                "Black-Horizon emissive normal-map draw binding: " +
                                device->LastError());
                    } else {
                        device->SetPipeline(commandList,pipeline);
                        device->SetPushConstants(
                            commandList,worldViewProjection.values.data(),64);
                    }
                } else if (emissiveDraw) {
                    horizon::GpuNormalMatrixV1 gpuNormal{};
                    if (horizon::PackNormalMatrixV1(batch.world,gpuNormal)) {
                        ++blackHorizonLitDrawCalls_;
                        device->SetPipeline(commandList,emissivePipeline);
                        device->SetPushConstants(
                            commandList,worldViewProjection.values.data(),64);
                        if (!device->SetNormalMatrixV1(
                                commandList,&gpuNormal,sizeof(gpuNormal)) ||
                            !device->BindNormalBuffer(
                                commandList,batch.activeMesh.normals,sizeof(MeshNormal)) ||
                            !device->BindTexcoordBufferV1(
                                commandList,batch.activeMesh.texcoords0,sizeof(MeshTexcoord)) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,3,batch.materialBaseColor) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,4,batch.materialMetallicRoughness) ||
                            !device->BindGraphicsUniformBufferV1(
                                commandList,5,batch.materialParameters) ||
                            !device->BindGraphicsUniformBufferV1(
                                commandList,9,activeSceneLightingBuffer_) ||
                            !device->BindGraphicsCubeV1(
                                commandList,7,blackHorizonFallbackEnvironment) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,8,batch.materialEmissive))
                            return Fail(
                                "Black-Horizon emissive textured draw binding: " +
                                device->LastError());
                    } else {
                        device->SetPipeline(commandList,pipeline);
                        device->SetPushConstants(
                            commandList,worldViewProjection.values.data(),64);
                    }
                } else if (normalMappedDraw) {
                    horizon::GpuTangentFrameV1 gpuFrame{};
                    if (horizon::PackTangentFrameV1(batch.world,gpuFrame)) {
                        ++blackHorizonLitDrawCalls_;
                        device->SetPipeline(commandList,normalMappedPipeline);
                        device->SetPushConstants(
                            commandList,worldViewProjection.values.data(),64);
                        if (!device->SetTangentFrameV1(
                                commandList,&gpuFrame,sizeof(gpuFrame)) ||
                            !device->BindNormalBuffer(
                                commandList,batch.activeMesh.normals,sizeof(MeshNormal)) ||
                            !device->BindTexcoordBufferV1(
                                commandList,batch.activeMesh.texcoords0,sizeof(MeshTexcoord)) ||
                            !device->BindTangentBufferV1(
                                commandList,batch.activeMesh.tangents,sizeof(MeshTangent)) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,3,batch.materialBaseColor) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,4,batch.materialMetallicRoughness) ||
                            !device->BindGraphicsUniformBufferV1(
                                commandList,5,batch.materialParameters) ||
                            !device->BindGraphicsUniformBufferV1(
                                commandList,9,activeSceneLightingBuffer_) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,6,batch.materialNormal) ||
                            !device->BindGraphicsCubeV1(
                                commandList,7,blackHorizonFallbackEnvironment))
                            return Fail(
                                "Black-Horizon normal-mapped draw binding: " +
                                device->LastError());
                    } else {
                        device->SetPipeline(commandList,pipeline);
                        device->SetPushConstants(
                            commandList,worldViewProjection.values.data(),64);
                    }
                } else if (texturedDraw) {
                    horizon::GpuNormalMatrixV1 gpuNormal{};
                    if (horizon::PackNormalMatrixV1(batch.world, gpuNormal)) {
                        ++blackHorizonLitDrawCalls_;
                        device->SetPipeline(commandList, texturedPipeline);
                        device->SetPushConstants(
                            commandList, worldViewProjection.values.data(), 64);
                        if (!device->SetNormalMatrixV1(
                                commandList,&gpuNormal,sizeof(gpuNormal)) ||
                            !device->BindNormalBuffer(
                                commandList,batch.activeMesh.normals,sizeof(MeshNormal)) ||
                            !device->BindTexcoordBufferV1(
                                commandList,batch.activeMesh.texcoords0,sizeof(MeshTexcoord)) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,3,batch.materialBaseColor) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,4,batch.materialMetallicRoughness) ||
                            !device->BindGraphicsUniformBufferV1(
                                commandList,5,batch.materialParameters) ||
                            !device->BindGraphicsUniformBufferV1(
                                commandList,9,activeSceneLightingBuffer_) ||
                            !device->BindGraphicsCubeV1(
                                commandList,7,blackHorizonFallbackEnvironment))
                            return Fail("Black-Horizon textured draw binding: " +
                                        device->LastError());
                    } else {
                        device->SetPipeline(commandList, pipeline);
                        device->SetPushConstants(
                            commandList, worldViewProjection.values.data(), 64);
                    }
                } else if (litDraw) {
                    const auto& light=activeDirectionalLight_;
                    const auto& environment=activeSceneLighting_.environment;
                    horizon::GpuDirectionalLightingV1 gpuLight{};
                    horizon::GpuNormalMatrixV1 gpuNormal{};
                    horizon::Surface material{};
                    material.baseColor = {1.0f, 1.0f, 1.0f};
                    material.roughness = batch.activeCpuMesh
                        ? batch.activeCpuMesh->pbrRoughness : 0.78f;
                    material.metallic = batch.activeCpuMesh
                        ? batch.activeCpuMesh->pbrMetallic : 0.0f;
                    horizon::GpuMaterialV1 gpuMaterial{};
                    const bool valid = horizon::PackDirectionalLightingV1(
                        light,environment,activeSceneLighting_.sun.enabled,
                        gpuLight) &&
                        horizon::PackNormalMatrixV1(batch.world, gpuNormal) &&
                        horizon::PackMaterialV1(material, {0,0,1}, gpuMaterial);
                    if (valid) {
                        ++blackHorizonLitDrawCalls_;
                        device->SetPipeline(commandList, litPipeline);
                        device->SetPushConstants(
                            commandList, worldViewProjection.values.data(), 64);
                        if (!device->SetDirectionalLightingV1(
                                commandList,&gpuLight,sizeof(gpuLight)) ||
                            !device->SetNormalMatrixV1(
                                commandList,&gpuNormal,sizeof(gpuNormal)) ||
                            !device->SetMaterialV1(
                                commandList,&gpuMaterial,sizeof(gpuMaterial)) ||
                            !device->BindNormalBuffer(
                                commandList,batch.activeMesh.normals,sizeof(MeshNormal)))
                            return Fail("Black-Horizon classic draw binding: " +
                                        device->LastError());
                    } else {
                        device->SetPipeline(commandList, pipeline);
                        device->SetPushConstants(
                            commandList, worldViewProjection.values.data(), 64);
                    }
                } else {
                    device->SetPipeline(commandList, pipeline);
                    device->SetPushConstants(
                        commandList, worldViewProjection.values.data(), 64);
                }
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
            if (hdrSceneGraphEnabled) {
                const float black[4] = {0.0f,0.0f,0.0f,1.0f};
                if (!device->BeginRenderPass(commandList,swapChain,depth,black))
                    return Fail("HDR composite swap-chain pass: " + device->LastError());
                device->SetViewport(commandList,width,height);
                device->SetPipeline(commandList,hdrCompositePipeline);
                const auto identity = math::Identity();
                device->SetPushConstants(commandList,identity.values.data(),64);
                device->BindVertexBuffer(
                    commandList,hdrCompositeVertices,sizeof(MeshVertex));
                device->BindIndexBuffer(commandList,hdrCompositeIndices);
                if (!device->BindSampledColorTextureV1(commandList,frameColor))
                    return Fail("HDR scene texture binding: " + device->LastError());
                device->DrawIndexed(commandList,3);
                device->EndRenderPass(commandList);
            } else {
                if (!device->CopyTextureToSwapChain(commandList, frameColor, swapChain))
                    return Fail(device->LastError());
            }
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
            if (atlas->streamedArgsBuffer &&
                !device->TransitionBuffer(
                    commandList, atlas->streamedArgsBuffer,
                    rhi::BufferState::Undefined))
                return Fail(device->LastError());
            const bool feedbackCapture =
                atlas->visibilityFeedbackCaptureSlot != UINT32_MAX;
            if (atlasValidate || feedbackCapture) {
                if (!device->TransitionBuffer(
                        commandList, atlas->selectedClustersBuffer,
                        rhi::BufferState::CopySource))
                    return Fail(device->LastError());

                const std::uint64_t selectedBytes =
                    (static_cast<std::uint64_t>(atlas->clusterCount) + 1u) *
                    sizeof(std::uint32_t);
                if (atlasValidate) {
                    // The oracle buffer is HostRead after its previous use.
                    if (!device->TransitionBuffer(
                            commandList, atlas->readbackBuffer,
                            rhi::BufferState::CopyDestination) ||
                        !device->CopyBuffer(
                            commandList, atlas->selectedClustersBuffer, 0,
                            atlas->readbackBuffer, 0, selectedBytes) ||
                        !device->TransitionBuffer(
                            commandList, atlas->readbackBuffer,
                            rhi::BufferState::HostRead))
                        return Fail(device->LastError());
                }
                if (feedbackCapture) {
                    auto& slot = atlas->visibilityFeedback[
                        atlas->visibilityFeedbackCaptureSlot];
                    if (!device->TransitionBuffer(
                            commandList, slot.buffer,
                            rhi::BufferState::CopyDestination) ||
                        !device->CopyBuffer(
                            commandList, atlas->selectedClustersBuffer, 0,
                            slot.buffer, 0, selectedBytes) ||
                        !device->TransitionBuffer(
                            commandList, slot.buffer,
                            rhi::BufferState::HostRead))
                        return Fail(device->LastError());
                }
                if (!device->TransitionBuffer(
                        commandList, atlas->selectedClustersBuffer,
                        rhi::BufferState::Undefined))
                    return Fail(device->LastError());
            } else if (!device->TransitionBuffer(
                           commandList, atlas->selectedClustersBuffer,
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
        if (activeSceneLightingBuffer_) {
            sceneLightingRingFenceValues_[sceneLightingRingCursor_]=fence;
            sceneLightingRingCursor_=
                (sceneLightingRingCursor_+1u)%kSceneLightingRingSlots;
        }
        if (atmosphereGpu_.frameEnabled) {
            atmosphereGpu_.fences[atmosphereGpu_.ringCursor]=fence;
            atmosphereGpu_.ringCursor=
                (atmosphereGpu_.ringCursor+1u)%
                AtmosphereGpuState::kRingSlots;
        }
        cpuMainCommandNs = cpuProfileNsSince(cpuMainCommandStart);
        const auto cpuPostSubmitStart = cpuProfileNow();
        for (BatchLodAtlas* atlas : activeAtlases) {
            if (atlas->visibilityFeedbackCaptureSlot == UINT32_MAX) continue;
            auto& slot = atlas->visibilityFeedback[
                atlas->visibilityFeedbackCaptureSlot];
            slot.submissionSerial = fence;
            slot.pending = true;
            atlas->visibilityFeedbackCaptureSlot = UINT32_MAX;
        }
        for (auto& [owner, binding] : streamingBindings_) {
            (void)owner;
            if (!binding.pageRequestDispatchedThisFrame ||
                binding.pageRequestCaptureSlot == UINT32_MAX)
                continue;
            auto& slot = binding.pageRequestFeedback[
                binding.pageRequestCaptureSlot];
            slot.submissionSerial = fence;
            slot.pending = true;
            binding.pageRequestCaptureSlot = UINT32_MAX;
            binding.pageRequestDispatchedThisFrame = false;
        }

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
                std::vector<std::uint8_t> seen(
                    atlas.sharedGeometry->sourceTriangleCount, 0u);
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
        if (verificationReadbackEnabled) {
            verificationPixels.clear();
            if (device->SupportsCompletionWait() &&
                !device->WaitForValue(fence))
                return Fail(device->LastError());
            if (!device->ReadSwapChainPixels(
                    swapChain, 0u, 0u, width, height,
                    verificationPixels))
                return Fail(device->LastError());
        }
        const bool presented = device->Present(swapChain);
        submittedFramePresentGuard.active = false;
        if (!presented) return Fail(device->LastError());
        cpuPostSubmitNs = cpuProfileNsSince(cpuPostSubmitStart);
        const auto cpuHzbBuildStart = cpuProfileNow();

        // Build the next temporal HZB after the current frame submission. This
        // is deliberately isolated in its own queue submission: any HZB issue
        // fails open and can never poison the visible render frame.
#if !defined(BLACK_PLATFORM_WASM)
        if (EnvAnsi("BLACK_ENGINE_HZB_DEFER_INIT_AFTER_PRESENT") == "1" &&
            !blackMeshHzb_ && !activeAtlases.empty() &&
            !streamingBindings_.empty() &&
            EnvAnsi("BLACK_ENGINE_DISABLE_BLACK_MESH_HZB") != "1")
            (void)EnsureBlackMeshHzbResources();
        if (EnvAnsi("BLACK_ENGINE_HZB_WAIT_BEFORE_BUILD") == "1" &&
            device->SupportsCompletionWait() &&
            !device->WaitForValue(fence))
            return Fail(device->LastError());
#endif
        if (blackMeshHzb_ && blackMeshHzb_->Valid() &&
            !activeAtlases.empty() && !streamingBindings_.empty()) {
            const rhi::CommandListHandle hzbBuildCommands =
                device->BeginCommandList();
            bool hzbBuildRecorded =
                static_cast<bool>(hzbBuildCommands);
            std::string hzbError;
            if (hzbBuildRecorded)
                hzbBuildRecorded = blackMeshHzb_->RecordBuild(
                    hzbBuildCommands, depth, false, hzbError);
            if (hzbBuildCommands)
                device->EndCommandList(hzbBuildCommands);
            const std::uint64_t hzbSerial =
                hzbBuildRecorded
                    ? device->Submit(hzbBuildCommands)
                    : 0u;
            if (hzbSerial != 0u) {
                blackMeshHzbHistoryValid_ = true;
                blackMeshHzbHistoryEpoch_ =
                    currentBlackMeshSelectionEpoch;
                blackMeshHzbHistorySerial_ = hzbSerial;
            } else {
                ++blackMeshHzbFailureCount_;
                InvalidateBlackMeshHzbHistory();
            }
        } else {
            InvalidateBlackMeshHzbHistory();
        }
        cpuHzbBuildNs = cpuProfileNsSince(cpuHzbBuildStart);
        const auto cpuDiagnosticsStart = cpuProfileNow();

        frameDiagnostics_.frameSerial = ++frameSerial_;
        frameDiagnostics_.directDrawCalls = directDrawCalls_;
        frameDiagnostics_.blackHorizonClassicEnabled = blackHorizonClassicEnabled;
        frameDiagnostics_.blackHorizonLitDrawCalls = blackHorizonLitDrawCalls_;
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
        frameDiagnostics_.blackMeshVisibilityFeedbackClusters = 0;
        frameDiagnostics_.blackMeshVisibilityFeedbackSerial = 0;
        frameDiagnostics_.blackMeshVisibilityFeedbackDroppedFrames = 0;
        frameDiagnostics_.blackMeshVisibilityFeedbackAvailable = false;
        for (const BatchLodAtlas* atlas : activeAtlases) {
            frameDiagnostics_.blackMeshLodAtlasClusters += atlas->clusterCount;
            frameDiagnostics_.blackMeshLodSelectedClusters +=
                atlasAllValidated ? atlas->lastSelectedClusters : 0;
            frameDiagnostics_.blackMeshVisibilityFeedbackClusters +=
                static_cast<std::uint32_t>(
                    atlas->latestVisibilityClusters.size());
            frameDiagnostics_.blackMeshVisibilityFeedbackSerial =
                (std::max)(frameDiagnostics_.blackMeshVisibilityFeedbackSerial,
                           atlas->latestVisibilitySerial);
            frameDiagnostics_.blackMeshVisibilityFeedbackDroppedFrames +=
                atlas->visibilityFeedbackDroppedFrames;
            frameDiagnostics_.blackMeshVisibilityFeedbackAvailable |=
                atlas->latestVisibilitySerial != 0u;
        }
        frameDiagnostics_.blackMeshStreamingEnabled = !streamingBindings_.empty();
        frameDiagnostics_.blackMeshStreamingFallbackReady =
            !streamingBindings_.empty();
        frameDiagnostics_.blackMeshStreamingCpuReadyPages = 0u;
        frameDiagnostics_.blackMeshStreamingGpuReadyPages = 0u;
        frameDiagnostics_.blackMeshStreamingDemandClusters = 0u;
        frameDiagnostics_.blackMeshStreamingReadyDemandClusters = 0u;
        frameDiagnostics_.blackMeshStreamingGpuResidentBytes = 0u;
        frameDiagnostics_.blackMeshStreamingFailureCount = 0u;
        frameDiagnostics_.blackMeshStreamingDrawEntities = 0u;
        frameDiagnostics_.blackMeshStreamingDrawPageBatches = 0u;
        frameDiagnostics_.blackMeshStreamingDrawClusters = 0u;
        frameDiagnostics_.blackMeshStreamingPinnedFallbackDrawEntities = 0u;
        frameDiagnostics_.blackMeshStreamingPinnedFallbackDrawClusters = 0u;
        frameDiagnostics_.blackMeshStreamingAtlasFallbackEntities = 0u;
        frameDiagnostics_.blackMeshStreamingSelectionEpoch =
            currentBlackMeshSelectionEpoch;
        frameDiagnostics_.blackMeshStreamingRetiredAtlasRasterBytes =
            blackMeshLodRetiredRasterBytes_;
        frameDiagnostics_.blackMeshGpuPageRequestPages = 0u;
        frameDiagnostics_.blackMeshGpuPageRequestDroppedFrames = 0u;
        frameDiagnostics_.blackMeshGpuPageRequestSerial = 0u;
        frameDiagnostics_.blackMeshGpuPageRequestBufferBytes = 0u;
        frameDiagnostics_.blackMeshGpuPageRequestAvailable = false;
        frameDiagnostics_.blackMeshRefinementPrefetchPages = 0u;
        frameDiagnostics_.blackMeshRefinementPrefetchRequests = 0u;
        for (const auto& [owner, binding] : streamingBindings_) {
            (void)owner;
            if (!binding.runtime) continue;
            frameDiagnostics_.blackMeshStreamingFallbackReady &=
                binding.runtime->FallbackReady();
            frameDiagnostics_.blackMeshStreamingCpuReadyPages +=
                binding.runtime->CpuReadyPages();
            frameDiagnostics_.blackMeshStreamingGpuReadyPages +=
                binding.runtime->GpuReadyPages();
            frameDiagnostics_.blackMeshStreamingDemandClusters +=
                static_cast<std::uint32_t>(binding.demandClusters.size());
            for (const auto clusterId : binding.demandClusters)
                if (binding.runtime->IsClusterReady(clusterId))
                    ++frameDiagnostics_.blackMeshStreamingReadyDemandClusters;
            frameDiagnostics_.blackMeshStreamingGpuResidentBytes +=
                binding.runtime->GpuResidentBytes();
            frameDiagnostics_.blackMeshStreamingFailureCount +=
                binding.runtime->FailureCount() +
                binding.rendererFailureCount;
            frameDiagnostics_.blackMeshGpuPageRequestPages +=
                static_cast<std::uint32_t>(
                    binding.latestGpuPageRequests.size());
            frameDiagnostics_.blackMeshGpuPageRequestDroppedFrames +=
                binding.pageRequestDroppedFrames;
            frameDiagnostics_.blackMeshGpuPageRequestSerial =
                (std::max)(frameDiagnostics_.blackMeshGpuPageRequestSerial,
                           binding.latestGpuPageRequestSerial);
            frameDiagnostics_.blackMeshGpuPageRequestBufferBytes +=
                binding.pageRequestGpuBytes;
            frameDiagnostics_.blackMeshGpuPageRequestAvailable |=
                binding.latestGpuPageRequestSerial != 0u;
            frameDiagnostics_.blackMeshRefinementPrefetchPages +=
                static_cast<std::uint32_t>(
                    binding.latestRefinementPrefetchPages.size());
            frameDiagnostics_.blackMeshRefinementPrefetchRequests +=
                binding.runtime->RefinementPrefetchRequestCount();
        }
        for (const auto& batch : geometryBatches) {
            if (!batch.atlasDriven || !batch.lodAtlas ||
                !batch.lodAtlas->ready ||
                streamingBindings_.find(batch.sourceMesh) ==
                    streamingBindings_.end())
                continue;
            const auto& atlas = *batch.lodAtlas;
            const bool streamedCurrent =
                atlas.streamedDrawReady &&
                (atlas.streamedDrawPinnedFallback ||
                 atlas.streamedDrawEpoch ==
                    currentBlackMeshSelectionEpoch);
            if (streamedCurrent) {
                ++frameDiagnostics_.blackMeshStreamingDrawEntities;
                frameDiagnostics_.blackMeshStreamingDrawPageBatches +=
                    static_cast<std::uint32_t>(
                        atlas.streamedDrawPlan.size());
                frameDiagnostics_.blackMeshStreamingDrawClusters +=
                    atlas.streamedDrawClusters;
                if (atlas.streamedDrawPinnedFallback) {
                    ++frameDiagnostics_.blackMeshStreamingPinnedFallbackDrawEntities;
                    frameDiagnostics_.blackMeshStreamingPinnedFallbackDrawClusters +=
                        atlas.streamedDrawClusters;
                }
            } else {
                ++frameDiagnostics_.blackMeshStreamingAtlasFallbackEntities;
            }
        }
        frameDiagnostics_.blackMeshHzbHistoryValid =
            blackMeshHzbHistoryValid_;
        frameDiagnostics_.blackMeshHzbHistoryUsed =
            blackMeshHzbHistoryUsedThisFrame_;
        frameDiagnostics_.blackMeshHzbHistorySerial =
            blackMeshHzbHistorySerial_;
        frameDiagnostics_.blackMeshHzbHistoryEpoch =
            blackMeshHzbHistoryEpoch_;
        frameDiagnostics_.blackMeshHzbQueries =
            blackMeshHzbQueriesThisFrame_;
        frameDiagnostics_.blackMeshHzbOccludedClusters =
            blackMeshHzbOccludedThisFrame_;
        frameDiagnostics_.blackMeshHzbFailOpenClusters =
            blackMeshHzbFailOpenThisFrame_;
        frameDiagnostics_.blackMeshHzbDroppedQueryFrames =
            blackMeshHzbDroppedQueryFrames_;
        frameDiagnostics_.blackMeshHzbFailureCount =
            blackMeshHzbFailureCount_;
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
        frameDiagnostics_.blackMeshLodMutableGpuResidentBytes =
            blackMeshLodMutableGpuResidentBytes_;
        frameDiagnostics_.blackMeshLodReadbackResidentBytes =
            blackMeshLodReadbackResidentBytes_;
        frameDiagnostics_.blackMeshLodMutableCpuResidentBytes =
            blackMeshLodMutableCpuResidentBytes_;
        frameDiagnostics_.blackMeshLodPreprocessedHierarchyUses =
            blackMeshLodPreprocessedHierarchyUses_;
        frameDiagnostics_.blackMeshLodViewCount =
            activeAtlases.empty() ? 0u : atlasLodViewCount;
        frameDiagnostics_.transientTextureBytes = transientTextures.AllocatedBytes();
        frameDiagnostics_.transientTexturePerSlotBytes = transientTextures.PerTextureBytes();
        frameDiagnostics_.transientTextureAlignmentBytes = transientTextures.AlignmentBytes();
        frameDiagnostics_.transientTextureSlots = transientTextures.SlotCount();
        frameDiagnostics_.frameGraphEnabled = offscreenFrameGraphEnabled;
        frameDiagnostics_.hdrSceneGraphEnabled = hdrSceneGraphEnabled;
        frameDiagnostics_.atmosphereEnabled = atmosphereGpu_.frameEnabled;
        frameDiagnostics_.atmosphereTransmittanceBuilds =
            atmosphereGpu_.transmittanceBuilds;
        frameDiagnostics_.atmosphereMultipleScatteringBuilds =
            atmosphereGpu_.multipleScatteringBuilds;
        frameDiagnostics_.atmosphereSkyViewBuilds =
            atmosphereGpu_.skyViewBuilds;
        frameDiagnostics_.atmosphereCameraAltitudeMeters =
            atmosphereGpu_.activeCameraAltitudeMeters;
        frameDiagnostics_.gpuTimingAvailable = device->SupportsGpuTimestamps();
        frameDiagnostics_.gpuTimestampCount = static_cast<std::uint32_t>(
            device->CollectGpuTimestamps(frameDiagnostics_.gpuTimestampResults.data(),
                                         frameDiagnostics_.gpuTimestampResults.size()));
        frameDiagnostics_.gpuTimeNanoseconds = device->LastGpuTimeNanoseconds();
        frameDiagnostics_.gpuTimestampSerial = device->LastGpuTimestampSerial();
        // Diagnostics describe this rendered frame. Optional verification
        // readback may issue backend-internal copy submissions after `fence`;
        // those are not the frame submission serial.
        frameDiagnostics_.lastSubmittedSerial = fence;
        const std::uint64_t cpuDiagnosticsNs =
            cpuProfileNsSince(cpuDiagnosticsStart);
        frameDiagnostics_.cpuRenderTotalNanoseconds =
            cpuProfileNsSince(cpuFrameProfileStart);
        frameDiagnostics_.cpuSceneSyncNanoseconds = cpuSceneSyncNs;
        frameDiagnostics_.cpuLodUpdateNanoseconds = cpuLodUpdateNs;
        frameDiagnostics_.cpuGpuSceneBuildNanoseconds = cpuGpuSceneBuildNs;
        frameDiagnostics_.cpuPreCommandNanoseconds = cpuPreCommandNs;
        frameDiagnostics_.cpuWorldMeshPrepNanoseconds = cpuWorldMeshPrepNs;
        frameDiagnostics_.cpuAtlasCollectNanoseconds = cpuAtlasCollectNs;
        frameDiagnostics_.cpuVisibilityFeedbackNanoseconds = cpuVisibilityFeedbackNs;
        frameDiagnostics_.cpuHzbResourceNanoseconds = cpuHzbResourceNs;
        frameDiagnostics_.cpuRetireRasterNanoseconds = cpuRetireRasterNs;
        frameDiagnostics_.cpuLodViewSetupNanoseconds = cpuLodViewSetupNs;
        frameDiagnostics_.cpuAtlasUploadNanoseconds = cpuAtlasUploadNs;
        frameDiagnostics_.cpuFrameGraphPrepNanoseconds = cpuFrameGraphPrepNs;
        frameDiagnostics_.cpuFrameGraphAcquireNanoseconds = cpuFrameGraphAcquireNs;
        frameDiagnostics_.cpuPreCommandOtherNanoseconds = cpuPreCommandOtherNs;
        frameDiagnostics_.cpuStreamingNanoseconds = cpuStreamingNs;
        frameDiagnostics_.cpuPageRequestNanoseconds = cpuPageRequestNs;
        frameDiagnostics_.cpuDrawPlanNanoseconds = cpuDrawPlanNs;
        frameDiagnostics_.cpuHzbHarvestNanoseconds = cpuHzbHarvestNs;
        frameDiagnostics_.cpuHzbQueryPrepNanoseconds = cpuHzbQueryPrepNs;
        frameDiagnostics_.cpuHzbQuerySubmitNanoseconds = cpuHzbQuerySubmitNs;
        frameDiagnostics_.cpuMainCommandNanoseconds = cpuMainCommandNs;
        frameDiagnostics_.cpuPostSubmitNanoseconds = cpuPostSubmitNs;
        frameDiagnostics_.cpuHzbBuildNanoseconds = cpuHzbBuildNs;
        frameDiagnostics_.cpuDiagnosticsNanoseconds = cpuDiagnosticsNs;
        return true;
    }

    bool Resize(std::uint32_t w, std::uint32_t h) {
        if (!w || !h) return true;
        if (blackMeshHzb_) {
            blackMeshHzb_->Reset();
            blackMeshHzb_.reset();
        }
        pendingHzbQueryRefs_.clear();
        blackMeshHzbPendingQuerySerial_ = 0u;
        blackMeshHzbPendingQueryEpoch_ = 0u;
        InvalidateBlackMeshHzbHistory();
        // Pixel extent participates in projected-error LOD and HZB screen
        // rectangles, so resize is a real Black-Mesh selection-epoch change.
        ++blackMeshSelectionEpoch_;
        if (blackMeshSelectionEpoch_ == 0u) ++blackMeshSelectionEpoch_;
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
        if (device->BackendName() == "Direct3D 12" ||
            device->Api() == rhi::Api::Vulkan)
            depthDesc.usage |= static_cast<std::uint16_t>(
                rhi::TextureUsage::CopySource);
        depth = device->CreateTexture(depthDesc);
        if (!depth) return Fail(device->LastError());
        rhi::TextureDesc colorDesc;
        colorDesc.width = w;
        colorDesc.height = h;
        colorDesc.format = hdrSceneGraphEnabled
            ? rhi::TextureFormat::RGBA16_Float : rhi::TextureFormat::RGBA8_Unorm;
        colorDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                           static_cast<std::uint16_t>(hdrSceneGraphEnabled
                               ? rhi::TextureUsage::Sampled : rhi::TextureUsage::CopySource);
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

void Renderer::SetVerificationReadbackEnabled(bool enabled) noexcept {
    impl_->verificationReadbackEnabled = enabled;
    if (!enabled) impl_->verificationPixels.clear();
}

bool Renderer::LastVerificationFramePixels(
    std::vector<std::uint8_t>& output) const {
    if (!impl_ || impl_->verificationPixels.empty()) return false;
    output = impl_->verificationPixels;
    return true;
}

void Renderer::SetBlackMeshVisibilityFeedbackEnabled(bool enabled) noexcept {
    impl_->blackMeshVisibilityFeedbackEnabled = enabled;
}

bool Renderer::LastBlackMeshVisibilityFeedback(
    const std::shared_ptr<const MeshData>& meshOwner,
    std::vector<std::uint32_t>& clusterIds,
    std::uint64_t& submissionSerial) const {
    clusterIds.clear();
    submissionSerial = 0u;
    if (!impl_ || !meshOwner) return false;

    bool found = false;
    for (const auto& batch : impl_->geometryBatches) {
        if (!batch.atlasDriven || !batch.lodAtlas || !batch.lodAtlas->ready ||
            batch.sourceMesh != meshOwner ||
            batch.lodAtlas->latestVisibilitySerial == 0u)
            continue;
        found = true;
        submissionSerial = (std::max)(
            submissionSerial, batch.lodAtlas->latestVisibilitySerial);
        clusterIds.insert(
            clusterIds.end(),
            batch.lodAtlas->latestVisibilityClusters.begin(),
            batch.lodAtlas->latestVisibilityClusters.end());
    }
    if (!found) return false;
    std::sort(clusterIds.begin(), clusterIds.end());
    clusterIds.erase(
        std::unique(clusterIds.begin(), clusterIds.end()),
        clusterIds.end());
    return true;
}

bool Renderer::LastBlackMeshPageRequestFeedback(
    const std::shared_ptr<const MeshData>& meshOwner,
    std::vector<std::uint32_t>& pageIds,
    std::uint64_t& submissionSerial) const {
    pageIds.clear();
    submissionSerial = 0u;
    if (!impl_ || !meshOwner) return false;
    const auto it = impl_->streamingBindings_.find(meshOwner);
    if (it == impl_->streamingBindings_.end() ||
        it->second.latestGpuPageRequestSerial == 0u)
        return false;
    pageIds = it->second.latestGpuPageRequests;
    submissionSerial = it->second.latestGpuPageRequestSerial;
    return true;
}

bool Renderer::SetBlackMeshStreamingSource(
    const std::shared_ptr<const MeshData>& meshOwner,
    std::wstring bsxPath,
    std::shared_ptr<const mesh::BlackMeshPageLayout> pageLayout,
    std::vector<mesh::BlackMeshPageFileRange> ranges,
    std::uint64_t cpuBudgetBytes,
    std::uint64_t gpuBudgetBytes) {
    return impl_->SetBlackMeshStreamingSource(
        meshOwner, std::move(bsxPath), std::move(pageLayout),
        std::move(ranges), cpuBudgetBytes, gpuBudgetBytes);
}

void Renderer::ClearBlackMeshStreamingSource(
    const std::shared_ptr<const MeshData>& meshOwner) noexcept {
    if (impl_) impl_->ClearBlackMeshStreamingSource(meshOwner);
}

bool Renderer::SetBlackMeshPreprocessedHierarchy(
    const std::shared_ptr<const MeshData>& meshOwner,
    std::shared_ptr<const mesh::GpuLodHierarchy> hierarchy) {
    return impl_->SetBlackMeshPreprocessedHierarchy(
        meshOwner, std::move(hierarchy));
}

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
