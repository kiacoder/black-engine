#pragma once

#include "black_math.h"
#include "scene.h"

#include <array>
#include <cstdint>
#include <cstddef>
#include <memory>
#include <string>

#include "rhi/rhi_types.h"

struct HWND__; // Forward declaration so the public header stays free of windows.h.
using HWND = HWND__*;

namespace black {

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
    std::uint32_t blackMeshLodViewCount = 0;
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
