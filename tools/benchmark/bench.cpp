// Black Engine — formal benchmark harness (open tasks §2.4).
//
// Measures the verified render path (cube scene, acquisition → render →
// present) and emits one JSON record per run: frame-time percentiles (p50/
// p95/p99 over N measured frames after warmup), GPU/RAM diagnostics, binary
// environment. The measured optimization rewrite (§4) merges only with an
// honest before/after row against this harness — "refuse, don't fake".
//
// Backend/GPU selection: BLACK_ENGINE_BACKEND (d3d12 default, vulkan,
// opengl) and BLACK_ENGINE_GPU (igpu for the integrated tier) — the same
// env vars the demo honors. VSync is forced OFF: percentile frame times must
// measure the engine, not the compositor cadence.

#include "black_math.h"
#include "camera.h"
#include "mesh.h"
#include "process_diagnostics.h"
#include "renderer.h"
#include "scene.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace {

struct FrameSample {
    double cpuFrameMs;   // wall time around Render(scene)
    double gpuPercent = 0.0;
    double vramMiB = 0.0;
    double ramMiB = 0.0;
};

bool CreateSampleScene(black::Scene& scene, black::EntityHandle& movable) {
    using Vertex = black::MeshVertex;
    constexpr Vertex cube[] = {
        {{-0.5f, -0.5f, -0.5f}, {1.0f, 0.15f, 0.12f}}, {{0.5f, -0.5f, -0.5f}, {1.0f, 0.55f, 0.12f}},
        {{0.5f, 0.5f, -0.5f}, {0.95f, 0.9f, 0.15f}},   {{-0.5f, 0.5f, -0.5f}, {0.2f, 0.85f, 0.25f}},
        {{-0.5f, -0.5f, 0.5f}, {0.1f, 0.75f, 0.95f}},  {{0.5f, -0.5f, 0.5f}, {0.25f, 0.3f, 1.0f}},
        {{0.5f, 0.5f, 0.5f}, {0.75f, 0.2f, 0.95f}},    {{-0.5f, 0.5f, 0.5f}, {1.0f, 0.25f, 0.65f}},
    };
    constexpr std::uint32_t indices[] = {0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6, 0, 4, 5, 0, 5, 1,
                                         3, 2, 6, 3, 6, 7, 1, 5, 6, 1, 6, 2, 0, 3, 7, 0, 7, 4};
    auto mesh = std::make_shared<black::MeshData>();
    for (const auto& vertex : cube) mesh->vertices.push_back(vertex);
    for (const auto index : indices) mesh->indices.push_back(index);
    black::MeshInstance left{mesh};
    left.world.at(3, 0) = -0.8f;
    movable = scene.Add(left);
    if (!movable) return false;
    black::MeshInstance right{mesh};
    right.world.at(3, 0) = 0.8f;
    right.world.at(3, 2) = -0.6f;
    return static_cast<bool>(scene.Add(right));
}

bool CreateGridScene(black::Scene& scene, int instances) {
    using Vertex = black::MeshVertex;
    constexpr Vertex cube[] = {
        {{-0.5f, -0.5f, -0.5f}, {1.0f, 0.15f, 0.12f}}, {{0.5f, -0.5f, -0.5f}, {1.0f, 0.55f, 0.12f}},
        {{0.5f, 0.5f, -0.5f}, {0.95f, 0.9f, 0.15f}},   {{-0.5f, 0.5f, -0.5f}, {0.2f, 0.85f, 0.25f}},
        {{-0.5f, -0.5f, 0.5f}, {0.1f, 0.75f, 0.95f}},  {{0.5f, -0.5f, 0.5f}, {0.25f, 0.3f, 1.0f}},
        {{0.5f, 0.5f, 0.5f}, {0.75f, 0.2f, 0.95f}},    {{-0.5f, 0.5f, 0.5f}, {1.0f, 0.25f, 0.65f}},
    };
    constexpr std::uint32_t indices[] = {0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6, 0, 4, 5, 0, 5, 1,
                                         3, 2, 6, 3, 6, 7, 1, 5, 6, 1, 6, 2, 0, 3, 7, 0, 7, 4};
    auto mesh = std::make_shared<black::MeshData>();
    for (const auto& vertex : cube) mesh->vertices.push_back(vertex);
    for (const auto index : indices) mesh->indices.push_back(index);
    // Grid layout: camera sits above the grid center; instances stay on
    // screen at the default FOV.
    const int side = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(instances))));
    const float spacing = 1.4f;
    const float offset = -static_cast<float>(side - 1) * spacing * 0.5f;
    int placed = 0;
    for (int gx = 0; gx < side && placed < instances; ++gx) {
        for (int gz = 0; gz < side && placed < instances; ++gz) {
            black::MeshInstance instance{mesh};
            instance.world.at(3, 0) = offset + static_cast<float>(gx) * spacing;
            instance.world.at(3, 2) = offset + static_cast<float>(gz) * spacing;
            if (!scene.Add(instance)) return false;
            ++placed;
        }
    }
    return true;
}

double Percentile(std::vector<double>& samples, double fraction) {
    if (samples.empty()) return 0.0;
    std::sort(samples.begin(), samples.end());
    const std::size_t index = static_cast<std::size_t>(fraction * static_cast<double>(samples.size() - 1));
    return samples[index];
}

} // namespace

int main() {
    const char* backendName = "d3d12";
    if (const char* requested = std::getenv("BLACK_ENGINE_BACKEND")) backendName = requested;
    const char* gpuHint = std::getenv("BLACK_ENGINE_GPU");

    constexpr UINT kWidth = 1280;
    constexpr UINT kHeight = 720;
    constexpr int kWarmupFrames = 120;
    constexpr int kMeasuredFrames = 600;

    SetProcessDPIAware();
    const wchar_t* cls = L"BlackEngineBenchWindow";
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = cls;
    if (!RegisterClassExW(&wc)) {
        std::fprintf(stderr, "window class registration failed\n");
        return 2;
    }
    RECT rect{0, 0, static_cast<LONG>(kWidth), static_cast<LONG>(kHeight)};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(0, cls, L"Black Engine Benchmark", WS_OVERLAPPEDWINDOW,
                                0, 0, static_cast<int>(rect.right - rect.left),
                                static_cast<int>(rect.bottom - rect.top),
                                nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) {
        std::fprintf(stderr, "window creation failed\n");
        return 2;
    }
    RECT client{};
    GetClientRect(hwnd, &client);
    const UINT surfaceW = static_cast<UINT>(client.right);
    const UINT surfaceH = static_cast<UINT>(client.bottom);

    black::rhi::Api api = black::rhi::Api::Direct3D;
    if (std::string(backendName) == "vulkan") api = black::rhi::Api::Vulkan;
    if (std::string(backendName) == "opengl") api = black::rhi::Api::OpenGL;

    black::Renderer renderer;
    if (gpuHint) renderer.SetGpuHint(gpuHint);
    renderer.SetVsync(false); // measure the engine, not the compositor cadence
    if (!renderer.Initialize(hwnd, surfaceW, surfaceH, api)) {
        std::fprintf(stderr, "renderer init failed: %s\n", renderer.LastError().c_str());
        return 2;
    }
    int instances = 2;
    char label[64] = "baseline";
    if (const char* requested = std::getenv("BLACK_ENGINE_BENCH_LABEL")) {
        std::snprintf(label, sizeof(label), "%.63s", requested);
    }
    if (const char* requested = std::getenv("BLACK_ENGINE_BENCH_INSTANCES")) {
        instances = std::atoi(requested);
        if (instances < 2) instances = 2;
    }
    black::Scene scene;
    black::EntityHandle movable;
    const bool grid = instances > 2;
    if (grid ? !CreateGridScene(scene, instances) : !CreateSampleScene(scene, movable)) {
        std::fprintf(stderr, "scene rejected\n");
        return 2;
    }
    black::Camera camera;
    black::math::Vec3 eye{0.0f, 2.0f, grid ? 8.0f + static_cast<float>(instances) * 0.1f : 4.0f};
    camera.position = eye;
    renderer.SetView(camera.View());
    renderer.SetProjection(black::math::PerspectiveFovRH(1.0471975512f,
        surfaceH ? static_cast<float>(surfaceW) / static_cast<float>(surfaceH) : 1.0f, 0.1f, 100.0f));

    const auto adapter = renderer.Diagnostics().backendName;

    // Warmup: shader/PSO creation, swap chain acquisition, retirement settling.
    for (int frame = 0; frame < kWarmupFrames; ++frame) {
        if (!renderer.Render(scene)) {
            std::fprintf(stderr, "render failed during warmup: %s\n", renderer.LastError().c_str());
            return 2;
        }
    }

    // Measured run: CPU wall time around the render call, GPU/RAM sampled
    // once per second (the PDH contract).
    std::vector<FrameSample> samples;
    samples.reserve(kMeasuredFrames);
    const auto runStart = std::chrono::steady_clock::now();
    auto lastSample = runStart;
    for (int frame = 0; frame < kMeasuredFrames; ++frame) {
        // Exercise live scene mutation: the left cube drifts each frame.
        if (const auto* current = scene.Get(movable)) {
            black::MeshInstance moved = *current;
            moved.world.at(3, 0) += 0.002f;
            if (moved.world.at(3, 0) > 1.0f) moved.world.at(3, 0) = -1.0f;
            scene.Update(movable, std::move(moved));
        }
        const auto start = std::chrono::steady_clock::now();
        if (!renderer.Render(scene)) {
            std::fprintf(stderr, "render failed at frame %d: %s\n", frame, renderer.LastError().c_str());
            return 2;
        }
        const auto end = std::chrono::steady_clock::now();
        FrameSample sample;
        sample.cpuFrameMs = std::chrono::duration<double, std::milli>(end - start).count();
        if (end - lastSample >= std::chrono::seconds(1)) {
            const auto diagnostics = black::QueryProcessDiagnostics();
            sample.gpuPercent = diagnostics.gpuUtilizationPercent;
            sample.vramMiB = static_cast<double>(diagnostics.gpuDedicatedBytes) / 1048576.0;
            sample.ramMiB = static_cast<double>(diagnostics.ramPrivateBytes) / 1048576.0;
            lastSample = end;
        } else if (!samples.empty()) {
            sample.gpuPercent = samples.back().gpuPercent;
            sample.vramMiB = samples.back().vramMiB;
            sample.ramMiB = samples.back().ramMiB;
        }
        samples.push_back(sample);
    }
    const auto runEnd = std::chrono::steady_clock::now();
    const double wallSeconds = std::chrono::duration<double>(runEnd - runStart).count();

    std::vector<double> frameTimes;
    frameTimes.reserve(samples.size());
    double gpuPercentSum = 0.0;
    double vramPeak = 0.0;
    double ramPeak = 0.0;
    for (const auto& sample : samples) {
        frameTimes.push_back(sample.cpuFrameMs);
        gpuPercentSum += sample.gpuPercent;
        vramPeak = std::max(vramPeak, sample.vramMiB);
        ramPeak = std::max(ramPeak, sample.ramMiB);
    }
    const double p50 = Percentile(frameTimes, 0.50);
    const double p95 = Percentile(frameTimes, 0.95);
    const double p99 = Percentile(frameTimes, 0.99);
    const double gpuPercentAvg = frameTimes.empty() ? 0.0 : gpuPercentSum / static_cast<double>(frameTimes.size());

    char timestamp[32]{};
    std::time_t now = std::time(nullptr);
    struct tm local{};
    localtime_s(&local, &now);
    std::strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S", &local);

    // One JSON record per line — grep-able, committed as the baseline.
    std::printf("{\"type\":\"bench\",\"backend\":\"%s\",\"gpuHint\":\"%s\",\"adapter\":\"%s\","
                "\"surface\":\"%ux%u\",\"vsync\":false,\"instances\":%d,\"opt\":\"%s\",\"warmupFrames\":%d,\"measuredFrames\":%zu,"
                "\"cpuFrameMs\":{\"p50\":%.3f,\"p95\":%.3f,\"p99\":%.3f},"
                "\"fpsEquivalent\":%.1f,\"wallSeconds\":%.2f,"
                "\"gpuPercentAvg\":%.1f,\"vramPeakMiB\":%.1f,\"ramPeakMiB\":%.1f,"
                "\"timestamp\":\"%s\"}\n",
                backendName, gpuHint ? gpuHint : "", adapter.c_str(), surfaceW, surfaceH,
                instances, label, kWarmupFrames, samples.size(), p50, p95, p99,
                p50 > 0.0 ? 1000.0 / p50 : 0.0, wallSeconds,
                gpuPercentAvg, vramPeak, ramPeak, timestamp);
    return 0;
}
