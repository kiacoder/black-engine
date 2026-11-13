#pragma once

// Shared helpers for the native backend test suites (verification hardening,
// contract v1.4): hidden-window creation, the reference triangle, and the
// pixel-readback assertions that prove rendering produced actual pixels —
// "execution + sync" was never pixel truth.

#include "rhi/rhi_device.h"

#include <windows.h>

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace rhi_test {

// The reference triangle: NDC coordinates, top-left-origin pixel mapping
// shared by D3D12/Vulkan viewports and by the GL readback (rows flipped to
// top-left at read time). Centroid color = average of the three vertex
// colors — exact under perspective-correct interpolation at equal weights.
struct ReferenceTriangle {
    struct Vertex {
        float position[3];
        float color[3];
    };
    static constexpr Vertex vertices[3] = {
        {{0.0f, 0.6f, 0.0f}, {1.0f, 0.2f, 0.1f}},
        {{0.6f, -0.4f, 0.0f}, {0.1f, 0.8f, 0.3f}},
        {{-0.6f, -0.4f, 0.0f}, {0.2f, 0.4f, 1.0f}},
    };
    static constexpr float clearColor[4] = {0.02f, 0.03f, 0.05f, 1.0f};

    static constexpr float kCentroidNdcX = 0.0f; // (0 + 0.6 - 0.6) / 3
    static constexpr float kCentroidNdcY = -0.0666667f; // (0.6 - 0.4 - 0.4) / 3
    static constexpr int kCentroidRgb[3] = {110, 119, 119}; // (0.4333, 0.4667, 0.4667) * 255
    static constexpr int kClearRgb[3] = {5, 8, 13}; // (0.02, 0.03, 0.05) * 255

    // NDC -> top-left-origin pixel coordinates at the given surface size.
    static void CentroidPixel(std::uint32_t width, std::uint32_t height, bool flipY,
                              std::uint32_t& outX, std::uint32_t& outY) {
        outX = static_cast<std::uint32_t>((kCentroidNdcX * 0.5f + 0.5f) * static_cast<float>(width));
        const float ndcRow = flipY ? (1.0f - (kCentroidNdcY * 0.5f + 0.5f))
                                   : (kCentroidNdcY * 0.5f + 0.5f);
        outY = static_cast<std::uint32_t>(ndcRow * static_cast<float>(height));
    }
};

inline HWND CreateHiddenWindow(const wchar_t* className) {
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = className;
    if (!RegisterClassExW(&wc)) return nullptr;
    return CreateWindowExW(0, wc.lpszClassName, L"Black Engine RHI Test", WS_OVERLAPPEDWINDOW,
                           0, 0, 640, 480, nullptr, nullptr, wc.hInstance, nullptr);
}

// Reads one pixel through the contract's verification readback (must be
// called between Submit's fence wait and Present where the backend demands
// it) and asserts two falsifiable facts: the triangle centroid shows the
// interpolated vertex color, and a far corner shows the clear color.
inline bool CheckRenderedPixels(black::rhi::IDevice& device, black::rhi::SwapChainHandle swapChain,
                                std::uint32_t width, std::uint32_t height, bool flipY,
                                std::string& report) {
    bool ok = true;
    std::uint32_t cx = 0;
    std::uint32_t cy = 0;
    // Framebuffer row order: D3D12/GL viewports flip the NDC y (top-left
    // origin); Vulkan clip space is already y-down (direct mapping).
    ReferenceTriangle::CentroidPixel(width, height, flipY, cx, cy);
    const auto readPixel = [&](std::uint32_t x, std::uint32_t y, int outRgb[3]) {
        std::vector<std::uint8_t> rgba;
        if (!device.ReadSwapChainPixels(swapChain, x, y, 1, 1, rgba) || rgba.size() < 3) {
            report += "readback failed: " + device.LastError();
            return false;
        }
        outRgb[0] = rgba[0];
        outRgb[1] = rgba[1];
        outRgb[2] = rgba[2];
        return true;
    };
    int centroid[3] = {0, 0, 0};
    if (!readPixel(cx, cy, centroid)) return false;
    int centroidDelta = 0;
    for (int channel = 0; channel < 3; ++channel)
        centroidDelta += std::abs(centroid[channel] - ReferenceTriangle::kCentroidRgb[channel]);
    if (centroidDelta > 48) {
        report += "centroid pixel(" + std::to_string(cx) + "," + std::to_string(cy) + ")=" +
                  std::to_string(centroid[0]) + "," + std::to_string(centroid[1]) + "," +
                  std::to_string(centroid[2]) + " expected ~" +
                  std::to_string(ReferenceTriangle::kCentroidRgb[0]) + "," +
                  std::to_string(ReferenceTriangle::kCentroidRgb[1]) + "," +
                  std::to_string(ReferenceTriangle::kCentroidRgb[2]);
        ok = false;
    }
    int corner[3] = {0, 0, 0};
    if (!readPixel(4, 4, corner)) return false;
    int cornerDelta = 0;
    for (int channel = 0; channel < 3; ++channel)
        cornerDelta += std::abs(corner[channel] - ReferenceTriangle::kClearRgb[channel]);
    if (cornerDelta > 9) {
        report += "corner pixel=" + std::to_string(corner[0]) + "," + std::to_string(corner[1]) + "," +
                  std::to_string(corner[2]) + " expected ~" +
                  std::to_string(ReferenceTriangle::kClearRgb[0]) + "," +
                  std::to_string(ReferenceTriangle::kClearRgb[1]) + "," +
                  std::to_string(ReferenceTriangle::kClearRgb[2]);
        ok = false;
    }
    if (ok) {
        report += "pixel(" + std::to_string(cx) + "," + std::to_string(cy) + ")=" +
                  std::to_string(centroid[0]) + "," + std::to_string(centroid[1]) + "," +
                  std::to_string(centroid[2]) + " corner=" +
                  std::to_string(corner[0]) + "," + std::to_string(corner[1]) + "," +
                  std::to_string(corner[2]);
    }
    return ok;
}

} // namespace rhi_test
