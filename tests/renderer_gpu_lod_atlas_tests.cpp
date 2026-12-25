// GPU LOD atlas renderer integration tests: persistent multi-resolution
// cluster atlas uploaded once per entity, per-frame GPU projected-error
// selection, CPU-mirror oracle validation, and the atlas indirect draw path.
// Edge cases covered: near-camera all-fine (full source coverage), far-camera
// coarsening, round-trip refinement, world-transform rebuild, repeated frames,
// and D3D12 + Vulkan backends.
#include "black_mesh_asset.h"
#include "black_mesh_page_residency.h"
#include "black_mesh_gpu_lod.h"
#include "black_mesh_lod_runtime.h"
#include "renderer.h"
#include "scene.h"
#include "rhi_test_common.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>

namespace {

std::string EnvironmentVariable(const char* name) {
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || !value) return {};
    std::string result(value);
    std::free(value);
    return result;
}

// 24x12 quad-grid source mesh: big enough for several LOD levels, small
// enough for a fast test. Same recipe as the existing renderer GPU-culling
// fixture so the recursive hierarchy builds with multiple levels.
struct MirrorSelectionSummary {
    std::uint64_t triangles = 0;
    std::uint32_t minimumSelectedLevel = UINT32_MAX;
    std::uint32_t maximumSelectedLevel = 0;
    std::uint32_t clusterCount = 0;
};

MirrorSelectionSummary MirrorSelection(
    const black::mesh::GpuLodHierarchy& hierarchy,
    const black::math::Vec3& camera,
    float projectionScale,
    float nearPlane,
    float refineThreshold) {
    MirrorSelectionSummary summary;
    std::vector<std::uint32_t> stack(hierarchy.rootNodes.begin(), hierarchy.rootNodes.end());
    while (!stack.empty()) {
        const auto nodeId = stack.back();
        stack.pop_back();
        const auto& node = hierarchy.nodes[nodeId];
        const float dx = node.bounds.sphereCenter[0] - camera.x;
        const float dy = node.bounds.sphereCenter[1] - camera.y;
        const float dz = node.bounds.sphereCenter[2] - camera.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float nearest = (std::max)(distance - node.bounds.sphereRadius, nearPlane);
        const float pixels =
            static_cast<float>(node.cumulativeGeometricError) * projectionScale / nearest;
        const bool descend = pixels > refineThreshold;
        if (descend) {
            for (const auto& child : node.children) {
                if (child.kind == black::mesh::HierarchyChildKind::node) {
                    stack.push_back(child.index);
                } else {
                    const auto& cluster = hierarchy.geometry.clusters[child.index];
                    summary.triangles += cluster.triangleCount;
                    ++summary.clusterCount;
                    summary.minimumSelectedLevel =
                        (std::min)(summary.minimumSelectedLevel, 0u);
                }
            }
        } else {
            for (const auto clusterId : node.coarseClusterIds) {
                const auto& cluster = hierarchy.geometry.clusters[clusterId];
                summary.triangles += cluster.triangleCount;
                ++summary.clusterCount;
                summary.minimumSelectedLevel =
                    (std::min)(summary.minimumSelectedLevel, node.level);
                summary.maximumSelectedLevel =
                    (std::max)(summary.maximumSelectedLevel, node.level);
            }
        }
    }
    if (summary.minimumSelectedLevel == UINT32_MAX)
        summary.minimumSelectedLevel = 0;
    return summary;
}

std::shared_ptr<black::MeshData> MakeGridMesh(std::uint32_t columns, std::uint32_t rows) {
    auto mesh = std::make_shared<black::MeshData>();
    for (std::uint32_t y = 0; y <= rows; ++y) {
        for (std::uint32_t x = 0; x <= columns; ++x) {
            black::MeshVertex vertex{};
            vertex.position[0] = (static_cast<float>(x) - static_cast<float>(columns) * 0.5f) * 0.25f;
            vertex.position[1] = (static_cast<float>(y) - static_cast<float>(rows) * 0.5f) * 0.25f;
            vertex.position[2] = 0.0f;
            vertex.color[0] = 0.25f + 0.7f * static_cast<float>(x) / columns;
            vertex.color[1] = 0.3f + 0.6f * static_cast<float>(y) / rows;
            vertex.color[2] = 0.8f;
            mesh->vertices.push_back(vertex);
        }
    }
    for (std::uint32_t y = 0; y < rows; ++y) {
        for (std::uint32_t x = 0; x < columns; ++x) {
            const std::uint32_t a = y * (columns + 1) + x;
            const std::uint32_t b = a + 1;
            const std::uint32_t c = a + columns + 1;
            const std::uint32_t d = c + 1;
            mesh->indices.insert(mesh->indices.end(), {a, b, d, a, d, c});
        }
    }
    return mesh;
}

} // namespace

int main(int argc, char** argv) {
    const bool ownerCacheOnly = argc == 2 && std::strcmp(argv[1], "--owner-cache-only") == 0;
    if (argc != 1 && !ownerCacheOnly) return EXIT_FAILURE;
    int failures = 0;
    auto check = [&](bool value, const char* message) {
        if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
    };

    HWND hwnd = rhi_test::CreateHiddenWindow(L"BlackEngineGpuLodAtlasTest");
    check(hwnd != nullptr, "hidden GPU LOD atlas test window created");
    if (!hwnd) return EXIT_FAILURE;
    // Keep the swapchain test window hidden; the renderer does not need
    // a visible desktop window for deterministic off-screen validation.
    RECT client{};
    GetClientRect(hwnd, &client);
    const std::uint32_t width = static_cast<std::uint32_t>((std::max)(client.right, 640L));
    const std::uint32_t height = static_cast<std::uint32_t>((std::max)(client.bottom, 480L));

    const std::string originalGpuOverride = EnvironmentVariable("BLACK_ENGINE_GPU_CULLING");
    const std::string originalLodValidation = EnvironmentVariable("BLACK_ENGINE_VALIDATE_GPU_LOD");
    const std::string originalErrorDialogs = EnvironmentVariable("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS");
    const std::string originalInjectedDeviceLoss =
        EnvironmentVariable("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE");
    const bool noValidationSmoke =
        !ownerCacheOnly && EnvironmentVariable("BLACK_ENGINE_ATLAS_TEST_NO_VALIDATION") == "1";
    _putenv_s("BLACK_ENGINE_GPU_CULLING", "");
    _putenv_s("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS", "1");
    _putenv_s("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", "");
    // The main suite exercises the expensive CPU oracle at every camera
    // change. A dedicated production-mode smoke test leaves validation disabled
    // and verifies that no readback allocation/fence-wait path is required.
    _putenv_s("BLACK_ENGINE_VALIDATE_GPU_LOD", noValidationSmoke ? "" : "1");
    black::Renderer renderer;
    renderer.SetVsync(false);
    if (ownerCacheOnly) {
        const auto gpuHint = EnvironmentVariable("BLACK_ENGINE_GPU");
        if (!gpuHint.empty()) renderer.SetGpuHint(gpuHint.c_str());
    }
    const std::string backend = EnvironmentVariable("BLACK_ENGINE_BACKEND");
    const black::rhi::Api api = backend == "vulkan" ? black::rhi::Api::Vulkan
                                                     : black::rhi::Api::Direct3D;
    const bool initialized = renderer.Initialize(hwnd, width, height, api);
    check(initialized, "renderer initializes for the GPU LOD atlas path");
    if (!initialized) {
        std::cerr << "renderer init error: " << renderer.LastError() << '\n';
        return EXIT_FAILURE;
    }
    const auto projection = black::math::PerspectiveFovRH(
        0.7853981634f, static_cast<float>(width) / static_cast<float>(height), 0.1f, 5000.0f);
    renderer.SetProjection(projection);

    // Zero-work edge case: an empty scene must not leave stale LOD atlas
    // counters or require any GPU LOD frontier/indirect work.
    {
        black::Scene emptyScene;
        check(renderer.Render(emptyScene), "empty scene renders without GPU LOD work");
        const auto emptyDiagnostics = renderer.Diagnostics();
        check(emptyDiagnostics.blackMeshLodEntities == 0 &&
              emptyDiagnostics.blackMeshLodAtlasClusters == 0 &&
              emptyDiagnostics.blackMeshLodSelectedClusters == 0 &&
              emptyDiagnostics.blackMeshLodSelectedTriangles == 0,
              "empty scene reports a zero-sized Black-Mesh LOD workload");
    }

    auto source = MakeGridMesh(16, 8);
    const std::uint32_t sourceTriangles =
        static_cast<std::uint32_t>(source->indices.size() / 3);

    if (ownerCacheOnly) {
        // Identical content but unrelated ownership must not share native
        // buffers. An aliasing shared pointer with the same owner must share.
        auto unrelated = MakeGridMesh(16, 8);
        std::shared_ptr<const black::MeshData> alias(source, source.get());
        black::Scene scene;
        const auto a = scene.Add(black::MeshInstance{source});
        const auto b = scene.Add(black::MeshInstance{unrelated});
        const auto aliasEntity = scene.Add(black::MeshInstance{alias});
        check(a && b && aliasEntity && scene.SetBlackMeshLodEnabled(a, true) &&
              scene.SetBlackMeshLodEnabled(b, true) && scene.SetBlackMeshLodEnabled(aliasEntity, true),
              "three instances and two owner identities enabled");
        renderer.SetView(black::math::LookAtRH(
            {0.0f,0.0f,6.0f},{0.0f,0.0f,0.0f},{0.0f,1.0f,0.0f}));
        const auto before = renderer.Diagnostics();
        const auto render = [&] {
            if (!renderer.Render(scene)) {
                std::cerr << renderer.LastError() << '\n';
                return false;
            }
            return true;
        };
        check(render(), "owner-indexed three-entity atlas renders");
        auto diag = renderer.Diagnostics();
        check(diag.gpuCullingOracleValidated && diag.blackMeshLodEntities == 3,
              "three native atlas instances validate against CPU oracle");
        check(diag.blackMeshLodSharedGeometryBuilds == before.blackMeshLodSharedGeometryBuilds + 2 &&
              diag.blackMeshLodSharedGeometryReuseHits == before.blackMeshLodSharedGeometryReuseHits + 1 &&
              diag.blackMeshLodSharedGeometryCandidatesExamined == before.blackMeshLodSharedGeometryCandidatesExamined + 1 &&
              diag.blackMeshLodSharedGeometryCacheEntries == 2,
              "only the same-owner candidate is examined and reused");
        check(scene.Remove(a) && render(), "remove one same-owner instance");
        check(renderer.Diagnostics().blackMeshLodSharedGeometryCacheEntries == 2,
              "live alias retains its owner's cache entry");
        check(scene.Remove(aliasEntity) && render(), "remove last same-owner instance");
        check(renderer.Diagnostics().blackMeshLodSharedGeometryCacheEntries == 1,
              "last owner immediately removes its cache entry");
        check(scene.Remove(b) && render(), "remove unrelated owner");
        check(renderer.Diagnostics().blackMeshLodSharedGeometryCacheEntries == 0 &&
              renderer.Diagnostics().blackMeshLodSharedGeometryResidentBytes == 0,
              "last live atlas releases entries and immutable GPU residency");
        const auto fresh = scene.Add(black::MeshInstance{source});
        check(fresh && scene.SetBlackMeshLodEnabled(fresh, true) && render(),
              "re-add retired owner and build fresh native geometry");
        diag = renderer.Diagnostics();
        check(diag.blackMeshLodSharedGeometryCacheEntries == 1 &&
              diag.blackMeshLodSharedGeometryBuilds == before.blackMeshLodSharedGeometryBuilds + 3 &&
              diag.blackMeshLodSharedGeometryCandidatesExamined == before.blackMeshLodSharedGeometryCandidatesExamined + 1,
              "fresh owner does not scan unrelated or retired payloads");
        std::cout << (failures ? "Owner-indexed LOD cache FAIL\n" : "Owner-indexed LOD cache PASS\n");
        return failures ? EXIT_FAILURE : EXIT_SUCCESS;
    }

    if (noValidationSmoke) {
        black::Scene productionScene;
        const auto productionEntity =
            productionScene.Add(black::MeshInstance{source});
        check(static_cast<bool>(productionEntity) &&
              productionScene.SetBlackMeshLodEnabled(productionEntity, true),
              "production-mode smoke enables one Black-Mesh atlas entity");
        renderer.SetView(black::math::LookAtRH(
            {0.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
        check(renderer.Render(productionScene),
              "production-mode atlas renders without CPU oracle validation");
        auto productionDiagnostics = renderer.Diagnostics();
        check(productionDiagnostics.gpuCullingEnabled &&
              productionDiagnostics.gpuIndirectDrawCalls >= 1u &&
              productionDiagnostics.gpuIndirectCountDraw,
              "production-mode atlas still executes GPU-driven indirect drawing");
        check(!productionDiagnostics.gpuCullingOracleValidated &&
              productionDiagnostics.blackMeshLodReadbackResidentBytes == 0u,
              "validation-disabled atlas allocates zero readback residency");
        check(productionDiagnostics.blackMeshLodMutableGpuResidentBytes > 0u &&
              productionDiagnostics.blackMeshLodMutableCpuResidentBytes > 0u,
              "production-mode atlas retains only required mutable GPU/CPU residency");

        auto moved = black::math::Identity();
        moved.at(3, 0) = 1.0f;
        check(productionScene.UpdateTransform(productionEntity, moved) &&
              renderer.Render(productionScene),
              "validation-disabled transform update renders without readback");
        productionDiagnostics = renderer.Diagnostics();
        check(productionDiagnostics.blackMeshLodReadbackResidentBytes == 0u &&
              productionDiagnostics.blackMeshLodAtlasTransformUpdates >= 1u,
              "production-mode transform refresh keeps readback residency at zero");

        _putenv_s("BLACK_ENGINE_GPU_CULLING", originalGpuOverride.c_str());
        _putenv_s("BLACK_ENGINE_VALIDATE_GPU_LOD", originalLodValidation.c_str());
        _putenv_s("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS", originalErrorDialogs.c_str());
        _putenv_s("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE",
                  originalInjectedDeviceLoss.c_str());
        if (failures == 0)
            std::cout << "GPU LOD atlas production mode verified: readbackBytes=0; "
                         "oracle=OFF; indirectDraw=PASS; transformUpdate=PASS\n";
        return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    renderer.SetBlackMeshVisibilityFeedbackEnabled(true);

    // Build the CPU reference with the same default policy used by the
    // renderer. This fixture intentionally reaches a deep, one-root hierarchy
    // so the near/far GPU checks prove both all-fine and all-coarse states.
    black::mesh::BlackMeshLodRuntime referenceRuntime;
    const auto referenceInit = referenceRuntime.Initialize(source);
    check(static_cast<bool>(referenceInit), "CPU reference LOD hierarchy builds for GPU oracle fixture");
    const auto& referenceHierarchy = referenceRuntime.Hierarchy();
    check(referenceHierarchy.levels.size() >= 4,
          "GPU LOD fixture contains a deep recursive hierarchy");
    check(!referenceHierarchy.levels.empty() &&
          referenceHierarchy.levels.back().groups.size() == 1,
          "GPU LOD fixture reaches a single coarsest root group");
    const std::uint64_t allCoarseTriangles = referenceHierarchy.levels.empty() ? 0u :
        static_cast<std::uint64_t>(referenceHierarchy.levels.back().outputTriangleCount);
    black::mesh::GpuLodHierarchy gpuReference;
    const auto gpuReferenceBuild = black::mesh::BuildGpuLodHierarchy(
        referenceHierarchy, referenceRuntime.Links(), gpuReference);
    check(static_cast<bool>(gpuReferenceBuild),
          "CPU reference hierarchy converts to the GPU LOD atlas contract");
    black::mesh::BlackMeshRuntimeAsset runtimeAsset;
    std::wstring streamingAssetPath;
    std::vector<black::mesh::BlackMeshPageFileRange> streamingRanges;
    if (gpuReferenceBuild) {
        wchar_t assetTempDir[MAX_PATH]{};
        GetTempPathW(MAX_PATH, assetTempDir);
        // Native D3D12 and Vulkan atlas tests run concurrently under CTest.
        // Give each process its own fixture: sharing one path races
        // CreateFileW and can make an otherwise correct test fail.
        const std::wstring assetPath =
            std::wstring(assetTempDir) + L"black_mesh_renderer_preprocessed_" +
            std::to_wstring(GetCurrentProcessId()) + L".bsx";
        std::string assetError;
        const auto assetWritten = black::mesh::WriteBlackMeshAsset(
            assetPath, *source, gpuReference, assetError);
        if (!assetWritten)
            std::cerr << "preprocessed renderer asset write error: "
                      << assetError << '\n';
        check(static_cast<bool>(assetWritten),
              "renderer fixture writes a preprocessed BSX asset");

        black::MappedBsxAsset mappedAsset;
        const bool assetOpened =
            assetWritten && mappedAsset.Open(assetPath, assetError);
        if (!assetOpened)
            std::cerr << "preprocessed renderer asset open error: "
                      << assetError << '\n';
        check(assetOpened,
              "renderer fixture maps the preprocessed BSX asset");
        if (assetOpened) {
            const auto runtimeLoaded =
                black::mesh::LoadBlackMeshRuntimeAsset(
                    mappedAsset, runtimeAsset, assetError);
            if (!runtimeLoaded)
                std::cerr << "preprocessed renderer runtime load error: "
                          << assetError << '\n';
            check(static_cast<bool>(runtimeLoaded) && runtimeAsset,
                  "renderer fixture loads a runtime-ready BSX mesh/hierarchy pair");
            if (runtimeLoaded && runtimeAsset && runtimeAsset.pageLayout) {
                streamingRanges.clear();
                for (std::uint32_t page = 0;
                     page < runtimeAsset.pageLayout->pages.size(); ++page) {
                    black::mesh::BlackMeshPageFileRange range;
                    const auto rangeResult =
                        black::mesh::GetBlackMeshPagePayloadFileRange(
                            mappedAsset, *runtimeAsset.pageLayout, page,
                            range, assetError);
                    if (!rangeResult) {
                        streamingRanges.clear();
                        break;
                    }
                    streamingRanges.push_back(range);
                }
                if (streamingRanges.size() ==
                    runtimeAsset.pageLayout->pages.size())
                    streamingAssetPath = assetPath;
            }
        }
        mappedAsset.Close();
        if (streamingAssetPath.empty())
            DeleteFileW(assetPath.c_str());

        if (runtimeAsset) {
            check(renderer.SetBlackMeshPreprocessedHierarchy(
                      runtimeAsset.sourceMesh, runtimeAsset.hierarchy),
                  "renderer registers the BSX-loaded preprocessed hierarchy");
            if (!streamingAssetPath.empty()) {
                check(renderer.SetBlackMeshStreamingSource(
                          runtimeAsset.sourceMesh, streamingAssetPath,
                          runtimeAsset.pageLayout, streamingRanges,
                          64ull * 1024ull * 1024ull,
                          64ull * 1024ull * 1024ull),
                      "renderer registers the BSX page stream on its live RHI device");
            }
        }
    }
    const std::shared_ptr<const black::MeshData> runtimeSource =
        runtimeAsset ? runtimeAsset.sourceMesh : source;
    const std::uint64_t expectedRetirableAtlasRasterBytes =
        gpuReferenceBuild
            ? static_cast<std::uint64_t>(gpuReference.geometry.vertices.size()) *
                  sizeof(black::MeshVertex) +
              static_cast<std::uint64_t>(gpuReference.geometry.indices.size()) *
                  sizeof(std::uint32_t)
            : 0u;

    const float projectionScale = static_cast<float>(height) /
        (2.0f * std::tan(0.7853981634f * 0.5f));
    MirrorSelectionSummary mixedReference{};
    black::math::Vec3 mixedCamera{};
    bool foundMixedReference = false;
    const std::array<float, 5> candidateX{-2.5f, -1.25f, 0.0f, 1.25f, 2.5f};
    const std::array<float, 10> candidateZ{5.0f, 7.0f, 10.0f, 14.0f, 20.0f,
                                          30.0f, 45.0f, 70.0f, 120.0f, 220.0f};
    if (gpuReferenceBuild) {
        for (const float z : candidateZ) {
            for (const float x : candidateX) {
                const black::math::Vec3 candidate{x, 0.0f, z};
                const auto summary = MirrorSelection(
                    gpuReference, candidate, projectionScale, 0.1f, 2.0f);
                if (summary.minimumSelectedLevel < summary.maximumSelectedLevel) {
                    mixedCamera = candidate;
                    mixedReference = summary;
                    foundMixedReference = true;
                    break;
                }
            }
            if (foundMixedReference) break;
        }
    }
    check(foundMixedReference,
          "reference traversal finds a camera with a genuine mixed-depth frontier");

    black::Scene scene;
    const auto entity = scene.Add(black::MeshInstance{runtimeSource});
    check(static_cast<bool>(entity), "LOD source mesh accepted by Scene");
    check(scene.SetBlackMeshLodEnabled(entity, true), "Scene enables Black-Mesh LOD");

    // Near camera: projected error forces refinement to the lossless base
    // clusters — the selected triangle count must equal the source count.
    renderer.SetView(black::math::LookAtRH(
        {0.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    bool rendered = renderer.Render(scene);
    if (!rendered) std::cerr << "near atlas render error: " << renderer.LastError() << '\n';
    check(rendered, "near-camera atlas frame renders");
    auto diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingEnabled, "atlas path reports GPU culling active");
    check(diagnostics.gpuCullingOracleValidated, "atlas selection passes the CPU mirror oracle");
    check(diagnostics.gpuIndirectDrawCalls >= 1, "atlas submits at least one indirect draw");
    check(diagnostics.gpuIndirectCountDraw, "atlas uses a GPU count-buffer indirect draw");
    check(diagnostics.blackMeshLodEntities == 1, "one atlas-driven entity reported");
    check(diagnostics.blackMeshLodPreprocessedHierarchyUses == 1u,
          "atlas consumes the registered preprocessed hierarchy without rebuilding CPU LOD");
    check(diagnostics.blackMeshLodAtlasClusters > diagnostics.blackMeshLodSelectedClusters,
          "atlas holds more clusters than the near-camera selection uses");
    check(diagnostics.blackMeshLodSelectedClusters > 0, "near-camera selection emits clusters");
    check(diagnostics.blackMeshLodSelectedTriangles == sourceTriangles,
          "near-camera GPU selection covers the full lossless source");
    const std::uint64_t nearTriangles = diagnostics.blackMeshLodSelectedTriangles;
    const std::uint32_t nearClusters = diagnostics.blackMeshLodSelectedClusters;
    const std::uint32_t initialAtlasBuilds = diagnostics.blackMeshLodAtlasBuilds;
    const std::uint32_t initialTransformUpdates = diagnostics.blackMeshLodAtlasTransformUpdates;
    check(initialAtlasBuilds == 1 && initialTransformUpdates == 0,
          "initial atlas is built once without transform updates");
    std::cout << "Atlas near: " << diagnostics.blackMeshLodSelectedClusters << "/"
              << diagnostics.blackMeshLodAtlasClusters << " clusters, "
              << nearTriangles << " source triangles" << std::endl;

    check(renderer.Render(scene), "repeated near-camera frame reuses the atlas safely");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingEnabled, "repeated frame keeps the atlas path active");
    std::vector<std::uint32_t> visibilityFeedback;
    std::uint64_t visibilityFeedbackSerial = 0u;
    bool feedbackReady = renderer.LastBlackMeshVisibilityFeedback(
        runtimeSource, visibilityFeedback, visibilityFeedbackSerial);
    for (int attempt = 0; attempt < 12 && !feedbackReady; ++attempt) {
        Sleep(1);
        check(renderer.Render(scene),
              "visibility-feedback progress frame renders without blocking");
        diagnostics = renderer.Diagnostics();
        feedbackReady = renderer.LastBlackMeshVisibilityFeedback(
            runtimeSource, visibilityFeedback, visibilityFeedbackSerial);
    }
    check(feedbackReady &&
          diagnostics.blackMeshVisibilityFeedbackAvailable &&
          visibilityFeedbackSerial != 0u &&
          visibilityFeedbackSerial < diagnostics.lastSubmittedSerial,
          "GPU LOD visibility feedback publishes a completed earlier-frame snapshot");
    check(visibilityFeedback.size() == nearClusters,
          "near-camera visibility feedback matches the validated selected-cluster count");
    check(std::is_sorted(visibilityFeedback.begin(), visibilityFeedback.end()) &&
          std::adjacent_find(visibilityFeedback.begin(), visibilityFeedback.end()) ==
              visibilityFeedback.end(),
          "visibility feedback cluster IDs are sorted and unique");
    check(std::all_of(
              visibilityFeedback.begin(), visibilityFeedback.end(),
              [&](std::uint32_t clusterId) {
                  return clusterId < diagnostics.blackMeshLodAtlasClusters;
              }),
          "visibility feedback contains only valid logical atlas cluster IDs");
    check(diagnostics.blackMeshVisibilityFeedbackClusters ==
              visibilityFeedback.size(),
          "visibility feedback diagnostics report the published cluster demand");
    if (!streamingAssetPath.empty()) {
        std::vector<std::uint32_t> expectedGpuPageRequests;
        expectedGpuPageRequests.reserve(visibilityFeedback.size());
        for (const auto clusterId : visibilityFeedback) {
            check(clusterId < runtimeAsset.pageLayout->clusterToPage.size(),
                  "visibility feedback cluster maps into the BSX page table");
            if (clusterId < runtimeAsset.pageLayout->clusterToPage.size())
                expectedGpuPageRequests.push_back(
                    runtimeAsset.pageLayout->clusterToPage[clusterId]);
        }
        std::sort(expectedGpuPageRequests.begin(),
                  expectedGpuPageRequests.end());
        expectedGpuPageRequests.erase(
            std::unique(expectedGpuPageRequests.begin(),
                        expectedGpuPageRequests.end()),
            expectedGpuPageRequests.end());

        std::vector<std::uint32_t> gpuPageRequests;
        std::uint64_t gpuPageRequestSerial = 0u;
        bool gpuPageRequestReady =
            renderer.LastBlackMeshPageRequestFeedback(
                runtimeSource, gpuPageRequests,
                gpuPageRequestSerial);
        for (int attempt = 0;
             attempt < 32 && !gpuPageRequestReady; ++attempt) {
            Sleep(1);
            check(renderer.Render(scene),
                  "GPU page-request feedback progress frame renders");
            diagnostics = renderer.Diagnostics();
            gpuPageRequestReady =
                renderer.LastBlackMeshPageRequestFeedback(
                    runtimeSource, gpuPageRequests,
                    gpuPageRequestSerial);
        }
        check(gpuPageRequestReady &&
              diagnostics.blackMeshGpuPageRequestAvailable &&
              gpuPageRequestSerial != 0u &&
              gpuPageRequestSerial <= diagnostics.lastSubmittedSerial,
              "GPU page-request compaction publishes a completed request snapshot");
        check(gpuPageRequests == expectedGpuPageRequests,
              "GPU selected-cluster page compaction exactly matches the independent CPU page-set reference");
        check(std::is_sorted(gpuPageRequests.begin(), gpuPageRequests.end()) &&
              std::adjacent_find(gpuPageRequests.begin(),
                                 gpuPageRequests.end()) ==
                  gpuPageRequests.end(),
              "GPU page-request feedback is sorted and duplicate-free");
        check(diagnostics.blackMeshGpuPageRequestPages ==
                  gpuPageRequests.size() &&
              diagnostics.blackMeshGpuPageRequestBufferBytes > 0u,
              "GPU page-request diagnostics expose compacted page count and resident buffer bytes");
        bool streamingReady =
            diagnostics.blackMeshStreamingFallbackReady &&
            diagnostics.blackMeshStreamingDemandClusters != 0u &&
            diagnostics.blackMeshStreamingReadyDemandClusters ==
                diagnostics.blackMeshStreamingDemandClusters;
        for (int attempt = 0; attempt < 500 && !streamingReady; ++attempt) {
            Sleep(1);
            check(renderer.Render(scene),
                  "renderer visibility-driven streaming progress frame renders");
            diagnostics = renderer.Diagnostics();
            streamingReady =
                diagnostics.blackMeshStreamingFallbackReady &&
                diagnostics.blackMeshStreamingDemandClusters != 0u &&
                diagnostics.blackMeshStreamingReadyDemandClusters ==
                    diagnostics.blackMeshStreamingDemandClusters;
        }
        check(diagnostics.blackMeshStreamingEnabled &&
              diagnostics.blackMeshStreamingFallbackReady,
              "renderer keeps the monolithic atlas visible while streamed pinned fallback becomes GPU-ready");
        check(diagnostics.blackMeshStreamingDemandClusters ==
                  visibilityFeedback.size() &&
              diagnostics.blackMeshStreamingReadyDemandClusters ==
                  diagnostics.blackMeshStreamingDemandClusters,
              "GPU-selected logical cluster demand reaches fence-complete streamed residency");
        check(diagnostics.blackMeshStreamingCpuReadyPages > 0u &&
              diagnostics.blackMeshStreamingGpuReadyPages > 0u &&
              diagnostics.blackMeshStreamingGpuResidentBytes > 0u,
              "renderer-owned streamer materializes real CPU and DeviceLocal BSX pages");
        check(diagnostics.blackMeshStreamingFailureCount == 0u,
              "renderer visibility-driven streaming completes without I/O or upload failures");
        const auto pageRequestSerialBeforeResidencyFilter =
            gpuPageRequestSerial;
        bool residentRequestsSuppressed = false;
        for (int attempt = 0;
             attempt < 64 && !residentRequestsSuppressed; ++attempt) {
            Sleep(1);
            check(renderer.Render(scene),
                  "resident-page request suppression progress frame renders");
            diagnostics = renderer.Diagnostics();
            std::vector<std::uint32_t> filteredRequests;
            std::uint64_t filteredSerial = 0u;
            if (renderer.LastBlackMeshPageRequestFeedback(
                    runtimeSource, filteredRequests, filteredSerial) &&
                filteredSerial > pageRequestSerialBeforeResidencyFilter &&
                filteredRequests.empty()) {
                residentRequestsSuppressed = true;
            }
        }
        check(residentRequestsSuppressed &&
              diagnostics.blackMeshGpuPageRequestAvailable &&
              diagnostics.blackMeshGpuPageRequestPages == 0u,
              "GPU residency table suppresses page requests once the selected frontier is already fence-resident");
        bool streamedDrawActive =
            diagnostics.blackMeshStreamingDrawEntities == 1u &&
            diagnostics.blackMeshStreamingDrawClusters ==
                diagnostics.blackMeshStreamingDemandClusters;
        for (int attempt = 0; attempt < 32 && !streamedDrawActive; ++attempt) {
            Sleep(1);
            check(renderer.Render(scene),
                  "stable near-camera frame progresses streamed draw activation");
            diagnostics = renderer.Diagnostics();
            streamedDrawActive =
                diagnostics.blackMeshStreamingDrawEntities == 1u &&
                diagnostics.blackMeshStreamingDrawClusters ==
                    diagnostics.blackMeshStreamingDemandClusters;
        }
        check(streamedDrawActive &&
              diagnostics.blackMeshStreamingDrawPageBatches > 0u &&
              diagnostics.blackMeshStreamingAtlasFallbackEntities == 0u,
              "stable fully-resident selection atomically switches from atlas fallback to streamed page draws");
        check(expectedRetirableAtlasRasterBytes > 0u &&
              diagnostics.blackMeshStreamingRetiredAtlasRasterBytes ==
                  expectedRetirableAtlasRasterBytes,
              "steady-state streaming retires the exact redundant shared atlas vertex/index bytes");

        bool hzbStable = diagnostics.blackMeshHzbHistoryValid &&
                         diagnostics.blackMeshHzbHistoryUsed &&
                         diagnostics.blackMeshHzbQueries > 0u &&
                         diagnostics.blackMeshHzbFailureCount == 0u;
        for (int attempt = 0; attempt < 64 && !hzbStable; ++attempt) {
            Sleep(1);
            check(renderer.Render(scene),
                  "stable near-camera frame warms and consumes temporal HZB");
            diagnostics = renderer.Diagnostics();
            hzbStable = diagnostics.blackMeshHzbHistoryValid &&
                        diagnostics.blackMeshHzbHistoryUsed &&
                        diagnostics.blackMeshHzbQueries > 0u &&
                        diagnostics.blackMeshHzbFailureCount == 0u;
        }
        check(hzbStable &&
              diagnostics.blackMeshHzbHistoryEpoch ==
                  diagnostics.blackMeshStreamingSelectionEpoch &&
              diagnostics.blackMeshHzbHistorySerial != 0u,
              "stable streamed rendering consumes previous-frame GPU HZB with matching selection epoch");

        const std::uint32_t resizedWidth = width - 32u;
        const std::uint32_t resizedHeight = height - 24u;
        const auto preResizeEpoch =
            diagnostics.blackMeshStreamingSelectionEpoch;
        check(renderer.Resize(resizedWidth, resizedHeight),
              "renderer resizes while Black-Mesh temporal HZB is active");
        check(renderer.Render(scene),
              "first resized Black-Mesh frame renders fail-open");
        diagnostics = renderer.Diagnostics();
        check(!diagnostics.blackMeshHzbHistoryUsed &&
              diagnostics.blackMeshHzbHistoryValid &&
              diagnostics.blackMeshStreamingSelectionEpoch !=
                  preResizeEpoch &&
              diagnostics.blackMeshHzbHistoryEpoch ==
                  diagnostics.blackMeshStreamingSelectionEpoch,
              "resize advances the selection epoch, rejects old HZB history, and seeds matching new history");

        bool resizedHzbRewarmed =
            diagnostics.blackMeshHzbHistoryUsed &&
            diagnostics.blackMeshHzbQueries > 0u;
        for (int attempt = 0;
             attempt < 64 && !resizedHzbRewarmed; ++attempt) {
            Sleep(1);
            check(renderer.Render(scene),
                  "stable resized frame rewarms temporal HZB");
            diagnostics = renderer.Diagnostics();
            resizedHzbRewarmed =
                diagnostics.blackMeshHzbHistoryUsed &&
                diagnostics.blackMeshHzbQueries > 0u &&
                diagnostics.blackMeshHzbFailureCount == 0u;
        }
        check(resizedHzbRewarmed,
              "temporal HZB resumes only after valid resized history and current feedback are available");

        const auto resizedEpoch =
            diagnostics.blackMeshStreamingSelectionEpoch;
        check(renderer.Resize(width, height),
              "renderer restores original extent after HZB resize test");
        check(renderer.Render(scene),
              "first restored-extent Black-Mesh frame renders fail-open");
        diagnostics = renderer.Diagnostics();
        check(!diagnostics.blackMeshHzbHistoryUsed &&
              diagnostics.blackMeshStreamingSelectionEpoch != resizedEpoch,
              "restoring viewport extent invalidates HZB history and advances selection epoch again");


    }

    // Far camera: selection must coarsen below the source triangle count.
    renderer.SetView(black::math::LookAtRH(
        {0.0f, 0.0f, 900.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    rendered = renderer.Render(scene);
    if (!rendered) std::cerr << "far atlas render error: " << renderer.LastError() << '\n';
    check(rendered, "far-camera atlas frame renders");
    diagnostics = renderer.Diagnostics();
    if (!streamingAssetPath.empty()) {
        check(!diagnostics.blackMeshHzbHistoryUsed &&
              diagnostics.blackMeshHzbHistoryValid &&
              diagnostics.blackMeshHzbHistoryEpoch ==
                  diagnostics.blackMeshStreamingSelectionEpoch,
              "camera selection-epoch change fails open for HZB immediately while seeding new history");
        check(diagnostics.blackMeshStreamingDrawEntities == 1u &&
              diagnostics.blackMeshStreamingPinnedFallbackDrawEntities == 1u &&
              diagnostics.blackMeshStreamingPinnedFallbackDrawClusters > 0u &&
              diagnostics.blackMeshStreamingAtlasFallbackEntities == 0u,
              "camera epoch change atomically uses the proven pinned streamed fallback instead of stale fine pages or atlas geometry");
    }
    check(diagnostics.gpuCullingOracleValidated, "far-camera selection passes the CPU mirror oracle");
    check(diagnostics.blackMeshLodSelectedTriangles < nearTriangles,
          "far camera selects fewer triangles than the lossless frontier");
    check(allCoarseTriangles > 0 &&
          diagnostics.blackMeshLodSelectedTriangles == allCoarseTriangles,
          "far camera reaches the one-root all-coarse reference representation");
    const std::uint64_t farTriangles = diagnostics.blackMeshLodSelectedTriangles;
    const std::uint32_t farClusters = diagnostics.blackMeshLodSelectedClusters;
    const std::uint32_t farAtlasBuilds = diagnostics.blackMeshLodAtlasBuilds;
    const std::uint32_t farTransformUpdates = diagnostics.blackMeshLodAtlasTransformUpdates;
    check(diagnostics.blackMeshLodSelectedClusters <=
              diagnostics.blackMeshLodSourceLeaves * 4u,
          "far camera stays near the coarse representation count");
    std::cout << "Atlas far: " << diagnostics.blackMeshLodSelectedClusters << "/"
              << diagnostics.blackMeshLodAtlasClusters << " clusters, "
              << farTriangles << " source triangles" << std::endl;

    check(renderer.Render(scene), "repeated far-camera frame reuses the selected frontier safely");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated &&
          diagnostics.blackMeshLodSelectedClusters == farClusters &&
          diagnostics.blackMeshLodSelectedTriangles == farTriangles,
          "repeated far-camera frame preserves the exact GPU LOD selection");
    check(diagnostics.blackMeshLodAtlasBuilds == farAtlasBuilds &&
          diagnostics.blackMeshLodAtlasTransformUpdates == farTransformUpdates,
          "repeated far-camera frame performs no atlas rebuild or transform refresh");

    if (!streamingAssetPath.empty()) {
        black::mesh::BlackMeshRefinementPrefetchMap rendererRefinementMap;
        check(static_cast<bool>(
                  black::mesh::BuildBlackMeshRefinementPrefetchMap(
                      *runtimeAsset.hierarchy,
                      *runtimeAsset.pageLayout,
                      rendererRefinementMap)),
              "renderer fixture rebuilds the hierarchy refinement prefetch oracle");

        std::vector<std::uint32_t> farVisibilityFeedback;
        std::uint64_t farVisibilitySerial = visibilityFeedbackSerial;
        bool farFeedbackReady = false;
        for (int attempt = 0; attempt < 32 && !farFeedbackReady; ++attempt) {
            Sleep(1);
            check(renderer.Render(scene),
                  "far-camera refinement-prefetch feedback progress frame renders");
            diagnostics = renderer.Diagnostics();
            farFeedbackReady =
                renderer.LastBlackMeshVisibilityFeedback(
                    runtimeSource, farVisibilityFeedback,
                    farVisibilitySerial) &&
                farVisibilitySerial > visibilityFeedbackSerial;
        }
        check(farFeedbackReady && !farVisibilityFeedback.empty(),
              "far-camera coarse frontier publishes a new visibility snapshot");

        std::vector<std::uint32_t> expectedRefinementPages;
        if (farFeedbackReady) {
            for (const auto clusterId : farVisibilityFeedback) {
                if (clusterId + 1u >=
                    rendererRefinementMap.clusterOffsets.size())
                    continue;
                const auto first =
                    rendererRefinementMap.clusterOffsets[clusterId];
                const auto last =
                    rendererRefinementMap.clusterOffsets[clusterId + 1u];
                expectedRefinementPages.insert(
                    expectedRefinementPages.end(),
                    rendererRefinementMap.pageIds.begin() +
                        static_cast<std::ptrdiff_t>(first),
                    rendererRefinementMap.pageIds.begin() +
                        static_cast<std::ptrdiff_t>(last));
            }
            std::sort(expectedRefinementPages.begin(),
                      expectedRefinementPages.end());
            expectedRefinementPages.erase(
                std::unique(expectedRefinementPages.begin(),
                            expectedRefinementPages.end()),
                expectedRefinementPages.end());
        }
        check(!expectedRefinementPages.empty() &&
              diagnostics.blackMeshRefinementPrefetchPages ==
                  expectedRefinementPages.size() &&
              diagnostics.blackMeshRefinementPrefetchRequests >=
                  expectedRefinementPages.size(),
              "far coarse selection issues exactly the hierarchy-derived immediate-refinement page predictions");
        renderer.ClearBlackMeshStreamingSource(runtimeSource);
        check(renderer.Render(scene),
              "renderer restores monolithic raster fallback before clearing streaming");
        diagnostics = renderer.Diagnostics();
        check(!diagnostics.blackMeshStreamingEnabled &&
              diagnostics.blackMeshStreamingRetiredAtlasRasterBytes == 0u &&
              diagnostics.blackMeshLodSharedGeometryResidentBytes >=
                  expectedRetirableAtlasRasterBytes &&
              diagnostics.gpuCullingOracleValidated,
              "stream clear reversibly restores shared atlas vertex/index residency before page resources are released");
    }

    std::cerr << "PHASE multi-view" << std::endl;
    // Conservative multi-view policy: the far primary view still owns actual
    // raster/frustum culling, while a near auxiliary LOD view may only request
    // finer geometry. Maximum projected error across the two views must recover
    // the same lossless selection as the near primary view without rebuilding
    // atlas geometry or changing per-entity transforms.
    const black::RendererLodView nearAuxiliary{
        black::math::LookAtRH(
            {0.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}),
        projection,
        height};
    check(renderer.SetAdditionalLodViews(&nearAuxiliary, 1u),
          "renderer accepts one auxiliary Black-Mesh LOD view");
    rendered = renderer.Render(scene);
    if (!rendered)
        std::cerr << "multi-view atlas render error: " << renderer.LastError() << '\n';
    check(rendered, "far-primary/near-auxiliary multi-view frame renders");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated,
          "multi-view GPU selection passes the exact-set CPU mirror oracle");
    check(diagnostics.blackMeshLodViewCount == 2u,
          "diagnostics report primary plus one auxiliary LOD view");
    check(diagnostics.blackMeshLodSelectedTriangles == nearTriangles &&
          diagnostics.blackMeshLodSelectedClusters == nearClusters,
          "near auxiliary view conservatively restores the lossless selection");
    check(diagnostics.blackMeshLodAtlasBuilds == farAtlasBuilds &&
          diagnostics.blackMeshLodAtlasTransformUpdates == farTransformUpdates,
          "multi-view refinement changes selection only, not atlas geometry or bounds");

    renderer.ClearAdditionalLodViews();
    rendered = renderer.Render(scene);
    check(rendered, "clearing auxiliary LOD views renders with the primary view only");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated &&
          diagnostics.blackMeshLodViewCount == 1u &&
          diagnostics.blackMeshLodSelectedTriangles == farTriangles &&
          diagnostics.blackMeshLodSelectedClusters == farClusters,
          "clearing auxiliary views returns exactly to the far primary selection");

    std::cerr << "PHASE mixed-depth" << std::endl;
    // Genuine mixed-depth frontier: find it with the independent CPU hierarchy
    // traversal above, then require the hardware GPU path to select the same
    // triangle total while the renderer's exact-set CPU oracle also passes.
    if (foundMixedReference) {
        renderer.SetView(black::math::LookAtRH(
            mixedCamera, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
        rendered = renderer.Render(scene);
        if (!rendered) std::cerr << "mixed-depth atlas render error: " << renderer.LastError() << '\n';
        check(rendered, "mixed-depth atlas frame renders");
        diagnostics = renderer.Diagnostics();
        check(diagnostics.gpuCullingOracleValidated,
              "mixed-depth GPU selection passes the exact-set CPU mirror oracle");
        check(diagnostics.blackMeshLodSelectedTriangles == mixedReference.triangles &&
              diagnostics.blackMeshLodSelectedClusters == mixedReference.clusterCount,
              "mixed-depth hardware traversal matches the independent hierarchy reference");
        check(mixedReference.minimumSelectedLevel < mixedReference.maximumSelectedLevel,
              "mixed-depth reference contains at least two selected LOD depths");
    }

    // Round trip: refinement restores the full source coverage.
    renderer.SetView(black::math::LookAtRH(
        {0.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    rendered = renderer.Render(scene);
    if (!rendered) std::cerr << "round-trip atlas render error: " << renderer.LastError() << '\n';
    check(rendered, "returning camera refines the selection again");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.blackMeshLodSelectedTriangles == nearTriangles &&
              diagnostics.blackMeshLodSelectedTriangles > farTriangles,
          "camera round trip restores the lossless selection");

    std::cerr << "PHASE basic-transforms" << std::endl;
    // World-transform change: local geometry is retained; only world bounds
    // are updated and revalidated. The atlas geometry must not be rebuilt.
    auto enlarged = black::math::Identity();
    enlarged.at(0, 0) = 4.0f;
    enlarged.at(1, 1) = 4.0f;
    enlarged.at(2, 2) = 4.0f;
    check(scene.UpdateTransform(entity, enlarged), "entity world scale changes");
    rendered = renderer.Render(scene);
    if (!rendered) std::cerr << "scaled atlas render error: " << renderer.LastError() << '\n';
    check(rendered, "scaled entity renders through the transformed local-space atlas");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated, "transformed atlas passes the CPU mirror oracle");
    check(diagnostics.blackMeshLodSelectedTriangles >= farTriangles,
          "larger world scale does not reduce selected detail");
    check(diagnostics.blackMeshLodAtlasBuilds == initialAtlasBuilds,
          "world transform does not rebuild atlas geometry");
    check(diagnostics.blackMeshLodAtlasTransformUpdates == initialTransformUpdates + 1u,
          "world transform updates only compact atlas bounds records");

    // Exercise an affine transform with rotation, translation and non-uniform
    // scale. Geometry remains local and the same atlas buffers are retained.
    auto rotatedTranslated = black::math::Identity();
    rotatedTranslated.at(0, 0) = 0.0f;
    rotatedTranslated.at(0, 1) = 2.0f;
    rotatedTranslated.at(1, 0) = -4.0f;
    rotatedTranslated.at(1, 1) = 0.0f;
    rotatedTranslated.at(2, 2) = 1.5f;
    rotatedTranslated.at(3, 0) = 0.25f;
    rotatedTranslated.at(3, 1) = -0.25f;
    check(scene.UpdateTransform(entity, rotatedTranslated),
          "entity rotation, translation and non-uniform scale change");
    rendered = renderer.Render(scene);
    if (!rendered) std::cerr << "affine atlas render error: " << renderer.LastError() << '\n';
    check(rendered, "affine-transformed local-space atlas renders");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated,
          "affine-transformed atlas passes the CPU mirror oracle");
    check(diagnostics.blackMeshLodAtlasBuilds == initialAtlasBuilds,
          "affine transform does not rebuild atlas geometry");
    check(diagnostics.blackMeshLodAtlasTransformUpdates == initialTransformUpdates + 2u,
          "affine transform updates only compact atlas bounds records");

    std::cerr << "PHASE pathological-transforms" << std::endl;
    // Pathological transform/bounds sequence: keep one live atlas while
    // alternating translation, extreme non-uniform scale, reflection/rotation,
    // large scale and finally identity. Every step must invalidate/rebuild only
    // compact world-space bounds, never immutable atlas geometry, and the
    // exact-set CPU mirror must keep matching the GPU selection.
    std::array<black::math::Mat4, 5> pathologicalTransforms{};
    for (auto& transform : pathologicalTransforms) transform = black::math::Identity();
    pathologicalTransforms[0].at(3, 0) = 18.0f;
    pathologicalTransforms[0].at(3, 1) = -3.0f;

    pathologicalTransforms[1].at(0, 0) = 0.02f;
    pathologicalTransforms[1].at(1, 1) = 3.5f;
    pathologicalTransforms[1].at(2, 2) = 0.35f;
    pathologicalTransforms[1].at(3, 0) = -1.75f;
    pathologicalTransforms[1].at(3, 1) = 0.5f;

    pathologicalTransforms[2].at(0, 0) = 0.0f;
    pathologicalTransforms[2].at(0, 1) = -2.0f;
    pathologicalTransforms[2].at(1, 0) = -1.25f;
    pathologicalTransforms[2].at(1, 1) = 0.0f;
    pathologicalTransforms[2].at(2, 2) = -0.75f;
    pathologicalTransforms[2].at(3, 0) = 1.25f;
    pathologicalTransforms[2].at(3, 1) = -0.75f;

    pathologicalTransforms[3].at(0, 0) = 12.0f;
    pathologicalTransforms[3].at(1, 1) = 0.25f;
    pathologicalTransforms[3].at(2, 2) = 4.0f;
    pathologicalTransforms[3].at(3, 0) = -4.0f;
    pathologicalTransforms[3].at(3, 1) = 2.0f;
    // [4] deliberately remains identity to prove no stale transformed bounds
    // survive a return to the original object-space pose.

    const std::uint32_t pathologicalAtlasBuilds = diagnostics.blackMeshLodAtlasBuilds;
    std::uint32_t expectedPathologicalUpdates =
        diagnostics.blackMeshLodAtlasTransformUpdates;
    for (std::size_t step = 0; step < pathologicalTransforms.size(); ++step) {
        check(scene.UpdateTransform(entity, pathologicalTransforms[step]),
              "pathological GPU LOD transform update is accepted");
        rendered = renderer.Render(scene);
        if (!rendered)
            std::cerr << "pathological transform step " << step
                      << " render error: " << renderer.LastError() << '\n';
        check(rendered, "pathological transformed atlas frame renders");
        diagnostics = renderer.Diagnostics();
        ++expectedPathologicalUpdates;
        check(diagnostics.gpuCullingOracleValidated,
              "pathological transformed atlas passes the exact-set CPU mirror oracle");
        check(diagnostics.blackMeshLodAtlasBuilds == pathologicalAtlasBuilds,
              "pathological transform sequence never rebuilds immutable atlas geometry");
        check(diagnostics.blackMeshLodAtlasTransformUpdates == expectedPathologicalUpdates,
              "each pathological transform refreshes compact atlas bounds exactly once");
    }
    check(diagnostics.blackMeshLodSelectedTriangles == sourceTriangles,
          "return-to-identity transform restores the near-camera lossless selection");
    const auto pathologicalStableClusters = diagnostics.blackMeshLodSelectedClusters;
    const auto pathologicalStableTriangles = diagnostics.blackMeshLodSelectedTriangles;
    check(renderer.Render(scene),
          "repeated frame after pathological transform sequence renders");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated &&
          diagnostics.blackMeshLodSelectedClusters == pathologicalStableClusters &&
          diagnostics.blackMeshLodSelectedTriangles == pathologicalStableTriangles,
          "post-sequence repeated frame has no stale transform or selection data");
    check(diagnostics.blackMeshLodAtlasBuilds == pathologicalAtlasBuilds &&
          diagnostics.blackMeshLodAtlasTransformUpdates == expectedPathologicalUpdates,
          "stable post-sequence frame performs no redundant atlas/bounds update");

    std::cerr << "PHASE failure-recovery" << std::endl;
    // Transactional transform-failure recovery: Scene accepts finite matrices,
    // including a zero-scale transform, but the GPU LOD atlas must reject the
    // degenerate world scale before touching compact bounds buffers. A
    // subsequent valid transform must recover on the same atlas without stale
    // state or an immutable-geometry rebuild.
    auto degenerateWorld = black::math::Identity();
    degenerateWorld.at(0, 0) = 0.0f;
    degenerateWorld.at(1, 1) = 0.0f;
    degenerateWorld.at(2, 2) = 0.0f;
    const std::uint32_t preFailureAtlasBuilds = diagnostics.blackMeshLodAtlasBuilds;
    const std::uint32_t preFailureTransformUpdates =
        diagnostics.blackMeshLodAtlasTransformUpdates;
    check(scene.UpdateTransform(entity, degenerateWorld),
          "finite degenerate transform is accepted by Scene for failure injection");
    std::cerr << "FAILREC degenerate-render begin" << std::endl;
    rendered = renderer.Render(scene);
    std::cerr << "FAILREC degenerate-render end result=" << rendered << std::endl;
    check(!rendered, "degenerate GPU LOD transform fails closed");
    check(renderer.LastError().find("world transform is degenerate") != std::string::npos,
          "degenerate transform reports the expected GPU LOD failure");

    auto recoveredWorld = black::math::Identity();
    recoveredWorld.at(3, 0) = 0.5f;
    recoveredWorld.at(3, 1) = -0.125f;
    check(scene.UpdateTransform(entity, recoveredWorld),
          "valid transform is accepted after injected degenerate failure");
    std::cerr << "FAILREC recovery-render begin" << std::endl;
    rendered = renderer.Render(scene);
    std::cerr << "FAILREC recovery-render end result=" << rendered << std::endl;
    if (!rendered)
        std::cerr << "post-failure recovery render error: "
                  << renderer.LastError() << '\n';
    check(rendered, "GPU LOD atlas recovers after degenerate transform failure");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated,
          "recovered atlas passes the exact-set CPU mirror oracle");
    check(diagnostics.blackMeshLodAtlasBuilds == preFailureAtlasBuilds,
          "transform failure recovery reuses immutable atlas geometry");
    check(diagnostics.blackMeshLodAtlasTransformUpdates ==
              preFailureTransformUpdates + 1u,
          "failed transform performs no bounds upload; recovery performs exactly one");
    const auto recoveredClusters = diagnostics.blackMeshLodSelectedClusters;
    const auto recoveredTriangles = diagnostics.blackMeshLodSelectedTriangles;
    std::cerr << "FAILREC stable-render begin" << std::endl;
    check(renderer.Render(scene), "post-failure stable frame renders");
    std::cerr << "FAILREC stable-render end" << std::endl;
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated &&
          diagnostics.blackMeshLodSelectedClusters == recoveredClusters &&
          diagnostics.blackMeshLodSelectedTriangles == recoveredTriangles &&
          diagnostics.blackMeshLodAtlasBuilds == preFailureAtlasBuilds &&
          diagnostics.blackMeshLodAtlasTransformUpdates ==
              preFailureTransformUpdates + 1u,
          "post-failure stable frame has no stale or redundant atlas state");

    std::cerr << "PHASE injected-backend-failure" << std::endl;
    // Replace transform-bound GPU records so the previous buffers enter
    // fence-tagged retirement, then inject a one-shot device-loss-style report
    // only after the native submitted fence has actually completed. The failed
    // frame must not corrupt the atlas; a subsequent frame on the same renderer
    // must recover without rebuilding immutable geometry.
    const auto preInjectedAtlasBuilds = diagnostics.blackMeshLodAtlasBuilds;
    const auto preInjectedTransformUpdates =
        diagnostics.blackMeshLodAtlasTransformUpdates;
    auto injectedFailureWorld = black::math::Identity();
    injectedFailureWorld.at(3, 0) = 0.75f;
    injectedFailureWorld.at(3, 1) = 0.125f;
    check(scene.UpdateTransform(entity, injectedFailureWorld),
          "valid transform is accepted for injected backend-failure retirement");
    renderer.SetView(black::math::LookAtRH(
        {0.25f, 0.0f, 7.5f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    _putenv_s("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", "1");
    rendered = renderer.Render(scene);
    check(!rendered, "injected post-submit device-loss-style failure is reported");
    check(renderer.LastError().find("injected") != std::string::npos &&
          renderer.LastError().find("device loss") != std::string::npos,
          "injected backend failure reports an explicit device-loss diagnostic");
    _putenv_s("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", "");

    renderer.SetView(black::math::LookAtRH(
        {-0.25f, 0.0f, 7.75f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    rendered = renderer.Render(scene);
    if (!rendered)
        std::cerr << "post-injected-loss recovery error: "
                  << renderer.LastError() << '\n';
    check(rendered, "renderer recovers after injected post-submit backend failure");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated,
          "post-injected-loss recovery passes the exact-set CPU mirror oracle");
    check(diagnostics.blackMeshLodAtlasBuilds == preInjectedAtlasBuilds &&
          diagnostics.blackMeshLodAtlasTransformUpdates ==
              preInjectedTransformUpdates + 1u,
          "injected failure preserves immutable atlas and commits exactly one transform refresh");

    std::cerr << "PHASE multi-entity" << std::endl;
    // Multi-entity scene rebuild: two independent LOD instances must traverse,
    // compact, cull and validate in one frame without cross-instance leakage.
    // A different Scene object must reconcile independently even when handles
    // and shared mesh ownership happen to collide.
    const auto preMultiSharedBuilds = diagnostics.blackMeshLodSharedGeometryBuilds;
    const auto preMultiSharedReuseHits = diagnostics.blackMeshLodSharedGeometryReuseHits;
    black::Scene multiScene;
    const auto multiA = multiScene.Add(black::MeshInstance{source});
    const auto multiB = multiScene.Add(black::MeshInstance{source});
    check(static_cast<bool>(multiA) && static_cast<bool>(multiB),
          "two GPU LOD source instances are accepted by Scene");
    check(multiScene.SetBlackMeshLodEnabled(multiA, true) &&
          multiScene.SetBlackMeshLodEnabled(multiB, true),
          "Black-Mesh LOD is enabled for both scene instances");
    auto secondTransform = black::math::Identity();
    secondTransform.at(3, 0) = 0.75f;
    check(multiScene.UpdateTransform(multiB, secondTransform),
          "second GPU LOD instance receives an independent transform");
    renderer.SetView(black::math::LookAtRH(
        {0.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    rendered = renderer.Render(multiScene);
    if (!rendered) std::cerr << "multi-entity atlas render error: " << renderer.LastError() << '\n';
    check(rendered, "two-entity GPU LOD scene renders");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.blackMeshLodEntities == 2,
          "diagnostics report both active GPU LOD entities");
    check(diagnostics.gpuCullingOracleValidated,
          "multi-entity GPU LOD selections pass the CPU mirror oracle");
    check(diagnostics.blackMeshLodSelectedClusters > 0 &&
          diagnostics.blackMeshLodSelectedTriangles == static_cast<std::uint64_t>(sourceTriangles) * 2u,
          "near-camera multi-entity traversal preserves both lossless source meshes");
    check(diagnostics.blackMeshLodSharedGeometryBuilds == preMultiSharedBuilds + 1u &&
          diagnostics.blackMeshLodSharedGeometryReuseHits == preMultiSharedReuseHits + 1u,
          "new Scene rebuilds one immutable payload and its second same-mesh entity reuses it");
    check(diagnostics.blackMeshLodSharedGeometryResidentBytes > 0u &&
          diagnostics.blackMeshLodSharedGeometryUploadBytesAvoided >=
              diagnostics.blackMeshLodSharedGeometryResidentBytes,
          "shared atlas diagnostics report resident bytes and avoided duplicate uploads");
    check(diagnostics.blackMeshLodSharedCpuResidentBytes > 0u &&
          diagnostics.blackMeshLodSharedCpuBytesAvoided >=
              diagnostics.blackMeshLodSharedCpuResidentBytes,
          "shared atlas diagnostics report resident CPU mirror bytes and avoided duplicate CPU copies");
    check(diagnostics.blackMeshLodMutableGpuResidentBytes > 0u &&
          diagnostics.blackMeshLodReadbackResidentBytes > 0u &&
          diagnostics.blackMeshLodMutableCpuResidentBytes > 0u,
          "per-instance atlas diagnostics report mutable GPU, readback and CPU residency");
    const auto multiMutableGpuResidentBytes =
        diagnostics.blackMeshLodMutableGpuResidentBytes;
    const auto multiReadbackResidentBytes =
        diagnostics.blackMeshLodReadbackResidentBytes;
    const auto multiMutableCpuResidentBytes =
        diagnostics.blackMeshLodMutableCpuResidentBytes;
    const auto multiSharedResidentBytes = diagnostics.blackMeshLodSharedGeometryResidentBytes;
    const auto multiSharedCpuResidentBytes = diagnostics.blackMeshLodSharedCpuResidentBytes;
    const auto multiSharedBuilds = diagnostics.blackMeshLodSharedGeometryBuilds;
    const auto multiSharedReuseHits = diagnostics.blackMeshLodSharedGeometryReuseHits;
    const auto multiSelectedClusters = diagnostics.blackMeshLodSelectedClusters;
    const auto multiAtlasBuilds = diagnostics.blackMeshLodAtlasBuilds;
    check(renderer.Render(multiScene), "repeated multi-entity frame renders");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated &&
          diagnostics.blackMeshLodEntities == 2 &&
          diagnostics.blackMeshLodSelectedClusters == multiSelectedClusters,
          "repeated multi-entity frame keeps stable per-instance traversal");
    auto movedSecondTransform = secondTransform;
    movedSecondTransform.at(3, 0) = 1.25f;
    check(multiScene.UpdateTransform(multiB, movedSecondTransform) &&
          renderer.Render(multiScene),
          "transform replacement frame renders with two live atlases");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.blackMeshLodMutableGpuResidentBytes ==
              multiMutableGpuResidentBytes &&
          diagnostics.blackMeshLodReadbackResidentBytes ==
              multiReadbackResidentBytes &&
          diagnostics.blackMeshLodMutableCpuResidentBytes ==
              multiMutableCpuResidentBytes,
          "same-size transform buffer replacement does not drift atlas residency accounting");

    // Scene rebuild + retirement: remove one active atlas, then the other,
    // then add a fresh LOD entity. This exercises renderer resource turnover
    // across live frames instead of only destroying everything at shutdown.
    check(multiScene.Remove(multiB), "second GPU LOD entity is removed from the live scene");
    check(renderer.Render(multiScene), "scene renders after retiring one GPU LOD atlas");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated &&
          diagnostics.blackMeshLodEntities == 1 &&
          diagnostics.blackMeshLodSelectedTriangles == sourceTriangles,
          "remaining GPU LOD entity survives scene rebuild without stale selection state");
    check(diagnostics.blackMeshLodAtlasBuilds == multiAtlasBuilds,
          "removing a neighbor preserves the surviving entity's existing GPU LOD atlas");
    check(diagnostics.blackMeshLodSharedGeometryResidentBytes == multiSharedResidentBytes &&
          diagnostics.blackMeshLodSharedCpuResidentBytes == multiSharedCpuResidentBytes &&
          diagnostics.blackMeshLodSharedGeometryBuilds == multiSharedBuilds &&
          diagnostics.blackMeshLodSharedGeometryReuseHits == multiSharedReuseHits,
          "shared immutable GPU/CPU atlas payload stays resident while one user survives");
    check(diagnostics.blackMeshLodMutableGpuResidentBytes * 2u ==
              multiMutableGpuResidentBytes &&
          diagnostics.blackMeshLodReadbackResidentBytes * 2u ==
              multiReadbackResidentBytes &&
          diagnostics.blackMeshLodMutableCpuResidentBytes * 2u ==
              multiMutableCpuResidentBytes,
          "retiring one same-mesh entity releases exactly one instance's mutable residency");

    check(multiScene.Remove(multiA), "last GPU LOD entity is removed from the live scene");
    check(renderer.Render(multiScene), "scene renders after retiring all GPU LOD atlases");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.blackMeshLodEntities == 0 &&
          diagnostics.blackMeshLodAtlasClusters == 0 &&
          diagnostics.blackMeshLodSelectedClusters == 0 &&
          diagnostics.blackMeshLodSelectedTriangles == 0,
          "retiring all atlases clears GPU LOD diagnostics and stale workload state");
    check(diagnostics.blackMeshLodAtlasBuilds == multiAtlasBuilds,
          "retiring all entities does not manufacture replacement atlases");
    check(diagnostics.blackMeshLodSharedGeometryResidentBytes == 0u &&
          diagnostics.blackMeshLodSharedCpuResidentBytes == 0u,
          "last atlas retirement releases shared immutable GPU and CPU residency");
    check(diagnostics.blackMeshLodMutableGpuResidentBytes == 0u &&
          diagnostics.blackMeshLodReadbackResidentBytes == 0u &&
          diagnostics.blackMeshLodMutableCpuResidentBytes == 0u,
          "last atlas retirement releases all per-instance mutable/readback residency");

    const auto multiC = multiScene.Add(black::MeshInstance{source});
    check(static_cast<bool>(multiC) && multiScene.SetBlackMeshLodEnabled(multiC, true),
          "fresh GPU LOD entity can be added after complete atlas retirement");
    check(renderer.Render(multiScene), "scene renders after rebuilding a fresh GPU LOD atlas");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated &&
          diagnostics.blackMeshLodEntities == 1 &&
          diagnostics.blackMeshLodSelectedTriangles == sourceTriangles,
          "fresh post-retirement atlas validates with no stale-resource leakage");
    check(diagnostics.blackMeshLodAtlasBuilds == multiAtlasBuilds + 1u,
          "only the genuinely new post-retirement entity builds a replacement atlas");
    check(diagnostics.blackMeshLodSharedGeometryBuilds == multiSharedBuilds + 1u &&
          diagnostics.blackMeshLodSharedGeometryResidentBytes == multiSharedResidentBytes &&
          diagnostics.blackMeshLodSharedCpuResidentBytes == multiSharedCpuResidentBytes,
          "fresh post-retirement entity recreates exactly one shared immutable GPU/CPU payload");
    check(diagnostics.blackMeshLodMutableGpuResidentBytes * 2u ==
              multiMutableGpuResidentBytes &&
          diagnostics.blackMeshLodReadbackResidentBytes * 2u ==
              multiReadbackResidentBytes &&
          diagnostics.blackMeshLodMutableCpuResidentBytes * 2u ==
              multiMutableCpuResidentBytes,
          "fresh post-retirement entity recreates exactly one instance's mutable residency");

    std::cerr << "PHASE capacity-stress" << std::endl;
    // Larger-capacity selected-cluster stress. The near-camera all-fine
    // traversal intentionally fills the selected-cluster payload to the exact
    // base-cluster capacity on a substantially larger source mesh. The
    // renderer's exact-set CPU mirror catches any duplicate or omitted cluster.
    auto stressSource = MakeGridMesh(32, 16);
    const std::uint32_t stressTriangles =
        static_cast<std::uint32_t>(stressSource->indices.size() / 3);
    black::mesh::BlackMeshLodRuntime stressReferenceRuntime;
    const auto stressReferenceInit = stressReferenceRuntime.Initialize(stressSource);
    if (!stressReferenceInit) {
        std::cerr << "stress hierarchy error: runtime="
                  << static_cast<int>(stressReferenceInit.error)
                  << " hierarchy=" << static_cast<int>(stressReferenceInit.hierarchyError)
                  << " spatial=" << static_cast<int>(stressReferenceInit.spatialError)
                  << " parent=" << static_cast<int>(stressReferenceInit.parentError)
                  << " simplification=" << static_cast<int>(stressReferenceInit.simplificationError)
                  << " level=" << stressReferenceInit.offendingLevel
                  << " groupSource=" << stressReferenceInit.failedGroupSourceTriangles
                  << " groupParent=" << stressReferenceInit.failedGroupParentTriangles
                  << '\n';
        if (stressReferenceInit.error ==
            black::mesh::BlackMeshLodRuntimeError::groupLinkBuildFailed) {
            black::mesh::RecursiveSpatialLodHierarchy rawStressHierarchy;
            black::mesh::BlackMeshLodRuntimeOptions rawStressOptions;
            const auto rawStressBuild = black::mesh::BuildRecursiveSpatialLodHierarchy(
                *stressSource, rawStressHierarchy, rawStressOptions.hierarchy);
            if (rawStressBuild) {
                std::vector<black::mesh::RecursiveSpatialLodGroupLink> rawStressLinks;
                const auto rawStressLinkResult =
                    black::mesh::BuildRecursiveSpatialLodGroupLinks(
                        rawStressHierarchy, rawStressLinks);
                std::cerr << "stress group-link detail: error="
                          << black::mesh::RecursiveSpatialLodGroupLinkErrorMessage(
                                 rawStressLinkResult.error)
                          << " level=" << rawStressLinkResult.offendingLevel
                          << " group=" << rawStressLinkResult.offendingGroup
                          << " levels=" << rawStressHierarchy.levels.size()
                          << '\n';
            }
        }
    }
    check(static_cast<bool>(stressReferenceInit),
          "larger-capacity stress hierarchy builds");
    black::mesh::GpuLodHierarchy stressGpuReference;
    bool stressGpuReferenceReady = false;
    if (stressReferenceInit) {
        const auto stressGpuBuild = black::mesh::BuildGpuLodHierarchy(
            stressReferenceRuntime.Hierarchy(), stressReferenceRuntime.Links(),
            stressGpuReference);
        stressGpuReferenceReady = static_cast<bool>(stressGpuBuild);
        check(stressGpuReferenceReady,
              "larger-capacity stress hierarchy converts to GPU atlas contract");
    }

    black::math::Vec3 stressCamera{0.0f, 0.0f, 12.0f};
    MirrorSelectionSummary stressNearReference{};
    bool foundStressAllFine = false;
    if (stressGpuReferenceReady) {
        const std::array<float, 6> stressCandidateZ{12.0f, 10.0f, 8.0f, 6.0f, 4.0f, 3.0f};
        for (const float z : stressCandidateZ) {
            const black::math::Vec3 candidate{0.0f, 0.0f, z};
            const auto summary = MirrorSelection(
                stressGpuReference, candidate, projectionScale, 0.1f, 2.0f);
            if (summary.triangles == stressTriangles &&
                summary.clusterCount == stressGpuReference.baseClusterCount) {
                stressCamera = candidate;
                stressNearReference = summary;
                foundStressAllFine = true;
                break;
            }
        }
    }
    check(foundStressAllFine,
          "larger-capacity stress fixture finds an all-fine exact-capacity camera");
    if (foundStressAllFine) {
        check(stressNearReference.clusterCount > nearClusters,
              "stress fixture selects more clusters than the baseline fixture");
        check(stressNearReference.clusterCount == stressGpuReference.baseClusterCount,
              "stress all-fine reference exactly fills base-cluster capacity");
    }

    const auto stressPreSharedBuilds = diagnostics.blackMeshLodSharedGeometryBuilds;
    const auto stressPreReuseHits = diagnostics.blackMeshLodSharedGeometryReuseHits;
    const auto stressPreAvoidedUploadBytes =
        diagnostics.blackMeshLodSharedGeometryUploadBytesAvoided;
    const auto stressPreAvoidedCpuBytes = diagnostics.blackMeshLodSharedCpuBytesAvoided;

    black::Scene stressScene;
    const auto stressEntityA = stressScene.Add(black::MeshInstance{stressSource});
    const auto stressEntityB = stressScene.Add(black::MeshInstance{stressSource});
    check(static_cast<bool>(stressEntityA) && static_cast<bool>(stressEntityB) &&
          stressScene.SetBlackMeshLodEnabled(stressEntityA, true) &&
          stressScene.SetBlackMeshLodEnabled(stressEntityB, true),
          "two larger-capacity stress entities enable Black-Mesh LOD");
    if (foundStressAllFine) {
        renderer.SetView(black::math::LookAtRH(
            stressCamera, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
        rendered = renderer.Render(stressScene);
        if (!rendered)
            std::cerr << "larger-capacity stress render error: "
                      << renderer.LastError() << '\n';
        check(rendered, "larger-capacity stress frame renders");
        diagnostics = renderer.Diagnostics();
        check(diagnostics.gpuCullingOracleValidated,
              "larger-capacity selections pass the exact-set CPU mirror oracle");
        const std::uint64_t expectedStressTriangles =
            static_cast<std::uint64_t>(stressTriangles) * 2u;
        const std::uint32_t expectedStressClusters =
            stressGpuReference.baseClusterCount * 2u;
        check(diagnostics.blackMeshLodEntities == 2 &&
              diagnostics.blackMeshLodSelectedTriangles == expectedStressTriangles &&
              diagnostics.blackMeshLodSelectedClusters == expectedStressClusters,
              "two larger-capacity all-fine GPU selections have no duplicate or omitted clusters");
        check(diagnostics.blackMeshLodSharedGeometryBuilds ==
                  stressPreSharedBuilds + 1u &&
              diagnostics.blackMeshLodSharedGeometryReuseHits ==
                  stressPreReuseHits + 1u,
              "larger shared payload builds once and is reused by the second stress entity");
        check(diagnostics.blackMeshLodSharedGeometryResidentBytes > 0u &&
              diagnostics.blackMeshLodSharedGeometryUploadBytesAvoided -
                      stressPreAvoidedUploadBytes >=
                  diagnostics.blackMeshLodSharedGeometryResidentBytes,
              "larger same-mesh stress avoids one duplicate immutable GPU payload");
        check(diagnostics.blackMeshLodSharedCpuResidentBytes > 0u &&
              diagnostics.blackMeshLodSharedCpuBytesAvoided -
                      stressPreAvoidedCpuBytes >=
                  diagnostics.blackMeshLodSharedCpuResidentBytes,
              "larger same-mesh stress avoids one duplicate immutable CPU mirror payload");
        const auto stressSelectedClusters = diagnostics.blackMeshLodSelectedClusters;
        const auto stressSelectedTriangles = diagnostics.blackMeshLodSelectedTriangles;
        const auto stressSharedGpuBytes =
            diagnostics.blackMeshLodSharedGeometryResidentBytes;
        const auto stressSharedCpuBytes =
            diagnostics.blackMeshLodSharedCpuResidentBytes;
        for (int repeat = 0; repeat < 4; ++repeat) {
            check(renderer.Render(stressScene),
                  "repeated larger-capacity stress frame renders");
            diagnostics = renderer.Diagnostics();
            check(diagnostics.gpuCullingOracleValidated &&
                  diagnostics.blackMeshLodSelectedClusters == stressSelectedClusters &&
                  diagnostics.blackMeshLodSelectedTriangles == stressSelectedTriangles &&
                  diagnostics.blackMeshLodSharedGeometryResidentBytes == stressSharedGpuBytes &&
                  diagnostics.blackMeshLodSharedCpuResidentBytes == stressSharedCpuBytes,
                  "repeated larger-capacity selection and shared residency remain exact");
        }
        std::cout << "Atlas capacity/share stress: sourceTrianglesPerEntity="
                  << stressTriangles
                  << " selectedClustersPerEntity=" << stressGpuReference.baseClusterCount
                  << " totalSelectedClusters=" << stressSelectedClusters
                  << " sharedGpuBytes=" << stressSharedGpuBytes
                  << " sharedCpuBytes=" << stressSharedCpuBytes
                  << " baselineClusters=" << nearClusters
                  << " exactCapacity=PASS repeatedExactSet=PASS sharedReuse=PASS"
                  << std::endl;
    }

    if (!streamingAssetPath.empty()) {
        renderer.ClearBlackMeshStreamingSource(runtimeSource);
        DeleteFileW(streamingAssetPath.c_str());
    }

    _putenv_s("BLACK_ENGINE_GPU_CULLING", originalGpuOverride.c_str());
    _putenv_s("BLACK_ENGINE_VALIDATE_GPU_LOD", originalLodValidation.c_str());
    _putenv_s("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS", originalErrorDialogs.c_str());
    _putenv_s("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE",
              originalInjectedDeviceLoss.c_str());
    if (failures == 0) {
        std::cout << "GPU LOD atlas verified: near=" << nearTriangles << " far=" << farTriangles
                  << " triangles; atlasClusters=" << diagnostics.blackMeshLodAtlasClusters
                  << "; sharedResidentBytes=" << diagnostics.blackMeshLodSharedGeometryResidentBytes
                  << "; avoidedUploadBytes=" << diagnostics.blackMeshLodSharedGeometryUploadBytesAvoided
                  << "; sharedCpuBytes=" << diagnostics.blackMeshLodSharedCpuResidentBytes
                  << "; avoidedCpuBytes=" << diagnostics.blackMeshLodSharedCpuBytesAvoided
                  << "; mutableGpuBytes=" << diagnostics.blackMeshLodMutableGpuResidentBytes
                  << "; readbackBytes=" << diagnostics.blackMeshLodReadbackResidentBytes
                  << "; mutableCpuBytes=" << diagnostics.blackMeshLodMutableCpuResidentBytes
                  << "; sharedBuilds=" << diagnostics.blackMeshLodSharedGeometryBuilds
                  << "; reuseHits=" << diagnostics.blackMeshLodSharedGeometryReuseHits
                  << "; mirror oracle=PASS; round-trip=PASS; local-transform-update=PASS\n";
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
