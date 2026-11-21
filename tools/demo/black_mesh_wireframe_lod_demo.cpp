// Interactive Black-Mesh wireframe LOD viewer.
// W/S: move toward/away, A/D: orbit, Q/E: change elevation,
// Shift: faster, Home: reset camera, Esc: quit.
//
// The demo intentionally enables exact GPU-LOD validation so the displayed
// selected-triangle count is authoritative rather than estimated.

#include "black_mesh_asset.h"
#include "black_mesh_gpu_lod.h"
#include "black_mesh_lod_runtime.h"
#include "black_mesh_page_residency.h"
#include "bsx_asset.h"
#include "black_math.h"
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
#include <string>
#include <vector>

namespace {

constexpr std::uint32_t kWidth = 1280u;
constexpr std::uint32_t kHeight = 720u;
constexpr int kCells = 128;
constexpr int kVerticesPerSide = kCells + 1;
constexpr float kTerrainExtent = 8.0f;

bool gRunning = true;
float gWheelSteps = 0.0f;

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_MOUSEWHEEL:
        gWheelSteps += static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) /
                       static_cast<float>(WHEEL_DELTA);
        return 0;
    case WM_CLOSE:
        gRunning = false;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        gRunning = false;
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

HWND CreateViewerWindow() {
    const wchar_t* className = L"BlackMeshWireframeLodViewer";
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = className;
    if (!RegisterClassExW(&wc) &&
        GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return nullptr;

    RECT rect{0, 0, static_cast<LONG>(kWidth), static_cast<LONG>(kHeight)};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(
        0, className, L"Black-Mesh Wireframe LOD Viewer",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, wc.hInstance, nullptr);
    if (hwnd) {
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
    }
    return hwnd;
}

std::shared_ptr<black::MeshData> MakeTerrain() {
    auto mesh = std::make_shared<black::MeshData>();
    mesh->vertices.reserve(
        static_cast<std::size_t>(kVerticesPerSide) * kVerticesPerSide);
    mesh->indices.reserve(
        static_cast<std::size_t>(kCells) * kCells * 6u);

    for (int z = 0; z < kVerticesPerSide; ++z) {
        const float nz = static_cast<float>(z) / kCells;
        const float fz = (nz - 0.5f) * kTerrainExtent;
        for (int x = 0; x < kVerticesPerSide; ++x) {
            const float nx = static_cast<float>(x) / kCells;
            const float fx = (nx - 0.5f) * kTerrainExtent;
            const float radial = std::sqrt(fx * fx + fz * fz);
            const float h =
                0.42f * std::sin(fx * 2.2f) * std::cos(fz * 1.8f) +
                0.18f * std::sin((fx + fz) * 4.7f) +
                0.12f * std::cos(radial * 5.3f);
            const float ridge =
                std::clamp(0.5f + h * 0.65f, 0.0f, 1.0f);
            mesh->vertices.push_back({
                {fx, h, fz},
                {0.04f + 0.08f * ridge,
                 0.72f + 0.22f * ridge,
                 0.92f + 0.08f * ridge}
            });
        }
    }

    for (int z = 0; z < kCells; ++z) {
        for (int x = 0; x < kCells; ++x) {
            const auto a = static_cast<std::uint32_t>(
                z * kVerticesPerSide + x);
            const auto b = a + 1u;
            const auto c = a + static_cast<std::uint32_t>(kVerticesPerSide);
            const auto d = c + 1u;
            mesh->indices.insert(
                mesh->indices.end(), {a, c, b, b, c, d});
        }
    }
    return mesh;
}

bool KeyDown(int key) {
    return (GetAsyncKeyState(key) & 0x8000) != 0;
}

void SetDemoEnvironment() {
    _putenv_s("BLACK_ENGINE_WIREFRAME", "1");
    _putenv_s("BLACK_ENGINE_VALIDATE_GPU_LOD", "1");
    _putenv_s("BLACK_ENGINE_DISABLE_BLACK_MESH_HZB", "1");
}

void ClearDemoEnvironment() {
    _putenv_s("BLACK_ENGINE_WIREFRAME", "");
    _putenv_s("BLACK_ENGINE_VALIDATE_GPU_LOD", "");
    _putenv_s("BLACK_ENGINE_DISABLE_BLACK_MESH_HZB", "");
}

void SetCamera(
    black::Renderer& renderer,
    float distance,
    float yaw,
    float pitch) {
    const float cp = std::cos(pitch);
    const black::math::Vec3 eye{
        std::sin(yaw) * cp * distance,
        std::sin(pitch) * distance,
        std::cos(yaw) * cp * distance
    };
    renderer.SetView(black::math::LookAtRH(
        eye, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
}

void UpdateTitle(
    HWND hwnd,
    float distance,
    const black::RendererDiagnostics& d,
    std::uint64_t sourceTriangles) {
    const double pct = sourceTriangles != 0u
        ? 100.0 * static_cast<double>(d.blackMeshLodSelectedTriangles) /
          static_cast<double>(sourceTriangles)
        : 0.0;
    wchar_t title[512]{};
    swprintf_s(
        title,
        L"Black-Mesh Wireframe LOD | distance %.1f | triangles %llu / %llu (%.1f%%) | clusters %u | streamed pages %u | W/S distance A/D orbit Q/E pitch Shift fast Home reset Esc quit",
        static_cast<double>(distance),
        static_cast<unsigned long long>(d.blackMeshLodSelectedTriangles),
        static_cast<unsigned long long>(sourceTriangles),
        pct,
        d.blackMeshLodSelectedClusters,
        d.blackMeshStreamingGpuReadyPages);
    SetWindowTextW(hwnd, title);
}

bool RenderSettled(
    black::Renderer& renderer,
    black::Scene& scene,
    float distance,
    std::uint64_t& trianglesOut) {
    SetCamera(renderer, distance, 0.0f, 0.28f);
    for (int i = 0; i < 6; ++i) {
        if (!renderer.Render(scene)) return false;
        Sleep(2);
    }
    trianglesOut = renderer.Diagnostics().blackMeshLodSelectedTriangles;
    return trianglesOut != 0u;
}

} // namespace

int main(int argc, char** argv) {
    using namespace black;
    using namespace black::mesh;

    const bool autoTest =
        argc >= 2 && std::string(argv[1]) == "--autotest";

    SetDemoEnvironment();

    const auto sourceMesh = MakeTerrain();
    if (!sourceMesh || !Scene::ValidateMeshData(*sourceMesh)) {
        std::fprintf(stderr, "wireframe terrain creation failed\n");
        ClearDemoEnvironment();
        return 2;
    }

    const std::uint64_t sourceTriangles = sourceMesh->indices.size() / 3u;
    std::printf(
        "Black-Mesh wireframe demo source: %llu triangles\n",
        static_cast<unsigned long long>(sourceTriangles));

    BlackMeshLodRuntime preprocess;
    const auto preprocessResult = preprocess.Initialize(sourceMesh);
    if (!preprocessResult) {
        std::fprintf(
            stderr, "Black-Mesh preprocess failed: %s\n",
            BlackMeshLodRuntimeErrorMessage(preprocessResult.error));
        ClearDemoEnvironment();
        return 2;
    }

    GpuLodHierarchy hierarchy;
    const auto hierarchyResult = BuildGpuLodHierarchy(
        preprocess.Hierarchy(), preprocess.Links(), hierarchy);
    if (!hierarchyResult) {
        std::fprintf(
            stderr, "GPU hierarchy build failed: %s\n",
            GpuLodHierarchyErrorMessage(hierarchyResult.error));
        ClearDemoEnvironment();
        return 2;
    }

    BlackMeshPageLayout pageLayout;
    const auto pageResult =
        BuildBlackMeshPageLayout(hierarchy, pageLayout);
    if (!pageResult) {
        std::fprintf(
            stderr, "page layout failed: %s\n",
            BlackMeshPageLayoutErrorMessage(pageResult.error));
        ClearDemoEnvironment();
        return 2;
    }

    wchar_t tempDir[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, tempDir)) {
        std::fprintf(stderr, "GetTempPathW failed\n");
        ClearDemoEnvironment();
        return 2;
    }
    const std::wstring assetPath =
        std::wstring(tempDir) + L"black_mesh_wireframe_lod_demo.bsx";

    std::string error;
    const auto writeResult = WriteBlackMeshAsset(
        assetPath, *sourceMesh, hierarchy, error, &pageLayout);
    if (!writeResult) {
        std::fprintf(stderr, "BSX write failed: %s\n", error.c_str());
        ClearDemoEnvironment();
        return 2;
    }

    MappedBsxAsset mapped;
    if (!mapped.Open(assetPath, error)) {
        std::fprintf(stderr, "BSX open failed: %s\n", error.c_str());
        DeleteFileW(assetPath.c_str());
        ClearDemoEnvironment();
        return 2;
    }

    BlackMeshRuntimeAsset runtimeAsset;
    const auto loadResult =
        LoadBlackMeshRuntimeAsset(mapped, runtimeAsset, error);
    if (!loadResult || !runtimeAsset || !runtimeAsset.pageLayout) {
        std::fprintf(stderr, "BSX runtime load failed: %s\n", error.c_str());
        mapped.Close();
        DeleteFileW(assetPath.c_str());
        ClearDemoEnvironment();
        return 2;
    }

    std::vector<BlackMeshPageFileRange> ranges;
    ranges.reserve(runtimeAsset.pageLayout->pages.size());
    for (std::uint32_t pageId = 0;
         pageId < runtimeAsset.pageLayout->pages.size();
         ++pageId) {
        BlackMeshPageFileRange range;
        const auto rangeResult = GetBlackMeshPagePayloadFileRange(
            mapped, *runtimeAsset.pageLayout, pageId, range, error);
        if (!rangeResult) {
            std::fprintf(
                stderr, "page range %u failed: %s\n",
                pageId, error.c_str());
            mapped.Close();
            DeleteFileW(assetPath.c_str());
            ClearDemoEnvironment();
            return 2;
        }
        ranges.push_back(range);
    }
    mapped.Close();

    HWND hwnd = CreateViewerWindow();
    if (!hwnd) {
        std::fprintf(stderr, "viewer window creation failed\n");
        DeleteFileW(assetPath.c_str());
        ClearDemoEnvironment();
        return 2;
    }

    Renderer renderer;
    renderer.SetVsync(true);
    if (!renderer.Initialize(hwnd, kWidth, kHeight, rhi::Api::Direct3D)) {
        std::fprintf(
            stderr, "renderer initialization failed: %s\n",
            renderer.LastError().c_str());
        DestroyWindow(hwnd);
        DeleteFileW(assetPath.c_str());
        ClearDemoEnvironment();
        return 2;
    }

    renderer.SetProjection(math::PerspectiveFovRH(
        0.7853981634f,
        static_cast<float>(kWidth) / static_cast<float>(kHeight),
        0.1f, 5000.0f));

    if (!renderer.SetBlackMeshPreprocessedHierarchy(
            runtimeAsset.sourceMesh, runtimeAsset.hierarchy)) {
        std::fprintf(
            stderr, "hierarchy registration failed: %s\n",
            renderer.LastError().c_str());
        DestroyWindow(hwnd);
        DeleteFileW(assetPath.c_str());
        ClearDemoEnvironment();
        return 2;
    }

    const std::uint64_t cpuBudget =
        (std::max<std::uint64_t>)(
            64ull * 1024ull * 1024ull,
            runtimeAsset.pageLayout->pinnedPayloadBytes * 4ull);
    const std::uint64_t gpuBudget = 64ull * 1024ull * 1024ull;
    if (!renderer.SetBlackMeshStreamingSource(
            runtimeAsset.sourceMesh, assetPath,
            runtimeAsset.pageLayout, ranges,
            cpuBudget, gpuBudget)) {
        std::fprintf(
            stderr, "stream registration failed: %s\n",
            renderer.LastError().c_str());
        DestroyWindow(hwnd);
        DeleteFileW(assetPath.c_str());
        ClearDemoEnvironment();
        return 2;
    }

    Scene scene;
    MeshInstance instance{runtimeAsset.sourceMesh};
    const EntityHandle entity = scene.Add(instance);
    if (!entity || !scene.SetBlackMeshLodEnabled(entity, true)) {
        std::fprintf(stderr, "failed to create Black-Mesh scene entity\n");
        DestroyWindow(hwnd);
        DeleteFileW(assetPath.c_str());
        ClearDemoEnvironment();
        return 2;
    }

    if (autoTest) {
        std::uint64_t nearTriangles = 0u;
        std::uint64_t farTriangles = 0u;
        const bool nearOk =
            RenderSettled(renderer, scene, 6.0f, nearTriangles);
        const bool farOk =
            RenderSettled(renderer, scene, 900.0f, farTriangles);
        std::printf(
            "AUTOTEST near=%llu far=%llu source=%llu\n",
            static_cast<unsigned long long>(nearTriangles),
            static_cast<unsigned long long>(farTriangles),
            static_cast<unsigned long long>(sourceTriangles));
        const bool passed =
            nearOk && farOk &&
            nearTriangles <= sourceTriangles &&
            farTriangles < nearTriangles;
        std::printf(
            "AUTOTEST %s: moving far away %s triangle count.\n",
            passed ? "PASS" : "FAIL",
            passed ? "decreased" : "did NOT decrease");
        renderer.ClearBlackMeshStreamingSource(runtimeAsset.sourceMesh);
        DestroyWindow(hwnd);
        DeleteFileW(assetPath.c_str());
        ClearDemoEnvironment();
        return passed ? 0 : 3;
    }

    std::puts("");
    std::puts("Controls:");
    std::puts("  W / S  move closer / farther");
    std::puts("  A / D  orbit left / right");
    std::puts("  Q / E  lower / raise camera");
    std::puts("  Shift  faster movement");
    std::puts("  Mouse wheel  zoom");
    std::puts("  Home   reset camera");
    std::puts("  Esc    quit");
    std::puts("");
    std::puts("Watch the WINDOW TITLE: selected triangles should fall as distance rises.");

    float distance = 7.0f;
    float yaw = 0.0f;
    float pitch = 0.30f;
    auto previous = std::chrono::steady_clock::now();
    std::uint64_t lastPrintedTriangles = UINT64_MAX;

    while (gRunning) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                gRunning = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!gRunning) break;

        const auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - previous).count();
        previous = now;
        dt = std::clamp(dt, 0.0f, 0.05f);

        if (KeyDown(VK_ESCAPE)) {
            gRunning = false;
            break;
        }

        const float fast = KeyDown(VK_SHIFT) ? 4.0f : 1.0f;
        const float distanceSpeed =
            (2.5f + distance * 0.55f) * fast;
        const float orbitSpeed = 0.85f * fast;

        if (KeyDown('W')) distance -= distanceSpeed * dt;
        if (KeyDown('S')) distance += distanceSpeed * dt;
        if (KeyDown('A')) yaw -= orbitSpeed * dt;
        if (KeyDown('D')) yaw += orbitSpeed * dt;
        if (KeyDown('Q')) pitch -= orbitSpeed * 0.55f * dt;
        if (KeyDown('E')) pitch += orbitSpeed * 0.55f * dt;
        if (gWheelSteps != 0.0f) {
            distance *= std::pow(0.88f, gWheelSteps);
            gWheelSteps = 0.0f;
        }
        if (KeyDown(VK_HOME)) {
            distance = 7.0f;
            yaw = 0.0f;
            pitch = 0.30f;
        }

        distance = std::clamp(distance, 2.5f, 1500.0f);
        pitch = std::clamp(pitch, -0.15f, 1.15f);

        SetCamera(renderer, distance, yaw, pitch);
        if (!renderer.Render(scene)) {
            std::fprintf(
                stderr, "render failed: %s\n",
                renderer.LastError().c_str());
            break;
        }

        const auto diagnostics = renderer.Diagnostics();
        UpdateTitle(hwnd, distance, diagnostics, sourceTriangles);

        if (diagnostics.blackMeshLodSelectedTriangles != 0u &&
            diagnostics.blackMeshLodSelectedTriangles != lastPrintedTriangles) {
            const double pct =
                100.0 * static_cast<double>(
                    diagnostics.blackMeshLodSelectedTriangles) /
                static_cast<double>(sourceTriangles);
            std::printf(
                "distance=%7.2f  selected=%7llu / %llu  (%6.2f%%)  clusters=%u  gpuPages=%u\n",
                static_cast<double>(distance),
                static_cast<unsigned long long>(
                    diagnostics.blackMeshLodSelectedTriangles),
                static_cast<unsigned long long>(sourceTriangles),
                pct,
                diagnostics.blackMeshLodSelectedClusters,
                diagnostics.blackMeshStreamingGpuReadyPages);
            lastPrintedTriangles =
                diagnostics.blackMeshLodSelectedTriangles;
        }
    }

    renderer.ClearBlackMeshStreamingSource(runtimeAsset.sourceMesh);
    DeleteFileW(assetPath.c_str());
    ClearDemoEnvironment();
    return 0;
}
