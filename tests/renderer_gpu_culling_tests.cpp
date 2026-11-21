#include "renderer.h"
#include "black_mesh_recursive_spatial_lod.h"
#include "scene.h"
#include "rhi_test_common.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace {
bool CaptureClientPixels(HWND hwnd, std::uint32_t width, std::uint32_t height,
                         std::size_t& uniqueColors, std::size_t& changedPixels,
                         std::vector<std::uint32_t>& capturedPixels) {
    POINT origin{0, 0};
    if (!ClientToScreen(hwnd, &origin)) return false;
    HDC screen = GetDC(nullptr);
    if (!screen) return false;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = static_cast<LONG>(width);
    info.bmiHeader.biHeight = -static_cast<LONG>(height);
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC memory = CreateCompatibleDC(screen);
    if (!bitmap || !memory || !bits) {
        if (bitmap) DeleteObject(bitmap);
        if (memory) DeleteDC(memory);
        ReleaseDC(nullptr, screen);
        return false;
    }
    HGDIOBJ previous = SelectObject(memory, bitmap);
    const BOOL copied = BitBlt(memory, 0, 0, static_cast<int>(width), static_cast<int>(height),
                               screen, origin.x, origin.y, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    if (previous) SelectObject(memory, previous);
    if (copied) {
        const auto* pixels = static_cast<const std::uint8_t*>(bits);
        const std::size_t count = static_cast<std::size_t>(width) * height;
        const std::uint32_t background = static_cast<std::uint32_t>(pixels[0]) |
            (static_cast<std::uint32_t>(pixels[1]) << 8) |
            (static_cast<std::uint32_t>(pixels[2]) << 16);
        std::unordered_set<std::uint32_t> colors;
        colors.reserve(256);
        uniqueColors = 0;
        changedPixels = 0;
        capturedPixels.resize(count);
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint8_t* p = pixels + i * 4;
            const std::uint32_t color = static_cast<std::uint32_t>(p[0]) |
                (static_cast<std::uint32_t>(p[1]) << 8) |
                (static_cast<std::uint32_t>(p[2]) << 16);
            colors.insert(color);
            capturedPixels[i] = color;
            if (color != background) ++changedPixels;
        }
        uniqueColors = colors.size();
    }
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return copied == TRUE;
}

std::string EnvironmentVariable(const char* name) {
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || !value) return {};
    std::string result(value);
    std::free(value);
    return result;
}
}

int main() {
    int failures = 0;
    auto check = [&](bool value, const char* message) {
        if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
    };

    HWND hwnd = rhi_test::CreateHiddenWindow(L"BlackEngineGpuCullingTest");
    check(hwnd != nullptr, "hidden GPU-culling test window created");
    if (!hwnd) return EXIT_FAILURE;
    SetWindowPos(hwnd, HWND_TOPMOST, 40, 40, 900, 700, SWP_SHOWWINDOW);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);
    RECT client{};
    GetClientRect(hwnd, &client);
    const std::uint32_t width = static_cast<std::uint32_t>((std::max)(client.right, 640L));
    const std::uint32_t height = static_cast<std::uint32_t>((std::max)(client.bottom, 480L));

    auto mesh = std::make_shared<black::MeshData>();
    constexpr std::array<std::array<float, 3>, 8> cube{{
        {{-0.5f,-0.5f,-0.5f}}, {{0.5f,-0.5f,-0.5f}},
        {{0.5f,0.5f,-0.5f}}, {{-0.5f,0.5f,-0.5f}},
        {{-0.5f,-0.5f,0.5f}}, {{0.5f,-0.5f,0.5f}},
        {{0.5f,0.5f,0.5f}}, {{-0.5f,0.5f,0.5f}},
    }};
    constexpr std::uint32_t indices[] = {
        0,1,2,0,2,3, 4,6,5,4,7,6, 0,4,5,0,5,1,
        3,2,6,3,6,7, 1,5,6,1,6,2, 0,3,7,0,7,4
    };
    constexpr int columns = 45;
    constexpr int rows = 35;
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const std::uint32_t base = static_cast<std::uint32_t>(mesh->vertices.size());
            const float cx = (static_cast<float>(column) - static_cast<float>(columns - 1) * 0.5f) * 1.8f;
            const float cy = (static_cast<float>(row) - static_cast<float>(rows - 1) * 0.5f) * 1.7f;
            const float cz = -static_cast<float>((column * 3 + row * 5) % 5) * 0.55f;
            const float red = 0.25f + 0.12f * static_cast<float>((column + row) % 4);
            const float green = 0.30f + 0.10f * static_cast<float>((column * 3 + row) % 5);
            const float blue = 0.45f + 0.10f * static_cast<float>((column + row * 2) % 5);
            for (const auto& p : cube) {
                black::MeshVertex v{};
                v.position[0] = cx + p[0] * 0.58f;
                v.position[1] = cy + p[1] * 0.58f;
                v.position[2] = cz + p[2] * 0.58f;
                v.color[0] = red; v.color[1] = green; v.color[2] = blue;
                mesh->vertices.push_back(v);
            }
            for (std::uint32_t index : indices) mesh->indices.push_back(base + index);
        }
    }
    black::Scene scene;
    const black::EntityHandle sceneEntity = scene.Add(black::MeshInstance{mesh});
    check(static_cast<bool>(sceneEntity), "clustered stress scene added");

    const std::string originalGpuOverride = EnvironmentVariable("BLACK_ENGINE_GPU_CULLING");
    const std::string originalLodValidation = EnvironmentVariable("BLACK_ENGINE_VALIDATE_GPU_LOD");
    const std::string originalFrameGraph = EnvironmentVariable("BLACK_ENGINE_FRAME_GRAPH");
    _putenv_s("BLACK_ENGINE_GPU_CULLING", "");
    // This suite verifies culling/indirect rendering. Frame-graph composition
    // has its own coverage; direct swapchain rendering gives deterministic RHI
    // pixel readback before Present without involving desktop composition.
    _putenv_s("BLACK_ENGINE_FRAME_GRAPH", "0");
    // The runtime-LOD section checks near/far/round-trip selection counts.
    // Enable the CPU oracle for each camera change in this test only.
    _putenv_s("BLACK_ENGINE_VALIDATE_GPU_LOD", "1");
    black::Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    const std::string backend = EnvironmentVariable("BLACK_ENGINE_BACKEND");
    const black::rhi::Api api = backend == "vulkan" ? black::rhi::Api::Vulkan
                                                     : black::rhi::Api::Direct3D;
    const bool initialized = renderer.Initialize(hwnd, width, height, api);
    check(initialized, "renderer initializes with GPU compute and indirect support");
    if (!initialized) {
        std::cerr << "renderer init error: " << renderer.LastError() << '\n';
        return EXIT_FAILURE;
    }
    renderer.SetView(black::math::LookAtRH({0.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f},
                                           {0.0f, 1.0f, 0.0f}));
    renderer.SetProjection(black::math::PerspectiveFovRH(0.20f,
        static_cast<float>(width) / static_cast<float>(height), 0.1f, 100.0f));

    const bool firstFrameRendered = renderer.Render(scene);
    if (!firstFrameRendered)
        std::cerr << "first GPU frame error: " << renderer.LastError() << '\n';
    check(firstFrameRendered, "first GPU-driven stress frame renders");
    black::RendererDiagnostics diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingEnabled, "GPU cluster culling is active");
    check(diagnostics.gpuCullingOracleValidated, "GPU indirect commands pass the CPU oracle");
    check(diagnostics.gpuIndirectDrawCalls == 1, "scene is submitted through one indirect draw");
    check(diagnostics.gpuTimingAvailable, "backend exposes native GPU timestamp queries");
    check(diagnostics.gpuCullingFanout == 4, "default hierarchy fanout is four");
    check(diagnostics.gpuCullingClusterCount >= 10, "stress scene produces many independent clusters");
    check(diagnostics.gpuCullingNodeCount > 0 && diagnostics.gpuCullingLevelDispatches > 0,
          "GPU hierarchy has nodes and depth-wise compacted-frontier dispatches");
    check(diagnostics.gpuCullingVisibleNodes > 0 &&
          diagnostics.gpuCullingVisibleNodes + diagnostics.gpuCullingRejectedNodes ==
              diagnostics.gpuCullingNodeCount,
          "GPU node-visibility readback accounts for every hierarchy node");
    std::cout << "Frontier traversal: visited " << diagnostics.gpuCullingVisitedNodes
              << "/" << diagnostics.gpuCullingNodeCount << " hierarchy nodes; visible nodes="
              << diagnostics.gpuCullingVisibleNodes << "; levels=" << diagnostics.gpuCullingLevelDispatches
              << std::endl;
    check(diagnostics.gpuCullingVisitedNodes >= diagnostics.gpuCullingVisibleNodes &&
          diagnostics.gpuCullingVisitedNodes < diagnostics.gpuCullingNodeCount,
          "GPU compacted frontier skips descendants of rejected hierarchy nodes");
    check(diagnostics.gpuCullingVisibleClusters > 0 &&
          diagnostics.gpuCullingVisibleClusters < diagnostics.gpuCullingClusterCount,
          "frustum culling rejects off-screen clusters while retaining visible clusters");
    check(diagnostics.gpuIndirectRecordCpuNanoseconds > 0,
          "CPU indirect-command recording cost is measured");
    bool frameTimestamp = false, computeTimestamp = false, indirectTimestamp = false;
    for (std::uint32_t i = 0; i < diagnostics.gpuTimestampCount; ++i) {
        const auto& result = diagnostics.gpuTimestampResults[i];
        if (result.submissionSerial != diagnostics.lastSubmittedSerial ||
            result.durationNanoseconds == 0) continue;
        frameTimestamp |= result.scope == black::rhi::GpuTimestampScope::Frame;
        computeTimestamp |= result.scope == black::rhi::GpuTimestampScope::Compute;
        indirectTimestamp |= result.scope == black::rhi::GpuTimestampScope::IndirectDraw;
    }
    check(frameTimestamp && computeTimestamp && indirectTimestamp,
          "frame, hierarchy/leaf compute, and indirect-draw GPU scopes are harvested separately");
    const std::uint32_t firstVisible = diagnostics.gpuCullingVisibleClusters;
    const std::uint32_t clusterCount = diagnostics.gpuCullingClusterCount;

    std::size_t uniqueColors = 0, changedPixels = 0;
    std::vector<std::uint8_t> rgbaPixels;
    const bool pixelsCaptured =
        renderer.LastVerificationFramePixels(rgbaPixels);
    check(pixelsCaptured &&
          rgbaPixels.size() ==
              static_cast<std::size_t>(width) * height * 4u,
          "renderer captures exact pre-Present swapchain pixels through the RHI");
    if (pixelsCaptured && rgbaPixels.size() >= 4u) {
        const auto packColor = [](const std::uint8_t* p) {
            return static_cast<std::uint32_t>(p[0]) |
                   (static_cast<std::uint32_t>(p[1]) << 8) |
                   (static_cast<std::uint32_t>(p[2]) << 16);
        };
        const auto background = packColor(rgbaPixels.data());
        std::unordered_set<std::uint32_t> colors;
        colors.reserve(256u);
        const auto pixelCount = rgbaPixels.size() / 4u;
        for (std::size_t i = 0; i < pixelCount; ++i) {
            const auto color = packColor(rgbaPixels.data() + i * 4u);
            colors.insert(color);
            if (color != background) ++changedPixels;
        }
        uniqueColors = colors.size();
    }
    std::cout << "Direct RHI pixels: " << uniqueColors
              << " unique colors / " << changedPixels
              << " changed pixels" << std::endl;
    check(uniqueColors >= 2 && changedPixels > 1000,
          "RHI swapchain image contains substantial rendered geometry distinct from the clear color");

    // Pixel-content checks above now validate the actual swapchain image before
    // Present, independent of desktop composition. Exact per-cluster GPU
    // command/readback equality against both CPU culling oracles is checked by
    // Renderer before this first frame returns.

    check(renderer.Render(scene), "second frame reuses GPU buffers and transitions safely");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingEnabled && diagnostics.gpuCullingOracleValidated,
          "GPU culling remains active on a reused frame");

    black::math::Mat4 moved{};
    check(scene.GetTransform(sceneEntity, moved), "stress scene transform retrieved");
    moved.at(3, 0) = 0.35f;
    check(scene.UpdateTransform(sceneEntity, moved), "stress scene transform changed");
    check(renderer.Render(scene), "scene rebuild after transform change renders");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingEnabled && diagnostics.gpuCullingOracleValidated,
          "rebuilt scene passes the GPU/CPU oracle again");
    check(diagnostics.gpuCullingClusterCount == clusterCount,
          "transform-only rebuild preserves the cluster count");

    renderer.SetView(black::math::LookAtRH({8.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f},
                                           {0.0f, 1.0f, 0.0f}));
    moved.at(3, 0) = 0.70f;
    check(scene.UpdateTransform(sceneEntity, moved), "frustum-edge fixture transform changed");
    check(renderer.Render(scene), "frustum-edge camera rebuild renders without false-negative culling");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated,
          "frustum-edge visibility is checked against the CPU oracle");

    renderer.SetView(black::math::LookAtRH({0.0f, 0.0f, 0.35f}, {0.0f, 0.0f, -1.0f},
                                           {0.0f, 1.0f, 0.0f}));
    renderer.SetProjection(black::math::PerspectiveFovRH(0.7853981634f,
        static_cast<float>(width) / static_cast<float>(height), 0.1f, 100.0f));
    moved.at(3, 0) = 0.71f;
    check(scene.UpdateTransform(sceneEntity, moved), "near-plane fixture transform changed");
    check(renderer.Render(scene), "near-plane-intersection camera rebuild renders conservatively");
    diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingOracleValidated,
          "near-plane-intersection visibility is checked against the CPU oracle");


    // End-to-end CPU-selected LOD frontier -> stitched/merged Scene mesh ->
    // existing GPU cluster culling and indirect draw path.
    auto lodSource = std::make_shared<black::MeshData>();
    constexpr std::uint32_t lodColumns = 16;
    constexpr std::uint32_t lodRows = 8;
    for (std::uint32_t y = 0; y <= lodRows; ++y) {
        for (std::uint32_t x = 0; x <= lodColumns; ++x) {
            black::MeshVertex vertex{};
            vertex.position[0] = (static_cast<float>(x) - 8.0f) * 0.25f;
            vertex.position[1] = (static_cast<float>(y) - 4.0f) * 0.25f;
            vertex.position[2] = 0.0f;
            vertex.color[0] = 0.25f + 0.7f * static_cast<float>(x) / lodColumns;
            vertex.color[1] = 0.3f + 0.6f * static_cast<float>(y) / lodRows;
            vertex.color[2] = 0.8f;
            lodSource->vertices.push_back(vertex);
        }
    }
    for (std::uint32_t y = 0; y < lodRows; ++y) {
        for (std::uint32_t x = 0; x < lodColumns; ++x) {
            const std::uint32_t a = y * (lodColumns + 1) + x;
            const std::uint32_t b = a + 1;
            const std::uint32_t c = a + lodColumns + 1;
            const std::uint32_t d = c + 1;
            lodSource->indices.insert(lodSource->indices.end(), {a,b,d, a,d,c});
        }
    }

    black::mesh::RecursiveSpatialLodOptions lodOptions;
    lodOptions.maximumLevels = 2;
    lodOptions.minimumTriangles = 8;
    lodOptions.mergedClustering.maxTrianglesPerCluster = 16;
    lodOptions.spatial.maximumTrianglesPerGroup = 32;
    lodOptions.spatial.targetTriangleRatio = 0.6;
    lodOptions.spatial.parent.parentClustering.maxTrianglesPerCluster = 16;
    lodOptions.spatial.parent.geometricError.subdivisionDepth = 2;
    black::mesh::RecursiveSpatialLodHierarchy lodHierarchy;
    const auto lodBuilt = black::mesh::BuildRecursiveSpatialLodHierarchy(
        *lodSource, lodHierarchy, lodOptions);
    check(static_cast<bool>(lodBuilt), "CPU recursive spatial LOD hierarchy builds for GPU integration");
    if (lodBuilt) {
        std::vector<black::mesh::RecursiveSpatialLodGroupLink> lodLinks;
        const auto lodLinked = black::mesh::BuildRecursiveSpatialLodGroupLinks(lodHierarchy, lodLinks);
        check(static_cast<bool>(lodLinked), "CPU LOD group links build for GPU integration");
        if (lodLinked) {
            std::vector<std::vector<black::mesh::RecursiveSpatialLodGroupView>> lodViews(lodHierarchy.levels.size());
            std::vector<std::vector<black::mesh::RepresentationState>> lodStates(lodHierarchy.levels.size());
            for (std::size_t level = 0; level < lodHierarchy.levels.size(); ++level) {
                lodViews[level].resize(lodHierarchy.levels[level].groups.size());
                lodStates[level].assign(lodHierarchy.levels[level].groups.size(),
                                        black::mesh::RepresentationState::parent);
                for (auto& view : lodViews[level]) {
                    view.worldSpaceErrorScale = 1.0;
                    view.cameraDistanceToBoundsCenter = 6.0;
                    view.boundsRadius = 0.25;
                    view.verticalFovRadians = 0.7853981633974483;
                    view.viewportHeightPixels = height;
                    view.nearPlane = 0.1;
                }
            }
            std::vector<black::mesh::RecursiveSpatialLodFrontierGroup> lodFrontier;
            const auto lodSelection = black::mesh::SelectRecursiveSpatialLodFrontier(
                lodHierarchy, lodLinks, lodViews, lodStates, {}, lodFrontier);
            check(static_cast<bool>(lodSelection), "camera-driven CPU LOD frontier selects a visible detail level");
            if (lodSelection) {
                std::vector<black::MeshData> stitchedLodMeshes;
                const auto lodStitch = black::mesh::StitchRecursiveSpatialLodFrontier(
                    lodHierarchy, lodFrontier, lodSelection, stitchedLodMeshes);
                check(static_cast<bool>(lodStitch), "selected CPU LOD frontier seam stage succeeds");
                if (lodStitch) {
                    black::MeshData mergedLodMesh;
                    const auto lodMerged = black::mesh::MergeRecursiveSpatialLodFrontierMeshes(
                        lodFrontier, stitchedLodMeshes, mergedLodMesh);
                    check(static_cast<bool>(lodMerged), "selected LOD frontier becomes one indexed Scene mesh");
                    if (lodMerged) {
                        auto gpuLodMesh = std::make_shared<black::MeshData>(std::move(mergedLodMesh));
                        black::Scene lodScene;
                        const auto lodEntity = lodScene.Add(black::MeshInstance{gpuLodMesh});
                        check(static_cast<bool>(lodEntity), "selected LOD frontier mesh is accepted by Scene");
                        if (lodEntity) {
                            renderer.SetView(black::math::LookAtRH(
                                {0.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
                            renderer.SetProjection(black::math::PerspectiveFovRH(
                                0.7853981634f, static_cast<float>(width) / static_cast<float>(height),
                                0.1f, 100.0f));
                            check(renderer.Render(lodScene),
                                  "CPU-selected LOD frontier renders through existing GPU culling");
                            diagnostics = renderer.Diagnostics();
                            check(diagnostics.gpuCullingEnabled && diagnostics.gpuCullingOracleValidated,
                                  "selected LOD frontier GPU indirect commands pass the CPU oracle");
                            check(diagnostics.gpuCullingClusterCount > 0 &&
                                  diagnostics.gpuCullingVisibleClusters > 0 &&
                                  diagnostics.gpuIndirectDrawCalls == 1,
                                  "selected LOD frontier reaches the GPU indirect draw path");
                        }
                    }
                }
            }
        }
    }

    // Renderer-owned per-entity continuous LOD: the renderer builds and
    // retains the hierarchy, selects from its actual camera matrices, and
    // feeds the selected mesh into the same GPU culling/indirect draw path.
    black::Scene runtimeLodScene;
    const auto runtimeLodEntity = runtimeLodScene.Add(black::MeshInstance{lodSource});
    check(static_cast<bool>(runtimeLodEntity), "runtime LOD source mesh is accepted by Scene");
    check(runtimeLodScene.SetBlackMeshLodEnabled(runtimeLodEntity, true),
          "Scene enables renderer-owned Black-Mesh LOD for the entity");
    const auto runtimeProjection = black::math::PerspectiveFovRH(
        0.7853981634f, static_cast<float>(width) / static_cast<float>(height), 0.1f, 5000.0f);
    renderer.SetProjection(runtimeProjection);
    renderer.SetView(black::math::LookAtRH(
        {0.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    const bool runtimeNearRendered = renderer.Render(runtimeLodScene);
    if (!runtimeNearRendered) std::cerr << "RUNTIME LOD RENDER ERROR: " << renderer.LastError() << std::endl;
    check(runtimeNearRendered, "renderer-owned LOD near-camera frontier reaches the GPU");
    auto runtimeLodDiagnostics = renderer.Diagnostics();
    check(runtimeLodDiagnostics.blackMeshLodEntities == 1 &&
          runtimeLodDiagnostics.blackMeshLodSourceLeaves > 0,
          "renderer reports active source-resolution Black-Mesh leaves");
    check(runtimeLodDiagnostics.blackMeshLodSelectedTriangles == lodSource->indices.size() / 3,
          "near-camera renderer LOD selects lossless source triangle count");
    check(runtimeLodDiagnostics.gpuIndirectCountDraw,
          "Black-Mesh renderer submits a GPU count-buffer indirect draw");
    check(runtimeLodDiagnostics.gpuCullingEnabled &&
          runtimeLodDiagnostics.gpuCullingOracleValidated,
          "renderer-owned LOD geometry passes GPU culling and CPU oracle");
    const auto nearLodTriangles = runtimeLodDiagnostics.blackMeshLodSelectedTriangles;

    renderer.SetView(black::math::LookAtRH(
        {0.0f, 0.0f, 1000.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    check(renderer.Render(runtimeLodScene),
          "renderer-owned LOD coarsens after camera moves away");
    runtimeLodDiagnostics = renderer.Diagnostics();
    check(runtimeLodDiagnostics.blackMeshLodSelectedTriangles < nearLodTriangles,
          "far camera selects fewer triangles than source-resolution frontier");
    check(runtimeLodDiagnostics.gpuCullingOracleValidated,
          "coarse renderer-owned LOD still passes GPU/CPU culling oracle");
    const auto farLodTriangles = runtimeLodDiagnostics.blackMeshLodSelectedTriangles;

    renderer.SetView(black::math::LookAtRH(
        {0.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    check(renderer.Render(runtimeLodScene),
          "renderer-owned LOD refines again when camera returns");
    runtimeLodDiagnostics = renderer.Diagnostics();
    check(runtimeLodDiagnostics.blackMeshLodSelectedTriangles == nearLodTriangles &&
          runtimeLodDiagnostics.blackMeshLodSelectedTriangles > farLodTriangles,
          "camera round-trip restores the lossless frontier");

    auto enlargedWorld = black::math::Identity();
    enlargedWorld.at(0,0) = 4.0f;
    enlargedWorld.at(1,1) = 4.0f;
    enlargedWorld.at(2,2) = 4.0f;
    check(runtimeLodScene.UpdateTransform(runtimeLodEntity, enlargedWorld),
          "runtime LOD object transform scale changes");
    renderer.SetView(black::math::LookAtRH(
        {0.0f, 0.0f, 1000.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    check(renderer.Render(runtimeLodScene),
          "renderer-owned LOD reevaluates projected error after object scale changes");
    runtimeLodDiagnostics = renderer.Diagnostics();
    check(runtimeLodDiagnostics.blackMeshLodSelectedTriangles >= farLodTriangles,
          "larger object scale does not reduce selected geometric detail");
    check(runtimeLodDiagnostics.gpuCullingOracleValidated,
          "scaled renderer-owned LOD continues to pass GPU/CPU culling oracle");
    _putenv_s("BLACK_ENGINE_GPU_CULLING", originalGpuOverride.c_str());
    _putenv_s("BLACK_ENGINE_VALIDATE_GPU_LOD", originalLodValidation.c_str());
    _putenv_s("BLACK_ENGINE_FRAME_GRAPH", originalFrameGraph.c_str());
    if (failures == 0) {
        std::cout << "GPU culling verified: " << firstVisible << "/" << clusterCount
                  << " clusters visible; indirect draw count=" << diagnostics.gpuIndirectDrawCalls
                  << "; CPU oracle=PASS; repeated frames=PASS; scene rebuild=PASS"
                  << "; pixels=" << uniqueColors << " unique colors / " << changedPixels
                  << " changed pixels\n";
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
