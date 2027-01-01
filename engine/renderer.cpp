#include "skin_scene_gpu.h"
#include "shaders/skin_preview_graphics_sources.h"
#include "shaders/generated/horizon_baked_sky.h"
#include "renderer.h"
#include "render_material_upload.h"
#include "render_material_pipeline.h"
#include "render_recording_guard.h"
#include "render_extent.h"
#include "render_scene_orientation.h"
#include "frame_graph.h"
#include "transient_texture_allocator.h"
#include "black_mesh_clusters.h"
#include "black_mesh_native_cluster_raster.h"
#include "black_mesh_shadow_source_ranges.h"
#include "black_mesh_culling.h"
#include "black_mesh_gpu_lod.h"
#include "black_mesh_lod_runtime.h"
#include "black_mesh_lod_selection.h"
#include "black_mesh_virtual_geometry_runtime.h"
#include "black_mesh_page_skin.h"
#include "render_animated_page_culling.h"
#include "render_shadow_caster_identity.h"
#include <numeric>
#include "black_mesh_hzb_gpu.h"
#include "env.h"
#include "shaders/black_mesh_topdown_sources.h"
#include "shaders/black_mesh_certified_frontier_sources.h"

#include "frame_arena.h"
#include "mesh.h"
#include "rhi/rhi_capabilities.h"
#include "rhi/rhi_device.h"

#if !defined(BLACK_PLATFORM_WASM)
#include <windows.h>
#endif

#include "black_horizon_gpu.h"
#include "black_horizon_atmosphere.h"
#include "black_horizon_environment_asset.h"
#include "black_horizon_weather.h"
#include "black_horizon_material.h"
#include "black_horizon_normal.h"
#include "black_horizon_textured_pbr.h"
#include "material_asset.h"
#include "shaders/black_horizon_matrix_sources.h"
#include "shaders/black_horizon_atmosphere_transmittance_sources.h"
#include "shaders/black_horizon_atmosphere_multiscatter_sources.h"
#include "shaders/black_horizon_atmosphere_skyview_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_fog_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_planetary_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_planetary_solar_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_planetary_solar_sparse_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_planetary_solar_opaque_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_planetary_solar_replay_probe_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_planetary_solar_coherent_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_planetary_solar_gradient_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_planetary_solar_empty_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_build_sources.h"
#include "shaders/black_horizon_atmosphere_aerial_cached_sources.h"
#include "shaders/black_horizon_atmosphere_background_sources.h"
#include "shaders/black_horizon_material_sources.h"
#include "shaders/black_horizon_normal_mapped_pbr_sources.h"
#include "shaders/black_horizon_emissive_pbr_sources.h"
#include "shaders/black_horizon_pbr_work_skip_sources.h"
#include "shaders/black_horizon_clustered_lighting_sources.h"
#include "shaders/black_horizon_shadow_sources.h"
#include "black_horizon_shadow_pages.h"
#include "black_horizon_local_shadow.h"
#include "shaders/black_horizon_local_shadow_live_sources.h"
#include "shaders/black_horizon_gi_floor_live_sources.h"
#include "shaders/black_horizon_gi_room_live_sources.h"
#include "shaders/black_horizon_gi_world_sources.h"
#include "black_horizon_gi_world_field.h"
#include "black_horizon_gi_surface_table.h"
#include "black_horizon_gi_live_update.h"
#include "black_horizon_gi_region_paging.h"
#include <bit>
#include "shaders/black_horizon_preview_sources.h"
#include "shaders/black_horizon_sampled_sources.h"
#include "shaders/black_horizon_weather_per_pixel_sources.h"
#include "shaders/black_horizon_planetary_reference_sources.h"
#include "shaders/black_horizon_planetary_clean_sources.h"
#include "shaders/black_cloud_planetary_cached_sources.h"
#include "shaders/black_cloud_planetary_coherent_sources.h"
#include "shaders/black_cloud_planetary_shared_sources.h"
#include "shaders/black_cloud_planetary_terminate_sources.h"
#include "shaders/black_cloud_planetary_batched_sources.h"
#include "shaders/black_cloud_planetary_history_sources.h"
#include "shaders/black_cloud_planetary_empty_sources.h"
#include "shaders/black_cloud_solar_compute_sources.h"
#include "black_horizon_weather_environment.h"
#include "shaders/black_horizon_uv_normal_sources.h"
#include "shaders/black_horizon_uv_textured_pbr_sources.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <future>
#include <cstddef>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <limits>
#include <map>
#include <iostream>
#include <iterator>
#include <memory>
#include <span>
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
    using RecordingGuard=render::RecordingGuardV1;
    struct MeshGpu {
        rhi::BufferHandle vertices{};
        rhi::BufferHandle indices{};
        rhi::BufferHandle normals{};   // BH-001D; separate optional float3 stream
        rhi::BufferHandle texcoords0{}; // H1.0B; separate optional float2 UV0 stream
        rhi::BufferHandle tangents{};  // H1.0D.2; separate optional float4 tangent stream
        std::uint32_t indexCount = 0;
        std::uint32_t nativeRasterClusters=0,nativeRasterVertices=0;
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
        // One immutable exact capacity descriptor per depth, shared by instances.
        std::vector<rhi::BufferHandle> dispatchLimits;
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
        std::shared_ptr<const mesh::ShadowSourceRangesV1> shadowSourceRanges;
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
        horizon::ShadowMaskCoverageV1 shadowMaskCoverage=horizon::ShadowMaskCoverageV1::Full;
        math::Vec3 materialSortCenterLocal{},boundsMinLocal{},boundsMaxLocal{};
        bool boundsValid=false;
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
        // Immutable exact logical extents, separate from GPU-written counters.
        std::vector<rhi::BufferHandle> hierarchyDispatchLimits;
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
        bool adaptiveDirect=false;
        bool sharedInstances=false;
        bool refitReady=false;
        bool sparseRefit=false;
        std::uint64_t lastUseFence=0;
        std::uint64_t refitStructure=0,refitMesh=0,refitLod=0;
        MeshData refitSource;
        mesh::ClusterRefitIndexV1 refitIndex;
        std::vector<std::uint32_t> refitOffsets,refitNodeRemap;
        std::vector<math::Mat4> refitWorlds;
        std::vector<GpuClusterCullInput> refitClusterInputs;
        std::vector<GpuHierarchyNodeInput> refitHierarchyInputs;
    };

    std::unique_ptr<rhi::IDevice> device;
    std::unique_ptr<skin_scene_gpu::Pipeline> gpuSkinPipeline_;
    std::vector<std::unique_ptr<skin_scene_gpu::Binding>> gpuSkinBindings_;
    bool gpuSkinFrame_=false,gpuSkinVerify_=false,gpuSkinPoisoned_=false;
    bool gpuSkinStatusRejected_=false;
    std::uint64_t gpuSkinLastFence_=0;

    TransientTextureAllocator transientTextures;
    FrameGraphCacheV1 frameGraphCache_;
    bool frameGraphCacheEnabled_=false;
    bool offscreenFrameGraphEnabled = false;
    bool hdrSceneGraphEnabled = false; // BLACK_ENGINE_HDR_SCENE=1 opt-in
    bool temporalResolveEnabled_=false;
    std::array<rhi::TextureHandle,2> temporalHistory_{};
    std::array<bool,2> temporalReady_{};
    rhi::TextureHandle temporalDepth_{};
    rhi::ShaderHandle temporalShader_{};
    rhi::PipelineHandle temporalPipeline_{};
    unsigned temporalIndex_=0;
    std::array<std::uint64_t,10> temporalSceneKey_{};
    math::Mat4 temporalPreviousVp_{},temporalPreviousProjection_{},temporalPreviousView_{};
    float temporalPreviousWeatherTime_=0;
    bool temporalHasPrevious_=false;
    struct TemporalCameraV1 {
        std::array<float,16> inverse,previous;
        std::array<float,4> controls,depthProjection;
        std::array<float,24> padding{};
    };
    static_assert(sizeof(TemporalCameraV1)==256);
    float hdrSceneExposure = 1.0f;
    // H3.6B-006: opt-in live per-pixel HDR fog. Off by default.
    bool weatherHdrEnabled_ = false;
    bool nativeHorizonProfile_=false;
    std::uint64_t nativeBlackMeshSourceTriangleBudget_=0;
    bool nativeBlackMeshClusterRaster_=false;
    bool nativeBlackMeshStreamedBaseRasterV1_=false;
    bool nativeBlackMeshAdaptiveRootRasterV1_=false;
    bool nativeBlackMeshCertifiedMixedRasterV1_=false;
    bool nativeBlackMeshGpuCertifiedMixedRasterV1_=false,nativeGpuFrontierDisabled_=false;
    bool nativeBlackMeshGpuResidentMaskRasterV1_=false;
    std::uint32_t nativeGpuMaskDispatches_=0,nativeGpuMaskReuses_=0;
    rhi::ShaderHandle nativeGpuMaskShader_{};
    rhi::ComputePipelineHandle nativeGpuMaskPipeline_{};
    rhi::ShaderHandle nativeGpuFrontierShader_{};
    rhi::ComputePipelineHandle nativeGpuFrontierPipeline_{};
    std::uint64_t nativeGpuFrontierBytes_=0;
    std::uint32_t nativeGpuFrontierQueries_=0;
    static constexpr std::uint32_t kNativeGpuFrontierGuard=0x1234abcdu;
    double nativeBlackMeshAdaptiveRootRefinePixelsV1_=2.0;
    double nativeBlackMeshAdaptiveRootCoarsenPixelsV1_=1.0;
    float nativeShadowReceiverBiasV1_=.0001f;
    bool nativeShadowReceiverBypassV1_=false;
    std::uint32_t pointShadowLightIndex_=UINT32_MAX,pointShadowLightCount_=1;
    bool pointShadowRanges_=false,pointShadowPcf_=false,pointShadowReceiverPlane_=false;
    float pointShadowEmitterRadius_=0.f;
    bool pointShadowClusterRanges_=false,pointShadowSelectiveFaces_=false;
    struct PointCasterSnapshot {
        EntityHandle entity{};
        std::shared_ptr<const MeshData> source;
        math::Mat4 world{};
        rhi::BufferHandle vertices{},indices{},normals{},uv{},material{};
        rhi::TextureHandle base{};
        std::uint32_t indexCount=0;
        std::uint8_t sampler=0;
        horizon::ShadowMaskCoverageV1 mask=horizon::ShadowMaskCoverageV1::Empty;
        horizon::ShadowCasterV1 caster{};
        bool SameDepthInput(const PointCasterSnapshot& b)const noexcept{
            return entity==b.entity&&source==b.source&&world.values==b.world.values&&
                vertices==b.vertices&&indices==b.indices&&normals==b.normals&&uv==b.uv&&
                material==b.material&&base==b.base&&indexCount==b.indexCount&&sampler==b.sampler&&mask==b.mask;
        }
    };
    std::vector<PointCasterSnapshot> pointCasterSnapshots_,pointCasterPending_;
    std::array<horizon::PointShadowPlanV1,4> pointShadowCommittedPlans_{};
    std::array<std::uint64_t,24> pointFaceRevisions_{},pointFacePendingRevisions_{};
    rhi::TextureHandle pointShadowDepth_{};
    rhi::BufferHandle pointShadowUniform_{};
    std::shared_ptr<const horizon::MaterialAssetV1> giFloorMaterial_;
    std::vector<std::uint32_t> giFloorCache_,giWorldField_;
    std::uint64_t giWorldLobeOffsetBytes_=0,giWorldGeometryOffsetBytes_=0,giWorldMaskOffsetBytes_=0,giWorldMaskBytes_=0;
    bool giWorldLive_=false;
    std::vector<std::shared_ptr<const horizon::MaterialAssetV1>> giSurfaceGroups_;
    std::vector<std::uint32_t> giSurfaceTable_;
    std::vector<std::uint32_t> giLiveSnapshot_;
    horizon::GiLiveUpdateV1 giLive_;
    std::vector<horizon::GiRegionAssetV1> giRegions_;
    horizon::GiRegionAtlasV1 giAtlas_;
    bool giAtlasTwoBounce_=false,giAtlasPaging_=false,giRegionEnabled_=false;
    horizon::GiRegionPageSwitcherV1 giPager_;
    std::vector<horizon::LocalLightV1> giAtlasBaselineLights_;
    static constexpr std::uint64_t giAtlasCapacityWords_=1+16*12+4ull*262144;
    bool giLiveOptimized_=false,giLiveAdaptive_=false,giLiveMarginal_=false,giLiveMoving_=false;
    unsigned giLiveBlendFrames_=0;
    bool giChunkedMask_=false,giPrecomputedBvh_=false,giGeometryPrecomputed_=false,giTwoBounce_=false,giSelectiveMask_=false;
    bool giLiveGeometry_=false,giCachedGeometry_=false,giAsyncGeometry_=false;
    horizon::GiGeometryCacheV1 giGeometryCache_;
    horizon::GiGeometryWorkerV1 giGeometryWorker_;
    double giGeometryLaunchMs_=0;
    unsigned giGeometryChanged_=0,giGeometryReused_=0;
    bool giGeometryRefitted_=false;
    double giGeometryBuildMs_=0,giGeometryUploadMs_=0,giGeometryRefitRatio_=1;
    std::uint64_t giGeometryTransformRevision_=0;
    std::vector<std::pair<EntityHandle,math::Mat4>> giChartTransforms_;
    std::array<std::uint64_t,5> giFloorKey_{};
    bool giFloorKeyValid_=false;
    std::uint64_t pointShadowFence_=0;
    std::array<std::uint64_t,7> pointShadowKey_{},pointShadowPendingKey_{};
    bool pointShadowValid_=false,pointShadowDirty_=false;
    horizon::PointShadowAtlasStateV1 pointShadowAtlas_{},pointShadowPendingAtlas_{};
    std::array<horizon::PointShadowPlanV1,4> pointShadowPlans_{};
    std::vector<horizon::PointShadowAtlasAssignmentV1> pointShadowAssignments_;

    std::array<float,3> nativeDiffuseEnvironmentV1_{};
    unsigned nativeShadowClipmapExponentStepV1_=1;
    bool nativeOpaqueMaterialMipFilteringV1_=false;
    std::uint32_t nativeOpaqueMaterialAnisotropyV1_=1;
    bool nativeShadowTentFilterV1_=false,nativeShadowContinuousTentV1_=false,nativeBakedVertexOcclusionV1_=false;
    bool nativePerspectiveMaterialViewV1_=false;
    bool nativeGeometricReceiverPlaneV1_=false;
    bool nativeHemisphericalDiffuseV1_=false,nativeAtmosphereDiffuseV1_=false,nativeAtmosphereReflectionV1_=false,nativeAtmosphereCachedLutV1_=false;
    bool atmosphereDiffuseReady_=false;
    std::uint64_t atmosphereEnvironmentBuilds_=0;
    double atmosphereEnvironmentBuildMs_=0;
    std::uint64_t atmosphereDiffuseScene_=0,atmosphereDiffuseLight_=0,atmosphereDiffuseAtmosphere_=0;
    bool nativeAnalyticEnvironmentSpecularV1_=false;
    bool nativeOrdinaryShadowRangesV1_=false,nativeOrdinaryShadowEnvelopeV1_=false,nativeOrdinaryShadowEndpointV1_=false,nativeOrdinaryShadowPreparedV1_=false;
    bool nativeBlackMeshShadowSourceRanges_=false,nativeBlackMeshShadowSourceHierarchy_=false,nativeBlackMeshShadowSourceAdaptive_=false;
    std::uint64_t shadowAdaptiveFlatLeaves_=0;
    bool nativeBlackMeshShadowSourceBatchGaps_=false;
    std::uint64_t shadowBridgedTriangles_=0,shadowBridgedGaps_=0;
    std::uint64_t shadowBoundsTests_=0,shadowBulkRejected_=0,shadowBulkAccepted_=0;
    std::uint64_t shadowRangeTests_=0,shadowRangesRejected_=0,shadowRangeTriangles_=0,shadowRangeOmitted_=0;
    std::uint32_t nativeBlackMeshSourceFallbackEntities_=0;
    std::uint64_t nativeBlackMeshSourceFallbackTriangles_=0;
    bool aerialPerspectiveEnabled_=false,aerialPerspectiveActive_=false;
    rhi::ShaderHandle aerialPerspectivePixel_{};
    rhi::PipelineHandle aerialPerspectivePipeline_{};
    bool aerialFogActive_=false,aerialPlanetaryActive_=false;
    bool jointSkyEnabled_=false,jointSkyActive_=false;
    bool jointSkyHistoryEnabled_=false,planetaryFrameJoint_=false;
    std::uint64_t jointSkyHistoryHits_=0,jointSkyHistoryMisses_=0;
    rhi::ShaderHandle aerialPlanetaryPixel_{};
    rhi::PipelineHandle aerialPlanetaryPipeline_{};
    rhi::ShaderHandle aerialPlanetarySolarPixel_{};
    rhi::PipelineHandle aerialPlanetarySolarPipeline_{};
    rhi::ShaderHandle aerialPlanetarySparseSolarPixel_{};
    rhi::PipelineHandle aerialPlanetarySparseSolarPipeline_{};
    rhi::ShaderHandle aerialPlanetaryOpaqueSolarPixel_{};
    rhi::PipelineHandle aerialPlanetaryOpaqueSolarPipeline_{};
    rhi::ShaderHandle aerialPlanetaryReplayProbeSolarPixel_{};
    rhi::PipelineHandle aerialPlanetaryReplayProbeSolarPipeline_{};
    rhi::ShaderHandle aerialPlanetaryCoherentSolarPixel_{};
    rhi::PipelineHandle aerialPlanetaryCoherentSolarPipeline_{};
    rhi::ShaderHandle aerialPlanetaryGradientSolarPixel_{};
    rhi::PipelineHandle aerialPlanetaryGradientSolarPipeline_{};
    rhi::ShaderHandle aerialPlanetaryEmptySolarPixel_{};
    rhi::PipelineHandle aerialPlanetaryEmptySolarPipeline_{};
    bool jointSparseSolarEnabled_=false,jointSparseSolarSelected_=false;
    bool jointOpaqueSolarEnabled_=false,jointOpaqueSolarSelected_=false;
    bool jointReplayProbeEnabled_=false,jointReplayProbeSelected_=false;
    bool jointCoherentSolarEnabled_=false,jointCoherentSolarSelected_=false;
    bool jointGradientSolarEnabled_=false,jointGradientSolarSelected_=false;
    bool jointEmptySolarEnabled_=false,jointEmptySolarSelected_=false;
    rhi::ShaderHandle aerialFogPixel_{};
    rhi::PipelineHandle aerialFogPipeline_{};
    bool aerialCacheEnabled_=false,aerialCacheCandidate_=false,aerialCacheValid_=false;
    bool aerialCacheEligible_=false,aerialCacheBuild_=false,aerialCacheHit_=false,aerialCacheUnavailable_=false;
    rhi::ShaderHandle aerialCacheBuildPixel_{},aerialCachePixel_{};
    rhi::PipelineHandle aerialCacheBuildPipeline_{},aerialCachePipeline_{};
    rhi::TextureHandle aerialCacheColor_{},aerialCacheDepth_{};
    render::Extent aerialCacheExtent_{};
    std::array<float,15> aerialCacheCameraKey_{};
    horizon::SceneAtmosphereV1 aerialCacheAtmosphere_{};
    horizon::Float3 aerialCacheSunDirection_{};
    bool aerialCacheSunEnabled_=false;
    std::uint64_t aerialCacheFence_=0,aerialCacheBuilds_=0,aerialCacheHits_=0;
    bool aerialRefreshEnabled_=false,aerialRefreshBuild_=false;
    struct AerialDepthKey {
        std::array<std::uint64_t,5> revision{};
        math::Mat4 view{};
        bool operator==(const AerialDepthKey& b) const noexcept {
            return revision==b.revision&&std::memcmp(view.values.data(),b.view.values.data(),sizeof(math::Mat4))==0;
        }
    };
    AerialDepthKey aerialDepthLast_{},aerialDepthBuilt_{},aerialDepthPending_{};
    unsigned aerialDepthStable_=0,aerialDepthAge_=0;
    std::uint64_t aerialRefreshes_=0;
    float weatherTimeSeconds_=0.0f;
    bool weatherFastSolar_=false;
    bool weatherFastPlanetary_=false;
    bool weatherAnalyticPlanetarySolar_=false;
    bool weatherExactPlanetary_=false;
    bool weatherPlanetaryLatticeCache_=false;
    bool weatherPlanetaryCornerHash_=false;
    bool weatherPlanetaryFrameCache_=false,planetaryFrameValid_=false,planetaryFrameHit_=false,planetaryFrameEligible_=false;
    bool solarHistoryEnabled_=false,planetaryFrameSolar_=false;
    bool solarMotionEnabled_=false,solarMotionActive_=false,solarMotionValid_=false,solarMotionBuild_=false,solarMotionDebug_=false;
    rhi::ShaderHandle solarMotionPixel_{},solarMotionCompute_{};
    rhi::PipelineHandle solarMotionGraphics_{};
    rhi::ComputePipelineHandle solarMotionPipeline_{};
    rhi::BufferHandle solarMotionMeta_{},solarMotionBuffer_{},solarMotionReadback_{};
    unsigned solarMotionCertificates_=0;
    std::uint64_t solarMotionFence_=0,solarMotionBuilds_=0,solarMotionReuses_=0;
    unsigned solarMotionAge_=0,solarMotionWidth_=0,solarMotionHeight_=0;
    horizon::PlanetaryCloudSettingsV1 solarMotionSettings_{};
    std::array<float,448> solarMotionPacked_{};
    static constexpr std::uint64_t solarMotionBytes_=(448ull+128ull*72*7)*4;
    std::uint64_t planetaryFrameSceneIdentity_=0,solarHistoryHits_=0,solarHistoryMisses_=0;
    std::array<float,448> planetaryFramePacked_{},planetaryPendingPacked_{};
    math::Mat4 planetaryFrameView_{},planetaryFrameProjection_{};
    horizon::SceneLightingV1 planetaryFrameLighting_{};
    horizon::SceneAtmosphereV1 planetaryFrameAtmosphere_{};
    bool weatherPlanetaryHalfResAllocated_=false,weatherPlanetaryHalfRes_=false,weatherPlanetaryHalfResActive_=false;
    rhi::TextureHandle planetaryTransport_{},planetaryTransportDepth_{};
    bool weatherAdaptiveMarch_=false;
    bool weatherEmptySpaceSkip_=false;
    bool weatherDensityCache_=false;
    bool weatherCacheActive_=false;
    bool weatherAsyncDensityCache_=false;
    struct WeatherBakeResult {
        horizon::MaterialImageRgba8V1 atlas{};
        std::uint64_t elapsedNs=0;
        bool ok=false;
    };
    std::future<WeatherBakeResult> weatherBake_;
    std::array<float,3> weatherBakeKey_{};
    std::uint64_t weatherCacheBakeDiscardCount_=0;
    rhi::TextureHandle weatherCache_{};
    std::array<float,3> weatherCacheKey_{};
    std::uint64_t weatherCacheBuildCount_=0;
    std::uint64_t weatherCacheLastBakeNs_=0;
    std::uint64_t weatherCacheResolveNs_=0;
    std::uint64_t weatherCacheLastUploadSubmitNs_=0;
    bool weatherSceneLighting_ = false;
    bool weatherSkyFog_=false;
    bool skyFogSourceValid_=false;
    horizon::SceneAtmosphereV1 skyFogAtmosphere_{};
    horizon::SunLightV1 skyFogSun_{};
    horizon::Float3 skyFogRadiance_{};
    rhi::TextureHandle weatherHdrColor_{};
    rhi::TextureHandle weatherHdrDepth_{};
    rhi::ShaderHandle weatherPixelShader_{};
    rhi::PipelineHandle weatherPipeline_{};
    rhi::ShaderHandle weatherSimpleShader_{};
    rhi::PipelineHandle weatherSimplePipeline_{};
    bool weatherSimpleActive_=false;
    rhi::ShaderHandle planetaryReferenceShader_{};
    rhi::PipelineHandle planetaryReferencePipeline_{};
    rhi::ShaderHandle planetaryExperimentalShader_{};
    rhi::PipelineHandle planetaryExperimentalPipeline_{};
    bool planetaryExperimentalActive_=false;
    bool solarGpuEnabled_=false,solarGpuActive_=false,solarGpuValid_=false,solarGpuHit_=false;
    rhi::ShaderHandle solarGpuPixel_{},solarGpuCompute_{};
    rhi::PipelineHandle solarGpuGraphics_{},solarCoherentGraphics_{};
    rhi::ShaderHandle solarCoherentPixel_{};
    bool solarCoherentEnabled_=false,solarSharedEnabled_=false,solarTerminateEnabled_=false;
    bool solarEmptyEnabled_=false,solarEmptyKey_=false,solarEmptyIncremental_=false,solarEmptyIncrementalKey_=false;
    struct EmptyResidentCell {std::array<std::uint32_t,108> words{};std::uint64_t stamp=0;};
    std::map<std::array<int,3>,EmptyResidentCell> solarEmptyResident_;
    std::array<int,3> solarEmptyProgressOrigin_{};
    std::vector<std::uint32_t> solarEmptyProgressWords_,solarEmptyBaseTable_;
    std::array<bool,64> solarEmptyProgressValid_{};
    std::uint64_t solarEmptyRevision_=0,solarEmptyUploadedRevision_=0,solarEmptyStamp_=0;
    std::uint64_t solarEmptyCellsBuilt_=0,solarEmptyCellsReused_=0,solarEmptyWindows_=0;
    unsigned solarEmptyReady_=0,solarEmptyLastCells_=0;
    bool solarEmptyProgressSupported_=false,solarEmptyTableTransition_=false;
    rhi::PipelineHandle solarEmptyGraphics_{};
    rhi::ShaderHandle solarEmptyPixel_{};
    std::array<int,3> solarEmptyOrigin_{};
    std::vector<std::uint32_t> solarEmptyWords_;
    std::uint64_t solarEmptyBuilds_=0,solarEmptyBuildNs_=0;
    bool solarBatchedEnabled_=false;
    rhi::PipelineHandle solarBatchedGraphics_{};
    rhi::ShaderHandle solarBatchedPixel_{};
    rhi::PipelineHandle solarTerminateGraphics_{};
    rhi::ShaderHandle solarTerminatePixel_{};
    rhi::PipelineHandle solarSharedGraphics_{};
    rhi::ShaderHandle solarSharedPixel_{};
    rhi::ComputePipelineHandle solarGpuPipeline_{};
    rhi::BufferHandle solarGpuColumns_{},solarGpuMeta_{},solarGpuTable_{},solarGpuOptical_{};
    std::uint64_t solarGpuFence_=0,solarGpuColumnBytes_=0,solarGpuOpticalBytes_=0;
    unsigned solarGpuCount_=0,solarGpuBuilds_=0;
    bool solarRingEnabled_=false,solarRingActive_=false,solarRingKey_=false;
    struct SolarRingSlot {
        rhi::BufferHandle upload{},columns{},meta{},table{},optical{};
        std::uint64_t columnCapacity=0,tableCapacity=0,opticalCapacity=0,fence=0;
    };
    std::array<SolarRingSlot,3> solarRing_{};
    unsigned solarRingSlot_=0;
    std::uint64_t solarRingAllocations_=0,solarRingReuses_=0,solarRingWaits_=0,solarRingTableBytes_=0,solarGpuPrepareNs_=0;
    bool solarOpticalVerify_=false;
    rhi::BufferHandle solarOpticalReadback_{};
    std::vector<std::uint32_t> solarOpticalWords_;
    std::uint64_t solarOpticalReadbackCapacity_=0;
    bool solarGeometryReuseEnabled_=false,solarGeometryValid_=false;
    horizon::PlanetarySolarGpuLayoutV1 solarGeometryPacket_{};
    horizon::PlanetaryCloudSettingsV1 solarGeometrySettings_{};
    horizon::PlanetarySolarVolumeDescV1 solarGeometryDesc_{};
    std::array<double,3> solarGeometrySun_{};
    std::uint64_t solarGeometryBuilds_=0,solarGeometryReuses_=0;
    horizon::PlanetaryCloudSettingsV1 solarGpuSettings_{};
    horizon::PlanetarySolarVolumeDescV1 solarGpuDesc_{};
    std::array<double,3> solarGpuSun_{},solarGpuOffset_{};
    std::uint32_t planetaryExperimentalBuilds_=0;
    std::uint64_t planetaryExperimentalBuildNs_=0;
    bool planetarySpecialization_=false;
    bool planetaryZeroWork_=false;
    bool planetaryGradientEnabled_=false,planetaryGradientActive_=false;
    bool planetarySolarReuse_=false;
    rhi::TextureHandle planetaryGradientAtlas_{};
    std::uint64_t planetaryGradientFence_=0;
    horizon::PlanetaryGradientOriginsV1 planetaryGradientOrigins_{};
    std::uint64_t planetaryGradientBuilds_=0,planetaryGradientBuildNs_=0;
    bool planetarySpecializationActive_=false;
    std::uint32_t universalWeatherPipelineBuilds_=0,planetaryPipelineBuilds_=0;
    std::uint64_t universalWeatherPipelineBuildNs_=0,planetaryPipelineBuildNs_=0;
    static constexpr std::size_t kWeatherUniformSlots = 3;
    std::array<rhi::BufferHandle,kWeatherUniformSlots> weatherUniforms_{};
    std::array<std::uint64_t,kWeatherUniformSlots> weatherUniformFences_{};
    std::size_t weatherUniformCursor_ = 0;
    rhi::BufferHandle activeWeatherUniform_{};
    rhi::ShaderHandle hdrCompositePixelShader{};
    rhi::PipelineHandle hdrCompositePipeline{};
    rhi::BufferHandle hdrCompositeVertices{};
    rhi::BufferHandle hdrCompositeIndices{};
    DisplayAdjustmentV1 displayAdjustment_{};
    rhi::ShaderHandle displayAdjustmentShader_{};
    rhi::PipelineHandle displayAdjustmentPipeline_{};
    rhi::BufferHandle displayAdjustmentVertices_{};
    rhi::BufferHandle displayAdjustmentIndices_{};
    rhi::TextureHandle displayAdjustmentTarget_{};
    rhi::SwapChainHandle swapChain;
    rhi::TextureHandle depth;
    rhi::ShaderHandle vertexShader;
    rhi::ShaderHandle pixelShader;
    rhi::ShaderHandle webgpuInstanceVertex_{};
    rhi::ShaderHandle computeShader;
    rhi::ShaderHandle hierarchyComputeShader;
    rhi::ShaderHandle leafComputeShader;
    rhi::ShaderHandle dispatchArgsComputeShader;
    rhi::ShaderHandle lodSelectComputeShader;
    rhi::ShaderHandle pageRequestComputeShader;
    rhi::PipelineHandle pipeline;
    rhi::PipelineHandle webgpuInstancePipeline_{};
    rhi::PipelineDesc baseGraphicsPipelineDesc_{};
    rhi::ShaderHandle litVertexShader{};
    rhi::ShaderHandle litPixelShader{};
    rhi::PipelineHandle litPipeline{};
    rhi::ShaderHandle texturedVertexShader{};
    rhi::ShaderHandle texturedPixelShader{};
    rhi::ShaderHandle normalMappedVertexShader{};
    rhi::ShaderHandle normalMappedPixelShader{};
    rhi::ShaderHandle emissivePixelShader{};
    rhi::ShaderHandle emissiveNormalMappedPixelShader{};
    // All material families share a sparse first-use cache. The key captures
    // authored sampler addresses and raster policy, including reflected
    // single-sided variants; never compile an unused cross-product at startup.
    std::unordered_map<std::uint32_t,rhi::PipelineHandle>
        horizonMaterialRasterPipelines_;
    rhi::PipelineDesc horizonMaterialPipelineBaseDesc{};
    using HorizonMaterialPipelineFamily=render::MaterialPipelineFamilyV1;
    rhi::TextureHandle blackHorizonFallbackEnvironment{};
    bool blackHorizonClassicEnabled = false;
    // H3.5B local aerial-perspective *preview*. Zero preserves the original
    // renderer. A nonzero opt-in maps demo units to atmosphere metres.
    float aerialPreviewMetersPerWorldUnit_ = 0.0f;
    horizon::LocalAerialPreviewV1 activeAerialPreview_{};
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
        rhi::ShaderHandle bakedPixel{};
        rhi::PipelineHandle bakedPipeline{};
        rhi::TextureHandle bakedTexture{};
        std::shared_ptr<const horizon::MaterialImageRgba8V1> bakedOwner;
        std::array<rhi::BufferHandle,3> bakedUniforms{};
        bool bakedActive=false;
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
        std::array<horizon::GpuAtmosphereV1,kRingSlots>
            atmosphereUniformValues{};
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
        float activeSkyAltitudeMeters=0.0f;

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
    bool adaptiveGeometrySubmission_=false;
    bool sharedInstanceGeometry_=false;
    std::shared_ptr<const MeshData> sharedInstanceOwner_;
    std::array<float,3> sharedInstanceMin_{},sharedInstanceMax_{};
    std::uint64_t sharedInstanceBytes_=0,sharedInstanceExpandedBytes_=0;
    std::uint32_t sharedInstanceVisible_=0;
    bool fastGeometryBuild_=false;
    bool incrementalGeometryRefit_=false;
    bool sparseGeometryRefit_=false,refitUploadFailed_=false;
    bool orderedGeometryRefit_=false,geometryRefitOrderedActive_=false;
    std::uint64_t geometryRefitWaitNs_=0;
    std::uint32_t geometryRefitRanges_=0;
    std::uint64_t geometryRefitCount_=0,geometryRebuildCount_=0,geometryRefitUploadBytes_=0;
    std::uint32_t geometryRefitClusters_=0,geometryRefitNodes_=0;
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
    std::uint64_t materialImagesUploaded_=0,materialUploadBatches_=0;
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
    // H3.5A: surface direct-Sun receives atmospheric extinction at the
    // camera reference altitude. The sky-background/LUT pipelines MUST keep
    // the authored, unattenuated Sun above (binding 9), since they integrate
    // optical transmittance themselves. Both copies share the same fence.
    std::array<rhi::BufferHandle,kSceneLightingRingSlots>
        surfaceLightingRingBuffers_{};
    std::array<horizon::GpuDirectionalLightingV1,kSceneLightingRingSlots>
        surfaceLightingRingValues_{};
    rhi::BufferHandle activeSurfaceSceneLightingBuffer_{};
    struct NativeGpuFrontierQueryV1 {
        mesh::CertifiedPbrGpuSelectionInputV1 input;
        std::array<std::uint64_t,5> sceneKey{};
        std::array<rhi::BufferHandle,8> buffers{};
        std::array<std::uint64_t,8> sizes{};
        bool residentMask=false;
        std::vector<mesh::CertifiedResidentGpuSlotV1> maskSlots;
        std::uint32_t maskBaseCount=0;
        rhi::BufferHandle readback{};
        std::uint64_t fence=0,reservedBytes=0;
        bool recorded=false;
    };
    // Count retired in-flight queries against the same fixed reservation;
    // replacement cannot recycle the slot until its submitted fence retires.
    std::array<std::unique_ptr<NativeGpuFrontierQueryV1>,8> nativeGpuRetiredFrontiers_{};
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
        // Native opaque base frontier is independent of the flat GPU atlas.
        bool nativeBaseRaster=false;
        bool nativeBaseReady=false;
        bool nativeRootSelected=false;
        bool nativeRootEligible=false;
        bool nativeMixedSelected=false;
        bool nativeGpuSelected=false;
        mesh::CertifiedPbrGpuSelectionInputV1 nativeMaskInput;
        std::unique_ptr<NativeGpuFrontierQueryV1> nativeGpuQuery;
        std::uint32_t nativeMixedCoarseNodes=0,nativeMixedBaseClusters=0;
        std::vector<mesh::NativePbrNodeBoundaryProofV1> nativeMixedCertificates;
        std::vector<std::uint8_t> nativeMixedStates;
        std::shared_ptr<const mesh::BlackMeshPageLayout> nativeMixedLayout;
        std::uint64_t nativeMixedCpuBudget=0,nativeMixedGpuBudget=0;
        std::vector<std::uint32_t> nativeProtectedPages;
        std::vector<rhi::DrawIndexedIndirectArgs> nativeMixedArguments;
        rhi::BufferHandle nativeMixedArgs{};
        std::vector<std::uint32_t> nativeBaseClusters;
        std::vector<rhi::DrawIndexedIndirectArgs> nativeRootArguments;
        rhi::BufferHandle nativeRootArgs{};
        std::vector<std::uint32_t> nativeBasePages;
        std::vector<mesh::BlackMeshResidentDrawBatch> nativeBasePlan;
        std::vector<rhi::DrawIndexedIndirectArgs> nativeBaseArguments;
        rhi::BufferHandle nativeBaseArgs{};
    };
    using StreamingBindingMap = std::map<
        std::shared_ptr<const MeshData>, StreamingBinding,
        std::owner_less<std::shared_ptr<const MeshData>>>;
    StreamingBindingMap streamingBindings_;
    // Explicit bounded animated flat Scene lane. Kept separate from the
    // static atlas and the native-PBR skin binding to avoid stale static
    // culling, profiling and shadow assumptions.
    struct StreamedSkinBindingV1 {
        std::uint64_t sceneId=0;
        EntityHandle entity{};
        std::shared_ptr<const MeshData> owner;
        std::shared_ptr<const mesh::GpuLodHierarchy> hierarchy;
        std::shared_ptr<const mesh::BlackMeshPageLayout> layout;
        std::unique_ptr<mesh::BlackMeshVirtualGeometryRuntime> runtime;
        std::unique_ptr<mesh::BlackMeshPageSkinDeformerV1> deformer;
        std::vector<std::uint32_t> lossless,coarse;
        // Hold submitted posed buffers until the frame fence is proven.
        std::vector<std::unique_ptr<mesh::BlackMeshDeformedResidentBatch>> inFlight;
        std::size_t requiredJoints=0;
        std::uint64_t cpuBudget=0,gpuBudget=0,requestSerial=0,lastFence=0;
    };
    std::vector<std::unique_ptr<StreamedSkinBindingV1>> streamedSkins_;
    Renderer::StreamedSkinFrameStatsV1 streamedSkinStats_{};
    std::vector<MeshCacheEntry> meshCache;
    // Index by shared ownership (not raw address), permitting multiple
    // compatible-topology variants per owner without retaining either owner
    // or payload beyond its live atlas references.
    using SharedLodOwner = std::weak_ptr<const MeshData>;
    std::multimap<SharedLodOwner, std::weak_ptr<SharedLodAtlasGeometry>,
                  std::owner_less<SharedLodOwner>> sharedLodGeometryCache_;
    std::uint64_t sharedLodCandidatesExamined_ = 0;
    std::vector<GeometryBatch> geometryBatches;
    // H1.0F.4: reused per-frame draw-order buffers. Opaque/MASK remain in
    // scene order; BLEND classic-material batches are sorted back-to-front.
    std::vector<std::size_t> classicDrawOrder_;
    std::vector<horizon::TransparentDrawKeyV1> transparentDrawOrder_;
    std::uint64_t renderedSceneIdentity_ = 0;
    std::uint64_t renderedSceneRevision = 0;
    std::uint64_t renderedStructureRevision = 0;
    std::uint64_t renderedMeshRevision = 0;
    std::uint64_t renderedLodRevision = 0;
    std::uint64_t renderedLightingRevision = 0;
    std::uint64_t renderedAtmosphereRevision = 0;
    std::uint64_t renderedWeatherRevision_ = 0;
    std::uint64_t renderedBakedSkyRevision_ = 0;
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
    std::uint32_t classicBoundsCulled_=0;
    std::uint32_t blackHorizonLitDrawCalls_ = 0;
    std::array<std::uint32_t,4> horizonMaterialFamilyDrawsV1_{};
    bool pbrWorkSkipActive_=false;
    std::uint32_t pbrWorkSkipDraws_=0;
    unsigned localLightMode_=0,localLightPreparedMode_=0,sunShadowMode_=0,sunShadowDraws_=0;
    std::uint64_t sunShadowSubmittedTriangles_=0;
    static constexpr unsigned kSunShadowSize=1024;
    rhi::TextureHandle sunShadowDepth_{},sunShadowScratch_{};
    rhi::BufferHandle sunShadowUniform_{};
    static constexpr std::size_t kSunShadowUniformSlots=3;
    std::array<rhi::BufferHandle,kSunShadowUniformSlots> sunShadowUniformRing_{};
    std::array<std::uint64_t,kSunShadowUniformSlots> sunShadowUniformFences_{};
    std::size_t sunShadowUniformSlot_=0;
    bool sunShadowUniformRingEnabled_=false;
    unsigned sunShadowUniformAllocations_=0,sunShadowUniformUpdates_=0;
    rhi::PipelineHandle sunShadowPipeline_{};
    std::array<rhi::PipelineHandle,4> sunShadowMaskPipelines_{};
    math::Mat4 sunShadowMatrix_{};
    std::array<float,128> sunShadowParams_{};
    bool sunClipmap_=false;
    static constexpr unsigned kClipmapLevels=4,kClipmapPagesPerAxis=3,kClipmapPagesPerLevel=9,kClipmapPageCount=36;
    static constexpr unsigned kClipmapColumns=6,kClipmapRows=6,kClipmapMaxRows=8;
    static constexpr unsigned kClipmapPhysicalCapacity=kClipmapColumns*kClipmapMaxRows;
    unsigned nativeShadowPageTexelsV1_=128;
    unsigned ClipmapTile() const noexcept {return nativeShadowPageTexelsV1_+4;}
    horizon::DirectionalShadowPlanV1 sunClipmapPlan_{};
    std::array<math::Mat4,kClipmapPageCount> sunClipmapMatrices_{};
    unsigned sunClipmapPagesDrawn_=0,sunClipmapPagesReused_=0;
    bool sunClipmapCache_=false,sunClipmapValid_=false;
    bool sunClipmapFastPlan_=false,sunClipmapPlanHit_=false;
    bool sunClipmapPanPlan_=false,sunClipmapPanHit_=false;
    bool sunClipmapEmptyAlias_=false,sunClipmapHierarchyDemand_=false;
    bool sunClipmapPersistent_=false,sunClipmapAdaptiveAtlas_=false,sunShadowDepthOnly_=false;
    unsigned sunClipmapAtlasRows_=kClipmapRows,sunClipmapAtlasAllocations_=0;
    unsigned sunClipmapAtlasResizes_=0;
    std::uint64_t sunShadowAtlasFence_=0;
    struct ClipmapPhysicalTileV1 {
        horizon::DirectionalShadowPageV1 page{};
        std::uint64_t lastUse=0;
        bool valid=false;
    };
    std::array<ClipmapPhysicalTileV1,kClipmapPhysicalCapacity> sunClipmapTileHistory_{},sunClipmapPendingHistory_{};
    std::uint64_t sunClipmapHistoryClock_=0;
    unsigned sunClipmapHistoryHits_=0,sunClipmapHistoryEvictions_=0,sunClipmapHistoryRetained_=0;
    unsigned sunClipmapCommittedHistoryRetained_=0;
    bool sunClipmapCommittedClearTile_=false;
    unsigned sunClipmapUndemanded_=0,sunClipmapCommittedUndemanded_=0;
    unsigned sunClipmapDormant_=0,sunClipmapCommittedDormant_=0,sunClipmapRestored_=0;
    std::array<std::uint8_t,kClipmapPageCount> sunClipmapCommittedDemanded_{};
    std::array<std::uint8_t,kClipmapPageCount> sunClipmapDemanded_{};
    unsigned sunClipmapSharedEmptySlot_=UINT32_MAX,sunClipmapEmptyRepresentative_=UINT32_MAX;
    unsigned sunClipmapEmptyAliases_=0,sunClipmapPhysicalPages_=kClipmapPageCount;
    unsigned sunClipmapCommittedPhysicalPages_=kClipmapPageCount;
    std::uint64_t sunClipmapOverlapTests_=0;
    unsigned sunClipmapAssignmentsReused_=0;
    horizon::ShadowBoundsV1 sunClipmapCommittedBounds_{},sunClipmapPendingBounds_{};
    horizon::ShadowClipmapTableV1 sunClipmapCommittedTable_{},sunClipmapPendingTable_{};
    std::uint64_t sunClipmapPlanBuilds_=0;
    horizon::DirectionalShadowPlanV1 sunClipmapCommittedPlan_{};
    std::array<std::uint32_t,kClipmapPageCount> sunClipmapSlots_{},sunClipmapCommittedSlots_{};
    std::array<std::uint8_t,kClipmapPageCount> sunClipmapReusable_{};
    struct ClipCasterSnapshotV1 {
        std::shared_ptr<const MeshData> mesh;
        math::Mat4 world{};
        horizon::ShadowCasterV1 caster{};
    };
    std::unordered_map<std::uint64_t,ClipCasterSnapshotV1> sunClipmapCommittedCasters_,sunClipmapPendingCasters_;
    std::uint64_t sunClipmapCommittedScene_=0,sunClipmapPendingScene_=0;
    bool sunClipmapCommittedActive_=false;
    bool sunShadowActive_=false;
    struct SunShadowKeyV1 {
        std::uint64_t scene=0,structure=0,mesh=0,transform=0,lod=0,geometry=0;
        horizon::Float3 direction{};
        bool active=false;
        bool operator==(const SunShadowKeyV1&) const noexcept=default;
    };
    SunShadowKeyV1 sunShadowCommittedKey_{},sunShadowPendingKey_{},sunClipmapCommittedKey_{};
    bool sunShadowCacheEnabled_=false,sunShadowCacheValid_=false,sunShadowCacheHit_=false;
    bool sunShadowRecorded_=false;
    std::uint64_t sunShadowBoundsVertices_=0,sunShadowPrepareNs_=0;
    bool localLightClustered_=false;
    unsigned localLightBroadCount_=0;
    rhi::BufferHandle localLightsBuffer_{},localLightGridBuffer_{};
    rhi::ComputePipelineHandle localLightAssignPipeline_{},localLightTransformPipeline_{};
    rhi::BufferHandle localLightWorldBuffer_{};
    bool localLightGpuTransform_=false;
    unsigned localLightTransforms_=0;
    std::uint64_t localLightSceneId_=0,localLightRevision_=UINT64_MAX;
    math::Mat4 localLightView_{},localLightProjection_{};
    unsigned localLightWidth_=0,localLightHeight_=0,localLightCount_=0,localLightMaskWords_=0;
    std::uint64_t localLightBytes_=0,localLightGridBytes_=0;
    bool localLightPending_=false,localLightOrdered_=false;
    std::vector<std::uint32_t> localLightPackedCache_,localLightGridCache_;
    // Per-renderer reusable work/transaction scratch; never share with another
    // renderer or overwrite the accepted upload snapshot on failure.
    std::vector<std::uint32_t> localLightPackedWork_,localLightGridWork_;
    std::vector<std::uint32_t> localLightPackScratch_,localLightGridScratch_;
    std::vector<rhi::IDevice::OrderedBufferUpdateV1> localLightUpdatesWork_;
    std::uint32_t localLightAllocations_=0,localLightUploadRanges_=0;
    std::uint64_t localLightUploadBytes_=0,localLightPrepareNs_=0;
    std::uint32_t localLightDraws_=0,localLightBuilds_=0;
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
    bool editorFrameCompletion_ = false;
    bool editorDepthCapture_=true,editorShadowBindingReuse_=true;
    EditorViewportModeV1 editorViewportMode_=EditorViewportModeV1::Rendered;
    rhi::PipelineHandle editorVertexColorPipeline_{},editorWireframePipeline_{};
    std::vector<EntityHandle> editorHiddenEntities_;
    std::uint64_t editorHiddenScene_=0,editorHiddenRevision_=0,renderedEditorHiddenRevision_=0;
    std::size_t renderedSceneLiveCount_=0;

    static bool EditorEntityLess(EntityHandle a,EntityHandle b) noexcept {
        return a.index<b.index||(a.index==b.index&&a.generation<b.generation);
    }
    bool EditorOverrideSupported() const noexcept {
        return initialized&&device&&editorFrameCompletion_&&
            !offscreenReplay_&&!replayToneTargetEnabled_&&!gpuDrivenSupported&&
            device->SupportsCompletionWait()&&
            (device->BackendName()=="Direct3D 12"||device->Api()==rhi::Api::Vulkan)&&
            gpuSkinBindings_.empty()&&streamedSkins_.empty()&&streamingBindings_.empty()&&
            !giFloorMaterial_&&giSurfaceGroups_.empty()&&giWorldField_.empty()&&
            !giRegionEnabled_&&giLiveSnapshot_.empty();
    }
    bool EditorIsHidden(const Scene& scene,EntityHandle entity) const noexcept {
        return editorHiddenScene_==scene.IdentityV1()&&
            std::binary_search(editorHiddenEntities_.begin(),editorHiddenEntities_.end(),entity,EditorEntityLess);
    }
    bool EditorHiddenSlot(const Scene& scene,std::uint32_t slot) const noexcept {
        if(editorHiddenScene_!=scene.IdentityV1())return false;
        const auto it=std::lower_bound(editorHiddenEntities_.begin(),editorHiddenEntities_.end(),
            EntityHandle{slot,0},EditorEntityLess);
        return it!=editorHiddenEntities_.end()&&it->index==slot&&scene.IsAlive(*it);
    }
    void InvalidateEditorDisplay() noexcept {
        editorDepthFrame_={};
        temporalHasPrevious_=false;
        aerialCacheCandidate_=aerialCacheValid_=false;
        aerialDepthStable_=aerialDepthAge_=0;
        planetaryFrameValid_=false;
    }
    bool SetEditorViewportModeV1(EditorViewportModeV1 mode){
        if(mode!=EditorViewportModeV1::Rendered&&mode!=EditorViewportModeV1::VertexColor&&
           mode!=EditorViewportModeV1::Wireframe)return false;
        if(mode==editorViewportMode_)return true;
        if(mode!=EditorViewportModeV1::Rendered){
            if(!EditorOverrideSupported())return false;
            const bool wireframe=mode==EditorViewportModeV1::Wireframe;
            if(wireframe&&!device->SupportsWireframeRasterV1())return false;
            auto& target=wireframe?editorWireframePipeline_:editorVertexColorPipeline_;
            if(!target){
                auto desc=baseGraphicsPipelineDesc_;
                desc.renderTargetFormats[0]=rhi::TextureFormat::RGBA8_Unorm;
                desc.fillModeV1=wireframe?rhi::GraphicsFillModeV1::Wireframe:rhi::GraphicsFillModeV1::Solid;
                const auto next=device->CreatePipeline(desc);
                if(!next)return Fail("Editor display pipeline: "+device->LastError());
                target=next;
            }
        }
        editorViewportMode_=mode;InvalidateEditorDisplay();return true;
    }
    bool SetEditorHiddenEntitiesV1(const Scene& scene,std::span<const EntityHandle> hidden){
        if(hidden.size()>65536u||(!hidden.empty()&&!EditorOverrideSupported()))return false;
        try{
            std::vector<EntityHandle> next(hidden.begin(),hidden.end());
            for(auto entity:next)if(!scene.IsAlive(entity))return false;
            std::sort(next.begin(),next.end(),EditorEntityLess);
            next.erase(std::unique(next.begin(),next.end()),next.end());
            const std::uint64_t identity=next.empty()?0:scene.IdentityV1();
            if(identity==editorHiddenScene_&&next==editorHiddenEntities_)return true;
            if(editorHiddenRevision_==UINT64_MAX)return false;
            editorHiddenEntities_.swap(next);editorHiddenScene_=identity;++editorHiddenRevision_;
            InvalidateEditorDisplay();return true;
        }catch(const std::bad_alloc&){return false;}
    }
    std::uint64_t editorShadowMatrixWrites_=0,editorShadowMatrixReuses_=0,editorShadowBufferReuses_=0;
    rhi::BufferHandle editorDepthBuffer_{};
    std::uint64_t editorDepthBytes_=0;
    std::shared_ptr<std::vector<float>> editorDepthStorage_,editorDepthSpare_;
    EditorDepthFrameV1 editorDepthFrame_{};
    bool replayWarmupWait_=false,replayWarmupLutOnly_=false;
    unsigned replayPrePresentDelayMs_=0,replayPostPresentDelayMs_=0;
    ReplayReadbackModeV1 replayReadbackMode_=ReplayReadbackModeV1::Both;
    unsigned replayReadbackDelayMs_=0;
    bool offscreenReplay_=false;
    bool replayToneTargetEnabled_=false;
    bool replaySplitPresent_=false;
    rhi::TextureHandle replayToneTarget_{};
    bool blackMeshVisibilityFeedbackEnabled = false;
    std::vector<std::uint8_t> verificationPixels;
    bool verificationHdrEnabled_=false,verificationWeatherHdr_=false;
    bool atmosphereLutVerify_=false,atmosphereSkyReplayRebuild_=false;
    std::array<rhi::BufferHandle,3> atmosphereLutReadback_{};
    std::array<std::uint64_t,3> atmosphereLutHashes_{};
    std::vector<std::uint8_t> atmosphereSkyVerificationBytes_;
    rhi::BufferHandle verificationHdrBuffer_{};
    std::uint64_t verificationHdrBytes_=0;
    std::vector<std::uint8_t> verificationHdrPixels_;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::string adapterName = "Unknown adapter";
    mutable std::string lastError; // written by const Fail (errors are data)
    bool initialized = false;
    bool encoderRecoveryRequired_ = false;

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
    static constexpr auto& kHlslVertex=skin_gpu::graphics::kHlslVertex;
    static constexpr auto& kHlslPixel=skin_gpu::graphics::kHlslPixel;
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
    static constexpr auto& kGlslVertex=skin_gpu::graphics::kGlslVertex;
    static constexpr auto& kGlslPixel=skin_gpu::graphics::kGlslPixel;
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
    // the same text for the ordinary preview. Matrix/column-major derivation
    // matches the std140 GL rows; the explicit instance pipeline is separate.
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
    // Explicit WebGPU matrix layout: fragment stage remains the ordinary
    // WGSL module. The 64-byte per-instance WVP matches the native ABI.
    static constexpr char kWgslInstanceVertex[] = R"(struct VertexOutput {
    @builtin(position) position : vec4<f32>,
    @location(0) color : vec3<f32>,
}
@vertex
fn VSInstanced(@location(0) position : vec3<f32>, @location(1) color : vec3<f32>,
               @location(2) row0 : vec4<f32>, @location(3) row1 : vec4<f32>,
               @location(4) row2 : vec4<f32>, @location(5) row3 : vec4<f32>) -> VertexOutput {
    var output : VertexOutput;
    let wvp = mat4x4<f32>(row0,row1,row2,row3);
    output.position = wvp * vec4<f32>(position, 1.0);
    output.color = color;
    return output;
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

    static bool InvertTemporalMatrix(const math::Mat4& in,math::Mat4& out) {
        double a[4][8]{};
        for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){
            a[i][j]=in.at(i,j);if(!std::isfinite(a[i][j]))return false;
            a[i][j+4]=i==j?1.0:0.0;
        }
        for(unsigned i=0;i<4;++i){
            unsigned pivot=i;
            for(unsigned j=i+1;j<4;++j)if(std::abs(a[j][i])>std::abs(a[pivot][i]))pivot=j;
            if(std::abs(a[pivot][i])<1.e-12)return false;
            for(unsigned k=0;k<8;++k)std::swap(a[i][k],a[pivot][k]);
            const double scale=a[i][i];
            for(double& x:a[i])x/=scale;
            for(unsigned j=0;j<4;++j)if(j!=i){
                const double factor=a[j][i];
                for(unsigned k=0;k<8;++k)a[j][k]-=factor*a[i][k];
            }
        }
        for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){
            out.at(i,j)=float(a[i][j+4]);if(!std::isfinite(out.at(i,j)))return false;
        }
        return true;
    }
    bool EnsureTemporalTargets() {
        if(!temporalResolveEnabled_||temporalHistory_[0])return true;
        rhi::TextureDesc desc{};
        desc.width=width;desc.height=height;desc.format=rhi::TextureFormat::RGBA32_Float;
        desc.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget)|static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
        for(auto& h:temporalHistory_)h=device->CreateTexture(desc);
        desc.format=rhi::TextureFormat::Depth32_Float;
        desc.usage=static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
        temporalDepth_=device->CreateTexture(desc);
        if(!temporalHistory_[0]||!temporalHistory_[1]||!temporalDepth_)return Fail("Temporal targets: "+device->LastError());
        return true;
    }
    static bool TemporalSmallCameraMove(const math::Mat4& a,const math::Mat4& b) {
        double posA[3]{},posB[3]{},rotation=0;
        for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){
            posA[i]-=double(a.at(3,j))*a.at(i,j);
            posB[i]-=double(b.at(3,j))*b.at(i,j);
            rotation+=double(a.at(i,j))*b.at(i,j);
        }
        double dist=0;for(unsigned i=0;i<3;++i)dist+=(posA[i]-posB[i])*(posA[i]-posB[i]);
        return dist<=4.0&&rotation>=2.4;
    }

    struct WeatherTargetsV1 {
        rhi::TextureHandle color{},depth{},transport{},transportDepth{};
    };

    bool CreateWeatherTargetsForExtent(std::uint32_t targetWidth,std::uint32_t targetHeight,
                                       WeatherTargetsV1& targets) {
        if (!weatherHdrEnabled_) return true;
        rhi::TextureDesc color{};
        color.width=targetWidth;
        color.height=targetHeight;
        color.format=rhi::TextureFormat::RGBA16_Float;
        color.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                    static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
        if(verificationWeatherHdr_)color.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
        targets.color=device->CreateTexture(color);
        if (!targets.color) {
            Fail("H3.6B weather HDR target: "+device->LastError());
            return false;
        }
        rhi::TextureDesc depthDesc{};
        depthDesc.width=targetWidth;
        depthDesc.height=targetHeight;
        depthDesc.format=rhi::TextureFormat::Depth32_Float;
        depthDesc.usage=static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
        targets.depth=device->CreateTexture(depthDesc);
        if (!targets.depth) {
            Fail("H3.6B weather pass depth: "+device->LastError());
            return false;
        }
        if(weatherPlanetaryHalfResAllocated_){
            color.width=(targetWidth+1)/2;color.height=(targetHeight+1)/2;
            depthDesc.width=color.width;depthDesc.height=color.height;
            targets.transport=device->CreateTexture(color);
            targets.transportDepth=device->CreateTexture(depthDesc);
            if(!targets.transport||!targets.transportDepth) {
                Fail("Planetary transport targets: "+device->LastError());
                return false;
            }
        }
        return true;
    }

    void DestroyWeatherTargets(WeatherTargetsV1& targets) {
        if(targets.color)device->Destroy(targets.color);
        if(targets.depth)device->Destroy(targets.depth);
        if(targets.transport)device->Destroy(targets.transport);
        if(targets.transportDepth)device->Destroy(targets.transportDepth);
        targets={};
    }

    bool CreateWeatherTargets() {
        WeatherTargetsV1 targets{};
        if(!CreateWeatherTargetsForExtent(width,height,targets)) {
            DestroyWeatherTargets(targets);
            return false;
        }
        weatherHdrColor_=targets.color;weatherHdrDepth_=targets.depth;
        planetaryTransport_=targets.transport;planetaryTransportDepth_=targets.transportDepth;
        return true;
    }

    bool PrepareWeatherUniform(const Scene& scene) {
        if (!weatherHdrEnabled_) return true;
        // H3.6B-010: bounded, static AABB and unbounded physical fog.
        // All layers share one lighting source; add optical depths before
        // compositing once. No ordering or blending of already-fogged colors.
        // H3.6B-012: first isolated cloud adapter. Until joint optical
        // integration exists, reject mixed participating fog/cloud layers.
        const horizon::CloudLayerV1* activeCloud=nullptr;
        // Built-in providers are immutable after construction. A function-
        // local static avoids allocating thirteen providers and three hash
        // maps on every weather-uniform update; initialization is thread-safe
        // and all accesses in this pass are const.
        static const auto cloudRegistry=horizon::MakeBuiltinWeatherRegistryV1();
        for(const auto& cloud:scene.WeatherV1().cloudLayers) {
            if(!cloud.enabled)continue;
            if(cloud.blend!=horizon::WeatherBlendV1::Physical)
                return Fail("H3.6B unsupported cloud blend");
            if(cloud.densityId=="cloud.density.none" &&
               cloud.lightingId=="cloud.lighting.none")continue;
            const auto* density=cloudRegistry.FindDensity(cloud.densityId);
            const auto* lighting=cloudRegistry.FindLighting(cloud.lightingId);
            if(activeCloud || (cloud.densityId!=horizon::kCloudEllipsoidV1 &&
                               cloud.densityId!=horizon::kCloudLobedV1 &&
                               cloud.densityId!=horizon::kCloudDetailedV1 &&
                               cloud.densityId!=horizon::kCloudCellularV1 &&
                               cloud.densityId!=horizon::kCloudCumulusV1 &&
                               cloud.densityId!=horizon::kCloudPlanetaryV1) ||
               (cloud.lightingId!=horizon::kCloudConstantLightV1 &&
                cloud.lightingId!=horizon::kCloudSunLightV1 &&
                cloud.lightingId!=horizon::kCloudBroadLightV1 &&
                cloud.lightingId!="cloud.lighting.none") ||
               !density || !lighting || density->Version()!=cloud.densityVersion ||
               lighting->Version()!=cloud.lightingVersion ||
               !density->Validate(cloud.densityParameters) ||
               !lighting->Validate(cloud.lightingParameters))
                return Fail("H3.6B-014 supports one ellipsoid/lobed cloud with supported lighting");
            if(cloud.densityId==horizon::kCloudPlanetaryV1 && cloud.placement.bounded)
                return Fail("VQ015 planetary slice requires unbounded shell");
            activeCloud=&cloud;
        }
        // Engine PerspectiveFovRH is right-handed forward Z with m[2][2]
        // =-f/(f-n), m[3][2]=-nf/(f-n), and m[1][1]=cot(fovY/2).
        const float a=projection.at(2,2);
        const float b=projection.at(3,2);
        const float tanHalf=1.0f/projection.at(1,1);
        const float aspect=projection.at(1,1)/projection.at(0,0);
        const float nearPlane=b/a;
        const float farPlane=b/(a+1.0f);
        if (!std::isfinite(nearPlane) || !std::isfinite(farPlane) ||
            nearPlane<=0.0f || farPlane<=nearPlane ||
            !std::isfinite(tanHalf) || tanHalf<=0.0f ||
            !std::isfinite(aspect) || aspect<=0.0f)
            return Fail("H3.6B live weather camera parameters invalid");
        // 128-byte header, 32 layers of three vec4s, padded to 256-byte CBV alignment.
        static_assert(horizon::kWeatherMaxLayersV1==32);
        weatherCacheActive_=false;
        planetaryGradientActive_=false;
        weatherPlanetaryHalfResActive_=false;
        weatherCacheResolveNs_=0;
        std::array<float,448> packed{};
        packed[1]=nearPlane;
        packed[2]=farPlane;
        packed[4]=0.13f; packed[5]=0.20f; packed[6]=0.31f;
        for(int axis=0;axis<3;++axis) {
            packed[8+axis]=-view.at(axis,2);
            packed[12+axis]=view.at(axis,0);
            packed[16+axis]=view.at(axis,1);
        }
        packed[11]=tanHalf;
        packed[15]=aspect;
        packed[19]=0.5f; // explicit scene HDR opaque-coverage threshold
        packed[31]=(weatherAdaptiveMarch_?1.f:0.f)+(weatherEmptySpaceSkip_?2.f:0.f); // independent weather flags
        math::Vec3 cameraWorld{};
        double cameraFov=0.0,cameraNear=0.0;
        if(!mesh::BlackMeshLodRuntime::ComputeCameraState(
               view,projection,cameraWorld,cameraFov,cameraNear))
            return Fail("H3.6B weather camera inversion failed");
        packed[22]=1.0f; // array mode (standalone single-layer oracle uses 0)
        std::size_t layerCount=0;
        const auto packLayer=[&](const horizon::ExponentialHeightFogV1& model,
                                 const horizon::WeatherPlacementV1& place) {
            if(!horizon::Validate(model) || layerCount>=horizon::kWeatherMaxLayersV1)
                return false;
            const std::size_t b=32+12*layerCount;
            packed[b]=model.densityPerMeter;
            packed[b+1]=model.heightFalloffPerMeter;
            packed[b+2]=model.startDistanceMeters;
            packed[b+3]=model.maxDistanceMeters;
            const float camera[3]={cameraWorld.x,cameraWorld.y,cameraWorld.z};
            packed[b+7]=static_cast<float>(double(camera[1])-place.originMeters[1]-
                                           model.referenceHeightMeters);
            if(!std::isfinite(packed[b+7]))return false;
            if(place.bounded) {
                for(int axis=0;axis<3;++axis) {
                    const double offset=double(place.originMeters[axis])-camera[axis];
                    packed[b+4+axis]=static_cast<float>(offset+place.localMinMeters[axis]);
                    packed[b+8+axis]=static_cast<float>(offset+place.localMaxMeters[axis]);
                    if(!std::isfinite(packed[b+4+axis]) ||
                       !std::isfinite(packed[b+8+axis]) ||
                       packed[b+4+axis]>packed[b+8+axis])return false;
                }
                packed[b+11]=1.0f;
            }
            packed[7]=(std::max)(packed[7],model.maxDistanceMeters);
            ++layerCount;
            return true;
        };
        const auto& layers=scene.WeatherV1().fogLayers;
        // Preserve the original opt-in demonstration fallback only for an
        // entirely empty list. Explicit disabled/no-op layers mean no fog.
        if(!nativeHorizonProfile_ && layers.empty() && !activeCloud &&
           !packLayer(horizon::ExponentialHeightFogV1{0.006f,0,0,0,100},{}))
            return Fail("H3.6B fog fallback packing");
        for(const auto& fog:layers) {
            if(!fog.enabled)continue;
            if(fog.blend!=horizon::WeatherBlendV1::Physical || fog.modelVersion!=1)
                return Fail("H3.6B unsupported fog blend/version");
            if(fog.modelId=="fog.none" && fog.parameters.empty())continue;
            if(fog.modelId!="fog.height.exp" || fog.parameters.size()!=5)
                return Fail("H3.6B unsupported fog provider");
            const auto& a=fog.parameters;
            if(!packLayer(horizon::ExponentialHeightFogV1{a[0],a[1],a[2],a[3],a[4]},
                          fog.placement))
                return Fail("H3.6B invalid fog layer GPU packing");
        }
        packed[23]=static_cast<float>(layerCount);
        if(activeCloud) {
            // Native profile supports overlapping height layers with a shared
            // sky source. Preserve the historical legacy configuration contract.
            if(layerCount!=0 && (!weatherSkyFog_ ||
                (!nativeHorizonProfile_&&(layerCount!=1||packed[43]>0.5f))))
                return Fail("Joint sky fog/cloud requires sky lighting (legacy: one unbounded height layer)");
            // The last two records in mode5 overlap the historical solar/gradient
            // metadata slots (403..415). Never silently overwrite authored fog.
            if(activeCloud->densityId==horizon::kCloudPlanetaryV1&&layerCount>30)
                return Fail("Planetary cloud/fog composition supports up to 30 active height layers");
            // Caller-owned simulation time keeps captures deterministic and
            // permits explicit pause/seek without editing the Scene.
            if(activeCloud->densityId==horizon::kCloudPlanetaryV1){
                const auto& dp=activeCloud->densityParameters;
                const float cam[]={cameraWorld.x,cameraWorld.y,cameraWorld.z};
                std::array<double,3> p{};
                for(int i=0;i<3;++i){
                    p[i]=double(cam[i])-activeCloud->placement.originMeters[i];
                    const double offset=double(activeCloud->placement.windMetersPerSecond[i])*
                        (double(weatherTimeSeconds_)+activeCloud->placement.timeOffsetSeconds);
                    if(!std::isfinite(p[i])||std::abs(p[i])>1.e9||!std::isfinite(offset)||std::abs(offset)>1.e9)
                        return Fail("VQ015 planetary coordinate budget exceeded");
                    packed[416+i]=static_cast<float>(p[i]);
                    packed[424+i]=static_cast<float>(offset);
                    packed[432+i]=0.f;
                }
                const auto& lp=activeCloud->lightingParameters;
                if(activeCloud->lightingId==horizon::kCloudSunLightV1 ||
                   activeCloud->lightingId==horizon::kCloudBroadLightV1){
                    auto light=scene.LightingV1();
                    const auto& atmosphere=scene.AtmosphereV1();
                    // First lighting slice: representative mid-shell atmospheric attenuation.
                    if(atmosphere.enabled && !horizon::AttenuateSceneSunAtCameraAltitudeV1(
                        scene.LightingV1(),atmosphere,.5f*(dp[1]+dp[2]),light))
                        return Fail("VQ015 planetary atmospheric sunlight failed");
                    const auto& sun=light.sun.directional;
                    const double norm=std::hypot(double(sun.directionToLight[0]),
                        double(sun.directionToLight[1]),double(sun.directionToLight[2]));
                    if(!std::isfinite(norm)||norm<=0)return Fail("VQ015 invalid sun direction");
                    const double g=std::abs(double(lp[1])),maxPhase=(1+g)/((1-g)*(1-g));
                    for(int i=0;i<3;++i){
                        const double ambient=light.environment.ambientRadiance[i];
                        const double direct=light.sun.enabled?double(sun.color[i])*sun.illuminanceLux*.07957747154594767:0;
                        if(!std::isfinite(ambient)||!std::isfinite(direct)||ambient<0||direct<0||
                           ambient+direct*maxPhase>65504)return Fail("VQ015 planetary source exceeds HDR budget");
                        packed[432+i]=static_cast<float>(ambient);
                        packed[436+i]=static_cast<float>(direct);
                        packed[440+i]=static_cast<float>(sun.directionToLight[i]/norm);
                    }
                    packed[435]=1.f;packed[439]=lp[1];packed[443]=lp[0];
                    packed[447]=lp.size()==3?lp[2]:0.f;
                }else if(activeCloud->lightingId==horizon::kCloudConstantLightV1){
                    for(int i=0;i<3;++i)packed[432+i]=lp[i];
                }
                packed[419]=5.f; // distinct planetary dispatch, never local/cache path
                packed[420]=dp[0];packed[421]=dp[1];packed[422]=dp[2];packed[423]=dp[5];
                packed[427]=dp[6];packed[431]=dp[3];packed[444]=dp[4];
                packed[428]=static_cast<float>(std::hypot(p[0],p[1],p[2])-dp[0]);
                packed[429]=weatherFastPlanetary_?1.f:0.f;
                packed[430]=weatherAnalyticPlanetarySolar_?1.f:0.f;
                weatherPlanetaryHalfResActive_=weatherPlanetaryHalfRes_&&(width>1||height>1);
                packed[445]=weatherPlanetaryHalfResActive_?2.f:(planetaryZeroWork_?1.f:0.f);
                packed[446]=(weatherExactPlanetary_?1.f:0.f)+(weatherPlanetaryLatticeCache_?2.f:0.f)+(weatherPlanetaryCornerHash_?4.f:0.f)+((solarMotionEnabled_&&solarMotionDebug_)?16.f:0.f);
                packed[403]=planetarySolarReuse_?1.f:0.f; // mode5 unused fogLayers[92].w
                packed[7]=1000000.f; // bounded planetary sky path, metres
                if(planetaryGradientEnabled_&&planetarySpecialization_&&(!jointGradientSolarEnabled_||device->ShaderLanguage()!="hlsl")&&
                   (!jointGradientSolarEnabled_||dp[3]<=.30f||dp[3]>=1.f)&&!weatherFastPlanetary_&&!weatherAnalyticPlanetarySolar_&&
                   !weatherPlanetaryHalfResActive_&&!weatherExactPlanetary_&&!weatherPlanetaryLatticeCache_&&!weatherPlanetaryCornerHash_&&
                   !ResolvePlanetaryGradientAtlas(packed))return false;
            } else {
            horizon::Float3 origin{},source{};
            if(!horizon::ResolveCloudOriginV1(activeCloud->placement,weatherTimeSeconds_,origin))
                return Fail("H3.6B-013 cloud transform evaluation failed");
            if(activeCloud->lightingId==horizon::kCloudSunLightV1 ||
               activeCloud->lightingId==horizon::kCloudBroadLightV1) {
                auto light=scene.LightingV1();
                const auto& atmosphere=scene.AtmosphereV1();
                if(atmosphere.enabled) {
                    float altitude=0;
                    if(!horizon::ResolveAtmosphereCameraAltitudeV1(atmosphere,origin[1],altitude) ||
                       !horizon::AttenuateSceneSunAtCameraAltitudeV1(
                            scene.LightingV1(),atmosphere,altitude,light))
                        return Fail("H3.6B-013 cloud atmospheric sun evaluation failed");
                }
                const auto& sun=light.sun.directional;
                const auto& lp=activeCloud->lightingParameters;
                const double length=std::sqrt(double(sun.directionToLight[0])*sun.directionToLight[0]+
                    double(sun.directionToLight[1])*sun.directionToLight[1]+
                    double(sun.directionToLight[2])*sun.directionToLight[2]);
                if(!std::isfinite(length)||length<=0)
                    return Fail("H3.6B-013 cloud invalid sun direction");
                constexpr double invFourPi=.07957747154594767;
                const double absG=std::abs(double(lp[1]));
                const double maxPhase=(1+absG)/((1-absG)*(1-absG));
                for(int i=0;i<3;++i){
                    const double ambient=light.environment.ambientRadiance[i];
                    const double direct=light.sun.enabled?double(sun.color[i])*sun.illuminanceLux*invFourPi:0;
                    if(!std::isfinite(ambient)||!std::isfinite(direct)||
                       ambient<0||direct<0||ambient+direct*maxPhase>65504)
                        return Fail("H3.6B-013 cloud source exceeds finite HDR16F range");
                    source[i]=static_cast<float>(ambient);
                    packed[436+i]=static_cast<float>(direct);
                    packed[440+i]=static_cast<float>(sun.directionToLight[i]/length);
                }
                packed[435]=1.f; // independent sunlight provider
                packed[439]=lp[1];
                packed[443]=lp[0];
                packed[447]=lp.size()==3?lp[2]:0.f;
            } else if(!cloudRegistry.FindLighting(activeCloud->lightingId)->Evaluate(
                       {},activeCloud->lightingParameters,source))
                return Fail("H3.6B-013 cloud constant light evaluation failed");
            const auto& dp=activeCloud->densityParameters;
            const float cam[]={cameraWorld.x,cameraWorld.y,cameraWorld.z};
            for(int i=0;i<3;++i) {
                const double center=double(origin[i])-cam[i];
                if(!std::isfinite(center)||std::abs(center)>100000.0)
                    return Fail("H3.6B-012 cloud outside camera-relative numerical budget");
                packed[416+i]=static_cast<float>(center);
                packed[420+i]=1.0f/dp[i];
                float lo=-dp[i],hi=dp[i];
                if(activeCloud->placement.bounded) {
                    lo=(std::max)(lo,activeCloud->placement.localMinMeters[i]);
                    hi=(std::min)(hi,activeCloud->placement.localMaxMeters[i]);
                }
                packed[424+i]=static_cast<float>(center+lo);
                packed[428+i]=static_cast<float>(center+hi);
                packed[432+i]=source[i];
            }
            packed[419]=weatherFastSolar_?2.0f:1.0f;
            if(weatherDensityCache_&&activeCloud->densityId==horizon::kCloudCumulusV1){
                const std::array<float,3> key{dp[5],dp[6],dp[7]};
                const auto resolveBegin=std::chrono::steady_clock::now();
                const bool resolved=ResolveWeatherDensityCache(key);
                weatherCacheResolveNs_=std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now()-resolveBegin).count();
                if(!resolved)return false;
                // Never bind an atlas baked for a different authored shape.
                weatherCacheActive_=weatherCache_&&key==weatherCacheKey_;
                if(weatherCacheActive_)packed[419]+=2.f;
            }
            packed[423]=dp[3];
            packed[444]=dp.size()>=6?dp[5]:0.f;
            packed[445]=dp.size()>=7?dp[6]:0.f;
            packed[446]=dp.size()==8?dp[7]:0.f;
            packed[427]=dp[4];
            packed[431]=activeCloud->densityId==horizon::kCloudCumulusV1?1.f:0.f;
            packed[7]=100000.0f; // explicit finite sky integration horizon
            }
        }
        // H3.6B-009: unit scattering albedo, isotropic authored ambient,
        // HG directional sunlight; hold illumination constant along each ray.
        // Use original Scene sun, never the already attenuated surface copy.
        if(weatherSkyFog_ && (!nativeHorizonProfile_||layerCount!=0)) {
            const auto& atmosphere=scene.AtmosphereV1();
            const auto& sun=scene.LightingV1().sun;
            if(!atmosphere.enabled)return Fail("Sky-lit fog requires Scene atmosphere");
            // Representative horizontal sky radiance perpendicular to Sun.
            // Fixed reference altitude prevents recomputing CPU LUT samples
            // while flying. This is an art-directed ambient approximation.
            if(!skyFogSourceValid_ || skyFogAtmosphere_!=atmosphere || skyFogSun_!=sun) {
                const auto& d=sun.directional.directionToLight;
                const float len=std::sqrt(d[0]*d[0]+d[2]*d[2]);
                const horizon::Float3 ray=len>1.e-6f?
                    horizon::Float3{-d[2]/len,0,d[0]/len}:horizon::Float3{1,0,0};
                const float altitude=(std::min)(100.0f,
                    .5f*(atmosphere.settings.atmosphereRadiusMeters-atmosphere.settings.planetRadiusMeters));
                const horizon::Float3 position{0,atmosphere.settings.planetRadiusMeters+altitude,0};
                horizon::Float3 rgb{};
                if(!horizon::EvaluateAtmosphereBackgroundRadianceLutApproxV1(
                       atmosphere.settings,sun,position,ray,rgb))
                    return Fail("Sky-lit fog atmosphere radiance failed");
                for(float c:rgb)if(!std::isfinite(c)||c<0||c>65504)
                    return Fail("Sky-lit fog radiance exceeds HDR16F range");
                skyFogRadiance_=rgb;skyFogAtmosphere_=atmosphere;
                skyFogSun_=sun;skyFogSourceValid_=true;
            }
            for(int ch=0;ch<3;++ch)packed[4+ch]=skyFogRadiance_[ch];
        } else if(weatherSceneLighting_ && (!nativeHorizonProfile_||layerCount!=0)) {
            auto light=scene.LightingV1();
            const auto& atmosphere=scene.AtmosphereV1();
            if(atmosphere.enabled) {
                float altitude=0.0f;
                if(!horizon::ResolveAtmosphereCameraAltitudeV1(
                       atmosphere,cameraWorld.y,altitude) ||
                   !horizon::AttenuateSceneSunAtCameraAltitudeV1(
                       scene.LightingV1(),atmosphere,altitude,light))
                    return Fail("H3.6B fog illumination atmosphere evaluation failed");
            }
            const auto& sun=light.sun.directional;
            const double norm=std::sqrt(double(sun.directionToLight[0])*sun.directionToLight[0]+
                double(sun.directionToLight[1])*sun.directionToLight[1]+
                double(sun.directionToLight[2])*sun.directionToLight[2]);
            if(!std::isfinite(norm) || norm<=0.0)
                return Fail("H3.6B fog invalid sun direction");
            constexpr double invFourPi=0.07957747154594767;
            constexpr float g=0.35f;
            constexpr double maxPhase=(1.0+g)/((1.0-g)*(1.0-g));
            for(int ch=0;ch<3;++ch) {
                const double ambient=light.environment.ambientRadiance[ch];
                const double direct=light.sun.enabled ?
                    double(sun.color[ch])*sun.illuminanceLux*invFourPi : 0.0;
                if(!std::isfinite(ambient) || !std::isfinite(direct) ||
                   ambient<0.0 || direct<0.0 || ambient+direct*maxPhase>65504.0)
                    return Fail("H3.6B fog source exceeds finite HDR16F range");
                packed[4+ch]=static_cast<float>(ambient);
                packed[24+ch]=static_cast<float>(direct);
                packed[28+ch]=static_cast<float>(sun.directionToLight[ch]/norm);
            }
            packed[27]=g;
        }
        // Reserved legacy single-layer density is unused in native array mode.
        // Only the opt-in combined shaders consume this flag.
        packed[0]=nativeHorizonProfile_&&aerialPerspectiveEnabled_&&jointSkyEnabled_?1.f:0.f;
        planetaryPendingPacked_=packed;
        const auto slot=weatherUniformCursor_;
        if(weatherUniformFences_[slot] &&
           !device->WaitForValue(weatherUniformFences_[slot]))
            return Fail("H3.6B weather UBO ring wait: "+device->LastError());
        auto& ubo=weatherUniforms_[slot];
        if(!ubo) {
            rhi::BufferDesc desc{};
            desc.sizeBytes=sizeof(packed);
            desc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Uniform);
            desc.residency=rhi::MemoryResidency::HostVisible;
            desc.initialData=packed.data();
            desc.persistentMap=true;
            ubo=device->CreateBuffer(desc);
            if(!ubo)return Fail("H3.6B weather UBO: "+device->LastError());
        } else if(!device->UpdateBuffer(ubo,0,packed.data(),sizeof(packed))) {
            return Fail("H3.6B weather UBO update: "+device->LastError());
        }
        activeWeatherUniform_=ubo;
        return true;
    }

    // Build on the render thread before command recording. Retain successful
    // pipelines for device lifetime, never substitute a lower-quality shader.
    bool EnsureAerialCacheResources(){
        if(aerialCacheUnavailable_||!render::IsValidExtent(aerialCacheExtent_))return false;
        const auto make=[&](bool build){
            auto& pipelineHandle=build?aerialCacheBuildPipeline_:aerialCachePipeline_;
            auto& shaderHandle=build?aerialCacheBuildPixel_:aerialCachePixel_;
            if(pipelineHandle)return true;
            const bool gl=device->ShaderLanguage()=="glsl";
            const char* source=build?(gl?horizon::shaders::kAtmosphereAerialBuildPixelGlsl:horizon::shaders::kAtmosphereAerialBuildPixelHlsl):
                (gl?horizon::shaders::kAtmosphereAerialCachedPixelGlsl:horizon::shaders::kAtmosphereAerialCachedPixelHlsl);
            if(!shaderHandle)shaderHandle=device->CreateShader(rhi::ShaderStage::Pixel,source,std::strlen(source),"PSMain","ps_5_0");
            if(!shaderHandle)return false;
            const unsigned slots[]={3,5,7,9,10,11,12,8};
            rhi::GraphicsResourceBindingV1 bindings[8]{};
            for(unsigned i=0;i<8;++i){
                bindings[i].binding=slots[i];
                if(slots[i]==5||slots[i]==9||slots[i]==10)bindings[i].kind=rhi::GraphicsResourceKindV1::UniformBuffer;
            }
            const rhi::GraphicsResourceLayoutV1 layout{1,bindings,build?7u:8u};
            auto desc=baseGraphicsPipelineDesc_;desc.pixelShader=shaderHandle;
            desc.renderTargetFormats[0]=build?rhi::TextureFormat::RGBA32_Float:rhi::TextureFormat::RGBA16_Float;
            desc.depthTest=false;desc.depthWrite=false;desc.graphicsResourceLayoutV1=&layout;
            pipelineHandle=device->CreatePipeline(desc);return bool(pipelineHandle);
        };
        if(!aerialCacheColor_){
            rhi::TextureDesc td{};td.width=aerialCacheExtent_.width;td.height=aerialCacheExtent_.height;td.format=rhi::TextureFormat::RGBA32_Float;
            td.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget)|static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
            auto color=device->CreateTexture(td);
            td.format=rhi::TextureFormat::Depth32_Float;td.usage=static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
            auto depthTarget=color?device->CreateTexture(td):rhi::TextureHandle{};
            if(!color||!depthTarget){if(color)device->Destroy(color);if(depthTarget)device->Destroy(depthTarget);aerialCacheUnavailable_=true;return false;}
            aerialCacheColor_=color;aerialCacheDepth_=depthTarget;
        }
        if(!make(true)||!make(false)){aerialCacheUnavailable_=true;return false;}
        return true;
    }
    std::array<float,15> AerialCacheCameraKey() const noexcept {
        // Exactly the camera inputs consumed by the finite-depth shader.
        // Its spherical local-Y atmosphere is independent of absolute X/Z.
        std::array<float,15> key{};
        key[0]=atmosphereGpu_.activeCameraAltitudeMeters;
        key[1]=planetaryPendingPacked_[1];key[2]=planetaryPendingPacked_[2];
        std::copy_n(planetaryPendingPacked_.begin()+8,12,key.begin()+3);
        return key;
    }
    void PrepareAerialCache(const Scene& scene){
        aerialCacheBuild_=aerialCacheHit_=aerialRefreshBuild_=false;
        aerialCacheExtent_={};
        // One checked transport extent is shared by allocation, graph and
        // viewport. Larger extents or unsupported hardware retain the exact reference.
        aerialCacheEligible_=aerialPerspectiveActive_&&!aerialFogActive_&&!aerialPlanetaryActive_&&aerialCacheEnabled_&&
            !aerialCacheUnavailable_&&render::TryAerialCacheExtent({width,height},aerialCacheExtent_);
        if(!aerialCacheEligible_){aerialCacheCandidate_=aerialCacheValid_=false;aerialDepthStable_=aerialDepthAge_=0;return;}
        aerialDepthPending_={{scene.IdentityV1(),scene.StructureRevision(),scene.TransformRevision(),scene.MeshRevision(),scene.LodRevision()},view};
        const auto& sun=scene.LightingV1().sun;
        const auto cameraKey=AerialCacheCameraKey();
        const bool same=aerialCacheCandidate_&&
            std::memcmp(aerialCacheCameraKey_.data(),cameraKey.data(),sizeof(cameraKey))==0&&
            aerialCacheAtmosphere_==scene.AtmosphereV1()&&aerialCacheSunDirection_==sun.directional.directionToLight&&
            aerialCacheSunEnabled_==sun.enabled;
        if(!same){aerialCacheCandidate_=aerialCacheValid_=false;aerialDepthStable_=aerialDepthAge_=0;return;}
        // Require two consecutive stable frames before investing in the atlas.
        if(aerialCacheValid_){
            // Four prior successfully submitted stable depth keys, plus
            // the current frame, and at least eight submits since build.
            // This is a refresh heuristic, never a correctness criterion.
            if(aerialRefreshEnabled_&&aerialDepthAge_>=8&&aerialDepthStable_>=4&&
                aerialDepthPending_==aerialDepthLast_&&!(aerialDepthPending_==aerialDepthBuilt_)){
                aerialCacheBuild_=aerialRefreshBuild_=true;
            }else aerialCacheHit_=true;
            return;
        }
        if(EnsureAerialCacheResources())aerialCacheBuild_=true;
        else aerialCacheEligible_=false;
    }
    bool EnsureJointSolarPipeline(bool sparse=false,bool coherent=false,bool gradient=false,bool empty=false,bool opaque=false,bool probe=false){
        auto& selectedPipeline=probe?aerialPlanetaryReplayProbeSolarPipeline_:opaque?aerialPlanetaryOpaqueSolarPipeline_:empty?aerialPlanetaryEmptySolarPipeline_:(gradient?aerialPlanetaryGradientSolarPipeline_:(coherent?aerialPlanetaryCoherentSolarPipeline_:(sparse?aerialPlanetarySparseSolarPipeline_:aerialPlanetarySolarPipeline_)));
        auto& selectedPixel=probe?aerialPlanetaryReplayProbeSolarPixel_:opaque?aerialPlanetaryOpaqueSolarPixel_:empty?aerialPlanetaryEmptySolarPixel_:(gradient?aerialPlanetaryGradientSolarPixel_:(coherent?aerialPlanetaryCoherentSolarPixel_:(sparse?aerialPlanetarySparseSolarPixel_:aerialPlanetarySolarPixel_)));
        if(selectedPipeline)return true;
        const char* src=probe?horizon::shaders::kAtmosphereAerialPlanetarySolarReplayProbePixelGlsl:
            opaque?horizon::shaders::kAtmosphereAerialPlanetarySolarOpaquePixelGlsl:
            empty?horizon::shaders::kAtmosphereAerialPlanetarySolarEmptyPixelGlsl:
            gradient?horizon::shaders::kAtmosphereAerialPlanetarySolarGradientPixelGlsl:
            coherent?horizon::shaders::kAtmosphereAerialPlanetarySolarCoherentPixelGlsl:
            sparse?horizon::shaders::kAtmosphereAerialPlanetarySolarSparsePixelGlsl:
            device->ShaderLanguage()=="hlsl"?horizon::shaders::kAtmosphereAerialPlanetarySolarPixelHlsl:
            horizon::shaders::kAtmosphereAerialPlanetarySolarPixelGlsl;
        if(!selectedPixel)selectedPixel=device->CreateShader(rhi::ShaderStage::Pixel,src,std::strlen(src),"PSMain","ps_5_0");
        if(!selectedPixel)return Fail("Joint solar shader: "+device->LastError());
        const rhi::GraphicsResourceBindingV1 bindings[]={
            {3,rhi::GraphicsResourceKindV1::SampledTexture2D},{5,rhi::GraphicsResourceKindV1::UniformBuffer},
            {7,rhi::GraphicsResourceKindV1::SampledTexture2D},{9,rhi::GraphicsResourceKindV1::UniformBuffer},
            {10,rhi::GraphicsResourceKindV1::UniformBuffer},{11,rhi::GraphicsResourceKindV1::SampledTexture2D},
            {12,rhi::GraphicsResourceKindV1::SampledTexture2D},{14,rhi::GraphicsResourceKindV1::ReadOnlyStorageBuffer},
            {15,rhi::GraphicsResourceKindV1::ReadOnlyStorageBuffer}};
        const rhi::GraphicsResourceLayoutV1 layout{1,bindings,9};
        const rhi::GraphicsResourceBindingV1 gradientBindings[]={{3,rhi::GraphicsResourceKindV1::SampledTexture2D},{5,rhi::GraphicsResourceKindV1::UniformBuffer},
            {7,rhi::GraphicsResourceKindV1::SampledTexture2D},{8,rhi::GraphicsResourceKindV1::SampledTexture2D},{9,rhi::GraphicsResourceKindV1::UniformBuffer},
            {10,rhi::GraphicsResourceKindV1::UniformBuffer},{11,rhi::GraphicsResourceKindV1::SampledTexture2D},{12,rhi::GraphicsResourceKindV1::SampledTexture2D},
            {14,rhi::GraphicsResourceKindV1::ReadOnlyStorageBuffer},{15,rhi::GraphicsResourceKindV1::ReadOnlyStorageBuffer}};
        const rhi::GraphicsResourceLayoutV1 gradientLayout{1,gradientBindings,10};
        auto pd=baseGraphicsPipelineDesc_;pd.pixelShader=selectedPixel;
        pd.renderTargetFormats[0]=rhi::TextureFormat::RGBA16_Float;pd.depthTest=false;pd.depthWrite=false;pd.graphicsResourceLayoutV1=(gradient||empty)?&gradientLayout:&layout;
        selectedPipeline=device->CreatePipeline(pd);
        return selectedPipeline?true:Fail("Joint solar pipeline: "+device->LastError());
    }
    bool EnsureAerialPerspectivePipeline(){
        auto& selectedPipeline=aerialPlanetaryActive_?aerialPlanetaryPipeline_:aerialFogActive_?aerialFogPipeline_:aerialPerspectivePipeline_;
        auto& selectedPixel=aerialPlanetaryActive_?aerialPlanetaryPixel_:aerialFogActive_?aerialFogPixel_:aerialPerspectivePixel_;
        if(selectedPipeline)return true;
        const bool hlsl=device->ShaderLanguage()=="hlsl";
        const char* source=aerialPlanetaryActive_?(hlsl?horizon::shaders::kAtmosphereAerialPlanetaryPixelHlsl:horizon::shaders::kAtmosphereAerialPlanetaryPixelGlsl):
            aerialFogActive_?(hlsl?horizon::shaders::kAtmosphereAerialFogPixelHlsl:horizon::shaders::kAtmosphereAerialFogPixelGlsl):
            (hlsl?horizon::shaders::kAtmosphereAerialPixelHlsl:horizon::shaders::kAtmosphereAerialPixelGlsl);
        if(!selectedPixel)selectedPixel=device->CreateShader(rhi::ShaderStage::Pixel,source,std::strlen(source),"PSMain","ps_5_0");
        if(!selectedPixel)return Fail("Aerial perspective shader: "+device->LastError());
        rhi::GraphicsResourceBindingV1 bindings[7]{};
        const unsigned slots[]={3,5,7,9,10,11,12};
        for(unsigned i=0;i<7;++i){
            bindings[i].binding=slots[i];
            if(slots[i]==5||slots[i]==9||slots[i]==10)bindings[i].kind=rhi::GraphicsResourceKindV1::UniformBuffer;
        }
        const rhi::GraphicsResourceLayoutV1 layout{1,bindings,7};
        auto desc=baseGraphicsPipelineDesc_;
        desc.pixelShader=selectedPixel;
        desc.renderTargetFormats[0]=rhi::TextureFormat::RGBA16_Float;
        desc.depthTest=false;desc.depthWrite=false;desc.graphicsResourceLayoutV1=&layout;
        selectedPipeline=device->CreatePipeline(desc);
        return selectedPipeline?true:Fail("Aerial perspective pipeline: "+device->LastError());
    }
    // Exact subset of the universal transport, selected from validated packed
    // scene state, not the adapter identity or verification mode.
    bool UseSimpleWeather() const noexcept {
        const auto& p=planetaryPendingPacked_;
        return device->ShaderLanguage()=="hlsl"&&p[23]==0.f&&
            (p[419]==0.f||((p[419]==1.f||p[419]==2.f)&&p[435]==0.f&&
                p[444]==0.f&&p[445]==0.f&&p[446]==0.f));
    }
    bool EnsureWeatherPipeline(bool specialized,bool experimental=false,bool simple=false) {
        auto& pipelineHandle=simple?weatherSimplePipeline_:specialized?(experimental?planetaryExperimentalPipeline_:planetaryReferencePipeline_):weatherPipeline_;
        auto& shaderHandle=simple?weatherSimpleShader_:specialized?(experimental?planetaryExperimentalShader_:planetaryReferenceShader_):weatherPixelShader_;
        if(pipelineHandle)return true;
        const auto start=std::chrono::steady_clock::now();
        const bool hlsl=device->ShaderLanguage()=="hlsl";
        const char* source=simple?horizon::shaders::kWeatherSimpleHlsl:specialized?
            (experimental?(hlsl?horizon::shaders::kPlanetaryReferenceHlsl:horizon::shaders::kPlanetaryReferenceGlsl):
                (hlsl?horizon::shaders::kPlanetaryCleanHlsl:horizon::shaders::kPlanetaryCleanGlsl)):
            (hlsl?horizon::shaders::kWeatherPerPixelHlsl:horizon::shaders::kWeatherPerPixelGlsl);
        if(!shaderHandle)shaderHandle=device->CreateShader(rhi::ShaderStage::Pixel,source,std::strlen(source),"PSMain","ps_5_0");
        if(!shaderHandle)return Fail("Weather shader: "+device->LastError());
        rhi::GraphicsResourceBindingV1 bindings[4]{};
        bindings[0].binding=3;bindings[1].binding=5;
        bindings[1].kind=rhi::GraphicsResourceKindV1::UniformBuffer;
        bindings[2].binding=7;bindings[3].binding=8;
        const rhi::GraphicsResourceLayoutV1 layout{1,bindings,4};
        rhi::PipelineDesc desc=baseGraphicsPipelineDesc_;
        desc.pixelShader=shaderHandle;desc.renderTargetFormats[0]=rhi::TextureFormat::RGBA16_Float;
        desc.depthTest=false;desc.depthWrite=false;desc.graphicsResourceLayoutV1=&layout;
        pipelineHandle=device->CreatePipeline(desc);
        if(!pipelineHandle)return Fail("Weather pipeline: "+device->LastError());
        const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
        if(specialized){if(experimental){++planetaryExperimentalBuilds_;planetaryExperimentalBuildNs_=elapsed;}
            else{++planetaryPipelineBuilds_;planetaryPipelineBuildNs_=elapsed;}}
        else if(!simple){++universalWeatherPipelineBuilds_;universalWeatherPipelineBuildNs_=elapsed;}
        return true;
    }

    // BC018-E: bounded CPU occupancy construction. Missing cells encode
    // 65535 (never certify empty); resident keys are exact lattice cells.
    void AdvanceEmptyOccupancy(const std::array<double,3>& camera,double r,
        const horizon::PlanetaryCloudSettingsV1& s,const std::array<double,3>& offset) {
        solarEmptyLastCells_=0;solarEmptyBuildNs_=0;
        const auto start=std::chrono::steady_clock::now();
        std::array<int,3> center{};
        bool supported=true,reusable=solarEmptyProgressSupported_;
        for(unsigned i=0;i<3;++i){
            const double q=(camera[i]*(s.planetRadiusMeters/r)-offset[i])/s.weatherScaleMeters;
            if(!std::isfinite(q)||std::abs(q)>1020){supported=false;break;}
            center[i]=int(std::floor(q+17.0));
            const int local=center[i]-solarEmptyProgressOrigin_[i];
            if(local<1||local>=3)reusable=false;
        }
        if(!supported){
            if(solarEmptyProgressSupported_){solarEmptyProgressSupported_=false;++solarEmptyRevision_;}
            solarEmptyReady_=0;return;
        }
        const auto cellAt=[&](unsigned i){return std::array<int,3>{solarEmptyProgressOrigin_[0]+int(i%4),
            solarEmptyProgressOrigin_[1]+int((i/4)%4),solarEmptyProgressOrigin_[2]+int(i/16)};};
        const auto install=[&](unsigned i,const EmptyResidentCell& cell){
            std::copy(cell.words.begin(),cell.words.end(),solarEmptyProgressWords_.begin()+i*108);
            solarEmptyProgressValid_[i]=true;++solarEmptyReady_;
        };
        if(!reusable){
            for(unsigned i=0;i<3;++i)solarEmptyProgressOrigin_[i]=center[i]-2;
            solarEmptyProgressWords_.assign(64*108,0xffffffffu);
            solarEmptyProgressValid_.fill(false);solarEmptyReady_=0;solarEmptyProgressSupported_=true;
            ++solarEmptyWindows_;++solarEmptyRevision_;
            for(unsigned i=0;i<64;++i){
                auto it=solarEmptyResident_.find(cellAt(i));
                if(it!=solarEmptyResident_.end()){it->second.stamp=++solarEmptyStamp_;install(i,it->second);++solarEmptyCellsReused_;}
            }
        }
        // Prioritize the nearest cell, with a deterministic index tie break.
        unsigned best=64;int bestDistance=100;
        for(unsigned i=0;i<64;++i)if(!solarEmptyProgressValid_[i]){
            const auto c=cellAt(i);int distance=0;
            for(unsigned j=0;j<3;++j)distance+=std::abs(c[j]-center[j]);
            if(distance<bestDistance){bestDistance=distance;best=i;}
        }
        if(best<64){
            const auto key=cellAt(best);
            horizon::PlanetaryWeatherRefinedBoundsV1 bounds{};
            if(horizon::BuildPlanetaryWeatherRefinedBoundsV1(key,bounds)){
                EmptyResidentCell cell{};
                for(unsigned i=0;i<216;++i)cell.words[i/2]|=std::uint32_t(bounds.leafUpper[i])<<((i&1)*16);
                cell.stamp=++solarEmptyStamp_;
                if(solarEmptyResident_.size()>=256){
                    auto oldest=std::min_element(solarEmptyResident_.begin(),solarEmptyResident_.end(),
                        [](const auto& a,const auto& b){return a.second.stamp<b.second.stamp;});
                    solarEmptyResident_.erase(oldest);
                }
                solarEmptyResident_.emplace(key,cell);install(best,cell);
                ++solarEmptyCellsBuilt_;++solarEmptyRevision_;solarEmptyLastCells_=1;
                if(solarEmptyReady_==64)++solarEmptyBuilds_;
            }
        }
        solarEmptyBuildNs_=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
    }
    void AppendEmptyProgress(std::vector<std::uint32_t>& table) const {
        table.push_back(solarEmptyProgressSupported_?1u:0u);
        if(!solarEmptyProgressSupported_)return;
        for(int x:solarEmptyProgressOrigin_)table.push_back(std::bit_cast<std::uint32_t>(float(x)));
        table.insert(table.end(),solarEmptyProgressWords_.begin(),solarEmptyProgressWords_.end());
    }
    // BC017-B: separate experimental receiver; exact reference on miss.
    bool PrepareSolarRing(const horizon::PlanetarySolarGpuLayoutV1& packet){
        // Only select a slot whose most recent submit is known complete.
        // Never overwrite the current valid cache on allocation failure.
        const auto completed=device->CompletedValue();
        unsigned index=3;
        for(unsigned i=0;i<3;++i){
            if(solarRingKey_&&solarGpuValid_&&i==solarRingSlot_)continue;
            if(solarRing_[i].fence<=completed){index=i;break;}
        }
        if(index==3){
            for(unsigned i=0;i<3;++i){
                if(solarRingKey_&&solarGpuValid_&&i==solarRingSlot_)continue;
                if(index==3||solarRing_[i].fence<solarRing_[index].fence)index=i;
            }
            if(index==3||!device->WaitForValue(solarRing_[index].fence))return false;
            ++solarRingWaits_;
        }
        auto& slot=solarRing_[index];
        const std::uint64_t cb=packet.columns.size()*4,tb=packet.receiverTable.size()*4,ob=std::uint64_t(packet.nodeCount)*4;
        const auto align=[](std::uint64_t n){return (n+65535ull)&~65535ull;};
        if(!slot.upload||slot.columnCapacity<cb||slot.tableCapacity<tb||slot.opticalCapacity<ob){
            SolarRingSlot next{};
            next.columnCapacity=align(cb);next.tableCapacity=align(tb);next.opticalCapacity=align(ob);
            const auto make=[&](std::uint64_t bytes,std::uint16_t usage,bool upload=false){
                rhi::BufferDesc d{};d.sizeBytes=bytes;d.usage=usage;
                d.residency=upload?rhi::MemoryResidency::HostVisible:rhi::MemoryResidency::DeviceLocal;d.persistentMap=upload;
                return device->CreateBuffer(d);
            };
            const auto ro=static_cast<std::uint16_t>(rhi::BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
            next.upload=make(next.columnCapacity+next.tableCapacity+60,static_cast<std::uint16_t>(rhi::BufferUsage::CopySource),true);
            next.columns=make(next.columnCapacity,ro);next.table=make(next.tableCapacity,ro);
            next.meta=make(60,ro);next.optical=make(next.opticalCapacity,static_cast<std::uint16_t>(rhi::BufferUsage::Storage)|static_cast<std::uint16_t>(rhi::BufferUsage::CopySource));
            if(!next.upload||!next.columns||!next.table||!next.meta||!next.optical){
                for(auto b:{next.upload,next.columns,next.table,next.meta,next.optical})if(b)device->Destroy(b);
                return false;
            }
            for(auto b:{slot.upload,slot.columns,slot.table,slot.meta,slot.optical})if(b)device->Destroy(b);
            slot=next;solarRingAllocations_+=5;
        }else ++solarRingReuses_;
        if(!device->UpdateBuffer(slot.upload,0,packet.columns.data(),cb)||
            !device->UpdateBuffer(slot.upload,slot.columnCapacity,packet.receiverTable.data(),tb)||
            !device->UpdateBuffer(slot.upload,slot.columnCapacity+slot.tableCapacity,packet.meta.data(),60))return false;
        solarRingSlot_=index;solarRingTableBytes_=tb;solarRingActive_=true;
        return true;
    }
    bool PrepareSolarGpu() {
        solarGpuActive_=solarGpuHit_=solarRingActive_=jointReplayProbeSelected_=jointOpaqueSolarSelected_=jointSparseSolarSelected_=jointCoherentSolarSelected_=jointGradientSolarSelected_=jointEmptySolarSelected_=false;
        const bool sharedAtlasOnly=!solarBatchedEnabled_&&solarSharedEnabled_&&!solarCoherentEnabled_&&!solarTerminateEnabled_&&!solarEmptyEnabled_&&planetaryGradientActive_&&
            !planetaryZeroWork_&&!planetarySolarReuse_;
        const bool joint=aerialPlanetaryActive_;
        const bool ring=joint&&solarRingEnabled_&&device->SupportsCompletionWait();
        if(joint&&(solarCoherentEnabled_||solarSharedEnabled_||solarTerminateEnabled_||(solarEmptyEnabled_&&!jointEmptySolarEnabled_)||solarBatchedEnabled_))return true;
        if(!solarGpuEnabled_||(!joint&&!planetarySpecializationActive_)||(planetaryExperimentalActive_&&!sharedAtlasOnly)||
           weatherPlanetaryFrameCache_||!device->SupportsCompute()||!device->SupportsStorageBuffers())return true;
        const auto& p=planetaryPendingPacked_;
        if(p[435]<=.5f||p[427]<=0||p[431]<=0||p[423]<=0||
            (p[436]==0&&p[437]==0&&p[438]==0))return true;
        horizon::PlanetaryCloudSettingsV1 s{};
        s.planetRadiusMeters=p[420];s.baseAltitudeMeters=p[421];s.topAltitudeMeters=p[422];
        s.peakDensity=p[423];s.extinctionPerMeter=p[427];s.coverage=p[431];s.weatherScaleMeters=p[444];
        std::array<double,3> camera{p[416],p[417],p[418]},sun{p[440],p[441],p[442]},offset{p[424],p[425],p[426]};
        const double r=std::hypot(camera[0],camera[1],camera[2]),n=std::hypot(sun[0],sun[1],sun[2]);
        if(r<=0||n<=0)return true;
        for(auto& x:sun)x/=n;
        const double mu=(camera[0]*sun[0]+camera[1]*sun[1]+camera[2]*sun[2])/r;
        if(mu<.2)return true; // low sun uses original transport
        horizon::PlanetarySolarVolumeDescV1 desc{};
        const double radius=s.planetRadiusMeters+.5*(s.baseAltitudeMeters+s.topAltitudeMeters);
        for(int i=0;i<3;++i)desc.center[i]=float(camera[i]*radius/r);
        desc.halfWidthMeters=desc.halfHeightMeters=12000;desc.backMeters=8000;desc.forwardMeters=24000;
        desc.width=desc.height=129;desc.depth=257;desc.compactColumns=true;desc.minimumOutwardCosine=.15;
        const bool hlsl=device->ShaderLanguage()=="hlsl";
        if(!solarGpuPipeline_){
            const char* src=hlsl?horizon::shaders::kSolarColumnComputeHlsl:horizon::shaders::kSolarColumnComputeGlsl;
            if(!solarGpuCompute_)solarGpuCompute_=device->CreateShader(rhi::ShaderStage::Compute,src,std::strlen(src),"main",hlsl?"cs_5_0":"comp");
            if(!solarGpuCompute_)return Fail("Solar cache compute shader: "+device->LastError());
            const rhi::ComputeStorageBindingDesc bindings[]={{0,rhi::StorageBufferAccess::ReadOnly},{1,rhi::StorageBufferAccess::ReadOnly},{2,rhi::StorageBufferAccess::ReadWrite}};
            rhi::ComputePipelineDesc pd{solarGpuCompute_,bindings,3};solarGpuPipeline_=device->CreateComputePipeline(pd);
            if(!solarGpuPipeline_)return Fail("Solar cache compute pipeline: "+device->LastError());
        }
        const bool useEmpty=!solarBatchedEnabled_&&solarEmptyEnabled_&&s.coverage<=(solarEmptyIncremental_?.3:.5)&&(!joint||!hlsl)&&(!joint||!jointEmptySolarEnabled_||s.coverage>=.20);
        const bool incremental=useEmpty&&solarEmptyIncremental_;
        solarEmptyLastCells_=0;
        if(incremental)AdvanceEmptyOccupancy(camera,r,s,offset);
        auto& solarGraphics=solarBatchedEnabled_?solarBatchedGraphics_:useEmpty?solarEmptyGraphics_:(solarTerminateEnabled_?solarTerminateGraphics_:(solarCoherentEnabled_?solarCoherentGraphics_:(solarSharedEnabled_?solarSharedGraphics_:solarGpuGraphics_)));
        auto& solarPixel=solarBatchedEnabled_?solarBatchedPixel_:useEmpty?solarEmptyPixel_:(solarTerminateEnabled_?solarTerminatePixel_:(solarCoherentEnabled_?solarCoherentPixel_:(solarSharedEnabled_?solarSharedPixel_:solarGpuPixel_)));
        if(joint){
            jointEmptySolarSelected_=jointEmptySolarEnabled_&&useEmpty&&!hlsl&&planetaryGradientActive_;
            jointGradientSolarSelected_=!jointEmptySolarSelected_&&jointGradientSolarEnabled_&&planetaryGradientActive_&&!hlsl&&(s.coverage<=.30||s.coverage>=1.0);
            // Coherent detail-lattice reuse is beneficial only when coverage is fully dense;
            // partial coverage keeps the cheaper original noise path.
            jointCoherentSolarSelected_=!jointEmptySolarSelected_&&!jointGradientSolarSelected_&&jointCoherentSolarEnabled_&&!hlsl&&s.coverage>=1.0;
            jointSparseSolarSelected_=!jointEmptySolarSelected_&&!jointGradientSolarSelected_&&!jointCoherentSolarSelected_&&jointSparseSolarEnabled_&&!hlsl&&s.coverage<=.25;
            // Empirical opt-in domain: high-extinction, medium/dense coverage.
            // Existing explicitly selected atlas/empty/coherent/sparse paths retain priority.
            jointOpaqueSolarSelected_=jointOpaqueSolarEnabled_&&!hlsl&&!jointEmptySolarSelected_&&!jointGradientSolarSelected_&&
                !jointCoherentSolarSelected_&&!jointSparseSolarSelected_&&s.coverage>=double(.65f)&&s.extinctionPerMeter>=double(.12f);
            jointReplayProbeSelected_=jointReplayProbeEnabled_&&!hlsl&&verificationReadbackEnabled&&verificationWeatherHdr_&&
                width>=496&&height>=140&&!jointEmptySolarSelected_&&!jointGradientSolarSelected_&&!jointCoherentSolarSelected_&&
                !jointSparseSolarSelected_&&!jointOpaqueSolarSelected_;
            if(!EnsureJointSolarPipeline(jointSparseSolarSelected_,jointCoherentSolarSelected_,jointGradientSolarSelected_,jointEmptySolarSelected_,jointOpaqueSolarSelected_,jointReplayProbeSelected_))return false;
        }
        else if(!solarGraphics){
            const char* src=solarBatchedEnabled_?(hlsl?horizon::shaders::kPlanetaryBatchedHlsl:horizon::shaders::kPlanetaryBatchedGlsl):useEmpty?(hlsl?horizon::shaders::kPlanetaryEmptyHlsl:horizon::shaders::kPlanetaryEmptyGlsl):solarTerminateEnabled_?(hlsl?horizon::shaders::kPlanetaryTerminateHlsl:horizon::shaders::kPlanetaryTerminateGlsl):solarCoherentEnabled_?(hlsl?horizon::shaders::kPlanetaryCoherentHlsl:horizon::shaders::kPlanetaryCoherentGlsl):
                (solarSharedEnabled_?(hlsl?horizon::shaders::kPlanetarySharedHlsl:horizon::shaders::kPlanetarySharedGlsl):
                (hlsl?horizon::shaders::kPlanetaryCachedHlsl:horizon::shaders::kPlanetaryCachedGlsl));
            if(!solarPixel)solarPixel=device->CreateShader(rhi::ShaderStage::Pixel,src,std::strlen(src),"PSMain","ps_5_0");
            if(!solarPixel)return Fail("Solar cache pixel shader: "+device->LastError());
            const rhi::GraphicsResourceBindingV1 bindings[]={{3,rhi::GraphicsResourceKindV1::SampledTexture2D},
                {5,rhi::GraphicsResourceKindV1::UniformBuffer},{7,rhi::GraphicsResourceKindV1::SampledTexture2D},
                {8,rhi::GraphicsResourceKindV1::SampledTexture2D},{10,rhi::GraphicsResourceKindV1::ReadOnlyStorageBuffer},
                {11,rhi::GraphicsResourceKindV1::ReadOnlyStorageBuffer}};
            const rhi::GraphicsResourceLayoutV1 layout{1,bindings,6};
            auto pd=baseGraphicsPipelineDesc_;pd.pixelShader=solarPixel;pd.renderTargetFormats[0]=rhi::TextureFormat::RGBA16_Float;
            pd.depthTest=false;pd.depthWrite=false;pd.graphicsResourceLayoutV1=&layout;
            solarGraphics=device->CreatePipeline(pd);
            if(!solarGraphics)return Fail("Solar cache graphics pipeline: "+device->LastError());
        }
        if(solarGpuValid_&&solarRingKey_==ring&&solarEmptyKey_==useEmpty&&solarEmptyIncrementalKey_==incremental&&
           solarGpuSettings_==s&&solarGpuDesc_==desc&&solarGpuSun_==sun&&solarGpuOffset_==offset){
            if(incremental&&solarEmptyUploadedRevision_!=solarEmptyRevision_){
                auto words=solarEmptyBaseTable_;AppendEmptyProgress(words);
                rhi::BufferDesc b{};b.sizeBytes=words.size()*4;
                b.usage=static_cast<std::uint16_t>(rhi::BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
                b.residency=rhi::MemoryResidency::DeviceLocal;b.initialData=words.data();
                auto table=device->CreateBuffer(b);
                if(table){
                    if(solarGpuFence_&&!device->WaitForValue(solarGpuFence_)){device->Destroy(table);return Fail("Solar table fence: "+device->LastError());}
                    device->Destroy(solarGpuTable_);solarGpuTable_=table;
                    solarEmptyUploadedRevision_=solarEmptyRevision_;solarEmptyTableTransition_=true;
                }
            }
            solarGpuActive_=solarGpuHit_=true;solarRingActive_=ring;return true;
        }
        horizon::PlanetarySolarGpuLayoutV1 packet;
        // Compact column geometry depends on shell, grid and Sun, never wind.
        // Reuse the exact builder output only for an identical geometry key.
        const bool reuseGeometry=joint&&solarGeometryReuseEnabled_&&
            std::all_of(offset.begin(),offset.end(),[](double x){return std::isfinite(x)&&std::abs(x)<=1.e9;});
        if(reuseGeometry&&solarGeometryValid_&&solarGeometrySettings_==s&&solarGeometryDesc_==desc&&solarGeometrySun_==sun){
            packet=solarGeometryPacket_;
            for(unsigned i=0;i<3;++i)packet.meta[8+i]=std::bit_cast<std::uint32_t>(float(offset[i]));
            ++solarGeometryReuses_;
        }else{
            if(!horizon::BuildPlanetarySolarGpuLayoutV1(s,sun,offset,desc,packet)||!packet.nodeCount)return true;
            if(reuseGeometry){
                solarGeometryPacket_=packet;solarGeometrySettings_=s;solarGeometryDesc_=desc;solarGeometrySun_=sun;
                solarGeometryValid_=true;++solarGeometryBuilds_;
            }
        }
        // Basis matches the geometry builder. Store it as a table tail.
        const std::array<double,3> axis=std::abs(sun[1])<.9?std::array<double,3>{0,1,0}:std::array<double,3>{1,0,0};
        const auto cross=[](const auto& a,const auto& b){return std::array<double,3>{a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};};
        auto right=cross(axis,sun);const double rn=std::hypot(right[0],right[1],right[2]);
        for(auto& x:right)x/=rn;
        const auto up=cross(sun,right);
        const auto put=[&](double x){packet.receiverTable.push_back(std::bit_cast<std::uint32_t>(float(x)));};
        for(double x:desc.center)put(x);put(desc.halfWidthMeters);
        for(double x:right)put(x);put(desc.halfHeightMeters);
        for(double x:up)put(x);put(desc.forwardMeters);
        std::vector<std::uint32_t> emptyBase;
        if(incremental){
            emptyBase=packet.receiverTable;AppendEmptyProgress(packet.receiverTable);
        }else if(useEmpty){
            std::array<int,3> center{};
            bool supported=true,reusable=!solarEmptyWords_.empty();
            for(unsigned i=0;i<3;++i){
                const double q=(camera[i]*(s.planetRadiusMeters/r)-offset[i])/s.weatherScaleMeters;
                if(!std::isfinite(q)||std::abs(q)>1020){supported=false;break;}
                center[i]=int(std::floor(q+17.0));
                const int local=center[i]-solarEmptyOrigin_[i];
                if(local<1||local>=3)reusable=false;
            }
            if(supported&&!reusable){
                const auto start=std::chrono::steady_clock::now();
                std::array<int,3> origin{center[0]-2,center[1]-2,center[2]-2};
                std::vector<std::uint32_t> words(64*216/2,0);
                for(int z=0;z<4;++z)for(int y=0;y<4;++y)for(int x=0;x<4;++x){
                    horizon::PlanetaryWeatherRefinedBoundsV1 bounds{};
                    if(!horizon::BuildPlanetaryWeatherRefinedBoundsV1({origin[0]+x,origin[1]+y,origin[2]+z},bounds)){
                        supported=false;break;
                    }
                    const unsigned first=unsigned(x+4*(y+4*z))*216;
                    for(unsigned i=0;i<216;++i)words[(first+i)/2]|=std::uint32_t(bounds.leafUpper[i])<<((i&1)*16);
                }
                if(supported){solarEmptyWords_=std::move(words);solarEmptyOrigin_=origin;++solarEmptyBuilds_;
                    solarEmptyBuildNs_=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();}
            }
            packet.receiverTable.push_back(supported?1u:0u);
            if(supported){
                for(int x:solarEmptyOrigin_)put(x);
                packet.receiverTable.insert(packet.receiverTable.end(),solarEmptyWords_.begin(),solarEmptyWords_.end());
            }
        }
        const auto ro=static_cast<std::uint16_t>(rhi::BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        const auto make=[&](std::uint64_t bytes,std::uint16_t usage,const void* data){
            rhi::BufferDesc b{};b.sizeBytes=bytes;b.usage=usage;b.residency=rhi::MemoryResidency::DeviceLocal;b.initialData=data;
            return device->CreateBuffer(b);
        };
        if(ring){
            if(!PrepareSolarRing(packet))return true; // procedural fallback
        }else{
        auto columns=make(packet.columns.size()*4,ro,packet.columns.data());
        auto meta=make(packet.meta.size()*4,ro,packet.meta.data());
        auto table=make(packet.receiverTable.size()*4,ro,packet.receiverTable.data());
        auto optical=make(std::uint64_t(packet.nodeCount)*4,static_cast<std::uint16_t>(rhi::BufferUsage::Storage)|static_cast<std::uint16_t>(rhi::BufferUsage::CopySource),nullptr);
        if(!columns||!meta||!table||!optical){for(auto b:{columns,meta,table,optical})if(b)device->Destroy(b);return true;}
        if(solarGpuFence_&&!device->WaitForValue(solarGpuFence_)){
            for(auto b:{columns,meta,table,optical})device->Destroy(b);return Fail("Solar cache fence: "+device->LastError());
        }
        for(auto b:{solarGpuColumns_,solarGpuMeta_,solarGpuTable_,solarGpuOptical_})if(b)device->Destroy(b);
        solarGpuColumns_=columns;solarGpuMeta_=meta;solarGpuTable_=table;solarGpuOptical_=optical;
        }
        solarRingKey_=ring;
        solarGpuColumnBytes_=packet.columns.size()*4;solarGpuOpticalBytes_=std::uint64_t(packet.nodeCount)*4;
        solarGpuCount_=packet.meta[0];solarGpuSettings_=s;solarGpuDesc_=desc;solarGpuSun_=sun;solarGpuOffset_=offset;
        solarEmptyBaseTable_=std::move(emptyBase);
        solarEmptyKey_=useEmpty;solarEmptyIncrementalKey_=incremental;
        solarEmptyUploadedRevision_=solarEmptyRevision_;solarEmptyTableTransition_=true;
        solarGpuValid_=false;solarGpuActive_=true;return true;
    }
    // BC019-D: persistent, low-resolution *certificate* grid, not a color image.
    // Only sky intervals can use it; every miss runs the original marcher.
    bool PrepareSolarMotion() {
        solarMotionActive_=solarMotionBuild_=false;
        if(aerialPlanetaryActive_||!solarMotionEnabled_||!solarGpuActive_||solarHistoryEnabled_||solarCoherentEnabled_||
            solarSharedEnabled_||solarTerminateEnabled_||solarEmptyEnabled_||solarBatchedEnabled_||planetaryExperimentalActive_||
            weatherCacheActive_||solarGpuSettings_.coverage>.45||
            planetaryPendingPacked_[428]<=planetaryPendingPacked_[422]+100.f){
            solarMotionValid_=false;return true;
        }
        const auto& p=planetaryPendingPacked_;
        const bool hlsl=device->ShaderLanguage()=="hlsl";
        if(!solarMotionGraphics_){
            const char* src=hlsl?horizon::shaders::kPlanetaryHistoryHlsl:horizon::shaders::kPlanetaryHistoryGlsl;
            if(!solarMotionPixel_)solarMotionPixel_=device->CreateShader(rhi::ShaderStage::Pixel,src,std::strlen(src),"PSMain","ps_5_0");
            if(!solarMotionPixel_)return Fail("Motion history pixel: "+device->LastError());
            const rhi::GraphicsResourceBindingV1 bindings[]={{3,rhi::GraphicsResourceKindV1::SampledTexture2D},
                {5,rhi::GraphicsResourceKindV1::UniformBuffer},{7,rhi::GraphicsResourceKindV1::SampledTexture2D},
                {8,rhi::GraphicsResourceKindV1::SampledTexture2D},{10,rhi::GraphicsResourceKindV1::ReadOnlyStorageBuffer},
                {11,rhi::GraphicsResourceKindV1::ReadOnlyStorageBuffer},{12,rhi::GraphicsResourceKindV1::ReadOnlyStorageBuffer}};
            const rhi::GraphicsResourceLayoutV1 layout{1,bindings,7};
            auto pd=baseGraphicsPipelineDesc_;pd.pixelShader=solarMotionPixel_;pd.renderTargetFormats[0]=rhi::TextureFormat::RGBA16_Float;
            pd.depthTest=false;pd.depthWrite=false;pd.graphicsResourceLayoutV1=&layout;
            solarMotionGraphics_=device->CreatePipeline(pd);
            if(!solarMotionGraphics_)return Fail("Motion history graphics: "+device->LastError());
        }
        if(!solarMotionPipeline_){
            const char* src=hlsl?horizon::shaders::kPlanetaryHistoryBuildHlsl:horizon::shaders::kPlanetaryHistoryBuildGlsl;
            if(!solarMotionCompute_)solarMotionCompute_=device->CreateShader(rhi::ShaderStage::Compute,src,std::strlen(src),"main",hlsl?"cs_5_0":"comp");
            if(!solarMotionCompute_)return Fail("Motion history compute: "+device->LastError());
            const rhi::ComputeStorageBindingDesc bindings[]={{0,rhi::StorageBufferAccess::ReadOnly},{1,rhi::StorageBufferAccess::ReadWrite}};
            const rhi::ComputePipelineDesc pd{solarMotionCompute_,bindings,2};
            solarMotionPipeline_=device->CreateComputePipeline(pd);
            if(!solarMotionPipeline_)return Fail("Motion history pipeline: "+device->LastError());
        }
        const auto distance=[&](unsigned i){return std::hypot(double(p[i])-solarMotionPacked_[i],
            double(p[i+1])-solarMotionPacked_[i+1],double(p[i+2])-solarMotionPacked_[i+2]);};
        if(solarMotionValid_&&solarMotionSettings_==solarGpuSettings_&&solarMotionAge_<16&&
            solarMotionWidth_==width&&solarMotionHeight_==height&&p[7]==solarMotionPacked_[7]&&
            distance(416)<1000.&&distance(424)<250.&&distance(8)<.1){
            solarMotionActive_=true;return true;
        }
        rhi::BufferDesc m{};m.sizeBytes=sizeof(p);
        m.usage=static_cast<std::uint16_t>(rhi::BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        m.residency=rhi::MemoryResidency::DeviceLocal;m.initialData=p.data();
        auto meta=device->CreateBuffer(m);
        rhi::BufferDesc b{};b.sizeBytes=solarMotionBytes_;b.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Storage)|static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
        b.residency=rhi::MemoryResidency::DeviceLocal;
        auto buffer=device->CreateBuffer(b);
        if(!meta||!buffer){if(meta)device->Destroy(meta);if(buffer)device->Destroy(buffer);return true;}
        if(solarMotionFence_&&!device->WaitForValue(solarMotionFence_)){
            device->Destroy(meta);device->Destroy(buffer);return Fail("Motion history fence: "+device->LastError());
        }
        if(solarMotionMeta_)device->Destroy(solarMotionMeta_);
        if(solarMotionBuffer_)device->Destroy(solarMotionBuffer_);
        solarMotionMeta_=meta;solarMotionBuffer_=buffer;
        solarMotionPacked_=p;solarMotionSettings_=solarGpuSettings_;
        solarMotionWidth_=width;solarMotionHeight_=height;solarMotionAge_=0;
        solarMotionValid_=false;solarMotionActive_=solarMotionBuild_=true;return true;
    }
    bool RecordSolarMotion(rhi::CommandListHandle cmd){
        if(!solarMotionActive_||!solarMotionBuild_)return true;
        return device->TransitionBuffer(cmd,solarMotionMeta_,rhi::BufferState::StorageRead)&&
            device->TransitionBuffer(cmd,solarMotionBuffer_,rhi::BufferState::StorageReadWrite)&&
            device->BindComputePipeline(cmd,solarMotionPipeline_)&&
            device->BindStorageBuffer(cmd,0,solarMotionMeta_,0,sizeof(solarMotionPacked_))&&
            device->BindStorageBuffer(cmd,1,solarMotionBuffer_,0,solarMotionBytes_)&&
            device->Dispatch(cmd,144,1,1)&&device->TransitionBuffer(cmd,solarMotionBuffer_,rhi::BufferState::FragmentStorageRead);
    }
    bool RecordSolarGpu(rhi::CommandListHandle cmd) {
        if(!solarGpuActive_)return true;
        auto& slot=solarRing_[solarRingSlot_];
        const auto columns=solarRingActive_?slot.columns:solarGpuColumns_;
        const auto meta=solarRingActive_?slot.meta:solarGpuMeta_;
        const auto optical=solarRingActive_?slot.optical:solarGpuOptical_;
        const auto table=solarRingActive_?slot.table:solarGpuTable_;
        if(solarGpuHit_)return !solarEmptyTableTransition_||device->TransitionBuffer(cmd,table,rhi::BufferState::FragmentStorageRead);
        if(solarRingActive_){
            if(!device->TransitionBuffer(cmd,slot.upload,rhi::BufferState::CopySource)||
                !device->TransitionBuffer(cmd,columns,rhi::BufferState::CopyDestination)||
                !device->TransitionBuffer(cmd,table,rhi::BufferState::CopyDestination)||
                !device->TransitionBuffer(cmd,meta,rhi::BufferState::CopyDestination)||
                !device->CopyBuffer(cmd,slot.upload,0,columns,0,solarGpuColumnBytes_)||
                !device->CopyBuffer(cmd,slot.upload,slot.columnCapacity,table,0,solarRingTableBytes_)||
                !device->CopyBuffer(cmd,slot.upload,slot.columnCapacity+slot.tableCapacity,meta,0,60))return false;
        }
        return device->TransitionBuffer(cmd,columns,rhi::BufferState::StorageRead)&&
            device->TransitionBuffer(cmd,meta,rhi::BufferState::StorageRead)&&
            device->TransitionBuffer(cmd,optical,rhi::BufferState::StorageReadWrite)&&
            device->BindComputePipeline(cmd,solarGpuPipeline_)&&
            device->BindStorageBuffer(cmd,0,columns,0,solarGpuColumnBytes_)&&
            device->BindStorageBuffer(cmd,1,meta,0,15*4)&&
            device->BindStorageBuffer(cmd,2,optical,0,solarGpuOpticalBytes_)&&
            device->Dispatch(cmd,(solarGpuCount_+63)/64,1,1)&&
            device->TransitionBuffer(cmd,optical,rhi::BufferState::FragmentStorageRead)&&
            device->TransitionBuffer(cmd,table,rhi::BufferState::FragmentStorageRead);
    }
    bool UsePlanetarySpecialization() const noexcept {
        return planetarySpecialization_&&planetaryPendingPacked_[419]==5.f&&
            !weatherFastPlanetary_&&!weatherAnalyticPlanetarySolar_&&!weatherPlanetaryHalfResActive_&&
            !weatherExactPlanetary_&&!weatherPlanetaryLatticeCache_&&!weatherPlanetaryCornerHash_;
    }

    bool Init(HWND hwnd, std::uint32_t w, std::uint32_t h, rhi::Api api,
              const RendererOptionsV1& options={}) {
        if(!streamedSkins_.empty())return Fail("Retire streamed skin registrations before renderer reinitialization");
        if(std::any_of(streamingBindings_.begin(),streamingBindings_.end(),
                       [](const auto& entry){return entry.second.nativeBaseRaster;}))
            return Fail("Clear native streamed base sources before renderer reinitialization");
        // Reject bad input before profile mutation or native device/allocation calls.
        if (!render::IsValidExtent({w,h})) {
            lastError = "Renderer extent outside supported nonzero surface range";
            return false;
        }
        if(options.profile!=RendererProfileV1::Legacy&&options.profile!=RendererProfileV1::NativeHorizonV1)
            return Fail("Unknown renderer profile");
        const bool native=options.profile==RendererProfileV1::NativeHorizonV1;
        nativeHorizonProfile_=native;
        temporalResolveEnabled_=options.nativeTemporalResolveV1;
        if(temporalResolveEnabled_&&(!native||api!=rhi::Api::Vulkan||
            !options.nativeGiLiveSnapshotV1.empty()||!options.nativeGiLiveRegionsV1.empty()))
            return Fail("Temporal resolve currently supports static native Vulkan scenes only");
        pointShadowLightIndex_=options.nativePointShadowLightIndexV1;
        pointShadowLightCount_=options.nativePointShadowLightCountV1;
        giFloorMaterial_=options.nativeGiFloorMaterialV1;
        giFloorCache_=options.nativeGiFloorCacheV1;
        giSurfaceGroups_=options.nativeGiSurfaceGroupsV1;
        giSurfaceTable_=options.nativeGiSurfaceTableV1;
        giWorldField_=options.nativeGiWorldFieldV1;
        if(!giWorldField_.empty()&&(!native||pointShadowLightIndex_==UINT32_MAX||giFloorMaterial_||
            !giSurfaceGroups_.empty()||!options.nativeGiLiveRegionsV1.empty()||
            !horizon::ValidateGiWorldFieldV1(giWorldField_)||
            (options.nativeGiLiveSnapshotV1.empty()?!giSurfaceTable_.empty():
                (!horizon::GiWorldMatchesSnapshotV1(giWorldField_,options.nativeGiLiveSnapshotV1)||
                 !horizon::ValidateGiSurfaceTableV1(giSurfaceTable_,5)))))
            return Fail("Invalid world GI field or mismatched live transport snapshot");
        if(!giWorldField_.empty()&&giWorldField_[0]==horizon::kGiWorldMagicV4&&api!=rhi::Api::Vulkan)return Fail("Static local reflections currently require Vulkan");
        if(!giWorldField_.empty()&&(giWorldField_[0]==horizon::kGiWorldMagicV5||giWorldField_[0]==horizon::kGiWorldMagicV6)&&
            (api!=rhi::Api::Vulkan||options.nativePointShadowEmitterRadiusV1>0.f||!options.nativeGiLiveSnapshotV1.empty()))
            return Fail("Static GI candidate lists require Vulkan without live transport or penumbra");
        giWorldLobeOffsetBytes_=giWorldField_.empty()?0ull:(144ull+giWorldField_[4])*4ull;
        const std::uint64_t giWorldMaskWord=giWorldField_.empty()?0ull:(giWorldField_[4]+96ull*giWorldField_[5]);
        giWorldGeometryOffsetBytes_=giWorldField_.empty()?0ull:(144ull+giWorldField_[2])*4ull;
        giWorldMaskOffsetBytes_=giWorldField_.empty()?0ull:(144ull+giWorldMaskWord)*4ull;
        giWorldMaskBytes_=giWorldField_.empty()?0ull:(giWorldField_.size()-giWorldMaskWord)*4ull;
        giRegions_=options.nativeGiLiveRegionsV1;giAtlasTwoBounce_=options.nativeGiRegionTwoBounceV1;giAtlasPaging_=options.nativeGiRegionPagingV1;giRegionEnabled_=!giRegions_.empty();
        if(giAtlasPaging_&&giRegions_.empty())return Fail("GI paging requires initial resident assets");
        if(!giRegions_.empty()){
            horizon::GiRegionAtlasLayoutV1 layout;
            if(!options.nativeGiLiveSnapshotV1.empty()||!giSurfaceTable_.empty()||giFloorMaterial_||!native||
               pointShadowLightIndex_==UINT32_MAX||!horizon::BuildGiRegionAtlasV1(giRegions_,unsigned(giSurfaceGroups_.size()),layout,giAtlasPaging_))
                return Fail("Invalid resident GI atlas options");
            giSurfaceTable_=std::move(layout.table);
        }
        giLiveSnapshot_=options.nativeGiLiveSnapshotV1;giLiveOptimized_=options.nativeGiLiveOptimizedV1;giLiveAdaptive_=options.nativeGiLiveAdaptiveV1;giLiveMarginal_=options.nativeGiLiveMarginalV1;giLiveBlendFrames_=options.nativeGiLiveBlendFramesV1;giLiveMoving_=options.nativeGiLiveMovingLightsV1;giLiveGeometry_=options.nativeGiLiveDynamicGeometryV1;giCachedGeometry_=options.nativeGiLiveCachedGeometryV1;giAsyncGeometry_=options.nativeGiLiveAsyncGeometryV1;giChunkedMask_=options.nativeGiLiveChunkedMaskV1;giPrecomputedBvh_=options.nativeGiLivePrecomputedBvhV1;giTwoBounce_=options.nativeGiLiveTwoBounceV1;giSelectiveMask_=options.nativeGiLiveSelectiveMaskV1;
        giWorldLive_=!giWorldField_.empty()&&!giLiveSnapshot_.empty();
        if(giWorldLive_&&(!giLiveOptimized_||!giLiveMoving_||!giTwoBounce_||
            giCachedGeometry_||giAsyncGeometry_||giChunkedMask_||giSelectiveMask_||giLiveBlendFrames_))
            return Fail("World GI live updates require optimized two-bounce transport and synchronous geometry updates");
        if(giSelectiveMask_&&(!giCachedGeometry_||!giChunkedMask_))return Fail("Selective mask requires cached geometry and chunked mask");
        if(giTwoBounce_&&(!giLiveMoving_||!giLiveOptimized_))return Fail("Two-bounce GI requires optimized moving transport");
        if(giPrecomputedBvh_&&!giCachedGeometry_)return Fail("Precomputed BVH requires cached geometry");
        giGeometryCache_.EnablePrecomputed(giPrecomputedBvh_);
        if(!giGeometryWorker_.EnablePrecomputed(giPrecomputedBvh_))return Fail("Geometry worker busy at initialization");
        if(giChunkedMask_&&!giLiveOptimized_)return Fail("Chunked GI mask requires optimized transport");
        if(giAsyncGeometry_&&!giCachedGeometry_)return Fail("Async GI requires cached geometry");
        if(giCachedGeometry_&&!giLiveGeometry_)return Fail("Cached GI requires dynamic geometry");
        if(giLiveGeometry_&&(!giLiveMoving_||giLiveSnapshot_.empty()))return Fail("Dynamic GI requires moving-light snapshot");
        if(giLiveMoving_&&giLiveSnapshot_.empty())return Fail("Moving GI requires live snapshot");
        if(giLiveBlendFrames_&&(!giLiveOptimized_||giLiveSnapshot_.empty()||giLiveBlendFrames_<2||giLiveBlendFrames_>32))return Fail("Invalid temporal GI options");
        if(giLiveMarginal_&&!giLiveAdaptive_)return Fail("Marginal GI requires adaptive GI");
        if(giLiveAdaptive_&&(!giLiveOptimized_||giLiveSnapshot_.empty()))return Fail("Adaptive GI requires optimized live snapshot");
        if(!giLiveSnapshot_.empty()&&((giWorldLive_?!giSurfaceGroups_.empty():giSurfaceGroups_.size()!=5)||giFloorMaterial_||!native||pointShadowLightIndex_==UINT32_MAX))return Fail("Invalid live GI options");
        if(!giWorldLive_&&(!giSurfaceGroups_.empty()||!giSurfaceTable_.empty())){
            if(giFloorMaterial_||!native||pointShadowLightIndex_==UINT32_MAX||!horizon::ValidateGiSurfaceTableV1(giSurfaceTable_,unsigned(giSurfaceGroups_.size()),giAtlasPaging_))return Fail("Invalid static GI surface table");
            for(unsigned i=0;i<giSurfaceGroups_.size();++i){
                const auto& m=giSurfaceGroups_[i];if(!m||m->alphaMode!=horizon::AlphaModeV1::Opaque)return Fail("Invalid GI surface group");
                for(unsigned j=0;j<i;++j)if(m==giSurfaceGroups_[j])return Fail("Duplicate GI surface group");
            }
        }
        if(bool(giFloorMaterial_)!=!giFloorCache_.empty())return Fail("Incomplete GI floor chart");
        if(giFloorMaterial_){
            if(!native||pointShadowLightIndex_==UINT32_MAX||giFloorCache_.size()!=128u*128u*4u||giFloorMaterial_->alphaMode!=horizon::AlphaModeV1::Opaque)return Fail("Invalid GI floor chart options");
            for(std::size_t i=0;i<giFloorCache_.size();i+=4){
                const auto m=giFloorCache_[i+3];if(m!=0&&(m<257||m>264))return Fail("Invalid GI floor coverage");
                for(unsigned c=0;c<3;++c){const float v=std::bit_cast<float>(giFloorCache_[i+c]);if(!std::isfinite(v)||v<0||v>1.e6f||(!m&&v!=0))return Fail("Invalid GI floor irradiance");}
            }
        }
        if(pointShadowLightCount_<1||pointShadowLightCount_>4||
            (pointShadowLightIndex_==UINT32_MAX?pointShadowLightCount_!=1:
            pointShadowLightIndex_>=64||pointShadowLightCount_>64-pointShadowLightIndex_))
            return Fail("Point shadow selection outside bounded four-light/64-index table");
        pointShadowRanges_=options.nativePointShadowRangesV1;
        pointShadowClusterRanges_=options.nativePointShadowClusterRangesV1;
        pointShadowSelectiveFaces_=options.nativePointShadowSelectiveFacesV1;
        if(pointShadowSelectiveFaces_&&pointShadowLightIndex_==UINT32_MAX)return Fail("Selective faces require point shadow light");
        if(pointShadowClusterRanges_&&!pointShadowRanges_)return Fail("Point cluster ranges require point shadow ranges");
        pointShadowPcf_=options.nativePointShadowPcfV1;
        pointShadowReceiverPlane_=options.nativePointShadowReceiverPlaneV1;
        pointShadowEmitterRadius_=options.nativePointShadowEmitterRadiusV1;
        if(!std::isfinite(pointShadowEmitterRadius_)||pointShadowEmitterRadius_<0.f||pointShadowEmitterRadius_>.5f||
            (pointShadowEmitterRadius_>0.f&&(!native||api!=rhi::Api::Vulkan||!pointShadowReceiverPlane_||
                giWorldField_.empty()||!options.nativeGiLiveSnapshotV1.empty()||!options.nativeGiLiveRegionsV1.empty())))
            return Fail("Point shadow penumbra requires static Vulkan world GI, receiver plane, radius 0..0.5 m");
        if(pointShadowReceiverPlane_&&!pointShadowPcf_)return Fail("Point receiver plane requires PCF");
        if(pointShadowPcf_&&(!native||pointShadowLightIndex_==UINT32_MAX))return Fail("Point PCF requires selected native light");
        if(pointShadowRanges_&&(!native||pointShadowLightIndex_==UINT32_MAX))return Fail("Point shadow ranges require selected native light");
        if(!native&&pointShadowLightIndex_!=UINT32_MAX)return Fail("Local shadow requires native profile");
        if(!std::isfinite(options.nativeShadowReceiverBiasV1)||options.nativeShadowReceiverBiasV1<0||options.nativeShadowReceiverBiasV1>.002f||
           (!native&&(options.nativeShadowReceiverBiasV1!=.0001f||options.nativeShadowReceiverBypassV1)))return Fail("Invalid native shadow receiver diagnostic options");
        nativeShadowReceiverBiasV1_=options.nativeShadowReceiverBiasV1;
        nativeShadowReceiverBypassV1_=options.nativeShadowReceiverBypassV1;
        for(float c:options.nativeDiffuseEnvironmentV1)
            if(!std::isfinite(c)||c<0||c>16||(!native&&c!=0))return Fail("Invalid native diffuse environment");
        nativeDiffuseEnvironmentV1_=options.nativeDiffuseEnvironmentV1;
        if(options.nativeShadowClipmapExponentStepV1<1||options.nativeShadowClipmapExponentStepV1>2||(!native&&options.nativeShadowClipmapExponentStepV1!=1))return Fail("Invalid native shadow clipmap exponent step");
        nativeShadowClipmapExponentStepV1_=options.nativeShadowClipmapExponentStepV1;
        if((options.nativeShadowPageTexelsV1!=128&&options.nativeShadowPageTexelsV1!=256&&options.nativeShadowPageTexelsV1!=512&&options.nativeShadowPageTexelsV1!=1024)||(!native&&options.nativeShadowPageTexelsV1!=128))return Fail("Invalid native shadow page resolution");
        nativeShadowPageTexelsV1_=options.nativeShadowPageTexelsV1;
        if(options.nativeOpaqueMaterialMipFilteringV1&&!native)return Fail("Native opaque mip filtering requires native profile");
        nativeOpaqueMaterialMipFilteringV1_=options.nativeOpaqueMaterialMipFilteringV1;
        nativeOpaqueMaterialAnisotropyV1_=options.nativeOpaqueMaterialAnisotropyV1;
        const auto af=nativeOpaqueMaterialAnisotropyV1_;
        if(af!=1&&((af!=2&&af!=4&&af!=8&&af!=16)||!native||!nativeOpaqueMaterialMipFilteringV1_))return Fail("Anisotropy requires native opaque mip filtering and level 1/2/4/8/16");
        if(options.nativeShadowTentFilterV1&&!native)return Fail("Native shadow tent filter requires native profile");
        nativeShadowTentFilterV1_=options.nativeShadowTentFilterV1;
        if(options.nativeShadowContinuousTentV1&&!nativeShadowTentFilterV1_)return Fail("Continuous tent requires native tent filter");
        nativeShadowContinuousTentV1_=options.nativeShadowContinuousTentV1;
        if(options.nativeBakedVertexOcclusionV1&&!native)return Fail("Baked occlusion requires native profile");
        nativeBakedVertexOcclusionV1_=options.nativeBakedVertexOcclusionV1;
        if(options.nativePerspectiveMaterialViewV1&&!native)return Fail("Native perspective material view requires native profile");
        nativePerspectiveMaterialViewV1_=options.nativePerspectiveMaterialViewV1;
        if(options.nativeGeometricReceiverPlaneV1&&!native)return Fail("Native geometric receiver plane requires native profile");
        nativeGeometricReceiverPlaneV1_=options.nativeGeometricReceiverPlaneV1;
        if(options.nativeHemisphericalDiffuseV1&&!native)return Fail("Native hemispherical diffuse requires native profile");
        nativeHemisphericalDiffuseV1_=options.nativeHemisphericalDiffuseV1;
        if(options.nativeAtmosphereDiffuseV1&&(!native||options.nativeHemisphericalDiffuseV1||options.nativeAnalyticEnvironmentSpecularV1||options.nativeDiffuseEnvironmentV1!=std::array<float,3>{}))return Fail("Atmosphere diffuse requires exclusive native environment mode");
        nativeAtmosphereDiffuseV1_=options.nativeAtmosphereDiffuseV1;
        if(options.nativeAtmosphereReflectionV1&&(!nativeAtmosphereDiffuseV1_||!options.nativePerspectiveMaterialViewV1))return Fail("Atmosphere reflection requires physical diffuse and perspective view");
        nativeAtmosphereReflectionV1_=options.nativeAtmosphereReflectionV1;
        if(options.nativeAtmosphereCachedLutV1&&!nativeAtmosphereReflectionV1_)return Fail("Cached sky requires atmosphere reflection");
        nativeAtmosphereCachedLutV1_=options.nativeAtmosphereCachedLutV1;
        if(options.nativeAnalyticEnvironmentSpecularV1&&(!native||!options.nativePerspectiveMaterialViewV1))return Fail("Native analytic specular requires native perspective view");
        nativeAnalyticEnvironmentSpecularV1_=options.nativeAnalyticEnvironmentSpecularV1;
        if(!native&&options.nativeBlackMeshSourceTriangleBudget)return Fail("Native Black Mesh source budget requires NativeHorizonV1");
        nativeBlackMeshSourceTriangleBudget_=options.nativeBlackMeshSourceTriangleBudget;
        if(options.nativeBlackMeshClusterRaster&&(!native||!nativeBlackMeshSourceTriangleBudget_))return Fail("Native cluster raster requires native source budget");
        nativeBlackMeshClusterRaster_=options.nativeBlackMeshClusterRaster;
        if(options.nativeBlackMeshStreamedBaseRasterV1&&(!native||!nativeBlackMeshSourceTriangleBudget_||
           nativeBlackMeshClusterRaster_))return Fail("Native streamed base raster requires native profile and source fallback budget, without cluster raster");
        nativeBlackMeshStreamedBaseRasterV1_=options.nativeBlackMeshStreamedBaseRasterV1;
        if(options.nativeBlackMeshAdaptiveRootRasterV1&&(!nativeBlackMeshStreamedBaseRasterV1_||
           !std::isfinite(options.nativeBlackMeshAdaptiveRootRefinePixelsV1)||
           !std::isfinite(options.nativeBlackMeshAdaptiveRootCoarsenPixelsV1)||
           options.nativeBlackMeshAdaptiveRootCoarsenPixelsV1<=0.0||
           options.nativeBlackMeshAdaptiveRootRefinePixelsV1<=options.nativeBlackMeshAdaptiveRootCoarsenPixelsV1))
            return Fail("Native adaptive root raster requires base raster and finite ordered positive thresholds");
        nativeBlackMeshAdaptiveRootRasterV1_=options.nativeBlackMeshAdaptiveRootRasterV1;
        if(options.nativeBlackMeshCertifiedMixedRasterV1&&!nativeBlackMeshAdaptiveRootRasterV1_)
            return Fail("Native certified mixed raster requires the adaptive root and base options");
        nativeBlackMeshCertifiedMixedRasterV1_=options.nativeBlackMeshCertifiedMixedRasterV1;
        if(options.nativeBlackMeshGpuCertifiedMixedRasterV1&&!nativeBlackMeshCertifiedMixedRasterV1_)
            return Fail("Native GPU certified mixed raster requires the CPU mixed option");
        nativeBlackMeshGpuCertifiedMixedRasterV1_=options.nativeBlackMeshGpuCertifiedMixedRasterV1;
        if(options.nativeBlackMeshGpuResidentMaskRasterV1&&!nativeBlackMeshGpuCertifiedMixedRasterV1_)
            return Fail("Native GPU resident mask requires the GPU certified mixed option");
        nativeBlackMeshGpuResidentMaskRasterV1_=options.nativeBlackMeshGpuResidentMaskRasterV1;
        nativeBlackMeshAdaptiveRootRefinePixelsV1_=options.nativeBlackMeshAdaptiveRootRefinePixelsV1;
        nativeBlackMeshAdaptiveRootCoarsenPixelsV1_=options.nativeBlackMeshAdaptiveRootCoarsenPixelsV1;
        if(options.nativeBlackMeshShadowSourceRanges&&(!native||!nativeBlackMeshSourceTriangleBudget_))return Fail("Native shadow source ranges require native source budget");
        nativeBlackMeshShadowSourceRanges_=options.nativeBlackMeshShadowSourceRanges;
        if(options.nativeOrdinaryShadowRangesV1&&!native)return Fail("Ordinary shadow ranges require native profile");
        nativeOrdinaryShadowRangesV1_=options.nativeOrdinaryShadowRangesV1;
        if(options.nativeOrdinaryShadowEnvelopeV1&&!nativeOrdinaryShadowRangesV1_)return Fail("Shadow envelope requires ordinary ranges");
        nativeOrdinaryShadowEnvelopeV1_=options.nativeOrdinaryShadowEnvelopeV1;
        if(options.nativeOrdinaryShadowEndpointV1&&!nativeOrdinaryShadowEnvelopeV1_)return Fail("Shadow endpoint requires envelope");
        nativeOrdinaryShadowEndpointV1_=options.nativeOrdinaryShadowEndpointV1;
        if(options.nativeOrdinaryShadowPreparedV1&&!nativeOrdinaryShadowEndpointV1_)return Fail("Prepared shadow projection requires endpoint search");
        nativeOrdinaryShadowPreparedV1_=options.nativeOrdinaryShadowPreparedV1;
        if(options.nativeBlackMeshShadowSourceHierarchy&&!nativeBlackMeshShadowSourceRanges_)return Fail("Native shadow source hierarchy requires source ranges");
        nativeBlackMeshShadowSourceHierarchy_=options.nativeBlackMeshShadowSourceHierarchy;
        if(options.nativeBlackMeshShadowSourceAdaptive&&!nativeBlackMeshShadowSourceHierarchy_)return Fail("Native adaptive shadow source traversal requires hierarchy");
        nativeBlackMeshShadowSourceAdaptive_=options.nativeBlackMeshShadowSourceAdaptive;
        if(options.nativeBlackMeshShadowSourceBatchGaps&&!nativeBlackMeshShadowSourceRanges_)return Fail("Native shadow gap batching requires source ranges");
        nativeBlackMeshShadowSourceBatchGaps_=options.nativeBlackMeshShadowSourceBatchGaps;
        if(options.verifyWeatherHdr&&!options.verifyLinearHdr)
            return Fail("Weather HDR verification requires linear HDR verification");
        if(native&&(api!=rhi::Api::Vulkan&&(api!=rhi::Api::Direct3D||d3dGeneration.major!=12)))
            return Fail("NativeHorizonV1 requires D3D12 or Vulkan; legacy backends retain the Legacy profile");
        const auto legacyFlag=[&](const char* key){return !native&&EnvAnsi(key)=="1";};
        frameGraphCacheEnabled_=EnvAnsi("BLACK_ENGINE_FRAME_GRAPH_CACHE")=="1";
        adaptiveGeometrySubmission_=EnvAnsi("BLACK_ENGINE_ADAPTIVE_GEOMETRY_SUBMISSION")=="1";
        sharedInstanceGeometry_=EnvAnsi("BLACK_ENGINE_SHARED_INSTANCE_GEOMETRY")=="1";
        fastGeometryBuild_=EnvAnsi("BLACK_ENGINE_FAST_GEOMETRY_BUILD")=="1";
        incrementalGeometryRefit_=EnvAnsi("BLACK_ENGINE_INCREMENTAL_GEOMETRY_REFIT")=="1";
        sparseGeometryRefit_=incrementalGeometryRefit_&&EnvAnsi("BLACK_ENGINE_SPARSE_GEOMETRY_REFIT")=="1";
        orderedGeometryRefit_=sparseGeometryRefit_&&EnvAnsi("BLACK_ENGINE_ORDERED_GEOMETRY_REFIT")=="1";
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
        if(gpuHint=="warp"&&!device->IsVerifiedSoftwareAdapterV1())
            return Fail("Explicit WARP request did not create a verified software adapter");
        adapterName = device->AdapterName();
        if(native){
            using F=rhi::RuntimeFeatureV1;
            const auto capabilities=device->RuntimeCapabilities();
            for(auto feature:{F::SampledDepth32,F::Compute,F::StorageBuffers,F::CompletionWait})
                if(!capabilities.Has(feature))
                    return Fail("NativeHorizonV1 requires runtime "+std::string(rhi::RuntimeFeatureNameV1(feature)));
        }

        swapChain = device->CreateSwapChain(desc);
        if (!swapChain) return Fail(device->LastError());
        weatherHdrEnabled_=native||legacyFlag("BLACK_ENGINE_H36B_FOG");
        weatherSceneLighting_=weatherHdrEnabled_ &&
            (native||legacyFlag("BLACK_ENGINE_H36B_SCENE_LIGHTING"));
        weatherSkyFog_=weatherHdrEnabled_ &&
            (native||legacyFlag("BLACK_ENGINE_H36B_SKY_FOG"));
        skyFogSourceValid_=false;
        weatherFastSolar_=legacyFlag("BLACK_ENGINE_H36B_FAST_SOLAR");
        weatherFastPlanetary_=legacyFlag("BLACK_ENGINE_H36B_FAST_PLANETARY");
        weatherAnalyticPlanetarySolar_=legacyFlag("BLACK_ENGINE_H36B_ANALYTIC_PLANETARY_SOLAR");
        weatherExactPlanetary_=legacyFlag("BLACK_ENGINE_H36B_EXACT_PLANETARY");
        weatherPlanetaryLatticeCache_=legacyFlag("BLACK_ENGINE_H36B_PLANETARY_LATTICE_CACHE");
        weatherPlanetaryCornerHash_=legacyFlag("BLACK_ENGINE_H36B_PLANETARY_CORNER_HASH");
        weatherPlanetaryFrameCache_=legacyFlag("BLACK_ENGINE_H36B_PLANETARY_FRAME_CACHE");
        solarHistoryEnabled_=legacyFlag("BLACK_ENGINE_BC019_EXACT_HISTORY");
        solarMotionEnabled_=legacyFlag("BLACK_ENGINE_BC019_MOTION_HISTORY");
        weatherPlanetaryHalfResAllocated_=weatherPlanetaryHalfRes_=legacyFlag("BLACK_ENGINE_H36B_PLANETARY_HALF_RES");
        weatherAdaptiveMarch_=legacyFlag("BLACK_ENGINE_H36B_ADAPTIVE_MARCH");
        weatherEmptySpaceSkip_=legacyFlag("BLACK_ENGINE_H36B_EMPTY_SKIP");
        weatherDensityCache_=legacyFlag("BLACK_ENGINE_H36B_DENSITY_CACHE");
        weatherAsyncDensityCache_=legacyFlag("BLACK_ENGINE_H36B_ASYNC_DENSITY_CACHE");
        if (weatherHdrEnabled_ &&
            ((!native&&EnvAnsi("BLACK_ENGINE_HDR_SCENE")!="1") ||
             !device->SupportsSampledDepth32V1()))
            return Fail("H3.6B fog needs BLACK_ENGINE_HDR_SCENE=1 and sampled D32 support");
        rhi::TextureDesc depthDesc;
        depthDesc.width = w;
        depthDesc.height = h;
        depthDesc.format = rhi::TextureFormat::Depth32_Float;
        depthDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
        if (weatherHdrEnabled_)
            depthDesc.usage |= static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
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
            (native||frameGraphOverride != "0");
        hdrSceneGraphEnabled = native||EnvAnsi("BLACK_ENGINE_HDR_SCENE") == "1";
        verificationHdrEnabled_=hdrSceneGraphEnabled&&(native?options.verifyLinearHdr:(options.verifyLinearHdr||EnvAnsi("BLACK_ENGINE_VERIFY_LINEAR_HDR")=="1"));
        verificationWeatherHdr_=verificationHdrEnabled_&&(native?options.verifyWeatherHdr:(options.verifyWeatherHdr||EnvAnsi("BLACK_ENGINE_VERIFY_WEATHER_HDR")=="1"));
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
        if(verificationHdrEnabled_)colorDesc.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
        // Native offscreen SDR retains its ordinary copy path while allowing
        // opt-in sampling of the already encoded scene color.
        if(offscreenFrameGraphEnabled&&!hdrSceneGraphEnabled)
            colorDesc.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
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
                                           std::strlen(source->pixel), language == "wgsl" ? "FSMain" : "PSMain", "ps_5_0");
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

        webgpuInstanceVertex_={};webgpuInstancePipeline_={};
        if(language=="wgsl"&&!hdrSceneGraphEnabled&&device->SupportsInstanceStream()&&
           device->SupportsQueueOrderedInstanceUpdateV1()) {
            webgpuInstanceVertex_=device->CreateShader(rhi::ShaderStage::Vertex,kWgslInstanceVertex,
                std::strlen(kWgslInstanceVertex),"VSInstanced","wgsl");
            if(webgpuInstanceVertex_) {
                auto instancedDesc=pipelineDesc;instancedDesc.vertexShader=webgpuInstanceVertex_;
                webgpuInstancePipeline_=device->CreateInstancePipelineV1(instancedDesc);
            }
            // Keep the original ordinary pipeline available if the optional
            // layout cannot be allocated. No false synchronous wait support.
            if(!webgpuInstancePipeline_&&webgpuInstanceVertex_) {
                device->Destroy(webgpuInstanceVertex_);webgpuInstanceVertex_={};
            }
        }

        if (hdrSceneGraphEnabled) {
            // A real scene-wide sampled HDR post-process path, not a
            // center-texel-only shader. The full-screen triangle uses the
            // existing position/color vertex ABI and 64-byte WVP.
            const char* toneSource = options.nativeHdrBloomV1
                ? (language == "hlsl" ? horizon::shaders::kHdrSceneBloomPixelHlsl
                                      : horizon::shaders::kHdrSceneBloomPixelGlsl)
                : options.nativeFilmicCompositeV1
                ? (language == "hlsl" ? horizon::shaders::kHdrSceneFilmicPixelHlsl
                                      : horizon::shaders::kHdrSceneFilmicPixelGlsl)
                : options.nativeSpatialAntialiasV1
                ? (language == "hlsl" ? horizon::shaders::kHdrSceneSpatialAAPixelHlsl
                                      : horizon::shaders::kHdrSceneSpatialAAPixelGlsl)
                : (language == "hlsl" ? horizon::shaders::kHdrSceneCompositePixelHlsl
                                      : horizon::shaders::kHdrSceneCompositePixelGlsl);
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
            if(temporalResolveEnabled_){
                static constexpr char temporalSource[]=
#include "shaders/generated/black_horizon_temporal_resolve_source.h"
                ;
                temporalShader_=device->CreateShader(rhi::ShaderStage::Pixel,temporalSource,std::strlen(temporalSource),"main","ps_5_0");
                rhi::GraphicsResourceBindingV1 bindings[5]{};
                for(unsigned i=0;i<5;++i)bindings[i].binding=i;
                bindings[4].kind=rhi::GraphicsResourceKindV1::UniformBuffer;
                const rhi::GraphicsResourceLayoutV1 layout{1,bindings,5};
                auto desc=post;desc.pixelShader=temporalShader_;
                desc.renderTargetFormats[0]=rhi::TextureFormat::RGBA32_Float;
                desc.sampledColorTextureV1=false;desc.graphicsResourceLayoutV1=&layout;
                temporalPipeline_=temporalShader_?device->CreatePipeline(desc):rhi::PipelineHandle{};
                if(!temporalPipeline_)return Fail("Temporal resolve pipeline: "+device->LastError());
            }
        }

        // H3.6B-006: first live, opt-in, perspective-correct fog post-pass.
        // Disabled by default; separate output avoids HDR feedback hazards.
        if (weatherHdrEnabled_) {
            planetarySpecialization_=native||legacyFlag("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION");
            planetaryZeroWork_=legacyFlag("BLACK_ENGINE_H36B_PLANETARY_ZERO_WORK");
            planetaryGradientEnabled_=legacyFlag("BLACK_ENGINE_H36B_PLANETARY_GRADIENT_ATLAS");
            planetarySolarReuse_=legacyFlag("BLACK_ENGINE_H36B_PLANETARY_SOLAR_REUSE");
            solarGpuEnabled_=legacyFlag("BLACK_ENGINE_BC017_SOLAR_CACHE");
            solarCoherentEnabled_=legacyFlag("BLACK_ENGINE_BC018_COHERENT");
            solarSharedEnabled_=legacyFlag("BLACK_ENGINE_BC018_SHARED");
            solarTerminateEnabled_=legacyFlag("BLACK_ENGINE_BC018_TERMINATE");
            solarBatchedEnabled_=legacyFlag("BLACK_ENGINE_BC020_BATCHED");
            solarEmptyEnabled_=legacyFlag("BLACK_ENGINE_BC018_EMPTY");
            solarEmptyIncremental_=legacyFlag("BLACK_ENGINE_BC018_INCREMENTAL_EMPTY");
            const bool deferUniversal=planetarySpecialization_&&(native||legacyFlag("BLACK_ENGINE_H36B_DEFER_UNIVERSAL"));
            if(!deferUniversal&&!EnsureWeatherPipeline(false))return false;
            if(planetarySpecialization_&&!EnsureWeatherPipeline(true))return false;
            if (!CreateWeatherTargets())return false;
        }

        // BH-001D preview: explicitly opt-in, classic meshes with authored normals
        // only. Atlas, virtual page and GPU-driven submissions remain unlit.
        blackHorizonClassicEnabled = native||EnvAnsi("BLACK_ENGINE_BLACK_HORIZON") == "1";
        const auto localMode=EnvAnsi("BLACK_ENGINE_LOCAL_LIGHTS");
        localLightMode_=native?3u:localMode=="3"?3u:localMode=="2"?2u:localMode=="1"?1u:0u;
        const auto shadowMode=EnvAnsi("BLACK_ENGINE_SUN_SHADOWS");
        sunShadowMode_=native?2u:shadowMode=="2"?2u:shadowMode=="1"?1u:0u;
        sunShadowCacheEnabled_=sunShadowMode_&&legacyFlag("BLACK_ENGINE_SUN_SHADOW_CACHE");
        sunClipmap_=sunShadowMode_&&(native||legacyFlag("BLACK_ENGINE_SUN_SHADOW_CLIPMAP"));
        if(sunClipmap_&&sunShadowCacheEnabled_)return Fail("Clipmap preview does not support whole-map cache");
        sunClipmapCache_=sunClipmap_&&(native||legacyFlag("BLACK_ENGINE_SUN_SHADOW_CLIPMAP_CACHE"));
        sunClipmapFastPlan_=sunClipmapCache_&&(native||legacyFlag("BLACK_ENGINE_SUN_SHADOW_CLIPMAP_FAST_PLAN"));
        sunClipmapPanPlan_=sunClipmapFastPlan_&&(native||legacyFlag("BLACK_ENGINE_SUN_SHADOW_CLIPMAP_PAN_PLAN"));
        sunClipmapEmptyAlias_=sunClipmap_&&(native||legacyFlag("BLACK_ENGINE_SUN_SHADOW_EMPTY_ALIAS"));
        sunClipmapHierarchyDemand_=sunClipmap_&&(native||legacyFlag("BLACK_ENGINE_SUN_SHADOW_HIERARCHY_DEMAND"));
        sunClipmapPersistent_=sunClipmapPanPlan_&&sunClipmapEmptyAlias_&&
            (native||legacyFlag("BLACK_ENGINE_SUN_SHADOW_PERSISTENT"));
        sunClipmapAdaptiveAtlas_=sunClipmapPersistent_&&
            (native||legacyFlag("BLACK_ENGINE_SUN_SHADOW_ADAPTIVE_ATLAS"));
        sunShadowDepthOnly_=sunClipmap_&&(native||legacyFlag("BLACK_ENGINE_SUN_SHADOW_DEPTH_ONLY"))&&
            device->SupportsDepthOnlyRegionPassV1();
        if(pointShadowLightIndex_!=UINT32_MAX&&(!sunShadowDepthOnly_||!device->SupportsSampledDepth32V1()))return Fail("Point shadow requires native depth-only region passes");
        sunShadowUniformRingEnabled_=sunClipmap_&&(native||legacyFlag("BLACK_ENGINE_SUN_SHADOW_UNIFORM_RING"))&&
            (device->BackendName()=="Direct3D 12"||device->Api()==rhi::Api::Vulkan);
        if(sunShadowMode_){
            if(!device->SupportsSampledDepth32V1())return Fail("Sun shadows require sampled D32");
            if(!localLightMode_)localLightMode_=1;
        }
        localLightOrdered_=localLightMode_&&(native||legacyFlag("BLACK_ENGINE_LOCAL_LIGHT_ORDERED_UPLOAD"))&&
            device->SupportsOrderedBufferUpdatesV1();
        localLightGpuTransform_=localLightOrdered_&&(native||legacyFlag("BLACK_ENGINE_LOCAL_LIGHT_GPU_TRANSFORM"));
        if(localLightMode_&&(!blackHorizonClassicEnabled||!hdrSceneGraphEnabled||
            (device->BackendName()!="Direct3D 12"&&device->Api()!=rhi::Api::Vulkan)))
            return Fail("Local lights require native Black-Horizon HDR rendering");
        const std::string aerialScaleRequest =
            native?std::string{}:EnvAnsi("BLACK_ENGINE_AERIAL_WORLD_SCALE");
        if (!aerialScaleRequest.empty()) {
            char* end=nullptr;
            const float scale=std::strtof(
                aerialScaleRequest.c_str(),&end);
            if (!end || end==aerialScaleRequest.c_str() ||
                *end!='\0' || !std::isfinite(scale) ||
                scale<1.0f || scale>10000.0f ||
                !blackHorizonClassicEnabled || !hdrSceneGraphEnabled)
                return Fail("BLACK_ENGINE_AERIAL_WORLD_SCALE must be 1..10000 metres/unit in native HDR Black-Horizon preview");
            aerialPreviewMetersPerWorldUnit_=scale;
        }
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
                const char* texturedPs = !giWorldField_.empty()?(language=="hlsl"?horizon::shaders::kGiWorldTexturedPixelHlsl:(giWorldField_[0]==horizon::kGiWorldMagicV6?horizon::shaders::kGiWorldTexturedCandidatesReflectionPixelGlsl:giWorldField_[0]==horizon::kGiWorldMagicV5?horizon::shaders::kGiWorldTexturedCandidatesPixelGlsl:giWorldField_[0]==horizon::kGiWorldMagicV4?(pointShadowEmitterRadius_>0.f?horizon::shaders::kGiWorldTexturedPenumbraPixelGlsl:horizon::shaders::kGiWorldTexturedPixelGlsl):(pointShadowEmitterRadius_>0.f?horizon::shaders::kGiWorldTexturedPenumbraNoReflectionPixelGlsl:horizon::shaders::kGiWorldTexturedNoReflectionPixelGlsl))):sunClipmap_ ? (pointShadowLightIndex_!=UINT32_MAX?(!giSurfaceGroups_.empty()?(language=="hlsl"?horizon::shaders::kGiRoomTexturedPixelHlsl:horizon::shaders::kGiRoomTexturedPixelGlsl):(language=="hlsl"?horizon::shaders::kLocalShadowTexturedPixelHlsl:horizon::shaders::kLocalShadowTexturedPixelGlsl)):(language=="hlsl"?horizon::shaders::kSunClipmapTexturedPixelHlsl:horizon::shaders::kSunClipmapTexturedPixelGlsl)) : sunShadowMode_ ? (language=="hlsl"?horizon::shaders::kSunShadowTexturedPixelHlsl:horizon::shaders::kSunShadowTexturedPixelGlsl) : localLightMode_ ? (language=="hlsl"?horizon::shaders::kLocalLightTexturedPixelHlsl:horizon::shaders::kLocalLightTexturedPixelGlsl) : language == "hlsl"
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
                // Material shaders are ready; raster/sampler PSOs are built
                // lazily during scene reconciliation before encoder recording.

                // H1.0D.2: normal-mapped materials add an authored
                // tangent stream plus a third independently addressed 2D
                // texture. Keep the accepted C.3 path intact and build a
                // separate shader family with lazily resolved sampler variants.
                const char* normalMappedVs = language == "hlsl"
                    ? horizon::shaders::kNormalMappedPbrVertexHlsl
                    : horizon::shaders::kNormalMappedPbrVertexGlsl;
                const char* normalMappedPs = !giWorldField_.empty()?(language=="hlsl"?horizon::shaders::kGiWorldNormalPixelHlsl:(giWorldField_[0]==horizon::kGiWorldMagicV6?horizon::shaders::kGiWorldNormalCandidatesReflectionPixelGlsl:giWorldField_[0]==horizon::kGiWorldMagicV5?horizon::shaders::kGiWorldNormalCandidatesPixelGlsl:giWorldField_[0]==horizon::kGiWorldMagicV4?(pointShadowEmitterRadius_>0.f?horizon::shaders::kGiWorldNormalPenumbraPixelGlsl:horizon::shaders::kGiWorldNormalPixelGlsl):(pointShadowEmitterRadius_>0.f?horizon::shaders::kGiWorldNormalPenumbraNoReflectionPixelGlsl:horizon::shaders::kGiWorldNormalNoReflectionPixelGlsl))):sunClipmap_ ? (pointShadowLightIndex_!=UINT32_MAX?(giFloorMaterial_?(language=="hlsl"?horizon::shaders::kGiFloorNormalPixelHlsl:horizon::shaders::kGiFloorNormalPixelGlsl):(!giSurfaceGroups_.empty()?(language=="hlsl"?horizon::shaders::kGiRoomNormalPixelHlsl:horizon::shaders::kGiRoomNormalPixelGlsl):(language=="hlsl"?horizon::shaders::kLocalShadowNormalPixelHlsl:horizon::shaders::kLocalShadowNormalPixelGlsl))):(language=="hlsl"?horizon::shaders::kSunClipmapNormalPixelHlsl:horizon::shaders::kSunClipmapNormalPixelGlsl)) : sunShadowMode_ ? (language=="hlsl"?horizon::shaders::kSunShadowNormalPixelHlsl:horizon::shaders::kSunShadowNormalPixelGlsl) : localLightMode_ ? (language=="hlsl"?horizon::shaders::kLocalLightNormalPixelHlsl:horizon::shaders::kLocalLightNormalPixelGlsl) : language == "hlsl"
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


                // H1.0E.2b: emissive texture is an independent sRGB
                // resource at binding 8. Preserve authored wrap state without
                // changing the accepted C.3/D.2 pipeline families.
                const char* emissivePs = !giWorldField_.empty()?(language=="hlsl"?horizon::shaders::kGiWorldEmissivePixelHlsl:(giWorldField_[0]==horizon::kGiWorldMagicV6?horizon::shaders::kGiWorldEmissiveCandidatesReflectionPixelGlsl:giWorldField_[0]==horizon::kGiWorldMagicV5?horizon::shaders::kGiWorldEmissiveCandidatesPixelGlsl:giWorldField_[0]==horizon::kGiWorldMagicV4?(pointShadowEmitterRadius_>0.f?horizon::shaders::kGiWorldEmissivePenumbraPixelGlsl:horizon::shaders::kGiWorldEmissivePixelGlsl):(pointShadowEmitterRadius_>0.f?horizon::shaders::kGiWorldEmissivePenumbraNoReflectionPixelGlsl:horizon::shaders::kGiWorldEmissiveNoReflectionPixelGlsl))):sunClipmap_ ? (pointShadowLightIndex_!=UINT32_MAX?(!giSurfaceGroups_.empty()?(language=="hlsl"?horizon::shaders::kGiRoomEmissivePixelHlsl:horizon::shaders::kGiRoomEmissivePixelGlsl):(language=="hlsl"?horizon::shaders::kLocalShadowEmissivePixelHlsl:horizon::shaders::kLocalShadowEmissivePixelGlsl)):(language=="hlsl"?horizon::shaders::kSunClipmapEmissivePixelHlsl:horizon::shaders::kSunClipmapEmissivePixelGlsl)) : sunShadowMode_ ? (language=="hlsl"?horizon::shaders::kSunShadowEmissivePixelHlsl:horizon::shaders::kSunShadowEmissivePixelGlsl) : localLightMode_ ? (language=="hlsl"?horizon::shaders::kLocalLightEmissivePixelHlsl:horizon::shaders::kLocalLightEmissivePixelGlsl) : language == "hlsl"
                    ? horizon::shaders::kUvEmissivePbrPixelHlsl
                    : horizon::shaders::kUvEmissivePbrPixelGlsl;
                const bool pbrWorkSkip=!localLightMode_&&EnvAnsi("BLACK_ENGINE_PBR_WORK_SKIP")=="1";
                pbrWorkSkipActive_=pbrWorkSkip;
                const char* emissiveNormalPs = !giWorldField_.empty()?(language=="hlsl"?horizon::shaders::kGiWorldPbrPixelHlsl:(giWorldField_[0]==horizon::kGiWorldMagicV6?horizon::shaders::kGiWorldPbrCandidatesReflectionPixelGlsl:giWorldField_[0]==horizon::kGiWorldMagicV5?horizon::shaders::kGiWorldPbrCandidatesPixelGlsl:giWorldField_[0]==horizon::kGiWorldMagicV4?(pointShadowEmitterRadius_>0.f?horizon::shaders::kGiWorldPbrPenumbraPixelGlsl:horizon::shaders::kGiWorldPbrPixelGlsl):(pointShadowEmitterRadius_>0.f?horizon::shaders::kGiWorldPbrPenumbraNoReflectionPixelGlsl:horizon::shaders::kGiWorldPbrNoReflectionPixelGlsl))):sunClipmap_ ? (pointShadowLightIndex_!=UINT32_MAX?(giFloorMaterial_?(language=="hlsl"?horizon::shaders::kGiFloorPbrPixelHlsl:horizon::shaders::kGiFloorPbrPixelGlsl):(!giSurfaceGroups_.empty()?(language=="hlsl"?horizon::shaders::kGiRoomPbrPixelHlsl:horizon::shaders::kGiRoomPbrPixelGlsl):(language=="hlsl"?horizon::shaders::kLocalShadowPbrPixelHlsl:horizon::shaders::kLocalShadowPbrPixelGlsl))):(language=="hlsl"?horizon::shaders::kSunClipmapPbrPixelHlsl:horizon::shaders::kSunClipmapPbrPixelGlsl)) : sunShadowMode_ ? (language=="hlsl"?horizon::shaders::kSunShadowPbrPixelHlsl:horizon::shaders::kSunShadowPbrPixelGlsl) : localLightMode_
                    ? (language=="hlsl"?horizon::shaders::kLocalLightPbrPixelHlsl:horizon::shaders::kLocalLightPbrPixelGlsl)
                    : pbrWorkSkip
                    ? (language=="hlsl"?horizon::shaders::kPbrWorkSkipPixelHlsl:horizon::shaders::kPbrWorkSkipPixelGlsl)
                    : (language=="hlsl"?horizon::shaders::kNormalEmissivePbrPixelHlsl:horizon::shaders::kNormalEmissivePbrPixelGlsl);
                emissivePixelShader = device->CreateShader(
                    rhi::ShaderStage::Pixel,emissivePs,
                    std::strlen(emissivePs),"PSMain","ps_5_0");
                emissiveNormalMappedPixelShader = device->CreateShader(
                    rhi::ShaderStage::Pixel,emissiveNormalPs,
                    std::strlen(emissiveNormalPs),"PSMain","ps_5_0");
                if (!emissivePixelShader || !emissiveNormalMappedPixelShader)
                    return Fail("Black-Horizon emissive shader creation: " +
                                device->LastError());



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
                const float diffuseEnvironment[4] = {nativeDiffuseEnvironmentV1_[0],nativeDiffuseEnvironmentV1_[1],nativeDiffuseEnvironmentV1_[2],1};
                auto prepareEnvironment = device->BeginCommandList();
                RecordingGuard environmentGuard{device.get(), prepareEnvironment, encoderRecoveryRequired_};
                bool environmentReady = prepareEnvironment &&
                    device->TransitionTexture(prepareEnvironment,cubeDepth,
                                              rhi::TextureState::DepthAttachment) &&
                    device->TransitionTexture(prepareEnvironment,
                                              blackHorizonFallbackEnvironment,
                                              rhi::TextureState::ColorAttachment);
                for (std::uint32_t face=0; face<6 && environmentReady; ++face) {
                    environmentReady = device->BeginTextureCubeFacePass(
                        prepareEnvironment,blackHorizonFallbackEnvironment,
                        cubeDepth,face,0,diffuseEnvironment);
                    if (environmentReady) device->EndRenderPass(prepareEnvironment);
                }
                environmentReady = environmentReady &&
                    device->TransitionTexture(prepareEnvironment,
                        blackHorizonFallbackEnvironment,rhi::TextureState::ShaderRead);
                if (environmentReady) device->EndCommandList(prepareEnvironment);
                const auto environmentFence = environmentReady
                    ? device->Submit(prepareEnvironment) : 0u;
                environmentGuard.Submitted(environmentFence);
                if (!environmentFence) (void)environmentGuard.AbortNow();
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
                {7, rhi::StorageBufferAccess::ReadOnly},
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
                {6, rhi::StorageBufferAccess::ReadOnly},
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

    bool CreateMeshGpu(const MeshData& mesh, MeshGpu& gpu,bool updateable=false) {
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
        if(updateable)vertexDesc.usage|=static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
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

    static WeatherBakeResult BakeWeatherDensity(std::array<float,3> key) {
        WeatherBakeResult result{};
        result.atlas.width=horizon::kCloudCacheWidthV1;
        result.atlas.height=horizon::kCloudCacheHeightV1;
        result.atlas.encoding=horizon::ColorEncodingV1::Linear;
        const auto begin=std::chrono::steady_clock::now();
        result.ok=horizon::BuildCumulusDensityAtlasV1(key[0],key[1],key[2],result.atlas.rgba);
        result.elapsedNs=std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now()-begin).count();
        return result;
    }

    bool PublishWeatherDensity(const std::array<float,3>& key,WeatherBakeResult& result) {
        if(!result.ok)return Fail("Weather density cache build failed");
        const auto begin=std::chrono::steady_clock::now();
        rhi::TextureHandle replacement{};
        if(!UploadMaterialImageGpu(result.atlas,replacement,false))return false;
        const auto end=std::chrono::steady_clock::now();
        if(weatherCache_)device->Destroy(weatherCache_);
        weatherCache_=replacement;weatherCacheKey_=key;
        ++weatherCacheBuildCount_;
        weatherCacheLastBakeNs_=result.elapsedNs;
        weatherCacheLastUploadSubmitNs_=std::chrono::duration_cast<std::chrono::nanoseconds>(end-begin).count();
        return true;
    }

    bool ResolvePlanetaryGradientAtlas(std::array<float,448>& packed) {
        const double x=packed[416],y=packed[417],z=packed[418];
        const double radial=std::hypot(x,y,z);
        if(radial<=0)return true;
        const double factor=packed[420]/radial;
        const double scale=packed[444];
        const double p[3]={x,y,z};
        horizon::PlanetaryGradientOriginsV1 requested{};
        bool reusable=bool(planetaryGradientAtlas_);
        for(int o=0;o<3;++o)for(int axis=0;axis<3;++axis){
            const double frequency=o==0?1.0:o==1?3.0:8.0;
            const double center=std::floor(((p[axis]*(o==2?1.0:factor)-packed[424+axis])/scale)*frequency+17.0);
            if(!std::isfinite(center)||std::abs(center)>1000000)return true;
            const int cell=static_cast<int>(center);
            requested[o][axis]=cell-16;
            const int local=cell-planetaryGradientOrigins_[o][axis];
            if(local<8||local>=24)reusable=false;
        }
        if(!reusable){
            const auto begin=std::chrono::steady_clock::now();
            horizon::MaterialImageRgba8V1 image{};
            image.width=horizon::kPlanetaryGradientWidthV1;
            image.height=horizon::kPlanetaryGradientHeightV1;
            image.encoding=horizon::ColorEncodingV1::Linear;
            if(!horizon::BuildPlanetaryGradientAtlasV1(requested,image.rgba))return Fail("Planetary gradient atlas build failed");
            rhi::TextureHandle replacement{};
            if(!UploadMaterialImageGpu(image,replacement,false))return false;
            if(planetaryGradientAtlas_){
                if(planetaryGradientFence_&&!device->WaitForValue(planetaryGradientFence_)){
                    device->Destroy(replacement);return Fail("Planetary gradient fence: "+device->LastError());
                }
                device->Destroy(planetaryGradientAtlas_);
            }
            planetaryGradientAtlas_=replacement;planetaryGradientOrigins_=requested;
            ++planetaryGradientBuilds_;
            planetaryGradientBuildNs_=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();
        }
        for(int o=0;o<3;++o)for(int axis=0;axis<3;++axis)
            packed[404+4*o+axis]=float(planetaryGradientOrigins_[o][axis]);
        packed[415]=1.f;
        planetaryGradientActive_=true;
        return true;
    }

    bool ResolveWeatherDensityCache(const std::array<float,3>& key) {
        // At most one worker; captures only the immutable shape key.
        // Poll without waiting. GPU operations and publication stay here.
        try {
            if(weatherBake_.valid()&&weatherBake_.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
                auto result=weatherBake_.get();
                if(weatherAsyncDensityCache_&&weatherBakeKey_==key&&
                   (!weatherCache_||weatherCacheKey_!=key)) {
                    if(!PublishWeatherDensity(key,result))return false;
                } else ++weatherCacheBakeDiscardCount_;
            }
            if(weatherCache_&&weatherCacheKey_==key)return true;
            if(!weatherAsyncDensityCache_) {
                auto result=BakeWeatherDensity(key);
                return PublishWeatherDensity(key,result);
            }
            if(!weatherBake_.valid()) {
                weatherBake_=std::async(std::launch::async,[key]{return BakeWeatherDensity(key);});
                weatherBakeKey_=key;
            }
            return true; // procedural path while waiting, never stale texture
        } catch(const std::exception& e) {
            return Fail(std::string("Weather density worker: ")+e.what());
        }
    }

    using PendingMaterialImageUpload=render::PendingMaterialImageUploadV1;
    void DiscardMaterialImageUploads(std::span<PendingMaterialImageUpload> batch) {
        render::DiscardMaterialImageUploadsV1(*device,batch);
    }
    bool PrepareMaterialImageGpu(const horizon::MaterialImageRgba8V1& image,
        PendingMaterialImageUpload& pending,bool generateColorMips=true,bool normalVectorMips=false) {
        std::string error;
        if(!render::PrepareMaterialImageGpuV1(*device,image,pending,generateColorMips,normalVectorMips,error))return Fail(error);
        return true;
    }
    bool SubmitMaterialImageUploadsGpu(std::span<PendingMaterialImageUpload> batch) {
        std::string error;
        if(!render::SubmitMaterialImageUploadsGpuV1(*device,batch,encoderRecoveryRequired_,error))return Fail(error);
        return true;
    }

    bool UploadMaterialImageGpu(const horizon::MaterialImageRgba8V1& image,
                                rhi::TextureHandle& output,
                                bool generateColorMips=true,bool normalVectorMips=false) {
        output={};
        PendingMaterialImageUpload pending;
        if(!PrepareMaterialImageGpu(image,pending,generateColorMips,normalVectorMips) ||
           !SubmitMaterialImageUploadsGpu(std::span(&pending,1)))return false;
        output=pending.texture;
        return true;
    }


    rhi::PipelineHandle ResolveMaterialRasterPipeline(
        HorizonMaterialPipelineFamily family,std::uint8_t samplerMode,
        bool doubleSided,bool reflected,bool blend,std::uint32_t anisotropy=1) {
        const auto plan=render::MakeMaterialRasterKeyV1(family,samplerMode,doubleSided,reflected,blend,anisotropy);
        const auto key=plan.key;
        const bool normalMapped=plan.normalMapped,emissive=plan.emissive,rasterReflected=plan.rasterReflected;
        if (const auto found=horizonMaterialRasterPipelines_.find(key);
            found!=horizonMaterialRasterPipelines_.end())
            return found->second;

        const auto bindings=render::BuildMaterialBindingPlanV1(plan,localLightMode_!=0,sunShadowMode_!=0,
                                                               pointShadowLightIndex_!=UINT32_MAX,anisotropy);
        const auto layout=bindings.Layout();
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
        // Renderer camera clip Y is inverted on Vulkan to preserve the
        // Direct3D upright-image convention with its positive-height viewport.
        // That reflection also reverses the scene triangle winding. Apply it
        // together with the existing negative-determinant world transform
        // rule, so MASK/BLEND, single-sided culling and gl_FrontFacing stay
        // consistent across backends. Raw-RHI pipeline winding is unchanged.
        desc.frontFaceV1=render::SceneFrontFace(device->Api(), rasterReflected);
        // Opaque and cutout share the raster state; the material shader
        // discards cutout fragments. Blended radiance never manufactures an
        // opaque-depth marker in the independent HDR coverage lane.
        const auto coverage=horizon::CoverageRasterPolicyV1(
            blend?horizon::SceneCoverageV1::Translucent:horizon::SceneCoverageV1::Opaque,
            weatherHdrEnabled_);
        desc.blendModeV1=coverage.blend?rhi::GraphicsBlendModeV1::Alpha:rhi::GraphicsBlendModeV1::Opaque;
        desc.depthTest=coverage.depthTest;
        desc.depthWrite=coverage.depthWrite;
        desc.colorWriteMaskV1=coverage.colorWriteMask;

        const auto created=device->CreatePipeline(desc);
        if (!created) {
            Fail("Black-Horizon material raster pipeline creation: " +
                 device->LastError());
            return {};
        }
        try { horizonMaterialRasterPipelines_.emplace(key,created); }
        catch (...) {
            device->Destroy(created);
            Fail("Black-Horizon material pipeline cache allocation failed");
            return {};
        }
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
        auto material=MaterialParametersFromAsset(owner);
        if(nativeAtmosphereDiffuseV1_||nativeDiffuseEnvironmentV1_!=std::array<float,3>{})material.diagnosticEnvironmentWeight=1.f;
        if(!horizon::PackTexturedPbrV1(material,light,{0,0,1},output))return false;
        unsigned giGroup=giFloorMaterial_.get()==&owner?1u:0u;
        for(unsigned i=0;i<giSurfaceGroups_.size();++i)if(giSurfaceGroups_[i].get()==&owner)giGroup=i+1;
        output.roughnessEnvScale[3]=(nativeOpaqueMaterialMipFilteringV1_&&owner.alphaMode==horizon::AlphaModeV1::Opaque?1.f:0.f)+(nativeShadowTentFilterV1_?2.f:0.f)+(nativePerspectiveMaterialViewV1_?4.f:0.f)+(nativeGeometricReceiverPlaneV1_?8.f:0.f)+(nativeHemisphericalDiffuseV1_?16.f:0.f)+(nativeAnalyticEnvironmentSpecularV1_?32.f:0.f)+(nativeAtmosphereDiffuseV1_?64.f:0.f)+(nativeAtmosphereReflectionV1_?128.f:0.f)+(nativeShadowContinuousTentV1_?256.f:0.f)+(nativeBakedVertexOcclusionV1_&&owner.bakedVertexOcclusionV1?512.f:0.f)+(nativeHorizonProfile_&&owner.nativeThinGlassV1?1024.f:0.f)+(owner.nativePackedTerrainDetailV1?2048.f:0.f)+(owner.nativePackedTerrainNormalV1?4096.f:0.f)+(owner.nativePackedTerrainPortableFilterV1?8192.f:0.f)+(owner.nativePackedTerrainAdaptiveFilterV1?16384.f:0.f)+(32768.f*float(giGroup));
        return true;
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

    // Initial narrow live path. New allocations on changed light/view state
    // keep previous submissions immutable; unchanged frames reuse the buffers.
    // BEP025 bounded opaque directional shadow reference. Fit the whole
    // scene, including offscreen casters; no virtual residency or culling.
    // Shared by full and stationary-plan paths: identical arithmetic for
    // camera anchor and power-of-two world-page selection.
    bool ConfigureSunClipmapWindow(const horizon::ShadowBoundsV1& bounds,
        const horizon::DirectionalShadowPlanV1& basis,horizon::DirectionalShadowDescV1& desc){
        desc.pagesPerAxis=kClipmapPagesPerAxis;desc.levels=kClipmapLevels;desc.pageTexels=nativeShadowPageTexelsV1_;desc.finestTexelWorld=.015625*128.0/desc.pageTexels;
        desc.levelExponentStep=nativeShadowClipmapExponentStepV1_;
        // No ordinary receivers: keep a neutral camera-independent clear atlas.
        if(nativeHorizonProfile_&&geometryBatches.empty()){desc.cameraPosition={0,0,0};return true;}
        for(unsigned j=0;j<3;++j){
            double eye=0;for(unsigned k=0;k<3;++k)eye-=double(view.at(3,k))*view.at(j,k);
            if(!std::isfinite(eye)||std::abs(eye)>1.e5)return false;
            desc.cameraPosition[j]=float(eye);
        }
        double extent=0;
        for(const auto& axis:{basis.right,basis.up}){
            double center=0,lo=0,hi=0;
            for(unsigned j=0;j<3;++j){
                center+=desc.cameraPosition[j]*axis[j];
                double a=bounds.min[j]*axis[j],b=bounds.max[j]*axis[j];
                lo+=(std::min)(a,b);hi+=(std::max)(a,b);
            }
            extent=(std::max)(extent,(std::max)(std::abs(lo-center),std::abs(hi-center)));
        }
        const double outerScale=std::ldexp(1.0,int((desc.levels-1)*desc.levelExponentStep));
        while(desc.finestTexelWorld*desc.pageTexels*outerScale<extent+.01)desc.finestTexelWorld*=2;
        return true;
    }
    bool SunClipmapWindowMatches(const horizon::DirectionalShadowPlanV1& old,
        const horizon::DirectionalShadowDescV1& desc) const noexcept{
        const unsigned per=desc.pagesPerAxis*desc.pagesPerAxis;
        if(old.pages.size()!=std::size_t(per)*desc.levels||desc.pagesPerAxis!=kClipmapPagesPerAxis||
            desc.levels!=kClipmapLevels||old.pageTexels!=desc.pageTexels||old.guardTexels!=desc.guardTexels)return false;
        const double cx=double(desc.cameraPosition[0])*old.right[0]+double(desc.cameraPosition[1])*old.right[1]+double(desc.cameraPosition[2])*old.right[2];
        const double cy=double(desc.cameraPosition[0])*old.up[0]+double(desc.cameraPosition[1])*old.up[1]+double(desc.cameraPosition[2])*old.up[2];
        for(unsigned l=0;l<desc.levels;++l){
            const auto& first=old.pages[l*per];
            const double texel=std::ldexp(desc.finestTexelWorld,int(l*desc.levelExponentStep)),size=texel*desc.pageTexels;
            if(first.texelWorld!=texel||first.key.level!=l||
                first.key.x!=static_cast<std::int64_t>(std::floor(cx/size))-desc.pagesPerAxis/2||
                first.key.y!=static_cast<std::int64_t>(std::floor(cy/size))-desc.pagesPerAxis/2)return false;
        }
        return true;
    }
    bool EnsureSunShadowAtlas(unsigned rows){
        if(sunShadowDepth_&&(sunShadowDepthOnly_||sunShadowScratch_)&&(!sunClipmap_||rows==sunClipmapAtlasRows_))return true;
        const bool replacing=bool(sunShadowDepth_)||bool(sunShadowScratch_);
        // Wait only when replacing an allocation. Old descriptors and GPU
        // work must be finished before the handles are retired.
        if(replacing&&sunShadowAtlasFence_&&!device->WaitForValue(sunShadowAtlasFence_))
            return Fail("Shadow atlas resize wait: "+device->LastError());
        rhi::TextureDesc td{};
        td.width=sunClipmap_?kClipmapColumns*ClipmapTile():kSunShadowSize;
        td.height=sunClipmap_?rows*ClipmapTile():kSunShadowSize;
        td.format=rhi::TextureFormat::Depth32_Float;
        td.usage=static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil)|static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
        auto nextDepth=device->CreateTexture(td);
        if(!nextDepth)return Fail(device->LastError());
        td.format=rhi::TextureFormat::RGBA8_Unorm;
        td.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget);
        rhi::TextureHandle nextScratch{};
        if(!sunShadowDepthOnly_){
            nextScratch=device->CreateTexture(td);
            if(!nextScratch){auto why=device->LastError();device->Destroy(nextDepth);return Fail(why);}
        }
        if(sunShadowDepth_)device->Destroy(sunShadowDepth_);
        if(sunShadowScratch_)device->Destroy(sunShadowScratch_);
        sunShadowDepth_=nextDepth;sunShadowScratch_=nextScratch;
        sunClipmapAtlasRows_=rows;sunShadowAtlasFence_=0;
        ++sunClipmapAtlasAllocations_;
        if(replacing)++sunClipmapAtlasResizes_;
        return true;
    }
    bool InstallSunClipmapSlots(std::span<const std::uint32_t> oldPages){
        if(oldPages.size()!=kClipmapPageCount)return Fail("Clipmap slot mapping invalid");
        sunClipmapReusable_.fill(0);sunClipmapSlots_.fill(UINT32_MAX);
        std::array<bool,kClipmapPhysicalCapacity> used{};
        // Only an exact-key successful camera-only pan proves the entire
        // historical caster/depth domain unchanged, including off-window pages.
        sunClipmapPendingHistory_={};
        if(sunClipmapPersistent_&&sunClipmapPanHit_)
            sunClipmapPendingHistory_=sunClipmapTileHistory_;
        sunClipmapDemanded_.fill(1);
        if(sunClipmapHierarchyDemand_){
            std::vector<std::uint8_t> demand;
            if(horizon::SelectDirectionalShadowHierarchyDemandV1(sunClipmapPlan_,demand)&&demand.size()==kClipmapPageCount)
                std::copy(demand.begin(),demand.end(),sunClipmapDemanded_.begin());
        }
        sunClipmapUndemanded_=unsigned(std::count(sunClipmapDemanded_.begin(),sunClipmapDemanded_.end(),0));
        sunClipmapPhysicalPages_=kClipmapPageCount-sunClipmapUndemanded_;
        // A missing logical page would fall back to coarser resolution.
        // Instead all empty pages select the same explicitly cleared tile.
        sunClipmapSharedEmptySlot_=UINT32_MAX;sunClipmapEmptyRepresentative_=UINT32_MAX;
        unsigned empty=0;
        if(sunClipmapEmptyAlias_)for(unsigned i=0;i<kClipmapPageCount;++i)
            if(sunClipmapDemanded_[i]&&horizon::ShadowPageCastersV1(sunClipmapPlan_,i).empty()){
                if(!empty)sunClipmapEmptyRepresentative_=i;
                ++empty;
            }
        if(empty){sunClipmapEmptyAliases_=empty-1;sunClipmapPhysicalPages_-=empty-1;}
        // Keep 8 spare physical slots when possible. Grow on demand, but shrink
        // only at a full replan with a different scene/depth key, avoiding
        // reallocating every time the camera crosses a window boundary.
        unsigned rows=kClipmapRows;
        if(sunClipmapAdaptiveAtlas_){
            rows=2;
            const auto wanted=(std::min)(kClipmapPhysicalCapacity,sunClipmapPhysicalPages_+8);
            while(rows*kClipmapColumns<wanted)rows*=2;
            if(sunShadowDepth_&&(sunClipmapPanHit_||sunShadowPendingKey_==sunClipmapCommittedKey_))
                rows=(std::max)(rows,sunClipmapAtlasRows_);
        }
        const bool resetAtlas=!sunShadowDepth_||(!sunShadowDepthOnly_&&!sunShadowScratch_)||rows!=sunClipmapAtlasRows_;
        if(!EnsureSunShadowAtlas(rows))return false;
        const unsigned capacity=kClipmapColumns*sunClipmapAtlasRows_;
        std::array<std::uint32_t,kClipmapPageCount> noPrior;
        if(resetAtlas){
            noPrior.fill(UINT32_MAX);oldPages=noPrior;
            sunClipmapPendingHistory_={};
        }
        if(empty){
            const auto shared=capacity-1;
            sunClipmapSharedEmptySlot_=shared;used[shared]=true;
            for(unsigned i=0;i<kClipmapPageCount;++i)if(sunClipmapDemanded_[i]&&horizon::ShadowPageCastersV1(sunClipmapPlan_,i).empty())
                sunClipmapSlots_[i]=shared;
            if(!resetAtlas&&sunClipmapPersistent_&&sunClipmapPanHit_&&sunClipmapCommittedClearTile_){
                sunClipmapReusable_[sunClipmapEmptyRepresentative_]=1;
                ++sunClipmapPagesReused_;
            }
            sunClipmapPendingHistory_[shared]={};
        }
        for(unsigned i=0;i<kClipmapPageCount;++i)if(sunClipmapDemanded_[i]&&oldPages[i]!=UINT32_MAX&&sunClipmapSlots_[i]==UINT32_MAX){
            if(oldPages[i]>=kClipmapPageCount)return Fail("Clipmap prior page invalid");
            auto slot=sunClipmapCommittedSlots_[oldPages[i]];
            if(slot==UINT32_MAX||slot==sunClipmapSharedEmptySlot_)continue; // omitted or reserved
            if(slot>=capacity||used[slot])return Fail("Clipmap cached slot alias");
            sunClipmapSlots_[i]=slot;used[slot]=true;sunClipmapReusable_[i]=1;++sunClipmapPagesReused_;
            if(sunClipmapHierarchyDemand_&&!sunClipmapCommittedDemanded_[oldPages[i]])++sunClipmapRestored_;
        }
        // A valid occupied coarse page may become unneeded while its
        // world-grid key stays in the window. Retain it in spare capacity,
        // but never expose its slot in the receiver table until demanded.
        // There is at most one dormant slot per omitted logical page.
        if(sunClipmapHierarchyDemand_)for(unsigned i=0;i<kClipmapPageCount;++i){
            if(sunClipmapDemanded_[i]||oldPages[i]==UINT32_MAX||
                horizon::ShadowPageCastersV1(sunClipmapPlan_,i).empty())continue;
            if(oldPages[i]>=kClipmapPageCount)return Fail("Clipmap dormant prior page invalid");
            const auto slot=sunClipmapCommittedSlots_[oldPages[i]];
            if(slot>=capacity||used[slot]||sunClipmapDormant_>=capacity-sunClipmapPhysicalPages_)continue;
            sunClipmapSlots_[i]=slot;used[slot]=true;++sunClipmapDormant_;
        }
        // Restore historical pages before any new allocation can evict them.
        // No hash collisions: compare the exact world-grid projection.
        if(sunClipmapPersistent_&&sunClipmapPanHit_)for(unsigned i=0;i<kClipmapPageCount;++i){
            if(!sunClipmapDemanded_[i]||sunClipmapSlots_[i]!=UINT32_MAX||
                horizon::ShadowPageCastersV1(sunClipmapPlan_,i).empty())continue;
            const auto& a=sunClipmapPlan_.pages[i];
            for(unsigned slot=0;slot<capacity;++slot){
                const auto& e=sunClipmapPendingHistory_[slot];const auto& b=e.page;
                if(used[slot]||!e.valid||a.key!=b.key||a.texelWorld!=b.texelWorld||
                    a.guardWorld!=b.guardWorld||a.minX!=b.minX||a.maxX!=b.maxX||
                    a.minY!=b.minY||a.maxY!=b.maxY)continue;
                sunClipmapSlots_[i]=slot;used[slot]=true;sunClipmapReusable_[i]=1;
                ++sunClipmapPagesReused_;++sunClipmapHistoryHits_;break;
            }
        }
        for(unsigned i=0;i<kClipmapPageCount;++i)if(sunClipmapDemanded_[i]&&!sunClipmapReusable_[i]&&sunClipmapSlots_[i]==UINT32_MAX){
            unsigned slot=UINT32_MAX;
            if(sunClipmapPersistent_){
                // Prefer invalid slots; otherwise evict the least recently
                // used unpinned tile. Active and dormant mappings are pinned.
                for(unsigned j=0;j<capacity;++j)if(!used[j]){
                    if(!sunClipmapPendingHistory_[j].valid){slot=j;break;}
                    if(slot==UINT32_MAX||sunClipmapPendingHistory_[j].lastUse<sunClipmapPendingHistory_[slot].lastUse)slot=j;
                }
            }else{
                auto free=std::find(used.begin(),used.begin()+capacity,false);
                if(free!=used.begin()+capacity)slot=unsigned(free-used.begin());
            }
            if(slot>=capacity)return Fail("Clipmap atlas exhausted");
            if(sunClipmapPendingHistory_[slot].valid)++sunClipmapHistoryEvictions_;
            sunClipmapSlots_[i]=slot;used[slot]=true;
            std::array<double,16> mat;
            if(!horizon::DirectionalShadowPageMatrixV1(sunClipmapPlan_,i,mat))return Fail("Clipmap projection invalid");
            for(unsigned j=0;j<16;++j)sunClipmapMatrices_[i].values[j]=float(mat[j]);
        }
        if(sunClipmapPersistent_){
            for(unsigned i=0;i<kClipmapPageCount;++i){
                const auto slot=sunClipmapSlots_[i];
                if(slot>=capacity||slot==sunClipmapSharedEmptySlot_)continue;
                auto& entry=sunClipmapPendingHistory_[slot];
                if(horizon::ShadowPageCastersV1(sunClipmapPlan_,i).empty()){entry={};continue;}
                entry.page=sunClipmapPlan_.pages[i];entry.valid=true;
                if(sunClipmapDemanded_[i])entry.lastUse=sunClipmapHistoryClock_+1;
            }
            for(unsigned j=0;j<capacity;++j)
                if(!used[j]&&sunClipmapPendingHistory_[j].valid)++sunClipmapHistoryRetained_;
        }
        return true;
    }
    bool EnsureSunShadowMaskPipeline(unsigned mode){
        if(sunShadowMaskPipelines_[mode])return true;
        const bool vk=device->Api()==rhi::Api::Vulkan;
        const char* vs=vk?horizon::shaders::kShadowMaskVertexGlsl:horizon::shaders::kShadowMaskVertexHlsl;
        const char* ps=vk?horizon::shaders::kShadowMaskPixelGlsl:horizon::shaders::kShadowMaskPixelHlsl;
        auto v=device->CreateShader(rhi::ShaderStage::Vertex,vs,std::strlen(vs),"VSMain","vs_5_0");
        auto p=device->CreateShader(rhi::ShaderStage::Pixel,ps,std::strlen(ps),"PSMain","ps_5_0");
        if(!v||!p){if(v)device->Destroy(v);if(p)device->Destroy(p);return Fail(device->LastError());}
        using namespace rhi;
        const auto addr=[](unsigned m,unsigned bit){return m&bit?GraphicsTextureAddressV1::Repeat:GraphicsTextureAddressV1::Clamp;};
        const GraphicsResourceBindingV1 bindings[]={
            {3,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment,addr(mode,1),addr(mode,2)},
            {5,GraphicsResourceKindV1::UniformBuffer}};
        const GraphicsResourceLayoutV1 layout{1,bindings,2};
        PipelineDesc pd{};pd.vertexShader=v;pd.pixelShader=p;pd.renderTargetCount=0;
        pd.depthFormat=TextureFormat::Depth32_Float;pd.normalStreamV1=true;pd.texcoordStreamV1=true;
        pd.graphicsResourceLayoutV1=&layout;pd.depthAlphaTestV1=true;
        sunShadowMaskPipelines_[mode]=device->CreatePipeline(pd);
        device->Destroy(v);device->Destroy(p);
        if(!sunShadowMaskPipelines_[mode])return Fail("Sun cutout shadow pipeline: "+device->LastError());
        return true;
    }
    bool PrepareSunShadowFrame(const Scene& scene){
        editorShadowMatrixWrites_=editorShadowMatrixReuses_=editorShadowBufferReuses_=0;
        shadowRangeTests_=shadowRangesRejected_=shadowRangeTriangles_=shadowRangeOmitted_=0;
        shadowBoundsTests_=shadowBulkRejected_=shadowBulkAccepted_=shadowAdaptiveFlatLeaves_=0;
        shadowBridgedTriangles_=shadowBridgedGaps_=0;
        sunShadowDraws_=0;sunShadowSubmittedTriangles_=0;sunShadowBoundsVertices_=0;sunShadowCacheHit_=false;sunShadowRecorded_=false;sunClipmapPagesDrawn_=0;sunClipmapPagesReused_=0;sunClipmapPlanHit_=false;sunClipmapPlanBuilds_=0;sunClipmapPanHit_=false;sunClipmapOverlapTests_=0;sunClipmapAssignmentsReused_=0;
        sunShadowUniformAllocations_=0;sunShadowUniformUpdates_=0;
        sunClipmapUndemanded_=0;sunClipmapDormant_=0;sunClipmapRestored_=0;sunClipmapEmptyAliases_=0;sunClipmapPhysicalPages_=sunClipmap_?kClipmapPageCount:0;
        sunClipmapHistoryHits_=0;sunClipmapHistoryEvictions_=0;sunClipmapHistoryRetained_=0;
        sunClipmapAtlasAllocations_=0;sunClipmapAtlasResizes_=0;
        if(!sunShadowMode_)return true;
        if(!width||!height)return Fail("Shadow viewport invalid");
        for(float f:projection.values)if(!std::isfinite(f))return Fail("Shadow projection nonfinite");
        for(int i=0;i<4;++i)for(int j=0;j<4;++j)
            if(i!=j&&!(i==2&&j==3)&&!(i==3&&j==2)&&projection.at(i,j)!=0)
                return Fail("Sun shadows require symmetric perspective");
        if(projection.at(2,3)!=-1||projection.at(3,3)!=0||projection.at(2,2)>=-1||
           projection.at(3,2)>=0||projection.at(0,0)<=0||projection.at(1,1)<=0)
            return Fail("Sun shadows require finite RH perspective");
        for(float f:view.values)if(!std::isfinite(f))return Fail("Shadow view nonfinite");
        if(view.at(0,3)!=0||view.at(1,3)!=0||view.at(2,3)!=0||view.at(3,3)!=1)
            return Fail("Shadow view must be affine");
        for(int i=0;i<3;++i)for(int j=i;j<3;++j){
            double dot=0;for(int k=0;k<3;++k)dot+=double(view.at(k,i))*view.at(k,j);
            if(std::abs(dot-(i==j?1.:0.))>1.e-5)return Fail("Shadow view must be rigid");
        }
        // Only inputs to depth generation enter the key. Camera, local
        // lighting, exposure and positive sun intensity changes do not.
        // Scene mesh owners are immutable under the existing Scene contract.
        const bool hasCaster=std::any_of(geometryBatches.begin(),geometryBatches.end(),[&](const auto& batch){
            return !(nativeHorizonProfile_&&batch.sourceMesh&&batch.sourceMesh->material&&batch.sourceMesh->material->nativeThinGlassV1);
        });
        sunShadowActive_=hasCaster&&scene.LightingV1().sun.enabled&&activeDirectionalLight_.illuminanceLux>0;
        sunShadowPendingKey_={scene.IdentityV1(),scene.StructureRevision(),scene.MeshRevision(),
            scene.TransformRevision(),scene.LodRevision(),renderGeometryRevision_,
            activeDirectionalLight_.directionToLight,sunShadowActive_};
        sunShadowCacheHit_=sunShadowCacheEnabled_&&sunShadowCacheValid_&&sunShadowDepth_&&
            sunShadowPendingKey_==sunShadowCommittedKey_;
        if(sunClipmapFastPlan_&&sunClipmapValid_&&sunShadowDepth_&&sunShadowPipeline_&&
            sunShadowPendingKey_==sunClipmapCommittedKey_){
            horizon::DirectionalShadowDescV1 desc;
            if(!ConfigureSunClipmapWindow(sunClipmapCommittedBounds_,sunClipmapCommittedPlan_,desc))
                return Fail("Clipmap camera outside preview range");
            if(SunClipmapWindowMatches(sunClipmapCommittedPlan_,desc)){
                sunClipmapPlanHit_=true;sunClipmapPagesReused_=sunClipmapCommittedPhysicalPages_;
                sunClipmapPhysicalPages_=sunClipmapCommittedPhysicalPages_;
                sunClipmapUndemanded_=sunClipmapCommittedUndemanded_;
                sunClipmapDormant_=sunClipmapCommittedDormant_;
                sunClipmapHistoryRetained_=sunClipmapCommittedHistoryRetained_;
                sunClipmapEmptyAliases_=kClipmapPageCount-sunClipmapPhysicalPages_-sunClipmapUndemanded_;
                // No depth writes, no copying CSR or caster snapshots.
                // Commit validity again only after successful submit.
                sunClipmapValid_=false;
            }else if(sunClipmapPanPlan_){
                desc.receiverBounds=sunClipmapCommittedBounds_;
                desc.directionToLight=activeDirectionalLight_.directionToLight;
                std::vector<std::uint32_t> oldPages;
                // Exact scene key proves unchanged caster ordering/content.
                // A failed incremental attempt can still use full planning.
                if(horizon::PanDirectionalShadowPlanV1(desc,sunClipmapCommittedPlan_,sunClipmapPlan_,oldPages)){
                    sunClipmapValid_=false;sunClipmapPanHit_=true;
                    sunClipmapPendingScene_=scene.IdentityV1();
                    sunClipmapPendingBounds_=sunClipmapCommittedBounds_;
                    ++sunClipmapPlanBuilds_;
                    sunClipmapOverlapTests_=sunClipmapPlan_.overlapTests;
                    sunClipmapAssignmentsReused_=sunClipmapPlan_.reusedAssignments;
                    if(!InstallSunClipmapSlots(oldPages))return false;
                }
            }
        }
        if(!sunShadowCacheHit_&&!sunClipmapPlanHit_&&!sunClipmapPanHit_){
        // Invalidate before replacing the projection or recording any
        // depth writes; a failed prepare/submit cannot publish this key.
        sunShadowCacheValid_=false;
        horizon::ShadowBoundsV1 bounds{};
        std::vector<horizon::ShadowCasterV1> clipCasters;
        if(sunClipmap_)clipCasters.reserve(geometryBatches.size());
        sunClipmapPendingScene_=scene.IdentityV1();
        const bool priorClipmap=sunClipmapCache_&&sunClipmapValid_&&sunShadowDepth_&&
            sunClipmapCommittedScene_==sunClipmapPendingScene_;
        // Never publish a plan whose prepare/record/submit may fail.
        sunClipmapValid_=false;
        sunClipmapPendingCasters_.clear();
        if(sunClipmapCache_)sunClipmapPendingCasters_.reserve(geometryBatches.size());
        bool any=false;
        for(const auto& batch:geometryBatches){
            // Thin glass has no opaque shadow caster (no colored transmission yet).
            if(nativeHorizonProfile_&&batch.sourceMesh&&batch.sourceMesh->material&&batch.sourceMesh->material->nativeThinGlassV1)continue;
            horizon::GpuTangentFrameV1 tangent{};horizon::GpuNormalMatrixV1 normal{};
            if(!batch.texturedMaterialReady||!batch.sourceMesh||!batch.activeMesh.normals||!batch.activeMesh.texcoords0||
               batch.blackMeshLodEnabled||batch.atlasDriven||
               (batch.materialAlphaMode!=horizon::AlphaModeV1::Opaque&&(!nativeHorizonProfile_||
                    (sunShadowActive_&&batch.shadowMaskCoverage==horizon::ShadowMaskCoverageV1::Unresolved&&
                     !(sunShadowDepthOnly_&&batch.materialAlphaMode==horizon::AlphaModeV1::Mask))))||
               (batch.normalMappedMaterialReady?(!batch.activeMesh.tangents||!horizon::PackTangentFrameV1(batch.world,tangent)):
                    !horizon::PackNormalMatrixV1(batch.world,normal)))
                return Fail("Sun shadow reference requires ordinary opaque textured PBR meshes or supported alpha masks");
            if(sunShadowActive_&&batch.shadowMaskCoverage==horizon::ShadowMaskCoverageV1::Unresolved&&
               !EnsureSunShadowMaskPipeline(batch.materialSamplerMode&3u))return false;
            if(batch.world.at(0,3)!=0||batch.world.at(1,3)!=0||batch.world.at(2,3)!=0||batch.world.at(3,3)!=1)
                return Fail("Shadow world must be affine");
            horizon::ShadowBoundsV1 casterBounds{};
            bool casterAny=false;
            const std::uint64_t casterId=render::ShadowCasterIdV1(batch.entity);
            std::uint64_t revision=1;
            if(priorClipmap){
                auto found=sunClipmapCommittedCasters_.find(casterId);
                if(found!=sunClipmapCommittedCasters_.end()){
                    const auto& old=found->second;
                    revision=old.caster.contentRevision;
                    if(old.mesh==batch.sourceMesh&&
                        old.world.values==batch.world.values){
                        casterBounds=old.caster.bounds;casterAny=true;
                        for(unsigned j=0;j<3;++j){
                            bounds.min[j]=any?(std::min)(bounds.min[j],casterBounds.min[j]):casterBounds.min[j];
                            bounds.max[j]=any?(std::max)(bounds.max[j],casterBounds.max[j]):casterBounds.max[j];
                        }
                        any=true;
                    }else{
                        if(revision==UINT64_MAX)return Fail("Clipmap caster revision exhausted");
                        ++revision;
                    }
                }
            }
            if(const auto* skin=FindGpuSkin(batch.entity)){
                const auto& box=skin->pending.bounds;
                for(unsigned j=0;j<3;++j){
                    casterBounds.min[j]=static_cast<float>(box.lo[j]);casterBounds.max[j]=static_cast<float>(box.hi[j]);
                    bounds.min[j]=any?(std::min)(bounds.min[j],casterBounds.min[j]):casterBounds.min[j];
                    bounds.max[j]=any?(std::max)(bounds.max[j],casterBounds.max[j]):casterBounds.max[j];
                }
                any=casterAny=true;
                revision=renderGeometryRevision_;
                sunShadowBoundsVertices_+=8;
            }
            if(!casterAny)for(const auto& v:batch.sourceMesh->vertices){
                ++sunShadowBoundsVertices_;
                math::Vec3 p{};
                if(!math::TryTransformPoint({v.position[0],v.position[1],v.position[2]},batch.world,p))
                    return Fail("Shadow caster has invalid homogeneous world position");
                const float a[]={p.x,p.y,p.z};
                for(unsigned j=0;j<3;++j){
                    if(!std::isfinite(a[j])||std::abs(a[j])>1.e5f)return Fail("Shadow world outside preview range");
                    bounds.min[j]=any?(std::min)(bounds.min[j],a[j]):a[j];
                    bounds.max[j]=any?(std::max)(bounds.max[j],a[j]):a[j];
                    if(sunClipmap_){
                        casterBounds.min[j]=casterAny?(std::min)(casterBounds.min[j],a[j]):a[j];
                        casterBounds.max[j]=casterAny?(std::max)(casterBounds.max[j],a[j]):a[j];
                    }
                }
                any=true;casterAny=true;
            }
            if(sunClipmap_){
                if(!casterAny)return Fail("Empty clipmap caster");
                clipCasters.push_back({casterId,revision,casterBounds});
                if(sunClipmapCache_&&!sunClipmapPendingCasters_.emplace(casterId,
                    ClipCasterSnapshotV1{batch.sourceMesh,batch.world,clipCasters.back()}).second)
                    return Fail("Duplicate clipmap caster identity");
            }
        }
        if(!any&&sunShadowActive_)return Fail("Shadow caster bounds empty");
        // Reuse BEP022's origin-anchored light basis and orthographic
        // matrix. The single fitted map is not a clipmap/virtual page.
        horizon::DirectionalShadowDescV1 desc;desc.directionToLight=activeDirectionalLight_.directionToLight;
        desc.receiverBounds=bounds;desc.pagesPerAxis=2;desc.levels=1;
        horizon::DirectionalShadowPlanV1 plan;
        if(!horizon::BuildDirectionalShadowPlanV1(desc,{},plan))return Fail("Shadow basis invalid");
        if(sunClipmap_){
            // Full resident four-level 3x3 windows, anchored to the camera.
            // The three-page side retains at least one full page around the
            // camera; grow the finest texel only to cover the complete scene.
            if(!ConfigureSunClipmapWindow(bounds,plan,desc))return Fail("Clipmap camera outside preview range");
            sunClipmapPendingBounds_=bounds;
            ++sunClipmapPlanBuilds_;
            if(!horizon::BuildDirectionalShadowPlanV1(desc,clipCasters,sunClipmapPlan_)||
                sunClipmapPlan_.pages.size()!=kClipmapPageCount)return Fail("Clipmap plan invalid");
            std::array<std::uint32_t,kClipmapPageCount> oldPages;oldPages.fill(UINT32_MAX);
            if(priorClipmap&&sunClipmapCommittedActive_==sunShadowActive_){
                std::vector<std::uint8_t> reusable;
                if(!horizon::MatchDirectionalShadowPagesV1(sunClipmapCommittedPlan_,sunClipmapPlan_,reusable)||
                    reusable.size()!=kClipmapPageCount)return Fail("Clipmap cache match invalid");
                for(unsigned i=0;i<kClipmapPageCount;++i)if(reusable[i]){
                    auto found=std::find_if(sunClipmapCommittedPlan_.pages.begin(),sunClipmapCommittedPlan_.pages.end(),
                        [&](const auto& a){return a.key==sunClipmapPlan_.pages[i].key;});
                    if(found==sunClipmapCommittedPlan_.pages.end())return Fail("Clipmap cached page missing");
                    oldPages[i]=unsigned(found-sunClipmapCommittedPlan_.pages.begin());
                }
            }
            sunClipmapOverlapTests_=sunClipmapPlan_.overlapTests;
            if(!InstallSunClipmapSlots(oldPages))return false;
        }else{
        double lo[2]{},hi[2]{};
        for(unsigned j=0;j<2;++j){
            const auto& basis=j?plan.up:plan.right;
            for(unsigned k=0;k<3;++k){
                double a=bounds.min[k]*basis[k],b=bounds.max[k]*basis[k];
                lo[j]+=(std::min)(a,b);hi[j]+=(std::max)(a,b);
            }
            const double pad=(std::max)(.01,(hi[j]-lo[j])*.01);
            lo[j]-=pad;hi[j]+=pad;
        }
        plan.pages[0].minX=lo[0];plan.pages[0].maxX=hi[0];plan.pages[0].minY=lo[1];plan.pages[0].maxY=hi[1];
        plan.pages[0].guardWorld=0;
        std::array<double,16> mat;
        if(!horizon::DirectionalShadowPageMatrixV1(plan,0,mat))return Fail("Shadow projection invalid");
        for(unsigned j=0;j<16;++j)sunShadowMatrix_.values[j]=float(mat[j]);
        }
        }
        math::Mat4 inv=math::Identity();
        for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)inv.at(i,j)=view.at(j,i);
        for(unsigned j=0;j<3;++j)for(unsigned k=0;k<3;++k)inv.at(3,j)-=view.at(3,k)*inv.at(k,j);
        const auto viewToShadow=math::Multiply(inv,sunShadowMatrix_);
        std::array<float,2> viewportFactors{};
        if(!render::TryViewportFactors({width,height},viewportFactors))
            return Fail("Shadow parameters require a valid viewport");
        const float px=projection.at(0,0),py=projection.at(1,1);
        if(!std::isfinite(px)||!std::isfinite(py)||px==0.f||py==0.f)
            return Fail("Shadow parameters require a valid projection");
        const float inversePx=1.f/px,inversePy=1.f/py;
        if(!std::isfinite(inversePx)||!std::isfinite(inversePy))
            return Fail("Shadow inverse projection is nonfinite");
        std::array<float,128> params{};
        const auto rasterPrecisionBits=device->RasterSubpixelPrecisionBitsV1();
        const float rasterHalfStep=rasterPrecisionBits>0&&rasterPrecisionBits<=24
            ?std::ldexp(.5f,-int(rasterPrecisionBits)):0.f;
        if(sunClipmap_){

            if(!sunClipmapPlanHit_){
                auto receiverSlots=sunClipmapSlots_;
                for(unsigned i=0;i<kClipmapPageCount;++i)if(!sunClipmapDemanded_[i])receiverSlots[i]=UINT32_MAX;
                if(!horizon::PackShadowClipmapTableV1(sunClipmapPlan_,receiverSlots,kClipmapColumns,sunClipmapAtlasRows_,
                    sunShadowActive_&&!nativeShadowReceiverBypassV1_?sunShadowMode_:0,nativeShadowReceiverBiasV1_,sunClipmapPendingTable_,sunClipmapSharedEmptySlot_))return Fail("Clipmap table invalid");
            }
            const auto& table=sunClipmapPlanHit_?sunClipmapCommittedTable_:sunClipmapPendingTable_;
            std::memcpy(params.data(),&table,sizeof(table));
            // Table ABI: 5 float4 header, 4 level records, 16 slot records,
            // then camera projection/viewport and inverse view columns.
            params[100]=inversePx;params[101]=inversePy;
            params[102]=projection.at(2,2);params[103]=projection.at(3,2);
            params[104]=viewportFactors[0];params[105]=viewportFactors[1];
            params[106]=rasterHalfStep; // Existing reserved clipmap viewport component.
            for(unsigned j=0;j<3;++j)for(unsigned i=0;i<4;++i)params[108+4*j+i]=inv.at(i,j);
        }else{
        params[0]=inversePx;params[1]=inversePy;
        params[2]=projection.at(2,2);params[3]=projection.at(3,2);
        params[4]=viewportFactors[0];params[5]=viewportFactors[1];params[6]=sunShadowActive_?float(sunShadowMode_):0;
        params[7]=float(kSunShadowSize);
        for(unsigned j=0;j<3;++j)for(unsigned i=0;i<4;++i)params[8+4*j+i]=viewToShadow.at(i,j);
        for(unsigned j=0;j<3;++j)for(unsigned i=0;i<4;++i)params[20+4*j+i]=sunShadowMatrix_.at(i,j);
        params[32]=rasterHalfStep; // Trailing float4, within original 256-byte classic allocation.
        }
        const auto bytes=sunClipmap_?sizeof(params):sizeof(float)*64;
        if(!sunShadowUniform_||std::memcmp(params.data(),sunShadowParams_.data(),bytes)!=0){
            rhi::BufferDesc b{};b.sizeBytes=bytes;b.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Uniform);
            b.residency=rhi::MemoryResidency::HostVisible;b.initialData=params.data();
            if(sunShadowUniformRingEnabled_){
                // Immutable until the last submission using this slot completes.
                // Unchanged constants keep the current slot and refresh its fence.
                const auto slot=sunShadowUniform_?(sunShadowUniformSlot_+1)%kSunShadowUniformSlots:0;
                auto& buffer=sunShadowUniformRing_[slot];
                if(sunShadowUniformFences_[slot]&&!device->WaitForValue(sunShadowUniformFences_[slot]))
                    return Fail("Shadow uniform ring wait: "+device->LastError());
                if(!buffer){
                    b.persistentMap=true;
                    buffer=device->CreateBuffer(b);
                    if(!buffer)return Fail(device->LastError());
                    ++sunShadowUniformAllocations_;
                }else{
                    if(!device->UpdateBuffer(buffer,0,params.data(),bytes))return Fail(device->LastError());
                    ++sunShadowUniformUpdates_;
                }
                sunShadowUniformSlot_=slot;sunShadowUniform_=buffer;
            }else{
                auto next=device->CreateBuffer(b);if(!next)return Fail(device->LastError());
                if(sunShadowUniform_)device->Destroy(sunShadowUniform_);
                sunShadowUniform_=next;++sunShadowUniformAllocations_;
            }
            sunShadowParams_=params;
        }
        if(!sunShadowPipeline_){
            const bool vk=device->Api()==rhi::Api::Vulkan;
            const char* vs=vk?horizon::shaders::kShadowPageVertexGlsl:horizon::shaders::kShadowPageVertexHlsl;
            const char* ps=vk?horizon::shaders::kShadowPagePixelGlsl:horizon::shaders::kShadowPagePixelHlsl;
            auto v=device->CreateShader(rhi::ShaderStage::Vertex,vs,std::strlen(vs),"VSMain","vs_5_0");
            rhi::ShaderHandle p{};
            if(!sunShadowDepthOnly_)p=device->CreateShader(rhi::ShaderStage::Pixel,ps,std::strlen(ps),"PSMain","ps_5_0");
            if(!v||(!sunShadowDepthOnly_&&!p))return Fail(device->LastError());
            rhi::PipelineDesc pd{};pd.vertexShader=v;pd.pixelShader=p;pd.renderTargetFormats[0]=rhi::TextureFormat::RGBA8_Unorm;
            if(sunShadowDepthOnly_){pd.renderTargetCount=0;pd.renderTargetFormats[0]=rhi::TextureFormat::Unknown;}
            pd.depthFormat=rhi::TextureFormat::Depth32_Float;
            sunShadowPipeline_=device->CreatePipeline(pd);
            device->Destroy(v);if(p)device->Destroy(p);
            if(!sunShadowPipeline_)return Fail(device->LastError());
        }
        if(!EnsureSunShadowAtlas(sunClipmapAtlasRows_))return false;
        return true;
    }
    bool PreparePointShadowFrame(const Scene& scene){
        pointShadowDirty_=false;
        if(pointShadowLightIndex_==UINT32_MAX)return true;
        if(std::uint64_t(pointShadowLightIndex_)+pointShadowLightCount_>scene.LocalLightsV1().size())return Fail("Point shadow light index missing");
        for(unsigned l=0;l<pointShadowLightCount_;++l){
            const auto& light=scene.LocalLightsV1()[pointShadowLightIndex_+l];
            if(light.spot||light.radius<=.02f)return Fail("Point shadow requires valid point lights");
        }
        if(giFloorMaterial_||!giSurfaceGroups_.empty()||!giWorldField_.empty()){
            const std::array<std::uint64_t,5> key{scene.IdentityV1(),scene.StructureRevision(),scene.MeshRevision(),scene.TransformRevision(),(giLiveSnapshot_.empty()&&!giRegionEnabled_)?scene.LocalLightsRevisionV1():0ull};
            if(giLiveGeometry_&&giWorldLive_){
                if(giFloorKeyValid_&&(key[0]!=giFloorKey_[0]||key[1]!=giFloorKey_[1]||key[2]!=giFloorKey_[2]))
                    return Fail("Dynamic world GI structure or mesh changes require a regional rebake");
            }else if(giLiveGeometry_){
                if(!giFloorKeyValid_){
                    if(!scene.VisitEntitiesV1([&](EntityHandle handle,const auto& mesh,const auto& world){
                        if(std::find(giSurfaceGroups_.begin(),giSurfaceGroups_.end(),mesh->material)!=giSurfaceGroups_.end())
                            giChartTransforms_.emplace_back(handle,world);
                        return true;
                    }))return Fail("Dynamic GI scene traversal changed");
                    if(giChartTransforms_.empty())return Fail("Dynamic GI requires fixed chart receivers");
                }else if(key!=giFloorKey_){
                    if(key[0]!=giFloorKey_[0]||key[1]!=giFloorKey_[1]||key[2]!=giFloorKey_[2])return Fail("Dynamic GI structure or mesh change unsupported");
                    for(const auto& [handle,world]:giChartTransforms_){
                        math::Mat4 current;
                        if(!scene.GetTransform(handle,current)||!std::equal(std::begin(current.values),std::end(current.values),std::begin(world.values)))return Fail("Dynamic GI chart receiver moved");
                    }
                }
            }else if(giFloorKeyValid_&&key!=giFloorKey_)return Fail("Static GI floor chart invalidated by scene change");
            giFloorKey_=key;giFloorKeyValid_=true;
        }
        pointShadowPendingKey_={scene.IdentityV1(),scene.StructureRevision(),scene.MeshRevision(),scene.TransformRevision(),scene.LodRevision(),renderGeometryRevision_,scene.LocalLightsRevisionV1()};
        if(pointShadowValid_&&pointShadowPendingKey_==pointShadowKey_)return true;
        // First live path waits only on a dirty cache, not camera changes.
        if(pointShadowFence_&&!device->WaitForValue(pointShadowFence_))return Fail(device->LastError());
        // Only compare committed depth inputs from the same scene and stable
        // structure/mesh/LOD revision. Other changes force all faces dirty.
        const bool compare=pointShadowSelectiveFaces_&&pointShadowValid_&&
            pointShadowPendingKey_[0]==pointShadowKey_[0]&&pointShadowPendingKey_[1]==pointShadowKey_[1]&&
            pointShadowPendingKey_[2]==pointShadowKey_[2]&&pointShadowPendingKey_[4]==pointShadowKey_[4]&&
            pointCasterSnapshots_.size()==geometryBatches.size();
        pointShadowValid_=false;
        pointCasterPending_.clear();if(pointShadowSelectiveFaces_)pointCasterPending_.resize(geometryBatches.size());
        horizon::PointShadowAtlasDescV1 atlasDesc;atlasDesc.columns=3*pointShadowLightCount_;atlasDesc.rows=2;
        if(!pointShadowDepth_){
            if(!horizon::InitPointShadowAtlasV1(atlasDesc,1,pointShadowAtlas_))return Fail("Point shadow atlas layout");
            rhi::TextureDesc td{};td.width=pointShadowAtlas_.layout.width;td.height=pointShadowAtlas_.layout.height;td.format=rhi::TextureFormat::Depth32_Float;
            td.usage=std::uint16_t(rhi::TextureUsage::DepthStencil)|std::uint16_t(rhi::TextureUsage::Sampled);
            rhi::TextureMemoryRequirements mem{};
            if(!device->GetTextureMemoryRequirements(td,mem)||!mem.sizeBytes||mem.sizeBytes>atlasDesc.maxPayloadBytes)return Fail("Point shadow native allocation budget");
            pointShadowDepth_=device->CreateTexture(td);if(!pointShadowDepth_)return Fail(device->LastError());
            std::cout<<"POINT_ATLAS lights="<<pointShadowLightCount_<<" slots="<<pointShadowAtlas_.layout.capacity<<" payload="<<pointShadowAtlas_.layout.payloadBytes<<" required="<<mem.sizeBytes<<"\n";
        }
        std::vector<horizon::ShadowCasterV1> casters;
        const auto revision=pointShadowAtlas_.lastSubmitFence+1;
        if(!revision)return Fail("Point shadow revision exhausted");
        for(std::size_t i=0;i<geometryBatches.size();++i){
            const auto& b=geometryBatches[i];
            if(b.materialAlphaMode==horizon::AlphaModeV1::Blend||b.shadowMaskCoverage==horizon::ShadowMaskCoverageV1::Empty||
               (b.sourceMesh&&b.sourceMesh->material&&b.sourceMesh->material->nativeThinGlassV1))continue;
            if(!b.sourceMesh||b.sourceMesh->vertices.empty()||b.blackMeshLodEnabled||b.atlasDriven)return Fail("Point shadow unsupported caster");
            if(b.shadowMaskCoverage==horizon::ShadowMaskCoverageV1::Unresolved&&!EnsureSunShadowMaskPipeline(b.materialSamplerMode&3u))return false;
            PointCasterSnapshot snapshot{};
            if(pointShadowSelectiveFaces_){
                snapshot.entity=b.entity;snapshot.source=b.sourceMesh;snapshot.world=b.world;
                snapshot.vertices=b.activeMesh.vertices;snapshot.indices=b.activeMesh.indices;
                snapshot.normals=b.activeMesh.normals;snapshot.uv=b.activeMesh.texcoords0;
                snapshot.material=b.materialParameters;snapshot.base=b.materialBaseColor;
                snapshot.indexCount=b.activeMesh.indexCount;snapshot.sampler=b.materialSamplerMode;
                snapshot.mask=b.shadowMaskCoverage;
                if(compare&&snapshot.SameDepthInput(pointCasterSnapshots_[i])&&pointCasterSnapshots_[i].caster.id==i+1){
                    snapshot.caster=pointCasterSnapshots_[i].caster;
                    casters.push_back(snapshot.caster);pointCasterPending_[i]=std::move(snapshot);continue;
                }
            }
            horizon::ShadowBoundsV1 bounds{};bool any=false;
            if(const auto* skin=FindGpuSkin(b.entity)){
                const auto& box=skin->pending.bounds;
                for(unsigned j=0;j<3;++j){
                    bounds.min[j]=static_cast<float>(box.lo[j]);bounds.max[j]=static_cast<float>(box.hi[j]);
                }
                any=true;
            }
            if(!any)for(const auto& v:b.sourceMesh->vertices){
                math::Vec3 p{};
                if(!math::TryTransformPoint({v.position[0],v.position[1],v.position[2]},b.world,p))
                    return Fail("Point shadow caster has invalid homogeneous world position");
                const float a[]={p.x,p.y,p.z};
                for(unsigned j=0;j<3;++j){if(!std::isfinite(a[j]))return Fail("Point shadow nonfinite caster");bounds.min[j]=any?(std::min)(bounds.min[j],a[j]):a[j];bounds.max[j]=any?(std::max)(bounds.max[j],a[j]):a[j];}
                any=true;
            }
            casters.push_back({std::uint64_t(i)+1,revision,bounds});
            if(pointShadowSelectiveFaces_){snapshot.caster=casters.back();pointCasterPending_[i]=std::move(snapshot);}
        }
        std::vector<horizon::PointShadowFaceRequestV1> requests;requests.reserve(6*pointShadowLightCount_);
        for(unsigned l=0;l<pointShadowLightCount_;++l){
            const auto index=pointShadowLightIndex_+l;const auto& light=scene.LocalLightsV1()[index];
            horizon::PointShadowDescV1 desc;desc.lightId=std::uint64_t(index)+1;desc.position=light.position;desc.radius=light.radius;
            auto& plan=pointShadowPlans_[l];
            if(!horizon::BuildPointShadowPlanV1(desc,casters,plan))return Fail("Point shadow caster plan");
            std::array<bool,6> reuse{};
            if(compare&&!horizon::MatchPointShadowFacesV1(pointShadowCommittedPlans_[l],plan,reuse))return Fail("Point shadow face match");
            for(unsigned f=0;f<6;++f){
                const auto k=l*6+f;
                pointFacePendingRevisions_[k]=reuse[f]?pointFaceRevisions_[k]:revision;
                requests.push_back({desc.lightId,pointFacePendingRevisions_[k],f});
            }
        }
        if(!horizon::PlanPointShadowAtlasSubmissionV1(pointShadowAtlas_,requests,pointShadowAtlas_.lastSubmitFence,revision,pointShadowPendingAtlas_,pointShadowAssignments_))return Fail("Point shadow slot plan");
        std::array<horizon::PointShadowReceiverTableV1,4> tables{};
        for(unsigned l=0;l<pointShadowLightCount_;++l){
            auto& table=tables[l];
            if(!horizon::PackPointShadowReceiverTableV1(pointShadowPlans_[l].desc,pointShadowPendingAtlas_,requests,pointShadowAssignments_,.0002f,table))return Fail("Point shadow receiver table");
            table.layout[3]=pointShadowLightIndex_+l;
            table.projection[3]=pointShadowEmitterRadius_>0.f?2.f+pointShadowEmitterRadius_:
                pointShadowReceiverPlane_?2.f:(pointShadowPcf_?1.f:0.f);
        }
        horizon::PointShadowLiveTableV1 packed{};
        if(!horizon::PackPointShadowLiveTableV1(std::span(tables).first(pointShadowLightCount_),packed))return Fail("Point shadow live table");
        std::vector<std::uint32_t> combined;
        if(giFloorMaterial_||!giSurfaceGroups_.empty()||!giWorldField_.empty()){
            const auto& cache=!giWorldField_.empty()?giWorldField_:giFloorMaterial_?giFloorCache_:giSurfaceTable_;
            combined.assign(packed.begin(),packed.end());combined.insert(combined.end(),cache.begin(),cache.end());
            if(giAtlasPaging_)combined.resize(144+giAtlasCapacityWords_);
        }
        rhi::BufferDesc ub{};ub.sizeBytes=combined.empty()?sizeof(packed):combined.size()*4;ub.usage=std::uint16_t(rhi::BufferUsage::StorageReadOnly)|((giLiveSnapshot_.empty()&&!giRegionEnabled_)?0:std::uint16_t(rhi::BufferUsage::CopyDestination));ub.residency=rhi::MemoryResidency::DeviceLocal;ub.initialData=combined.empty()?packed.data():combined.data();
        auto next=device->CreateBuffer(ub);if(!next)return Fail(device->LastError());
        if(pointShadowUniform_)device->Destroy(pointShadowUniform_);pointShadowUniform_=next;
        pointShadowDirty_=true;
        return true;
    }
    bool RecordPointShadowFrame(rhi::CommandListHandle cmd){
        if(pointShadowLightIndex_==UINT32_MAX)return true;
        if(!device->TransitionBuffer(cmd,pointShadowUniform_,rhi::BufferState::FragmentStorageRead))return Fail(device->LastError());
        if(!pointShadowDirty_)return device->TransitionTexture(cmd,pointShadowDepth_,rhi::TextureState::ShaderRead);
        const auto dirtyFaces=std::count_if(pointShadowAssignments_.begin(),pointShadowAssignments_.end(),[](const auto& a){return a.redraw;});
        if(dirtyFaces&&!device->TransitionTexture(cmd,pointShadowDepth_,rhi::TextureState::DepthAttachment))return Fail(device->LastError());
        std::uint64_t draws=0,triangles=0,omitted=0,rangeTests=0;
        std::array<unsigned,4> perLight{};
        for(unsigned k=0;k<6*pointShadowLightCount_;++k){
            if(!pointShadowAssignments_[k].redraw)continue;
            const unsigned l=k/6,f=k%6;const auto& plan=pointShadowPlans_[l];++perLight[l];
            horizon::PointShadowTileV1 tile{};std::array<double,16> matrix{};
            if(!horizon::PointShadowAtlasTileV1(pointShadowPendingAtlas_.layout,pointShadowAssignments_[k].handle.slot,tile)||
                !horizon::PointShadowFaceMatrixV1(plan.desc,f,matrix))return Fail("Point shadow face");
            math::Mat4 face{};for(unsigned j=0;j<16;++j)face.values[j]=float(matrix[j]);
            if(!device->BeginDepthRegionPassV1(cmd,pointShadowDepth_,tile.x,tile.y,tile.extent,tile.extent))return Fail(device->LastError());
            for(auto casterIndex:horizon::PointShadowFaceCastersV1(plan,f)){
                const auto i=plan.casters[casterIndex].id-1;const auto& b=geometryBatches[i];
                const bool cutout=b.shadowMaskCoverage==horizon::ShadowMaskCoverageV1::Unresolved;
                device->SetPipeline(cmd,cutout?sunShadowMaskPipelines_[b.materialSamplerMode&3u]:sunShadowPipeline_);
                if(cutout&&(!device->BindNormalBuffer(cmd,b.activeMesh.normals,sizeof(MeshNormal))||!device->BindTexcoordBufferV1(cmd,b.activeMesh.texcoords0,sizeof(MeshTexcoord))||
                    !device->BindGraphicsTexture2DV1(cmd,3,b.materialBaseColor)||!device->BindGraphicsUniformBufferV1(cmd,5,b.materialParameters)))return Fail(device->LastError());
                const auto m=math::Multiply(b.world,face);device->SetPushConstants(cmd,m.values.data(),64);
                device->BindVertexBuffer(cmd,b.activeMesh.vertices,sizeof(MeshVertex));device->BindIndexBuffer(cmd,b.activeMesh.indices);
                std::uint32_t first=0,count=b.activeMesh.indexCount;
                // PackNativeClusterRasterV1 proves exact corner attributes
                // and writes indices at the original source triangle offsets.
                // Do not apply these intervals to streamed/simplified LOD.
                if(pointShadowRanges_&&b.shadowSourceRanges&&
                    (!b.mesh.nativeRasterClusters||pointShadowClusterRanges_)&&
                    !b.blackMeshLodEnabled&&!b.atlasDriven&&b.activeMesh.indices==b.mesh.indices&&
                    b.activeMesh.vertices==b.mesh.vertices&&b.sourceMesh==b.activeCpuMesh&&
                    b.sourceMesh->indices.size()==b.activeMesh.indexCount){
                    if(!mesh::FindPointShadowSourceEnvelopeV1(*b.shadowSourceRanges,m,first,count,rangeTests)||
                        std::uint64_t(first)+count>b.activeMesh.indexCount)return Fail("Point shadow range envelope");
                    omitted+=(b.activeMesh.indexCount-count)/3;
                }
                if(count){
                    if(count==b.activeMesh.indexCount)device->DrawIndexed(cmd,count);
                    else if(!device->DrawIndexedRangeV1(cmd,b.activeMesh.indices,first,count))return Fail(device->LastError());
                    ++draws;triangles+=count/3;
                }
            }
            device->EndRenderPass(cmd);
        }
        if(pointShadowLightCount_>1){std::cout<<"POINT_LIGHT_FACES";for(unsigned l=0;l<pointShadowLightCount_;++l)std::cout<<" "<<perLight[l];std::cout<<"\n";}
        std::cout<<"POINT_SHADOW draws="<<draws<<" triangles="<<triangles<<" faces="<<dirtyFaces<<" omitted="<<omitted<<" range_tests="<<rangeTests<<"\n";
        return device->TransitionTexture(cmd,pointShadowDepth_,rhi::TextureState::ShaderRead);
    }
    bool RecordSunShadowFrame(rhi::CommandListHandle cmd){
        if(!sunShadowMode_)return true;
        // All uses and writes are ordered on the same graphics queue.
        // A retained map stays in ShaderRead, without a CPU fence wait.
        if(sunShadowCacheHit_||sunClipmapPlanHit_)return device->TransitionTexture(cmd,sunShadowDepth_,rhi::TextureState::ShaderRead);
        const float clear[4]={0,0,0,1};
        if(sunClipmap_){
            // Retained slots remain untouched. New slots are initialized
            // before receiver sampling on this same graphics queue.
            for(unsigned i=0;i<sunClipmapPlan_.pages.size();++i){
                if(!sunClipmapDemanded_[i]||sunClipmapReusable_[i])continue;
                const unsigned slot=sunClipmapSlots_[i];
                if(slot==UINT32_MAX||(slot==sunClipmapSharedEmptySlot_&&i!=sunClipmapEmptyRepresentative_))continue;
                const unsigned x=slot%kClipmapColumns*ClipmapTile(),y=slot/kClipmapColumns*ClipmapTile();
                if(!device->TransitionTexture(cmd,sunShadowDepth_,rhi::TextureState::DepthAttachment))
                    return Fail(device->LastError());
                if(sunShadowDepthOnly_){
                    if(!device->BeginDepthRegionPassV1(cmd,sunShadowDepth_,x,y,ClipmapTile(),ClipmapTile()))
                        return Fail(device->LastError());
                }else if(!device->TransitionTexture(cmd,sunShadowScratch_,rhi::TextureState::ColorAttachment)||
                    !device->BeginTextureRegionPassV1(cmd,sunShadowScratch_,sunShadowDepth_,x,y,ClipmapTile(),ClipmapTile(),clear))
                    return Fail(device->LastError());
                auto activePipeline=sunShadowPipeline_;
                device->SetPipeline(cmd,activePipeline);
                // Each page and each root/pipeline change starts fresh. Many
                // separately editable source mesh parts still have identical
                // world matrices; keep their draws independent, but do not
                // record the same constants and stream bindings repeatedly.
                const bool reuse=editorFrameCompletion_&&editorShadowBindingReuse_;
                bool worldBound=false;math::Mat4 lastWorld{},lastShadowMatrix{};
                rhi::BufferHandle lastVertex{},lastIndex{};
                if(sunShadowActive_)for(auto j:horizon::ShadowPageCastersV1(sunClipmapPlan_,i)){
                    // CSR entries index the compact caster plan, not geometryBatches:
                    // native thin glass was excluded before planning. Resolve the
                    // stable full entity identity through the live generation map.
                    const auto mapped=render::ResolveShadowCasterBatchV1(sunClipmapPlan_,j,entityToBatch_,geometryBatches.size(),
                        [&](std::uint32_t batch)noexcept{return geometryBatches[batch].entity;});
                    if(!mapped)return Fail("Sun shadow caster identity mismatch");
                    const auto& b=geometryBatches[*mapped];
                    if(nativeHorizonProfile_&&b.shadowMaskCoverage==horizon::ShadowMaskCoverageV1::Empty)continue;
                    const bool cutout=nativeHorizonProfile_&&b.shadowMaskCoverage==horizon::ShadowMaskCoverageV1::Unresolved;
                    const auto next=cutout?sunShadowMaskPipelines_[b.materialSamplerMode&3u]:sunShadowPipeline_;
                    if(next!=activePipeline){
                        device->SetPipeline(cmd,next);activePipeline=next;
                        worldBound=false;lastVertex={};lastIndex={};
                    }
                    if(cutout&&(!device->BindNormalBuffer(cmd,b.activeMesh.normals,sizeof(MeshNormal))||
                        !device->BindTexcoordBufferV1(cmd,b.activeMesh.texcoords0,sizeof(MeshTexcoord))||
                        !device->BindGraphicsTexture2DV1(cmd,3,b.materialBaseColor)||
                        !device->BindGraphicsUniformBufferV1(cmd,5,b.materialParameters)))
                        return Fail("Sun cutout shadow bindings: "+device->LastError());
                    math::Mat4 m{};
                    // The range traversal also consumes this same matrix.
                    const bool sameWorld=reuse&&worldBound&&
                        std::memcmp(lastWorld.values.data(),b.world.values.data(),sizeof(float)*16)==0;
                    if(sameWorld){
                        m=lastShadowMatrix;
                        ++editorShadowMatrixReuses_;
                    }else{
                        m=math::Multiply(b.world,sunClipmapMatrices_[i]);
                        device->SetPushConstants(cmd,m.values.data(),64);
                        lastWorld=b.world;lastShadowMatrix=m;worldBound=true;++editorShadowMatrixWrites_;
                    }
                    if(!reuse||lastVertex!=b.activeMesh.vertices){
                        device->BindVertexBuffer(cmd,b.activeMesh.vertices,sizeof(MeshVertex));lastVertex=b.activeMesh.vertices;
                    }else ++editorShadowBufferReuses_;
                    if(!reuse||lastIndex!=b.activeMesh.indices){
                        device->BindIndexBuffer(cmd,b.activeMesh.indices);lastIndex=b.activeMesh.indices;
                    }else ++editorShadowBufferReuses_;
                    if(b.shadowSourceRanges&&sunShadowDepthOnly_&&nativeOrdinaryShadowEnvelopeV1_&&(!b.blackMeshLodEnabled||(nativeBlackMeshShadowSourceRanges_&&b.mesh.nativeRasterClusters))){
                        std::uint32_t first=b.activeMesh.indexCount,last=0;
                        mesh::ShadowSourceTraversalV1 stats{};
                        const auto visit=[&](const mesh::ShadowSourceRangeV1& range,unsigned leaves,bool outside){
                            shadowRangeTests_+=leaves;
                            if(outside)shadowRangesRejected_+=leaves;
                            else{first=(std::min)(first,range.firstIndex);last=(std::max)(last,range.firstIndex+range.indexCount);}
                            return true;
                        };
                        if(nativeOrdinaryShadowEndpointV1_){
                            std::uint32_t retained=0;
                            const bool ok=nativeOrdinaryShadowPreparedV1_?
                                mesh::FindShadowSourcePreparedEnvelopeV1(*b.shadowSourceRanges,m,first,retained,stats):
                                mesh::FindShadowSourceEnvelopeV1(*b.shadowSourceRanges,m,first,retained,stats);
                            if(!ok)return Fail("Shadow endpoint traversal failed");
                            last=first+retained;
                        }else if(!mesh::VisitShadowSourceAdaptiveV1(*b.shadowSourceRanges,m,stats,visit))return Fail("Shadow envelope traversal failed");
                        shadowAdaptiveFlatLeaves_+=stats.adaptiveFlatLeaves;
                        shadowBoundsTests_+=stats.boundsTests;shadowBulkRejected_+=stats.bulkRejected;shadowBulkAccepted_+=stats.bulkAccepted;
                        const auto count=last>first?last-first:0u;
                        if(count){
                            if(!device->DrawIndexedRangeV1(cmd,b.activeMesh.indices,first,count))return Fail(device->LastError());
                            ++sunShadowDraws_;sunShadowSubmittedTriangles_+=count/3;shadowRangeTriangles_+=count/3;
                        }
                        shadowRangeOmitted_+=(b.activeMesh.indexCount-count)/3;
                    }else if(b.shadowSourceRanges&&sunShadowDepthOnly_){
                        mesh::ShadowSourceDrawBatchV1 batcher(b.activeMesh.indexCount,nativeBlackMeshShadowSourceBatchGaps_);
                        const auto emit=[&](std::uint32_t first,std::uint32_t count){
                            if(!device->DrawIndexedRangeV1(cmd,b.activeMesh.indices,first,count))return false;
                            ++sunShadowDraws_;sunShadowSubmittedTriangles_+=count/3;shadowRangeTriangles_+=count/3;return true;
                        };
                        const auto visit=[&](const mesh::ShadowSourceRangeV1& range,unsigned leaves,bool outside){
                            shadowRangeTests_+=leaves;
                            if(outside){
                                shadowRangesRejected_+=leaves;shadowRangeOmitted_+=range.indexCount/3;
                            }else if(!batcher.Add(range.firstIndex,range.indexCount,emit))return false;
                            return true;
                        };
                        if((nativeOrdinaryShadowRangesV1_||nativeBlackMeshShadowSourceHierarchy_)&&!b.shadowSourceRanges->nodes.empty()){
                            mesh::ShadowSourceTraversalV1 stats{};
                            const bool ok=nativeBlackMeshShadowSourceAdaptive_?
                                mesh::VisitShadowSourceAdaptiveV1(*b.shadowSourceRanges,m,stats,visit):
                                mesh::VisitShadowSourceHierarchyV1(b.shadowSourceRanges->nodes,m,stats,visit);
                            if(!ok)return Fail(device->LastError());
                            shadowAdaptiveFlatLeaves_+=stats.adaptiveFlatLeaves;
                            shadowBoundsTests_+=stats.boundsTests;shadowBulkRejected_+=stats.bulkRejected;shadowBulkAccepted_+=stats.bulkAccepted;
                        }else for(const auto& range:b.shadowSourceRanges->ranges){
                            ++shadowBoundsTests_;
                            if(!visit(range,1,mesh::ShadowSourceRangeOutsideV1(range,m)))return Fail(device->LastError());
                        }
                        if(!batcher.Flush(emit))return Fail(device->LastError());
                        shadowBridgedTriangles_+=batcher.bridgedIndices/3;shadowBridgedGaps_+=batcher.bridgedGaps;
                        shadowRangeOmitted_-=batcher.bridgedIndices/3;
                    }else{device->DrawIndexed(cmd,b.activeMesh.indexCount);++sunShadowDraws_;sunShadowSubmittedTriangles_+=b.activeMesh.indexCount/3;}
                }
                device->EndRenderPass(cmd);++sunClipmapPagesDrawn_;
            }
            if(!device->TransitionTexture(cmd,sunShadowDepth_,rhi::TextureState::ShaderRead))return Fail(device->LastError());
            sunShadowRecorded_=sunClipmapPagesDrawn_!=0;return true;
        }
        if(!device->TransitionTexture(cmd,sunShadowScratch_,rhi::TextureState::ColorAttachment)||
           !device->TransitionTexture(cmd,sunShadowDepth_,rhi::TextureState::DepthAttachment)||
           !device->BeginTextureRenderPass(cmd,sunShadowScratch_,sunShadowDepth_,clear))return Fail(device->LastError());
        device->SetViewport(cmd,kSunShadowSize,kSunShadowSize);
        device->SetPipeline(cmd,sunShadowPipeline_);
        if(sunShadowActive_)for(const auto& b:geometryBatches){
            if(nativeHorizonProfile_&&b.shadowMaskCoverage==horizon::ShadowMaskCoverageV1::Empty)continue;
            const auto m=math::Multiply(b.world,sunShadowMatrix_);
            device->SetPushConstants(cmd,m.values.data(),64);
            device->BindVertexBuffer(cmd,b.activeMesh.vertices,sizeof(MeshVertex));
            device->BindIndexBuffer(cmd,b.activeMesh.indices);
            device->DrawIndexed(cmd,b.activeMesh.indexCount);++sunShadowDraws_;sunShadowSubmittedTriangles_+=b.activeMesh.indexCount/3;
        }
        device->EndRenderPass(cmd);
        if(!device->TransitionTexture(cmd,sunShadowDepth_,rhi::TextureState::ShaderRead))return Fail(device->LastError());
        sunShadowRecorded_=true;
        return true;
    }

    bool PrepareLocalLightFrame(const Scene& scene){
        const auto count=static_cast<unsigned>(scene.LocalLightsV1().size());
        if(!localLightMode_){
            localLightRevision_=scene.LocalLightsRevisionV1();
            if(count)return Fail("Scene local lights require BLACK_ENGINE_LOCAL_LIGHTS=1 or 2");
            return true;
        }
        if(count){
            for(const auto& batch:geometryBatches){
                horizon::GpuTangentFrameV1 frame{};
                horizon::GpuNormalMatrixV1 normal{};
                const bool tangent=batch.normalMappedMaterialReady;
                if(!batch.texturedMaterialReady||!batch.activeMesh.normals||!batch.activeMesh.texcoords0||
                    batch.blackMeshLodEnabled||batch.atlasDriven||
                    (tangent?(!batch.activeMesh.tangents||!horizon::PackTangentFrameV1(batch.world,frame)):
                        !horizon::PackNormalMatrixV1(batch.world,normal)))
                    return Fail("Local light preview requires ordinary textured PBR meshes with valid normals");
            }
        }
        if(localLightsBuffer_&&localLightGridBuffer_&&localLightPreparedMode_==localLightMode_&&localLightSceneId_==scene.IdentityV1()&&
            localLightRevision_==scene.LocalLightsRevisionV1()&&localLightView_.values==view.values&&
            localLightProjection_.values==projection.values&&localLightWidth_==width&&localLightHeight_==height)return true;
        horizon::LightClusterDescV1 desc;
        if(count){
            // Only the engine's symmetric, finite RH perspective convention.
            for(float f:projection.values)if(!std::isfinite(f))return Fail("Local light projection nonfinite");
            for(int i=0;i<4;++i)for(int j=0;j<4;++j)
                if(i!=j&&!(i==2&&j==3)&&!(i==3&&j==2)&&projection.at(i,j)!=0)
                    return Fail("Local lights require symmetric perspective");
            const float a=projection.at(2,2),b=projection.at(3,2);
            if(projection.at(2,3)!=-1||projection.at(3,3)!=0||a>=-1||b>=0||
                projection.at(0,0)<=0||projection.at(1,1)<=0||!width||!height)
                return Fail("Local lights require finite RH perspective");
            desc.nearZ=b/a;desc.farZ=b/(a+1);
            desc.tanHalfX=1/projection.at(0,0);desc.tanHalfY=1/projection.at(1,1);
        }
        auto& packed=localLightPackedWork_;auto& grid=localLightGridWork_;
        packed.clear();grid.clear();
        if(count){
            if(localLightGpuTransform_){
                // Validate rigid affine view even when no records are packed
                // on the CPU. Bound coordinates to avoid float overflow.
                for(float f:view.values)if(!std::isfinite(f)||std::abs(f)>1.e12f)return Fail("GPU local light view outside supported range");
                if(view.at(0,3)!=0||view.at(1,3)!=0||view.at(2,3)!=0||view.at(3,3)!=1)return Fail("GPU local light view must be affine");
                for(int i=0;i<3;++i)for(int j=i;j<3;++j){
                    double dot=0;for(int k=0;k<3;++k)dot+=double(view.at(k,i))*view.at(k,j);
                    if(std::abs(dot-(i==j?1.:0.))>1.e-5)return Fail("GPU local light view must be rigid");
                }
                if(localLightSceneId_==scene.IdentityV1()&&localLightRevision_==scene.LocalLightsRevisionV1())
                    packed=localLightPackedCache_;
                else{
                    for(const auto& l:scene.LocalLightsV1())for(float f:l.position)
                        if(std::abs(f)>1.e12f)return Fail("GPU local light position outside supported range");
                    if(!scene.PackLocalLightsViewV1(math::Identity(),packed,localLightPackScratch_))return Fail("World light packing failed");
                }
                if(!scene.PatchLocalLightViewSpotAxesV1(view,packed))return Fail("Spot axis packing failed");
            }else if(!scene.PackLocalLightsViewV1(view,packed,localLightPackScratch_))return Fail("Local light view packing failed");
        }
        if(!count)packed.resize(16);
        std::uint32_t totalWords=0;
        if(!horizon::BuildLightAxisLayoutV1(desc,(std::max)(1u,count),1,grid,totalWords,localLightGridScratch_))
            return Fail("Local light grid layout invalid");
        const auto headerWords=static_cast<unsigned>(grid.size());
        const auto maskWords=totalWords-headerWords;
        const auto camera=totalWords;
        // Adaptive mode is a performance choice only: both paths use
        // identical local light equations and the authored light array.
        // The cheap broad-overlap estimate uses the eight frustum corners.
        // Count only spheres containing the entire view volume; this is
        // deliberately conservative about choosing brute force.
        unsigned broad=0;
        if(localLightMode_==3&&count>1){
            for(unsigned i=0;i<count;++i){
                const auto* p=packed.data()+i*16;
                double x=std::bit_cast<float>(p[0]),y=std::bit_cast<float>(p[1]),z=std::bit_cast<float>(p[2]);
                const double r=std::bit_cast<float>(p[3]);
                if(localLightGpuTransform_){
                    math::Vec3 pos{};
                    if(!math::TryTransformPoint({float(x),float(y),float(-z)},view,pos))
                        return Fail("Local light has invalid homogeneous view position");
                    x=pos.x;y=pos.y;z=-pos.z;
                }
                if(std::bit_cast<float>(p[7])<=0||(std::bit_cast<float>(p[4])==0&&std::bit_cast<float>(p[5])==0&&std::bit_cast<float>(p[6])==0))continue;
                const double ax=std::abs(x),ay=std::abs(y);
                const auto farthest=[&](double depth){
                    const double dx=ax+depth*desc.tanHalfX,dy=ay+depth*desc.tanHalfY,dz=depth-z;
                    return dx*dx+dy*dy+dz*dz;
                };
                if((std::max)(farthest(desc.nearZ),farthest(desc.farZ))<=r*r)++broad;
            }
        }
        const bool clustered=count&&(localLightMode_==2||
            (localLightMode_==3&&count>1&&std::uint64_t(broad)*4<std::uint64_t(count)*3));
        grid[0]=camera;grid[1]=count;grid[6]=clustered?1:0;
        grid.resize(totalWords);
        auto put=[&](float f){grid.push_back(std::bit_cast<std::uint32_t>(f));};
        std::array<float,2> viewportFactors{};
        if(!render::TryViewportFactors({width,height},viewportFactors))
            return Fail("Local light parameters require a valid viewport");
        put(viewportFactors[0]);put(viewportFactors[1]);
        put(desc.tanHalfX);put(desc.tanHalfY);
        for(int j=0;j<3;++j)for(int i=0;i<3;++i)put(view.at(i,j)*(j==2?-1.f:1.f));
        put(projection.at(2,2));put(projection.at(3,2));
        if(localLightGpuTransform_){
            for(int j=0;j<3;++j)put(view.at(3,j)*(j==2?-1.f:1.f));
            if(count&&!localLightTransformPipeline_){
                const bool vk=device->Api()==rhi::Api::Vulkan;
                const char* src=vk?horizon::shaders::kLocalLightTransformGlsl:horizon::shaders::kLocalLightTransformHlsl;
                auto shader=device->CreateShader(rhi::ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
                if(!shader)return Fail(device->LastError());
                const rhi::ComputeStorageBindingDesc bindings[]={{0,rhi::StorageBufferAccess::ReadOnly},{1,rhi::StorageBufferAccess::ReadOnly},{2,rhi::StorageBufferAccess::ReadWrite}};
                localLightTransformPipeline_=device->CreateComputePipeline({shader,bindings,3});
                device->Destroy(shader);
                if(!localLightTransformPipeline_)return Fail(device->LastError());
            }
        }
        if(clustered&&!localLightAssignPipeline_){
            const bool vk=device->Api()==rhi::Api::Vulkan;
            const char* src=vk?horizon::shaders::kClusterAxisAssignGlsl:horizon::shaders::kClusterAxisAssignHlsl;
            const auto shader=device->CreateShader(rhi::ShaderStage::Compute,src,std::strlen(src),"main",vk?"comp":"cs_5_0");
            if(!shader)return Fail(device->LastError());
            const rhi::ComputeStorageBindingDesc bindings[]={{0,rhi::StorageBufferAccess::ReadOnly},{1,rhi::StorageBufferAccess::ReadWrite}};
            localLightAssignPipeline_=device->CreateComputePipeline({shader,bindings,2});
            device->Destroy(shader);
            if(!localLightAssignPipeline_)return Fail(device->LastError());
        }
        const auto make=[&](const auto& data,rhi::BufferUsage usage){
            rhi::BufferDesc b{};b.sizeBytes=data.size()*4;b.usage=static_cast<std::uint16_t>(usage)|
                static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
            b.residency=rhi::MemoryResidency::DeviceLocal;b.initialData=data.data();return device->CreateBuffer(b);
        };
        const bool reuse=localLightOrdered_&&localLightsBuffer_&&localLightGridBuffer_&&
            packed.size()*4==localLightBytes_&&grid.size()*4==localLightGridBytes_;
        bool changed=true;
        if(reuse){
            auto& updates=localLightUpdatesWork_;updates.clear();
            const auto lightUpload=localLightGpuTransform_?localLightWorldBuffer_:localLightsBuffer_;
            const auto add=[&](rhi::BufferHandle buffer,const auto& data,std::size_t first,std::size_t last){
                if(first<last)updates.push_back({buffer,first*4,data.data()+first,(last-first)*4});
            };
            // Coalesce adjacent changed light records. For fragmented edits,
            // one complete light upload is cheaper than hundreds of copies.
            std::size_t begin=packed.size();
            for(std::size_t i=0;i<packed.size();i+=16){
                if(localLightGpuTransform_&&
                    std::equal(packed.begin()+i,packed.begin()+i+8,localLightPackedCache_.begin()+i)&&
                    std::equal(packed.begin()+i+11,packed.begin()+i+16,localLightPackedCache_.begin()+i+11)){
                    if(begin!=packed.size()){add(lightUpload,packed,begin,i);begin=packed.size();}
                    if(!std::equal(packed.begin()+i+8,packed.begin()+i+11,localLightPackedCache_.begin()+i+8))
                        add(lightUpload,packed,i+8,i+11);
                    continue;
                }
                const bool differs=!std::equal(packed.begin()+i,packed.begin()+i+16,localLightPackedCache_.begin()+i);
                if(differs&&begin==packed.size())begin=i;
                if(!differs&&begin!=packed.size()){add(lightUpload,packed,begin,i);begin=packed.size();}
            }
            if(begin!=packed.size())add(lightUpload,packed,begin,packed.size());
            if(updates.size()>(localLightGpuTransform_?256u:64u)){updates.clear();add(lightUpload,packed,0,packed.size());}
            if(!std::equal(grid.begin(),grid.begin()+headerWords,localLightGridCache_.begin()))
                add(localLightGridBuffer_,grid,0,headerWords);
            if(!std::equal(grid.begin()+camera,grid.end(),localLightGridCache_.begin()+camera))
                add(localLightGridBuffer_,grid,camera,grid.size());
            changed=!updates.empty();
            if(changed&&!device->QueueOrderedBufferUpdatesV1(updates.data(),updates.size()))
                return Fail(device->LastError());
            for(const auto& u:updates){localLightUploadBytes_+=u.bytes;++localLightUploadRanges_;}
        }else{
            const auto world=localLightGpuTransform_?make(packed,rhi::BufferUsage::StorageReadOnly):rhi::BufferHandle{};
            rhi::BufferHandle lights{};
            if(localLightGpuTransform_){
                rhi::BufferDesc b{};b.sizeBytes=packed.size()*4;b.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Storage);
                b.residency=rhi::MemoryResidency::DeviceLocal;lights=device->CreateBuffer(b);
            }else lights=make(packed,rhi::BufferUsage::StorageReadOnly);
            const auto masks=make(grid,rhi::BufferUsage::Storage);
            if(!lights||!masks||(localLightGpuTransform_&&!world)){
                if(lights)device->Destroy(lights);if(masks)device->Destroy(masks);if(world)device->Destroy(world);return Fail(device->LastError());}
            if(localLightWorldBuffer_)device->Destroy(localLightWorldBuffer_);
            localLightWorldBuffer_=world;
            if(localLightsBuffer_)device->Destroy(localLightsBuffer_);
            if(localLightGridBuffer_)device->Destroy(localLightGridBuffer_);
            localLightsBuffer_=lights;localLightGridBuffer_=masks;
            localLightAllocations_=localLightGpuTransform_?3:2;localLightUploadRanges_=2;
            localLightUploadBytes_=(packed.size()+grid.size())*4;
        }
        if(localLightOrdered_){localLightPackedCache_.swap(packed);localLightGridCache_.swap(grid);}
        localLightPreparedMode_=localLightMode_;
        localLightSceneId_=scene.IdentityV1();localLightRevision_=scene.LocalLightsRevisionV1();
        localLightView_=view;localLightProjection_=projection;localLightWidth_=width;localLightHeight_=height;
        localLightCount_=count;localLightMaskWords_=maskWords;
        localLightClustered_=clustered;localLightBroadCount_=broad;
        localLightBytes_=(localLightOrdered_?localLightPackedCache_.size():packed.size())*4;
        localLightGridBytes_=(localLightOrdered_?localLightGridCache_.size():grid.size())*4;
        localLightPending_=localLightPending_||changed;return true;
    }
    bool RecordLocalLightFrame(rhi::CommandListHandle cmd){
        if(!localLightMode_||(!localLightPending_&&!localLightOrdered_))return true;
        if(localLightPending_&&localLightGpuTransform_&&localLightCount_){
            if(!device->TransitionBuffer(cmd,localLightWorldBuffer_,rhi::BufferState::StorageRead)||
                !device->TransitionBuffer(cmd,localLightGridBuffer_,rhi::BufferState::StorageRead)||
                !device->TransitionBuffer(cmd,localLightsBuffer_,rhi::BufferState::StorageReadWrite)||
                !device->BindComputePipeline(cmd,localLightTransformPipeline_)||
                !device->BindStorageBuffer(cmd,0,localLightWorldBuffer_,0,localLightBytes_)||
                !device->BindStorageBuffer(cmd,1,localLightGridBuffer_,0,localLightGridBytes_)||
                !device->BindStorageBuffer(cmd,2,localLightsBuffer_,0,localLightBytes_)||
                !device->Dispatch(cmd,(localLightCount_+63)/64,1,1)||
                !device->TransitionBuffer(cmd,localLightWorldBuffer_,rhi::BufferState::Undefined))
                return Fail(device->LastError());
            ++localLightTransforms_;
        }
        if(localLightPending_&&localLightClustered_){
            if(!device->TransitionBuffer(cmd,localLightsBuffer_,rhi::BufferState::StorageRead)||
                !device->TransitionBuffer(cmd,localLightGridBuffer_,rhi::BufferState::StorageReadWrite)||
                !device->BindComputePipeline(cmd,localLightAssignPipeline_)||
                !device->BindStorageBuffer(cmd,0,localLightsBuffer_,0,localLightBytes_)||
                !device->BindStorageBuffer(cmd,1,localLightGridBuffer_,0,localLightGridBytes_)||
                !device->Dispatch(cmd,(localLightMaskWords_+63)/64,1,1))
                return Fail(device->LastError());
            ++localLightBuilds_;
        }
        if(!device->TransitionBuffer(cmd,localLightsBuffer_,rhi::BufferState::FragmentStorageRead)||
            !device->TransitionBuffer(cmd,localLightGridBuffer_,rhi::BufferState::FragmentStorageRead))return Fail(device->LastError());
        return true;
    }

    bool PrepareSceneLightingBuffer() {
        activeAerialPreview_={};
        activeSceneLightingBuffer_={};
        activeSurfaceSceneLightingBuffer_={};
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
        activeSurfaceSceneLightingBuffer_=buffer;
        activeDirectionalLight_=activeSceneLighting_.sun.directional;
        if (!activeSceneLighting_.sun.enabled)
            activeDirectionalLight_.illuminanceLux=0.0f;
        if (activeSceneAtmosphere_.enabled) {
            horizon::SceneLightingV1 surfaceLighting{};
            if (!horizon::AttenuateSceneSunAtCameraAltitudeV1(
                    activeSceneLighting_,activeSceneAtmosphere_,
                    atmosphereGpu_.activeCameraAltitudeMeters,surfaceLighting))
                return Fail("Black-Horizon H3.5A surface Sun transmittance evaluation failed");
            horizon::GpuDirectionalLightingV1 surfacePacked{};
            if (!horizon::PackSceneLightingV1(surfaceLighting,surfacePacked))
                return Fail("Black-Horizon H3.5A surface Sun pack failed");
            auto& surfaceBuffer=surfaceLightingRingBuffers_[slot];
            if (!surfaceBuffer) {
                std::array<std::uint8_t,256> initial{};
                std::memcpy(initial.data(),&surfacePacked,sizeof(surfacePacked));
                rhi::BufferDesc desc{};
                desc.sizeBytes=initial.size();
                desc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Uniform);
                desc.residency=rhi::MemoryResidency::HostVisible;
                desc.initialData=initial.data();
                desc.persistentMap=true;
                desc.debugName=L"Black-Horizon Atmosphere-Attenuated Surface Sun";
                surfaceBuffer=device->CreateBuffer(desc);
                if (!surfaceBuffer)
                    return Fail("Black-Horizon H3.5A surface-light UBO allocation: " +
                                device->LastError());
            } else if (std::memcmp(
                           &surfaceLightingRingValues_[slot],&surfacePacked,
                           sizeof(surfacePacked))!=0) {
                if (!device->UpdateBuffer(
                        surfaceBuffer,0,&surfacePacked,sizeof(surfacePacked)))
                    return Fail("Black-Horizon H3.5A surface-light UBO update: " +
                                device->LastError());
                bufferUpdateBytes_+=sizeof(surfacePacked);
            }
            surfaceLightingRingValues_[slot]=surfacePacked;
            activeSurfaceSceneLightingBuffer_=surfaceBuffer;
            activeDirectionalLight_=surfaceLighting.sun.directional;
            if (!surfaceLighting.sun.enabled)
                activeDirectionalLight_.illuminanceLux=0.0f;
            if (aerialPreviewMetersPerWorldUnit_>0.0f &&
                !horizon::EvaluateLocalAerialPreviewV1(
                    activeSceneAtmosphere_.settings,activeSceneLighting_.sun,
                    atmosphereGpu_.activeCameraAltitudeMeters,
                    activeAerialPreview_))
                return Fail("Black-Horizon local aerial-preview physics evaluation failed");
        }
        return true;
    }


    bool PrepareAtmosphereDiffuse(const Scene& scene){
        if(!nativeAtmosphereDiffuseV1_)return true;
        if(atmosphereDiffuseReady_&&atmosphereDiffuseScene_==scene.IdentityV1()&&
           atmosphereDiffuseLight_==scene.LightingRevision()&&atmosphereDiffuseAtmosphere_==scene.AtmosphereRevision())return true;
        const auto envStart=std::chrono::steady_clock::now();
        if(nativeAtmosphereReflectionV1_){
            horizon::PreparedHdrCube cube;std::string error;
            auto sun=activeSceneLighting_.sun;if(!activeSceneAtmosphere_.enabled)sun.enabled=false;
            if(!horizon::PrepareAtmosphereReflectionCubeV1(activeSceneAtmosphere_.settings,sun,40.f,cube,error,nativeAtmosphereCachedLutV1_))
                return Fail("Atmosphere reflection: "+error);
            rhi::TextureDesc desc{};desc.width=desc.height=cube.faceSize;
            desc.dimension=rhi::TextureDimensionV1::Cube;desc.mipLevels=static_cast<std::uint8_t>(cube.mipLevels);
            desc.format=rhi::TextureFormat::RGBA16_Float;
            desc.usage=static_cast<std::uint16_t>(rhi::TextureUsage::Sampled)|static_cast<std::uint16_t>(rhi::TextureUsage::CopyDestination)|static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget);
            auto texture=device->CreateTexture(desc);if(!texture)return Fail(device->LastError());
            rhi::BufferDesc uploadDesc{};uploadDesc.sizeBytes=cube.bytes.size();
            uploadDesc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::CopySource);
            uploadDesc.residency=rhi::MemoryResidency::HostVisible;uploadDesc.initialData=cube.bytes.data();
            const auto upload=device->CreateBuffer(uploadDesc);
            if(!upload){device->Destroy(texture);return Fail(device->LastError());}
            const auto cmd=device->BeginCommandList();
            RecordingGuard cubeGuard{device.get(), cmd, encoderRecoveryRequired_};
            bool ok=cmd&&device->TransitionTexture(cmd,texture,rhi::TextureState::CopyDestination);
            for(const auto& slice:cube.slices)if(ok)
                ok=device->CopyBufferToCubeFaceMipV1(cmd,upload,slice.bufferOffset,slice.rowPitchBytes,texture,slice.face,slice.mip);
            ok=ok&&device->TransitionTexture(cmd,texture,rhi::TextureState::ShaderRead);
            if(ok)device->EndCommandList(cmd);
            const auto fence=ok?device->Submit(cmd):0u;
            cubeGuard.Submitted(fence);
            if(!fence)(void)cubeGuard.AbortNow();
            if(fence)ok=device->WaitForValue(fence);
            device->Destroy(upload);
            if(!ok||!fence){device->Destroy(texture);return Fail("Atmosphere reflection upload: "+device->LastError());}
            // Upload completion on the same queue also retires earlier users.
            device->Destroy(blackHorizonFallbackEnvironment);blackHorizonFallbackEnvironment=texture;
            atmosphereDiffuseScene_=scene.IdentityV1();atmosphereDiffuseLight_=scene.LightingRevision();
            atmosphereDiffuseAtmosphere_=scene.AtmosphereRevision();atmosphereDiffuseReady_=true;
        ++atmosphereEnvironmentBuilds_;atmosphereEnvironmentBuildMs_=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-envStart).count();
            return true;
        }
        std::array<horizon::Float3,6> faces{};
        if(activeSceneAtmosphere_.enabled&&!horizon::EvaluateAtmosphereDiffuseCubeV1(
            activeSceneAtmosphere_.settings,activeSceneLighting_.sun,40.f,faces))
            return Fail("Atmosphere diffuse evaluation failed");
        // Rare revision update; synchronize before mutating the existing cube.
        // Prototype intentionally avoids introducing another descriptor lifetime.
        const auto previous=frameDiagnostics_.lastSubmittedSerial;
        if(previous&&!device->WaitForValue(previous))return Fail(device->LastError());
        rhi::TextureDesc desc{};desc.width=desc.height=1;
        desc.format=rhi::TextureFormat::Depth32_Float;
        desc.usage=static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
        const auto depth=device->CreateTexture(desc);
        if(!depth)return Fail(device->LastError());
        const auto cmd=device->BeginCommandList();
        RecordingGuard diffuseGuard{device.get(), cmd, encoderRecoveryRequired_};
        bool ok=cmd&&device->TransitionTexture(cmd,depth,rhi::TextureState::DepthAttachment)&&
            device->TransitionTexture(cmd,blackHorizonFallbackEnvironment,rhi::TextureState::ColorAttachment);
        for(unsigned i=0;i<6&&ok;++i){
            const float rgba[4]={faces[i][0],faces[i][1],faces[i][2],1};
            ok=device->BeginTextureCubeFacePass(cmd,blackHorizonFallbackEnvironment,depth,i,0,rgba);
            if(ok)device->EndRenderPass(cmd);
        }
        ok=ok&&device->TransitionTexture(cmd,blackHorizonFallbackEnvironment,rhi::TextureState::ShaderRead);
        if(ok)device->EndCommandList(cmd);
        const auto fence=ok?device->Submit(cmd):0u;
        diffuseGuard.Submitted(fence);
        if(!fence)(void)diffuseGuard.AbortNow();
        if(fence)ok=device->WaitForValue(fence);
        device->Destroy(depth);
        if(!ok||!fence)return Fail("Atmosphere diffuse cube preparation: "+device->LastError());
        atmosphereDiffuseScene_=scene.IdentityV1();atmosphereDiffuseLight_=scene.LightingRevision();
        atmosphereDiffuseAtmosphere_=scene.AtmosphereRevision();atmosphereDiffuseReady_=true;
        ++atmosphereEnvironmentBuilds_;atmosphereEnvironmentBuildMs_=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-envStart).count();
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
            if(verificationHdrEnabled_)desc.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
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
            // H3.6B-007: the opt-in sky/background draw writes RGB but
            // leaves the Scene HDR alpha coverage marker untouched at zero.
            // Opaque scene geometry uses the normal RGBA write mask.
            if (weatherHdrEnabled_ && pixel==atmosphereGpu_.backgroundPixel)
                desc.colorWriteMaskV1=horizon::CoverageRasterPolicyV1(horizon::SceneCoverageV1::Sky,true).colorWriteMask;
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
            // H3.5A cross-API sky-image parity: the native Vulkan RHI uses
            // a positive-height viewport, so clip-space +Y maps downward.
            // Geometry projection already compensates independently. Ray
            // COLOR is only consumed by the background shader (LUT pixel
            // shaders derive coordinates from SV_Position/gl_FragCoord).
            // Negate the interpolated sky ray's vertical component on Vulkan
            // without changing the fullscreen triangle or the LUT UVs.
            const float clipY=render::SceneSkyRayClipY(
                device ? device->Api() : rhi::Api::Direct3D, y);
            const float vy=clipY/yScale;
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

    bool PrepareBakedSky(const Scene& scene) {
        auto& state=atmosphereGpu_;
        state.bakedActive=false;
        const auto& sky=scene.BakedSkyLayerV1();
        if(!sky.enabled)return true;
        if(!state.frameEnabled||!hdrSceneGraphEnabled)
            return Fail("Baked sky requires the native HDR atmosphere path");
        if(!state.bakedPipeline){
            const auto shader=device->ShaderLanguage()=="hlsl"
                ?horizon::shaders::kBakedSkyHlsl:horizon::shaders::kBakedSkyGlsl;
            state.bakedPixel=device->CreateShader(rhi::ShaderStage::Pixel,shader,
                std::strlen(shader),"PSMain","ps_5_0");
            if(!state.bakedPixel)return Fail("Baked sky shader: "+device->LastError());
            const rhi::GraphicsResourceBindingV1 bindings[]{
                {10,rhi::GraphicsResourceKindV1::UniformBuffer,rhi::GraphicsResourceStageV1::Fragment},
                {11,rhi::GraphicsResourceKindV1::SampledTexture2D,rhi::GraphicsResourceStageV1::Fragment,
                 rhi::GraphicsTextureAddressV1::Clamp,rhi::GraphicsTextureAddressV1::Clamp}};
            const rhi::GraphicsResourceLayoutV1 layout{1,bindings,2};
            auto desc=baseGraphicsPipelineDesc_;
            desc.renderTargetFormats[0]=rhi::TextureFormat::RGBA16_Float;
            desc.pixelShader=state.bakedPixel;desc.graphicsResourceLayoutV1=&layout;
            desc.sampledColorTextureV1=false;
            desc.depthTest=false;desc.depthWrite=false;
            if(weatherHdrEnabled_)desc.colorWriteMaskV1=horizon::CoverageRasterPolicyV1(horizon::SceneCoverageV1::Sky,true).colorWriteMask;
            state.bakedPipeline=device->CreatePipeline(desc);
            if(!state.bakedPipeline)return Fail("Baked sky pipeline: "+device->LastError());
        }
        if(state.bakedOwner!=sky.atlas) {
            // Texture replacement is rare (editor apply), not per frame.
            for(auto fence:state.fences)
                if(fence && device->CompletedValue()<fence && !device->WaitForValue(fence))
                    return Fail("Baked sky texture retirement: "+device->LastError());
            rhi::TextureHandle uploaded{};
            if(!UploadMaterialImageGpu(*sky.atlas,uploaded,false))return false;
            if(state.bakedTexture)device->Destroy(state.bakedTexture);
            state.bakedOwner=sky.atlas;
            state.bakedTexture=uploaded;
        }
        const auto packed=horizon::PackBakedSkyViewV1(sky,weatherTimeSeconds_,hdrSceneExposure);
        auto& uniform=state.bakedUniforms[state.ringCursor];
        if(!uniform){
            std::array<float,64> initial{};
            std::copy(packed.begin(),packed.end(),initial.begin());
            rhi::BufferDesc desc{};
            desc.sizeBytes=sizeof(initial);desc.initialData=initial.data();
            desc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Uniform);
            desc.residency=rhi::MemoryResidency::HostVisible;desc.persistentMap=true;
            uniform=device->CreateBuffer(desc);
            if(!uniform)return Fail("Baked sky uniform allocation: "+device->LastError());
        } else if(!device->UpdateBuffer(uniform,0,packed.data(),sizeof(packed)))
            return Fail("Baked sky uniform update: "+device->LastError());
        state.bakedActive=true;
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
        // Free-flight geometry cameras can enter meshes or move below the
        // configured planet ground reference. Only the *atmosphere lookup*
        // altitude is clamped; the real view and geometry camera are not.
        // Keep genuine NaN/invalid scene settings as errors.
        float cameraAltitude=0.0f;
        if (!horizon::ResolveAtmosphereCameraAltitudeV1(
                activeSceneAtmosphere_,cameraState.cameraPosition.y,
                cameraAltitude))
            return Fail(
                "Black-Horizon atmosphere camera position or settings are invalid");
        atmosphereGpu_.activeCameraAltitudeMeters=cameraAltitude;
        const auto& physics=activeSceneAtmosphere_.settings;
        const float requestedAltitude=cameraState.cameraPosition.y-activeSceneAtmosphere_.worldGroundY;
        const bool orbital=nativeHorizonProfile_&&requestedAltitude>=physics.atmosphereRadiusMeters-physics.planetRadiusMeters;
        // Surface illumination and interior LUTs retain their accepted
        // bounded input; only the sky LUT switches to true orbital height.
        atmosphereGpu_.activeSkyAltitudeMeters=orbital?requestedAltitude:cameraAltitude;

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

        // H3.6A: independent fog/cloud environment flags occupy only the
        // previously unused atmosphere UBO reserved channels. Existing
        // Rayleigh/Mie/ozone LUT shader inputs and cache revisions remain
        // unchanged. Physical fog math and cloud layer presets are checked
        // against backend-independent contracts.
        constexpr horizon::ExponentialHeightFogV1 heightFog{};
        constexpr horizon::VolumetricCloudLayerV1 cloudLayer{};
        if (!horizon::Validate(heightFog) ||
            !horizon::Validate(cloudLayer))
            return Fail("Black-Horizon environment settings invalid");
        // Native weather is authored in the scene and composited once.
        // Do not inject the legacy background-only approximations as well.
        const bool heightFogEnabled=!nativeHorizonProfile_&&EnvAnsi("BLACK_ENGINE_HEIGHT_FOG")=="1";
        const bool cloudsEnabled=!nativeHorizonProfile_&&EnvAnsi("BLACK_ENGINE_VOLUMETRIC_CLOUDS")=="1";
        packed.ozoneLayer[2]=orbital?requestedAltitude:0.f;
        packed.reserved[1]=heightFogEnabled
            ? heightFog.densityPerMeter : 0.0f;
        packed.reserved[2]=heightFog.heightFalloffPerMeter;
        packed.reserved[3]=cloudsEnabled
            ? cloudLayer.coverage : 0.0f;

        auto& uniform=atmosphereGpu_.atmosphereUniforms[slot];
        const bool uniformChanged=
            atmosphereGpu_.atmosphereUniformRevisions[slot]!=
                renderedAtmosphereRevision ||
            atmosphereGpu_.atmosphereUniformAltitudes[slot]!=
                cameraAltitude ||
            std::memcmp(&atmosphereGpu_.atmosphereUniformValues[slot],
                        &packed,sizeof(packed))!=0;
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
        atmosphereGpu_.atmosphereUniformValues[slot]=packed;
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
            (atmosphereSkyReplayRebuild_&&atmosphereLutVerify_&&verificationReadbackEnabled) ||
            atmosphereGpu_.multipleScatteringDirty ||
            atmosphereGpu_.skyAtmosphereRevision!=
                renderedAtmosphereRevision ||
            atmosphereGpu_.skyLightingRevision!=
                renderedLightingRevision ||
            atmosphereGpu_.skyCameraAltitudeMeters!=atmosphereGpu_.activeSkyAltitudeMeters;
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
        if (!owner || !texturedVertexShader || !texturedPixelShader || !blackHorizonFallbackEnvironment)
            return true;
        if (!horizon::ValidateMaterialAssetV1(*owner))
            return Fail("Black-Horizon material cache received invalid material asset");
        // A missing base-color image means the authored factor alone.
        // Native PBR requires a sampled binding; identity white preserves
        // factors and any independent normal/MR/emissive maps. Legacy mode
        // retains its historic untextured lane.
        if (!owner->baseColor.width&&!nativeHorizonProfile_)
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

        // Prepare the complete material before recording. All authored maps
        // share one submission; cache publication still follows successful GPU
        // upload and parameter creation. Atlas callers retain the one-image API.
        std::array<PendingMaterialImageUpload,4> batch{};
        const horizon::MaterialImageRgba8V1 whiteBase{1,1,horizon::ColorEncodingV1::SRGB,{255,255,255,255}};
        const horizon::MaterialImageRgba8V1 whiteMR{1,1,horizon::ColorEncodingV1::Linear,{255,255,255,255}};
        const auto& baseImage=owner->baseColor.width?owner->baseColor:whiteBase;
        const auto& mrImage=owner->metallicRoughness.width?owner->metallicRoughness:whiteMR;
        if(!PrepareMaterialImageGpu(baseImage,batch[0]) ||
           !PrepareMaterialImageGpu(mrImage,batch[1]) ||
           (owner->normalMap.width && !PrepareMaterialImageGpu(owner->normalMap,batch[2],true,true)) ||
           (owner->emissive.width && !PrepareMaterialImageGpu(owner->emissive,batch[3]))){
            DiscardMaterialImageUploads(batch);
            return false;
        }
        if(!SubmitMaterialImageUploadsGpu(batch))return false;
        ++materialUploadBatches_;
        for(const auto& image:batch)if(image.texture)++materialImagesUploaded_;
        const auto texture=batch[0].texture;
        const auto metallicRoughnessTexture=batch[1].texture;
        const auto normalTexture=batch[2].texture;
        const auto emissiveTexture=batch[3].texture;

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
                // Remove the exact live payload and stale variants for this
                // owner before releasing the last native geometry reference.
                const auto range = sharedLodGeometryCache_.equal_range(
                    SharedLodOwner(atlas.sharedGeometry->sourceMesh));
                for (auto it = range.first; it != range.second;) {
                    const auto& weak = it->second;
                    if (weak.expired() ||
                        (!weak.owner_before(atlas.sharedGeometry) &&
                         !atlas.sharedGeometry.owner_before(weak)))
                        it = sharedLodGeometryCache_.erase(it);
                    else ++it;
                }
                if (atlas.sharedGeometry->vertices) device->Destroy(atlas.sharedGeometry->vertices);
                if (atlas.sharedGeometry->indices) device->Destroy(atlas.sharedGeometry->indices);
                if (atlas.sharedGeometry->childRefBuffer)
                    device->Destroy(atlas.sharedGeometry->childRefBuffer);
                for (rhi::BufferHandle limits : atlas.sharedGeometry->dispatchLimits)
                    if (limits) device->Destroy(limits);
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

    static bool WorldAabb(const float localMin[3], const float localMax[3],
                          const math::Mat4& world, float outMin[3], float outMax[3]) {
        // GPU LOD/culling scale bounds require an affine world; projective
        // boxes can cross w=0 between corners and are not conservative.
        if (world.at(0,3)!=0.0f || world.at(1,3)!=0.0f ||
            world.at(2,3)!=0.0f || world.at(3,3)!=1.0f) return false;
        float minX = (std::numeric_limits<float>::max)();
        float minY = minX, minZ = minX;
        float maxX = -minX, maxY = -minX, maxZ = -minX;
        for (int corner = 0; corner < 8; ++corner) {
            const float local[3] = {
                (corner & 1u) ? localMax[0] : localMin[0],
                (corner & 2u) ? localMax[1] : localMin[1],
                (corner & 4u) ? localMax[2] : localMin[2]};
            math::Vec3 transformed{};
            if (!math::TryTransformPoint({local[0], local[1], local[2]}, world, transformed))
                return false;
            minX = (std::min)(minX, transformed.x);
            minY = (std::min)(minY, transformed.y);
            minZ = (std::min)(minZ, transformed.z);
            maxX = (std::max)(maxX, transformed.x);
            maxY = (std::max)(maxY, transformed.y);
            maxZ = (std::max)(maxZ, transformed.z);
        }
        outMin[0] = minX; outMin[1] = minY; outMin[2] = minZ;
        outMax[0] = maxX; outMax[1] = maxY; outMax[2] = maxZ;
        return true;
    }

    static bool TransformLodNodeInput(const GpuLodNodeInput& local,
                                      const math::Mat4& world, double worldScale,
                                      GpuLodNodeInput& output) {
        output = local;
        float worldMin[3], worldMax[3];
        if (!WorldAabb(local.boundsMin, local.boundsMax, world, worldMin, worldMax)) return false;
        math::Vec3 center{};
        if (!math::TryTransformPoint({local.boundsMin[3], local.boundsMax[3], local.misc[0]}, world, center))
            return false;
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
        if (!WorldAabb(local.boundsMin, local.boundsMax, world,
                       output.boundsMin, output.boundsMax)) return false;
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
            if (batch.lodAtlas->world.values == batch.world.values) {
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
        if (h.nodes.size() >= 0x80000000ull || h.geometry.clusters.size() >= 0x80000000ull)
            return Fail("Black-Mesh GPU atlas exceeds bounded reference capacity");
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
            const std::uint64_t childCount = static_cast<std::uint64_t>(node.children.size()) +
                static_cast<std::uint64_t>(node.coarseClusterIds.size());
            if (childCount >= 0x80000000ull ||
                static_cast<std::uint64_t>(atlas->childRefs.size()) + childCount >= 0x80000000ull)
                return failAtlas("Black-Mesh GPU atlas child reference capacity exceeded");
            localInput.meta[1] = static_cast<std::uint32_t>(atlas->childRefs.size());
            localInput.meta[2] = static_cast<std::uint32_t>(childCount);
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
        const auto ownerRange = sharedLodGeometryCache_.equal_range(SharedLodOwner(batch.sourceMesh));
        for (auto it = ownerRange.first; batch.sourceMesh && it != ownerRange.second;) {
            auto candidate = it->second.lock();
            if (!candidate) {
                it = sharedLodGeometryCache_.erase(it);
                continue;
            }
            ++sharedLodCandidatesExamined_;
            const bool compatible =
                candidate->vertexCount == h.geometry.vertices.size() &&
                candidate->indexCount == atlasIndices.size() &&
                candidate->childRefCount == atlas->childRefs.size() &&
                candidate->clusterCount == atlas->clusterCount &&
                candidate->nodeCount == atlas->nodeCount &&
                candidate->levelCounts == atlas->levelCounts &&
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


            try {
                atlas->sharedGeometry->dispatchLimits.reserve(levelRanges.size());
            } catch (const std::bad_alloc&) {
                return failAtlas("Black-Mesh shared atlas capacity allocation failed");
            }
            for (std::size_t level = 0; level < levelRanges.size(); ++level) {
                const auto& current = levelRanges[level];
                const bool hasNext = level + 1 < levelRanges.size();
                const std::array<std::uint32_t, 8> limits{
                    current.first, current.count,
                    hasNext ? levelRanges[level + 1].first : atlas->nodeCount,
                    hasNext ? levelRanges[level + 1].count : 0u,
                    atlas->nodeCount, static_cast<std::uint32_t>(atlas->childRefs.size()),
                    atlas->clusterCount, atlas->baseClusterCount};
                rhi::BufferHandle buffer{};
                if (!createStorage(buffer, sizeof(limits), limits.data(), storageUpload))
                    return failAtlas(device->LastError());
                atlas->sharedGeometry->dispatchLimits.push_back(buffer);
            }
            atlas->sharedGeometry->rasterGeometryBytes =
                vertexDesc.sizeBytes + indexDesc.sizeBytes;
            atlas->sharedGeometry->immutableBytes =
                atlas->sharedGeometry->rasterGeometryBytes +
                static_cast<std::uint64_t>((std::max)(
                    1u, static_cast<std::uint32_t>(atlas->childRefs.size()))) *
                    sizeof(GpuHierarchyChildRef) +
                static_cast<std::uint64_t>(atlas->sharedGeometry->dispatchLimits.size()) *
                    8u * sizeof(std::uint32_t);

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
            if (batch.sourceMesh) {
                try {
                    sharedLodGeometryCache_.emplace(
                        SharedLodOwner(batch.sourceMesh), atlas->sharedGeometry);
                } catch (const std::bad_alloc&) {
                    return failAtlas("Black-Mesh shared atlas cache index allocation failed");
                }
            }
            ++blackMeshLodSharedGeometryBuilds_;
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
        if(!streamedSkins_.empty())return Fail("Unbind animated streamed Scene before static hierarchy registration");
        if (!meshOwner || !Scene::ValidateMeshData(*meshOwner))
            return Fail("Black-Mesh preprocessed registration requires a valid mesh owner");
        if (hierarchy) {
            if (!mesh::ValidateGpuLodHierarchySource(*meshOwner, *hierarchy)) {
                return Fail(
                    "Black-Mesh preprocessed hierarchy is invalid or does not match the source triangle corners and attributes");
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
        ReleaseNativeGpuFrontier(binding);
        if(binding.nativeBaseArgs)device->Destroy(binding.nativeBaseArgs);
        if(binding.nativeRootArgs)device->Destroy(binding.nativeRootArgs);
        if(binding.nativeMixedArgs)device->Destroy(binding.nativeMixedArgs);
        binding.nativeMixedArgs={};
        binding.nativeMixedArguments.clear();
        binding.nativeRootArgs={};
        binding.nativeRootArguments.clear();
        binding.nativeBaseArgs={};
        binding.nativeBaseReady=false;
        binding.nativeBasePlan.clear();
        binding.nativeBaseArguments.clear();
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
        if(!streamedSkins_.empty())return Fail("Unbind animated streamed Scene before static streaming registration");
        if (!initialized || !device)
            return Fail("Black-Mesh streaming source requires an initialized renderer");
        const bool nativeBase=nativeHorizonProfile_&&nativeBlackMeshStreamedBaseRasterV1_;
        if(nativeHorizonProfile_&&!nativeBase)return Fail("Native Horizon streaming requires explicit base-raster opt-in");
        if(nativeBase&&!gpuSkinBindings_.empty())return Fail("Unbind native GPU skin before static streamed base registration");
        if(nativeBase&&(!device->SupportsIndirectDraw()||!device->SupportsVertexIndexBufferRangesV1()||
                         !device->SupportsMaterialVertexBufferRangesV1()))
            return Fail("Native streamed base raster requires indirect and material range bindings");
        if (!meshOwner || !Scene::ValidateMeshData(*meshOwner) ||
            !pageLayout || bsxPath.empty() || ranges.empty() ||
            cpuBudgetBytes == 0u || gpuBudgetBytes == 0u)
            return Fail("Black-Mesh streaming source configuration is invalid");
        if(nativeBase){
            const auto& m=meshOwner->material;
            if(!m||m->alphaMode!=horizon::AlphaModeV1::Opaque||!m->baseColor.width||
               m->nativeThinGlassV1||m->nativePackedTerrainDetailV1||m->bakedVertexOcclusionV1||
               m->emissive.width||m->emissiveFactor!=std::array<float,3>{0,0,0}||
               meshOwner->normals.empty()||meshOwner->texcoords0.empty()||
               (m->normalMap.width&&meshOwner->tangents.empty())||
               !meshOwner->jointIndices.empty()||!meshOwner->jointWeights.empty()||
               !meshOwner->triangleMaterialIds.empty()||pageLayout->extendedSkinning)
                return Fail("Native streamed base raster requires ordinary opaque single-material static PBR");
        }

        const auto hierarchyIt = preprocessedHierarchies_.find(meshOwner);
        if (hierarchyIt == preprocessedHierarchies_.end() ||
            !hierarchyIt->second)
            return Fail("Black-Mesh streaming source requires a registered preprocessed hierarchy");
        if(nativeBase&&nativeBlackMeshCertifiedMixedRasterV1_&&
           (hierarchyIt->second->nodes.size()>16384u||hierarchyIt->second->sourceTriangleCount>262144u))
            return Fail("Native certified mixed raster exceeds bounded preview hierarchy");
        if (pageLayout->clusterToPage.size() !=
            hierarchyIt->second->geometry.clusters.size())
            return Fail("Black-Mesh streaming page topology does not match the registered hierarchy");
        StreamingBinding next;
        try {
            // Reserve the entire ownership node before any resource acquisition
            // or old-stream mutation. Map construction may allocate on MSVC.
            StreamingBindingMap staging;
            auto pending = staging.extract(staging.try_emplace(meshOwner).first);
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
            options.packGpuPageStreams=device->SupportsVertexIndexBufferRangesV1();
            options.expectedHierarchy=hierarchyIt->second;
            options.maxUploadsPerPump = 2u;
            // Production prediction follows actual LOD hierarchy topology instead
            // of treating stable page IDs as if they were spatial coordinates.
            options.prefetchRadiusPages = 0u;

            next.runtime =
                std::make_unique<mesh::BlackMeshVirtualGeometryRuntime>();
            std::string error;
            if (!next.runtime->Initialize(
                    *device, std::move(bsxPath), *pageLayout, std::move(ranges),
                    options, error))
                return Fail(error.empty()
                    ? "Black-Mesh streaming runtime initialization failed"
                    : error);

            next.sourceMesh = meshOwner;
            if(nativeBase){
                next.nativeBaseRaster=true;
                const auto baseCount=hierarchyIt->second->baseClusterCount;
                if(!baseCount||baseCount>pageLayout->clusterToPage.size()){
                    next.runtime->Stop();return Fail("Native streamed base frontier is invalid");
                }
                next.nativeBaseClusters.reserve(baseCount);
                next.nativeBasePages.reserve(baseCount);
                for(std::uint32_t cluster=0;cluster<baseCount;++cluster){
                    next.nativeBaseClusters.push_back(cluster);
                    next.nativeBasePages.push_back(pageLayout->clusterToPage[cluster]);
                }
                next.demandClusters=next.nativeBaseClusters;
                if(nativeBlackMeshAdaptiveRootRasterV1_){
                    std::uint64_t rootTriangles=0;
                    for(auto id:pinnedFallbackClusters)
                        rootTriangles+=hierarchyIt->second->geometry.clusters[id].triangleCount;
                    next.nativeRootEligible=rootTriangles!=0&&rootTriangles<meshOwner->indices.size()/3u;
                }
                std::sort(next.nativeBasePages.begin(),next.nativeBasePages.end());
                next.nativeBasePages.erase(std::unique(next.nativeBasePages.begin(),next.nativeBasePages.end()),next.nativeBasePages.end());
                if(nativeBlackMeshCertifiedMixedRasterV1_){
                    if(!mesh::CertifyGpuLodStaticPbrNodeBoundariesV1(*meshOwner,*hierarchyIt->second,next.nativeMixedCertificates)){
                        next.runtime->Stop();return Fail("Native mixed raster requires trusted static authored boundary proof");
                    }
                    next.nativeMixedStates.resize(next.nativeMixedCertificates.size(),0);
                    next.nativeMixedLayout=pageLayout;
                    next.nativeMixedCpuBudget=cpuBudgetBytes;next.nativeMixedGpuBudget=gpuBudgetBytes;
                    next.nativeProtectedPages=next.nativeBasePages;
                }
                // Validate the entire leaf working set plus pinned fallback.
                // The runtime retains the fallback and may still decline a
                // packed upload on actual alignment/budget overhead.
                std::uint64_t logical=0;
                for(std::size_t page=0;page<pageLayout->pages.size();++page){
                    if(!pageLayout->pages[page].pinned&&
                       !std::binary_search(next.nativeBasePages.begin(),next.nativeBasePages.end(),static_cast<std::uint32_t>(page)))continue;
                    const auto bytes=pageLayout->pages[page].payloadBytes;
                    if(bytes>cpuBudgetBytes-logical||bytes>gpuBudgetBytes-logical){
                        next.runtime->Stop();return Fail("Native streamed base leaf working set exceeds logical budget");
                    }
                    logical+=bytes;
                }
            }
            next.pinnedFallbackClusters =
                std::move(pinnedFallbackClusters);
            next.refinementPrefetchMap =
                std::move(refinementPrefetchMap);
            if (!nativeBase&&!InitializeStreamingPageRequestResources(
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
            // Ownership node and allocator are already prepared. Transfer the
            // new binding only after successful restoration and old removal;
            // same-allocator node insertion does not allocate another node.
            pending.mapped() = std::move(next);
            streamingBindings_.insert(std::move(pending));
        } catch (const std::bad_alloc&) {
            if (next.runtime) next.runtime->Stop();
            DestroyStreamingPageRequestResources(next);
            // Diagnostics must not turn a recoverable allocation rejection
            // into another escaping allocation exception.
            try { return Fail("Black-Mesh streaming source allocation failed"); }
            catch (const std::bad_alloc&) { return false; }
        }
        if(!nativeBase)blackMeshVisibilityFeedbackEnabled = true;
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

    // Native first milestone: all lossless base clusters or the unchanged
    // ordinary source. No GPU hierarchy selection, partial draws or shadow
    // residency dependency. Page demand is protected for the full lifetime.
    // Two complete ancestry frontiers only. A single owner-level maximum
    // over all live instances/LOD cameras avoids mixed-level cracks and
    // prevents another instance's coarse decision from dropping detail.
    bool NativePbrNodeErrors(const Scene& scene,const StreamingBinding& binding,
        const mesh::GpuLodHierarchy& hierarchy,bool rootsOnly,std::vector<double>& errors)const{
        struct CameraState{math::Vec3 center;double fov=0,nearPlane=0;std::uint32_t pixels=0;};
        std::array<CameraState,kMaxLodViews> cameras{};
        auto getCamera=[](const math::Mat4& v,const math::Mat4& p,std::uint32_t h,CameraState& out){
            out.pixels=h;
            return h&&mesh::BlackMeshLodRuntime::ComputeCameraState(v,p,out.center,out.fov,out.nearPlane);
        };
        if(!getCamera(view,projection,height,cameras[0]))return false;
        for(std::size_t i=0;i<additionalLodViewCount;++i){
            const auto& aux=additionalLodViews[i];
            if(!getCamera(aux.view,aux.projection,aux.viewportHeightPixels?aux.viewportHeightPixels:height,cameras[i+1]))return false;
        }
        const std::size_t nodeCount=rootsOnly?hierarchy.rootNodes.size():hierarchy.nodes.size();
        if(!nodeCount)return false;
        errors.assign(nodeCount,0.0);
        bool sawOwner=false;
        for(const auto& batch:geometryBatches){
            if(batch.sourceMesh!=binding.sourceMesh||!scene.IsBlackMeshLodEnabled(batch.entity)||
               batch.activeCpuMesh!=batch.sourceMesh||batch.activeMesh.vertices!=batch.mesh.vertices)continue;
            sawOwner=true;
            const auto& world=batch.world;
            if(world.at(0,3)!=0.f||world.at(1,3)!=0.f||world.at(2,3)!=0.f||world.at(3,3)!=1.f||
               !std::all_of(world.values.begin(),world.values.end(),[](float v){return std::isfinite(v);}))return false;
            const double scale=WorldScaleBound(world);
            if(!std::isfinite(scale)||scale<=0.0)return false;
            for(std::size_t n=0;n<nodeCount;++n){
                const auto nodeId=rootsOnly?hierarchy.rootNodes[n]:n;
                const auto& node=hierarchy.nodes[nodeId];
                math::Vec3 center{};
                if(!math::TryTransformPoint({node.bounds.sphereCenter[0],node.bounds.sphereCenter[1],node.bounds.sphereCenter[2]},world,center))return false;
                for(std::size_t i=0;i<=additionalLodViewCount;++i){
                    const auto& camera=cameras[i];
                    const double dx=double(center.x)-camera.center.x,dy=double(center.y)-camera.center.y,dz=double(center.z)-camera.center.z;
                    const auto error=mesh::EstimateProjectedErrorPixels({node.cumulativeGeometricError*scale,
                        std::sqrt(dx*dx+dy*dy+dz*dz),double(node.bounds.sphereRadius)*scale,camera.fov,camera.pixels,camera.nearPlane});
                    if(!error)return false;
                    errors[n]=(std::max)(errors[n],error.pixelError);
                }
            }
        }
        return sawOwner;
    }

    bool NativeAdaptiveRootSelected(const Scene& scene,const StreamingBinding& binding)const{
        if(!nativeBlackMeshAdaptiveRootRasterV1_||!binding.nativeRootEligible)return false;
        const auto found=preprocessedHierarchies_.find(binding.sourceMesh);
        if(found==preprocessedHierarchies_.end()||!found->second)return false;
        std::vector<double> errors;
        if(!NativePbrNodeErrors(scene,binding,*found->second,true,errors))return false;
        const auto decision=mesh::DecideLodTransition(*std::max_element(errors.begin(),errors.end()),nativeBlackMeshAdaptiveRootRefinePixelsV1_,
            nativeBlackMeshAdaptiveRootCoarsenPixelsV1_,binding.nativeRootSelected?
                mesh::RepresentationState::parent:mesh::RepresentationState::children);
        return decision&&(binding.nativeRootSelected?decision.transition!=mesh::LodTransition::refineToChildren:
            decision.transition==mesh::LodTransition::coarsenToParent);
    }

    static std::array<std::uint64_t,5> NativeGpuFrontierSceneKey(const Scene& scene){
        return {scene.IdentityV1(),scene.StructureRevision(),scene.MeshRevision(),
            scene.TransformRevision(),scene.LodRevision()};
    }

    void DestroyNativeGpuFrontierQuery(std::unique_ptr<NativeGpuFrontierQueryV1>& query)noexcept{
        if(!query)return;
        auto& q=*query;
        if(device){for(auto b:q.buffers)if(b)device->Destroy(b);
            if(q.readback)device->Destroy(q.readback);}
        nativeGpuFrontierBytes_-=q.reservedBytes;
        --nativeGpuFrontierQueries_;
        query.reset();
    }

    void HarvestRetiredNativeGpuFrontiers()noexcept{
        if(!nativeGpuFrontierQueries_||!device)return;
        const auto completed=device->CompletedValue();
        for(auto& q:nativeGpuRetiredFrontiers_)if(q&&q->fence<=completed)
            DestroyNativeGpuFrontierQuery(q);
    }

    void ReleaseNativeGpuFrontier(StreamingBinding& binding)noexcept{
        if(!binding.nativeGpuQuery)return;
        if(device&&binding.nativeGpuQuery->fence&&device->CompletedValue()<binding.nativeGpuQuery->fence){
            for(auto& q:nativeGpuRetiredFrontiers_)if(!q){q=std::move(binding.nativeGpuQuery);return;}
            // Impossible under the global eight active+retired reservation.
            // Disable future queries even if that invariant is ever broken.
            nativeGpuFrontierDisabled_=true;
        }
        DestroyNativeGpuFrontierQuery(binding.nativeGpuQuery);
    }

    bool EnsureNativeGpuFrontierPipeline(){
        if(nativeGpuFrontierPipeline_)return true;
        if(nativeGpuFrontierDisabled_||!device||!device->SupportsCompute()||!device->SupportsCompletionWait())return false;
        const bool vulkan=device->Api()==rhi::Api::Vulkan;
        const auto* code=vulkan?shaders::kCertifiedFrontierGlsl:shaders::kCertifiedFrontierHlsl;
        nativeGpuFrontierShader_=device->CreateShader(rhi::ShaderStage::Compute,code,std::strlen(code),"main",vulkan?"comp":"cs_5_0");
        const rhi::ComputeStorageBindingDesc bindings[]={{0,rhi::StorageBufferAccess::ReadOnly},
            {1,rhi::StorageBufferAccess::ReadOnly},{2,rhi::StorageBufferAccess::ReadOnly},{3,rhi::StorageBufferAccess::ReadWrite}};
        if(nativeGpuFrontierShader_)
            nativeGpuFrontierPipeline_=device->CreateComputePipeline({nativeGpuFrontierShader_,bindings,4});
        if(!nativeGpuFrontierPipeline_){
            if(nativeGpuFrontierShader_)device->Destroy(nativeGpuFrontierShader_);
            nativeGpuFrontierShader_={};nativeGpuFrontierDisabled_=true;return false;
        }
        return true;
    }

    bool EnsureNativeGpuMaskPipeline(){
        if(nativeGpuMaskPipeline_)return true;
        if(!EnsureNativeGpuFrontierPipeline())return false;
        const bool vulkan=device->Api()==rhi::Api::Vulkan;
        const auto* code=vulkan?shaders::kCertifiedResidentArgsGlsl:shaders::kCertifiedResidentArgsHlsl;
        nativeGpuMaskShader_=device->CreateShader(rhi::ShaderStage::Compute,code,std::strlen(code),"main",vulkan?"comp":"cs_5_0");
        const rhi::ComputeStorageBindingDesc bindings[]={{0,rhi::StorageBufferAccess::ReadOnly},
            {1,rhi::StorageBufferAccess::ReadOnly},{2,rhi::StorageBufferAccess::ReadOnly},
            {3,rhi::StorageBufferAccess::WriteOnly},{4,rhi::StorageBufferAccess::WriteOnly}};
        if(nativeGpuMaskShader_)nativeGpuMaskPipeline_=device->CreateComputePipeline({nativeGpuMaskShader_,bindings,5});
        if(!nativeGpuMaskPipeline_){
            if(nativeGpuMaskShader_)device->Destroy(nativeGpuMaskShader_);
            nativeGpuMaskShader_={};return false;
        }
        return true;
    }

    // One immutable query per owner; no extra submission/wait. The total
    // budget includes the host snapshot plus GPU buffers and readback.
    void PrepareNativeGpuFrontierQuery(StreamingBinding& binding,
        mesh::CertifiedPbrGpuSelectionInputV1 input,const Scene& scene,
        std::span<const mesh::CertifiedResidentGpuSlotV1> slots={},std::uint32_t baseCount=0){
        if(nativeGpuFrontierDisabled_||binding.nativeGpuQuery||nativeGpuFrontierQueries_>=8||!EnsureNativeGpuFrontierPipeline())return;
        const std::uint64_t nodeBytes=input.nodes.size()*sizeof(mesh::CertifiedPbrGpuNodeV1);
        const std::uint64_t clusterBytes=input.clusters.size()*sizeof(mesh::CertifiedPbrGpuClusterV1);
        const std::uint64_t resultBytes=(input.clusters.size()+1u)*sizeof(std::uint32_t);
        const bool mask=!slots.empty();
        if(mask&&(!EnsureNativeGpuMaskPipeline()||!mesh::ValidateCertifiedResidentGpuSlotsV1(slots,
            static_cast<std::uint32_t>(input.clusters.size()),baseCount)))return;
        const std::uint64_t slotBytes=slots.size()*sizeof(mesh::CertifiedResidentGpuSlotV1);
        const std::uint64_t argBytes=slots.size()*sizeof(rhi::DrawIndexedIndirectArgs);
        const std::uint64_t reserved=2u*(nodeBytes+clusterBytes)+2u*resultBytes+sizeof(std::uint32_t)*6u+
            (mask?2u*slotBytes+argBytes+5u*sizeof(std::uint32_t):0u);
        constexpr std::uint64_t limit=8u*1024u*1024u;
        if(!nodeBytes||!clusterBytes||reserved>2u*1024u*1024u||reserved>limit-nativeGpuFrontierBytes_)return;
        try{
            binding.nativeGpuQuery=std::make_unique<NativeGpuFrontierQueryV1>();
            auto& q=*binding.nativeGpuQuery;
            q.reservedBytes=reserved;nativeGpuFrontierBytes_+=reserved;++nativeGpuFrontierQueries_;
            q.input=std::move(input);q.sceneKey=NativeGpuFrontierSceneKey(scene);q.residentMask=mask;
            const std::array<std::uint32_t,6> params{static_cast<std::uint32_t>(q.input.nodes.size()),
                static_cast<std::uint32_t>(q.input.clusters.size()),q.input.refineLow,q.input.refineHigh,q.input.coarsenLow,q.input.coarsenHigh};
            std::vector<std::uint32_t> initial(q.input.clusters.size()+1u,kNativeGpuFrontierGuard);
            q.sizes={nodeBytes,clusterBytes,sizeof(params),resultBytes};
            const std::array<const void*,4> data{q.input.nodes.data(),q.input.clusters.data(),params.data(),initial.data()};
            const auto ro=std::uint16_t(rhi::BufferUsage::StorageReadOnly)|std::uint16_t(rhi::BufferUsage::CopyDestination);
            const auto rw=std::uint16_t(rhi::BufferUsage::Storage)|std::uint16_t(rhi::BufferUsage::CopySource)|
                std::uint16_t(rhi::BufferUsage::CopyDestination);
            for(unsigned i=0;i<4;++i){
                rhi::BufferDesc d{};d.sizeBytes=q.sizes[i];d.usage=i==3?rw:ro;d.initialData=data[i];
                d.residency=rhi::MemoryResidency::DeviceLocal;d.debugName=L"BlackMeshCertifiedFrontierQuery";
                q.buffers[i]=device->CreateBuffer(d);
                if(!q.buffers[i]){ReleaseNativeGpuFrontier(binding);return;}
            }
            if(mask){
                // The logical reservation already includes the host and GPU
                // slot copies. Retain the exact immutable host permutation.
                q.maskSlots.assign(slots.begin(),slots.end());q.maskBaseCount=baseCount;
                const std::array<std::uint32_t,4> maskParams{static_cast<std::uint32_t>(q.input.clusters.size()),
                    baseCount,static_cast<std::uint32_t>(slots.size()),kNativeGpuFrontierGuard};
                q.sizes[4]=slotBytes;q.sizes[5]=sizeof(maskParams);q.sizes[6]=argBytes;q.sizes[7]=sizeof(std::uint32_t);
                const std::array<const void*,4> maskData{slots.data(),maskParams.data(),nullptr,nullptr};
                for(unsigned i=4;i<8;++i){
                    rhi::BufferDesc d{};d.sizeBytes=q.sizes[i];d.initialData=maskData[i-4];d.usage=i<6?ro:rw;
                    if(i==6)d.usage|=std::uint16_t(rhi::BufferUsage::IndirectArgs);
                    d.residency=rhi::MemoryResidency::DeviceLocal;d.debugName=L"BlackMeshResidentMask";
                    q.buffers[i]=device->CreateBuffer(d);
                    if(!q.buffers[i]){ReleaseNativeGpuFrontier(binding);return;}
                }
                return; // No readback buffer exists on the mask path.
            }
            rhi::BufferDesc read{};read.sizeBytes=resultBytes;read.usage=std::uint16_t(rhi::BufferUsage::CopyDestination);
            read.residency=rhi::MemoryResidency::Readback;read.debugName=L"BlackMeshCertifiedFrontierReadback";
            q.readback=device->CreateBuffer(read);
            if(!q.readback)ReleaseNativeGpuFrontier(binding);
        }catch(const std::bad_alloc&){ReleaseNativeGpuFrontier(binding);}
    }

    bool NativeGpuFrontierResult(const Scene& scene,StreamingBinding& binding,
        const mesh::GpuLodHierarchy& hierarchy,const std::vector<double>& errors,
        mesh::CertifiedPbrFrontierV1& selected){
        if(!nativeBlackMeshGpuCertifiedMixedRasterV1_||nativeGpuFrontierDisabled_)return false;
        mesh::CertifiedPbrGpuSelectionInputV1 current;
        if(!mesh::BuildCertifiedPbrGpuSelectionInputV1(hierarchy,binding.nativeMixedCertificates,errors,binding.nativeMixedStates,
            nativeBlackMeshAdaptiveRootRefinePixelsV1_,nativeBlackMeshAdaptiveRootCoarsenPixelsV1_,current)){
            if(binding.nativeGpuQuery&&binding.nativeGpuQuery->fence&&device->CompletedValue()>=binding.nativeGpuQuery->fence)
                ReleaseNativeGpuFrontier(binding);
            return false;
        }
        bool accepted=false;
        if(binding.nativeGpuQuery&&binding.nativeGpuQuery->fence&&
            device->CompletedValue()>=binding.nativeGpuQuery->fence){
            const auto& q=*binding.nativeGpuQuery;
            if(q.sceneKey==NativeGpuFrontierSceneKey(scene)&&q.input==current){
                std::vector<std::uint32_t> flags(q.input.clusters.size()+1u);
                if(device->ReadBuffer(q.readback,0,flags.data(),q.sizes[3])&&flags.back()==kNativeGpuFrontierGuard){
                    std::vector<std::uint32_t> ids;ids.reserve(flags.size()-1u);
                    bool valid=true;
                    for(std::size_t c=0;c+1u<flags.size();++c){
                        if(flags[c]>1u){valid=false;break;}
                        if(!flags[c])continue;
                        const auto node=current.clusters[c];
                        if(node.coarse){
                            // Independently reject any coarse choice outside
                            // the current exact CPU quality/hysteresis bound.
                            const auto d=mesh::DecideLodTransition(errors[node.owner],
                                nativeBlackMeshAdaptiveRootRefinePixelsV1_,nativeBlackMeshAdaptiveRootCoarsenPixelsV1_,
                                binding.nativeMixedStates[node.owner]?mesh::RepresentationState::parent:mesh::RepresentationState::children);
                            if(!d||!(binding.nativeMixedStates[node.owner]?d.transition!=mesh::LodTransition::refineToChildren:
                                d.transition==mesh::LodTransition::coarsenToParent)){valid=false;break;}
                        }
                        ids.push_back(static_cast<std::uint32_t>(c));
                    }
                    accepted=valid&&mesh::ValidateCertifiedPbrFrontierClustersV1(hierarchy,binding.nativeMixedCertificates,
                        ids,binding.nativeMixedStates,selected);
                }
            }
            ReleaseNativeGpuFrontier(binding);
        }
        if(!binding.nativeGpuQuery)PrepareNativeGpuFrontierQuery(binding,std::move(current),scene);
        return accepted;
    }

    bool RecordNativeGpuFrontiers(rhi::CommandListHandle command){
        if(!nativeGpuFrontierPipeline_||nativeGpuFrontierDisabled_)return true;
        for(auto& [owner,binding]:streamingBindings_){
            (void)owner;
            if(!binding.nativeGpuQuery||binding.nativeGpuQuery->fence)continue;
            auto& q=*binding.nativeGpuQuery;
            if(q.recorded)continue;
            bool ok=device->BindComputePipeline(command,nativeGpuFrontierPipeline_);
            for(unsigned i=0;ok&&i<4;++i)ok=device->TransitionBuffer(command,q.buffers[i],
                i==3?rhi::BufferState::StorageReadWrite:rhi::BufferState::StorageRead)&&
                device->BindStorageBuffer(command,i,q.buffers[i],0,q.sizes[i]);
            ok=ok&&device->Dispatch(command,static_cast<std::uint32_t>((q.input.clusters.size()+63u)/64u),1,1);
            if(q.residentMask){
                ok=ok&&device->BindComputePipeline(command,nativeGpuMaskPipeline_);
                const std::array<unsigned,5> order{3,4,5,6,7};
                for(unsigned i=0;ok&&i<order.size();++i){
                    const auto j=order[i];
                    ok=device->TransitionBuffer(command,q.buffers[j],i<3?rhi::BufferState::StorageRead:rhi::BufferState::StorageWrite)&&
                        device->BindStorageBuffer(command,i,q.buffers[j],0,q.sizes[j]);
                }
                ok=ok&&device->Dispatch(command,1,1,1)&&
                    device->TransitionBuffer(command,q.buffers[6],rhi::BufferState::IndirectArgument);
            }else ok=ok&&device->TransitionBuffer(command,q.buffers[3],rhi::BufferState::CopySource)&&
                device->TransitionBuffer(command,q.readback,rhi::BufferState::CopyDestination)&&
                device->CopyBuffer(command,q.buffers[3],0,q.readback,0,q.sizes[3])&&
                device->TransitionBuffer(command,q.readback,rhi::BufferState::HostRead);
            if(!ok){nativeGpuFrontierDisabled_=true;return false;}
            q.recorded=true;
            if(q.residentMask)++nativeGpuMaskDispatches_;
        }
        return true;
    }

    void SubmitNativeGpuFrontiers(std::uint64_t fence)noexcept{
        if(!fence)return;
        for(auto& [owner,binding]:streamingBindings_){
            (void)owner;
            if(binding.nativeGpuQuery&&binding.nativeGpuQuery->recorded&&
               (!binding.nativeGpuQuery->fence||(binding.nativeGpuQuery->residentMask&&binding.nativeBaseReady)))
                // Reused arguments remain immutable in queue order, but their
                // lifetime must extend through the most recent submitted draw.
                binding.nativeGpuQuery->fence=fence;
        }
    }

    // Admit exact certified mixed selections transactionally. Retain every
    // previously admitted intermediate page within the original logical
    // budget, so a transition never evicts a prior submitted draw's pages.
    // If a new working set cannot fit, use lossless; no memory savings claim.
    void SelectNativeCertifiedMixed(const Scene& scene,StreamingBinding& binding){
        const auto found=preprocessedHierarchies_.find(binding.sourceMesh);
        std::vector<double> errors;
        mesh::CertifiedPbrFrontierV1 selected;
        bool valid=found!=preprocessedHierarchies_.end()&&found->second&&binding.nativeMixedLayout&&
            NativePbrNodeErrors(scene,binding,*found->second,false,errors);
        binding.nativeGpuSelected=false;
        if(valid){
            if(nativeBlackMeshGpuResidentMaskRasterV1_){
                binding.nativeMaskInput={};
                if(!nativeGpuFrontierDisabled_&&found->second->geometry.clusters.size()<=16384u&&EnsureNativeGpuMaskPipeline())
                    (void)mesh::BuildCertifiedPbrGpuSelectionInputV1(*found->second,binding.nativeMixedCertificates,errors,binding.nativeMixedStates,
                        nativeBlackMeshAdaptiveRootRefinePixelsV1_,nativeBlackMeshAdaptiveRootCoarsenPixelsV1_,binding.nativeMaskInput);
            }else binding.nativeGpuSelected=NativeGpuFrontierResult(scene,binding,*found->second,errors,selected);
            if(!binding.nativeGpuSelected)valid=mesh::SelectCertifiedPbrFrontierV1(*found->second,binding.nativeMixedCertificates,errors,binding.nativeMixedStates,
                nativeBlackMeshAdaptiveRootRefinePixelsV1_,nativeBlackMeshAdaptiveRootCoarsenPixelsV1_,selected);
        }
        if(valid){
            const auto& layout=*binding.nativeMixedLayout;
            auto nextPages=binding.nativeProtectedPages;
            for(const auto cluster:selected.clusters)nextPages.push_back(layout.clusterToPage[cluster]);
            std::sort(nextPages.begin(),nextPages.end());
            nextPages.erase(std::unique(nextPages.begin(),nextPages.end()),nextPages.end());
            std::uint64_t logical=0;
            for(std::size_t page=0;page<layout.pages.size();++page){
                if(!layout.pages[page].pinned&&
                   !std::binary_search(nextPages.begin(),nextPages.end(),static_cast<std::uint32_t>(page)))continue;
                const auto bytes=layout.pages[page].payloadBytes;
                if(bytes>binding.nativeMixedCpuBudget-logical||bytes>binding.nativeMixedGpuBudget-logical){valid=false;break;}
                logical+=bytes;
            }
            if(valid){
                if(nativeBlackMeshGpuResidentMaskRasterV1_&&!binding.nativeMaskInput.clusters.empty()&&
                   binding.nativeMaskInput.clusters.size()<=16384u){
                    std::uint64_t all=0;bool fit=true;
                    for(const auto& page:layout.pages){
                        if(page.payloadBytes>binding.nativeMixedCpuBudget-all||page.payloadBytes>binding.nativeMixedGpuBudget-all){fit=false;break;}
                        all+=page.payloadBytes;
                    }
                    if(fit){
                        nextPages.resize(layout.pages.size());
                        for(std::size_t i=0;i<nextPages.size();++i)nextPages[i]=static_cast<std::uint32_t>(i);
                    }
                }
                binding.nativeProtectedPages=std::move(nextPages);
                binding.nativeMixedStates=std::move(selected.coarseStates);
                binding.demandClusters=std::move(selected.clusters);
                binding.nativeRootSelected=binding.demandClusters==binding.pinnedFallbackClusters;
                binding.nativeMixedSelected=!binding.nativeRootSelected&&binding.demandClusters!=binding.nativeBaseClusters;
                binding.nativeMixedCoarseNodes=selected.coarseNodes;
                binding.nativeMixedBaseClusters=selected.baseClusters;
                return;
            }
        }
        if(binding.nativeGpuQuery&&binding.nativeGpuQuery->fence&&device->CompletedValue()>=binding.nativeGpuQuery->fence)
            ReleaseNativeGpuFrontier(binding);
        // Invalid view, mixed topology, or admission: prefer complete lossless
        // geometry, never a partial frontier or the prior coarse representation.
        binding.nativeMaskInput={};
        binding.demandClusters=binding.nativeBaseClusters;
        std::fill(binding.nativeMixedStates.begin(),binding.nativeMixedStates.end(),std::uint8_t{0});
        binding.nativeRootSelected=false;binding.nativeMixedSelected=false;binding.nativeGpuSelected=false;
        binding.nativeMixedCoarseNodes=0;
        binding.nativeMixedBaseClusters=static_cast<std::uint32_t>(binding.nativeBaseClusters.size());
    }

    void PrepareNativeBaseRaster(const Scene& scene,std::uint64_t frameSerial){
        nativeGpuMaskDispatches_=0;nativeGpuMaskReuses_=0;
        if(!nativeBlackMeshStreamedBaseRasterV1_)return;
        HarvestRetiredNativeGpuFrontiers();
        for(auto& [owner,binding]:streamingBindings_){
            if(!binding.nativeBaseRaster||!binding.runtime)continue;
            binding.nativeBaseReady=false;binding.nativeGpuSelected=false;binding.nativeMaskInput={};
            if(nativeBlackMeshGpuResidentMaskRasterV1_&&nativeGpuFrontierDisabled_)
                ReleaseNativeGpuFrontier(binding);
            // A prior aborted encoder never published a fence. Discard its
            // prepared/recorded query before recording another frame.
            if(binding.nativeGpuQuery&&(!binding.nativeGpuQuery->fence||
               (nativeGpuFrontierDisabled_&&device->CompletedValue()>=binding.nativeGpuQuery->fence)))
                ReleaseNativeGpuFrontier(binding);
            const bool active=std::any_of(geometryBatches.begin(),geometryBatches.end(),[&](const auto& batch){
                return batch.sourceMesh==owner&&scene.IsBlackMeshLodEnabled(batch.entity)&&
                       batch.activeCpuMesh==batch.sourceMesh&&batch.activeMesh.vertices==batch.mesh.vertices;
            });
            if(!active){
                if(binding.nativeGpuQuery&&(binding.nativeGpuQuery->residentMask||
                   device->CompletedValue()>=binding.nativeGpuQuery->fence))ReleaseNativeGpuFrontier(binding);
                continue;
            }
            try{
                if(nativeBlackMeshCertifiedMixedRasterV1_)SelectNativeCertifiedMixed(scene,binding);
                else{
                    const bool selectRoot=NativeAdaptiveRootSelected(scene,binding);
                    if(selectRoot!=binding.nativeRootSelected){
                        binding.demandClusters=selectRoot?binding.pinnedFallbackClusters:binding.nativeBaseClusters;
                        binding.nativeRootSelected=selectRoot;
                    }
                }
                // The pinned roots and retained base are never evicted by the
                // mixed preview. Intermediate admissions are also retained.
                const auto& protectedPages=nativeBlackMeshCertifiedMixedRasterV1_?binding.nativeProtectedPages:binding.nativeBasePages;
                if(!binding.runtime->SetActivePages(protectedPages,frameSerial)){
                    if(binding.nativeGpuQuery&&binding.nativeGpuQuery->residentMask)ReleaseNativeGpuFrontier(binding);
                    ++binding.rendererFailureCount;continue;
                }
                for(auto page:protectedPages)if(!binding.runtime->IsPageReady(page))
                    (void)binding.runtime->RequestPage(page,frameSerial,false);
                binding.runtime->Pump(frameSerial);
                // The mask requires a complete permutation of current resident
                // page-local arguments. Missing pages leave the CPU path intact.
                if(nativeBlackMeshGpuResidentMaskRasterV1_&&!binding.nativeMaskInput.clusters.empty()&&
                   binding.nativeMixedLayout&&protectedPages.size()==binding.nativeMixedLayout->pages.size()){
                    const auto count=static_cast<std::uint32_t>(binding.nativeMaskInput.clusters.size());
                    std::vector<std::uint32_t> ids(count);
                    for(std::uint32_t i=0;i<count;++i)ids[i]=i;
                    std::vector<mesh::BlackMeshResidentDrawBatch> allPlan;
                    if(binding.runtime->BuildResidentDrawPlan(ids,frameSerial,allPlan)==mesh::BlackMeshDrawPlanResult::ready){
                        std::vector<mesh::CertifiedResidentGpuSlotV1> slots;slots.reserve(count);
                        bool valid=true;const bool normalMapped=owner->material->normalMap.width!=0;
                        for(const auto& page:allPlan){
                            const auto& streams=page.packedLayout.streams;
                            if(!page.packedBuffer||!page.normals||!page.texcoords0||(normalMapped&&!page.tangents)||
                               !streams[0].bytes||!streams[1].bytes||!streams[2].bytes||!streams[4].bytes||
                               (normalMapped&&!streams[3].bytes)||page.arguments.empty()||page.arguments.size()!=page.clusterIds.size()){
                                valid=false;break;
                            }
                            for(std::size_t i=0;i<page.arguments.size();++i){
                                const auto& arg=page.arguments[i];
                                slots.push_back({page.clusterIds[i],arg.indexCountPerInstance,arg.firstIndex,arg.vertexOffset});
                            }
                        }
                        if(valid){
                            const auto baseCount=static_cast<std::uint32_t>(binding.nativeBaseClusters.size());
                            // Query output encodes only exact page-local offsets, so
                            // acquire current physical page handles every frame, and
                            // compare the complete slot permutation and CPU input.
                            // A prior submitted mask can be read again in queue
                            // order; never mutate its buffers while in flight.
                            const auto* previous=binding.nativeGpuQuery.get();
                            const bool reuse=previous&&previous->recorded&&previous->fence&&previous->residentMask&&
                                previous->sceneKey==NativeGpuFrontierSceneKey(scene)&&
                                previous->input==binding.nativeMaskInput&&previous->maskBaseCount==baseCount&&
                                previous->maskSlots==slots;
                            if(!reuse){
                                ReleaseNativeGpuFrontier(binding);
                                PrepareNativeGpuFrontierQuery(binding,std::move(binding.nativeMaskInput),scene,slots,baseCount);
                            }
                            if(binding.nativeGpuQuery&&binding.nativeGpuQuery->residentMask){
                                if(reuse)++nativeGpuMaskReuses_;
                                binding.nativeBasePlan=std::move(allPlan);binding.nativeBaseReady=true;continue;
                            }
                        }
                    }
                }
                // No exact full-resident match: never use stale GPU args with a
                // CPU fallback plan, including residency or budget failure.
                if(binding.nativeGpuQuery&&binding.nativeGpuQuery->residentMask)ReleaseNativeGpuFrontier(binding);
                // Reacquire the resident handles from the current frame; do
                // not keep a cached handle valid merely because a page ID is
                // ready. Only the exact immutable indirect arguments persist.
                std::vector<mesh::BlackMeshResidentDrawBatch> plan;
                if(binding.runtime->BuildResidentDrawPlan(binding.demandClusters,frameSerial,plan)!=
                   mesh::BlackMeshDrawPlanResult::ready)continue;
                // Validate all page sidecars before any draw can be recorded.
                std::vector<rhi::DrawIndexedIndirectArgs> args;
                args.reserve(binding.demandClusters.size());
                const bool normalMapped=owner->material->normalMap.width!=0;
                for(const auto& page:plan){
                    if(!page.packedBuffer||!page.normals||!page.texcoords0||
                       (normalMapped&&!page.tangents)||page.arguments.empty()){
                        args.clear();break;
                    }
                    const auto& streams=page.packedLayout.streams;
                    if(!streams[0].bytes||!streams[1].bytes||!streams[2].bytes||
                       !streams[4].bytes||(normalMapped&&!streams[3].bytes)){
                        args.clear();break;
                    }
                    args.insert(args.end(),page.arguments.begin(),page.arguments.end());
                }
                if(args.size()!=binding.demandClusters.size())continue;
                auto& bufferOwner=binding.nativeMixedSelected?binding.nativeMixedArgs:
                    binding.nativeRootSelected?binding.nativeRootArgs:binding.nativeBaseArgs;
                auto& immutable=binding.nativeMixedSelected?binding.nativeMixedArguments:
                    binding.nativeRootSelected?binding.nativeRootArguments:binding.nativeBaseArguments;
                const bool same=bufferOwner&&args.size()==immutable.size()&&
                    std::memcmp(args.data(),immutable.data(),args.size()*sizeof(args[0]))==0;
                if(!same){
                    if(bufferOwner&&!binding.nativeMixedSelected){++binding.rendererFailureCount;continue;}
                    rhi::BufferDesc desc;
                    desc.sizeBytes=std::uint64_t(args.size())*sizeof(args[0]);
                    desc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::IndirectArgs)|
                               static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
                    desc.residency=rhi::MemoryResidency::DeviceLocal;
                    desc.debugName=L"BlackMeshNativeBaseIndirect";
                    const auto buffer=device->CreateBuffer(desc);
                    if(!buffer){++binding.rendererFailureCount;continue;}
                    if(!device->UpdateBuffer(buffer,0,args.data(),desc.sizeBytes)){
                        device->Destroy(buffer);++binding.rendererFailureCount;continue;
                    }
                    if(bufferOwner)device->Destroy(bufferOwner);
                    bufferOwner=buffer;
                    immutable=std::move(args);
                }
                binding.nativeBasePlan=std::move(plan);
                binding.nativeBaseReady=true;
            }catch(const std::bad_alloc&){
                if(binding.nativeGpuQuery&&binding.nativeGpuQuery->residentMask)ReleaseNativeGpuFrontier(binding);
                binding.nativeBaseReady=false;++binding.rendererFailureCount;
            }
        }
    }

    // The existing ordinary PBR material pipeline and per-entity constants
    // are already bound. Override ONLY the complete page geometry streams.
    bool DrawNativeBaseRaster(rhi::CommandListHandle commandList,const GeometryBatch& batch,const Scene& scene,
        bool normalMapped,bool& used,std::uint32_t& pages,std::uint32_t& clusters,
        std::uint32_t& roots,std::uint64_t& triangles,std::uint32_t& mixedEntities,
        std::uint32_t& mixedNodes,std::uint32_t& mixedLeaves,std::uint32_t& gpuEntities,
        std::uint32_t& maskEntities,std::uint32_t& maskSlots){
        used=false;
        if(!nativeBlackMeshStreamedBaseRasterV1_||!scene.IsBlackMeshLodEnabled(batch.entity)||
           batch.activeCpuMesh!=batch.sourceMesh||batch.activeMesh.vertices!=batch.mesh.vertices)return true;
        const auto found=streamingBindings_.find(batch.sourceMesh);
        if(found==streamingBindings_.end())return true;
        const auto& binding=found->second;
        if(binding.nativeGpuQuery&&binding.nativeGpuQuery->residentMask&&!binding.nativeGpuQuery->recorded)return true;
        const bool mask=binding.nativeGpuQuery&&binding.nativeGpuQuery->residentMask&&binding.nativeGpuQuery->recorded;
        const auto args=mask?binding.nativeGpuQuery->buffers[6]:binding.nativeMixedSelected?binding.nativeMixedArgs:
            binding.nativeRootSelected?binding.nativeRootArgs:binding.nativeBaseArgs;
        if(!binding.nativeBaseRaster||!binding.nativeBaseReady||!args)return true;
        if(!device->TransitionBuffer(commandList,args,rhi::BufferState::IndirectArgument))return false;
        std::uint64_t offset=0;
        for(const auto& page:binding.nativeBasePlan){
            const auto& stream=page.packedLayout.streams;
            if(!device->BindVertexBufferRangeV1(commandList,page.packedBuffer,stream[0].offset,stream[0].bytes,sizeof(MeshVertex))||
               !device->BindIndexBufferRangeV1(commandList,page.packedBuffer,stream[1].offset,stream[1].bytes)||
               !device->BindNormalBufferRangeV1(commandList,page.packedBuffer,stream[2].offset,stream[2].bytes,sizeof(MeshNormal))||
               !device->BindTexcoordBufferRangeV1(commandList,page.packedBuffer,stream[4].offset,stream[4].bytes,sizeof(MeshTexcoord))||
               (normalMapped&&!device->BindTangentBufferRangeV1(commandList,page.packedBuffer,stream[3].offset,stream[3].bytes,sizeof(MeshTangent)))||
               !device->DrawIndexedIndirect(commandList,args,offset,static_cast<std::uint32_t>(page.arguments.size()),
                                            sizeof(rhi::DrawIndexedIndirectArgs)))return false;
            offset+=std::uint64_t(page.arguments.size())*sizeof(rhi::DrawIndexedIndirectArgs);
            ++pages;
            if(mask)maskSlots+=static_cast<std::uint32_t>(page.arguments.size());
            else{clusters+=static_cast<std::uint32_t>(page.arguments.size());
                for(const auto& arg:page.arguments)triangles+=arg.indexCountPerInstance/3u;}
            ++gpuIndirectDrawCalls_;
            if(!mask)instancesSubmitted_+=static_cast<std::uint32_t>(page.arguments.size());
        }
        if(mask){++maskEntities;used=true;return true;}
        if(binding.nativeRootSelected)++roots;
        if(binding.nativeMixedSelected){
            ++mixedEntities;mixedNodes+=binding.nativeMixedCoarseNodes;mixedLeaves+=binding.nativeMixedBaseClusters;
        }
        if(binding.nativeGpuSelected)++gpuEntities;
        used=true;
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
        // Normally the last atlas owner erases its exact entry. Sweep any
        // expired weak records only at scene reconciliation, never per lookup.
        std::erase_if(sharedLodGeometryCache_, [](const auto& entry) {
            return entry.first.expired() || entry.second.expired();
        });
        auto entities = scene.Enumerate();
        if(editorHiddenScene_==scene.IdentityV1()&&!editorHiddenEntities_.empty())
            std::erase_if(entities,[&](const auto& e){return EditorIsHidden(scene,e.handle);});
        // Preflight the full-source fallback before creating any new GPU mesh.
        // This is a deliberate non-virtualized path until native atlas PBR is supported.
        std::uint32_t fallbackEntities=0;
        std::uint64_t fallbackTriangles=0;
        if(nativeHorizonProfile_)for(const auto& entity:entities){
            if(!scene.IsBlackMeshLodEnabled(entity.handle))continue;
            if(!nativeBlackMeshSourceTriangleBudget_)
                return Fail("Native Black Mesh LOD requires explicit source fallback budget until native atlas PBR is supported");
            const auto& owner=entity.instance.mesh;
            if(!owner||!owner->material||!owner->material->baseColor.width||
               owner->material->alphaMode!=horizon::AlphaModeV1::Opaque||
               owner->normals.empty()||owner->texcoords0.empty())
                return Fail("Native Black Mesh source fallback requires ordinary opaque textured PBR");
            const auto triangles=std::uint64_t(owner->indices.size()/3);
            if(triangles>nativeBlackMeshSourceTriangleBudget_-fallbackTriangles)
                return Fail("Native Black Mesh source triangle budget exceeded");
            fallbackTriangles+=triangles;++fallbackEntities;
        }
        std::vector<GeometryBatch> nextBatches;
        nextBatches.reserve(entities.size());
        std::vector<MeshCacheEntry> nextCache;
        nextCache.reserve(entities.size());
        std::vector<MeshGpu> createdMeshes;
        createdMeshes.reserve(entities.size());
        std::vector<MeshGpu> expiredExistingMeshes;
        expiredExistingMeshes.reserve(meshCache.size());
        std::array<OwnerMap,2> existingByRepresentation;
        std::array<OwnerMap,2> nextByRepresentation;
        std::map<std::shared_ptr<const MeshData>,std::shared_ptr<const mesh::ShadowSourceRangesV1>,
            std::owner_less<std::shared_ptr<const MeshData>>> sourceRanges;
        if(nativeBlackMeshShadowSourceRanges_||nativeOrdinaryShadowRangesV1_)for(const auto& old:geometryBatches)
            if(old.shadowSourceRanges)sourceRanges.emplace(old.sourceMesh,old.shadowSourceRanges);
        for (const auto& entry : meshCache) {
            if (auto owner = entry.owner.lock()) {
                auto& map=existingByRepresentation[entry.gpu.nativeRasterClusters?1:0];
                auto [existing, inserted] = map.emplace(std::move(owner), entry.gpu);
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
            const bool clusterRaster=nativeBlackMeshClusterRaster_&&scene.IsBlackMeshLodEnabled(entity.handle);
            auto& existingByOwner=existingByRepresentation[clusterRaster?1:0];
            auto& nextByOwner=nextByRepresentation[clusterRaster?1:0];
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
                    if(clusterRaster){
                        mesh::ClusteredMesh clusters;MeshData packed;
                        const auto built=mesh::BuildClusters(*owner,clusters);
                        if(!built||!mesh::PackNativeClusterRasterV1(*owner,clusters,packed)){
                            rollbackCreatedMeshes();return Fail("Native cluster raster requires exact lossless single-material PBR sidecars");
                        }
                        if(!CreateMeshGpu(packed,gpuMesh)){rollbackCreatedMeshes();return false;}
                        gpuMesh.nativeRasterClusters=static_cast<std::uint32_t>(clusters.clusters.size());
                        gpuMesh.nativeRasterVertices=static_cast<std::uint32_t>(packed.vertices.size());
                    }else if (!CreateMeshGpu(*owner, gpuMesh)) {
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
            if(!owner->vertices.empty()){
                const auto& p=owner->vertices.front().position;
                batch.boundsMinLocal=batch.boundsMaxLocal={p[0],p[1],p[2]};
                batch.boundsValid=true;
                for(const auto& vertex:owner->vertices){
                    const auto& v=vertex.position;
                    if(!std::isfinite(v[0])||!std::isfinite(v[1])||!std::isfinite(v[2])){
                        batch.boundsValid=false;break;
                    }
                    auto& lo=batch.boundsMinLocal;auto& hi=batch.boundsMaxLocal;
                    lo={ (std::min)(lo.x,v[0]),(std::min)(lo.y,v[1]),(std::min)(lo.z,v[2]) };
                    hi={ (std::max)(hi.x,v[0]),(std::max)(hi.y,v[1]),(std::max)(hi.z,v[2]) };
                }
                const auto& lo=batch.boundsMinLocal;const auto& hi=batch.boundsMaxLocal;
                batch.materialSortCenterLocal={lo.x*.5f+hi.x*.5f,lo.y*.5f+hi.y*.5f,lo.z*.5f+hi.z*.5f};
            }
            const bool ordinaryRanges=nativeOrdinaryShadowRangesV1_&&!scene.IsBlackMeshLodEnabled(entity.handle)&&owner->material&&owner->material->alphaMode==horizon::AlphaModeV1::Opaque&&owner->indices.size()>=12288;
            if(ordinaryRanges||(nativeBlackMeshShadowSourceRanges_&&scene.IsBlackMeshLodEnabled(entity.handle))){
                auto it=sourceRanges.find(owner);
                if(it==sourceRanges.end()){
                    auto ranges=std::make_shared<mesh::ShadowSourceRangesV1>();
                    if(!mesh::BuildShadowSourceRangesV1(*owner,ranges->ranges)||
                       ((nativeOrdinaryShadowRangesV1_||nativeBlackMeshShadowSourceHierarchy_)&&!mesh::BuildShadowSourceHierarchyV1(ranges->ranges,ranges->nodes))){
                        rollbackCreatedMeshes();return Fail("Native shadow source range construction failed");
                    }
                    it=sourceRanges.emplace(owner,std::move(ranges)).first;
                }
                batch.shadowSourceRanges=it->second;
            }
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
                if(owner->material->nativePackedTerrainPortableFilterV1&&nativeOpaqueMaterialAnisotropyV1_!=1){rollbackCreatedMeshes();return Fail("Portable packed filter requires hardware anisotropy 1x");}
                if(owner->material->nativePackedTerrainDetailV1&&(!nativeHorizonProfile_||!sunClipmap_||!nativeOpaqueMaterialMipFilteringV1_||!gpuMesh.tangents||batch.atlasDriven)){rollbackCreatedMeshes();return Fail("Packed terrain detail requires native mip-filtered normal-mapped clipmap draws");}
                if(owner->material->nativeThinGlassV1&&(!nativeHorizonProfile_||!nativeAtmosphereReflectionV1_||!nativePerspectiveMaterialViewV1_||batch.blackMeshLodEnabled||batch.atlasDriven)){rollbackCreatedMeshes();return Fail("Thin glass requires ordinary native perspective atmosphere-reflection draws");}
                if(nativeHorizonProfile_&&batch.materialAlphaMode!=horizon::AlphaModeV1::Opaque)
                    batch.shadowMaskCoverage=owner->material->nativeThinGlassV1?horizon::ShadowMaskCoverageV1::Empty:horizon::ClassifyShadowMaskCoverageV1(*owner->material);
                const bool blendMaterial=
                    batch.materialAlphaMode==horizon::AlphaModeV1::Blend;

                const auto materialAnisotropy=batch.materialAlphaMode==horizon::AlphaModeV1::Opaque?nativeOpaqueMaterialAnisotropyV1_:1u;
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
                            blendMaterial,materialAnisotropy);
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
                                blendMaterial,materialAnisotropy);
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
                                blendMaterial,materialAnisotropy);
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
                                blendMaterial,materialAnisotropy);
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
                if(blendMaterial&&(!batch.texturedMaterialReady||!blackHorizonClassicEnabled||
                    (!nativeHorizonProfile_&&scene.IsBlackMeshLodEnabled(entity.handle)))){
                    rollbackCreatedMeshes();
                    return Fail("Blended material requires the ordinary textured HDR material path");
                }
            }
            if (const auto preprocessed = preprocessedHierarchies_.find(owner);
                preprocessed != preprocessedHierarchies_.end())
                batch.preprocessedHierarchy = preprocessed->second;
            batch.blackMeshLodEnabled = !nativeHorizonProfile_&&scene.IsBlackMeshLodEnabled(entity.handle);
            batch.world = entity.instance.world;

            // Preserve expensive Black-Mesh state across unrelated structural
            // scene edits. ReconcileScene rebuilds the batch vector whenever
            // entities are added/removed or LOD flags change; an unchanged
            // entity with the same mesh owner must not rebuild its CPU
            // hierarchy and GPU atlas just because a neighbor disappeared.
            if (renderedSceneIdentity_ == scene.IdentityV1() && batch.blackMeshLodEnabled &&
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
        for(unsigned variant=0;variant<2;++variant)for (const auto& [owner, gpu] : existingByRepresentation[variant]) {
            const auto& next=nextByRepresentation[variant];
            if (next.find(owner) == next.end()) {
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
        // This reconcile is a complete snapshot for this renderer only.
        // Leave the Scene and other observers' transform histories untouched.
        instanceRingInitialized_.fill(false);
        for (auto& dirtyMask : instanceRingDirtyMasks_) dirtyMask.assign(scene.SlotCapacity(), 0);
        instanceRingStructureRevisions_.fill(0);
        instanceRingMeshRevisions_.fill(0);
        instanceRingTransformRevisions_.fill(0);
        instanceRingViewRevisions_.fill(0);
        viewProjectionRevision_ = 0;
        instanceBufferDirty_ = true;
        instanceFullUploadNeeded_ = true;
        renderedSceneIdentity_ = scene.IdentityV1();
        renderedSceneLiveCount_=scene.Size();
        renderedEditorHiddenRevision_=editorHiddenRevision_;
        renderedSceneRevision = scene.Revision();
        renderedStructureRevision = scene.StructureRevision();
        renderedMeshRevision = scene.MeshRevision();
        renderedLodRevision = scene.LodRevision();
        renderedLightingRevision = scene.LightingRevision();
        renderedAtmosphereRevision = scene.AtmosphereRevision();
        renderedWeatherRevision_ = scene.WeatherRevision();
        renderedBakedSkyRevision_ = scene.BakedSkyRevisionV1();
        ++renderGeometryRevision_;
        renderedTransformRevision = scene.TransformRevision();
        nativeBlackMeshSourceFallbackEntities_=fallbackEntities;
        nativeBlackMeshSourceFallbackTriangles_=fallbackTriangles;
        return true;
    }

    bool RefreshTransforms(const Scene& scene) {
        ++transformRefreshes_;
        if (scene.IdentityV1() != renderedSceneIdentity_ ||
            scene.StructureRevision() != renderedStructureRevision ||
            scene.MeshRevision() != renderedMeshRevision ||
            scene.LodRevision() != renderedLodRevision ||
            scene.Size() != renderedSceneLiveCount_)
            return Fail("Transform-only refresh invalidated by scene structure or mesh change");
        // Every renderer advances its own revision cursor. A recent observer
        // touches only mutated slot indices; a lagging observer gets a complete
        // per-slot catch-up. Do not clear the Scene's legacy dirty list.
        // Failure leaves this cursor unchanged so the exact changes can retry.
        if (!scene.GetTransformChangesSince(renderedSceneIdentity_,
                                             renderedTransformRevision,dirtyEntityScratch_))
            return Fail("Transform-only refresh has an invalid scene revision cursor");
        if (!dirtyEntityScratch_.empty()) instanceBufferDirty_ = true;
        for (const std::uint32_t entityIdx : dirtyEntityScratch_) {
            if (entityIdx >= entityToBatch_.size() || entityToBatch_[entityIdx] == UINT32_MAX){
                if(EditorHiddenSlot(scene,entityIdx))continue;
                return Fail("Transform-only refresh found an unmapped live slot");
            }
            for (auto& dirtyMask : instanceRingDirtyMasks_) {
                if (entityIdx < dirtyMask.size()) dirtyMask[entityIdx] = 1;
            }
            const std::uint32_t batchIdx = entityToBatch_[entityIdx];
            if (batchIdx >= geometryBatches.size())
                return Fail("Transform-only refresh found an invalid batch mapping");
            auto& batch = geometryBatches[batchIdx];
            if (batch.entity.index != entityIdx || !scene.GetTransform(batch.entity, batch.world))
                return Fail("Transform-only refresh found a stale entity handle");
        }
        const bool geometryTransformChanged=!dirtyEntityScratch_.empty();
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
        for (rhi::BufferHandle limits : gpuDrivenScene.hierarchyDispatchLimits)
            if (limits) device->Destroy(limits);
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

    bool ShouldUseAdaptiveGeometryDirect() const {
        if(!adaptiveGeometrySubmission_||sharedInstanceGeometry_||gpuDrivenScene.sharedInstances||
            geometryBatches.empty()||geometryBatches.size()>512||!streamingBindings_.empty()||
            blackMeshVisibilityFeedbackEnabled||ValidateGpuLodEveryCameraChange())return false;
        constexpr std::uint64_t triangleLimit=110592;
        std::uint64_t triangles=0;
        for(const auto& batch:geometryBatches){
            if(batch.blackMeshLodEnabled||batch.atlasDriven||batch.preprocessedHierarchy||!batch.activeCpuMesh)
                return false;
            const auto count=static_cast<std::uint64_t>(batch.activeCpuMesh->indices.size()/3);
            if(count>(std::numeric_limits<std::uint64_t>::max)()-triangles)return false;
            triangles+=count;
        }
        if(!triangles)return false;
        if(geometryBatches.size()<=256&&triangles<=triangleLimit)return true;
        // Limit the extended policy to the measured ordinary-mesh workload.
        if(triangles>393216)return false;
        for(const auto& batch:geometryBatches)
            if(batch.activeCpuMesh->indices.size()/3>768)return false;
        if(geometryBatches.size()<384)return true;
        const auto viewProjection=render::SceneViewProjection(device->Api(),view,projection);
        std::uint64_t visibleTriangles=0;
        for(const auto& batch:geometryBatches){
            const auto count=static_cast<std::uint64_t>(batch.activeCpuMesh->indices.size()/3);
            const bool definitelyOutside=batch.boundsValid&&
                render::OutsideSceneClipBoundsV1(batch.boundsMinLocal,batch.boundsMaxLocal,
                    math::Multiply(batch.world,viewProjection));
            if(!definitelyOutside)visibleTriangles+=count;
        }
        const long double visibleRatio=static_cast<long double>(visibleTriangles)/static_cast<long double>(triangles);
        // Hysteresis prevents camera jitter near the crossover from flipping paths every frame.
        return gpuDrivenScene.adaptiveDirect?visibleRatio>0.035L:visibleRatio>0.045L;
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
        // BEP008: homogeneous ordinary instances use the existing shared
        // mesh cache and hardware instance stream, not a merged world mesh.
        // No LOD/streaming/material or visibility-feedback path is replaced.
        if(sharedInstanceGeometry_&&!blackHorizonClassicEnabled&&geometryBatches.size()>=4&&
            geometryBatches.size()<=65536&&streamingBindings_.empty()&&!blackMeshVisibilityFeedbackEnabled&&
            !ValidateGpuLodEveryCameraChange()&&device->SupportsInstanceStream()&&
            device->SupportsBufferUpdates()&&device->SupportsCompletionWait()&&
            rhi::HasFeature(rhi::TierFeatures(device->CapabilityTier()),rhi::Feature::Instancing)){
            const auto& first=geometryBatches.front();
            const auto owner=first.sourceMesh;
            bool eligible=owner&&first.activeMesh.vertices&&first.activeMesh.indices;
            for(const auto& b:geometryBatches){
                if(!eligible||b.blackMeshLodEnabled||b.atlasDriven||b.preprocessedHierarchy||
                    b.activeCpuMesh!=owner||b.sourceMesh!=owner||b.activeMesh.vertices!=first.activeMesh.vertices||
                    b.activeMesh.indices!=first.activeMesh.indices){eligible=false;break;}
            }
            if(eligible){
                if(sharedInstanceOwner_!=owner){
                    sharedInstanceMin_.fill((std::numeric_limits<float>::max)());
                    sharedInstanceMax_.fill((std::numeric_limits<float>::lowest)());
                    for(const auto& v:owner->vertices)for(unsigned a=0;a<3;++a){
                        sharedInstanceMin_[a]=(std::min)(sharedInstanceMin_[a],v.position[a]);
                        sharedInstanceMax_[a]=(std::max)(sharedInstanceMax_[a],v.position[a]);
                    }
                    sharedInstanceOwner_=owner;
                }
                sharedInstanceBytes_=owner->vertices.size()*sizeof(MeshVertex)+owner->indices.size()*sizeof(std::uint32_t);
                sharedInstanceExpandedBytes_=sharedInstanceBytes_*geometryBatches.size();
                gpuDrivenScene.sceneRevision=scene.Revision();
                gpuDrivenScene.geometryRevision=renderGeometryRevision_;
                gpuDrivenScene.sharedInstances=true;
                return true;
            }
        }
        sharedInstanceOwner_.reset();
        sharedInstanceBytes_=sharedInstanceExpandedBytes_=0;
        // Keep the initial GPU-scene build consistent with the per-frame camera policy.
        if(ShouldUseAdaptiveGeometryDirect()){
            gpuDrivenScene.sceneRevision=scene.Revision();
            gpuDrivenScene.geometryRevision=renderGeometryRevision_;
            gpuDrivenScene.adaptiveDirect=true;
            return true;
        }
        std::uint32_t hierarchyFanout = 4;
        const std::string configuredFanout = EnvAnsi("BLACK_ENGINE_GPU_CULLING_FANOUT");
        if (configuredFanout.size() >= 16)
            return Fail("BLACK_ENGINE_GPU_CULLING_FANOUT exceeds the supported input length");
        if (!configuredFanout.empty()) {
            char* end = nullptr;
            const unsigned long parsed = std::strtoul(configuredFanout.c_str(), &end, 10);
            if (end == configuredFanout.c_str() || *end != 0 || parsed < 2 || parsed > 16)
                return Fail("BLACK_ENGINE_GPU_CULLING_FANOUT must be an integer from 2 through 16");
            hierarchyFanout = static_cast<std::uint32_t>(parsed);
        }
        MeshData worldMesh;
        // Preflight exact totals once, instead of reallocating at every instance.
        if(fastGeometryBuild_){
            std::size_t vertices=0,indices=0;
            for(const auto& batch:geometryBatches){
                if(batch.atlasDriven||!batch.activeCpuMesh)continue;
                const auto& m=*batch.activeCpuMesh;
                if(m.vertices.size()>UINT32_MAX-vertices||m.indices.size()>UINT32_MAX-indices)
                    return Fail("Black-Mesh GPU scene exceeds the 32-bit geometry address limit");
                vertices+=m.vertices.size();indices+=m.indices.size();
            }
            worldMesh.vertices.reserve(vertices);worldMesh.indices.reserve(indices);
        }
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
            if(!source.vertices.empty()){
                mesh::MeshTransformV1 transform;
                if(!mesh::MeshTransformV1::FromMat4(batch.world,transform)||
                   !mesh::TransformMeshVerticesV1Append(source,transform,worldMesh.vertices)){
                    return Fail("Black-Mesh GPU scene contains a non-finite vertex transform");
                }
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
        options.fastMortonBuilder=fastGeometryBuild_;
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
            for (rhi::BufferHandle limits : next.hierarchyDispatchLimits)
                if (limits) device->Destroy(limits);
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
        if (!CreateMeshGpu(clusterMesh, next.mesh,sparseGeometryRefit_)) {
            destroyNext();
            return false;
        }

        // Counts reserve bit 31 for GPU overflow/invalid-state poison.
        if (clustered.clusters.empty() || clustered.clusters.size() >= 0x80000000ull ||
            hierarchy.nodes.size() >= 0x80000000ull || hierarchy.children.size() >= 0x80000000ull)
            return failNext("Black-Mesh hierarchy exceeds bounded GPU reference capacity");
        std::vector<std::uint32_t> clusterParents(clustered.clusters.size(), UINT32_MAX);
        std::vector<std::uint32_t> nodeParents(hierarchy.nodes.size(), UINT32_MAX);
        for (std::uint32_t nodeIndex = 0; nodeIndex < hierarchy.nodes.size(); ++nodeIndex) {
            const mesh::HierarchyNode& node = hierarchy.nodes[nodeIndex];
            if (node.childCount < 2u || node.childCount > hierarchy.fanout ||
                static_cast<std::uint64_t>(node.firstChild) + node.childCount > hierarchy.children.size())
                return failNext("Black-Mesh hierarchy node child range is invalid");
            for (std::uint32_t childIndex = 0; childIndex < node.childCount; ++childIndex) {
                const mesh::HierarchyChild child = hierarchy.children[node.firstChild + childIndex];
                if (child.kind == mesh::HierarchyChildKind::cluster) {
                    if (child.index >= clusterParents.size() || clusterParents[child.index] != UINT32_MAX)
                        return failNext("Black-Mesh hierarchy contains an invalid or duplicate leaf parent");
                    clusterParents[child.index] = nodeIndex;
                } else if (child.kind == mesh::HierarchyChildKind::node) {
                    if (child.index >= nodeParents.size() || nodeParents[child.index] != UINT32_MAX)
                        return failNext("Black-Mesh hierarchy contains an invalid or duplicate node parent");
                    nodeParents[child.index] = nodeIndex;
                } else return failNext("Black-Mesh hierarchy contains an invalid child kind");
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
        if (hierarchyChildRefs.size() != hierarchy.children.size())
            return failNext("Black-Mesh hierarchy contains unused child references");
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
        // One immutable descriptor per depth avoids a CPU update between
        // dispatches and works with D3D12 root SRVs (no GetDimensions).
        next.hierarchyDispatchLimits.reserve(hierarchyLevelRanges.size());
        for (std::size_t level = 0; level < hierarchyLevelRanges.size(); ++level) {
            const auto& current = hierarchyLevelRanges[level];
            const bool hasNext = level + 1 < hierarchyLevelRanges.size();
            const std::array<std::uint32_t, 8> limits{
                current.first, current.count,
                hasNext ? hierarchyLevelRanges[level + 1].first : nodeCount,
                hasNext ? hierarchyLevelRanges[level + 1].count : 0u,
                nodeCount, static_cast<std::uint32_t>(hierarchyChildRefs.size()),
                clusterCount, hierarchy.fanout};
            rhi::BufferHandle buffer{};
            if (!createStorage(buffer, sizeof(limits), limits.data(), storageUpload))
                return failNext(device->LastError());
            next.hierarchyDispatchLimits.push_back(buffer);
        }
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
        if(incrementalGeometryRefit_&&!anyAtlasBatch&&streamingBindings_.empty()&&
            !blackMeshVisibilityFeedbackEnabled&&!ValidateGpuLodEveryCameraChange()){
            bool eligible=true;std::uint64_t offset=0;
            for(const auto& batch:geometryBatches){
                if(batch.blackMeshLodEnabled||!batch.activeCpuMesh){eligible=false;break;}
                next.refitOffsets.push_back(static_cast<std::uint32_t>(offset));
                next.refitWorlds.push_back(batch.world);
                offset+=batch.activeCpuMesh->vertices.size();
            }
            if(eligible&&offset==worldMesh.vertices.size()&&
                mesh::BuildClusterRefitIndexV1(worldMesh,clustered,hierarchy,next.refitIndex)){
                next.refitSource.vertices=std::move(worldMesh.vertices);
                next.refitNodeRemap=std::move(nodeRemap);
                next.refitClusterInputs=std::move(clusterInputs);
                next.refitHierarchyInputs=std::move(hierarchyInputs);
                next.refitStructure=scene.StructureRevision();next.refitMesh=scene.MeshRevision();next.refitLod=scene.LodRevision();
                next.refitReady=true;
                next.sparseRefit=sparseGeometryRefit_&&device->SupportsCompletionWait();
            }
        }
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

    bool TryRefitGpuDrivenScene(const Scene& scene) {
        auto& g=gpuDrivenScene;
        if(!incrementalGeometryRefit_||!g.refitReady||!g.ready||
            scene.StructureRevision()!=g.refitStructure||scene.MeshRevision()!=g.refitMesh||scene.LodRevision()!=g.refitLod||
            geometryBatches.size()!=g.refitWorlds.size()||!streamingBindings_.empty()||
            blackMeshVisibilityFeedbackEnabled||ValidateGpuLodEveryCameraChange())return false;
        // The original CPU world positions are regenerated from local
        // geometry and absolute transforms, never by accumulating deltas.
        std::vector<std::uint32_t> dirty;
        for(std::size_t i=0;i<geometryBatches.size();++i){
            const auto& batch=geometryBatches[i];
            if(batch.atlasDriven||batch.blackMeshLodEnabled||!batch.activeCpuMesh)return false;
            if(batch.world.values==g.refitWorlds[i].values)continue;
            const auto& src=batch.activeCpuMesh->vertices;
            const auto base=g.refitOffsets[i];
            if(std::uint64_t(base)+src.size()>g.refitSource.vertices.size())return false;
            if(src.empty())continue;
            mesh::MeshTransformV1 transform;
            if(!mesh::MeshTransformV1::FromMat4(batch.world,transform)||
               !mesh::TransformMeshVerticesV1(*batch.activeCpuMesh,transform,
                   std::span<MeshVertex>(g.refitSource.vertices).subspan(base,src.size()),
                   static_cast<std::uint32_t>(base),&dirty,false))return false;
        }
        if(dirty.empty())return false;
        mesh::ClusterRefitStatsV1 stats{};
        if(!mesh::RefitClusterPositionsV1(g.refitSource,g.refitIndex,dirty,g.clustered,g.hierarchy,stats))return false;
        if(g.sparseRefit){
            const bool ordered=orderedGeometryRefit_&&device->SupportsOrderedBufferUpdatesV1();
            const auto start=std::chrono::steady_clock::now();
            if(!ordered&&g.lastUseFence&&device->CompletedValue()<g.lastUseFence&&
                !device->WaitForValue(g.lastUseFence)){
                refitUploadFailed_=true;g.refitReady=false;return Fail(device->LastError());
            }
            geometryRefitWaitNs_=ordered?0:std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now()-start).count();
            struct Range{std::uint64_t first,count;};
            std::vector<Range> vertices,clusters,nodes;
            const auto append=[](std::vector<Range>& ranges,std::uint64_t first,std::uint64_t count){
                if(!ranges.empty()&&ranges.back().first+ranges.back().count==first)ranges.back().count+=count;
                else ranges.push_back({first,count});
            };
            for(auto i:stats.clusterIds){
                const auto& c=g.clustered.clusters[i];
                append(vertices,c.vertexOffset,c.vertexCount);append(clusters,i,1);
                for(int a=0;a<3;++a){
                    g.refitClusterInputs[i].boundsMin[a]=c.bounds.min[a];
                    g.refitClusterInputs[i].boundsMax[a]=c.bounds.max[a];
                }
            }
            std::vector<std::uint32_t> packed;
            packed.reserve(stats.nodeIds.size());
            for(auto i:stats.nodeIds){
                const auto j=g.refitNodeRemap[i];packed.push_back(j);
                for(int a=0;a<3;++a){
                    g.refitHierarchyInputs[j].boundsMin[a]=g.hierarchy.nodes[i].bounds.min[a];
                    g.refitHierarchyInputs[j].boundsMax[a]=g.hierarchy.nodes[i].bounds.max[a];
                }
            }
            std::sort(packed.begin(),packed.end());
            for(auto i:packed)append(nodes,i,1);
            std::vector<rhi::IDevice::OrderedBufferUpdateV1> updates;
            const auto upload=[&](rhi::BufferHandle target,const auto& data,const std::vector<Range>& ranges){
                for(auto r:ranges){
                    const auto stride=sizeof(data[0]);
                    const std::uint64_t bytes=r.count*stride;
                    if(ordered)updates.push_back({target,r.first*stride,data.data()+r.first,bytes});
                    else if(!device->UpdateBuffer(target,r.first*stride,data.data()+r.first,bytes))return false;
                    geometryRefitUploadBytes_+=bytes;++geometryRefitRanges_;
                }
                return true;
            };
            if(!upload(g.mesh.vertices,g.clustered.vertices,vertices)||
                !upload(g.clusterBuffer,g.refitClusterInputs,clusters)||
                !upload(g.hierarchyBuffer,g.refitHierarchyInputs,nodes)||
                (ordered&&!device->QueueOrderedBufferUpdatesV1(updates.data(),updates.size()))){
                // Do not submit a partially patched frame.
                refitUploadFailed_=true;g.refitReady=false;return Fail(device->LastError());
            }
            for(std::size_t i=0;i<geometryBatches.size();++i)g.refitWorlds[i]=geometryBatches[i].world;
            g.sceneRevision=scene.Revision();g.geometryRevision=renderGeometryRevision_;
            geometryRefitOrderedActive_=ordered;
            ++geometryRefitCount_;geometryRefitClusters_=stats.dirtyClusters;geometryRefitNodes_=stats.dirtyNodes;
            return true;
        }
        // Publish fresh vertex and bounds buffers as a group. Keep immutable
        // indices, packed child references, frontier and argument allocations.
        // Old buffers use the same deferred retirement mechanism as rebuild.
        for(std::size_t i=0;i<g.clustered.clusters.size();++i)
            for(int a=0;a<3;++a){
                g.refitClusterInputs[i].boundsMin[a]=g.clustered.clusters[i].bounds.min[a];
                g.refitClusterInputs[i].boundsMax[a]=g.clustered.clusters[i].bounds.max[a];
            }
        for(std::size_t i=0;i<g.hierarchy.nodes.size();++i)
            for(int a=0;a<3;++a){
                auto& dst=g.refitHierarchyInputs[g.refitNodeRemap[i]];
                dst.boundsMin[a]=g.hierarchy.nodes[i].bounds.min[a];dst.boundsMax[a]=g.hierarchy.nodes[i].bounds.max[a];
            }
        const auto make=[&](const void* data,std::uint64_t bytes,std::uint16_t usage){
            rhi::BufferDesc d{};d.sizeBytes=bytes;d.usage=usage;d.residency=rhi::MemoryResidency::DeviceLocal;
            d.initialData=data;return device->CreateBuffer(d);
        };
        const auto storage=static_cast<std::uint16_t>(rhi::BufferUsage::Storage)|
            static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
        auto v=make(g.clustered.vertices.data(),g.clustered.vertices.size()*sizeof(MeshVertex),
            static_cast<std::uint16_t>(rhi::BufferUsage::Vertex));
        auto c=make(g.refitClusterInputs.data(),g.refitClusterInputs.size()*sizeof(GpuClusterCullInput),storage);
        auto n=g.refitHierarchyInputs.empty()?rhi::BufferHandle{}:
            make(g.refitHierarchyInputs.data(),g.refitHierarchyInputs.size()*sizeof(GpuHierarchyNodeInput),storage);
        if(!v||!c||(!g.refitHierarchyInputs.empty()&&!n)){
            if(v)device->Destroy(v);if(c)device->Destroy(c);if(n)device->Destroy(n);
            return false; // caller rebuilds from authoritative scene
        }
        device->Destroy(g.mesh.vertices);g.mesh.vertices=v;
        device->Destroy(g.clusterBuffer);g.clusterBuffer=c;
        if(n){device->Destroy(g.hierarchyBuffer);g.hierarchyBuffer=n;}
        for(std::size_t i=0;i<geometryBatches.size();++i)g.refitWorlds[i]=geometryBatches[i].world;
        g.sceneRevision=scene.Revision();g.geometryRevision=renderGeometryRevision_;
        ++geometryRefitCount_;
        geometryRefitClusters_=stats.dirtyClusters;geometryRefitNodes_=stats.dirtyNodes;
        geometryRefitUploadBytes_=g.clustered.vertices.size()*sizeof(MeshVertex)+
            g.refitClusterInputs.size()*sizeof(GpuClusterCullInput)+g.refitHierarchyInputs.size()*sizeof(GpuHierarchyNodeInput);
        return true;
    }

    skin_scene_gpu::Binding* FindGpuSkin(EntityHandle entity) const noexcept {
        if(!gpuSkinFrame_)return nullptr;
        for(const auto& b:gpuSkinBindings_)
            if(b->entityIndex==entity.index&&b->entityGeneration==entity.generation)return b.get();
        return nullptr;
    }
    bool GpuSkinProfileSupported() const noexcept {
        return streamedSkins_.empty()&&nativeHorizonProfile_&&blackHorizonClassicEnabled&&!gpuDrivenSupported&&
            !temporalResolveEnabled_&&!aerialCacheEnabled_&&!giFloorMaterial_&&giSurfaceGroups_.empty()&&
            giWorldField_.empty()&&giLiveSnapshot_.empty()&&!giRegionEnabled_&&
            !nativeBlackMeshClusterRaster_&&!nativeBlackMeshShadowSourceRanges_&&
            !nativeOrdinaryShadowRangesV1_&&!pointShadowRanges_&&!pointShadowSelectiveFaces_&&
            !nativeBakedVertexOcclusionV1_&&streamingBindings_.empty()&&!offscreenReplay_;
    }
    bool GpuSkinSceneOwnerValid(const Scene& scene,EntityHandle entity) const {
        math::Mat4 world;
        return scene.IsAlive(entity)&&!scene.IsBlackMeshLodEnabled(entity)&&
            scene.GetTransform(entity,world)&&world.values==math::Identity().values;
    }
    bool BindGpuSkinMeshV1(const Scene& scene,EntityHandle entity,std::size_t jointCount,
                           std::span<const SkinGpuMorphTargetViewV1> views) {
        if(!initialized||gpuSkinPoisoned_||!GpuSkinProfileSupported()||!GpuSkinSceneOwnerValid(scene,entity))
            return Fail("GPU Scene skin requires ordinary native PBR and identity non-LOD entity");
        try {
            auto owner=scene.GetMesh(entity);
            if(!owner)return Fail("GPU Scene skin owner missing");
            std::size_t n=0,j=0,m=0,indices=0;
            for(const auto& b:gpuSkinBindings_) {
                // A reused slot must retire its previous generation first.
                if(b->sceneId!=scene.IdentityV1()||b->entityIndex==entity.index)
                    return Fail("GPU Scene skin duplicate/stale slot or different scene binding; unbind first");
                n+=b->count;j+=b->joints;m+=b->morphWords;indices+=b->owner->indices.size();
            }
            if(gpuSkinBindings_.size()>=skin_scene_gpu::kMaxSceneBindings||
               owner->vertices.size()>kSkinGpuMaxVerticesV1||views.size()>64||
               owner->vertices.size()>skin_scene_gpu::kMaxSceneVertices-n||
               jointCount>skin_scene_gpu::kMaxSceneJoints-j||
               owner->indices.size()>skin_scene_gpu::kMaxSceneIndices-indices||
               owner->vertices.size()*views.size()*9u>skin_scene_gpu::kMaxMorphWords-m)
                return Fail("GPU Scene skin resource budget exceeded");
            if(!gpuSkinPipeline_) {
                auto p=std::make_unique<skin_scene_gpu::Pipeline>(*device);
                if(!p->Create(lastError))return false;
                gpuSkinPipeline_=std::move(p);
            }
            auto b=std::make_unique<skin_scene_gpu::Binding>(*device);
            if(!b->Create(owner,jointCount,views,lastError))return false;
            b->sceneId=scene.IdentityV1();b->entityIndex=entity.index;b->entityGeneration=entity.generation;
            gpuSkinBindings_.push_back(std::move(b));
            lastError.clear();return true;
        }catch(const std::exception&){return Fail("GPU Scene skin binding exception");}
    }
    bool WaitGpuSkinRetirement() {
        // Wait only on explicit retirement, not normal animation rendering.
        if(gpuSkinFrame_)return Fail("Cannot retire GPU skin bindings during a frame");
        if(gpuSkinLastFence_&&device&&!device->WaitForValue(gpuSkinLastFence_)){
            gpuSkinPoisoned_=true;return Fail("GPU Scene skin retire fence failed");
        }
        return true;
    }
    void InvalidateGpuSkinGeometry() noexcept {
        ++renderGeometryRevision_;
        sunClipmapValid_=sunShadowCacheValid_=pointShadowValid_=false;
        sunClipmapTileHistory_={};sunClipmapCommittedClearTile_=false;
    }
    std::uint64_t GpuSkinResidentBytesV1() const noexcept {
        std::uint64_t total=0;
        for(const auto& b:gpuSkinBindings_)total+=b->ResidentBytes();
        return total;
    }
    bool UnbindGpuSkinMeshV1(const Scene& scene,EntityHandle entity) {
        const auto it=std::find_if(gpuSkinBindings_.begin(),gpuSkinBindings_.end(),
            [&](const auto& b){return b->sceneId==scene.IdentityV1()&&
                b->entityIndex==entity.index&&b->entityGeneration==entity.generation;});
        if(it==gpuSkinBindings_.end())return Fail("GPU Scene skin unbind handle/scene not registered");
        if(!WaitGpuSkinRetirement())return false;
        for(auto& batch:geometryBatches)if(batch.entity==entity)batch.activeMesh=batch.mesh;
        gpuSkinBindings_.erase(it);
        if(gpuSkinBindings_.empty())gpuSkinLastFence_=0;
        InvalidateGpuSkinGeometry();lastError.clear();return true;
    }
    void ClearGpuSkinBindingsV1() {
        if(gpuSkinBindings_.empty()||!WaitGpuSkinRetirement())return;
        for(auto& batch:geometryBatches)
            for(const auto& b:gpuSkinBindings_)
                if(batch.entity.index==b->entityIndex&&batch.entity.generation==b->entityGeneration)
                    batch.activeMesh=batch.mesh;
        gpuSkinBindings_.clear();gpuSkinLastFence_=0;
        InvalidateGpuSkinGeometry();lastError.clear();
    }
    bool ApplyGpuSkinBuffers() {
        if(!gpuSkinFrame_)return true;
        std::size_t matched=0;
        for(auto& batch:geometryBatches)if(auto* b=FindGpuSkin(batch.entity)) {
            if(batch.sourceMesh!=b->owner||!batch.texturedMaterialReady||batch.blackMeshLodEnabled||
               batch.atlasDriven||batch.shadowSourceRanges)
                return Fail("GPU Scene skin batch incompatible with native PBR");
            batch.activeMesh=batch.mesh;
            batch.activeMesh.vertices=b->vertices;batch.activeMesh.normals=b->normals;
            if(batch.mesh.tangents)batch.activeMesh.tangents=b->tangents;
            ++matched;
        }
        return matched==gpuSkinBindings_.size()||Fail("GPU Scene skin draw binding missing");
    }
    bool RenderGpuSkinV1(const Scene& scene,std::span<const SceneGpuSkinPoseV1> poses,bool verify) {
        if(gpuSkinPoisoned_||gpuSkinFrame_||gpuSkinBindings_.empty()||
           poses.size()!=gpuSkinBindings_.size()||!GpuSkinProfileSupported())
            return Fail("GPU Scene skin frame incompatible or missing poses");
        try {
            std::vector<skin_scene_gpu::Prepared> staged(gpuSkinBindings_.size());
            std::vector<bool> matched(gpuSkinBindings_.size(),false);
            for(const auto& pose:poses) {
                std::size_t i=0;
                for(;i<gpuSkinBindings_.size();++i)
                    if(gpuSkinBindings_[i]->entityIndex==pose.entity.index&&
                       gpuSkinBindings_[i]->entityGeneration==pose.entity.generation)break;
                if(i==gpuSkinBindings_.size()||matched[i])return Fail("GPU Scene skin duplicate/stale pose entity");
                auto& b=*gpuSkinBindings_[i];
                if(b.sceneId!=scene.IdentityV1()||scene.GetMesh(pose.entity)!=b.owner||
                   !GpuSkinSceneOwnerValid(scene,pose.entity))
                    return Fail("GPU Scene skin owner, scene, or transform changed; clear/rebind");
                if(!b.Prepare(pose.palette,pose.morphWeights,staged[i],lastError))return false;
                matched[i]=true;
            }
            if(verify)for(auto& b:gpuSkinBindings_)if(!b->EnsureVerification(lastError))return false;
            for(std::size_t i=0;i<staged.size();++i)gpuSkinBindings_[i]->pending=std::move(staged[i]);
            gpuSkinFrame_=true;gpuSkinVerify_=verify;gpuSkinStatusRejected_=false;
            // Pose changes invalidate all depth-dependent shadow caches. This
            // conservative first path redraws rather than risking stale pages.
            InvalidateGpuSkinGeometry();
            const bool ok=Render(scene);
            gpuSkinFrame_=gpuSkinVerify_=false;
            if(!ok&&!gpuSkinStatusRejected_)gpuSkinPoisoned_=true;
            return ok;
        }catch(const std::exception&){
            gpuSkinFrame_=gpuSkinVerify_=false;gpuSkinPoisoned_=true;
            return Fail("GPU Scene skin rendering exception");
        }
    }
    bool StreamedSkinProfileSupported() const noexcept {
        return initialized&&device&&!encoderRecoveryRequired_&&!nativeHorizonProfile_&&
            !blackHorizonClassicEnabled&&!offscreenReplay_&&
            gpuSkinBindings_.empty()&&streamingBindings_.empty()&&
            (device->Api()==rhi::Api::Vulkan||
             (device->Api()==rhi::Api::Direct3D&&d3dGeneration.major==12))&&
            device->SupportsCompute()&&device->SupportsCompletionWait()&&
            device->SupportsVertexIndexBufferRangesV1();
    }
    bool StreamedSkinOwnerValid(const Scene& scene,EntityHandle entity) const {
        return scene.IsAlive(entity)&&scene.IsBlackMeshLodEnabled(entity);
    }
    bool BindGpuStreamedSkinMeshV1(const Scene& scene,EntityHandle entity,
        const std::wstring& path,std::uint64_t cpuBudget,std::uint64_t gpuBudget) {
        if(!StreamedSkinProfileSupported()||!StreamedSkinOwnerValid(scene,entity)||
           !cpuBudget||!gpuBudget||path.empty()||
           streamedSkins_.size()>=Renderer::kMaxStreamedSkinBindingsV1)
            return Fail("Streamed skin requires a bounded LOD Scene registration and flat native renderer");
        std::uint64_t totalCpu=cpuBudget,totalGpu=gpuBudget;
        for(const auto& registered:streamedSkins_) {
            if(registered->sceneId!=scene.IdentityV1()||registered->entity.index==entity.index)
                return Fail("Streamed skin duplicate/stale slot or different Scene; retire registration first");
            if(registered->cpuBudget>UINT64_MAX-totalCpu||registered->gpuBudget>UINT64_MAX-totalGpu)
                return Fail("Streamed skin aggregate capacity overflow");
            totalCpu+=registered->cpuBudget;totalGpu+=registered->gpuBudget;
        }
        try {
            auto owner=scene.GetMesh(entity);
            if(!owner||owner->material||!Scene::ValidateMeshData(*owner)||owner->jointIndices1.empty()||
               owner->normals.empty())return Fail("Streamed skin requires exact unmaterialed eight-influence source");
            MappedBsxAsset mapped;
            if(!mapped.Open(path,lastError))return false;
            mesh::BlackMeshRuntimeAsset asset;
            if(!mesh::LoadBlackMeshRuntimeAsset(mapped,asset,lastError,true)||!asset.pageLayout||
               !asset.pageLayout->extendedSkinning)return Fail("Streamed skin requires validated extended paged BSX");
            const auto& src=*asset.sourceMesh;
            if(owner->vertices.size()!=src.vertices.size()||
               std::memcmp(owner->vertices.data(),src.vertices.data(),src.vertices.size()*sizeof(MeshVertex))||
               owner->indices!=src.indices||owner->normals!=src.normals||owner->tangents!=src.tangents||
               owner->texcoords0!=src.texcoords0||owner->triangleMaterialIds!=src.triangleMaterialIds||
               owner->jointIndices!=src.jointIndices||owner->jointWeights!=src.jointWeights||
               owner->jointIndices1!=src.jointIndices1||owner->jointWeights1!=src.jointWeights1||
               owner->jointInverseTransposeNormals!=src.jointInverseTransposeNormals||
               owner->dualQuaternionSkinning!=src.dualQuaternionSkinning)
                return Fail("Streamed skin Scene owner does not match exact BSX source");
            auto next=std::make_unique<StreamedSkinBindingV1>();
            next->sceneId=scene.IdentityV1();next->entity=entity;next->owner=owner;
            next->hierarchy=asset.hierarchy;next->layout=asset.pageLayout;
            next->cpuBudget=cpuBudget;next->gpuBudget=gpuBudget;
            // CPU skinning checks every joint ID, including zero-weight
            // slots. Match that contract before starting any actor's work.
            for(const auto* pair:{&owner->jointIndices,&owner->jointIndices1})
                for(const auto& joints:*pair)for(auto j:joints)
                    next->requiredJoints=std::max(next->requiredJoints,std::size_t(j)+1u);
            const auto maxJoints=owner->dualQuaternionSkinning?kRigidDqsMaxJointsV1:kSkinGpuMaxJointsV1;
            if(next->requiredJoints==0||next->requiredJoints>maxJoints)
                return Fail("Streamed skin owner exceeds joint palette capacity");
            if(!mesh::BuildBlackMeshPinnedFallbackClusterSet(*next->hierarchy,*next->layout,next->coarse,true)||
               next->coarse.empty())return Fail("Streamed skin lacks proven pinned fallback");
            next->lossless.resize(next->hierarchy->baseClusterCount);
            std::iota(next->lossless.begin(),next->lossless.end(),0u);
            std::vector<mesh::BlackMeshPageFileRange> ranges(next->layout->pages.size());
            for(std::uint32_t page=0;page<ranges.size();++page)
                if(!mesh::GetBlackMeshPagePayloadFileRange(mapped,*next->layout,page,ranges[page],lastError))return false;
            mesh::BlackMeshVirtualGeometryRuntime::Options opts;
            opts.cpuBudgetBytes=cpuBudget;opts.gpuBudgetBytes=gpuBudget;opts.allowExtendedPageUpload=true;
            opts.packGpuPageStreams=true;opts.prefetchRadiusPages=0;
            next->runtime=std::make_unique<mesh::BlackMeshVirtualGeometryRuntime>();
            next->deformer=std::make_unique<mesh::BlackMeshPageSkinDeformerV1>(*device);
            if(!next->runtime->Initialize(*device,path,*next->layout,std::move(ranges),opts,lastError))return false;
            streamedSkins_.push_back(std::move(next));streamedSkinStats_={};lastError.clear();return true;
        }catch(const std::exception&){return Fail("Streamed skin binding exception");}
    }
    bool UnbindGpuStreamedSkinMeshV1(const Scene& scene,EntityHandle entity) {
        const auto it=std::find_if(streamedSkins_.begin(),streamedSkins_.end(),
            [&](const auto& b){return b->sceneId==scene.IdentityV1()&&b->entity==entity;});
        if(it==streamedSkins_.end())return Fail("Streamed skin unbind handle/scene mismatch");
        auto& b=**it;
        if(b.lastFence&&!device->WaitForValue(b.lastFence))
            return Fail("Streamed skin retire fence failed");
        b.inFlight.clear();b.runtime->Stop();streamedSkins_.erase(it);streamedSkinStats_={};
        renderedSceneIdentity_=0;InvalidateGpuSkinGeometry();lastError.clear();return true;
    }
    Renderer::StreamedSkinFrameResultV1 RenderGpuStreamedSkinV1(const Scene& scene,EntityHandle entity,
        std::span<const math::Mat4> palette,Renderer::StreamedSkinLodModeV1 mode) {
        const Renderer::StreamedSkinPoseV1 pose{entity,palette,mode};
        return RenderGpuStreamedSkinSceneV1(scene,{&pose,1});
    }
    Renderer::StreamedSkinFrameResultV1 RenderGpuStreamedSkinSceneV1(const Scene& scene,
        std::span<const Renderer::StreamedSkinPoseV1> poses) {
        using Result=Renderer::StreamedSkinFrameResultV1;
        using Mode=Renderer::StreamedSkinLodModeV1;
        const auto invalid=[&](const char* msg){lastError=msg;return Result::invalid;};
        const auto backend=[&](const char* msg){
            lastError=msg;
            if(device&&!device->LastError().empty())lastError+=": "+device->LastError();
            return Result::backendFailure;
        };
        if(streamedSkins_.empty()||!StreamedSkinProfileSupported()||
           poses.size()!=streamedSkins_.size()||scene.Size()!=poses.size())
            return invalid("Streamed skin requires every live Scene entity to have exactly one registered pose");
        if(!render::IsValidExtent({width,height}))return invalid("Streamed skin requires nonzero render extent");
        struct Plan {
            StreamedSkinBindingV1* binding=nullptr;
            const Renderer::StreamedSkinPoseV1* pose=nullptr;
            const std::vector<std::uint32_t>* selected=nullptr;
            math::Mat4 wvp{};
            std::vector<std::uint32_t> pages;
            std::uint64_t serial=0;
            std::vector<std::unique_ptr<mesh::BlackMeshDeformedResidentBatch>> posed;
        };
        try {
            std::vector<Plan> plans(streamedSkins_.size());
            const auto vp=render::SceneViewProjection(device->Api(),view,projection);
            // Validate every actor and capacity before requesting pages or
            // computing any pose; partial registration is never rendered.
            for(const auto& pose:poses) {
                std::size_t bindingIndex=0;
                for(;bindingIndex<streamedSkins_.size();++bindingIndex)
                    if(streamedSkins_[bindingIndex]->entity==pose.entity)break;
                if(bindingIndex==streamedSkins_.size()||plans[bindingIndex].binding)
                    return invalid("Streamed skin duplicate or stale pose handle");
                auto& b=*streamedSkins_[bindingIndex];
                if(b.sceneId!=scene.IdentityV1()||!StreamedSkinOwnerValid(scene,pose.entity)||
                   scene.GetMesh(pose.entity)!=b.owner||
                   pose.objectLocalPalette.size()<b.requiredJoints||
                   pose.objectLocalPalette.size()>(b.owner->dualQuaternionSkinning?kRigidDqsMaxJointsV1:kSkinGpuMaxJointsV1)||
                   (pose.mode!=Mode::lossless&&pose.mode!=Mode::coarsePreview))
                    return invalid("Streamed skin Scene owner, pose or selection mode invalid");
                auto& plan=plans[bindingIndex];plan.binding=&b;plan.pose=&pose;
                math::Mat4 world;
                if(!scene.GetTransform(pose.entity,world))return invalid("Streamed skin transform unavailable");
                plan.wvp=math::Multiply(world,vp);
                for(auto v:plan.wvp.values)if(!std::isfinite(v))
                    return invalid("Streamed skin nonfinite camera/transform");
                const auto& selected=pose.mode==Mode::coarsePreview?b.coarse:b.lossless;
                plan.selected=&selected;
                auto& pages=plan.pages;
                std::vector<bool> charged(b.layout->pages.size(),false);
                for(const auto c:selected) {
                    if(c>=b.layout->clusterToPage.size())return invalid("Streamed skin invalid selected cluster");
                    pages.push_back(b.layout->clusterToPage[c]);
                }
                std::sort(pages.begin(),pages.end());pages.erase(std::unique(pages.begin(),pages.end()),pages.end());
                // Pinned fallback never evicts. Include it plus the full requested
                // frontier in a conservative capacity preflight (R32 + padding).
                std::uint64_t cpuNeeded=0,gpuUpper=0;
                for(auto page:pages)charged[page]=true;
                for(std::size_t page=0;page<charged.size();++page) {
                    if(!charged[page]&&!b.layout->pages[page].pinned)continue;
                    const auto& p=b.layout->pages[page];
                    std::uint64_t indexExtra=0;
                    for(std::uint32_t i=0;i<p.clusterRefCount;++i) {
                        const auto extra=2ull*b.hierarchy->geometry.clusters[b.layout->pageClusterIds[p.firstClusterRef+i]].indexCount;
                        if(extra>UINT64_MAX-indexExtra)return invalid("Streamed skin frontier index capacity overflow");
                        indexExtra+=extra;
                    }
                    if(indexExtra>UINT64_MAX-2550u||p.payloadBytes>UINT64_MAX-cpuNeeded||
                       p.payloadBytes>UINT64_MAX-indexExtra-2550u||
                       p.payloadBytes+indexExtra+2550u>UINT64_MAX-gpuUpper)
                        return invalid("Streamed skin frontier capacity overflow");
                    cpuNeeded+=p.payloadBytes;gpuUpper+=p.payloadBytes+indexExtra+2550u;
                }
                if(cpuNeeded>b.cpuBudget||gpuUpper>b.gpuBudget)
                    return invalid("Streamed skin frontier exceeds conservative CPU/GPU budget");

                if(b.requestSerial==UINT64_MAX)return invalid("Streamed skin request serial exhausted");
            }
            // Stable Scene slot order, independent of registration and pose
            // input order, including equal-depth fragments.
            std::sort(plans.begin(),plans.end(),[](const auto& a,const auto& b){
                return a.binding->entity.index<b.binding->entity.index;
            });
            bool ready=true;
            for(auto& plan:plans) {
                auto& b=*plan.binding;
                if(b.lastFence&&!device->WaitForValue(b.lastFence))
                    return backend("Streamed skin prior draw fence failed");
                b.inFlight.clear();
                plan.serial=++b.requestSerial;
                if(!b.runtime->SetActivePages(plan.pages,plan.serial))
                    return invalid("Streamed skin could not protect selected pages");
                for(auto page:plan.pages) {
                    const auto requested=b.runtime->RequestPage(page,plan.serial,false);
                    if(requested==mesh::BlackMeshVirtualGeometryRuntime::RequestResult::failed||
                       requested==mesh::BlackMeshVirtualGeometryRuntime::RequestResult::invalidPage)
                        return backend("Streamed skin page request failed");
                }
                b.runtime->Pump(plan.serial);
                if(b.runtime->FailureCount()!=0)return backend("Streamed skin page load/upload failed");
                for(auto page:plan.pages)if(!b.runtime->IsPageReady(page))ready=false;
            }
            if(!ready){lastError="Streamed skin pages loading";return Result::streaming;}
            Renderer::StreamedSkinFrameStatsV1 stats;
            stats.entities=static_cast<std::uint32_t>(plans.size());
            std::uint64_t allClusters=0,allSourceTriangles=0,allDraws=0;
            // Each actor owns its own residency and deformation, even when it
            // shares immutable source data with another Scene instance.
            for(auto& plan:plans) {
                auto& b=*plan.binding;
                if(!b.runtime->BuildDeformedResidentDrawPlan(*plan.selected,plan.serial,
                    plan.pose->objectLocalPalette,*b.deformer,plan.posed,lastError))
                    return Result::backendFailure;
                stats.coarseEntities+=plan.pose->mode==Mode::coarsePreview;
                if(plan.posed.size()>UINT32_MAX-stats.selectedPages||
                   plan.selected->size()>UINT32_MAX-allClusters||
                   b.hierarchy->sourceTriangleCount>UINT64_MAX-allSourceTriangles)
                    return invalid("Streamed skin frame diagnostic capacity overflow");
                stats.selectedPages+=static_cast<std::uint32_t>(plan.posed.size());
                allClusters+=plan.selected->size();allSourceTriangles+=b.hierarchy->sourceTriangleCount;
                for(const auto& batch:plan.posed) {
                    if(batch->source.arguments.size()>UINT32_MAX-allDraws)
                        return invalid("Streamed skin draw count overflow");
                    allDraws+=batch->source.arguments.size();
                    for(const auto& arg:batch->source.arguments) {
                        if(arg.indexCountPerInstance/3u>UINT64_MAX-stats.selectedTriangles)
                            return invalid("Streamed skin triangle count overflow");
                        stats.selectedTriangles+=arg.indexCountPerInstance/3u;
                    }
                }
            }
            stats.coarsePreview=stats.coarseEntities!=0;
            const auto command=device->BeginCommandList();
            if(!command)return backend("Streamed skin render encoder unavailable");
            render::RecordingGuardV1 guard{device.get(),command,encoderRecoveryRequired_,true};
            const float clear[4]={.025f,.035f,.055f,1.f};
            if(!device->TransitionTexture(command,depth,rhi::TextureState::DepthAttachment)||
               !device->BeginRenderPass(command,swapChain,depth,clear))return backend("Streamed skin render pass failed");
            device->SetViewport(command,width,height);device->SetPipeline(command,pipeline);
            device->BindInstanceBuffer(command,{},0);
            for(const auto& plan:plans) {
                device->SetPushConstants(command,plan.wvp.values.data(),64);
                for(const auto& batch:plan.posed) {
                    if(render::AnimatedPageOutsideFrustumV1(batch->posedMin,batch->posedMax,plan.wvp)){
                        ++stats.culledPages;continue;
                    }
                    if(!batch->RecordDraws(command,false))return backend("Streamed skin indirect draw failed");
                    stats.draws+=static_cast<std::uint32_t>(batch->source.arguments.size());
                    for(const auto& arg:batch->source.arguments)stats.drawnTriangles+=arg.indexCountPerInstance/3u;
                }
            }
            device->EndRenderPass(command);device->EndCommandList(command);
            const auto fence=device->Submit(command);guard.Submitted(fence);
            if(!fence)return backend("Streamed skin frame submission failed");
            for(auto& plan:plans) {
                plan.binding->lastFence=fence;
                plan.binding->inFlight=std::move(plan.posed);
            }
            // Keep buffers and source pages protected on uncertain completion.
            const bool waited=device->WaitForValue(fence);
            if(waited)for(auto& plan:plans)plan.binding->inFlight.clear();
            bool captured=true;
            std::vector<std::uint8_t> pixels;
            if(waited&&verificationReadbackEnabled)captured=device->ReadSwapChainPixels(swapChain,0,0,width,height,pixels);
            const bool presented=device->Present(swapChain);
            if(!waited)encoderRecoveryRequired_=true;
            if(!waited||!captured||!presented)return backend("Streamed skin frame completion/readback/present failed");
            if(verificationReadbackEnabled)verificationPixels=std::move(pixels);
            streamedSkinStats_=stats;++frameSerial_;
            frameDiagnostics_={};
            frameDiagnostics_.frameSerial=frameSerial_;
            frameDiagnostics_.blackMeshLodEntities=stats.entities;
            frameDiagnostics_.blackMeshLodSourceTriangles=allSourceTriangles;
            frameDiagnostics_.blackMeshLodSelectedTriangles=stats.selectedTriangles;
            frameDiagnostics_.blackMeshLodSelectedClusters=static_cast<std::uint32_t>(allClusters);
            lastError.clear();return Result::presented;
        }catch(const std::exception&){return backend("Streamed skin frame exception");}
    }
    // Independent editor geometry pass, deliberately bypassing the normal
    // PBR/lighting/weather graph. Both solid mode and the normal renderer
    // consume the same reconciled immutable GPU mesh owners and transforms.
    bool RenderEditorVertexColors(){
        const auto shapePipeline=editorViewportMode_==EditorViewportModeV1::Wireframe
            ? editorWireframePipeline_:editorVertexColorPipeline_;
        if(!EditorOverrideSupported()||!shapePipeline)
            return Fail("Editor geometry view unsupported for this scene profile");
        const auto vp=render::SceneViewProjection(device->Api(),view,projection);
        const std::uint32_t pitch=(width*4u+255u)&~255u;
        const std::uint64_t bytes=std::uint64_t(pitch)*height;
        bool capture=editorDepthCapture_&&std::uint64_t(width)*height<=6000000u&&
            bytes<=26u*1024u*1024u;
        if(capture){
            try{
                if(!editorDepthStorage_||editorDepthStorage_.use_count()!=1){
                    if(!editorDepthSpare_||editorDepthSpare_.use_count()!=1)
                        editorDepthSpare_=std::make_shared<std::vector<float>>();
                    editorDepthStorage_.swap(editorDepthSpare_);
                }
                editorDepthStorage_->resize(static_cast<std::size_t>(bytes/4));
            }catch(const std::bad_alloc&){capture=false;}
            if(capture&&(!editorDepthBuffer_||editorDepthBytes_!=bytes)){
                rhi::BufferDesc b{};b.sizeBytes=bytes;
                b.usage=static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
                b.residency=rhi::MemoryResidency::Readback;
                const auto next=device->CreateBuffer(b);
                if(next){
                    if(editorDepthBuffer_)device->Destroy(editorDepthBuffer_);
                    editorDepthBuffer_=next;editorDepthBytes_=bytes;
                }else capture=false;
            }
        }
        const auto cmd=device->BeginCommandList();
        if(!cmd)return Fail("Editor vertex-color encoder unavailable: "+device->LastError());
        render::RecordingGuardV1 guard{device.get(),cmd,encoderRecoveryRequired_,true};
        constexpr float background[4]={.025f,.035f,.055f,1.f};
        if(!device->TransitionTexture(cmd,depth,rhi::TextureState::DepthAttachment)||
           !device->BeginRenderPass(cmd,swapChain,depth,background))
            return Fail("Editor vertex-color pass: "+device->LastError());
        device->SetViewport(cmd,width,height);device->SetPipeline(cmd,shapePipeline);
        device->BindInstanceBuffer(cmd,{},0);
        rhi::BufferHandle lastVertex{},lastIndex{};
        std::uint32_t draws=0,culled=0;
        for(const auto& batch:geometryBatches){
            if(!batch.mesh.vertices||!batch.mesh.indices||!batch.mesh.indexCount)continue;
            const auto mvp=math::Multiply(batch.world,vp);
            if(batch.boundsValid&&render::OutsideSceneClipBoundsV1(batch.boundsMinLocal,batch.boundsMaxLocal,mvp)){
                ++culled;continue;
            }
            device->SetPushConstants(cmd,mvp.values.data(),64);
            if(batch.mesh.vertices!=lastVertex){
                device->BindVertexBuffer(cmd,batch.mesh.vertices,sizeof(MeshVertex));lastVertex=batch.mesh.vertices;
            }
            if(batch.mesh.indices!=lastIndex){
                device->BindIndexBuffer(cmd,batch.mesh.indices);lastIndex=batch.mesh.indices;
            }
            device->DrawIndexed(cmd,batch.mesh.indexCount);++draws;
        }
        device->EndRenderPass(cmd);
        if(capture&&(!device->TransitionTexture(cmd,depth,rhi::TextureState::CopySource)||
            !device->TransitionBuffer(cmd,editorDepthBuffer_,rhi::BufferState::CopyDestination)||
            !device->CopyTextureToBuffer(cmd,depth,editorDepthBuffer_,0,pitch)||
            !device->TransitionBuffer(cmd,editorDepthBuffer_,rhi::BufferState::HostRead)||
            !device->TransitionTexture(cmd,depth,rhi::TextureState::DepthAttachment)))
            return Fail("Editor vertex-color depth copy: "+device->LastError());
        device->EndCommandList(cmd);
        const auto fence=device->Submit(cmd);guard.Submitted(fence);
        if(!fence)return Fail("Editor vertex-color submission: "+device->LastError());
        const bool waited=device->WaitForValue(fence);
        if(waited&&capture&&!device->ReadBuffer(editorDepthBuffer_,0,editorDepthStorage_->data(),bytes))capture=false;
        std::vector<std::uint8_t> pixels;
        const bool copied=!verificationReadbackEnabled||(waited&&device->ReadSwapChainPixels(swapChain,0,0,width,height,pixels));
        const bool presented=device->Present(swapChain);
        if(!waited)encoderRecoveryRequired_=true;
        if(!waited||!copied||!presented)return Fail("Editor vertex-color completion/readback/present: "+device->LastError());
        if(verificationReadbackEnabled)verificationPixels=std::move(pixels);
        verificationHdrPixels_.clear();
        frameDiagnostics_={};
        frameDiagnostics_.frameSerial=++frameSerial_;
        directDrawCalls_=draws;classicBoundsCulled_=culled;instancesSubmitted_=draws;
        frameDiagnostics_.directDrawCalls=draws;
        frameDiagnostics_.classicBoundsCulled=culled;
        frameDiagnostics_.instancesSubmitted=draws;
        frameDiagnostics_.sceneReconciliations=sceneReconciliations_;
        frameDiagnostics_.transformRefreshes=transformRefreshes_;
        if(capture)editorDepthFrame_={editorDepthStorage_,width,height,pitch/4,frameSerial_};
        lastError.clear();return true;
    }
    bool Render(const Scene& scene) {
        editorDepthFrame_={};
        frameDiagnostics_.replayDiagnosticDelayMsV1 = 0;
        frameDiagnostics_.replayDiagnosticDelayLimitedV1 = false;
        if (!initialized) return Fail("Renderer not initialized");
        if (encoderRecoveryRequired_)
            return Fail("Renderer/device recreation required after abandoned encoder");
        if (!render::IsValidExtent({width,height})) {
            lastError = "Renderer frame has no valid surface extent";
            return false;
        }
        if(editorHiddenScene_==scene.IdentityV1()&&!editorHiddenEntities_.empty()&&!EditorOverrideSupported())
            return Fail("Editor visibility override unsupported for this scene profile");
        if(!streamedSkins_.empty())return Fail("RenderGpuStreamedSkinV1 required while a streamed skin binding exists");
        if(!gpuSkinBindings_.empty()&&!gpuSkinFrame_)return Fail("RenderGpuSkinV1 required while GPU skin bindings exist");
        bool gpuSkinStatusInvalid=false;
        std::string gpuSkinStatusError;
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
        classicBoundsCulled_=0;
        blackHorizonLitDrawCalls_ = 0;horizonMaterialFamilyDrawsV1_.fill(0);pbrWorkSkipDraws_=0;localLightDraws_=0;localLightBuilds_=0;
        localLightAllocations_=localLightUploadRanges_=localLightTransforms_=0;localLightUploadBytes_=localLightPrepareNs_=0;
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
        const bool sceneIdentityChanged=renderedSceneIdentity_ != scene.IdentityV1();
        if(sceneIdentityChanged){
            // Revisions belong to a scene, not to the renderer. Invalidate
            // all revision-keyed lighting and atmosphere slots on identity
            // changes even if both scenes start with the same revisions.
            sceneLightingRingRevisions_.fill(UINT64_MAX);
            atmosphereGpu_.transmittanceAtmosphereRevision=UINT64_MAX;
            atmosphereGpu_.multipleAtmosphereRevision=UINT64_MAX;
            atmosphereGpu_.skyAtmosphereRevision=UINT64_MAX;
            atmosphereGpu_.skyLightingRevision=UINT64_MAX;
        }
        const bool lightingChanged=sceneIdentityChanged ||
            scene.LightingRevision()!=renderedLightingRevision;
        const bool atmosphereChanged=sceneIdentityChanged ||
            scene.AtmosphereRevision()!=renderedAtmosphereRevision;
        const bool weatherChanged=sceneIdentityChanged ||
            scene.WeatherRevision()!=renderedWeatherRevision_;
        const bool bakedSkyChanged=sceneIdentityChanged ||
            scene.BakedSkyRevisionV1()!=renderedBakedSkyRevision_;
        if (lightingChanged && !ApplySceneLighting(scene)) return false;
        if (atmosphereChanged && !ApplySceneAtmosphere(scene)) return false;

        if (sceneIdentityChanged||renderedEditorHiddenRevision_!=editorHiddenRevision_) {
            if (!ReconcileScene(scene)) return false;
        } else if (scene.Revision() != renderedSceneRevision) {
            if (scene.StructureRevision() != renderedStructureRevision ||
                scene.MeshRevision() != renderedMeshRevision ||
                scene.LodRevision() != renderedLodRevision) {
                if (!ReconcileScene(scene)) return false;
            } else if (scene.TransformRevision() != renderedTransformRevision) {
                if (!RefreshTransforms(scene)) return false;
            } else if (lightingChanged || atmosphereChanged || weatherChanged || bakedSkyChanged ||
                       scene.LocalLightsRevisionV1()!=localLightRevision_) {
                // Environment-only edits do not change mesh ownership.
                renderedSceneRevision=scene.Revision();
                renderedWeatherRevision_=scene.WeatherRevision();
            } else {
                return Fail("Scene revision changed without a classified change");
            }
        }
        if(!ApplyGpuSkinBuffers())return false;
        cpuSceneSyncNs = cpuProfileNsSince(cpuSceneSyncStart);
        if(editorViewportMode_!=EditorViewportModeV1::Rendered)return RenderEditorVertexColors();
        PrepareNativeBaseRaster(scene,frameSerial_+1u);
        // The full-screen weather pass consumes opaque depth, not the depth
        // of blended fragments. Refuse unsupported native composition rather
        // than fog translucent foreground radiance at the background distance.
        if(nativeHorizonProfile_&&!geometryBatches.empty()){
            const auto& authored=scene.WeatherV1();
            const bool participatingFog=std::any_of(authored.fogLayers.begin(),authored.fogLayers.end(),
                [](const auto& f){return f.enabled&&f.modelId!="fog.none"&&
                    (f.modelId!="fog.height.exp"||f.parameters.size()!=5||
                     (f.parameters[0]>0&&f.parameters[4]>f.parameters[3]));});
            const bool participatingCloud=std::any_of(authored.cloudLayers.begin(),authored.cloudLayers.end(),
                [](const auto& c){return c.enabled&&
                    (c.densityId!="cloud.density.none"||c.lightingId!="cloud.lighting.none");});
            const bool aerialMedia=aerialPerspectiveEnabled_&&scene.AtmosphereV1().enabled;
            if((participatingFog||participatingCloud||aerialMedia)&&
               std::any_of(geometryBatches.begin(),geometryBatches.end(),[](const auto& b){
                   return b.materialAlphaMode==horizon::AlphaModeV1::Blend;}))
                return Fail("Blended surfaces with participating media require per-fragment transport");
        }
        if (!PrepareAtmosphereDiffuse(scene)) return false;
        if (!PrepareAtmosphereFrame() || !PrepareBakedSky(scene)) return false;
        renderedBakedSkyRevision_=scene.BakedSkyRevisionV1();
        if (!PrepareSceneLightingBuffer()) return false;
        const auto localLightStart=cpuProfileNow();
        if(!PrepareLocalLightFrame(scene))return false;
        localLightPrepareNs_=cpuProfileNsSince(localLightStart);
        const auto shadowStart=cpuProfileNow();
        if(!PrepareSunShadowFrame(scene))return false;
        if(!PreparePointShadowFrame(scene))return false;
        if(giRegionEnabled_){
            if(giAtlasPaging_){
                if(!giPager_.Ready()){
                    giAtlasBaselineLights_.assign(scene.LocalLightsV1().begin(),scene.LocalLightsV1().end());
                    if(!giPager_.Init(*device,giRegions_,unsigned(giSurfaceGroups_.size()),giAtlasBaselineLights_,giAtlasCapacityWords_*4,giAtlasTwoBounce_))return Fail("GI pager initialization: "+device->LastError());
                    std::vector<horizon::GiRegionAssetV1>().swap(giRegions_);
                }
                if(!giPager_.Prepare(scene.LocalLightsV1()))return Fail("GI pager prepare: "+device->LastError());
            }else{
                if(!giAtlas_.Ready()){
                    if(!giAtlas_.Init(*device,giRegions_,unsigned(giSurfaceGroups_.size()),scene.LocalLightsV1(),giAtlasTwoBounce_))return Fail("Resident GI atlas initialization: "+device->LastError());
                    std::vector<horizon::GiRegionAssetV1>().swap(giRegions_);
                }
                if(!giAtlas_.Prepare(scene.LocalLightsV1()))return Fail("Resident GI atlas prepare: "+device->LastError());
            }
        }
        if(!giLiveSnapshot_.empty()){
            const bool fresh=!giLive_.Ready();
            if(fresh&&!giLive_.Init(*device,giLiveSnapshot_,giSurfaceTable_,scene.LocalLightsV1(),giLiveOptimized_,giLiveAdaptive_,giLiveMarginal_,giLiveBlendFrames_,giLiveMoving_,giChunkedMask_,giTwoBounce_,false,{},giSelectiveMask_,giWorldLive_,giWorldLive_?giWorldMaskBytes_:0ull))return Fail("GI live snapshot initialization: "+device->LastError());
            if(giLiveGeometry_&&!fresh&&!giLive_.PollCompleted())return Fail("Dynamic GI status drain failed");
            giGeometryBuildMs_=giGeometryUploadMs_=giGeometryLaunchMs_=0;giGeometryChanged_=giGeometryReused_=0;giGeometryRefitted_=false;giGeometryPrecomputed_=false;
            if(giLiveGeometry_){
                horizon::GiSceneExtractDescV1 region;region.lo={-2,30,-6};region.hi={13,39,8};
                auto install=[&](horizon::GiGeometrySnapshotV1&& next,std::uint64_t revision,double buildMs){
                    giGeometryBuildMs_=buildMs;
                    giGeometryChanged_=next.changedEntities;giGeometryReused_=next.reusedEntities;
                    giGeometryRefitted_=next.refitted;giGeometryPrecomputed_=next.precomputed;giGeometryRefitRatio_=next.refitCostRatio;
                    if(fresh){
                        const auto words=std::span<const unsigned>(giLiveSnapshot_).subspan(4,giLiveSnapshot_[1]);
                        if(!std::equal(words.begin(),words.end(),next.geometry.begin(),next.geometry.end())||
                           !std::equal(giLive_.TransportTemplate().begin(),giLive_.TransportTemplate().end(),next.params.begin(),next.params.end()))
                            return Fail("Dynamic GI initial scene differs from trusted snapshot");
                    }else{
                        std::vector<unsigned> worldGeometry;
                        if(giWorldLive_){
                            if(next.geometry.size()!=giWorldField_[3])return Fail("Dynamic world GI topology changed; a regional field rebake is required");
                            worldGeometry=next.geometry;
                        }
                        const auto upload=std::chrono::steady_clock::now();
                        if(!giLive_.ReplaceGeometry(std::move(next)))return Fail("Dynamic GI geometry upload failed: "+device->LastError());
                        giGeometryUploadMs_=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-upload).count();
                        if(giWorldLive_){
                            std::copy(worldGeometry.begin(),worldGeometry.end(),giWorldField_.begin()+giWorldField_[2]);
                            const auto maskStart=giWorldField_[4]+96ull*giWorldField_[5];
                            std::fill(giWorldField_.begin()+maskStart,giWorldField_.end(),0u);
                            if(!horizon::ValidateGiWorldFieldV1(giWorldField_))return Fail("Dynamic world GI produced an invalid BVH field");
                        }
                    }
                    giGeometryTransformRevision_=revision;return true;
                };
                if(fresh||(!giAsyncGeometry_&&!giLive_.Building()&&giGeometryTransformRevision_!=scene.TransformRevision())){
                    horizon::GiGeometrySnapshotV1 next;
                    const auto begin=std::chrono::steady_clock::now();
                    const bool ok=giAsyncGeometry_?giGeometryWorker_.Initialize(scene,region,giLive_.TransportTemplate(),next):
                        giCachedGeometry_?giGeometryCache_.Update(scene,region,giLive_.TransportTemplate(),next):
                        horizon::RebuildGiGeometryV1(scene,region,giLive_.TransportTemplate(),next);
                    if(!ok)return Fail("Dynamic GI regional rebuild failed");
                    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
                    if(!install(std::move(next),scene.TransformRevision(),ms))return false;
                }else if(giAsyncGeometry_){
                    // Retain an immutable completed CPU result until the active
                    // GPU job has drained. Polling never waits for the worker.
                    if(!giLive_.Building()&&giGeometryWorker_.Busy()){
                        horizon::GiGeometryWorkerResultV1 result;
                        const int ready=giGeometryWorker_.Poll(result);
                        if(ready<0)return Fail("Async GI regional rebuild failed");
                        if(ready>0&&!install(std::move(result.snapshot),result.revision,result.buildMs))return false;
                    }
                    // Snapshot latest authored state, even while a GPU job
                    // computes an older coherent geometry/light combination.
                    if(!giGeometryWorker_.Busy()&&giGeometryTransformRevision_!=scene.TransformRevision()){
                        const auto begin=std::chrono::steady_clock::now();
                        if(!giGeometryWorker_.Start(scene,region,giLive_.TransportTemplate()))return Fail("Async GI worker start failed");
                        giGeometryLaunchMs_=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
                    }
                }
            }
            giLive_.ObserveFrame(frameDiagnostics_.gpuTimestampSerial,frameDiagnostics_.gpuTimeNanoseconds);
            if(!giLive_.Prepare(scene.LocalLightsV1()))return Fail("GI live update: unsupported light edit or GPU status failure: "+device->LastError());
        }
        sunShadowPrepareNs_=cpuProfileNsSince(shadowStart);
        if (!PrepareWeatherUniform(scene)) return false;
        aerialPerspectiveActive_=aerialFogActive_=aerialPlanetaryActive_=jointSkyActive_=false;
        if(aerialPerspectiveEnabled_&&atmosphereGpu_.frameEnabled){
            if(planetaryPendingPacked_[419]>0&&planetaryPendingPacked_[419]!=5.f)
                return Fail("Aerial perspective supports planetary clouds only until local cloud joint media integration");
            if(atmosphereGpu_.activeSkyAltitudeMeters>=activeSceneAtmosphere_.settings.atmosphereRadiusMeters-activeSceneAtmosphere_.settings.planetRadiusMeters&&
                !geometryBatches.empty())return Fail("Orbital geometry aerial perspective is not supported");
            bool positiveFog=false;
            for(unsigned i=0;i<unsigned(planetaryPendingPacked_[23]);++i)
                positiveFog|=planetaryPendingPacked_[32+12*i]>0.f;
            jointSkyActive_=jointSkyEnabled_&&(positiveFog||planetaryPendingPacked_[419]==5.f);
            if(jointSkyActive_&&atmosphereGpu_.activeSkyAltitudeMeters>=
                activeSceneAtmosphere_.settings.atmosphereRadiusMeters-activeSceneAtmosphere_.settings.planetRadiusMeters)
                return Fail("Joint sky transport requires an interior atmosphere camera");
            aerialPerspectiveActive_=!geometryBatches.empty()||jointSkyActive_;
            aerialFogActive_=aerialPerspectiveActive_&&positiveFog;
            aerialPlanetaryActive_=aerialPerspectiveActive_&&planetaryPendingPacked_[419]==5.f;
            if(aerialPlanetaryActive_){
                const auto& p=planetaryPendingPacked_;
                const auto& atm=activeSceneAtmosphere_.settings;
                // Scope this local tangent-frame implementation to a shared
                // planet and nearby camera. Do not pretend an arbitrary cloud
                // planet is the atmosphere's planet.
                if(p[420]!=atm.planetRadiusMeters||p[422]>atm.atmosphereRadiusMeters-atm.planetRadiusMeters||
                    p[417]<=0.f||std::hypot(double(p[416]),double(p[418]))>5000.||
                    std::abs(double(p[428])-atmosphereGpu_.activeCameraAltitudeMeters)>3.)
                    return Fail("Joint planetary aerial perspective requires a co-located local planet");
                if(weatherPlanetaryHalfResActive_||(planetaryGradientActive_&&!jointGradientSolarEnabled_))
                    return Fail("Joint planetary aerial perspective requires full-quality procedural clouds");
            }
            if(aerialPerspectiveActive_&&!EnsureAerialPerspectivePipeline())return false;
        }
        PrepareAerialCache(scene);
        planetarySpecializationActive_=weatherHdrEnabled_&&!aerialPlanetaryActive_&&UsePlanetarySpecialization();
        planetaryExperimentalActive_=planetarySpecializationActive_&&(planetaryZeroWork_||planetaryGradientActive_||planetarySolarReuse_);
        const auto solarPrepareStart=std::chrono::steady_clock::now();
        if(!PrepareSolarGpu())return false;
        solarGpuPrepareNs_=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-solarPrepareStart).count();
        if(!PrepareSolarMotion())return false;
        weatherSimpleActive_=weatherHdrEnabled_&&!aerialPerspectiveActive_&&!solarGpuActive_&&UseSimpleWeather();
        if(weatherHdrEnabled_&&!aerialPerspectiveActive_&&!solarGpuActive_&&
           !EnsureWeatherPipeline(planetarySpecializationActive_,planetaryExperimentalActive_,weatherSimpleActive_))return false;
        renderedWeatherRevision_=scene.WeatherRevision();
        if (traceFailRec) std::cerr << "RTRACE scene-sync done" << std::endl;
        if (traceFailRec) std::cerr << "RTRACE UpdateBlackMeshLod begin" << std::endl;
        const auto cpuLodUpdateStart = cpuProfileNow();
        if (!UpdateBlackMeshLod()) return false;
        if(!ApplyGpuSkinBuffers())return false;
        cpuLodUpdateNs = cpuProfileNsSince(cpuLodUpdateStart);
        if (traceFailRec) std::cerr << "RTRACE UpdateBlackMeshLod end" << std::endl;
        const auto cpuGpuSceneBuildStart = cpuProfileNow();
        geometryRefitClusters_=geometryRefitNodes_=0;geometryRefitUploadBytes_=0;
        geometryRefitWaitNs_=0;geometryRefitRanges_=0;refitUploadFailed_=false;geometryRefitOrderedActive_=false;
        // BEP009: reevaluate the submission choice against the current camera every frame.
        // Retain any already-built GPU buffers while direct rendering is selected;
        // they can be reused if a later camera view makes GPU culling worthwhile.
        const bool wasAdaptiveDirect=gpuDrivenScene.adaptiveDirect;
        if(adaptiveGeometrySubmission_&&!gpuDrivenScene.sharedInstances)
            gpuDrivenScene.adaptiveDirect=ShouldUseAdaptiveGeometryDirect();
        if (gpuDrivenSupported &&
            ((!gpuDrivenScene.adaptiveDirect&&gpuDrivenScene.geometryRevision != renderGeometryRevision_)||
             (wasAdaptiveDirect&&!gpuDrivenScene.adaptiveDirect&&!gpuDrivenScene.ready)||
             ((gpuDrivenScene.adaptiveDirect||gpuDrivenScene.sharedInstances)&&
              (!streamingBindings_.empty()||blackMeshVisibilityFeedbackEnabled)))) {
            if (traceFailRec) std::cerr << "RTRACE BuildGpuDrivenScene begin" << std::endl;
            const bool geometryRefit = TryRefitGpuDrivenScene(scene);
            if (!geometryRefit) {
                if (refitUploadFailed_||!BuildGpuDrivenScene(scene)) {
                    if (traceFailRec)
                        std::cerr << "RTRACE BuildGpuDrivenScene failed: "
                                  << lastError << std::endl;
                    return false;
                }
                ++geometryRebuildCount_;
            }
            if (traceFailRec) std::cerr << "RTRACE BuildGpuDrivenScene end" << std::endl;
        }
        cpuGpuSceneBuildNs = cpuProfileNsSince(cpuGpuSceneBuildStart);
        const auto cpuPreCommandStart = cpuProfileNow();
        const auto cpuWorldMeshPrepStart = cpuProfileNow();
        const bool gpuDrivenReady = gpuDrivenSupported && gpuDrivenScene.ready && !gpuDrivenScene.adaptiveDirect;
        // The world-mesh GPU path needs real buffers; atlas-only scenes keep
        // gpuDrivenScene not ready and render purely through the atlases.
        const bool worldMeshReady = gpuDrivenReady && gpuDrivenScene.mesh.vertices;
        // Only sky-only full-resolution reference frames qualify.  The key
        // compares actual uniform bits and background inputs, not a hash.
        const bool solarHistoryEligible=solarHistoryEnabled_&&solarGpuActive_&&
            !solarCoherentEnabled_&&!solarSharedEnabled_&&!solarTerminateEnabled_&&!solarEmptyEnabled_&&!solarBatchedEnabled_&&
            !planetaryExperimentalActive_&&!weatherCacheActive_;
        const bool jointHistoryEligible=jointSkyActive_&&jointSkyHistoryEnabled_&&!solarGpuActive_;
        const bool legacyHistoryEligible=!jointSkyActive_&&(solarHistoryEligible||weatherPlanetaryFrameCache_)&&
            planetaryPendingPacked_[419]==5.f;
        planetaryFrameEligible_=weatherHdrEnabled_&&(jointHistoryEligible||legacyHistoryEligible)&&
            !weatherPlanetaryHalfResActive_&&!planetaryGradientActive_&&
            !weatherFastPlanetary_&&!weatherAnalyticPlanetarySolar_&&
            scene.Size()==0&&geometryBatches.empty()&&!worldMeshReady&&
            EnvAnsi("BLACK_ENGINE_HEIGHT_FOG")!="1"&&EnvAnsi("BLACK_ENGINE_VOLUMETRIC_CLOUDS")!="1";
        planetaryFrameHit_=planetaryFrameEligible_&&planetaryFrameValid_&&
            planetaryFrameSolar_==solarHistoryEligible&&planetaryFrameJoint_==jointHistoryEligible&&
            (!solarHistoryEligible||solarGpuHit_)&&
            planetaryFrameSceneIdentity_==scene.IdentityV1()&&
            (!atmosphereGpu_.frameEnabled||!atmosphereGpu_.skyViewDirty)&&
            std::memcmp(planetaryFramePacked_.data(),planetaryPendingPacked_.data(),sizeof(planetaryFramePacked_))==0&&
            std::memcmp(planetaryFrameView_.values.data(),view.values.data(),sizeof(math::Mat4))==0&&
            std::memcmp(planetaryFrameProjection_.values.data(),projection.values.data(),sizeof(math::Mat4))==0&&
            planetaryFrameLighting_==scene.LightingV1()&&planetaryFrameAtmosphere_==scene.AtmosphereV1();
        if(!planetaryFrameHit_)planetaryFrameValid_=false;
        // The RHI intentionally uses a positive-height Vulkan viewport, where
        // clip-space +Y maps downward, unlike the Direct3D renderer contract.
        // Adapt *scene camera* clip Y here (not the raw RHI or fullscreen LUT
        // passes) so identical world-space cameras produce upright images on
        // both APIs. This is a post-projection sign change: it does not alter
        // depth, the view matrix, or physical light and material parameters.
        math::Mat4 viewProjection = render::SceneViewProjection(device->Api(), view, projection);
        const bool viewProjectionChanged =
            viewProjection.values != cachedViewProj_.values;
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
        FrameGraphResource displayAdjustmentResource{},toneOutputResource{};
        FrameGraphResource weatherColorResource{},weatherDepthResource{},weatherCacheResource{};
        FrameGraphResource planetaryTransportResource{},planetaryTransportDepthResource{};
        FrameGraphResource aerialCacheResource{},aerialCacheDepthResource{};
        FrameGraphPass aerialCachePass{};
        FrameGraphPass planetaryTransportPass{};
        FrameGraphPass weatherPass{};
        FrameGraphResource atmosphereTransmittanceResource{};
        FrameGraphResource atmosphereTransmittanceDepthResource{};
        FrameGraphResource atmosphereMultipleResource{};
        FrameGraphResource atmosphereMultipleDepthResource{};
        FrameGraphResource atmosphereSkyResource{};
        FrameGraphResource atmosphereSkyDepthResource{};
        FrameGraphPass atmosphereTransmittancePass{};
        FrameGraphPass atmosphereMultiplePass{};
        FrameGraphPass atmosphereSkyPass{};
        FrameGraphPass scenePass{}, compositePass{},temporalPass{},displayAdjustmentPass{};
        const bool displayAdjustmentActive=!NeutralDisplayAdjustmentV1(displayAdjustment_);
        if(displayAdjustmentActive){
            if(!SupportsDisplayAdjustment()||!displayAdjustmentVertices_||!displayAdjustmentPipeline_)
                return Fail("Active display adjustment requires the ordinary native offscreen presentation graph");
            if(hdrSceneGraphEnabled&&!displayAdjustmentTarget_){
                displayAdjustmentTarget_=CreateDisplayAdjustmentTarget();
                if(!displayAdjustmentTarget_)return Fail("Display adjustment resize: "+device->LastError());
            }
            if(!hdrSceneGraphEnabled&&!displayAdjustmentIndices_)
                return Fail("Missing SDR display adjustment index buffer");
        }
        FrameGraphResource temporalOutResource{},temporalInResource{},temporalDepthResource{};
        const bool temporalActive=temporalResolveEnabled_;
        if(temporalActive&&(!weatherHdrEnabled_||offscreenReplay_||replayToneTargetEnabled_))
            return Fail("Temporal resolve requires the ordinary native HDR frame graph");
        const unsigned temporalWrite=1u-temporalIndex_;
        const std::array<std::uint64_t,10> temporalKey{
            scene.IdentityV1(),scene.StructureRevision(),scene.TransformRevision(),scene.MeshRevision(),
            scene.LodRevision(),scene.LightingRevision(),scene.LocalLightsRevisionV1(),
            scene.AtmosphereRevision(),scene.WeatherRevision(),renderGeometryRevision_};
        const bool temporalUse=temporalActive&&temporalHasPrevious_&&temporalReady_[temporalIndex_]&&
            temporalSceneKey_==temporalKey&&temporalPreviousWeatherTime_==weatherTimeSeconds_&&
            temporalPreviousProjection_.values==projection.values&&TemporalSmallCameraMove(temporalPreviousView_,view);
        rhi::BufferHandle temporalUniform{};
        struct TemporalUniformGuard {
            rhi::IDevice* device; rhi::BufferHandle* buffer;
            ~TemporalUniformGuard(){if(*buffer)device->Destroy(*buffer);}
        } temporalGuard{device.get(),&temporalUniform};
        if(temporalActive){
            if(!EnsureTemporalTargets())return false;
            math::Mat4 inverse{};
            if(!InvertTemporalMatrix(viewProjection,inverse)||projection.at(2,3)!=-1.f||projection.at(3,3)!=0.f)
                return Fail("Temporal resolve requires an invertible perspective camera");
            TemporalCameraV1 params{inverse.values,temporalPreviousVp_.values,
                {temporalUse?1.f:0.f,.75f,.025f,.01f},
                {-projection.at(2,2),projection.at(3,2),1.f,0.f}};
            rhi::BufferDesc ub{};ub.sizeBytes=sizeof(params);ub.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Uniform);
            ub.residency=rhi::MemoryResidency::HostVisible;ub.initialData=&params;
            temporalUniform=device->CreateBuffer(ub);
            if(!temporalUniform)return Fail("Temporal camera buffer: "+device->LastError());
        }
        CompiledFrameGraph compiledGraph;
        const CompiledFrameGraph* graphPlan=&compiledGraph;
        std::uint64_t graphResolveNs=0;
        const bool captureLinear=verificationHdrEnabled_&&verificationReadbackEnabled&&
            replayReadbackMode_!=ReplayReadbackModeV1::SwapchainOnly;
        const bool readLinear=captureLinear&&(replayReadbackMode_==ReplayReadbackModeV1::Both||
            replayReadbackMode_==ReplayReadbackModeV1::HdrOnly||
            replayReadbackMode_==ReplayReadbackModeV1::HdrScratchOnly);
        const bool mapLinear=captureLinear&&replayReadbackMode_==ReplayReadbackModeV1::HdrMapOnly;
        const bool readSwapchain=!offscreenReplay_&&verificationReadbackEnabled&&
            (replayReadbackMode_==ReplayReadbackModeV1::Both||replayReadbackMode_==ReplayReadbackModeV1::SwapchainOnly);
        if((offscreenReplay_||replayToneTargetEnabled_)&&(!offscreenFrameGraphEnabled||!hdrSceneGraphEnabled||!readLinear))
            return Fail("Offscreen replay requires the HDR graph and linear host verification");
        if(replayToneTargetEnabled_&&!replayToneTarget_){
            rhi::TextureDesc tone{};
            tone.width=width;tone.height=height;tone.format=rhi::TextureFormat::RGBA8_Unorm;
            tone.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget)|
                static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
            replayToneTarget_=device->CreateTexture(tone);
            if(!replayToneTarget_)return Fail("Replay tone target: "+device->LastError());
        }
        const bool captureLuts=atmosphereLutVerify_&&(captureLinear||replayWarmupLutOnly_)&&atmosphereGpu_.frameEnabled;
        // Opt-in native editor only. Keep the scene depth before postprocess
        // passes overwrite it. A 6M-pixel cap bounds readback and host memory.
        const std::uint32_t editorDepthPitch=(width*4u+255u)&~255u;
        const std::uint64_t editorDepthBytes=std::uint64_t(editorDepthPitch)*height;
        bool captureEditorDepth=editorFrameCompletion_&&editorDepthCapture_&&offscreenFrameGraphEnabled&&
            !offscreenReplay_&&device->SupportsCompletionWait()&&
            (device->BackendName()=="Direct3D 12"||device->Api()==rhi::Api::Vulkan)&&
            std::uint64_t(width)*height<=6000000u&&editorDepthBytes<=26u*1024u*1024u;
        if(captureEditorDepth){
            try{
                if(!editorDepthStorage_||editorDepthStorage_.use_count()!=1){
                    if(!editorDepthSpare_||editorDepthSpare_.use_count()!=1)
                        editorDepthSpare_=std::make_shared<std::vector<float>>();
                    editorDepthStorage_.swap(editorDepthSpare_);
                }
                editorDepthStorage_->resize(static_cast<std::size_t>(editorDepthBytes/4));
            }catch(const std::bad_alloc&){captureEditorDepth=false;}
            if(captureEditorDepth&&(!editorDepthBuffer_||editorDepthBytes_!=editorDepthBytes)){
                rhi::BufferDesc b{};b.sizeBytes=editorDepthBytes;
                b.usage=static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
                b.residency=rhi::MemoryResidency::Readback;
                const auto next=device->CreateBuffer(b);
                if(next){
                    if(editorDepthBuffer_)device->Destroy(editorDepthBuffer_);
                    editorDepthBuffer_=next;editorDepthBytes_=editorDepthBytes;
                }else captureEditorDepth=false;
            }
        }
        verificationHdrPixels_.clear();
        const std::uint32_t hdrRowPitch=(width*8u+255u)&~255u;
        const std::uint64_t hdrReadBytes=std::uint64_t(hdrRowPitch)*height;
        if(captureLinear&&(!verificationHdrBuffer_||verificationHdrBytes_!=hdrReadBytes)){
            rhi::BufferDesc b{};b.sizeBytes=hdrReadBytes;
            b.usage=static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);b.residency=rhi::MemoryResidency::Readback;
            auto next=device->CreateBuffer(b);if(!next)return Fail(device->LastError());
            if(verificationHdrBuffer_)device->Destroy(verificationHdrBuffer_);
            verificationHdrBuffer_=next;verificationHdrBytes_=hdrReadBytes;
        }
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
            if(verificationHdrEnabled_)colorDesc.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
            if(!hdrSceneGraphEnabled)colorDesc.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
            rhi::TextureDesc depthGraphDesc;
            depthGraphDesc.width = width;
            depthGraphDesc.height = height;
            depthGraphDesc.format = rhi::TextureFormat::Depth32_Float;
            depthGraphDesc.usage = static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
            if (weatherHdrEnabled_)
                depthGraphDesc.usage |= static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
            rhi::TextureDesc swapChainGraphDesc = colorDesc;
            swapChainGraphDesc.format = rhi::TextureFormat::RGBA8_Unorm;
            swapChainGraphDesc.usage = static_cast<std::uint16_t>(hdrSceneGraphEnabled||displayAdjustmentActive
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
            toneOutputResource=swapChainResource;
            if(displayAdjustmentActive&&hdrSceneGraphEnabled){
                FrameGraphResourceDesc displayDesc{};
                displayDesc.texture.width=width;displayDesc.texture.height=height;
                displayDesc.texture.format=rhi::TextureFormat::RGBA8_Unorm;
                displayDesc.texture.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget)|
                    static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
                displayDesc.transient=false;
                displayAdjustmentResource=graph.CreateResource("tone-mapped-display-unorm",displayDesc);
                if(!displayAdjustmentResource)return Fail("Display adjustment graph resource");
                toneOutputResource=displayAdjustmentResource;
            }
            if (weatherHdrEnabled_) {
                FrameGraphResourceDesc weatherColorDesc{};
                weatherColorDesc.texture.width=width;
                weatherColorDesc.texture.height=height;
                weatherColorDesc.texture.format=rhi::TextureFormat::RGBA16_Float;
                weatherColorDesc.texture.usage=
                    static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget) |
                    static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
                if(verificationWeatherHdr_)weatherColorDesc.texture.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
                weatherColorDesc.transient=false;
                if(planetaryFrameHit_){
                    weatherColorDesc.imported=true;weatherColorDesc.hasInitialUsage=true;
                    weatherColorDesc.initialUsage=FrameGraphUsage::ShaderRead;
                }
                weatherColorResource=graph.CreateResource(
                    "h36b-weather-hdr",weatherColorDesc);
                FrameGraphResourceDesc weatherDepthDesc{};
                weatherDepthDesc.texture.width=width;
                weatherDepthDesc.texture.height=height;
                weatherDepthDesc.texture.format=rhi::TextureFormat::Depth32_Float;
                weatherDepthDesc.texture.usage=
                    static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
                weatherDepthDesc.transient=false;
                if(!planetaryFrameHit_)weatherDepthResource=graph.CreateResource(
                    "h36b-weather-depth",weatherDepthDesc);
                if(!weatherColorResource || (!planetaryFrameHit_&&!weatherDepthResource))
                    return Fail("H3.6B weather FrameGraph resource declaration");
                if(weatherPlanetaryHalfResActive_){
                    weatherColorDesc.texture.width=(width+1)/2;
                    weatherColorDesc.texture.height=(height+1)/2;
                    weatherDepthDesc.texture.width=weatherColorDesc.texture.width;
                    weatherDepthDesc.texture.height=weatherColorDesc.texture.height;
                    planetaryTransportResource=graph.CreateResource("planetary-transport",weatherColorDesc);
                    planetaryTransportDepthResource=graph.CreateResource("planetary-transport-depth",weatherDepthDesc);
                    if(!planetaryTransportResource||!planetaryTransportDepthResource)
                        return Fail("Planetary transport graph resources");
                }
            }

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

            if (weatherHdrEnabled_ && planetaryFrameHit_) {
                compositePass=graph.AddPass("hdr-tone-map",{
                    {weatherColorResource,FrameGraphUsage::ShaderRead},
                    {depthResource,FrameGraphUsage::DepthAttachmentWrite},
                    {toneOutputResource,FrameGraphUsage::ColorAttachmentWrite}
                },{scenePass});
            } else if (weatherHdrEnabled_) {
                std::vector<FrameGraphUse> weatherUses{
                    {colorResource,FrameGraphUsage::ShaderRead},
                    {depthResource,FrameGraphUsage::ShaderRead},
                    {weatherColorResource,FrameGraphUsage::ColorAttachmentWrite},
                    {weatherDepthResource,FrameGraphUsage::DepthAttachmentWrite}
                };
                if(aerialPerspectiveActive_){
                    weatherUses.push_back({atmosphereTransmittanceResource,FrameGraphUsage::ShaderRead});
                    weatherUses.push_back({atmosphereMultipleResource,FrameGraphUsage::ShaderRead});
                }
                if(aerialCacheBuild_||aerialCacheHit_){
                    FrameGraphResourceDesc cd{};cd.texture.width=aerialCacheExtent_.width;cd.texture.height=aerialCacheExtent_.height;
                    cd.texture.format=rhi::TextureFormat::RGBA32_Float;
                    cd.texture.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget)|static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
                    cd.transient=false;
                    if(aerialCacheHit_){cd.imported=true;cd.hasInitialUsage=true;cd.initialUsage=FrameGraphUsage::ShaderRead;}
                    aerialCacheResource=graph.CreateResource("aerial-transport-fp32",cd);
                    if(!aerialCacheResource)return Fail("Aerial cache graph resource");
                    if(aerialCacheBuild_){
                        cd.texture.format=rhi::TextureFormat::Depth32_Float;cd.texture.usage=static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
                        cd.imported=false;cd.hasInitialUsage=false;
                        aerialCacheDepthResource=graph.CreateResource("aerial-transport-depth",cd);
                        if(!aerialCacheDepthResource)return Fail("Aerial cache graph depth resource");
                        aerialCachePass=graph.AddPass("aerial-transport-build",{
                            {colorResource,FrameGraphUsage::ShaderRead},{depthResource,FrameGraphUsage::ShaderRead},
                            {atmosphereTransmittanceResource,FrameGraphUsage::ShaderRead},{atmosphereMultipleResource,FrameGraphUsage::ShaderRead},
                            {aerialCacheResource,FrameGraphUsage::ColorAttachmentWrite},{aerialCacheDepthResource,FrameGraphUsage::DepthAttachmentWrite}
                        },{scenePass});
                        expectedOrder.push_back(aerialCachePass);
                    }
                    weatherUses.push_back({aerialCacheResource,FrameGraphUsage::ShaderRead});
                }
                if(weatherCacheActive_||planetaryGradientActive_){
                    FrameGraphResourceDesc cacheDesc{};
                    cacheDesc.texture.width=planetaryGradientActive_?horizon::kPlanetaryGradientWidthV1:horizon::kCloudCacheWidthV1;
                    cacheDesc.texture.height=planetaryGradientActive_?horizon::kPlanetaryGradientHeightV1:horizon::kCloudCacheHeightV1;
                    cacheDesc.texture.format=rhi::TextureFormat::RGBA8_Unorm;
                    cacheDesc.texture.usage=static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
                    cacheDesc.imported=true;cacheDesc.transient=false;
                    cacheDesc.hasInitialUsage=true;cacheDesc.initialUsage=FrameGraphUsage::ShaderRead;
                    weatherCacheResource=graph.CreateResource("cloud-density-cache",cacheDesc);
                    weatherUses.push_back({weatherCacheResource,FrameGraphUsage::ShaderRead});
                }
                if(weatherPlanetaryHalfResActive_){
                    planetaryTransportPass=graph.AddPass("planetary-half-res-transport",{
                        {colorResource,FrameGraphUsage::ShaderRead},
                        {depthResource,FrameGraphUsage::ShaderRead},
                        {planetaryTransportResource,FrameGraphUsage::ColorAttachmentWrite},
                        {planetaryTransportDepthResource,FrameGraphUsage::DepthAttachmentWrite}
                    },{scenePass});
                    expectedOrder.push_back(planetaryTransportPass);
                    weatherUses.push_back({planetaryTransportResource,FrameGraphUsage::ShaderRead});
                }
                weatherPass=graph.AddPass("h36b-weather-composite",std::move(weatherUses),
                    {aerialCacheBuild_?aerialCachePass:weatherPlanetaryHalfResActive_?planetaryTransportPass:scenePass});
                expectedOrder.push_back(weatherPass);
                if(temporalActive){
                    FrameGraphResourceDesc historyDesc{};
                    historyDesc.texture.width=width;historyDesc.texture.height=height;
                    historyDesc.texture.format=rhi::TextureFormat::RGBA32_Float;
                    historyDesc.texture.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget)|static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
                    historyDesc.transient=false;
                    historyDesc.imported=historyDesc.hasInitialUsage=temporalReady_[temporalWrite];
                    historyDesc.initialUsage=FrameGraphUsage::ShaderRead;
                    temporalOutResource=graph.CreateResource("temporal-output",historyDesc);
                    if(temporalUse){
                        historyDesc.imported=historyDesc.hasInitialUsage=true;
                        temporalInResource=graph.CreateResource("temporal-history",historyDesc);
                    }
                    historyDesc.texture.format=rhi::TextureFormat::Depth32_Float;
                    historyDesc.texture.usage=static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
                    historyDesc.imported=historyDesc.hasInitialUsage=false;
                    temporalDepthResource=graph.CreateResource("temporal-dummy-depth",historyDesc);
                    std::vector<FrameGraphUse> uses{
                        {weatherColorResource,FrameGraphUsage::ShaderRead},{depthResource,FrameGraphUsage::ShaderRead},
                        {temporalOutResource,FrameGraphUsage::ColorAttachmentWrite},{temporalDepthResource,FrameGraphUsage::DepthAttachmentWrite}};
                    if(temporalUse)uses.push_back({temporalInResource,FrameGraphUsage::ShaderRead});
                    temporalPass=graph.AddPass("temporal-reprojection",std::move(uses),{weatherPass});
                    expectedOrder.push_back(temporalPass);
                    compositePass=graph.AddPass("hdr-tone-map",{
                        {temporalOutResource,FrameGraphUsage::ShaderRead},
                        {depthResource,FrameGraphUsage::DepthAttachmentWrite},
                        {toneOutputResource,FrameGraphUsage::ColorAttachmentWrite}
                    },{temporalPass});
                }else compositePass=graph.AddPass("hdr-tone-map",{
                    {weatherColorResource,FrameGraphUsage::ShaderRead},
                    {depthResource,FrameGraphUsage::DepthAttachmentWrite},
                    {toneOutputResource,FrameGraphUsage::ColorAttachmentWrite}
                },{weatherPass});
            } else if (hdrSceneGraphEnabled) {
                compositePass = graph.AddPass("hdr-tone-map", {
                    {colorResource, FrameGraphUsage::ShaderRead},
                    {toneOutputResource, FrameGraphUsage::ColorAttachmentWrite}}, {scenePass});
            } else if(displayAdjustmentActive){
                compositePass=graph.AddPass("sdr-display-adjustment",{
                    {colorResource,FrameGraphUsage::ShaderRead},
                    {depthResource,FrameGraphUsage::DepthAttachmentWrite},
                    {swapChainResource,FrameGraphUsage::ColorAttachmentWrite}
                },{scenePass});
            } else {
                compositePass = graph.AddPass("composite-copy", {
                    {colorResource, FrameGraphUsage::CopySource},
                    {swapChainResource, FrameGraphUsage::CopyDestination}}, {scenePass});
            }
            expectedOrder.push_back(compositePass);
            if(displayAdjustmentActive&&hdrSceneGraphEnabled){
                displayAdjustmentPass=graph.AddPass("sdr-display-adjustment",{
                    {displayAdjustmentResource,FrameGraphUsage::ShaderRead},
                    {depthResource,FrameGraphUsage::DepthAttachmentWrite},
                    {swapChainResource,FrameGraphUsage::ColorAttachmentWrite}
                },{compositePass});
                expectedOrder.push_back(displayAdjustmentPass);
            }

            std::string graphError;
            const auto resolveStart=std::chrono::steady_clock::now();
            if(frameGraphCacheEnabled_){
                if(!frameGraphCache_.Resolve(graph,graphPlan,graphError))return Fail(graphError);
            }else if(!graph.Compile(compiledGraph,graphError))return Fail(graphError);
            graphResolveNs=std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now()-resolveStart).count();
            if (!graphPlan||graphPlan->executionOrder!=expectedOrder)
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
            RecordingGuard queryGuard{device.get(), hzbQueryCommands, encoderRecoveryRequired_};
            bool queryRecorded =
                static_cast<bool>(hzbQueryCommands);
            std::string hzbError;
            if (queryRecorded)
                queryRecorded =
                    blackMeshHzb_->RecordOcclusionQueries(
                        hzbQueryCommands,
                        hzbQueriesThisFrame,
                        true, hzbError);
            if (queryRecorded)
                device->EndCommandList(hzbQueryCommands);
            const std::uint64_t querySerial =
                queryRecorded
                    ? device->Submit(hzbQueryCommands)
                    : 0u;
            queryGuard.Submitted(querySerial);
            if (!querySerial && !queryGuard.AbortNow())
                return Fail("HZB query abort requires renderer/device recreation");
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

        if(gpuSkinFrame_){
            std::vector<rhi::IDevice::OrderedBufferUpdateV1> updates;
            updates.reserve(gpuSkinBindings_.size());
            for(const auto& b:gpuSkinBindings_)updates.push_back({b->palette,0,b->pending.palette.data(),b->paletteBytes});
            if(!device->QueueOrderedBufferUpdatesV1(updates.data(),updates.size()))
                return Fail("GPU Scene skin palette updates: "+device->LastError());
        }
        const auto cpuMainCommandStart = cpuProfileNow();
        const rhi::CommandListHandle commandList = device->BeginCommandList();
        if (!commandList) return Fail(device->LastError());
        RecordingGuard frameGuard{device.get(), commandList, encoderRecoveryRequired_, true};
#if !defined(BLACK_PLATFORM_WASM)
        // Bounded test seam: abandon the newly opened encoder before touching
        // the swap chain. No GPU fault, queue submission or present is induced.
        if (EnvAnsi("BLACK_ENGINE_TEST_ABORT_ENCODER_ONCE") == "1") {
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_ABORT_ENCODER_ONCE", nullptr);
            return Fail("Injected pre-submit encoder failure");
        }
#endif
        const bool gpuTimingActive = device->SupportsGpuTimestamps() &&
            EnvAnsi("BLACK_ENGINE_DISABLE_GPU_TIMESTAMPS") != "1";
        const bool indirectDispatchEnabled =
            EnvAnsi("BLACK_ENGINE_DISABLE_INDIRECT_DISPATCH") != "1";
        if (gpuTimingActive &&
            !device->BeginGpuTimestamp(commandList, rhi::GpuTimestampScope::Frame))
            return Fail(device->LastError());
        if(gpuSkinFrame_)for(auto& b:gpuSkinBindings_)
            if(!b->Record(commandList,gpuSkinPipeline_->pipe,gpuSkinVerify_,lastError)){
                return false;
            }
        if(!RecordNativeGpuFrontiers(commandList))return Fail(device->LastError());
        if(!RecordLocalLightFrame(commandList))return false;
        const bool shadowTiming=gpuTimingActive&&sunShadowMode_&&EnvAnsi("BLACK_ENGINE_GPU_SHADOW_TIMING")=="1";
        if(shadowTiming&&!device->BeginGpuTimestamp(commandList,rhi::GpuTimestampScope::SunShadow))
            return Fail(device->LastError());
        if(!RecordSunShadowFrame(commandList))return false;
        if(shadowTiming&&!device->EndGpuTimestamp(commandList,rhi::GpuTimestampScope::SunShadow))
            return Fail(device->LastError());
        const bool pointTiming=gpuTimingActive&&pointShadowLightIndex_!=UINT32_MAX&&EnvAnsi("BLACK_ENGINE_GPU_SHADOW_TIMING")=="1";
        const bool giTiming=gpuTimingActive&&(giLive_.Ready()||giAtlas_.Ready()||giPager_.Ready());
        if(giTiming&&!device->BeginGpuTimestamp(commandList,rhi::GpuTimestampScope::GlobalIllumination))return Fail(device->LastError());
        if(giPager_.Ready()&&!giPager_.Record(commandList,pointShadowUniform_,pointShadowDirty_))return Fail("GI pager record: "+device->LastError());
        if(giAtlas_.Ready()&&!giAtlas_.Record(commandList,pointShadowUniform_,pointShadowDirty_))return Fail("GI atlas record: "+device->LastError());
        if(giLive_.Ready()&&!giLive_.Record(commandList,pointShadowUniform_,pointShadowDirty_,true,giWorldLive_?giWorldLobeOffsetBytes_:0ull,giWorldLive_?giWorldGeometryOffsetBytes_:0ull,giWorldLive_?giWorldMaskOffsetBytes_:0ull))return Fail("GI live record: "+device->LastError());
        if(giTiming&&!device->EndGpuTimestamp(commandList,rhi::GpuTimestampScope::GlobalIllumination))return Fail(device->LastError());
        if(pointTiming&&!device->BeginGpuTimestamp(commandList,rhi::GpuTimestampScope::PointShadow))return Fail(device->LastError());
        if(!RecordPointShadowFrame(commandList))return false;
        if(pointTiming&&!device->EndGpuTimestamp(commandList,rhi::GpuTimestampScope::PointShadow))return Fail(device->LastError());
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
                !device->TransitionBuffer(commandList, gpuDrivenScene.drawCountBuffer, rhi::BufferState::StorageReadWrite))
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
                const rhi::BufferHandle limits = gpuDrivenScene.hierarchyDispatchLimits[level];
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
                    !device->TransitionBuffer(commandList, nextFrontier, rhi::BufferState::StorageReadWrite) ||
                    !device->TransitionBuffer(commandList, gpuDrivenScene.visibleClustersBuffer,
                                              rhi::BufferState::StorageReadWrite) ||
                    !device->TransitionBuffer(commandList, gpuDrivenScene.nodeVisibilityBuffer,
                                              rhi::BufferState::StorageWrite) ||
                    !device->TransitionBuffer(commandList, limits, rhi::BufferState::StorageRead) ||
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
                    !device->BindStorageBuffer(commandList, 7, limits, 0, 8u * sizeof(std::uint32_t)) ||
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
                    !device->TransitionBuffer(commandList, atlas->drawCountBuffer, rhi::BufferState::StorageReadWrite))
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
                    const rhi::BufferHandle limits = atlas->sharedGeometry->dispatchLimits[level];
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
                        !device->TransitionBuffer(commandList, nextFrontier, rhi::BufferState::StorageReadWrite) ||
                        !device->TransitionBuffer(commandList, limits, rhi::BufferState::StorageRead) ||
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
                        !device->BindStorageBuffer(commandList, 6, limits, 0, 8u * sizeof(std::uint32_t)) ||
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
            if(displayAdjustmentActive&&hdrSceneGraphEnabled)
                graphResources[displayAdjustmentResource.index]=displayAdjustmentTarget_;
            if(temporalActive){
                graphResources[temporalOutResource.index]=temporalHistory_[temporalWrite];
                graphResources[temporalDepthResource.index]=temporalDepth_;
                if(temporalUse)graphResources[temporalInResource.index]=temporalHistory_[temporalIndex_];
            }
            if (weatherHdrEnabled_) {
                graphResources[weatherColorResource.index]=weatherHdrColor_;
                if(aerialCacheBuild_||aerialCacheHit_)graphResources[aerialCacheResource.index]=aerialCacheColor_;
                if(aerialCacheBuild_)graphResources[aerialCacheDepthResource.index]=aerialCacheDepth_;
                if(!planetaryFrameHit_)graphResources[weatherDepthResource.index]=weatherHdrDepth_;
                if(weatherPlanetaryHalfResActive_){
                    graphResources[planetaryTransportResource.index]=planetaryTransport_;
                    graphResources[planetaryTransportDepthResource.index]=planetaryTransportDepth_;
                }
                if(weatherCacheActive_||planetaryGradientActive_)graphResources[weatherCacheResource.index]=planetaryGradientActive_?planetaryGradientAtlas_:weatherCache_;
            }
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
                *device, commandList, *graphPlan, std::move(graphResources));
            if(EnvAnsi("BLACK_ENGINE_GRAPH_TIMING")=="1"){
                using Scope=rhi::GpuTimestampScope;
                const auto timing=[&](FrameGraphPass p,Scope scope){
                    return !p||graphExecution->EnablePassTiming(p,scope,gpuTimingActive);
                };
                if(!timing(scenePass,Scope::SceneRaster)||!timing(compositePass,Scope::Composite)||
                   !timing(temporalPass,Scope::TemporalResolve)||
                   !timing(atmosphereTransmittancePass,Scope::AtmosphereTransmittance)||
                   !timing(atmosphereMultiplePass,Scope::AtmosphereMultiple)||
                   !timing(atmosphereSkyPass,Scope::AtmosphereSky)||
                   !timing(planetaryTransportPass,Scope::PlanetaryTransport)||
                   !timing(aerialCachePass,Scope::AerialCache)||
                   // Existing weather GPU scope encloses this and its cache passes.
                   !(!weatherPass||graphExecution->EnablePassTiming(weatherPass,Scope::Weather,false)))
                    return Fail("FrameGraph timing configuration failed");
            }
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
                    atmosphereGpu_.activeSkyAltitudeMeters;
                ++atmosphereGpu_.skyViewBuilds;
            }
        }
        // Opt-in HDR alpha carries opaque coverage: clear/sky=0, actual
        // opaque geometry=1. The sky background RGB-only mask preserves 0.
        // This avoids guessing sky from forward-Z (far geometry can be ~1).
        const float clearColor[4] = {
            0.025f,0.035f,0.055f,weatherHdrEnabled_ ? 0.0f : 1.0f};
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
            device->SetPipeline(commandList,atmosphereGpu_.bakedActive
                ?atmosphereGpu_.bakedPipeline:atmosphereGpu_.backgroundPipeline);
            device->SetPushConstants(
                commandList,identity.values.data(),64);
            if(atmosphereGpu_.bakedActive){
                if(!device->BindGraphicsUniformBufferV1(commandList,10u,
                        atmosphereGpu_.bakedUniforms[atmosphereGpu_.ringCursor])||
                   !device->BindGraphicsTexture2DV1(commandList,11u,atmosphereGpu_.bakedTexture))
                    return Fail(device->LastError());
            } else if (!device->BindGraphicsUniformBufferV1(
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
        const bool queueOrderedInstance = webgpuInstancePipeline_ &&
            device->SupportsQueueOrderedInstanceUpdateV1();
        const bool canHardwareInstance = !blackHorizonClassicEnabled && batchCount > 1 &&
            rhi::HasFeature(rhi::TierFeatures(device->CapabilityTier()), rhi::Feature::Instancing) &&
            device->SupportsInstanceStream() && device->SupportsBufferUpdates() &&
            (device->SupportsCompletionWait() || queueOrderedInstance);
        const auto uploadInstanceRange=[&](rhi::BufferHandle buffer,std::uint64_t offset,
                                           const void* data,std::uint64_t bytes) {
            return queueOrderedInstance
                ? device->QueueOrderedInstanceUpdateV1(commandList,buffer,offset,data,bytes)
                : device->UpdateBuffer(buffer,offset,data,bytes);
        };

        std::uint32_t nativeBaseDrawEntities=0,nativeBaseDrawPages=0,nativeBaseDrawClusters=0;
        std::uint32_t nativeRootDrawEntities=0;std::uint64_t nativeResidentTriangles=0;
        std::uint32_t nativeMixedEntities=0,nativeMixedNodes=0,nativeMixedLeaves=0,nativeGpuEntities=0,nativeMaskEntities=0,nativeMaskSlots=0;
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
                        if(page.packedBuffer){
                            const auto& v=page.packedLayout.streams[0];
                            const auto& i=page.packedLayout.streams[1];
                            if(!device->BindVertexBufferRangeV1(commandList,page.packedBuffer,v.offset,v.bytes,sizeof(MeshVertex))||
                               !device->BindIndexBufferRangeV1(commandList,page.packedBuffer,i.offset,i.bytes))return false;
                        }else{
                            device->BindVertexBuffer(commandList,page.vertices,sizeof(MeshVertex));
                            device->BindIndexBuffer(commandList,page.indices);
                        }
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
        } else if (canHardwareInstance&&gpuDrivenScene.sharedInstances) {
            const auto slot=instanceRingCursor_;
            if(!queueOrderedInstance&&instanceRingFenceValues_[slot]>device->CompletedValue()&&
                !device->WaitForValue(instanceRingFenceValues_[slot]))return Fail(device->LastError());
            auto* packed=frameArena_.AllocateArray<math::Mat4>(batchCount);
            if(!packed)return Fail("Shared instance transform allocation failed");
            std::size_t visible=0;
            for(const auto& batch:geometryBatches){
                const auto wvp=math::Multiply(batch.world,viewProjection);
                bool outside=false;
                // Clip-space positive-support test in local coordinates.
                // Keep near-boundary and nonfinite cases; margin accounts for
                // GPU float dot products. Do not divide by W.
                for(unsigned plane=0;plane<6&&!outside;++plane){
                    const unsigned col=plane/2;
                    double upper=0,scale=0;
                    bool finite=true;
                    for(unsigned a=0;a<4;++a){
                        const double x=wvp.at(a,col),w=wvp.at(a,3);
                        const double coeff=plane==4?x:plane==5?w-x:plane%2?w-x:w+x;
                        const double lo=a==3?1.:sharedInstanceMin_[a];
                        const double hi=a==3?1.:sharedInstanceMax_[a];
                        upper+=coeff*(coeff>=0?hi:lo);
                        scale+=(std::abs(w)+std::abs(x))*(std::max)(std::abs(lo),std::abs(hi));
                        finite=finite&&std::isfinite(coeff)&&std::isfinite(upper)&&std::isfinite(scale);
                    }
                    outside=finite&&upper<-(scale*1.e-5+1.e-7);
                }
                if(!outside)packed[visible++]=wvp;
            }
            sharedInstanceVisible_=static_cast<std::uint32_t>(visible);
            cachedValidInstanceCount_=visible;
            // Do not reuse compacted indices through the ordinary dirty
            // entity-index path when eligibility changes.
            instanceRingInitialized_.fill(false);
            instanceFullUploadNeeded_=true;instanceBufferDirty_=true;
            if(visible){
                const auto bytes=visible*sizeof(math::Mat4);
                auto& buffer=instanceRingBuffers_[slot];
                if(!buffer||instanceRingCapacities_[slot]<bytes){
                    if(buffer)device->Destroy(buffer);
                    rhi::BufferDesc d{};d.sizeBytes=batchCount*sizeof(math::Mat4);
                    d.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
                    d.residency=rhi::MemoryResidency::HostVisible;d.persistentMap=true;
                    buffer=device->CreateBuffer(d);
                    if(!buffer)return Fail(device->LastError());
                    instanceRingCapacities_[slot]=d.sizeBytes;
                }
                if(!uploadInstanceRange(buffer,0,packed,bytes))return Fail(device->LastError());
                bufferUpdateBytes_+=bytes;
                const auto& m=geometryBatches.front().activeMesh;
                const math::Mat4 zero{};
                if(queueOrderedInstance)device->SetPipeline(commandList,webgpuInstancePipeline_);
                device->SetPushConstants(commandList,zero.values.data(),64);
                device->BindInstanceBuffer(commandList,buffer,sizeof(math::Mat4));
                device->BindVertexBuffer(commandList,m.vertices,sizeof(MeshVertex));
                device->BindIndexBuffer(commandList,m.indices);
                device->DrawIndexedInstanced(commandList,m.indexCount,static_cast<std::uint32_t>(visible),0);
                ++instancedDrawCalls_;instancesSubmitted_+=visible;
                device->BindInstanceBuffer(commandList,{},0);
                if(queueOrderedInstance)device->SetPipeline(commandList,pipeline);
            }
        } else if (canHardwareInstance) {
            // Dirty transforms are tracked per entity and per ring slot by
            // RefreshTransforms. Do not expand the global "some data changed"
            // flag into a full-ring invalidation: that would turn one transform
            // edit into O(scene size) uploads on every slot.
            const std::size_t activeSlot = instanceRingCursor_;
            if (!queueOrderedInstance && instanceRingFenceValues_[activeSlot] > device->CompletedValue() &&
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
                            if (!uploadInstanceRange(activeInstanceBuffer, 0, packedWvps, bytesNeeded))
                                return Fail(device->LastError());
                            bufferUpdateBytes_ += bytesNeeded;
                        }
                    }
                    instanceFullUploadNeeded_ = false;
                    std::fill(instanceRingDirtyMasks_[activeSlot].begin(),
                              instanceRingDirtyMasks_[activeSlot].end(), std::uint8_t{0});
                } else if (cachedValidInstanceCount_ > 0) {
                    // Catch this slot up using its private dirty mask. Native
                    // mappings require the prior fence; the WebGPU path uses
                    // queue-ordered pre-use writes instead.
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
                        if (!uploadInstanceRange(activeInstanceBuffer, byteOffset,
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
                    if (!uploadInstanceRange(activeInstanceBuffer, byteOffset,
                                              updatedWvp.values.data(), sizeof(math::Mat4)))
                        return Fail(device->LastError());
                    bufferUpdateBytes_ += sizeof(math::Mat4);
                    instanceRingDirtyMasks_[activeSlot][entityIdx] = 0;
                }
                instanceRingTransformRevisions_[activeSlot] = scene.TransformRevision();
            }

            if (cachedValidInstanceCount_ > 0 && activeInstanceBuffer) {
                const math::Mat4 zeroMatrix{};
                if(queueOrderedInstance)device->SetPipeline(commandList,webgpuInstancePipeline_);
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
                if(queueOrderedInstance)device->SetPipeline(commandList,pipeline);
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
                // Bounds refer to immutable source vertices only. LOD/atlas,
                // GPU-deformed instances and uncertain transforms stay on
                // their existing paths instead of risking disappearing draws.
                if(candidate.boundsValid&&!candidate.blackMeshLodEnabled&&!candidate.atlasDriven&&
                   candidate.materialAlphaMode==horizon::AlphaModeV1::Opaque&&
                   candidate.activeCpuMesh==candidate.sourceMesh&&candidate.activeMesh.vertices==candidate.mesh.vertices&&
                   render::OutsideSceneClipBoundsV1(candidate.boundsMinLocal,candidate.boundsMaxLocal,
                         math::Multiply(candidate.world,viewProjection))){
                    ++classicBoundsCulled_;continue;
                }
                const bool transparentClassicMaterial=
                    candidate.materialAlphaMode==horizon::AlphaModeV1::Blend &&
                    candidate.sourceMesh && candidate.sourceMesh->material &&
                    !candidate.atlasDriven && !candidate.blackMeshLodEnabled;
                if(transparentClassicMaterial){
                    const auto worldCenter=math::TransformPoint(candidate.materialSortCenterLocal,candidate.world);
                    transparentDrawOrder_.push_back({batchIndex,math::TransformPoint(worldCenter,view).z});
                }else if(candidate.materialAlphaMode==horizon::AlphaModeV1::Blend)
                    return Fail("Blended material cannot use an opaque atlas or LOD fallback");
                else classicDrawOrder_.push_back(batchIndex);
            }
            // Compute each depth once; finite exact comparisons avoid the
            // non-transitive epsilon ordering trap. Stable tie by batch index.
            std::sort(transparentDrawOrder_.begin(),transparentDrawOrder_.end(),
                      horizon::TransparentBackToFrontV1);
            for(const auto& key:transparentDrawOrder_)classicDrawOrder_.push_back(key.index);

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
                const bool translucent=horizon::MaterialCoverageV1(batch.materialAlphaMode)==horizon::SceneCoverageV1::Translucent;
                if(translucent&&!texturedDraw)
                    return Fail("Blended material has no valid textured draw or transform");
                bool nativeBaseMaterialBound=false;
                if (emissiveNormalMappedDraw) {
                    horizon::GpuTangentFrameV1 gpuFrame{};
                    if (horizon::PackTangentFrameV1(batch.world,gpuFrame)) {
                        ++horizonMaterialFamilyDrawsV1_[3];
                        ++blackHorizonLitDrawCalls_;
                        if(pbrWorkSkipActive_)++pbrWorkSkipDraws_;
                        if(localLightMode_&&localLightCount_)++localLightDraws_;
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
                                commandList,9,activeSurfaceSceneLightingBuffer_) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,6,batch.materialNormal) ||
                            !device->BindGraphicsCubeV1(
                                commandList,7,blackHorizonFallbackEnvironment) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,8,batch.materialEmissive) ||
                            (localLightMode_&&(!device->BindGraphicsStorageBufferV1(commandList,10,localLightsBuffer_)||
                                !device->BindGraphicsStorageBufferV1(commandList,11,localLightGridBuffer_)))||
                            (sunShadowMode_&&(!device->BindGraphicsTexture2DV1(commandList,12,sunShadowDepth_)||
                                !device->BindGraphicsUniformBufferV1(commandList,13,sunShadowUniform_)))||
                            (pointShadowLightIndex_!=UINT32_MAX&&(!device->BindGraphicsTexture2DV1(commandList,14,pointShadowDepth_)||!device->BindGraphicsStorageBufferV1(commandList,15,pointShadowUniform_))))
                            return Fail(
                                "Black-Horizon emissive normal-map draw binding: " +
                                device->LastError());
                    } else {
                        if(translucent)return Fail("Blended material transform cannot be packed");
                        device->SetPipeline(commandList,pipeline);
                        device->SetPushConstants(
                            commandList,worldViewProjection.values.data(),64);
                    }
                } else if (emissiveDraw) {
                    horizon::GpuNormalMatrixV1 gpuNormal{};
                    if (horizon::PackNormalMatrixV1(batch.world,gpuNormal)) {
                        ++horizonMaterialFamilyDrawsV1_[2];
                        ++blackHorizonLitDrawCalls_;
                        if(localLightMode_&&localLightCount_)++localLightDraws_;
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
                                commandList,9,activeSurfaceSceneLightingBuffer_) ||
                            !device->BindGraphicsCubeV1(
                                commandList,7,blackHorizonFallbackEnvironment) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,8,batch.materialEmissive) ||
                            (localLightMode_&&(!device->BindGraphicsStorageBufferV1(commandList,10,localLightsBuffer_)||
                                !device->BindGraphicsStorageBufferV1(commandList,11,localLightGridBuffer_)))||
                            (sunShadowMode_&&(!device->BindGraphicsTexture2DV1(commandList,12,sunShadowDepth_)||
                                !device->BindGraphicsUniformBufferV1(commandList,13,sunShadowUniform_)))||
                            (pointShadowLightIndex_!=UINT32_MAX&&(!device->BindGraphicsTexture2DV1(commandList,14,pointShadowDepth_)||!device->BindGraphicsStorageBufferV1(commandList,15,pointShadowUniform_))))
                            return Fail(
                                "Black-Horizon emissive textured draw binding: " +
                                device->LastError());
                    } else {
                        if(translucent)return Fail("Blended material transform cannot be packed");
                        device->SetPipeline(commandList,pipeline);
                        device->SetPushConstants(
                            commandList,worldViewProjection.values.data(),64);
                    }
                } else if (normalMappedDraw) {
                    horizon::GpuTangentFrameV1 gpuFrame{};
                    if (horizon::PackTangentFrameV1(batch.world,gpuFrame)) {
                        ++horizonMaterialFamilyDrawsV1_[1];
                        ++blackHorizonLitDrawCalls_;
                        if(localLightMode_&&localLightCount_)++localLightDraws_;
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
                                commandList,9,activeSurfaceSceneLightingBuffer_) ||
                            !device->BindGraphicsTexture2DV1(
                                commandList,6,batch.materialNormal) ||
                            !device->BindGraphicsCubeV1(
                                commandList,7,blackHorizonFallbackEnvironment) ||
                            (localLightMode_&&(!device->BindGraphicsStorageBufferV1(commandList,10,localLightsBuffer_)||
                                !device->BindGraphicsStorageBufferV1(commandList,11,localLightGridBuffer_)))||
                            (sunShadowMode_&&(!device->BindGraphicsTexture2DV1(commandList,12,sunShadowDepth_)||
                                !device->BindGraphicsUniformBufferV1(commandList,13,sunShadowUniform_)))||
                            (pointShadowLightIndex_!=UINT32_MAX&&(!device->BindGraphicsTexture2DV1(commandList,14,pointShadowDepth_)||!device->BindGraphicsStorageBufferV1(commandList,15,pointShadowUniform_))))
                            return Fail(
                                "Black-Horizon normal-mapped draw binding: " +
                                device->LastError());
                        nativeBaseMaterialBound=true;
                    } else {
                        if(translucent)return Fail("Blended material transform cannot be packed");
                        device->SetPipeline(commandList,pipeline);
                        device->SetPushConstants(
                            commandList,worldViewProjection.values.data(),64);
                    }
                } else if (texturedDraw) {
                    horizon::GpuNormalMatrixV1 gpuNormal{};
                    if (horizon::PackNormalMatrixV1(batch.world, gpuNormal)) {
                        ++horizonMaterialFamilyDrawsV1_[0];
                        ++blackHorizonLitDrawCalls_;
                        if(localLightMode_&&localLightCount_)++localLightDraws_;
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
                                commandList,9,activeSurfaceSceneLightingBuffer_) ||
                            !device->BindGraphicsCubeV1(
                                commandList,7,blackHorizonFallbackEnvironment) ||
                            (localLightMode_&&(!device->BindGraphicsStorageBufferV1(commandList,10,localLightsBuffer_)||
                                !device->BindGraphicsStorageBufferV1(commandList,11,localLightGridBuffer_)))||
                            (sunShadowMode_&&(!device->BindGraphicsTexture2DV1(commandList,12,sunShadowDepth_)||
                                !device->BindGraphicsUniformBufferV1(commandList,13,sunShadowUniform_)))||
                            (pointShadowLightIndex_!=UINT32_MAX&&(!device->BindGraphicsTexture2DV1(commandList,14,pointShadowDepth_)||!device->BindGraphicsStorageBufferV1(commandList,15,pointShadowUniform_))))
                            return Fail("Black-Horizon textured draw binding: " +
                                        device->LastError());
                        nativeBaseMaterialBound=true;
                    } else {
                        if(translucent)return Fail("Blended material transform cannot be packed");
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
                        // The classic material preview uses reserved
                        // directional-light push-constant fields:
                        // direction.w = scalar extinction/m, ambient.w =
                        // metres/world-unit, parameters.yzw = RGB single-
                        // scattered source radiance. Sky and textured
                        // material layouts are deliberately unaffected.
                        if (aerialPreviewMetersPerWorldUnit_>0.0f &&
                            activeSceneAtmosphere_.enabled) {
                            gpuLight.directionToLight[3]=
                                activeAerialPreview_.extinctionPerMeter;
                            gpuLight.ambientRadiance[3]=
                                aerialPreviewMetersPerWorldUnit_;
                            for (int c=0;c<3;++c)
                                gpuLight.parameters[c+1]=
                                    activeAerialPreview_.sourceRadiance[c];
                        }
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
                if(nativeBaseMaterialBound){
                    bool used=false;
                    if(!DrawNativeBaseRaster(commandList,batch,scene,normalMappedDraw,used,nativeBaseDrawPages,nativeBaseDrawClusters,nativeRootDrawEntities,nativeResidentTriangles,nativeMixedEntities,nativeMixedNodes,nativeMixedLeaves,nativeGpuEntities,nativeMaskEntities,nativeMaskSlots))
                        return Fail("Native streamed base material draw: "+device->LastError());
                    if(used){
                        ++nativeBaseDrawEntities;
                        lastVertexBuffer={};lastIndexBuffer={};lastVertexStride=0;
                        continue;
                    }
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
            if(captureEditorDepth){
                // Restore the graph's declared attachment state before the
                // next graph pass; the tone map may clear this same depth.
                if(!device->TransitionTexture(commandList,depth,rhi::TextureState::CopySource)||
                   !device->TransitionBuffer(commandList,editorDepthBuffer_,rhi::BufferState::CopyDestination)||
                   !device->CopyTextureToBuffer(commandList,depth,editorDepthBuffer_,0,editorDepthPitch)||
                   !device->TransitionBuffer(commandList,editorDepthBuffer_,rhi::BufferState::HostRead)||
                   !device->TransitionTexture(commandList,depth,rhi::TextureState::DepthAttachment))
                    return Fail("Editor scene depth copy: "+device->LastError());
            }
            if (weatherHdrEnabled_ && !planetaryFrameHit_) {
                if(gpuTimingActive && !device->BeginGpuTimestamp(commandList,rhi::GpuTimestampScope::Weather))
                    return Fail("Weather timestamp begin: "+device->LastError());
                if(!RecordSolarGpu(commandList)||!RecordSolarMotion(commandList))return Fail("Solar cache dispatch: "+device->LastError());
                if(weatherPlanetaryHalfResActive_){
                    if(!graphExecution->BeginPass(planetaryTransportPass,graphError))return Fail(graphError);
                    const float invalid[4]={0,0,0,-1};
                    if(!device->BeginTextureRenderPass(commandList,planetaryTransport_,planetaryTransportDepth_,invalid))
                        return Fail("Planetary transport pass: "+device->LastError());
                    device->SetViewport(commandList,(width+1)/2,(height+1)/2);
                    device->SetPipeline(commandList,weatherPipeline_);
                    const auto identity=math::Identity();
                    device->SetPushConstants(commandList,identity.values.data(),64);
                    if(!device->BindGraphicsTexture2DV1(commandList,3,frameColor)||
                       !device->BindGraphicsTexture2DV1(commandList,7,depth)||
                       !device->BindGraphicsTexture2DV1(commandList,8,frameColor)||
                       !device->BindGraphicsUniformBufferV1(commandList,5,activeWeatherUniform_))
                        return Fail("Planetary transport bindings: "+device->LastError());
                    device->BindVertexBuffer(commandList,hdrCompositeVertices,sizeof(MeshVertex));
                    device->BindIndexBuffer(commandList,hdrCompositeIndices);
                    device->DrawIndexed(commandList,3);
                    device->EndRenderPass(commandList);
                    if(!graphExecution->EndPass(planetaryTransportPass,graphError))return Fail(graphError);
                }
                if(aerialCacheBuild_){
                    if(!graphExecution->BeginPass(aerialCachePass,graphError))return Fail(graphError);
                    const float invalid[4]={0,0,0,-1};
                    if(!device->BeginTextureRenderPass(commandList,aerialCacheColor_,aerialCacheDepth_,invalid))return Fail(device->LastError());
                    device->SetViewport(commandList,aerialCacheExtent_.width,aerialCacheExtent_.height);
                    device->SetPipeline(commandList,aerialCacheBuildPipeline_);
                    const auto identity=math::Identity();device->SetPushConstants(commandList,identity.values.data(),64);
                    if(!device->BindGraphicsTexture2DV1(commandList,3,frameColor)||
                       !device->BindGraphicsTexture2DV1(commandList,7,depth)||
                       !device->BindGraphicsUniformBufferV1(commandList,5,activeWeatherUniform_)||
                       !device->BindGraphicsUniformBufferV1(commandList,9,activeSceneLightingBuffer_)||
                       !device->BindGraphicsUniformBufferV1(commandList,10,atmosphereGpu_.activeAtmosphereUniform)||
                       !device->BindGraphicsTexture2DV1(commandList,11,atmosphereGpu_.transmittance)||
                       !device->BindGraphicsTexture2DV1(commandList,12,atmosphereGpu_.multipleScattering))
                        return Fail("Aerial cache build bindings: "+device->LastError());
                    device->BindVertexBuffer(commandList,hdrCompositeVertices,sizeof(MeshVertex));
                    device->BindIndexBuffer(commandList,hdrCompositeIndices);device->DrawIndexed(commandList,3);
                    device->EndRenderPass(commandList);
                    if(!graphExecution->EndPass(aerialCachePass,graphError))return Fail(graphError);
                }
                if (!graphExecution->BeginPass(weatherPass,graphError))
                    return Fail(graphError);
                const float black[4]={0.0f,0.0f,0.0f,1.0f};
                if(!device->BeginTextureRenderPass(
                       commandList,weatherHdrColor_,weatherHdrDepth_,black))
                    return Fail("H3.6B weather render pass: "+device->LastError());
                device->SetViewport(commandList,width,height);
                device->SetPipeline(commandList,(aerialCacheBuild_||aerialCacheHit_)?aerialCachePipeline_:aerialPlanetaryActive_?(solarGpuActive_?(jointReplayProbeSelected_?aerialPlanetaryReplayProbeSolarPipeline_:jointOpaqueSolarSelected_?aerialPlanetaryOpaqueSolarPipeline_:jointEmptySolarSelected_?aerialPlanetaryEmptySolarPipeline_:(jointGradientSolarSelected_?aerialPlanetaryGradientSolarPipeline_:(jointCoherentSolarSelected_?aerialPlanetaryCoherentSolarPipeline_:(jointSparseSolarSelected_?aerialPlanetarySparseSolarPipeline_:aerialPlanetarySolarPipeline_)))):aerialPlanetaryPipeline_):aerialFogActive_?aerialFogPipeline_:aerialPerspectiveActive_?aerialPerspectivePipeline_:solarMotionActive_?solarMotionGraphics_:solarGpuActive_?(solarBatchedEnabled_?solarBatchedGraphics_:solarEmptyKey_?solarEmptyGraphics_:(solarTerminateEnabled_?solarTerminateGraphics_:(solarCoherentEnabled_?solarCoherentGraphics_:(solarSharedEnabled_?solarSharedGraphics_:solarGpuGraphics_)))):(planetarySpecializationActive_?(planetaryExperimentalActive_?planetaryExperimentalPipeline_:planetaryReferencePipeline_):weatherSimpleActive_?weatherSimplePipeline_:weatherPipeline_));
                const auto identity=math::Identity();
                device->SetPushConstants(commandList,identity.values.data(),64);
                if(!device->BindGraphicsTexture2DV1(commandList,3,frameColor) ||
                   !device->BindGraphicsTexture2DV1(commandList,7,depth) ||
                   ((!aerialPerspectiveActive_||jointGradientSolarSelected_||jointEmptySolarSelected_)&&!device->BindGraphicsTexture2DV1(commandList,8,(jointGradientSolarSelected_||jointEmptySolarSelected_)?planetaryGradientAtlas_:(weatherPlanetaryHalfResActive_?planetaryTransport_:(planetaryGradientActive_?planetaryGradientAtlas_:(weatherCacheActive_?weatherCache_:frameColor))))) ||
                   !device->BindGraphicsUniformBufferV1(
                       commandList,5,activeWeatherUniform_))
                    return Fail("H3.6B weather bindings: "+device->LastError());
                if((aerialCacheBuild_||aerialCacheHit_)&&!device->BindGraphicsTexture2DV1(commandList,8,aerialCacheColor_))
                    return Fail("Aerial transport cache bindings: "+device->LastError());
                if(aerialPerspectiveActive_&&(!device->BindGraphicsUniformBufferV1(commandList,9,activeSceneLightingBuffer_)||
                    !device->BindGraphicsUniformBufferV1(commandList,10,atmosphereGpu_.activeAtmosphereUniform)||
                    !device->BindGraphicsTexture2DV1(commandList,11,atmosphereGpu_.transmittance)||
                    !device->BindGraphicsTexture2DV1(commandList,12,atmosphereGpu_.multipleScattering)))
                    return Fail("Aerial perspective bindings: "+device->LastError());
                if(solarGpuActive_&&(!device->BindGraphicsStorageBufferV1(commandList,aerialPlanetaryActive_?14:10,solarRingActive_?solarRing_[solarRingSlot_].optical:solarGpuOptical_)||
                    !device->BindGraphicsStorageBufferV1(commandList,aerialPlanetaryActive_?15:11,solarRingActive_?solarRing_[solarRingSlot_].table:solarGpuTable_)))return Fail("Solar cache fragment bindings: "+device->LastError());
                if(solarMotionActive_&&!device->BindGraphicsStorageBufferV1(commandList,12,solarMotionBuffer_))
                    return Fail("Motion history fragment binding: "+device->LastError());
                device->BindVertexBuffer(
                    commandList,hdrCompositeVertices,sizeof(MeshVertex));
                device->BindIndexBuffer(commandList,hdrCompositeIndices);
                device->DrawIndexed(commandList,3);
                device->EndRenderPass(commandList);
                if(!graphExecution->EndPass(weatherPass,graphError))
                    return Fail(graphError);
                if(gpuTimingActive && !device->EndGpuTimestamp(commandList,rhi::GpuTimestampScope::Weather))
                    return Fail("Weather timestamp end: "+device->LastError());
            }
            if(temporalActive){
                if(!graphExecution->BeginPass(temporalPass,graphError))return Fail(graphError);
                const float invalid[4]={0,0,0,1};
                if(!device->BeginTextureRenderPass(commandList,temporalHistory_[temporalWrite],temporalDepth_,invalid))
                    return Fail("Temporal resolve pass: "+device->LastError());
                device->SetViewport(commandList,width,height);device->SetPipeline(commandList,temporalPipeline_);
                const auto identity=math::Identity();device->SetPushConstants(commandList,identity.values.data(),64);
                const auto prior=temporalUse?temporalHistory_[temporalIndex_]:weatherHdrColor_;
                if(!device->BindGraphicsTexture2DV1(commandList,0,weatherHdrColor_)||
                   !device->BindGraphicsTexture2DV1(commandList,1,depth)||
                   !device->BindGraphicsTexture2DV1(commandList,2,prior)||
                   !device->BindGraphicsTexture2DV1(commandList,3,prior)||
                   !device->BindGraphicsUniformBufferV1(commandList,4,temporalUniform))
                    return Fail("Temporal resolve bindings: "+device->LastError());
                device->BindVertexBuffer(commandList,hdrCompositeVertices,sizeof(MeshVertex));
                device->BindIndexBuffer(commandList,hdrCompositeIndices);device->DrawIndexed(commandList,3);
                device->EndRenderPass(commandList);
                if(!graphExecution->EndPass(temporalPass,graphError))return Fail(graphError);
            }
            if (!graphExecution->BeginPass(compositePass, graphError)) return Fail(graphError);
            if (offscreenReplay_&&!replayToneTargetEnabled_) {
                // HDR output precedes tone mapping. Retain logical graph
                // accounting, but issue no WSI composite/acquire commands.
            } else if (hdrSceneGraphEnabled) {
                const float black[4] = {0.0f,0.0f,0.0f,1.0f};
                if(replayToneTargetEnabled_){
                    if(!device->TransitionTexture(commandList,replayToneTarget_,rhi::TextureState::ColorAttachment)||
                       !device->TransitionTexture(commandList,depth,rhi::TextureState::DepthAttachment)||
                       !device->BeginTextureRenderPass(commandList,replayToneTarget_,depth,black))
                        return Fail("Replay offscreen tone-map pass: "+device->LastError());
                }else if(displayAdjustmentActive){
                    if(!device->BeginTextureRenderPass(commandList,displayAdjustmentTarget_,depth,black))
                        return Fail("HDR composite display target: "+device->LastError());
                }else if (!device->BeginRenderPass(commandList,swapChain,depth,black))
                    return Fail("HDR composite swap-chain pass: " + device->LastError());
                device->SetViewport(commandList,width,height);
                device->SetPipeline(commandList,hdrCompositePipeline);
                const auto identity = math::Identity();
                device->SetPushConstants(commandList,identity.values.data(),64);
                device->BindVertexBuffer(
                    commandList,hdrCompositeVertices,sizeof(MeshVertex));
                device->BindIndexBuffer(commandList,hdrCompositeIndices);
                if (!device->BindSampledColorTextureV1(
                        commandList,temporalActive?temporalHistory_[temporalWrite]:(weatherHdrEnabled_?weatherHdrColor_:frameColor)))
                    return Fail("HDR scene texture binding: " + device->LastError());
                device->DrawIndexed(commandList,3);
                device->EndRenderPass(commandList);
                if(replayToneTargetEnabled_&&!offscreenReplay_){
                    if(!device->TransitionTexture(commandList,replayToneTarget_,rhi::TextureState::CopySource)||
                       !device->CopyTextureToSwapChain(commandList,replayToneTarget_,swapChain))
                        return Fail("Replay tone target present copy: "+device->LastError());
                }
            } else if(displayAdjustmentActive){
                if(!RecordDisplayAdjustment(commandList,frameColor))return false;
            } else {
                if (!device->CopyTextureToSwapChain(commandList, frameColor, swapChain))
                    return Fail(device->LastError());
            }
            if (!graphExecution->EndPass(compositePass, graphError)) return Fail(graphError);
            if(displayAdjustmentActive&&hdrSceneGraphEnabled){
                if(!graphExecution->BeginPass(displayAdjustmentPass,graphError))return Fail(graphError);
                if(!RecordDisplayAdjustment(commandList,displayAdjustmentTarget_))return false;
                if(!graphExecution->EndPass(displayAdjustmentPass,graphError))return Fail(graphError);
            }
            if (!graphExecution->Complete(graphError)) return Fail(graphError);
            for(const auto& t:graphExecution->Timings())
                std::printf("GRAPH_CPU_TIMING scope=%u ns=%llu\n",unsigned(t.scope),
                    static_cast<unsigned long long>(t.cpuNanoseconds));
            // Verification-only copy after the graph has finished consuming
            // scene color. Restore its declared final shader-readable state.
            const auto captureColor=verificationWeatherHdr_&&weatherHdrEnabled_?weatherHdrColor_:frameColor;
            if(captureLinear&&(!device->TransitionTexture(commandList,captureColor,rhi::TextureState::CopySource)||
                !device->TransitionBuffer(commandList,verificationHdrBuffer_,rhi::BufferState::CopyDestination)||
                !device->CopyTextureToBuffer(commandList,captureColor,verificationHdrBuffer_,0,hdrRowPitch)||
                !device->TransitionBuffer(commandList,verificationHdrBuffer_,rhi::BufferState::HostRead)||
                !device->TransitionTexture(commandList,captureColor,rhi::TextureState::ShaderRead)))return Fail(device->LastError());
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
        // Queue-ordered updates require both allocations to finish in COMMON/
        // Undefined. Static frames transition back for reads without rebuilding.
        if(localLightOrdered_&&(!device->TransitionBuffer(commandList,localLightsBuffer_,rhi::BufferState::Undefined)||
            !device->TransitionBuffer(commandList,localLightGridBuffer_,rhi::BufferState::Undefined)))return Fail(device->LastError());
        if(captureLuts){
            const rhi::TextureHandle textures[]={atmosphereGpu_.transmittance,atmosphereGpu_.multipleScattering,atmosphereGpu_.skyView};
            constexpr unsigned widths[]={horizon::kAtmosphereTransmittanceLutWidthV1,horizon::kAtmosphereMultipleScatteringLutWidthV1,horizon::kAtmosphereSkyViewLutWidthV1};
            constexpr unsigned heights[]={horizon::kAtmosphereTransmittanceLutHeightV1,horizon::kAtmosphereMultipleScatteringLutHeightV1,horizon::kAtmosphereSkyViewLutHeightV1};
            for(unsigned i=0;i<3;++i){
                const unsigned pitch=(widths[i]*8u+255u)&~255u;
                if(!atmosphereLutReadback_[i]){
                    rhi::BufferDesc b{};b.sizeBytes=std::uint64_t(pitch)*heights[i];
                    b.usage=static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);b.residency=rhi::MemoryResidency::Readback;
                    atmosphereLutReadback_[i]=device->CreateBuffer(b);
                }
                if(!atmosphereLutReadback_[i]||!device->TransitionTexture(commandList,textures[i],rhi::TextureState::CopySource)||
                    !device->TransitionBuffer(commandList,atmosphereLutReadback_[i],rhi::BufferState::CopyDestination)||
                    !device->CopyTextureToBuffer(commandList,textures[i],atmosphereLutReadback_[i],0,pitch)||
                    !device->TransitionBuffer(commandList,atmosphereLutReadback_[i],rhi::BufferState::HostRead)||
                    !device->TransitionTexture(commandList,textures[i],rhi::TextureState::ShaderRead))return Fail("Atmosphere LUT verification copy: "+device->LastError());
            }
        }
        if(solarOpticalVerify_&&solarGpuActive_&&verificationReadbackEnabled){
            if(solarOpticalReadbackCapacity_<solarGpuOpticalBytes_){
                if(solarOpticalReadback_)device->Destroy(solarOpticalReadback_);
                rhi::BufferDesc d{};d.sizeBytes=solarGpuOpticalBytes_;
                d.usage=static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
                d.residency=rhi::MemoryResidency::Readback;solarOpticalReadback_=device->CreateBuffer(d);
                solarOpticalReadbackCapacity_=solarOpticalReadback_?d.sizeBytes:0;
            }
            const auto optical=solarRingActive_?solarRing_[solarRingSlot_].optical:solarGpuOptical_;
            if(!solarOpticalReadback_||!device->TransitionBuffer(commandList,optical,rhi::BufferState::CopySource)||
                !device->TransitionBuffer(commandList,solarOpticalReadback_,rhi::BufferState::CopyDestination)||
                !device->CopyBuffer(commandList,optical,0,solarOpticalReadback_,0,solarGpuOpticalBytes_)||
                !device->TransitionBuffer(commandList,solarOpticalReadback_,rhi::BufferState::HostRead)||
                !device->TransitionBuffer(commandList,optical,rhi::BufferState::FragmentStorageRead))
                return Fail("Solar optical diagnostic copy: "+device->LastError());
        }
        if(solarMotionActive_&&solarMotionDebug_&&verificationReadbackEnabled){
            if(!solarMotionReadback_){
                rhi::BufferDesc d{};d.sizeBytes=solarMotionBytes_;d.usage=static_cast<std::uint16_t>(rhi::BufferUsage::CopyDestination);
                d.residency=rhi::MemoryResidency::Readback;solarMotionReadback_=device->CreateBuffer(d);
            }
            if(!solarMotionReadback_||!device->TransitionBuffer(commandList,solarMotionBuffer_,rhi::BufferState::CopySource)||
                !device->TransitionBuffer(commandList,solarMotionReadback_,rhi::BufferState::CopyDestination)||
                !device->CopyBuffer(commandList,solarMotionBuffer_,0,solarMotionReadback_,0,solarMotionBytes_)||
                !device->TransitionBuffer(commandList,solarMotionReadback_,rhi::BufferState::HostRead)||
                !device->TransitionBuffer(commandList,solarMotionBuffer_,rhi::BufferState::FragmentStorageRead))return Fail("Motion history diagnostic copy: "+device->LastError());
        }
        if (gpuTimingActive &&
            !device->EndGpuTimestamp(commandList, rhi::GpuTimestampScope::Frame))
            return Fail(device->LastError());
        device->EndCommandList(commandList);
        const auto cpuMainSubmitStart=cpuProfileNow();
        const std::uint64_t fence = device->Submit(commandList);
        frameGuard.Submitted(fence);
        SubmitNativeGpuFrontiers(fence);
        const auto cpuMainSubmitNs=cpuProfileNsSince(cpuMainSubmitStart);
        if(fence){
            if(temporalActive){
                temporalIndex_=temporalWrite;temporalReady_[temporalWrite]=true;temporalHasPrevious_=true;
                temporalSceneKey_=temporalKey;temporalPreviousVp_=viewProjection;
                temporalPreviousProjection_=projection;temporalPreviousView_=view;
                temporalPreviousWeatherTime_=weatherTimeSeconds_;
            }
            localLightPending_=false;
            if(sunClipmapCache_&&!sunClipmapPlanHit_){
                sunClipmapCommittedKey_=sunShadowPendingKey_;
                sunClipmapCommittedBounds_=sunClipmapPendingBounds_;
                sunClipmapCommittedTable_=sunClipmapPendingTable_;
                sunClipmapCommittedPlan_=std::move(sunClipmapPlan_);
                sunClipmapCommittedSlots_=sunClipmapSlots_;
                sunClipmapCommittedPhysicalPages_=sunClipmapPhysicalPages_;
                sunClipmapCommittedUndemanded_=sunClipmapUndemanded_;
                sunClipmapCommittedDormant_=sunClipmapDormant_;
                sunClipmapCommittedDemanded_=sunClipmapDemanded_;
                if(sunClipmapPersistent_){
                    sunClipmapTileHistory_=sunClipmapPendingHistory_;
                    ++sunClipmapHistoryClock_;
                    sunClipmapCommittedHistoryRetained_=sunClipmapHistoryRetained_;
                    sunClipmapCommittedClearTile_=sunClipmapSharedEmptySlot_!=UINT32_MAX;
                }
                if(!sunClipmapPanHit_)sunClipmapCommittedCasters_.swap(sunClipmapPendingCasters_);
                sunClipmapCommittedScene_=sunClipmapPendingScene_;
                sunClipmapCommittedActive_=sunShadowActive_;
                sunClipmapValid_=true;
            }
            if(sunClipmapCache_&&sunClipmapPlanHit_)sunClipmapValid_=true;
            if(sunShadowCacheEnabled_&&sunShadowRecorded_){
                sunShadowCommittedKey_=sunShadowPendingKey_;
                sunShadowCacheValid_=true;
            }
        }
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
            bool offscreen = false;
            std::uint64_t serial = 0;
            ~SubmittedFramePresentGuard() {
                if (active && device) {
                    if (offscreen) {
                        if (device->WaitForValue(serial))
                            (void)device->FinishOffscreenReplayFrameV1(serial);
                    } else (void)device->Present(swapChain);
                }
            }
        } submittedFramePresentGuard{device.get(), swapChain, true, offscreenReplay_, fence};
        if (offscreenFrameGraphEnabled) {
            // Submitted work cannot be cancelled by the pre-submit lease
            // guard. A bookkeeping error must keep the slot protected.
            transientLeaseActive = false;
            if (!transientTextures.MarkSubmitted(frameColor, fence))
                return Fail("Transient texture submission lease rejected");
        }
        if(gpuSkinFrame_)gpuSkinLastFence_=fence;
        if(giPager_.Ready()&&!giPager_.Submitted(fence))return Fail("GI pager submission fence");
        if(giAtlas_.Ready()&&!giAtlas_.Submitted(fence))return Fail("GI atlas submission fence");
        if(giLive_.Ready()&&!giLive_.Submitted(fence))return Fail("GI live submission fence");
        if(aerialCacheEligible_){
            aerialCacheCandidate_=true;aerialCacheCameraKey_=AerialCacheCameraKey();
            aerialCacheAtmosphere_=scene.AtmosphereV1();
            aerialCacheSunDirection_=scene.LightingV1().sun.directional.directionToLight;
            aerialCacheSunEnabled_=scene.LightingV1().sun.enabled;
            aerialDepthStable_=aerialDepthPending_==aerialDepthLast_?
                (std::min)(aerialDepthStable_+1,1000u):1u;
            aerialDepthLast_=aerialDepthPending_;
            if(aerialCacheBuild_){
                aerialCacheValid_=true;++aerialCacheBuilds_;
                aerialDepthBuilt_=aerialDepthPending_;aerialDepthAge_=0;
                if(aerialRefreshBuild_)++aerialRefreshes_;
            }else aerialDepthAge_=(std::min)(aerialDepthAge_+1,1000u);
            if(aerialCacheHit_)++aerialCacheHits_;
            if(aerialCacheBuild_||aerialCacheHit_)aerialCacheFence_=fence;
        }
        if(solarMotionActive_){solarMotionFence_=fence;solarMotionValid_=true;++solarMotionAge_;
            if(solarMotionBuild_)++solarMotionBuilds_;else ++solarMotionReuses_;}
        if(planetaryGradientActive_)planetaryGradientFence_=fence;
        if(solarGpuActive_){if(solarRingActive_)solarRing_[solarRingSlot_].fence=fence;solarGpuFence_=fence;solarGpuValid_=true;solarEmptyTableTransition_=false;if(!solarGpuHit_)++solarGpuBuilds_;}
        if(pointShadowLightIndex_!=UINT32_MAX){pointShadowFence_=fence;if(pointShadowDirty_){pointShadowAtlas_=std::move(pointShadowPendingAtlas_);pointShadowKey_=pointShadowPendingKey_;pointShadowValid_=true;
            if(pointShadowSelectiveFaces_){pointShadowCommittedPlans_=std::move(pointShadowPlans_);pointCasterSnapshots_=std::move(pointCasterPending_);pointFaceRevisions_=pointFacePendingRevisions_;}}}
        if(sunShadowMode_&&sunShadowDepth_)sunShadowAtlasFence_=fence;
        if(sunShadowUniformRingEnabled_&&sunShadowUniform_)
            sunShadowUniformFences_[sunShadowUniformSlot_]=fence;
        if(worldMeshReady)gpuDrivenScene.lastUseFence=fence;
        if(solarHistoryEnabled_){
            if(planetaryFrameHit_&&solarHistoryEligible)++solarHistoryHits_;
            else ++solarHistoryMisses_;
        }
        if(jointHistoryEligible&&planetaryFrameEligible_){
            if(planetaryFrameHit_)++jointSkyHistoryHits_;else ++jointSkyHistoryMisses_;
        }
        if(planetaryFrameEligible_&&!planetaryFrameHit_){
            planetaryFrameSolar_=solarHistoryEligible;planetaryFrameJoint_=jointHistoryEligible;
            planetaryFrameSceneIdentity_=scene.IdentityV1();
            planetaryFramePacked_=planetaryPendingPacked_;
            planetaryFrameView_=view;planetaryFrameProjection_=projection;
            planetaryFrameLighting_=scene.LightingV1();planetaryFrameAtmosphere_=scene.AtmosphereV1();
            planetaryFrameValid_=true;
        }
        if (weatherHdrEnabled_) {
            weatherUniformFences_[weatherUniformCursor_]=fence;
            weatherUniformCursor_=(weatherUniformCursor_+1u)%kWeatherUniformSlots;
        }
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
        atmosphereLutHashes_.fill(0);
        atmosphereSkyVerificationBytes_.clear();
        if(captureLuts){
            if(!device->WaitForValue(fence))return Fail(device->LastError());
            constexpr unsigned widths[]={horizon::kAtmosphereTransmittanceLutWidthV1,horizon::kAtmosphereMultipleScatteringLutWidthV1,horizon::kAtmosphereSkyViewLutWidthV1};
            constexpr unsigned heights[]={horizon::kAtmosphereTransmittanceLutHeightV1,horizon::kAtmosphereMultipleScatteringLutHeightV1,horizon::kAtmosphereSkyViewLutHeightV1};
            for(unsigned i=0;i<3;++i){
                const unsigned pitch=(widths[i]*8u+255u)&~255u;
                std::vector<std::uint8_t> bytes(std::size_t(pitch)*heights[i]);
                if(!device->ReadBuffer(atmosphereLutReadback_[i],0,bytes.data(),bytes.size()))return Fail(device->LastError());
                std::uint64_t hash=14695981039346656037ull;
                for(unsigned y=0;y<heights[i];++y)for(unsigned x=0;x<widths[i]*8u;++x){hash^=bytes[std::size_t(y)*pitch+x];hash*=1099511628211ull;}
                atmosphereLutHashes_[i]=hash;
                if(i==2){
                    atmosphereSkyVerificationBytes_.resize(std::size_t(widths[i])*heights[i]*8u);
                    for(unsigned y=0;y<heights[i];++y)std::memcpy(atmosphereSkyVerificationBytes_.data()+std::size_t(y)*widths[i]*8u,bytes.data()+std::size_t(y)*pitch,widths[i]*8u);
                }
            }
        }
        solarOpticalWords_.clear();
        if(solarOpticalVerify_&&solarGpuActive_&&verificationReadbackEnabled){
            if(!device->WaitForValue(fence))return Fail(device->LastError());
            solarOpticalWords_.resize(solarGpuOpticalBytes_/4);
            if(!device->ReadBuffer(solarOpticalReadback_,0,solarOpticalWords_.data(),solarGpuOpticalBytes_))return Fail(device->LastError());
        }
        if(solarMotionActive_&&solarMotionDebug_&&verificationReadbackEnabled){
            if(!device->WaitForValue(fence))return Fail(device->LastError());
            std::vector<std::uint32_t> words(solarMotionBytes_/4);
            if(!device->ReadBuffer(solarMotionReadback_,0,words.data(),solarMotionBytes_))return Fail(device->LastError());
            if(std::memcmp(words.data(),solarMotionPacked_.data(),sizeof(solarMotionPacked_)))return Fail("Motion history header mismatch");
            solarMotionCertificates_=0;
            for(unsigned i=0;i<9216;++i){
                const float r=std::bit_cast<float>(words[448+i*7+6]);
                if(!std::isfinite(r)||r<0)return Fail("Motion history invalid certificate radius");
                solarMotionCertificates_+=r>0;
            }
            std::cout<<"BC019F LIVE certificates="<<solarMotionCertificates_<<" R="<<solarMotionPacked_[420]<<" alt="<<solarMotionPacked_[428]<<" center="<<std::bit_cast<float>(words[448+(36*128+64)*7+6])<<"\n";
        }
        // Verify status only after submission lifetime bookkeeping. An
        // invalid GPU deformation is a rejected diagnostic frame, not device
        // loss. Complete the frame/present but retain the last valid capture.
        if(gpuSkinFrame_&&gpuSkinVerify_){
            if(!device->WaitForValue(fence))return Fail("GPU Scene skin verification fence: "+device->LastError());
            for(auto& b:gpuSkinBindings_){
                std::string statusError;
                const auto result=b->Verify(statusError);
                if(result==skin_scene_gpu::Binding::VerifyResult::BackendError)return Fail(statusError);
                if(result==skin_scene_gpu::Binding::VerifyResult::InvalidPose){
                    gpuSkinStatusInvalid=true;gpuSkinStatusError=std::move(statusError);
                }
            }
        }
        if (verificationReadbackEnabled&&!gpuSkinStatusInvalid) {
            verificationPixels.clear();
            if (device->SupportsCompletionWait() &&
                !device->WaitForValue(fence))
                return Fail(device->LastError());
            if(mapLinear&&!device->ProbeReadbackMappingV1(verificationHdrBuffer_))
                return Fail("Replay map-only probe: "+device->LastError());
            if(readLinear){
                std::vector<std::uint8_t> padded(static_cast<std::size_t>(hdrReadBytes));
                if(!device->ReadBuffer(verificationHdrBuffer_,0,padded.data(),hdrReadBytes))return Fail(device->LastError());
                if(replayReadbackMode_!=ReplayReadbackModeV1::HdrScratchOnly){
                    verificationHdrPixels_.resize(std::size_t(width)*height*8);
                    for(unsigned y=0;y<height;++y)
                        std::memcpy(verificationHdrPixels_.data()+std::size_t(y)*width*8,padded.data()+std::size_t(y)*hdrRowPitch,std::size_t(width)*8);
                }
            }
            if (readSwapchain && !device->ReadSwapChainPixels(
                    swapChain, 0u, 0u, width, height,
                    verificationPixels))
                return Fail(device->LastError());
        }
#if !defined(BLACK_PLATFORM_WASM)
        renderer_detail::ReplayDiagnosticDelayBudgetV1 replayDelayBudget;
        const auto replayDelay = [&](unsigned requested) {
            const unsigned granted = replayDelayBudget.Take(requested);
            if (granted) ::Sleep(granted);
            frameDiagnostics_.replayDiagnosticDelayMsV1 = replayDelayBudget.Applied();
            frameDiagnostics_.replayDiagnosticDelayLimitedV1 = replayDelayBudget.limited;
        };
        if(replayReadbackDelayMs_&&verificationReadbackEnabled&&
           replayReadbackMode_==ReplayReadbackModeV1::HdrCopyOnly)
            replayDelay(replayReadbackDelayMs_);
#endif
        // Editor overlays are composed outside the swapchain. Complete this
        // exact submission (including all geometry and shadow/lighting passes)
        // before queueing Present; the optional depth copy shares this fence.
        if(editorFrameCompletion_&&device->SupportsCompletionWait()&&!device->WaitForValue(fence))
            return Fail("Editor frame completion: "+device->LastError());
        if(captureEditorDepth){
            if(!device->ReadBuffer(editorDepthBuffer_,0,editorDepthStorage_->data(),editorDepthBytes))
                captureEditorDepth=false; // optional overlay, not a render failure
        }
        if(replayWarmupWait_&&(!device->SupportsCompletionWait()||!device->WaitForValue(fence)))
            return Fail("Replay warmup completion wait: "+device->LastError());
#if !defined(BLACK_PLATFORM_WASM)
        if(replayPrePresentDelayMs_)replayDelay(replayPrePresentDelayMs_);
#endif
        const auto cpuFrameFinishStart=cpuProfileNow();
        bool presented=false;
        if(replaySplitPresent_){
            // The verification fence above has completed the entire HDR/tone
            // graph. Reuse the SAME command slot before rotating once at
            // Present; alternating twice would bias the two-slot ring.
            if(!device->WaitForValue(fence))return Fail(device->LastError());
            const auto presentCommands=device->BeginCommandList();
            if(!presentCommands)return Fail("Replay split begin: "+device->LastError());
            RecordingGuard presentEncoderGuard{device.get(), presentCommands, encoderRecoveryRequired_, true};
            submittedFramePresentGuard.active=false;
            if(!device->TransitionTexture(presentCommands,replayToneTarget_,rhi::TextureState::CopySource)||
               !device->CopyTextureToSwapChain(presentCommands,replayToneTarget_,swapChain))
                return Fail("Replay split copy: "+device->LastError());
            device->EndCommandList(presentCommands);
            const auto presentFence=device->Submit(presentCommands);
            presentEncoderGuard.Submitted(presentFence);
            if(!presentFence)return Fail("Replay split submit: "+device->LastError());
            presented=device->Present(swapChain);
            // A single diagnostic RGBA8 target is reused next frame. Complete
            // its transfer before the next write; not a production strategy.
            if(presented&&!device->WaitForValue(presentFence))
                return Fail("Replay split completion: "+device->LastError());
        }else{
            presented=offscreenReplay_?
                device->FinishOffscreenReplayFrameV1(fence):device->Present(swapChain);
            submittedFramePresentGuard.active=false;
        }
        const auto cpuFrameFinishNs=cpuProfileNsSince(cpuFrameFinishStart);
        if (!presented) return Fail(device->LastError());
#if !defined(BLACK_PLATFORM_WASM)
        if(replayPostPresentDelayMs_)replayDelay(replayPostPresentDelayMs_);
#endif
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
            RecordingGuard hzbGuard{device.get(), hzbBuildCommands, encoderRecoveryRequired_};
            bool hzbBuildRecorded =
                static_cast<bool>(hzbBuildCommands);
            std::string hzbError;
            if (hzbBuildRecorded)
                hzbBuildRecorded = blackMeshHzb_->RecordBuild(
                    hzbBuildCommands, depth, false, hzbError);
            if (hzbBuildRecorded)
                device->EndCommandList(hzbBuildCommands);
            const std::uint64_t hzbSerial =
                hzbBuildRecorded
                    ? device->Submit(hzbBuildCommands)
                    : 0u;
            hzbGuard.Submitted(hzbSerial);
            if (!hzbSerial && !hzbGuard.AbortNow())
                return Fail("HZB build abort requires renderer/device recreation");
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
        if(captureEditorDepth&&!gpuSkinStatusInvalid)
            editorDepthFrame_={editorDepthStorage_,width,height,editorDepthPitch/4,frameSerial_};
        frameDiagnostics_.gpuSkinSceneMeshesV1=gpuSkinFrame_?static_cast<std::uint32_t>(gpuSkinBindings_.size()):0;
        frameDiagnostics_.gpuSkinSceneVerticesV1=0;frameDiagnostics_.gpuSkinScenePaletteBytesV1=0;
        if(gpuSkinFrame_)for(const auto& b:gpuSkinBindings_){
            frameDiagnostics_.gpuSkinSceneVerticesV1+=static_cast<std::uint32_t>(b->count);
            frameDiagnostics_.gpuSkinScenePaletteBytesV1+=b->paletteBytes;
        }
        frameDiagnostics_.gpuSkinSceneResidentBytesV1=GpuSkinResidentBytesV1();
        frameDiagnostics_.gpuSkinSceneStatusVerifiedV1=gpuSkinFrame_&&gpuSkinVerify_&&!gpuSkinStatusInvalid;
        frameDiagnostics_.gpuSkinSceneStatusRejectedV1=gpuSkinStatusInvalid;

        frameDiagnostics_.directDrawCalls = directDrawCalls_;
        frameDiagnostics_.blackHorizonClassicEnabled = blackHorizonClassicEnabled;
        frameDiagnostics_.blackHorizonLitDrawCalls = blackHorizonLitDrawCalls_;
        frameDiagnostics_.horizonMaterialFamilyDrawsV1=horizonMaterialFamilyDrawsV1_;
        frameDiagnostics_.pbrWorkSkipDraws=pbrWorkSkipDraws_;
        frameDiagnostics_.localLightDraws=localLightDraws_;
        frameDiagnostics_.localLightGridBuilds=localLightBuilds_;
        frameDiagnostics_.localLightCount=localLightCount_;
        frameDiagnostics_.sunShadowDraws=sunShadowDraws_;
        frameDiagnostics_.editorShadowMatrixWritesV1=editorShadowMatrixWrites_;
        frameDiagnostics_.editorShadowMatrixReusesV1=editorShadowMatrixReuses_;
        frameDiagnostics_.editorShadowBufferReusesV1=editorShadowBufferReuses_;
        frameDiagnostics_.sunShadowSubmittedTriangles=sunShadowSubmittedTriangles_;
        frameDiagnostics_.sunShadowMode=sunShadowMode_;
        frameDiagnostics_.sunShadowRasterSubpixelBitsV1=device->RasterSubpixelPrecisionBitsV1();
        frameDiagnostics_.sunClipmapEnabled=sunClipmap_;
        frameDiagnostics_.sunClipmapPagesDrawn=sunClipmapPagesDrawn_;
        const auto& diagnosticPlan=sunClipmapCache_?sunClipmapCommittedPlan_:sunClipmapPlan_;
        frameDiagnostics_.sunClipmapFinestTexelWorld=sunClipmap_&&!diagnosticPlan.pages.empty()?float(diagnosticPlan.pages.front().texelWorld):0.f;
        frameDiagnostics_.sunClipmapCoarsestTexelWorld=sunClipmap_&&!diagnosticPlan.pages.empty()?float(diagnosticPlan.pages.back().texelWorld):0.f;
        frameDiagnostics_.sunClipmapCacheEnabled=sunClipmapCache_;
        frameDiagnostics_.sunClipmapPagesReused=sunClipmapPagesReused_;
        frameDiagnostics_.sunClipmapFastPlanEnabled=sunClipmapFastPlan_;
        frameDiagnostics_.sunClipmapPlanHit=sunClipmapPlanHit_;
        frameDiagnostics_.sunClipmapPlanBuilds=sunClipmapPlanBuilds_;
        frameDiagnostics_.sunClipmapPanPlanEnabled=sunClipmapPanPlan_;
        frameDiagnostics_.sunClipmapPanHit=sunClipmapPanHit_;
        frameDiagnostics_.sunClipmapOverlapTests=sunClipmapOverlapTests_;
        frameDiagnostics_.sunClipmapAssignmentsReused=sunClipmapAssignmentsReused_;
        frameDiagnostics_.sunClipmapEmptyAliasEnabled=sunClipmapEmptyAlias_;
        frameDiagnostics_.sunClipmapEmptyAliases=sunClipmapEmptyAliases_;
        frameDiagnostics_.sunClipmapPhysicalPages=sunClipmapPhysicalPages_;
        frameDiagnostics_.sunClipmapHierarchyDemandEnabled=sunClipmapHierarchyDemand_;
        frameDiagnostics_.sunClipmapUndemanded=sunClipmapUndemanded_;
        frameDiagnostics_.sunClipmapDormant=sunClipmapDormant_;
        frameDiagnostics_.sunClipmapRestored=sunClipmapRestored_;
        frameDiagnostics_.sunClipmapPersistentEnabled=sunClipmapPersistent_;
        frameDiagnostics_.sunClipmapHistoryHits=sunClipmapHistoryHits_;
        frameDiagnostics_.sunClipmapHistoryEvictions=sunClipmapHistoryEvictions_;
        frameDiagnostics_.sunClipmapHistoryRetained=sunClipmapHistoryRetained_;
        frameDiagnostics_.sunClipmapAdaptiveAtlasEnabled=sunClipmapAdaptiveAtlas_;
        frameDiagnostics_.sunClipmapAtlasCapacity=sunClipmap_?kClipmapColumns*sunClipmapAtlasRows_:0;
        frameDiagnostics_.sunClipmapAtlasAllocations=sunClipmapAtlasAllocations_;
        frameDiagnostics_.sunClipmapAtlasResizes=sunClipmapAtlasResizes_;
        frameDiagnostics_.sunShadowDepthOnlyEnabled=sunShadowDepthOnly_;
        frameDiagnostics_.sunClipmapAtlasPayloadBytes=sunClipmap_&&sunShadowDepth_?
            std::uint64_t(kClipmapColumns)*sunClipmapAtlasRows_*ClipmapTile()*ClipmapTile()*(sunShadowDepthOnly_?4:8):0;
        frameDiagnostics_.sunShadowCacheEnabled=sunShadowCacheEnabled_;
        frameDiagnostics_.sunShadowCacheHit=sunShadowCacheHit_;
        frameDiagnostics_.sunShadowMapBuilds=unsigned(sunShadowRecorded_);
        frameDiagnostics_.sunShadowBoundsVertices=sunShadowBoundsVertices_;
        frameDiagnostics_.sunShadowPrepareNs=sunShadowPrepareNs_;
        frameDiagnostics_.sunShadowUniformRingEnabled=sunShadowUniformRingEnabled_;
        frameDiagnostics_.sunShadowUniformAllocations=sunShadowUniformAllocations_;
        frameDiagnostics_.sunShadowUniformUpdates=sunShadowUniformUpdates_;
        frameDiagnostics_.localLightAllocations=localLightAllocations_;
        frameDiagnostics_.localLightUploadRanges=localLightUploadRanges_;
        frameDiagnostics_.localLightUploadBytes=localLightUploadBytes_;
        frameDiagnostics_.localLightPrepareNs=localLightPrepareNs_;
        frameDiagnostics_.localLightOrdered=localLightOrdered_;
        frameDiagnostics_.localLightGpuTransform=localLightGpuTransform_;
        frameDiagnostics_.localLightTransforms=localLightTransforms_;
        frameDiagnostics_.localLightClustered=localLightClustered_;
        frameDiagnostics_.localLightBroadCount=localLightBroadCount_;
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
        frameDiagnostics_.adaptiveGeometryDirect=gpuDrivenScene.adaptiveDirect;
        frameDiagnostics_.sharedInstanceGeometryActive=gpuDrivenScene.sharedInstances;
        frameDiagnostics_.sharedInstanceVisible=gpuDrivenScene.sharedInstances?sharedInstanceVisible_:0;
        frameDiagnostics_.sharedInstanceGeometryBytes=gpuDrivenScene.sharedInstances?sharedInstanceBytes_:0;
        frameDiagnostics_.sharedInstanceExpandedBytes=gpuDrivenScene.sharedInstances?sharedInstanceExpandedBytes_:0;
        frameDiagnostics_.geometryRefitCount=geometryRefitCount_;
        frameDiagnostics_.geometryRebuildCount=geometryRebuildCount_;
        frameDiagnostics_.geometryRefitClusters=geometryRefitClusters_;
        frameDiagnostics_.geometryRefitNodes=geometryRefitNodes_;
        frameDiagnostics_.geometryRefitUploadBytes=geometryRefitUploadBytes_;
        frameDiagnostics_.geometryRefitWaitNs=geometryRefitWaitNs_;
        frameDiagnostics_.geometryRefitRanges=geometryRefitRanges_;
        frameDiagnostics_.geometryRefitOrderedActive=geometryRefitOrderedActive_;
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
        frameDiagnostics_.nativeBlackMeshSourceFallbackEntities=nativeBlackMeshSourceFallbackEntities_;
        frameDiagnostics_.nativeBlackMeshSourceFallbackTriangles=nativeBlackMeshSourceFallbackTriangles_;
        frameDiagnostics_.nativeBlackMeshClusterRasterEntities=0;
        frameDiagnostics_.nativeBlackMeshClusterRasterClusters=0;
        frameDiagnostics_.nativeBlackMeshClusterRasterVertices=0;
        for(const auto& b:geometryBatches)if(b.mesh.nativeRasterClusters){
            ++frameDiagnostics_.nativeBlackMeshClusterRasterEntities;
            frameDiagnostics_.nativeBlackMeshClusterRasterClusters+=b.mesh.nativeRasterClusters;
            frameDiagnostics_.nativeBlackMeshClusterRasterVertices+=b.mesh.nativeRasterVertices;
        }
        frameDiagnostics_.nativeShadowSourceRangeTests=shadowRangeTests_;
        frameDiagnostics_.nativeShadowSourceRangesRejected=shadowRangesRejected_;
        frameDiagnostics_.nativeShadowSourceTrianglesSubmitted=shadowRangeTriangles_;
        frameDiagnostics_.nativeShadowSourceTrianglesOmitted=shadowRangeOmitted_;
        frameDiagnostics_.nativeShadowSourceBoundsTests=shadowBoundsTests_;
        frameDiagnostics_.nativeShadowSourceBulkRejected=shadowBulkRejected_;
        frameDiagnostics_.nativeShadowSourceBulkAccepted=shadowBulkAccepted_;
        frameDiagnostics_.nativeShadowSourceAdaptiveFlatLeaves=shadowAdaptiveFlatLeaves_;
        frameDiagnostics_.nativeShadowSourceBridgedTriangles=shadowBridgedTriangles_;
        frameDiagnostics_.nativeShadowSourceBridgedGaps=shadowBridgedGaps_;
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
        frameDiagnostics_.blackMeshStreamingDrawEntities = nativeBaseDrawEntities;
        frameDiagnostics_.blackMeshStreamingDrawPageBatches = nativeBaseDrawPages;
        frameDiagnostics_.blackMeshStreamingDrawClusters = nativeBaseDrawClusters;
        frameDiagnostics_.nativeBlackMeshRootRasterEntitiesV1=nativeRootDrawEntities;
        frameDiagnostics_.nativeBlackMeshResidentTrianglesV1=nativeResidentTriangles;
        frameDiagnostics_.nativeBlackMeshCertifiedMixedEntitiesV1=nativeMixedEntities;
        frameDiagnostics_.nativeBlackMeshCertifiedMixedCoarseNodesV1=nativeMixedNodes;
        frameDiagnostics_.nativeBlackMeshCertifiedMixedBaseClustersV1=nativeMixedLeaves;
        frameDiagnostics_.nativeBlackMeshGpuCertifiedMixedEntitiesV1=nativeGpuEntities;
        frameDiagnostics_.nativeBlackMeshGpuResidentMaskEntitiesV1=nativeMaskEntities;
        frameDiagnostics_.nativeBlackMeshGpuResidentMaskSlotsV1=nativeMaskSlots;
        frameDiagnostics_.nativeBlackMeshGpuResidentMaskDispatchesV1=nativeGpuMaskDispatches_;
        frameDiagnostics_.nativeBlackMeshGpuResidentMaskReusesV1=nativeGpuMaskReuses_;
        frameDiagnostics_.nativeBlackMeshGpuFrontierQueriesV1=nativeGpuFrontierQueries_;
        frameDiagnostics_.nativeBlackMeshGpuFrontierReservedBytesV1=nativeGpuFrontierBytes_;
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
        frameDiagnostics_.blackMeshLodSharedGeometryCacheEntries = sharedLodGeometryCache_.size();
        frameDiagnostics_.blackMeshLodSharedGeometryCandidatesExamined = sharedLodCandidatesExamined_;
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
        frameDiagnostics_.temporalResolveEnabledV1=temporalActive;
        frameDiagnostics_.temporalHistoryUsedV1=temporalUse;
        frameDiagnostics_.atmosphereEnabled = atmosphereGpu_.frameEnabled;
        frameDiagnostics_.atmosphereEnvironmentBuildsV1=atmosphereEnvironmentBuilds_;
        frameDiagnostics_.atmosphereEnvironmentBuildMsV1=atmosphereEnvironmentBuildMs_;
        frameDiagnostics_.atmosphereTransmittanceBuilds =
            atmosphereGpu_.transmittanceBuilds;
        frameDiagnostics_.atmosphereMultipleScatteringBuilds =
            atmosphereGpu_.multipleScatteringBuilds;
        frameDiagnostics_.atmosphereSkyViewBuilds =
            atmosphereGpu_.skyViewBuilds;
        frameDiagnostics_.atmosphereCameraAltitudeMeters =
            atmosphereGpu_.activeCameraAltitudeMeters;
        frameDiagnostics_.atmosphereSkyAltitudeMeters=atmosphereGpu_.frameEnabled?atmosphereGpu_.activeSkyAltitudeMeters:0.f;
        frameDiagnostics_.atmosphereAerialPerspectiveActive=aerialPerspectiveActive_;
        frameDiagnostics_.atmosphereAerialFogActive=aerialFogActive_;
        frameDiagnostics_.atmosphereAerialPlanetaryActive=aerialPlanetaryActive_;
        frameDiagnostics_.atmosphereJointSkyActive=jointSkyActive_;
        frameDiagnostics_.atmosphereAerialTransportCacheActive=aerialCacheBuild_||aerialCacheHit_;
        frameDiagnostics_.atmosphereAerialTransportCacheHit=aerialCacheHit_;
        frameDiagnostics_.atmosphereAerialTransportCacheBuilds=aerialCacheBuilds_;
        frameDiagnostics_.atmosphereAerialTransportCacheRefreshes=aerialRefreshes_;
        frameDiagnostics_.atmosphereAerialTransportCacheRefresh=aerialRefreshBuild_;
        frameDiagnostics_.atmosphereAerialTransportCacheHits=aerialCacheHits_;
        frameDiagnostics_.atmosphereAerialTransportCacheBytes=aerialCacheColor_?std::uint64_t(width)*height*40:0;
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
        frameDiagnostics_.giPublishedRevisionV1=giPager_.Ready()?giPager_.Published():giAtlas_.Ready()?giAtlas_.Published():giLive_.Published();
        frameDiagnostics_.giUpdateBuildingV1=giPager_.Ready()?giPager_.Building():giAtlas_.Ready()?giAtlas_.Building():giLive_.Building();
        frameDiagnostics_.giResidentRegionsV1=giPager_.Ready()?giPager_.RegionCount():giAtlas_.RegionCount();frameDiagnostics_.giCompletedRegionsV1=giPager_.Ready()?giPager_.CompletedRegions():giAtlas_.CompletedRegions();
        frameDiagnostics_.giRegionPageEpochV1=giPager_.Epoch();frameDiagnostics_.giReusedRegionsV1=giPager_.ReusedRegions();
        for(unsigned j=0;j<frameDiagnostics_.gpuTimestampCount;++j)giLive_.ObserveTiming(frameDiagnostics_.gpuTimestampResults[j]);
        frameDiagnostics_.giPublishedBouncesV1=giLive_.PublishedBounces();frameDiagnostics_.giSelectiveMaskV1=giLive_.SelectiveRefresh();frameDiagnostics_.giMaskCursorV1=giLive_.MaskCursor();frameDiagnostics_.giMaskBatchV1=giLive_.SubmittedMaskCount();
        frameDiagnostics_.giBatchCountV1=giLive_.SubmittedCount();frameDiagnostics_.giBatchStageV1=giLive_.SubmittedStage();
        frameDiagnostics_.giBatchSpecialV1=giLive_.SubmittedSpecial();frameDiagnostics_.giTimingMatchedV1=giLive_.MatchedTiming();
        frameDiagnostics_.giEstimatedBaseNsV1=giLive_.EstimatedBaseNs();
        frameDiagnostics_.giBlendStepV1=giLive_.BlendStep();frameDiagnostics_.giBlendFramesV1=giLive_.BlendFrames();
        frameDiagnostics_.giRequestedGenerationV1=giLive_.RequestedGeneration();frameDiagnostics_.giPublishedGenerationV1=giLive_.PublishedGeneration();
        frameDiagnostics_.giGeometryGenerationV1=giLive_.GeometryGeneration();frameDiagnostics_.giPublishedGeometryV1=giLive_.PublishedGeometry();
        frameDiagnostics_.giGeometryChangedEntitiesV1=giGeometryChanged_;frameDiagnostics_.giGeometryReusedEntitiesV1=giGeometryReused_;
        frameDiagnostics_.giGeometryRefittedV1=giGeometryRefitted_;frameDiagnostics_.giGeometryPrecomputedV1=giGeometryPrecomputed_;frameDiagnostics_.giGeometryRefitRatioV1=giGeometryRefitRatio_;
        frameDiagnostics_.giGeometryBuildMsV1=giGeometryBuildMs_;frameDiagnostics_.giGeometryUploadMsV1=giGeometryUploadMs_;
        frameDiagnostics_.giGeometryLaunchMsV1=giGeometryLaunchMs_;frameDiagnostics_.giGeometryWorkerBusyV1=giGeometryWorker_.Busy();
        frameDiagnostics_.giGeometryInstalledTransformV1=giGeometryTransformRevision_;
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
        frameDiagnostics_.cpuFrameGraphResolveNanoseconds=graphResolveNs;
        frameDiagnostics_.frameGraphCacheHits=frameGraphCache_.Stats().hits;
        frameDiagnostics_.frameGraphCacheCompiles=frameGraphCache_.Stats().compiles;
        frameDiagnostics_.frameGraphCacheEvictions=frameGraphCache_.Stats().evictions;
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
        frameDiagnostics_.cpuMainSubmitNanoseconds = cpuMainSubmitNs;
        frameDiagnostics_.cpuFrameFinishNanoseconds = cpuFrameFinishNs;
        frameDiagnostics_.cpuHzbBuildNanoseconds = cpuHzbBuildNs;
        frameDiagnostics_.cpuDiagnosticsNanoseconds = cpuDiagnosticsNs;
        if(gpuSkinStatusInvalid){
            gpuSkinStatusRejected_=true;lastError=std::move(gpuSkinStatusError);return false;
        }
        return true;
    }

    bool Resize(std::uint32_t w, std::uint32_t h) {
        if (!w || !h) return true;
        if (!render::IsValidExtent({w,h})) {
            lastError = "Renderer resize extent outside supported surface range";
            return false;
        }
        if (!initialized || !device) {
            lastError = "Renderer resize requires an initialized device";
            return false;
        }
        if(aerialCacheFence_&&!device->WaitForValue(aerialCacheFence_))return Fail(device->LastError());
        rhi::TextureDesc depthDesc{};
        depthDesc.width=w;depthDesc.height=h;
        depthDesc.format=rhi::TextureFormat::Depth32_Float;
        depthDesc.usage=static_cast<std::uint16_t>(rhi::TextureUsage::DepthStencil);
        if(weatherHdrEnabled_)depthDesc.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
        if(device->BackendName()=="Direct3D 12"||device->Api()==rhi::Api::Vulkan)
            depthDesc.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
        const auto nextDepth=device->CreateTexture(depthDesc);
        if(!nextDepth)return Fail(device->LastError());

        WeatherTargetsV1 nextWeather{};
        if(!CreateWeatherTargetsForExtent(w,h,nextWeather)){
            DestroyWeatherTargets(nextWeather);
            device->Destroy(nextDepth);
            return false;
        }
        rhi::TextureDesc colorDesc{};
        colorDesc.width=w;colorDesc.height=h;
        colorDesc.format=hdrSceneGraphEnabled?rhi::TextureFormat::RGBA16_Float:rhi::TextureFormat::RGBA8_Unorm;
        colorDesc.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget)|
            static_cast<std::uint16_t>(hdrSceneGraphEnabled?rhi::TextureUsage::Sampled:rhi::TextureUsage::CopySource);
        if(verificationHdrEnabled_)colorDesc.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::CopySource);
        if(offscreenFrameGraphEnabled&&!hdrSceneGraphEnabled)
            colorDesc.usage|=static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
        TransientTextureAllocator nextTransient;
        if(offscreenFrameGraphEnabled){
            char failTarget[2]{};
            if(GetEnvironmentVariableA("BLACK_ENGINE_TEST_RESIZE_TARGET_ALLOCATION_FAIL_ONCE",failTarget,2)==1&&
               failTarget[0]=='1'){
                SetEnvironmentVariableA("BLACK_ENGINE_TEST_RESIZE_TARGET_ALLOCATION_FAIL_ONCE",nullptr);
                DestroyWeatherTargets(nextWeather);
                device->Destroy(nextDepth);
                return Fail("Renderer resize target allocation failed (injected)");
            }
            std::string allocatorError;
            if(!nextTransient.Initialize(*device,colorDesc,3,allocatorError)){
                DestroyWeatherTargets(nextWeather);
                device->Destroy(nextDepth);
                return Fail(allocatorError);
            }
        }
        if(!device->ResizeSwapChain(w,h)){
            DestroyWeatherTargets(nextWeather);
            if(nextDepth)device->Destroy(nextDepth);
            return Fail(device->LastError());
        }

        for(auto& t:temporalHistory_){if(t)device->Destroy(t);t={};}
        if(temporalDepth_)device->Destroy(temporalDepth_);temporalDepth_={};
        temporalReady_={};temporalHasPrevious_=false;temporalIndex_=0;
        if(aerialCacheColor_)device->Destroy(aerialCacheColor_);
        if(aerialCacheDepth_)device->Destroy(aerialCacheDepth_);
        aerialCacheColor_={};aerialCacheDepth_={};aerialCacheFence_=0;aerialCacheExtent_={};
        aerialCacheCandidate_=aerialCacheValid_=aerialCacheUnavailable_=false;
        aerialDepthStable_=aerialDepthAge_=0;
        if(blackMeshHzb_){blackMeshHzb_->Reset();blackMeshHzb_.reset();}
        pendingHzbQueryRefs_.clear();
        blackMeshHzbPendingQuerySerial_=0u;blackMeshHzbPendingQueryEpoch_=0u;
        InvalidateBlackMeshHzbHistory();
        ++blackMeshSelectionEpoch_;
        if(blackMeshSelectionEpoch_==0u)++blackMeshSelectionEpoch_;
        if(weatherHdrEnabled_){
            planetaryFrameValid_=false;planetaryFrameHit_=false;
            if(weatherHdrColor_)device->Destroy(weatherHdrColor_);
            if(weatherHdrDepth_)device->Destroy(weatherHdrDepth_);
            if(planetaryTransport_)device->Destroy(planetaryTransport_);
            if(planetaryTransportDepth_)device->Destroy(planetaryTransportDepth_);
            weatherHdrColor_=nextWeather.color;weatherHdrDepth_=nextWeather.depth;
            planetaryTransport_=nextWeather.transport;planetaryTransportDepth_=nextWeather.transportDepth;
        }
        if(replayToneTarget_)device->Destroy(replayToneTarget_);
        replayToneTarget_={};
        if(displayAdjustmentTarget_)device->Destroy(displayAdjustmentTarget_);
        displayAdjustmentTarget_={};
        device->Destroy(depth);
        depth=nextDepth;
        transientTextures.Swap(nextTransient);
        width=w;height=h;
        return true;
    }

    bool SupportsDisplayAdjustment() const noexcept {
        return initialized&&device&&offscreenFrameGraphEnabled&&
            !offscreenReplay_&&!replayToneTargetEnabled_&&
            (device->BackendName()=="Direct3D 12"||device->Api()==rhi::Api::Vulkan);
    }

    bool RecordDisplayAdjustment(rhi::CommandListHandle commandList,rhi::TextureHandle source) {
        const float black[4]={0.f,0.f,0.f,1.f};
        if(!device->BeginRenderPass(commandList,swapChain,depth,black))
            return Fail("SDR display adjustment pass: "+device->LastError());
        device->SetViewport(commandList,width,height);
        device->SetPipeline(commandList,displayAdjustmentPipeline_);
        const auto identity=math::Identity();
        device->SetPushConstants(commandList,identity.values.data(),64);
        device->BindVertexBuffer(commandList,displayAdjustmentVertices_,sizeof(MeshVertex));
        device->BindIndexBuffer(commandList,hdrSceneGraphEnabled?hdrCompositeIndices:displayAdjustmentIndices_);
        if(!device->BindSampledColorTextureV1(commandList,source))
            return Fail("SDR display adjustment binding: "+device->LastError());
        device->DrawIndexed(commandList,3);
        device->EndRenderPass(commandList);
        return true;
    }

    rhi::TextureHandle CreateDisplayAdjustmentTarget() {
        rhi::TextureDesc desc{};
        desc.width=width;desc.height=height;
        desc.format=rhi::TextureFormat::RGBA8_Unorm;
        desc.usage=static_cast<std::uint16_t>(rhi::TextureUsage::RenderTarget)|
            static_cast<std::uint16_t>(rhi::TextureUsage::Sampled);
        return device->CreateTexture(desc);
    }

    DisplayAdjustmentResultV1 SetDisplayAdjustment(const DisplayAdjustmentV1& profile) {
        using Result=DisplayAdjustmentResultV1;
        if(!ValidDisplayAdjustmentV1(profile))return Result::invalidProfile;
        if(profile==displayAdjustment_)return Result::applied;
        if(NeutralDisplayAdjustmentV1(profile)){
            if(device){
                if(displayAdjustmentVertices_)device->Destroy(displayAdjustmentVertices_);
                if(displayAdjustmentIndices_)device->Destroy(displayAdjustmentIndices_);
                if(displayAdjustmentTarget_)device->Destroy(displayAdjustmentTarget_);
            }
            displayAdjustmentVertices_={};displayAdjustmentIndices_={};displayAdjustmentTarget_={};
            displayAdjustment_=profile;return Result::applied;
        }
        if(!SupportsDisplayAdjustment())return Result::unsupported;
        // Atomically publish a complete usable profile. Resources retired on an
        // update remain fence-owned by the RHI; no GPU or CPU pixel wait here.
        if(!displayAdjustmentPipeline_){
            const char* source=device->ShaderLanguage()=="hlsl"
                ? horizon::shaders::kDisplayAdjustmentPixelHlsl
                : horizon::shaders::kDisplayAdjustmentPixelGlsl;
            const auto shader=device->CreateShader(rhi::ShaderStage::Pixel,source,
                std::strlen(source),"PSMain","ps_5_0");
            if(!shader){Fail("Display adjustment shader: "+device->LastError());return Result::resourceFailure;}
            auto desc=baseGraphicsPipelineDesc_;
            desc.renderTargetFormats[0]=rhi::TextureFormat::RGBA8_Unorm;
            desc.pixelShader=shader;desc.depthTest=false;desc.depthWrite=false;
            desc.sampledColorTextureV1=true;
            const auto createdPipeline=device->CreatePipeline(desc);
            if(!createdPipeline){
                const auto error=device->LastError();device->Destroy(shader);
                Fail("Display adjustment pipeline: "+error);return Result::resourceFailure;
            }
            displayAdjustmentShader_=shader;displayAdjustmentPipeline_=createdPipeline;
        }
        std::array<MeshVertex,3> triangle{};
        triangle[0].position[0]=-1.f;triangle[0].position[1]=-1.f;
        triangle[1].position[0]=3.f;triangle[1].position[1]=-1.f;
        triangle[2].position[0]=-1.f;triangle[2].position[1]=3.f;
        for(auto& v:triangle){
            v.color[0]=profile.brightness;v.color[1]=profile.contrast;v.color[2]=profile.saturation;
        }
        rhi::BufferDesc vertices{};
        vertices.sizeBytes=sizeof(triangle);
        vertices.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
        vertices.residency=rhi::MemoryResidency::HostVisible;
        vertices.initialData=triangle.data();
        const auto replacement=device->CreateBuffer(vertices);
        if(!replacement){Fail("Display adjustment profile buffer: "+device->LastError());return Result::resourceFailure;}
        if(hdrSceneGraphEnabled&&!displayAdjustmentTarget_){
            displayAdjustmentTarget_=CreateDisplayAdjustmentTarget();
            if(!displayAdjustmentTarget_){
                const auto error=device->LastError();device->Destroy(replacement);
                Fail("Display adjustment target: "+error);return Result::resourceFailure;
            }
        }
        if(!hdrSceneGraphEnabled&&!displayAdjustmentIndices_){
            const std::array<std::uint32_t,3> indices{0,1,2};
            rhi::BufferDesc indexDesc{};
            indexDesc.sizeBytes=sizeof(indices);
            indexDesc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Index);
            indexDesc.residency=rhi::MemoryResidency::HostVisible;
            indexDesc.initialData=indices.data();
            displayAdjustmentIndices_=device->CreateBuffer(indexDesc);
            if(!displayAdjustmentIndices_){
                const auto error=device->LastError();device->Destroy(replacement);
                Fail("Display adjustment indices: "+error);return Result::resourceFailure;
            }
        }
        if(displayAdjustmentVertices_)device->Destroy(displayAdjustmentVertices_);
        displayAdjustmentVertices_=replacement;
        displayAdjustment_=profile;return Result::applied;
    }

    // Renderer is a library: failures are data and never block the message
    // pump with modal UI. Hosts decide how to log/display LastError().
    bool Fail(const std::string& message) const {
        lastError = message;
#if defined(_WIN32)
        OutputDebugStringA(message.c_str());
        OutputDebugStringA("\n");
#endif
        return false;
    }

};

Renderer::Renderer() : impl_(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;

bool Renderer::Initialize(HWND hwnd, std::uint32_t width, std::uint32_t height, rhi::Api api) {
    return impl_->Init(hwnd, width, height, api);
}

bool Renderer::Initialize(HWND hwnd,std::uint32_t width,std::uint32_t height,rhi::Api api,const RendererOptionsV1& options) {
    return impl_->Init(hwnd,width,height,api,options);
}

bool Renderer::Resize(std::uint32_t width, std::uint32_t height) {
    return impl_->Resize(width, height);
}

bool Renderer::Render(const Scene& scene) { return impl_->Render(scene); }
bool Renderer::BindGpuStreamedSkinMeshV1(const Scene& scene,EntityHandle entity,
    const std::wstring& path,std::uint64_t cpuBudget,std::uint64_t gpuBudget) {
    return impl_->BindGpuStreamedSkinMeshV1(scene,entity,path,cpuBudget,gpuBudget);
}
Renderer::StreamedSkinFrameResultV1 Renderer::RenderGpuStreamedSkinV1(const Scene& scene,
    EntityHandle entity,std::span<const math::Mat4> palette,StreamedSkinLodModeV1 mode) {
    return impl_->RenderGpuStreamedSkinV1(scene,entity,palette,mode);
}
Renderer::StreamedSkinFrameResultV1 Renderer::RenderGpuStreamedSkinSceneV1(
    const Scene& scene,std::span<const StreamedSkinPoseV1> poses) {
    return impl_->RenderGpuStreamedSkinSceneV1(scene,poses);
}
bool Renderer::UnbindGpuStreamedSkinMeshV1(const Scene& scene,EntityHandle entity) {
    return impl_->UnbindGpuStreamedSkinMeshV1(scene,entity);
}
Renderer::StreamedSkinFrameStatsV1 Renderer::LastGpuStreamedSkinFrameStatsV1() const noexcept {
    return impl_->streamedSkinStats_;
}
bool Renderer::IsVerifiedSoftwareAdapterV1() const noexcept {
    return impl_->device && impl_->device->IsVerifiedSoftwareAdapterV1();
}
bool Renderer::BindGpuSkinMeshV1(const Scene& scene,EntityHandle entity,std::size_t jointCount,
                                std::span<const SkinGpuMorphTargetViewV1> targets) {
    return impl_->BindGpuSkinMeshV1(scene,entity,jointCount,targets);
}
bool Renderer::RenderGpuSkinV1(const Scene& scene,std::span<const SceneGpuSkinPoseV1> poses,bool verifyStatus) {
    return impl_->RenderGpuSkinV1(scene,poses,verifyStatus);
}
bool Renderer::UnbindGpuSkinMeshV1(const Scene& scene,EntityHandle entity){return impl_->UnbindGpuSkinMeshV1(scene,entity);}
std::size_t Renderer::GpuSkinBindingCountV1() const noexcept{return impl_->gpuSkinBindings_.size();}
std::uint64_t Renderer::GpuSkinResidentBytesV1() const noexcept{return impl_->GpuSkinResidentBytesV1();}
void Renderer::ClearGpuSkinBindingsV1(){impl_->ClearGpuSkinBindingsV1();}


const std::string& Renderer::LastError() const { return impl_->lastError; }

void Renderer::SetGpuHint(const char* gpuHint) { impl_->gpuHint = gpuHint ? gpuHint : ""; }

void Renderer::SetDirect3DGeneration(rhi::ApiVersion generation) { impl_->d3dGeneration = generation; }

void Renderer::SetVsync(bool vsync) { impl_->vsync = vsync; }
void Renderer::SetEditorFrameCompletionV1(bool enabled) noexcept {
    impl_->editorFrameCompletion_=enabled;
    if(!enabled){
        impl_->editorViewportMode_=EditorViewportModeV1::Rendered;
        if(!impl_->editorHiddenEntities_.empty()){
            impl_->editorHiddenEntities_.clear();impl_->editorHiddenScene_=0;
            // Advance the actual visibility revision so a subsequent edit
            // before the next frame cannot accidentally match a fake cursor.
            if(impl_->editorHiddenRevision_!=UINT64_MAX)++impl_->editorHiddenRevision_;
            else impl_->renderedEditorHiddenRevision_=impl_->editorHiddenRevision_^1u;
        }
        impl_->InvalidateEditorDisplay();
    }
}
EditorDepthFrameV1 Renderer::LastEditorDepthFrameV1() const noexcept {
    return impl_?impl_->editorDepthFrame_:EditorDepthFrameV1{};
}
void Renderer::SetEditorShadowBindingReuseV1(bool enabled) noexcept {impl_->editorShadowBindingReuse_=enabled;}
void Renderer::SetEditorDepthCaptureV1(bool enabled) noexcept {
    impl_->editorDepthCapture_=enabled;
    if(!enabled)impl_->editorDepthFrame_={};
}
bool Renderer::SetEditorViewportModeV1(EditorViewportModeV1 mode){return impl_->SetEditorViewportModeV1(mode);}
bool Renderer::SupportsEditorWireframeV1() const noexcept{return impl_->EditorOverrideSupported()&&impl_->device->SupportsWireframeRasterV1();}
bool Renderer::SetEditorHiddenEntitiesV1(const Scene& scene,std::span<const EntityHandle> hidden){return impl_->SetEditorHiddenEntitiesV1(scene,hidden);}
void Renderer::SetFrameGraphCacheV1(bool enabled) noexcept {impl_->frameGraphCacheEnabled_=enabled;}
bool Renderer::SetAtmosphericAerialTransportCacheV1(bool enabled) noexcept {
    if(!impl_->nativeHorizonProfile_)return false;
    if(impl_->aerialCacheEnabled_!=enabled){
        impl_->aerialCacheEnabled_=enabled;
        impl_->aerialCacheCandidate_=impl_->aerialCacheValid_=impl_->aerialCacheUnavailable_=false;
        impl_->aerialDepthStable_=impl_->aerialDepthAge_=0;
    }
    return true;
}
bool Renderer::SetAtmosphericAerialCacheRefreshV1(bool enabled) noexcept {
    if(!impl_->nativeHorizonProfile_)return false;
    impl_->aerialRefreshEnabled_=enabled;
    return true;
}
bool Renderer::SetAtmosphericJointSkyV1(bool enabled) noexcept {
    if(!impl_->nativeHorizonProfile_)return false;
    if(impl_->jointSkyEnabled_!=enabled){
        impl_->jointSkyEnabled_=enabled;impl_->planetaryFrameValid_=impl_->planetaryFrameHit_=false;
    }
    return true;
}
bool Renderer::SetAtmosphericJointSkyHistoryV1(bool enabled) noexcept {
    if(!impl_->nativeHorizonProfile_)return false;
    if(impl_->jointSkyHistoryEnabled_!=enabled){
        impl_->jointSkyHistoryEnabled_=enabled;impl_->planetaryFrameValid_=impl_->planetaryFrameHit_=false;
    }
    return true;
}
bool Renderer::SetAtmosphericAerialPerspectiveV1(bool enabled) noexcept {
    if(!impl_->nativeHorizonProfile_)return false;
    impl_->aerialPerspectiveEnabled_=enabled;
    return true;
}
bool Renderer::SetLocalLightPolicyV1(LocalLightPolicyV1 policy) noexcept {
    const auto mode=static_cast<unsigned>(policy);
    if(!impl_->localLightMode_||mode<1||mode>3)return false;
    impl_->localLightMode_=mode;
    return true;
}
void Renderer::InvalidateSunShadowCacheV1() noexcept {
    impl_->sunShadowCacheValid_=false;
    impl_->sunClipmapValid_=false;
    impl_->sunClipmapTileHistory_={};
    impl_->sunClipmapCommittedClearTile_=false;
}

void Renderer::SetAtmosphereSkyReplayRebuildV1(bool enabled) noexcept {impl_->atmosphereSkyReplayRebuild_=enabled;}
void Renderer::SetAtmosphereLutVerificationV1(bool enabled) noexcept {impl_->atmosphereLutVerify_=enabled;if(!enabled)impl_->atmosphereSkyVerificationBytes_.clear();}
bool Renderer::LastAtmosphereSkyViewVerificationV1(std::vector<std::uint8_t>& output) const {
    if(!impl_||impl_->atmosphereSkyVerificationBytes_.empty())return false;
    output=impl_->atmosphereSkyVerificationBytes_;return true;
}
void Renderer::SetReplayWarmupDiagnosticsV1(bool wait,bool lutOnly,unsigned prePresentDelayMs,unsigned postPresentDelayMs) noexcept {
    impl_->replayWarmupWait_=wait;impl_->replayWarmupLutOnly_=lutOnly;
    constexpr auto maxDelay = renderer_detail::ReplayDiagnosticDelayBudgetV1::MaxMilliseconds;
    impl_->replayPrePresentDelayMs_=(std::min)(prePresentDelayMs,maxDelay);
    impl_->replayPostPresentDelayMs_=(std::min)(postPresentDelayMs,maxDelay);
}
void Renderer::SetReplayReadbackModeV1(ReplayReadbackModeV1 mode,unsigned delayMs) noexcept {
    impl_->replayReadbackMode_=mode;impl_->replayReadbackDelayMs_=(std::min)(delayMs,renderer_detail::ReplayDiagnosticDelayBudgetV1::MaxMilliseconds);
}
bool Renderer::SetOffscreenReplayV1(bool enabled) noexcept {
    if(enabled&&!NeutralDisplayAdjustmentV1(impl_->displayAdjustment_))return false;
    if(enabled&&(!impl_->device||impl_->device->Api()!=rhi::Api::Vulkan||
                !impl_->hdrSceneGraphEnabled||!impl_->offscreenFrameGraphEnabled))return false;
    impl_->offscreenReplay_=enabled;impl_->replayToneTargetEnabled_=false;impl_->replaySplitPresent_=false;return true;
}
bool Renderer::SetReplayToneTargetV1(bool enabled,bool present,bool splitSubmission) noexcept {
    if(enabled&&!NeutralDisplayAdjustmentV1(impl_->displayAdjustment_))return false;
    if(splitSubmission&&(!enabled||!present))return false;
    if(enabled&&(!impl_->device||impl_->device->Api()!=rhi::Api::Vulkan||
                 !impl_->hdrSceneGraphEnabled||!impl_->offscreenFrameGraphEnabled))return false;
    impl_->replayToneTargetEnabled_=enabled;impl_->replaySplitPresent_=splitSubmission;
    impl_->offscreenReplay_=enabled&&(!present||splitSubmission);return true;
}
bool Renderer::SupportsDisplayAdjustmentV1() const noexcept {
    return impl_&&impl_->SupportsDisplayAdjustment();
}
DisplayAdjustmentResultV1 Renderer::SetDisplayAdjustmentV1(const DisplayAdjustmentV1& profile) {
    return impl_->SetDisplayAdjustment(profile);
}
DisplayAdjustmentV1 Renderer::GetDisplayAdjustmentV1() const noexcept {
    return impl_->displayAdjustment_;
}
void Renderer::SetVerificationReadbackEnabled(bool enabled) noexcept {
    impl_->verificationReadbackEnabled = enabled;
    if (!enabled){impl_->verificationPixels.clear();impl_->verificationHdrPixels_.clear();}
}

bool Renderer::LastVerificationLinearHdrV1(std::vector<std::uint8_t>& output) const {
    if(!impl_||impl_->verificationHdrPixels_.empty())return false;
    output=impl_->verificationHdrPixels_;return true;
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

bool Renderer::SetWeatherTimeSecondsV1(float seconds) noexcept {
    if(!std::isfinite(seconds)||std::abs(seconds)>1.e6f)return false;
    impl_->weatherTimeSeconds_=seconds;return true;
}

void Renderer::SetWeatherDensityCacheV1(bool enabled) noexcept {impl_->weatherDensityCache_=enabled;}
void Renderer::SetWeatherAsyncDensityCacheV1(bool enabled) noexcept {impl_->weatherAsyncDensityCache_=enabled;}

void Renderer::SetWeatherAdaptiveMarchV1(bool enabled) noexcept {impl_->weatherAdaptiveMarch_=enabled;}
void Renderer::SetWeatherEmptySpaceSkipV1(bool enabled) noexcept {impl_->weatherEmptySpaceSkip_=enabled;}

void Renderer::SetWeatherFastPlanetaryV1(bool enabled) noexcept {impl_->weatherFastPlanetary_=enabled;}
void Renderer::SetWeatherAnalyticPlanetarySolarV1(bool enabled) noexcept {impl_->weatherAnalyticPlanetarySolar_=enabled;}
void Renderer::SetWeatherExactPlanetaryV1(bool enabled) noexcept {impl_->weatherExactPlanetary_=enabled;}
void Renderer::SetWeatherPlanetaryLatticeCacheV1(bool enabled) noexcept {impl_->weatherPlanetaryLatticeCache_=enabled;}
void Renderer::SetWeatherPlanetaryCornerHashV1(bool enabled) noexcept {impl_->weatherPlanetaryCornerHash_=enabled;}
bool Renderer::SetWeatherPlanetarySpecializationV1(bool enabled) noexcept {
    if(enabled&&!impl_->planetaryReferencePipeline_)return false;
    impl_->planetarySpecialization_=enabled;impl_->planetaryFrameValid_=false;return true;
}
void Renderer::SetWeatherPlanetarySolarReuseV1(bool enabled) noexcept {impl_->planetarySolarReuse_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetaryGradientAtlasV1(bool enabled) noexcept {impl_->planetaryGradientEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetaryIncrementalEmptyV1(bool enabled) noexcept {impl_->solarEmptyIncremental_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetaryEmptyV1(bool enabled) noexcept {impl_->solarEmptyEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetaryBatchedV1(bool enabled) noexcept {impl_->solarBatchedEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetaryTerminateV1(bool enabled) noexcept {impl_->solarTerminateEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetarySharedV1(bool enabled) noexcept {impl_->solarSharedEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetaryCoherentV1(bool enabled) noexcept {impl_->solarCoherentEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetarySolarOpticalVerificationV1(bool enabled) noexcept {impl_->solarOpticalVerify_=enabled;}
bool Renderer::LastWeatherPlanetarySolarOpticalV1(std::vector<std::uint32_t>& output) const {
    output=impl_->solarOpticalWords_;return !output.empty();
}
void Renderer::SetWeatherPlanetarySolarGeometryReuseV1(bool enabled) noexcept {
    impl_->solarGeometryReuseEnabled_=enabled;
    if(!enabled){impl_->solarGeometryValid_=false;impl_->solarGeometryPacket_={};}
}
void Renderer::SetWeatherPlanetarySolarRingV1(bool enabled) noexcept {impl_->solarRingEnabled_=enabled;}
void Renderer::SetWeatherJointReplayProbeV1(bool enabled) noexcept {impl_->jointReplayProbeEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherJointOpaqueSolarV1(bool enabled) noexcept {impl_->jointOpaqueSolarEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherJointSparseSolarV1(bool enabled) noexcept {impl_->jointSparseSolarEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherJointCoherentSolarV1(bool enabled) noexcept {impl_->jointCoherentSolarEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherJointGradientSolarV1(bool enabled) noexcept {impl_->jointGradientSolarEnabled_=enabled;impl_->planetaryGradientEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherJointEmptySolarV1(bool enabled) noexcept {impl_->jointEmptySolarEnabled_=enabled;impl_->solarEmptyEnabled_=enabled;if(enabled){impl_->solarEmptyIncremental_=true;impl_->jointGradientSolarEnabled_=true;impl_->planetaryGradientEnabled_=true;}impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetarySolarCacheV1(bool enabled) noexcept {impl_->solarGpuEnabled_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetaryZeroWorkV1(bool enabled) noexcept {impl_->planetaryZeroWork_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetaryMotionHistoryDebugV1(bool enabled) noexcept {impl_->solarMotionDebug_=enabled;impl_->planetaryFrameValid_=false;}
void Renderer::SetWeatherPlanetaryMotionHistoryV1(bool enabled) noexcept {if(impl_->solarMotionEnabled_!=enabled){impl_->solarMotionEnabled_=enabled;impl_->solarMotionValid_=false;impl_->planetaryFrameValid_=false;}}
void Renderer::SetWeatherPlanetaryExactHistoryV1(bool enabled) noexcept {if(impl_->solarHistoryEnabled_!=enabled){impl_->solarHistoryEnabled_=enabled;impl_->planetaryFrameValid_=false;impl_->planetaryFrameHit_=false;}}
void Renderer::SetWeatherPlanetaryFrameCacheV1(bool enabled) noexcept {impl_->weatherPlanetaryFrameCache_=enabled;if(!enabled){impl_->planetaryFrameValid_=false;impl_->planetaryFrameHit_=false;}}
bool Renderer::SetWeatherPlanetaryHalfResV1(bool enabled) noexcept {
    if(enabled&&(!impl_->planetaryTransport_||!impl_->planetaryTransportDepth_))return false;
    impl_->weatherPlanetaryHalfRes_=enabled;return true;
}

void Renderer::SetWeatherFastSolarV1(bool enabled) noexcept {
    impl_->weatherFastSolar_=enabled;
}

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

bool Renderer::CanStageNativeGiRegionPagesV1(){
    return impl_->giAtlasPaging_&&impl_->giPager_.CanStage();
}
bool Renderer::CancelNativeGiRegionPagesV1(){
    return impl_->giAtlasPaging_&&impl_->giPager_.CancelPending();
}
bool Renderer::StageNativeGiRegionPagesV1(std::span<const horizon::GiRegionAssetV1> assets){
    if(!impl_->giAtlasPaging_||!impl_->giPager_.Ready())return false;
    return impl_->giPager_.Stage(assets,unsigned(impl_->giSurfaceGroups_.size()),impl_->giAtlasBaselineLights_,impl_->giAtlasTwoBounce_);
}
rhi::RuntimeCapabilitiesV1 Renderer::RuntimeCapabilities() const noexcept {
    return impl_&&impl_->device?impl_->device->RuntimeCapabilities():rhi::RuntimeCapabilitiesV1{};
}

RendererDiagnostics Renderer::Diagnostics() const {
    RendererDiagnostics diagnostics = impl_->frameDiagnostics_;
    diagnostics.materialPipelineVariants=static_cast<std::uint32_t>(impl_->horizonMaterialRasterPipelines_.size());
    diagnostics.classicBoundsCulled=impl_->classicBoundsCulled_;
    diagnostics.materialImagesUploaded=impl_->materialImagesUploaded_;
    diagnostics.materialUploadBatches=impl_->materialUploadBatches_;
    if(impl_->device){diagnostics.shaderStartup=impl_->device->ShaderStartupStats();
        diagnostics.materialSnapshots=impl_->device->MaterialSnapshotStats();}
    diagnostics.weatherCacheBuildCount=impl_->weatherCacheBuildCount_;
    diagnostics.weatherCacheLastBakeNs=impl_->weatherCacheLastBakeNs_;
    diagnostics.weatherCacheResolveNs=impl_->weatherCacheResolveNs_;
    diagnostics.weatherCacheLastUploadSubmitNs=impl_->weatherCacheLastUploadSubmitNs_;
    diagnostics.weatherCacheActive=impl_->weatherCacheActive_;
    diagnostics.weatherPlanetaryMotionHistoryCertificates=impl_->solarMotionCertificates_;
    diagnostics.weatherPlanetaryMotionHistoryActive=impl_->solarMotionActive_;
    diagnostics.weatherPlanetaryMotionHistoryBuilds=impl_->solarMotionBuilds_;
    diagnostics.weatherPlanetaryMotionHistoryReuses=impl_->solarMotionReuses_;
    diagnostics.weatherPlanetaryExactHistoryHit=impl_->solarHistoryEnabled_&&impl_->planetaryFrameSolar_&&impl_->planetaryFrameHit_;
    diagnostics.weatherPlanetaryExactHistoryHits=impl_->solarHistoryHits_;
    diagnostics.weatherPlanetaryExactHistoryMisses=impl_->solarHistoryMisses_;
    diagnostics.weatherPlanetaryFrameCacheHit=impl_->planetaryFrameHit_;
    diagnostics.atmosphereJointSkyHistoryHit=impl_->jointSkyHistoryEnabled_&&impl_->planetaryFrameJoint_&&impl_->planetaryFrameHit_;
    diagnostics.atmosphereJointSkyHistoryHits=impl_->jointSkyHistoryHits_;
    diagnostics.atmosphereJointSkyHistoryMisses=impl_->jointSkyHistoryMisses_;
    diagnostics.weatherPlanetaryEmptyActive=impl_->solarGpuActive_&&impl_->solarEmptyKey_;
    diagnostics.weatherPlanetaryEmptyReady=impl_->solarEmptyReady_;
    diagnostics.weatherPlanetaryEmptyLastCells=impl_->solarEmptyLastCells_;
    diagnostics.weatherPlanetaryEmptyCellsBuilt=impl_->solarEmptyCellsBuilt_;
    diagnostics.weatherPlanetaryEmptyCellsReused=impl_->solarEmptyCellsReused_;
    diagnostics.weatherPlanetaryEmptyWindows=impl_->solarEmptyWindows_;
    diagnostics.weatherPlanetaryEmptyBuilds=impl_->solarEmptyBuilds_;
    diagnostics.weatherPlanetaryEmptyBuildNs=impl_->solarEmptyBuildNs_;
    diagnostics.weatherPlanetarySolarCacheActive=impl_->solarGpuActive_;
    diagnostics.weatherPlanetarySolarCacheHit=impl_->solarGpuHit_;
    diagnostics.weatherPlanetarySolarCacheBuilds=impl_->solarGpuBuilds_;
    diagnostics.weatherPlanetarySolarRingActive=impl_->solarRingActive_;
    diagnostics.weatherJointReplayProbeActive=impl_->solarGpuActive_&&impl_->aerialPlanetaryActive_&&impl_->jointReplayProbeSelected_;
    diagnostics.weatherJointOpaqueSolarActive=impl_->solarGpuActive_&&impl_->aerialPlanetaryActive_&&impl_->jointOpaqueSolarSelected_;
    diagnostics.weatherJointSparseSolarActive=impl_->solarGpuActive_&&impl_->aerialPlanetaryActive_&&impl_->jointSparseSolarSelected_;
    diagnostics.weatherJointCoherentSolarActive=impl_->solarGpuActive_&&impl_->aerialPlanetaryActive_&&impl_->jointCoherentSolarSelected_;
    diagnostics.weatherJointGradientSolarActive=impl_->solarGpuActive_&&impl_->aerialPlanetaryActive_&&impl_->jointGradientSolarSelected_;
    diagnostics.weatherJointEmptySolarActive=impl_->solarGpuActive_&&impl_->aerialPlanetaryActive_&&impl_->jointEmptySolarSelected_;
    diagnostics.weatherPlanetarySolarRingAllocations=impl_->solarRingAllocations_;
    diagnostics.weatherPlanetarySolarRingReuses=impl_->solarRingReuses_;
    diagnostics.weatherPlanetarySolarRingWaits=impl_->solarRingWaits_;
    diagnostics.weatherPlanetarySolarPrepareNs=impl_->solarGpuPrepareNs_;
    diagnostics.weatherPlanetarySolarGeometryBuilds=impl_->solarGeometryBuilds_;
    diagnostics.weatherPlanetarySolarGeometryReuses=impl_->solarGeometryReuses_;
    diagnostics.weatherPlanetarySolarGeometryBytes=4ull*(impl_->solarGeometryPacket_.columns.size()+impl_->solarGeometryPacket_.meta.size()+impl_->solarGeometryPacket_.receiverTable.size());
    const auto hashBytes=[](const void* ptr,std::size_t n){
        const auto* p=static_cast<const unsigned char*>(ptr);
        std::uint64_t h=14695981039346656037ull;
        for(std::size_t i=0;i<n;++i){h^=p[i];h*=1099511628211ull;}
        return h;
    };
    diagnostics.atmosphereLutHashes=impl_->atmosphereLutHashes_;
    if(impl_->atmosphereLutVerify_){
    diagnostics.weatherUniformHash=hashBytes(impl_->planetaryPendingPacked_.data(),sizeof(impl_->planetaryPendingPacked_));
    const auto atmosphereSlot=(impl_->atmosphereGpu_.ringCursor+2)%3;
    const auto& atm=impl_->atmosphereGpu_.atmosphereUniformValues[atmosphereSlot];
    diagnostics.atmosphereUniformHash=hashBytes(&atm,sizeof(atm));
    horizon::GpuDirectionalLightingV1 lighting{};
    if(horizon::PackSceneLightingV1(impl_->activeSceneLighting_,lighting))diagnostics.sceneLightingUniformHash=hashBytes(&lighting,sizeof(lighting));
    }
    for(const auto& slot:impl_->solarRing_)if(slot.upload)
        diagnostics.weatherPlanetarySolarRingBytes+=2*(slot.columnCapacity+slot.tableCapacity)+120+slot.opticalCapacity;
    diagnostics.nativeHorizonProfile=impl_->nativeHorizonProfile_;
    diagnostics.weatherActiveFogLayers=impl_->weatherHdrEnabled_?static_cast<unsigned>(impl_->planetaryPendingPacked_[23]):0u;
    diagnostics.weatherPlanetarySpecializationActive=impl_->planetarySpecializationActive_;
    diagnostics.weatherSimpleSpecializationActive=impl_->weatherSimpleActive_;
    diagnostics.weatherPlanetaryExperimentalActive=impl_->planetaryExperimentalActive_;
    diagnostics.weatherPlanetaryExperimentalBuilds=impl_->planetaryExperimentalBuilds_;
    diagnostics.weatherPlanetaryExperimentalBuildNs=impl_->planetaryExperimentalBuildNs_;
    diagnostics.weatherPlanetaryGradientActive=impl_->planetaryGradientActive_;
    diagnostics.weatherPlanetaryGradientBuilds=impl_->planetaryGradientBuilds_;
    diagnostics.weatherPlanetaryGradientBuildNs=impl_->planetaryGradientBuildNs_;
    diagnostics.weatherUniversalPipelineBuilds=impl_->universalWeatherPipelineBuilds_;
    diagnostics.weatherPlanetaryPipelineBuilds=impl_->planetaryPipelineBuilds_;
    diagnostics.weatherUniversalPipelineBuildNs=impl_->universalWeatherPipelineBuildNs_;
    diagnostics.weatherPlanetaryPipelineBuildNs=impl_->planetaryPipelineBuildNs_;
    diagnostics.weatherCacheBakePending=impl_->weatherBake_.valid();
    diagnostics.weatherCacheBakeDiscardCount=impl_->weatherCacheBakeDiscardCount_;
    diagnostics.width = impl_->width;
    diagnostics.height = impl_->height;
    diagnostics.backendName = impl_->device ? std::string(impl_->device->BackendName()) : "none";
    if(impl_->device)diagnostics.runtimeCapabilities=impl_->device->RuntimeCapabilities();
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
