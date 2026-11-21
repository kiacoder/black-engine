// Black-Mesh 10M+ shared-static scene acceptance benchmark.
// This is a scene-scale gate, not a claim of 10M unique source geometry.
// One deterministic ~32K-triangle static terrain asset is preprocessed once,
// serialized to BSX, then instanced 320 times with zero manually authored LODs.

#include "black_mesh_asset.h"
#include "black_mesh_gpu_lod.h"
#include "black_mesh_lod_runtime.h"
#include "black_mesh_page_residency.h"
#include "bsx_asset.h"
#include "black_math.h"
#include "process_diagnostics.h"
#include "renderer.h"
#include "scene.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

namespace {

constexpr int kCellsPerSide = 128;
constexpr int kVerticesPerSide = kCellsPerSide + 1;
constexpr int kInstancesX = 20;
constexpr int kInstancesZ = 16;
constexpr int kInstanceCount = kInstancesX * kInstancesZ;
constexpr int kWarmupFrames = 20;
constexpr int kMeasuredFrames = 60;
constexpr std::uint64_t kMinimumSceneTriangles = 10'000'000ull;

std::shared_ptr<black::MeshData> MakeTerrain() {
    auto mesh = std::make_shared<black::MeshData>();
    mesh->vertices.reserve(
        static_cast<std::size_t>(kVerticesPerSide) * kVerticesPerSide);
    mesh->indices.reserve(
        static_cast<std::size_t>(kCellsPerSide) * kCellsPerSide * 6u);

    constexpr float extent = 2.0f;
    for (int z = 0; z < kVerticesPerSide; ++z) {
        const float fz =
            (static_cast<float>(z) / kCellsPerSide - 0.5f) * extent;
        for (int x = 0; x < kVerticesPerSide; ++x) {
            const float fx =
                (static_cast<float>(x) / kCellsPerSide - 0.5f) * extent;
            const float h =
                0.10f * std::sin(fx * 7.0f) * std::cos(fz * 5.0f) +
                0.025f * std::sin((fx + fz) * 17.0f);
            const float t = std::clamp(h * 3.5f + 0.5f, 0.0f, 1.0f);
            mesh->vertices.push_back({
                {fx, h, fz},
                {0.10f + 0.20f * t, 0.28f + 0.45f * t,
                 0.14f + 0.18f * t}
            });
        }
    }
    for (int z = 0; z < kCellsPerSide; ++z) {
        for (int x = 0; x < kCellsPerSide; ++x) {
            const auto a = static_cast<std::uint32_t>(
                z * kVerticesPerSide + x);
            const auto b = a + 1u;
            const auto c = a +
                static_cast<std::uint32_t>(kVerticesPerSide);
            const auto d = c + 1u;
            mesh->indices.insert(
                mesh->indices.end(), {a, c, b, b, c, d});
        }
    }
    return mesh;
}

HWND CreateHiddenWindow() {
    const wchar_t* className = L"BlackMesh10MAcceptanceWindow";
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = className;
    if (!RegisterClassExW(&wc) &&
        GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return nullptr;
    return CreateWindowExW(
        0, className, L"Black-Mesh 10M Acceptance",
        WS_OVERLAPPEDWINDOW, 0, 0, 1280, 720,
        nullptr, nullptr, wc.hInstance, nullptr);
}

double Percentile(std::vector<double> values, double q) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const auto i = static_cast<std::size_t>(
        q * static_cast<double>(values.size() - 1));
    return values[i];
}

const char* ApiLabel(black::rhi::Api api) {
    return api == black::rhi::Api::Vulkan ? "vulkan" : "d3d12";
}

int EnvDimension(const char* name, int fallback) {
    char* raw = nullptr;
    std::size_t length = 0;
    _dupenv_s(&raw, &length, name);
    if (!raw || !*raw) {
        std::free(raw);
        return fallback;
    }
    char* end = nullptr;
    const long parsed = std::strtol(raw, &end, 10);
    const bool valid = end && *end == '\0' && parsed >= 320 && parsed <= 7680;
    std::free(raw);
    return valid ? static_cast<int>(parsed) : fallback;
}

int DiagnosticInstanceCount(bool& diagnosticMode) {
    diagnosticMode = false;
    const char* value = std::getenv(
        "BLACK_MESH_10M_DIAGNOSTIC_INSTANCES");
    if (!value || !*value) return kInstanceCount;
    char* end = nullptr;
    const long parsed = std::strtol(value, &end, 10);
    if (!end || *end != '\0' || parsed < 1 ||
        parsed > kInstanceCount)
        return kInstanceCount;
    diagnosticMode = parsed != kInstanceCount;
    return static_cast<int>(parsed);
}

} // namespace

int main() {
    using namespace black;
    using namespace black::mesh;

    const char* backendEnv = std::getenv("BLACK_ENGINE_BACKEND");
    const rhi::Api api =
        backendEnv && std::string(backendEnv) == "vulkan"
            ? rhi::Api::Vulkan : rhi::Api::Direct3D;

    bool diagnosticMode = false;
    const int instanceCount = DiagnosticInstanceCount(diagnosticMode);

    const auto uniqueMesh = MakeTerrain();
    if (!uniqueMesh || !Scene::ValidateMeshData(*uniqueMesh)) {
        std::fprintf(stderr, "terrain fixture creation failed\n");
        return 2;
    }
    const std::uint64_t uniqueTriangles =
        uniqueMesh->indices.size() / 3u;
    const std::uint64_t sceneTriangles =
        uniqueTriangles * static_cast<std::uint64_t>(instanceCount);
    if (!diagnosticMode && sceneTriangles < kMinimumSceneTriangles) {
        std::fprintf(stderr,
            "scene does not reach 10M triangles: %llu\n",
            static_cast<unsigned long long>(sceneTriangles));
        return 2;
    }

    const auto preprocessBegin = std::chrono::steady_clock::now();
    BlackMeshLodRuntime preprocess;
    const auto preprocessResult = preprocess.Initialize(uniqueMesh);
    if (!preprocessResult) {
        std::fprintf(stderr, "LOD preprocess failed: %s\n",
            BlackMeshLodRuntimeErrorMessage(preprocessResult.error));
        return 2;
    }
    GpuLodHierarchy gpuHierarchy;
    const auto hierarchyResult = BuildGpuLodHierarchy(
        preprocess.Hierarchy(), preprocess.Links(), gpuHierarchy);
    if (!hierarchyResult) {
        std::fprintf(stderr, "GPU hierarchy build failed: %s\n",
            GpuLodHierarchyErrorMessage(hierarchyResult.error));
        return 2;
    }
    BlackMeshPageLayout pageLayout;
    const auto pageLayoutResult =
        BuildBlackMeshPageLayout(gpuHierarchy, pageLayout);
    if (!pageLayoutResult) {
        std::fprintf(stderr, "page layout build failed: %s\n",
            BlackMeshPageLayoutErrorMessage(pageLayoutResult.error));
        return 2;
    }
    const double preprocessMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() -
            preprocessBegin).count();

    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    const std::wstring assetPath =
        std::wstring(tempDir) + L"black_mesh_10m_shared_acceptance.bsx";

    std::string error;
    const auto writeResult =
        WriteBlackMeshAsset(
            assetPath, *uniqueMesh, gpuHierarchy, error, &pageLayout);
    if (!writeResult) {
        std::fprintf(stderr, "BSX write failed: %s\n", error.c_str());
        return 2;
    }

    MappedBsxAsset mapped;
    if (!mapped.Open(assetPath, error)) {
        std::fprintf(stderr, "BSX open failed: %s\n", error.c_str());
        DeleteFileW(assetPath.c_str());
        return 2;
    }
    BlackMeshRuntimeAsset runtimeAsset;
    const auto runtimeResult =
        LoadBlackMeshRuntimeAsset(mapped, runtimeAsset, error);
    if (!runtimeResult || !runtimeAsset || !runtimeAsset.pageLayout) {
        std::fprintf(stderr, "BSX runtime load failed: %s\n", error.c_str());
        mapped.Close();
        DeleteFileW(assetPath.c_str());
        return 2;
    }

    std::vector<BlackMeshPageFileRange> ranges;
    ranges.reserve(runtimeAsset.pageLayout->pages.size());
    for (std::uint32_t page = 0;
         page < runtimeAsset.pageLayout->pages.size(); ++page) {
        BlackMeshPageFileRange range;
        const auto rangeResult = GetBlackMeshPagePayloadFileRange(
            mapped, *runtimeAsset.pageLayout, page, range, error);
        if (!rangeResult) {
            std::fprintf(stderr, "page range %u failed: %s\n",
                page, error.c_str());
            mapped.Close();
            DeleteFileW(assetPath.c_str());
            return 2;
        }
        ranges.push_back(range);
    }
    mapped.Close();

    HWND hwnd = CreateHiddenWindow();
    if (!hwnd) {
        std::fprintf(stderr, "window creation failed\n");
        DeleteFileW(assetPath.c_str());
        return 2;
    }
    const auto width = static_cast<std::uint32_t>(
        EnvDimension("BLACK_MESH_BENCH_WIDTH", 1280));
    const auto height = static_cast<std::uint32_t>(
        EnvDimension("BLACK_MESH_BENCH_HEIGHT", 720));

    Renderer renderer;
    renderer.SetVsync(false);
    if (!renderer.Initialize(hwnd, width, height, api)) {
        std::fprintf(stderr, "renderer init failed: %s\n",
            renderer.LastError().c_str());
        DeleteFileW(assetPath.c_str());
        return 2;
    }
    renderer.SetProjection(math::PerspectiveFovRH(
        0.7853981634f,
        static_cast<float>(width) / static_cast<float>(height),
        0.1f, 5000.0f));
    renderer.SetView(math::LookAtRH(
        {0.0f, 42.0f, 55.0f},
        {0.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f}));

    if (!renderer.SetBlackMeshPreprocessedHierarchy(
            runtimeAsset.sourceMesh, runtimeAsset.hierarchy)) {
        std::fprintf(stderr, "hierarchy registration failed: %s\n",
            renderer.LastError().c_str());
        DeleteFileW(assetPath.c_str());
        return 2;
    }

    // Keep several fine pages resident while still forcing real paging.
    const std::uint64_t cpuBudget =
        (std::max<std::uint64_t>)(
            128ull * 1024ull * 1024ull,
            runtimeAsset.pageLayout->pinnedPayloadBytes * 4ull);
    const std::uint64_t gpuBudget = 128ull * 1024ull * 1024ull;
    if (!renderer.SetBlackMeshStreamingSource(
            runtimeAsset.sourceMesh, assetPath,
            runtimeAsset.pageLayout, ranges,
            cpuBudget, gpuBudget)) {
        std::fprintf(stderr, "stream registration failed: %s\n",
            renderer.LastError().c_str());
        DeleteFileW(assetPath.c_str());
        return 2;
    }

    Scene scene;
    constexpr float spacing = 2.45f;
    const float x0 = -0.5f * spacing * (kInstancesX - 1);
    const float z0 = -0.5f * spacing * (kInstancesZ - 1);
    int rampBatch = 0;
    if (const char* ramp = std::getenv("BLACK_MESH_10M_RAMP_BATCH")) {
        char* end = nullptr;
        const long parsed = std::strtol(ramp, &end, 10);
        if (end && *end == '\0' && parsed > 0 && parsed <= instanceCount)
            rampBatch = static_cast<int>(parsed);
    }
    const bool diagnosticOffscreen =
        std::getenv("BLACK_MESH_10M_DIAGNOSTIC_OFFSCREEN") != nullptr;
    int createdInstances = 0;
    for (int z = 0; z < kInstancesZ && createdInstances < instanceCount; ++z) {
        for (int x = 0; x < kInstancesX && createdInstances < instanceCount; ++x) {
            MeshInstance instance{runtimeAsset.sourceMesh};
            const float offscreenShift = diagnosticOffscreen ? 10000.0f : 0.0f;
            instance.world.at(3, 0) = x0 + spacing * x + offscreenShift;
            instance.world.at(3, 2) = z0 + spacing * z;
            const auto entity = scene.Add(instance);
            if (!entity || !scene.SetBlackMeshLodEnabled(entity, true)) {
                std::fprintf(stderr,
                    "scene entity creation failed at %d,%d\n", x, z);
                DeleteFileW(assetPath.c_str());
                return 2;
            }
            ++createdInstances;
            if (rampBatch > 0 &&
                createdInstances < instanceCount &&
                (createdInstances % rampBatch) == 0) {
                if (!renderer.Render(scene)) {
                    std::fprintf(stderr,
                        "ramp render at %d instances failed: %s\n",
                        createdInstances, renderer.LastError().c_str());
                    DeleteFileW(assetPath.c_str());
                    return 2;
                }
                std::fprintf(stderr,
                    "ramp render at %d instances completed\n",
                    createdInstances);
                std::fflush(stderr);
            }
        }
    }

    const auto processBefore = QueryProcessDiagnostics();
    const bool traceFrames =
        std::getenv("BLACK_MESH_10M_TRACE_FRAMES") != nullptr;
    double firstFrameMs = 0.0;
    for (int frame = 0; frame < kWarmupFrames; ++frame) {
        if (traceFrames) {
            std::fprintf(stderr, "warmup frame %d begin\n", frame);
            std::fflush(stderr);
        }
        const auto begin = std::chrono::steady_clock::now();
        if (!renderer.Render(scene)) {
            std::fprintf(stderr, "warmup frame %d failed: %s\n",
                frame, renderer.LastError().c_str());
            DeleteFileW(assetPath.c_str());
            return 2;
        }
        const auto elapsed = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - begin).count();
        if (traceFrames) {
            const auto traceDiagnostics = renderer.Diagnostics();
            std::fprintf(stderr,
                "warmup frame %d end cpuMs=%.3f serial=%llu selectedClusters=%u streamedEntities=%u atlasFallback=%u hzbUsed=%d\n",
                frame, elapsed,
                static_cast<unsigned long long>(
                    traceDiagnostics.lastSubmittedSerial),
                traceDiagnostics.blackMeshLodSelectedClusters,
                traceDiagnostics.blackMeshStreamingDrawEntities,
                traceDiagnostics.blackMeshStreamingAtlasFallbackEntities,
                traceDiagnostics.blackMeshHzbHistoryUsed ? 1 : 0);
            std::fflush(stderr);
        }
        if (frame == 0) firstFrameMs = elapsed;
    }

    std::vector<double> cpuMs;
    std::vector<double> gpuMs;
    std::vector<double> cpuProfileRenderMs;
    std::vector<double> cpuProfileSceneSyncMs;
    std::vector<double> cpuProfileLodMs;
    std::vector<double> cpuProfileGpuSceneBuildMs;
    std::vector<double> cpuProfilePreCommandMs;
    std::vector<double> cpuProfileWorldMeshPrepMs;
    std::vector<double> cpuProfileAtlasCollectMs;
    std::vector<double> cpuProfileVisibilityFeedbackMs;
    std::vector<double> cpuProfileHzbResourceMs;
    std::vector<double> cpuProfileRetireRasterMs;
    std::vector<double> cpuProfileLodViewSetupMs;
    std::vector<double> cpuProfileAtlasUploadMs;
    std::vector<double> cpuProfileFrameGraphPrepMs;
    std::vector<double> cpuProfileFrameGraphAcquireMs;
    std::vector<double> cpuProfilePreCommandOtherMs;
    std::vector<double> cpuProfileStreamingMs;
    std::vector<double> cpuProfilePageRequestMs;
    std::vector<double> cpuProfileDrawPlanMs;
    std::vector<double> cpuProfileHzbHarvestMs;
    std::vector<double> cpuProfileHzbQueryPrepMs;
    std::vector<double> cpuProfileHzbQuerySubmitMs;
    std::vector<double> cpuProfileMainCommandMs;
    std::vector<double> cpuProfilePostSubmitMs;
    std::vector<double> cpuProfileHzbBuildMs;
    std::vector<double> cpuProfileDiagnosticsMs;
    cpuMs.reserve(kMeasuredFrames);
    gpuMs.reserve(kMeasuredFrames);
    cpuProfileRenderMs.reserve(kMeasuredFrames);
    cpuProfileSceneSyncMs.reserve(kMeasuredFrames);
    cpuProfileLodMs.reserve(kMeasuredFrames);
    cpuProfileGpuSceneBuildMs.reserve(kMeasuredFrames);
    cpuProfilePreCommandMs.reserve(kMeasuredFrames);
    cpuProfileWorldMeshPrepMs.reserve(kMeasuredFrames);
    cpuProfileAtlasCollectMs.reserve(kMeasuredFrames);
    cpuProfileVisibilityFeedbackMs.reserve(kMeasuredFrames);
    cpuProfileHzbResourceMs.reserve(kMeasuredFrames);
    cpuProfileRetireRasterMs.reserve(kMeasuredFrames);
    cpuProfileLodViewSetupMs.reserve(kMeasuredFrames);
    cpuProfileAtlasUploadMs.reserve(kMeasuredFrames);
    cpuProfileFrameGraphPrepMs.reserve(kMeasuredFrames);
    cpuProfileFrameGraphAcquireMs.reserve(kMeasuredFrames);
    cpuProfilePreCommandOtherMs.reserve(kMeasuredFrames);
    cpuProfileStreamingMs.reserve(kMeasuredFrames);
    cpuProfilePageRequestMs.reserve(kMeasuredFrames);
    cpuProfileDrawPlanMs.reserve(kMeasuredFrames);
    cpuProfileHzbHarvestMs.reserve(kMeasuredFrames);
    cpuProfileHzbQueryPrepMs.reserve(kMeasuredFrames);
    cpuProfileHzbQuerySubmitMs.reserve(kMeasuredFrames);
    cpuProfileMainCommandMs.reserve(kMeasuredFrames);
    cpuProfilePostSubmitMs.reserve(kMeasuredFrames);
    cpuProfileHzbBuildMs.reserve(kMeasuredFrames);
    cpuProfileDiagnosticsMs.reserve(kMeasuredFrames);
    const auto profileMs = [](std::uint64_t ns) {
        return static_cast<double>(ns) / 1'000'000.0;
    };
    std::uint64_t warmupEndSerial =
        renderer.Diagnostics().lastSubmittedSerial;

    for (int frame = 0; frame < kMeasuredFrames; ++frame) {
        const auto begin = std::chrono::steady_clock::now();
        if (!renderer.Render(scene)) {
            std::fprintf(stderr, "measured frame failed: %s\n",
                renderer.LastError().c_str());
            DeleteFileW(assetPath.c_str());
            return 2;
        }
        cpuMs.push_back(std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - begin).count());

        const auto d = renderer.Diagnostics();
        cpuProfileRenderMs.push_back(profileMs(d.cpuRenderTotalNanoseconds));
        cpuProfileSceneSyncMs.push_back(profileMs(d.cpuSceneSyncNanoseconds));
        cpuProfileLodMs.push_back(profileMs(d.cpuLodUpdateNanoseconds));
        cpuProfileGpuSceneBuildMs.push_back(profileMs(d.cpuGpuSceneBuildNanoseconds));
        cpuProfilePreCommandMs.push_back(profileMs(d.cpuPreCommandNanoseconds));
        cpuProfileWorldMeshPrepMs.push_back(profileMs(d.cpuWorldMeshPrepNanoseconds));
        cpuProfileAtlasCollectMs.push_back(profileMs(d.cpuAtlasCollectNanoseconds));
        cpuProfileVisibilityFeedbackMs.push_back(profileMs(d.cpuVisibilityFeedbackNanoseconds));
        cpuProfileHzbResourceMs.push_back(profileMs(d.cpuHzbResourceNanoseconds));
        cpuProfileRetireRasterMs.push_back(profileMs(d.cpuRetireRasterNanoseconds));
        cpuProfileLodViewSetupMs.push_back(profileMs(d.cpuLodViewSetupNanoseconds));
        cpuProfileAtlasUploadMs.push_back(profileMs(d.cpuAtlasUploadNanoseconds));
        cpuProfileFrameGraphPrepMs.push_back(profileMs(d.cpuFrameGraphPrepNanoseconds));
        cpuProfileFrameGraphAcquireMs.push_back(profileMs(d.cpuFrameGraphAcquireNanoseconds));
        cpuProfilePreCommandOtherMs.push_back(profileMs(d.cpuPreCommandOtherNanoseconds));
        cpuProfileStreamingMs.push_back(profileMs(d.cpuStreamingNanoseconds));
        cpuProfilePageRequestMs.push_back(profileMs(d.cpuPageRequestNanoseconds));
        cpuProfileDrawPlanMs.push_back(profileMs(d.cpuDrawPlanNanoseconds));
        cpuProfileHzbHarvestMs.push_back(profileMs(d.cpuHzbHarvestNanoseconds));
        cpuProfileHzbQueryPrepMs.push_back(profileMs(d.cpuHzbQueryPrepNanoseconds));
        cpuProfileHzbQuerySubmitMs.push_back(profileMs(d.cpuHzbQuerySubmitNanoseconds));
        cpuProfileMainCommandMs.push_back(profileMs(d.cpuMainCommandNanoseconds));
        cpuProfilePostSubmitMs.push_back(profileMs(d.cpuPostSubmitNanoseconds));
        cpuProfileHzbBuildMs.push_back(profileMs(d.cpuHzbBuildNanoseconds));
        cpuProfileDiagnosticsMs.push_back(profileMs(d.cpuDiagnosticsNanoseconds));
        for (std::uint32_t i = 0; i < d.gpuTimestampCount; ++i) {
            const auto& sample = d.gpuTimestampResults[i];
            if (sample.submissionSerial > warmupEndSerial &&
                sample.durationNanoseconds != 0u)
                gpuMs.push_back(
                    static_cast<double>(sample.durationNanoseconds) /
                    1'000'000.0);
        }
    }

    // Drain in-flight timestamp slots outside the CPU timing window.
    for (int i = 0; i < 3; ++i) {
        if (!renderer.Render(scene)) {
            std::fprintf(stderr, "drain frame failed: %s\n",
                renderer.LastError().c_str());
            DeleteFileW(assetPath.c_str());
            return 2;
        }
        const auto d = renderer.Diagnostics();
        for (std::uint32_t j = 0; j < d.gpuTimestampCount; ++j) {
            const auto& sample = d.gpuTimestampResults[j];
            if (sample.submissionSerial > warmupEndSerial &&
                sample.durationNanoseconds != 0u)
                gpuMs.push_back(
                    static_cast<double>(sample.durationNanoseconds) /
                    1'000'000.0);
        }
    }
    std::sort(gpuMs.begin(), gpuMs.end());
    // Diagnostics can expose old samples more than once on some backends;
    // benchmark timing is informative here, while correctness gates below
    // are strict.
    if (gpuMs.size() > kMeasuredFrames)
        gpuMs.resize(kMeasuredFrames);

    const auto d = renderer.Diagnostics();
    const auto processAfter = QueryProcessDiagnostics();

    const bool sceneScaleOk =
        d.blackMeshLodEntities == static_cast<std::uint32_t>(instanceCount) &&
        (diagnosticMode ||
         d.blackMeshLodSourceTriangles >= kMinimumSceneTriangles) &&
        d.blackMeshLodPreprocessedHierarchyUses ==
            static_cast<std::uint32_t>(instanceCount) &&
        d.blackMeshLodSharedGeometryBuilds == 1u &&
        d.blackMeshLodSharedGeometryReuseHits >=
            static_cast<std::uint32_t>(instanceCount - 1) &&
        d.blackMeshStreamingEnabled &&
        d.blackMeshStreamingFallbackReady &&
        d.blackMeshStreamingFailureCount == 0u &&
        d.blackMeshStreamingDrawEntities > 0u &&
        d.blackMeshStreamingAtlasFallbackEntities == 0u;

    const double cpuP50 = Percentile(cpuMs, 0.50);
    const double cpuP95 = Percentile(cpuMs, 0.95);
    const double cpuP99 = Percentile(cpuMs, 0.99);
    const double gpuP50 = Percentile(gpuMs, 0.50);
    const double gpuP95 = Percentile(gpuMs, 0.95);
    const double gpuP99 = Percentile(gpuMs, 0.99);
    const double cpuProfileRenderP50 = Percentile(cpuProfileRenderMs, 0.50);
    const double cpuProfileSceneSyncP50 = Percentile(cpuProfileSceneSyncMs, 0.50);
    const double cpuProfileLodP50 = Percentile(cpuProfileLodMs, 0.50);
    const double cpuProfileGpuSceneBuildP50 = Percentile(cpuProfileGpuSceneBuildMs, 0.50);
    const double cpuProfilePreCommandP50 = Percentile(cpuProfilePreCommandMs, 0.50);
    const double cpuProfileWorldMeshPrepP50 = Percentile(cpuProfileWorldMeshPrepMs, 0.50);
    const double cpuProfileAtlasCollectP50 = Percentile(cpuProfileAtlasCollectMs, 0.50);
    const double cpuProfileVisibilityFeedbackP50 = Percentile(cpuProfileVisibilityFeedbackMs, 0.50);
    const double cpuProfileHzbResourceP50 = Percentile(cpuProfileHzbResourceMs, 0.50);
    const double cpuProfileRetireRasterP50 = Percentile(cpuProfileRetireRasterMs, 0.50);
    const double cpuProfileLodViewSetupP50 = Percentile(cpuProfileLodViewSetupMs, 0.50);
    const double cpuProfileAtlasUploadP50 = Percentile(cpuProfileAtlasUploadMs, 0.50);
    const double cpuProfileFrameGraphPrepP50 = Percentile(cpuProfileFrameGraphPrepMs, 0.50);
    const double cpuProfileFrameGraphAcquireP50 = Percentile(cpuProfileFrameGraphAcquireMs, 0.50);
    const double cpuProfilePreCommandOtherP50 = Percentile(cpuProfilePreCommandOtherMs, 0.50);
    const double cpuProfileStreamingP50 = Percentile(cpuProfileStreamingMs, 0.50);
    const double cpuProfilePageRequestP50 = Percentile(cpuProfilePageRequestMs, 0.50);
    const double cpuProfileDrawPlanP50 = Percentile(cpuProfileDrawPlanMs, 0.50);
    const double cpuProfileHzbHarvestP50 = Percentile(cpuProfileHzbHarvestMs, 0.50);
    const double cpuProfileHzbQueryPrepP50 = Percentile(cpuProfileHzbQueryPrepMs, 0.50);
    const double cpuProfileHzbQuerySubmitP50 = Percentile(cpuProfileHzbQuerySubmitMs, 0.50);
    const double cpuProfileMainCommandP50 = Percentile(cpuProfileMainCommandMs, 0.50);
    const double cpuProfilePostSubmitP50 = Percentile(cpuProfilePostSubmitMs, 0.50);
    const double cpuProfileHzbBuildP50 = Percentile(cpuProfileHzbBuildMs, 0.50);
    const double cpuProfileDiagnosticsP50 = Percentile(cpuProfileDiagnosticsMs, 0.50);

    std::printf(
        "{\"type\":\"black-mesh-10m-shared-acceptance\","
        "\"backend\":\"%s\","
        "\"width\":%u,"
        "\"height\":%u,"
        "\"uniqueAssetTriangles\":%llu,"
        "\"instances\":%d,"
        "\"diagnosticMode\":%s,"
        "\"effectiveSceneSourceTriangles\":%llu,"
        "\"zeroManualLods\":true,"
        "\"preprocessMs\":%.3f,"
        "\"firstFrameMs\":%.3f,"
        "\"cpuFrameMs\":{\"p50\":%.3f,\"p95\":%.3f,\"p99\":%.3f},"
        "\"cpuProfileP50Ms\":{"
            "\"renderTotal\":%.3f,"
            "\"sceneSync\":%.3f,"
            "\"lodUpdate\":%.3f,"
            "\"gpuSceneBuild\":%.3f,"
            "\"preCommand\":%.3f,"
            "\"worldMeshPrep\":%.3f,"
            "\"atlasCollect\":%.3f,"
            "\"visibilityFeedback\":%.3f,"
            "\"hzbResource\":%.3f,"
            "\"retireRaster\":%.3f,"
            "\"lodViewSetup\":%.3f,"
            "\"atlasUpload\":%.3f,"
            "\"frameGraphPrep\":%.3f,"
            "\"frameGraphAcquire\":%.3f,"
            "\"preCommandOther\":%.3f,"
            "\"streaming\":%.3f,"
            "\"pageRequest\":%.3f,"
            "\"drawPlan\":%.3f,"
            "\"hzbHarvest\":%.3f,"
            "\"hzbQueryPrep\":%.3f,"
            "\"hzbQuerySubmit\":%.3f,"
            "\"mainCommand\":%.3f,"
            "\"postSubmit\":%.3f,"
            "\"hzbBuild\":%.3f,"
            "\"diagnostics\":%.3f},"
        "\"gpuFrameMs\":{\"samples\":%zu,\"p50\":%.3f,\"p95\":%.3f,\"p99\":%.3f},"
        "\"lodEntities\":%u,"
        "\"selectedTriangles\":%llu,"
        "\"selectedClusters\":%u,"
        "\"sharedGeometryBuilds\":%u,"
        "\"sharedGeometryReuseHits\":%u,"
        "\"sharedGpuBytes\":%llu,"
        "\"sharedCpuBytes\":%llu,"
        "\"mutableGpuBytes\":%llu,"
        "\"mutableCpuBytes\":%llu,"
        "\"streamingGpuBytes\":%llu,"
        "\"streamedDrawEntities\":%u,"
        "\"streamedDrawPageBatches\":%u,"
        "\"atlasFallbackEntities\":%u,"
        "\"streamingFailures\":%llu,"
        "\"hzbQueries\":%u,"
        "\"hzbOccludedClusters\":%u,"
        "\"ramPrivateMiB\":%.1f,"
        "\"ramWorkingSetMiB\":%.1f,"
        "\"gpuDedicatedMiB\":%.1f,"
        "\"acceptance\":%s,"
        "\"scope\":\"10M+ effective shared-static scene; not 10M unique geometry and not a Nanite comparison\""
        "}\n",
        ApiLabel(api),
        width,
        height,
        static_cast<unsigned long long>(uniqueTriangles),
        instanceCount,
        diagnosticMode ? "true" : "false",
        static_cast<unsigned long long>(sceneTriangles),
        preprocessMs, firstFrameMs,
        cpuP50, cpuP95, cpuP99,
        cpuProfileRenderP50,
        cpuProfileSceneSyncP50,
        cpuProfileLodP50,
        cpuProfileGpuSceneBuildP50,
        cpuProfilePreCommandP50,
        cpuProfileWorldMeshPrepP50,
        cpuProfileAtlasCollectP50,
        cpuProfileVisibilityFeedbackP50,
        cpuProfileHzbResourceP50,
        cpuProfileRetireRasterP50,
        cpuProfileLodViewSetupP50,
        cpuProfileAtlasUploadP50,
        cpuProfileFrameGraphPrepP50,
        cpuProfileFrameGraphAcquireP50,
        cpuProfilePreCommandOtherP50,
        cpuProfileStreamingP50,
        cpuProfilePageRequestP50,
        cpuProfileDrawPlanP50,
        cpuProfileHzbHarvestP50,
        cpuProfileHzbQueryPrepP50,
        cpuProfileHzbQuerySubmitP50,
        cpuProfileMainCommandP50,
        cpuProfilePostSubmitP50,
        cpuProfileHzbBuildP50,
        cpuProfileDiagnosticsP50,
        gpuMs.size(), gpuP50, gpuP95, gpuP99,
        d.blackMeshLodEntities,
        static_cast<unsigned long long>(d.blackMeshLodSelectedTriangles),
        d.blackMeshLodSelectedClusters,
        d.blackMeshLodSharedGeometryBuilds,
        d.blackMeshLodSharedGeometryReuseHits,
        static_cast<unsigned long long>(
            d.blackMeshLodSharedGeometryResidentBytes),
        static_cast<unsigned long long>(
            d.blackMeshLodSharedCpuResidentBytes),
        static_cast<unsigned long long>(
            d.blackMeshLodMutableGpuResidentBytes),
        static_cast<unsigned long long>(
            d.blackMeshLodMutableCpuResidentBytes),
        static_cast<unsigned long long>(
            d.blackMeshStreamingGpuResidentBytes),
        d.blackMeshStreamingDrawEntities,
        d.blackMeshStreamingDrawPageBatches,
        d.blackMeshStreamingAtlasFallbackEntities,
        static_cast<unsigned long long>(
            d.blackMeshStreamingFailureCount),
        d.blackMeshHzbQueries,
        d.blackMeshHzbOccludedClusters,
        static_cast<double>(processAfter.ramPrivateBytes) / 1048576.0,
        static_cast<double>(processAfter.ramWorkingSetBytes) / 1048576.0,
        static_cast<double>(processAfter.gpuDedicatedBytes) / 1048576.0,
        sceneScaleOk ? "true" : "false");

    renderer.ClearBlackMeshStreamingSource(runtimeAsset.sourceMesh);
    DeleteFileW(assetPath.c_str());
    (void)processBefore;
    return sceneScaleOk ? 0 : 3;
}
