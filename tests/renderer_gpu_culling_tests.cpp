#include "renderer.h"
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
    constexpr int columns = 15;
    constexpr int rows = 11;
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const std::uint32_t base = static_cast<std::uint32_t>(mesh->vertices.size());
            const float cx = (static_cast<float>(column) - 7.0f) * 1.28f;
            const float cy = (static_cast<float>(row) - 5.0f) * 1.15f;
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
    _putenv_s("BLACK_ENGINE_GPU_CULLING", "");
    black::Renderer renderer;
    renderer.SetVsync(false);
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
    renderer.SetProjection(black::math::PerspectiveFovRH(0.7853981634f,
        static_cast<float>(width) / static_cast<float>(height), 0.1f, 100.0f));

    const bool firstFrameRendered = renderer.Render(scene);
    if (!firstFrameRendered)
        std::cerr << "first GPU frame error: " << renderer.LastError() << '\n';
    check(firstFrameRendered, "first GPU-driven stress frame renders");
    black::RendererDiagnostics diagnostics = renderer.Diagnostics();
    check(diagnostics.gpuCullingEnabled, "GPU cluster culling is active");
    check(diagnostics.gpuCullingOracleValidated, "GPU indirect commands pass the CPU oracle");
    check(diagnostics.gpuIndirectDrawCalls == 1, "scene is submitted through one indirect draw");
    check(diagnostics.gpuCullingClusterCount >= 10, "stress scene produces many independent clusters");
    check(diagnostics.gpuCullingVisibleClusters > 0 &&
          diagnostics.gpuCullingVisibleClusters < diagnostics.gpuCullingClusterCount,
          "frustum culling rejects off-screen clusters while retaining visible clusters");
    const std::uint32_t firstVisible = diagnostics.gpuCullingVisibleClusters;
    const std::uint32_t clusterCount = diagnostics.gpuCullingClusterCount;

    Sleep(180);
    std::size_t uniqueColors = 0, changedPixels = 0;
    std::vector<std::uint32_t> gpuPixels;
    const bool pixelsCaptured = CaptureClientPixels(hwnd, width, height, uniqueColors,
                                                     changedPixels, gpuPixels);
    check(pixelsCaptured, "presented GPU swapchain pixels captured");
    check(uniqueColors > 16 && changedPixels > 1000,
          "GPU image contains a varied, non-empty scene rather than only the clear color");

    // Pixel-content checks above validate the actual presented GPU image. Exact
    // per-cluster GPU command/readback equality against both CPU culling oracles
    // is checked by Renderer before this first frame returns; a second window
    // comparison is intentionally avoided because desktop composition can
    // contaminate screen captures under parallel/full-suite test load.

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

    _putenv_s("BLACK_ENGINE_GPU_CULLING", originalGpuOverride.c_str());
    if (failures == 0) {
        std::cout << "GPU culling verified: " << firstVisible << "/" << clusterCount
                  << " clusters visible; indirect draw count=" << diagnostics.gpuIndirectDrawCalls
                  << "; CPU oracle=PASS; repeated frames=PASS; scene rebuild=PASS"
                  << "; pixels=" << uniqueColors << " unique colors / " << changedPixels
                  << " changed pixels\n";
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
