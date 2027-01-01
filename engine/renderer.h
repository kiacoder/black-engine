#pragma once

#include "black_math.h"
#include "display_adjustment.h"
#include "scene.h"
#include "skin_gpu.h"
#include "black_horizon_gi_region_layout.h"

#include <array>
#include <cstdint>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "rhi/rhi_types.h"

struct HWND__; // Forward declaration so the public header stays free of windows.h.
using HWND = HWND__*;

namespace black {

namespace mesh {
struct GpuLodHierarchy;
struct BlackMeshPageLayout;
struct BlackMeshPageFileRange;
}

// Immutable native editor depth snapshot, before weather/tone-map passes.
 // Rows are padded to the RHI readback pitch; depth is conventional [0,1].
// Editor display override: raw opaque mesh vertex colors, without materials,
// textures, lighting, fog, sky or tone mapping. Authored Scene is not modified.
enum class EditorViewportModeV1 { Rendered, VertexColor, Wireframe };

struct EditorDepthFrameV1 {
    std::shared_ptr<const std::vector<float>> pixels;
    std::uint32_t width=0,height=0,rowFloats=0;
    std::uint64_t serial=0;
};

// Auxiliary LOD-selection view. The primary Renderer view still owns actual
// raster/frustum culling. Auxiliary views may only request finer Black-Mesh
// detail by contributing to the maximum projected-error test.
// viewportHeightPixels == 0 uses the current render-target height.
struct RendererLodView {
    math::Mat4 view;
    math::Mat4 projection;
    std::uint32_t viewportHeightPixels = 0;
};

namespace renderer_detail {
// Explicitly requested replay delays are diagnostic only. All phases share
// one per-frame budget; real GPU completion uses the RHI fence API.
struct ReplayDiagnosticDelayBudgetV1 {
    static constexpr unsigned MaxMilliseconds = 1000;
    unsigned remaining = MaxMilliseconds;
    bool limited = false;
    constexpr unsigned Take(unsigned requested) noexcept {
        const unsigned granted = requested < remaining ? requested : remaining;
        limited = limited || granted < requested;
        remaining -= granted;
        return granted;
    }
    constexpr unsigned Applied() const noexcept { return MaxMilliseconds - remaining; }
};
}

// Immutable diagnostics snapshot for the window title and future MCP surfaces.
struct RendererDiagnostics {
    unsigned replayDiagnosticDelayMsV1 = 0;
    bool replayDiagnosticDelayLimitedV1 = false;
    std::uint32_t gpuSkinSceneMeshesV1=0,gpuSkinSceneVerticesV1=0;
    std::uint64_t gpuSkinScenePaletteBytesV1=0,gpuSkinSceneResidentBytesV1=0;
    bool gpuSkinSceneStatusVerifiedV1=false,gpuSkinSceneStatusRejectedV1=false;
    std::wstring adapterName;
    std::string backendName;
    rhi::RuntimeCapabilitiesV1 runtimeCapabilities{};
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint64_t frameSerial = 0;
    std::uint32_t directDrawCalls = 0;
    std::uint32_t classicBoundsCulled=0;
    rhi::ShaderStartupStatsV1 shaderStartup{};
    std::uint32_t materialPipelineVariants=0; // first-use material PSOs resident in renderer cache
    rhi::MaterialSnapshotStatsV1 materialSnapshots{};
    std::uint64_t materialImagesUploaded=0,materialUploadBatches=0;
    // Cumulative cache diagnostics; upload timing is CPU submission, not GPU completion.
    std::uint64_t weatherCacheBuildCount = 0;
    std::uint64_t weatherCacheLastBakeNs = 0;
    // CPU wall time of cache resolution in the most recent weather frame.
    std::uint64_t weatherCacheResolveNs = 0;
    std::uint64_t weatherCacheLastUploadSubmitNs = 0;
    bool weatherCacheActive = false;
    bool weatherPlanetaryFrameCacheHit = false;
    unsigned weatherPlanetaryMotionHistoryCertificates=0;
    bool weatherPlanetaryMotionHistoryActive=false;
    std::uint64_t weatherPlanetaryMotionHistoryBuilds=0,weatherPlanetaryMotionHistoryReuses=0;
    bool weatherPlanetaryExactHistoryHit=false;
    std::uint64_t weatherPlanetaryExactHistoryHits=0,weatherPlanetaryExactHistoryMisses=0;
    bool weatherPlanetaryEmptyActive=false;
    unsigned weatherPlanetaryEmptyReady=0,weatherPlanetaryEmptyLastCells=0;
    std::uint64_t weatherPlanetaryEmptyCellsBuilt=0,weatherPlanetaryEmptyCellsReused=0,weatherPlanetaryEmptyWindows=0;
    std::uint64_t weatherPlanetaryEmptyBuilds=0,weatherPlanetaryEmptyBuildNs=0;
    bool weatherPlanetarySolarCacheActive=false,weatherPlanetarySolarCacheHit=false;
    std::uint32_t weatherPlanetarySolarCacheBuilds=0;
    bool weatherPlanetarySolarRingActive=false;
    bool weatherJointOpaqueSolarActive=false,weatherJointReplayProbeActive=false;
    std::uint64_t sceneLightingUniformHash=0;
    bool weatherJointSparseSolarActive=false,weatherJointCoherentSolarActive=false,weatherJointGradientSolarActive=false,weatherJointEmptySolarActive=false;
    std::uint64_t weatherPlanetarySolarRingAllocations=0,weatherPlanetarySolarRingReuses=0,weatherPlanetarySolarRingWaits=0;
    std::uint64_t weatherPlanetarySolarPrepareNs=0,weatherPlanetarySolarRingBytes=0;
    std::uint64_t weatherUniformHash=0,atmosphereUniformHash=0;
    std::array<std::uint64_t,3> atmosphereLutHashes{};
    std::uint64_t weatherPlanetarySolarGeometryBuilds=0,weatherPlanetarySolarGeometryReuses=0,weatherPlanetarySolarGeometryBytes=0;
    bool nativeHorizonProfile=false;
    unsigned weatherActiveFogLayers=0;
    bool weatherPlanetarySpecializationActive = false;
    bool weatherSimpleSpecializationActive=false;
    bool weatherPlanetaryExperimentalActive=false;
    std::uint32_t weatherPlanetaryExperimentalBuilds=0;
    std::uint64_t weatherPlanetaryExperimentalBuildNs=0;
    bool weatherPlanetaryGradientActive=false;
    std::uint64_t weatherPlanetaryGradientBuilds=0,weatherPlanetaryGradientBuildNs=0;
    std::uint32_t weatherUniversalPipelineBuilds=0,weatherPlanetaryPipelineBuilds=0;
    std::uint64_t weatherUniversalPipelineBuildNs=0,weatherPlanetaryPipelineBuildNs=0;
    bool weatherCacheBakePending = false;
    std::uint64_t weatherCacheBakeDiscardCount = 0;
    bool blackHorizonClassicEnabled = false;
    std::uint32_t blackHorizonLitDrawCalls = 0;
    std::array<std::uint32_t,4> horizonMaterialFamilyDrawsV1{}; // textured, normal, emissive, extended PBR
    std::uint32_t pbrWorkSkipDraws=0;
    std::uint32_t localLightDraws=0,localLightGridBuilds=0,localLightCount=0;
    std::uint32_t sunShadowDraws=0,sunShadowMode=0;
    std::uint32_t sunShadowRasterSubpixelBitsV1=0;
    std::uint64_t editorShadowMatrixWritesV1=0,editorShadowMatrixReusesV1=0,editorShadowBufferReusesV1=0;
    // Submitted indexed triangles, including repeats across shadow pages.
    std::uint64_t sunShadowSubmittedTriangles=0;
    bool sunClipmapEnabled=false;
    std::uint32_t sunClipmapPagesDrawn=0;
    float sunClipmapFinestTexelWorld=0,sunClipmapCoarsestTexelWorld=0;
    bool sunClipmapCacheEnabled=false;
    std::uint32_t sunClipmapPagesReused=0;
    bool sunClipmapFastPlanEnabled=false,sunClipmapPlanHit=false;
    std::uint64_t sunClipmapPlanBuilds=0;
    bool sunClipmapPanPlanEnabled=false,sunClipmapPanHit=false;
    std::uint64_t sunClipmapOverlapTests=0;
    std::uint32_t sunClipmapAssignmentsReused=0;
    bool sunClipmapEmptyAliasEnabled=false;
    unsigned sunClipmapEmptyAliases=0,sunClipmapPhysicalPages=0;
    bool sunClipmapHierarchyDemandEnabled=false;
    unsigned sunClipmapUndemanded=0,sunClipmapDormant=0,sunClipmapRestored=0;
    bool sunClipmapPersistentEnabled=false;
    unsigned sunClipmapHistoryHits=0,sunClipmapHistoryEvictions=0,sunClipmapHistoryRetained=0;
    bool sunClipmapAdaptiveAtlasEnabled=false,sunShadowDepthOnlyEnabled=false;
    unsigned sunClipmapAtlasCapacity=0,sunClipmapAtlasAllocations=0,sunClipmapAtlasResizes=0;
    std::uint64_t sunClipmapAtlasPayloadBytes=0;
    bool sunShadowCacheEnabled=false,sunShadowCacheHit=false;
    std::uint32_t sunShadowMapBuilds=0;
    std::uint64_t sunShadowBoundsVertices=0,sunShadowPrepareNs=0;
    bool sunShadowUniformRingEnabled=false;
    unsigned sunShadowUniformAllocations=0,sunShadowUniformUpdates=0;
    std::uint32_t localLightAllocations=0,localLightUploadRanges=0;
    std::uint64_t localLightUploadBytes=0,localLightPrepareNs=0;
    bool localLightOrdered=false;
    bool localLightGpuTransform=false;
    std::uint32_t localLightTransforms=0;
    bool localLightClustered=false;
    std::uint32_t localLightBroadCount=0;
    std::uint32_t instancedDrawCalls = 0;
    std::uint64_t instancesSubmitted = 0;
    std::uint64_t bufferUpdateBytes = 0;
    std::uint32_t sceneReconciliations = 0;
    std::uint32_t transformRefreshes = 0;
    std::size_t frameArenaUsedBytes = 0;
    std::size_t frameArenaCapacityBytes = 0;
    std::size_t frameArenaHighWaterBytes = 0;
    std::uint64_t transientTextureBytes = 0;
    std::uint64_t transientTexturePerSlotBytes = 0;
    std::uint64_t transientTextureAlignmentBytes = 0;
    std::uint32_t transientTextureSlots = 0;
    std::uint64_t gpuTimeNanoseconds = 0;
    std::uint64_t gpuTimestampSerial = 0;
    std::uint64_t lastSubmittedSerial = 0;
    std::uint64_t giPublishedRevisionV1 = 0;
    bool giUpdateBuildingV1 = false;
    unsigned giBatchCountV1=0,giBatchStageV1=0,giTimingMatchedV1=0;
    unsigned giMaskCursorV1=0,giMaskBatchV1=0,giPublishedBouncesV1=1;
    bool giSelectiveMaskV1=false;
    unsigned giResidentRegionsV1=0,giCompletedRegionsV1=0;
    std::uint64_t giRegionPageEpochV1=0;
    unsigned giReusedRegionsV1=0;
    bool giBatchSpecialV1=false;
    unsigned giBlendStepV1=0,giBlendFramesV1=0;
    std::uint64_t giRequestedGenerationV1=0,giPublishedGenerationV1=0;
    std::uint64_t giGeometryGenerationV1=0,giPublishedGeometryV1=0;
    unsigned giGeometryChangedEntitiesV1=0,giGeometryReusedEntitiesV1=0;
    bool giGeometryRefittedV1=false,giGeometryWorkerBusyV1=false,giGeometryPrecomputedV1=false;
    std::uint64_t giGeometryInstalledTransformV1=0;
    double giGeometryLaunchMsV1=0;
    double giGeometryBuildMsV1=0,giGeometryUploadMsV1=0,giGeometryRefitRatioV1=1;
    std::uint64_t giEstimatedBaseNsV1=0;
    std::array<rhi::GpuTimestampResult, 32> gpuTimestampResults{};
    std::uint32_t gpuTimestampCount = 0;
    bool gpuTimingAvailable = false;
    bool frameGraphEnabled = false;
    bool hdrSceneGraphEnabled = false; // opt-in floating-point scene + tone-map pass
    bool temporalResolveEnabledV1=false,temporalHistoryUsedV1=false;
    bool atmosphereEnabled = false;
    std::uint64_t atmosphereEnvironmentBuildsV1=0;
    double atmosphereEnvironmentBuildMsV1=0;
    std::uint32_t atmosphereTransmittanceBuilds = 0;
    std::uint32_t atmosphereMultipleScatteringBuilds = 0;
    std::uint32_t atmosphereSkyViewBuilds = 0;
    float atmosphereCameraAltitudeMeters = 0.0f;
    float atmosphereSkyAltitudeMeters = 0.0f;
    bool atmosphereAerialPerspectiveActive=false,atmosphereAerialFogActive=false,atmosphereAerialPlanetaryActive=false;
    bool atmosphereJointSkyActive=false,atmosphereJointSkyHistoryHit=false;
    std::uint64_t atmosphereJointSkyHistoryHits=0,atmosphereJointSkyHistoryMisses=0;
    bool atmosphereAerialTransportCacheActive=false,atmosphereAerialTransportCacheHit=false;
    std::uint64_t atmosphereAerialTransportCacheBuilds=0,atmosphereAerialTransportCacheHits=0;
    std::uint64_t atmosphereAerialTransportCacheBytes=0;
    std::uint64_t atmosphereAerialTransportCacheRefreshes=0;
    bool atmosphereAerialTransportCacheRefresh=false;
    bool gpuCullingEnabled = false;
    bool adaptiveGeometryDirect=false;
    bool sharedInstanceGeometryActive=false;
    std::uint32_t sharedInstanceVisible=0;
    std::uint64_t sharedInstanceGeometryBytes=0,sharedInstanceExpandedBytes=0;
    std::uint64_t geometryRefitCount=0,geometryRebuildCount=0,geometryRefitUploadBytes=0,geometryRefitWaitNs=0;
    std::uint32_t geometryRefitRanges=0;
    bool geometryRefitOrderedActive=false;
    std::uint32_t geometryRefitClusters=0,geometryRefitNodes=0;
    bool gpuCullingOracleValidated = false;
    std::uint32_t gpuCullingFanout = 0;
    std::uint32_t gpuCullingClusterCount = 0;
    std::uint32_t gpuCullingVisibleClusters = 0;
    std::uint32_t gpuCullingNodeCount = 0;
    std::uint32_t gpuCullingVisibleNodes = 0;
    std::uint32_t gpuCullingVisitedNodes = 0;
    std::uint32_t gpuCullingRejectedNodes = 0;
    std::uint32_t gpuCullingLevelDispatches = 0;
    std::uint64_t gpuIndirectRecordCpuNanoseconds = 0;
    // Opt-in CPU frame profile (BLACK_ENGINE_CPU_PROFILE=1). Top-level
    // buckets are non-overlapping; streaming/page/draw/HZB-prep are detailed
    // sub-buckets inside cpuPreCommandNanoseconds.
    std::uint64_t cpuRenderTotalNanoseconds = 0;
    std::uint64_t cpuSceneSyncNanoseconds = 0;
    std::uint64_t cpuLodUpdateNanoseconds = 0;
    std::uint64_t cpuGpuSceneBuildNanoseconds = 0;
    std::uint64_t cpuPreCommandNanoseconds = 0;
    std::uint64_t cpuWorldMeshPrepNanoseconds = 0;
    std::uint64_t cpuAtlasCollectNanoseconds = 0;
    std::uint64_t cpuVisibilityFeedbackNanoseconds = 0;
    std::uint64_t cpuHzbResourceNanoseconds = 0;
    std::uint64_t cpuRetireRasterNanoseconds = 0;
    std::uint64_t cpuLodViewSetupNanoseconds = 0;
    std::uint64_t cpuAtlasUploadNanoseconds = 0;
    std::uint64_t cpuFrameGraphPrepNanoseconds = 0;
    std::uint64_t cpuFrameGraphResolveNanoseconds=0;
    std::uint64_t frameGraphCacheHits=0,frameGraphCacheCompiles=0,frameGraphCacheEvictions=0;
    std::uint64_t cpuFrameGraphAcquireNanoseconds = 0;
    std::uint64_t cpuPreCommandOtherNanoseconds = 0;
    std::uint64_t cpuStreamingNanoseconds = 0;
    std::uint64_t cpuPageRequestNanoseconds = 0;
    std::uint64_t cpuDrawPlanNanoseconds = 0;
    std::uint64_t cpuHzbHarvestNanoseconds = 0;
    std::uint64_t cpuHzbQueryPrepNanoseconds = 0;
    std::uint64_t cpuHzbQuerySubmitNanoseconds = 0;
    std::uint64_t cpuMainCommandNanoseconds = 0;
    std::uint64_t cpuPostSubmitNanoseconds = 0;
    // Sub-buckets; populated only when CPU profiling is enabled.
    std::uint64_t cpuMainSubmitNanoseconds = 0;
    std::uint64_t cpuFrameFinishNanoseconds = 0;
    std::uint64_t cpuHzbBuildNanoseconds = 0;
    std::uint64_t cpuDiagnosticsNanoseconds = 0;
    std::uint32_t gpuIndirectDrawCalls = 0;
    bool gpuIndirectCountDraw = false;
    // Native opt-in full-source fallback, not a GPU LOD/streaming claim.
    std::uint32_t nativeBlackMeshSourceFallbackEntities = 0;
    std::uint64_t nativeBlackMeshSourceFallbackTriangles = 0;
    std::uint32_t nativeBlackMeshClusterRasterEntities=0;
    std::uint64_t nativeBlackMeshClusterRasterClusters=0,nativeBlackMeshClusterRasterVertices=0;
    std::uint64_t nativeShadowSourceRangeTests=0,nativeShadowSourceRangesRejected=0;
    std::uint64_t nativeShadowSourceTrianglesSubmitted=0,nativeShadowSourceTrianglesOmitted=0;
    std::uint64_t nativeShadowSourceBoundsTests=0,nativeShadowSourceBulkRejected=0,nativeShadowSourceBulkAccepted=0;
    std::uint64_t nativeShadowSourceAdaptiveFlatLeaves=0;
    std::uint64_t nativeShadowSourceBridgedTriangles=0,nativeShadowSourceBridgedGaps=0;
    std::uint32_t blackMeshLodEntities = 0;
    std::uint32_t blackMeshLodSourceLeaves = 0;
    std::uint32_t blackMeshLodSimplifiedGroups = 0;
    std::uint64_t blackMeshLodSourceTriangles = 0;
    std::uint64_t blackMeshLodSelectedTriangles = 0;
    // GPU LOD atlas (persistent multi-resolution cluster atlas) counters.
    std::uint32_t blackMeshLodAtlasClusters = 0;
    std::uint32_t blackMeshLodSelectedClusters = 0;
    std::uint32_t blackMeshLodAtlasBuilds = 0;
    std::uint32_t blackMeshLodAtlasTransformUpdates = 0;
    std::uint32_t blackMeshLodSharedGeometryBuilds = 0;
    std::uint32_t blackMeshLodSharedGeometryReuseHits = 0;
    std::uint64_t blackMeshLodSharedGeometryCacheEntries = 0;
    std::uint64_t blackMeshLodSharedGeometryCandidatesExamined = 0;
    std::uint64_t blackMeshLodSharedGeometryResidentBytes = 0;
    std::uint64_t blackMeshLodSharedGeometryUploadBytesAvoided = 0;
    std::uint64_t blackMeshLodSharedCpuResidentBytes = 0;
    std::uint64_t blackMeshLodSharedCpuBytesAvoided = 0;
    // Per-instance atlas residency. These exclude immutable shared geometry.
    std::uint64_t blackMeshLodMutableGpuResidentBytes = 0;
    std::uint64_t blackMeshLodReadbackResidentBytes = 0;
    std::uint64_t blackMeshLodMutableCpuResidentBytes = 0;
    // Number of GPU atlas builds that consumed an already-preprocessed
    // GpuLodHierarchy instead of rebuilding recursive clustering/QEM.
    std::uint32_t blackMeshLodPreprocessedHierarchyUses = 0;
    std::uint32_t blackMeshLodViewCount = 0;
    // Asynchronous GPU-selected-cluster feedback for virtual-geometry demand.
    std::uint32_t blackMeshVisibilityFeedbackClusters = 0;
    std::uint64_t blackMeshVisibilityFeedbackSerial = 0;
    std::uint32_t blackMeshVisibilityFeedbackDroppedFrames = 0;
    bool blackMeshVisibilityFeedbackAvailable = false;
    // Renderer-owned out-of-core streaming, driven by the feedback above.
    bool blackMeshStreamingEnabled = false;
    bool blackMeshStreamingFallbackReady = false;
    std::uint32_t blackMeshStreamingCpuReadyPages = 0;
    std::uint32_t blackMeshStreamingGpuReadyPages = 0;
    std::uint32_t blackMeshStreamingDemandClusters = 0;
    std::uint32_t blackMeshStreamingReadyDemandClusters = 0;
    std::uint64_t blackMeshStreamingGpuResidentBytes = 0;
    std::uint64_t blackMeshStreamingFailureCount = 0;
    std::uint32_t blackMeshStreamingDrawEntities = 0;
    std::uint32_t blackMeshStreamingDrawPageBatches = 0;
    std::uint32_t blackMeshStreamingDrawClusters = 0;
    std::uint32_t blackMeshStreamingPinnedFallbackDrawEntities = 0;
    std::uint32_t blackMeshStreamingPinnedFallbackDrawClusters = 0;
    std::uint32_t blackMeshStreamingAtlasFallbackEntities = 0;
    std::uint64_t blackMeshStreamingSelectionEpoch = 0;
    std::uint64_t blackMeshStreamingRetiredAtlasRasterBytes = 0;
    // GPU-side selected-cluster -> unique page-request compaction.
    std::uint32_t blackMeshGpuPageRequestPages = 0;
    std::uint32_t blackMeshGpuPageRequestDroppedFrames = 0;
    std::uint64_t blackMeshGpuPageRequestSerial = 0;
    std::uint64_t blackMeshGpuPageRequestBufferBytes = 0;
    bool blackMeshGpuPageRequestAvailable = false;
    // Hierarchy-grounded speculative refinement requests derived from the
    // selected coarse frontier, not page-number adjacency.
    std::uint32_t blackMeshRefinementPrefetchPages = 0;
    std::uint64_t blackMeshRefinementPrefetchRequests = 0;
    // Temporal previous-frame hardware HZB. History is usable only when the
    // Black-Mesh selection epoch and viewport still match exactly.
    bool blackMeshHzbHistoryValid = false;
    bool blackMeshHzbHistoryUsed = false;
    std::uint64_t blackMeshHzbHistorySerial = 0;
    std::uint64_t blackMeshHzbHistoryEpoch = 0;
    std::uint32_t blackMeshHzbQueries = 0;
    std::uint32_t blackMeshHzbOccludedClusters = 0;
    std::uint32_t blackMeshHzbFailOpenClusters = 0;
    std::uint32_t blackMeshHzbDroppedQueryFrames = 0;
    std::uint64_t blackMeshHzbFailureCount = 0;
    // Actual native preview color-pass draws, not retained source/shadow budget.
    std::uint32_t nativeBlackMeshRootRasterEntitiesV1=0;
    std::uint64_t nativeBlackMeshResidentTrianglesV1=0;
    std::uint32_t nativeBlackMeshCertifiedMixedEntitiesV1=0;
    std::uint32_t nativeBlackMeshCertifiedMixedCoarseNodesV1=0;
    std::uint32_t nativeBlackMeshCertifiedMixedBaseClustersV1=0;
    // Actual resident draws whose current complete plan came from GPU output.
    std::uint32_t nativeBlackMeshGpuCertifiedMixedEntitiesV1=0;
    // Same-submission GPU argument mask draws; slots include zero-count draws.
    // Actual selected triangle/cluster counts are intentionally not read back.
    std::uint32_t nativeBlackMeshGpuResidentMaskEntitiesV1=0;
    std::uint32_t nativeBlackMeshGpuResidentMaskSlotsV1=0;
    // Per-frame owner counts: fresh GPU membership+mask dispatch pairs versus
    // exact unchanged immutable argument reuse (zero mask dispatches).
    std::uint32_t nativeBlackMeshGpuResidentMaskDispatchesV1=0;
    std::uint32_t nativeBlackMeshGpuResidentMaskReusesV1=0;
    // Logical active+retired query reservations, not physical VRAM usage.
    std::uint32_t nativeBlackMeshGpuFrontierQueriesV1=0;
    std::uint64_t nativeBlackMeshGpuFrontierReservedBytesV1=0;
};

// Owns all GPU state (D3D12 device, swap chain, command queue, fences,
// pipeline, uploaded meshes and their fence-tagged retirement) and renders a
// black::Scene snapshot. The application owns the Scene, the window, the
// camera and input; the renderer only reads the scene when its revision
// changes. All methods must be called from the application thread.
//
// Mesh contract: indexed triangle lists only. The Scene rejects non-indexed
// or invalid meshes at Add/Update time (see mesh.h), so the renderer's
// upload path can assume validated indexed data.
//
// Article Zero: no third-party runtime code; Windows/D3D12/DXGI/OS compiler
// APIs are the platform boundary behind this interface.
// Explicit native lighting/weather configuration for applications and editor
// integration. Legacy Initialize retains the existing environment-based path.
// NativeHorizonV1 is a bounded integration candidate, not a production claim.
enum class RendererProfileV1 : std::uint8_t { Legacy, NativeHorizonV1 };
enum class LocalLightPolicyV1 : std::uint8_t { BruteForce=1, Clustered=2, Adaptive=3 };
struct RendererOptionsV1 {
    RendererProfileV1 profile=RendererProfileV1::Legacy;
    bool verifyLinearHdr=false;
    bool verifyWeatherHdr=false;
    // Zero rejects native LOD requests. Nonzero permits bounded full-source
    // PBR rendering and shadows, counting triangles per instance.
    std::uint64_t nativeBlackMeshSourceTriangleBudget=0;
    bool nativeBlackMeshShadowSourceRanges=false;
    bool nativeBlackMeshShadowSourceHierarchy=false;
    bool nativeBlackMeshShadowSourceAdaptive=false;
    bool nativeBlackMeshShadowSourceBatchGaps=false;
    // Lossless cluster vertex storage with native PBR sidecars; no LOD selection.
    bool nativeBlackMeshClusterRaster=false;
    // Diagnostic capture only. Default preserves established receiver policy.
    float nativeShadowReceiverBiasV1=.0001f;
    bool nativeShadowReceiverBypassV1=false;
    std::uint32_t nativePointShadowLightIndexV1=UINT32_MAX;
    std::uint32_t nativePointShadowLightCountV1=1;
    bool nativePointShadowRangesV1=false;
    bool nativePointShadowClusterRangesV1=false;
    bool nativePointShadowSelectiveFacesV1=false;
    bool nativePointShadowPcfV1=false;
    bool nativePointShadowReceiverPlaneV1=false;
    float nativePointShadowEmitterRadiusV1=0.f; // optional bounded PCSS approximation, metres
    // Static, opt-in Project Horizon floor chart diagnostic (128x128, 4 words/sample).
    std::shared_ptr<const horizon::MaterialAssetV1> nativeGiFloorMaterialV1;
    std::vector<std::uint32_t> nativeGiFloorCacheV1;
    // Static multi-chart diagnostic. Material groups are indexed from one.
    std::vector<std::shared_ptr<const horizon::MaterialAssetV1>> nativeGiSurfaceGroupsV1;
    std::vector<std::uint32_t> nativeGiSurfaceTableV1;
    // Static chart-free reference, trusted geometry and probe irradiance.
    std::vector<std::uint32_t> nativeGiWorldFieldV1;
    // Trusted regional GI snapshot; opt-in intensity-only runtime updates.
    std::vector<std::uint32_t> nativeGiLiveSnapshotV1;
    std::vector<horizon::GiRegionAssetV1> nativeGiLiveRegionsV1;
    bool nativeGiRegionTwoBounceV1=false;
    bool nativeGiRegionPagingV1=false; // application-controlled resident set replacement
    bool nativeGiLiveOptimizedV1=false;
    bool nativeGiLiveAdaptiveV1=false;
    bool nativeGiLiveMarginalV1=false;
    bool nativeGiLiveTwoBounceV1=false; // experimental second diffuse interaction
    bool nativeGiLivePrecomputedBvhV1=false; // cached primitive bounds and centroids
    bool nativeGiLiveSelectiveMaskV1=false; // conservative changed-geometry bounds
    bool nativeGiLiveChunkedMaskV1=false; // budgeted visibility refresh
    bool nativeGiLiveAsyncGeometryV1=false; // single CPU worker; install at coherent job boundary
    bool nativeGiLiveCachedGeometryV1=false; // opt-in cached extraction / guarded BVH refit
    bool nativeGiLiveDynamicGeometryV1=false; // bounded rigid occluder transforms only
    bool nativeGiLiveMovingLightsV1=false; // fixed mapped light slots, static geometry
    unsigned nativeGiLiveBlendFramesV1=0; // 0 disables, 2..32 submitted frames
    // Explicit authored constant diffuse environment. Zero keeps the original
    // direct+emissive path. Not filtered specular IBL or scene GI.
    std::array<float,3> nativeDiffuseEnvironmentV1{0,0,0};
    std::uint32_t nativeShadowClipmapExponentStepV1=1;
    bool nativeOpaqueMaterialMipFilteringV1=false;
    std::uint32_t nativeOpaqueMaterialAnisotropyV1=1;
    // Optional tent-filtered 5x5 receiver PCF within the existing 2-texel guard.
    bool nativeShadowTentFilterV1=false;
    // Fractional-position tent weights over the same 25 taps.
    bool nativeShadowContinuousTentV1=false;
    // Optional edge-aware spatial AA in the final HDR composite.
    bool nativeSpatialAntialiasV1=false;
    bool nativeFilmicCompositeV1=false;
    bool nativeHdrBloomV1=false;
    bool nativeTemporalResolveV1=false; // static-scene reprojection; no projection jitter yet
    bool nativeBakedVertexOcclusionV1=false;
    // Camera-correct directional PBR view vector for native perspective clipmaps.
    bool nativePerspectiveMaterialViewV1=false;
    // Experimental geometric derivative slope, retaining fallback on degenerate quads.
    bool nativeGeometricReceiverPlaneV1=false;
    // Bounded native atlas page resolution. Default preserves existing layout.
    std::uint32_t nativeShadowPageTexelsV1=128;
    // Analytic sky/ground hemisphere weighting of authored diffuse irradiance.
    bool nativeHemisphericalDiffuseV1=false;
    // Scene atmosphere-derived, six-axis diffuse environment (not GI).
    bool nativeAtmosphereDiffuseV1=false;
    bool nativeAtmosphereReflectionV1=false;
    bool nativeAtmosphereCachedLutV1=false;
    // Analytic roughness-filtered sky/ground specular approximation, not scene reflections.
    bool nativeAnalyticEnvironmentSpecularV1=false;
    // Conservative contiguous range culling for large ordinary opaque meshes.
    bool nativeOrdinaryShadowRangesV1=false;
    // At most one retained source interval per ordinary caster/page.
    bool nativeOrdinaryShadowEnvelopeV1=false;
    bool nativeOrdinaryShadowEndpointV1=false;
    bool nativeOrdinaryShadowPreparedV1=false;
    // Explicit, lossless base-page PBR raster preview. The full source remains
    // resident for shadows and complete fallback; no adaptive LOD claim.
    bool nativeBlackMeshStreamedBaseRasterV1=false;
    // Explicit two-frontier CPU selection preview. Choose all roots or all
    // lossless leaves per owner, using every current instance and LOD view.
    // Keep source, shadow representation and page working-set budget unchanged.
    bool nativeBlackMeshAdaptiveRootRasterV1=false;
    double nativeBlackMeshAdaptiveRootRefinePixelsV1=2.0;
    double nativeBlackMeshAdaptiveRootCoarsenPixelsV1=1.0;
    // Opt-in CPU mixed frontier, coarsens only nodes with exact authored
    // boundary certificates. Holds admitted pages, keeps ordinary fallback.
    bool nativeBlackMeshCertifiedMixedRasterV1=false;
    // Opt-in asynchronous GPU membership selection with current CPU-projected
    // error keys. Exact current owner/scene snapshot or CPU fallback.
    bool nativeBlackMeshGpuCertifiedMixedRasterV1=false;
    // Opt-in same-submission mask: all candidate pages must fit and be resident.
    // CPU projection/hysteresis retained; no membership/argument readback.
    bool nativeBlackMeshGpuResidentMaskRasterV1=false;
};
// World-space skin palettes; each bound Scene entity retains immutable
// topology, UV/material ownership and its own GPU deformation buffers.
// Morph weights use the target order registered by BindGpuSkinMeshV1.
struct SceneGpuSkinPoseV1 {
    EntityHandle entity;
    std::span<const math::Mat4> palette;
    std::span<const float> morphWeights;
};
class RendererDeviceViewV1;
class RendererHorizonViewV1;
class Renderer {
public:
    static constexpr std::size_t kMaxAdditionalLodViews = 3;

    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Creates the device, swap chain and pipeline for the given window, on the
    // requested backend family (default: the founding Direct3D backend).
    // Does not draw until the first Render call. Fails with a diagnostic if
    // the family is unmigrated or cannot initialize on this machine.
    bool Initialize(HWND hwnd, std::uint32_t width, std::uint32_t height,
                    rhi::Api api = rhi::Api::Direct3D);
    bool Initialize(HWND hwnd,std::uint32_t width,std::uint32_t height,
                    rhi::Api api,const RendererOptionsV1& options);

    // Resizes the swap chain and depth target. No-op for zero sizes.
    bool Resize(std::uint32_t width, std::uint32_t height);

    // Renders the current scene state. Reconciles the draw snapshot when the
    // scene revision changed; retired GPU meshes are released fence-safely
    // without blocking.
    bool Render(const Scene& scene);
    // Native Horizon ordinary PBR geometry only, identity Scene transform,
    // four/eight joint influences plus optional additive morphs.
    // Bind once; the owner and entity generation must remain unchanged.
    bool BindGpuSkinMeshV1(const Scene& scene,EntityHandle entity,std::size_t jointCount,
                          std::span<const SkinGpuMorphTargetViewV1> morphTargets={});
    // Exactly one pose per bound entity. Compute writes position/color,
    // normal/tangent GPU vertex streams before shadows and rasterization.
    // Optional status verification waits and reads status only, not mesh data.
    bool RenderGpuSkinV1(const Scene& scene,std::span<const SceneGpuSkinPoseV1> poses,
                         bool verifyStatus=false);

    // Explicit bounded Scene streaming-skin lane: every live Scene entity
    // must be registered with an exact extended paged BSX, flat-color
    // Legacy rendering and one object-local palette per entity.
    // Lossless is the conservative default; coarse preview is an explicit
    // approximation choice, never selected using bind-pose error.
    enum class StreamedSkinLodModeV1 : std::uint8_t { lossless, coarsePreview };
    enum class StreamedSkinFrameResultV1 : std::uint8_t { presented, streaming, invalid, backendFailure };
    struct StreamedSkinPoseV1 {
        EntityHandle entity{};
        std::span<const math::Mat4> objectLocalPalette;
        StreamedSkinLodModeV1 mode=StreamedSkinLodModeV1::lossless;
    };
    static constexpr std::size_t kMaxStreamedSkinBindingsV1=16;
    struct StreamedSkinFrameStatsV1 {
        std::uint32_t selectedPages=0,culledPages=0,draws=0;
        std::uint64_t selectedTriangles=0,drawnTriangles=0;
        bool coarsePreview=false; // At least one actor selected coarse.
        std::uint32_t entities=0,coarseEntities=0;
    };
    bool BindGpuStreamedSkinMeshV1(const Scene& scene,EntityHandle entity,
        const std::wstring& bsxPath,std::uint64_t cpuBudgetBytes,std::uint64_t gpuBudgetBytes);
    StreamedSkinFrameResultV1 RenderGpuStreamedSkinV1(const Scene& scene,EntityHandle entity,
        std::span<const math::Mat4> objectLocalPalette,
        StreamedSkinLodModeV1 mode=StreamedSkinLodModeV1::lossless);
    // Every live entity must have exactly one matching pose. No partial
    // presentation while any registered actor's selected pages are loading.
    StreamedSkinFrameResultV1 RenderGpuStreamedSkinSceneV1(const Scene& scene,
        std::span<const StreamedSkinPoseV1> poses);
    bool UnbindGpuStreamedSkinMeshV1(const Scene& scene,EntityHandle entity);
    StreamedSkinFrameStatsV1 LastGpuStreamedSkinFrameStatsV1() const noexcept;
    bool IsVerifiedSoftwareAdapterV1() const noexcept;
    // Retire one registration fence-safely. A removed/stale entity is
    // unbound using its original exact handle; new generations stay distinct.
    // Other animated instances (even sharing the same mesh owner) are untouched.
    bool UnbindGpuSkinMeshV1(const Scene& scene,EntityHandle entity);
    std::size_t GpuSkinBindingCountV1() const noexcept;
    // Logical buffer capacity including optional status readback (not VRAM telemetry).
    std::uint64_t GpuSkinResidentBytesV1() const noexcept;
    // Retire all animation buffers fence-safely and restore static Scene path.
    void ClearGpuSkinBindingsV1();

    // View and projection are application state; the renderer reads them per
    // frame. Call again after Resize when the aspect ratio changed.
    void SetView(const math::Mat4& view) noexcept;
    void SetProjection(const math::Mat4& projection) noexcept;
    // Explicit caller-owned simulation time in seconds; default 0. Rejects
    // nonfinite values or magnitudes above 1e6, preserving previous time.
    bool SetWeatherTimeSecondsV1(float seconds) noexcept;
    // Experimental quality preset: 12 solar samples instead of reference 24.
    // View-ray sampling and authored weather remain unchanged.
    void SetWeatherFastSolarV1(bool enabled) noexcept;
    // VQ016: budgeted planetary view/solar march, independent of local clouds.
    void SetWeatherFastPlanetaryV1(bool enabled) noexcept;
    // VQ017: analytic vertical-profile solar quadrature (experimental).
    void SetWeatherAnalyticPlanetarySolarV1(bool enabled) noexcept;
    // Requires BLACK_ENGINE_H36B_PLANETARY_HALF_RES=1 at initialization.
    bool SetWeatherPlanetaryHalfResV1(bool enabled) noexcept;
    void SetWeatherExactPlanetaryV1(bool enabled) noexcept;
    void SetWeatherPlanetaryLatticeCacheV1(bool enabled) noexcept;
    void SetWeatherPlanetaryCornerHashV1(bool enabled) noexcept;
    bool SetWeatherPlanetarySpecializationV1(bool enabled) noexcept;
    void SetWeatherPlanetaryIncrementalEmptyV1(bool enabled) noexcept;
    void SetWeatherPlanetaryEmptyV1(bool enabled) noexcept;
    void SetWeatherPlanetaryBatchedV1(bool enabled) noexcept;
    void SetWeatherPlanetaryTerminateV1(bool enabled) noexcept;
    void SetWeatherPlanetarySharedV1(bool enabled) noexcept;
    void SetWeatherPlanetaryCoherentV1(bool enabled) noexcept;
    void SetWeatherPlanetarySolarCacheV1(bool enabled) noexcept;
    void SetWeatherPlanetarySolarRingV1(bool enabled) noexcept;
    // Diagnostic-only: writes byte-encoded values into verification image rows.
    void SetWeatherJointReplayProbeV1(bool enabled) noexcept;
    void SetWeatherJointOpaqueSolarV1(bool enabled) noexcept;
    void SetWeatherJointSparseSolarV1(bool enabled) noexcept;
    void SetWeatherJointCoherentSolarV1(bool enabled) noexcept;
    void SetWeatherJointGradientSolarV1(bool enabled) noexcept;
    void SetWeatherJointEmptySolarV1(bool enabled) noexcept;
    // Exact compact column geometry reuse for changed wind with a fixed physical grid.
    void SetWeatherPlanetarySolarGeometryReuseV1(bool enabled) noexcept;
    // Diagnostic only, requires verification readback. Copies actual GPU optical nodes.
    void SetWeatherPlanetarySolarOpticalVerificationV1(bool enabled) noexcept;
    bool LastWeatherPlanetarySolarOpticalV1(std::vector<std::uint32_t>& output) const;
    void SetWeatherPlanetaryZeroWorkV1(bool enabled) noexcept;
    void SetWeatherPlanetaryGradientAtlasV1(bool enabled) noexcept;
    void SetWeatherPlanetarySolarReuseV1(bool enabled) noexcept;
    // Exact sky-only weather HDR reuse when all inputs match.
    // Diagnostic readback only: weather HDR alpha encodes sky/interval hits.
    void SetWeatherPlanetaryMotionHistoryDebugV1(bool enabled) noexcept;
    void SetWeatherPlanetaryMotionHistoryV1(bool enabled) noexcept;
    void SetWeatherPlanetaryExactHistoryV1(bool enabled) noexcept;
    void SetWeatherPlanetaryFrameCacheV1(bool enabled) noexcept;
    // Optional bounded residual-radiance termination for lit cloud marches.
    void SetWeatherAdaptiveMarchV1(bool enabled) noexcept;
    void SetWeatherEmptySpaceSkipV1(bool enabled) noexcept;
    void SetWeatherDensityCacheV1(bool enabled) noexcept;
    // Optional worker-thread density bake; RHI uploads remain on the render thread.
    void SetWeatherAsyncDensityCacheV1(bool enabled) noexcept;

    // Adds up to three auxiliary views that participate only in Black-Mesh LOD
    // refinement. Selection uses the maximum projected error across the primary
    // view and every auxiliary view, so adding a view can only keep or increase
    // detail; it never makes the primary view coarser.
    bool SetAdditionalLodViews(const RendererLodView* views,
                               std::size_t count) noexcept;
    void ClearAdditionalLodViews() noexcept;

    // Optional adapter hint ("igpu"/"intel"/"nvidia"/"amd"/"index:N"); call
    // before Initialize. Null/empty restores the backend default. The string
    // is copied.
    void SetGpuHint(const char* gpuHint);

    // Direct3D generation selector (v1.5): {12,0} default, {11,0} fallback
    // tier, {9,0} ancient tier. Call before Initialize.
    void SetDirect3DGeneration(rhi::ApiVersion generation);

    // VSync preference (default true for the demo). Call before Initialize.
    // The benchmark forces false so frame times measure the engine, not the
    // compositor cadence.
    void SetVsync(bool vsync);
    // Native editor only: complete submitted GPU work before Present on
    // backends with a real completion fence; bounded scene-depth readback.
    void SetEditorFrameCompletionV1(bool enabled) noexcept;
    // Empty on unsupported backends, over-budget extents or failed frames.
    EditorDepthFrameV1 LastEditorDepthFrameV1() const noexcept;
    // Native editor clipmap command-state reuse, independently disableable for A/B.
    void SetEditorShadowBindingReuseV1(bool enabled) noexcept;
    // Do not copy depth while the editor's visible outline is disabled.
    void SetEditorDepthCaptureV1(bool enabled) noexcept;
    // Render-thread, after Initialize and SetEditorFrameCompletionV1(true).
    // Only the ordinary native static scene/editor profile supports overrides.
    // False preserves the prior value. The next Render uses the new mode.
    bool SetEditorViewportModeV1(EditorViewportModeV1 mode);
    bool SupportsEditorWireframeV1() const noexcept;
    // Exact generation-safe handles scoped to this Scene identity. Does not
    // mutate authored entities or Scene revisions. Hidden objects are omitted
    // from color, shadow and depth batches. Empty restores all objects.
    bool SetEditorHiddenEntitiesV1(const Scene& scene,std::span<const EntityHandle> hidden);
    void SetFrameGraphCacheV1(bool enabled) noexcept;
    // Render-thread operation: discard shadow residency/key validity.
    // The next successful frame rebuilds demanded pages; no immediate GPU free.
    void InvalidateSunShadowCacheV1() noexcept;
    // Render-thread staging. Caller guarantees required visible pages stay resident.
    // False means invalid assets, pending work or insufficient atlas capacity.
    bool StageNativeGiRegionPagesV1(std::span<const horizon::GiRegionAssetV1> assets);
    bool CanStageNativeGiRegionPagesV1();
    bool CancelNativeGiRegionPagesV1();
    // Only supported when the initialized renderer has local-light resources.
    // All policies preserve the same light equation and authored light order.
    bool SetLocalLightPolicyV1(LocalLightPolicyV1 policy) noexcept;
    // Native profile only. Finite opaque depth atmospheric transport.
    // Joint opaque-depth height fog and co-located planetary clouds.
    // Local clouds unsupported. Sky uses prior weather transport.
    bool SetAtmosphericAerialPerspectiveV1(bool enabled) noexcept;
    // Experimental interior sky view transport with actual weather extinction.
    // Requires aerial perspective; independent of the opaque transport cache.
    bool SetAtmosphericJointSkyV1(bool enabled) noexcept;
    // Exact unchanged sky-only frame reuse. No reprojection or stale depth.
    bool SetAtmosphericJointSkyHistoryV1(bool enabled) noexcept;
    // Opt-in native full-resolution FP32 transport cache. Only identical
    // camera/physics and exact per-pixel depth may use cached transport.
    bool SetAtmosphericAerialTransportCacheV1(bool enabled) noexcept;
    // Optional settled-depth refresh; exact per-pixel verification remains.
    bool SetAtmosphericAerialCacheRefreshV1(bool enabled) noexcept;

    // Optional verification/diagnostics readback. When enabled, Render waits
    // for the submitted frame and captures the swap-chain image through the
    // RHI immediately before Present. Disabled by default; normal rendering
    // stays non-blocking with respect to CPU pixel readback.
    // Verification only: force sky-view generation every captured frame.
    void SetAtmosphereSkyReplayRebuildV1(bool enabled) noexcept;
    void SetAtmosphereLutVerificationV1(bool enabled) noexcept;
    bool LastAtmosphereSkyViewVerificationV1(std::vector<std::uint8_t>& output) const;
    // Diagnostic only: independently wait before Present or capture LUTs without HDR/swapchain.
    // Explicit sleep requests share a 1000 ms per-frame budget; no delay by default.
    void SetReplayWarmupDiagnosticsV1(bool wait, bool lutOnly, unsigned prePresentDelayMs=0, unsigned postPresentDelayMs=0) noexcept;
    // Diagnostic only: isolate frame HDR copy, host read and swapchain transfer.
    enum class ReplayReadbackModeV1 { Both, HdrOnly, SwapchainOnly, HdrCopyOnly, HdrMapOnly, HdrScratchOnly };
    void SetReplayReadbackModeV1(ReplayReadbackModeV1 mode, unsigned delayMs=0) noexcept;
    // Vulkan diagnostic: execute HDR graph without the final WSI composite.
    bool SetOffscreenReplayV1(bool enabled) noexcept;
    // Diagnostic: identical tone-map draw into RGBA8, optionally copy to WSI.
    bool SetReplayToneTargetV1(bool enabled, bool present, bool splitSubmission=false) noexcept;
    // Final SDR UNORM display adjustment for ordinary native D3D12/Vulkan
    // offscreen presentation (HDR tone-mapped or already encoded SDR).
    // Default neutral is the original presentation path.
    // Unsupported or invalid active profiles preserve the previous setting.
    // No readback is enabled. Swap-chain verification (if separately enabled)
    // captures the adjusted frame; linear HDR verification remains pre-tone.
    bool SupportsDisplayAdjustmentV1() const noexcept;
    DisplayAdjustmentResultV1 SetDisplayAdjustmentV1(const DisplayAdjustmentV1& profile);
    DisplayAdjustmentV1 GetDisplayAdjustmentV1() const noexcept;
    void SetVerificationReadbackEnabled(bool enabled) noexcept;
    bool LastVerificationFramePixels(std::vector<std::uint8_t>& output) const;
    // BLACK_ENGINE_VERIFY_LINEAR_HDR=1 at initialization; capture raw
    // tightly packed RGBA16F scene color before weather and tone mapping.
    bool LastVerificationLinearHdrV1(std::vector<std::uint8_t>& output) const;

    // Opt-in asynchronous feedback from the GPU LOD atlas. The renderer copies
    // selected logical cluster IDs into a two-slot readback ring without a
    // per-frame fence wait, then publishes the newest completed set (normally
    // one frame late). IDs are unioned across entities sharing `meshOwner`.
    void SetBlackMeshVisibilityFeedbackEnabled(bool enabled) noexcept;
    bool LastBlackMeshVisibilityFeedback(
        const std::shared_ptr<const MeshData>& meshOwner,
        std::vector<std::uint32_t>& clusterIds,
        std::uint64_t& submissionSerial) const;
    bool LastBlackMeshPageRequestFeedback(
        const std::shared_ptr<const MeshData>& meshOwner,
        std::vector<std::uint32_t>& pageIds,
        std::uint64_t& submissionSerial) const;

    // Registers an out-of-core BSX page source on the renderer's existing RHI
    // device. GPU-selected logical clusters drive page demand asynchronously;
    // the monolithic atlas remains the fallback draw source until pages arrive.
    // Opt-in NativeHorizonV1 base raster instead requests the complete lossless
    // frontier on CPU; its ordinary material/shadow source remains available.
    bool SetBlackMeshStreamingSource(
        const std::shared_ptr<const MeshData>& meshOwner,
        std::wstring bsxPath,
        std::shared_ptr<const mesh::BlackMeshPageLayout> pageLayout,
        std::vector<mesh::BlackMeshPageFileRange> ranges,
        std::uint64_t cpuBudgetBytes,
        std::uint64_t gpuBudgetBytes);
    void ClearBlackMeshStreamingSource(
        const std::shared_ptr<const MeshData>& meshOwner) noexcept;

    // Associates a validated, preprocessed Black-Mesh GPU hierarchy with the
    // exact MeshData owner used by Scene entities. On GPU-driven backends this
    // lets atlas initialization skip recursive clustering/QEM preprocessing.
    // Passing an empty hierarchy unregisters the association. The hierarchy
    // must cover the same source-triangle count as the mesh.
    bool SetBlackMeshPreprocessedHierarchy(
        const std::shared_ptr<const MeshData>& meshOwner,
        std::shared_ptr<const mesh::GpuLodHierarchy> hierarchy);

    RendererDiagnostics Diagnostics() const;
    rhi::RuntimeCapabilitiesV1 RuntimeCapabilities() const noexcept;
    // Non-owning, narrow views. Existing methods remain source-compatible;
    // new callers need not depend on the 100+ method legacy surface.
    RendererDeviceViewV1 DeviceV1() noexcept;
    RendererHorizonViewV1 HorizonV1() noexcept;

    // Last initialization/render failure diagnostic (errors are data —
    // contract: consumed by BlackEngine_Diagnose and the future MCP server).
    // Empty when nothing has failed.
    const std::string& LastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace black

#include "renderer_views.h"
