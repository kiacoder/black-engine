#pragma once

#include "black_math.h"
#include "scene.h"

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

// Auxiliary LOD-selection view. The primary Renderer view still owns actual
// raster/frustum culling. Auxiliary views may only request finer Black-Mesh
// detail by contributing to the maximum projected-error test.
// viewportHeightPixels == 0 uses the current render-target height.
struct RendererLodView {
    math::Mat4 view;
    math::Mat4 projection;
    std::uint32_t viewportHeightPixels = 0;
};

// Immutable diagnostics snapshot for the window title and future MCP surfaces.
struct RendererDiagnostics {
    std::wstring adapterName;
    std::string backendName;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint64_t frameSerial = 0;
    std::uint32_t directDrawCalls = 0;
    bool blackHorizonClassicEnabled = false;
    std::uint32_t blackHorizonLitDrawCalls = 0;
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
    std::array<rhi::GpuTimestampResult, 16> gpuTimestampResults{};
    std::uint32_t gpuTimestampCount = 0;
    bool gpuTimingAvailable = false;
    bool frameGraphEnabled = false;
    bool hdrSceneGraphEnabled = false; // opt-in floating-point scene + tone-map pass
    bool atmosphereEnabled = false;
    std::uint32_t atmosphereTransmittanceBuilds = 0;
    std::uint32_t atmosphereMultipleScatteringBuilds = 0;
    std::uint32_t atmosphereSkyViewBuilds = 0;
    float atmosphereCameraAltitudeMeters = 0.0f;
    bool gpuCullingEnabled = false;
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
    std::uint64_t cpuHzbBuildNanoseconds = 0;
    std::uint64_t cpuDiagnosticsNanoseconds = 0;
    std::uint32_t gpuIndirectDrawCalls = 0;
    bool gpuIndirectCountDraw = false;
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

    // Resizes the swap chain and depth target. No-op for zero sizes.
    bool Resize(std::uint32_t width, std::uint32_t height);

    // Renders the current scene state. Reconciles the draw snapshot when the
    // scene revision changed; retired GPU meshes are released fence-safely
    // without blocking.
    bool Render(const Scene& scene);

    // View and projection are application state; the renderer reads them per
    // frame. Call again after Resize when the aspect ratio changed.
    void SetView(const math::Mat4& view) noexcept;
    void SetProjection(const math::Mat4& projection) noexcept;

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

    // Optional verification/diagnostics readback. When enabled, Render waits
    // for the submitted frame and captures the swap-chain image through the
    // RHI immediately before Present. Disabled by default; normal rendering
    // stays non-blocking with respect to CPU pixel readback.
    void SetVerificationReadbackEnabled(bool enabled) noexcept;
    bool LastVerificationFramePixels(std::vector<std::uint8_t>& output) const;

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

    // Last initialization/render failure diagnostic (errors are data —
    // contract: consumed by BlackEngine_Diagnose and the future MCP server).
    // Empty when nothing has failed.
    const std::string& LastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace black
