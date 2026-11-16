#include "renderer.h"
#include "scene.h"
#include "rhi_test_common.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;

struct GpuSample {
    std::uint64_t frameNs = 0;
    std::uint64_t computeNs = 0;
    std::uint64_t indirectNs = 0;
    bool hasFrame = false;
    bool hasCompute = false;
    bool hasIndirect = false;
};

template <typename T>
double Median(std::vector<T> values) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    return static_cast<double>(values[values.size() / 2]);
}

template <typename T>
double Maximum(const std::vector<T>& values) {
    if (values.empty()) return 0.0;
    return static_cast<double>(*std::max_element(values.begin(), values.end()));
}

std::shared_ptr<black::MeshData> BuildGrid(std::uint32_t side, std::uint64_t& triangleCount) {
    auto mesh = std::make_shared<black::MeshData>();
    const std::uint64_t sidePlusOne = static_cast<std::uint64_t>(side) + 1;
    const std::uint64_t vertexCount = sidePlusOne * sidePlusOne;
    const std::uint64_t indexCount = static_cast<std::uint64_t>(side) * side * 6;
    if (vertexCount > UINT32_MAX || indexCount > UINT32_MAX) return {};
    mesh->vertices.resize(static_cast<std::size_t>(vertexCount));
    mesh->indices.reserve(static_cast<std::size_t>(indexCount));
    constexpr float spacing = 0.25f;
    for (std::uint32_t y = 0; y <= side; ++y) {
        for (std::uint32_t x = 0; x <= side; ++x) {
            black::MeshVertex& vertex = mesh->vertices[static_cast<std::size_t>(y) * (side + 1) + x];
            vertex.position[0] = (static_cast<float>(x) - static_cast<float>(side) * 0.5f) * spacing;
            vertex.position[1] = (static_cast<float>(y) - static_cast<float>(side) * 0.5f) * spacing;
            vertex.position[2] = 0.0f;
            vertex.color[0] = 0.32f + 0.12f * static_cast<float>((x + y) % 4);
            vertex.color[1] = 0.38f + 0.08f * static_cast<float>((x * 3 + y) % 5);
            vertex.color[2] = 0.52f + 0.07f * static_cast<float>((x + y * 2) % 4);
        }
    }
    for (std::uint32_t y = 0; y < side; ++y) {
        for (std::uint32_t x = 0; x < side; ++x) {
            const std::uint32_t v00 = y * (side + 1) + x;
            const std::uint32_t v10 = v00 + 1;
            const std::uint32_t v01 = v00 + side + 1;
            const std::uint32_t v11 = v01 + 1;
            mesh->indices.insert(mesh->indices.end(), {v00, v10, v11, v00, v11, v01});
        }
    }
    triangleCount = indexCount / 3;
    return mesh;
}

bool Run(HWND hwnd, const std::string& backend, std::uint32_t fanout,
         std::uint32_t warmupFrames, std::uint32_t measuredFrames, std::uint32_t gridSide) {
    _putenv_s("BLACK_ENGINE_BACKEND", backend.c_str());
    _putenv_s("BLACK_ENGINE_GPU_CULLING", "1");
    const std::string fanoutText = std::to_string(fanout);
    _putenv_s("BLACK_ENGINE_GPU_CULLING_FANOUT", fanoutText.c_str());

    std::uint64_t triangleCount = 0;
    auto mesh = BuildGrid(gridSide, triangleCount);
    if (!mesh) {
        std::cerr << "grid geometry exceeds the supported 32-bit address range\n";
        return false;
    }
    black::Scene scene;
    const black::EntityHandle entity = scene.Add(black::MeshInstance{mesh});
    if (!entity) {
        std::cerr << "scene rejected the benchmark grid\n";
        return false;
    }

    RECT client{};
    GetClientRect(hwnd, &client);
    const std::uint32_t width = static_cast<std::uint32_t>((std::max)(client.right, 640L));
    const std::uint32_t height = static_cast<std::uint32_t>((std::max)(client.bottom, 480L));
    black::Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetGpuHint("nvidia");
    const black::rhi::Api api = backend == "vulkan" ? black::rhi::Api::Vulkan
                                                     : black::rhi::Api::Direct3D;
    if (!renderer.Initialize(hwnd, width, height, api)) {
        std::cerr << "renderer initialization failed: " << renderer.LastError() << '\n';
        return false;
    }
    renderer.SetView(black::math::LookAtRH({0.0f, 0.0f, 20.0f}, {0.0f, 0.0f, 0.0f},
                                           {0.0f, 1.0f, 0.0f}));
    renderer.SetProjection(black::math::PerspectiveFovRH(0.7853981634f,
        static_cast<float>(width) / static_cast<float>(height), 0.1f, 1000.0f));

    if (!renderer.Render(scene)) {
        std::cerr << "initial GPU/CPU-oracle frame failed: " << renderer.LastError() << '\n';
        return false;
    }
    black::RendererDiagnostics diagnostics = renderer.Diagnostics();
    if (!diagnostics.gpuCullingEnabled || !diagnostics.gpuCullingOracleValidated ||
        !diagnostics.gpuTimingAvailable || diagnostics.gpuCullingFanout != fanout) {
        std::cerr << "required GPU path/oracle/timestamp scope unavailable; culling="
                  << diagnostics.gpuCullingEnabled << " oracle=" << diagnostics.gpuCullingOracleValidated
                  << " timestamps=" << diagnostics.gpuTimingAvailable
                  << " fanout=" << diagnostics.gpuCullingFanout << '\n';
        return false;
    }

    for (std::uint32_t i = 0; i < warmupFrames; ++i) {
        if (!renderer.Render(scene)) {
            std::cerr << "warmup frame failed: " << renderer.LastError() << '\n';
            return false;
        }
    }
    const std::uint64_t warmupBoundary = renderer.Diagnostics().lastSubmittedSerial;

    std::map<std::uint64_t, GpuSample> gpuSamples;
    std::map<std::uint64_t, double> cpuFrameMs;
    std::map<std::uint64_t, double> cpuIndirectRecordUs;
    auto collect = [&](const black::RendererDiagnostics& frame) {
        for (std::uint32_t i = 0; i < frame.gpuTimestampCount; ++i) {
            const black::rhi::GpuTimestampResult& result = frame.gpuTimestampResults[i];
            if (result.submissionSerial <= warmupBoundary) continue;
            GpuSample& sample = gpuSamples[result.submissionSerial];
            switch (result.scope) {
            case black::rhi::GpuTimestampScope::Frame:
                sample.frameNs = result.durationNanoseconds;
                sample.hasFrame = true;
                break;
            case black::rhi::GpuTimestampScope::Compute:
                sample.computeNs = result.durationNanoseconds;
                sample.hasCompute = true;
                break;
            case black::rhi::GpuTimestampScope::IndirectDraw:
                sample.indirectNs = result.durationNanoseconds;
                sample.hasIndirect = true;
                break;
            default:
                break;
            }
        }
    };

    std::uint64_t measuredEnd = warmupBoundary;
    for (std::uint32_t i = 0; i < measuredFrames; ++i) {
        const auto begin = Clock::now();
        if (!renderer.Render(scene)) {
            std::cerr << "measured frame failed: " << renderer.LastError() << '\n';
            return false;
        }
        const auto end = Clock::now();
        diagnostics = renderer.Diagnostics();
        measuredEnd = diagnostics.lastSubmittedSerial;
        cpuFrameMs[measuredEnd] =
            std::chrono::duration<double, std::milli>(end - begin).count();
        cpuIndirectRecordUs[measuredEnd] =
            static_cast<double>(diagnostics.gpuIndirectRecordCpuNanoseconds) / 1000.0;
        collect(diagnostics);
    }

    for (std::uint32_t i = 0; i < 3; ++i) {
        if (!renderer.Render(scene)) {
            std::cerr << "timestamp drain frame failed: " << renderer.LastError() << '\n';
            return false;
        }
        collect(renderer.Diagnostics());
    }

    std::vector<double> cpuFrames;
    std::vector<double> cpuIndirect;
    std::vector<double> gpuFrames;
    std::vector<double> gpuCompute;
    std::vector<double> gpuIndirect;
    for (std::uint64_t serial = warmupBoundary + 1; serial <= measuredEnd; ++serial) {
        const auto cpu = cpuFrameMs.find(serial);
        const auto indirectCpu = cpuIndirectRecordUs.find(serial);
        const auto gpu = gpuSamples.find(serial);
        if (cpu == cpuFrameMs.end() || indirectCpu == cpuIndirectRecordUs.end() ||
            gpu == gpuSamples.end() || !gpu->second.hasFrame ||
            !gpu->second.hasCompute || !gpu->second.hasIndirect ||
            gpu->second.frameNs == 0 || gpu->second.computeNs == 0 ||
            gpu->second.indirectNs == 0) {
            std::cerr << "incomplete measured sample at submission serial " << serial << '\n';
            return false;
        }
        cpuFrames.push_back(cpu->second);
        cpuIndirect.push_back(indirectCpu->second);
        gpuFrames.push_back(static_cast<double>(gpu->second.frameNs) / 1.0e6);
        gpuCompute.push_back(static_cast<double>(gpu->second.computeNs) / 1.0e6);
        gpuIndirect.push_back(static_cast<double>(gpu->second.indirectNs) / 1.0e6);
        std::cout << std::fixed << std::setprecision(6)
                  << "{\"type\":\"sample\",\"backend\":\"" << backend
                  << "\",\"fanout\":" << fanout << ",\"serial\":" << serial
                  << ",\"cpuFrameMs\":" << cpu->second
                  << ",\"cpuIndirectRecordUs\":" << indirectCpu->second
                  << ",\"gpuComputeMs\":" << gpuCompute.back()
                  << ",\"gpuIndirectDrawMs\":" << gpuIndirect.back()
                  << ",\"gpuFrameMs\":" << gpuFrames.back() << "}\n";
    }

    const std::uint32_t nodes = diagnostics.gpuCullingNodeCount;
    const std::uint32_t visibleNodes = diagnostics.gpuCullingVisibleNodes;
    const std::uint32_t rejectedNodes = diagnostics.gpuCullingRejectedNodes;
    const std::uint32_t clusters = diagnostics.gpuCullingClusterCount;
    const std::uint32_t visibleClusters = diagnostics.gpuCullingVisibleClusters;
    if (cpuFrames.size() != measuredFrames || gpuFrames.size() != measuredFrames) {
        std::cerr << "measured sample count mismatch\n";
        return false;
    }
    std::cout << std::fixed << std::setprecision(6)
              << "{\"type\":\"summary\",\"backend\":\"" << backend
              << "\",\"fanout\":" << fanout << ",\"gridCellsPerSide\":" << gridSide
              << ",\"triangles\":" << triangleCount << ",\"clusters\":" << clusters
              << ",\"visibleClusters\":" << visibleClusters
              << ",\"rejectedClusters\":" << (clusters - visibleClusters)
              << ",\"nodes\":" << nodes << ",\"visibleNodes\":" << visibleNodes
              << ",\"rejectedNodes\":" << rejectedNodes
              << ",\"hierarchyLevelDispatches\":" << diagnostics.gpuCullingLevelDispatches
              << ",\"totalComputeDispatches\":" << (diagnostics.gpuCullingLevelDispatches + 1)
              << ",\"warmupFrames\":" << warmupFrames
              << ",\"measuredFrames\":" << measuredFrames
              << ",\"cpuFrameP50Ms\":" << Median(cpuFrames)
              << ",\"cpuFrameMaxMs\":" << Maximum(cpuFrames)
              << ",\"cpuIndirectRecordP50Us\":" << Median(cpuIndirect)
              << ",\"cpuIndirectRecordMaxUs\":" << Maximum(cpuIndirect)
              << ",\"gpuComputeP50Ms\":" << Median(gpuCompute)
              << ",\"gpuComputeMaxMs\":" << Maximum(gpuCompute)
              << ",\"gpuIndirectDrawP50Ms\":" << Median(gpuIndirect)
              << ",\"gpuIndirectDrawMaxMs\":" << Maximum(gpuIndirect)
              << ",\"gpuFrameP50Ms\":" << Median(gpuFrames)
              << ",\"gpuFrameMaxMs\":" << Maximum(gpuFrames) << "}\n";
    return true;
}
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: black_mesh_gpu_culling_spike <d3d12|vulkan> <fanout> [warmup=3] [measured=15] [gridSide=512]\n";
        return EXIT_FAILURE;
    }
    const std::string backend = argv[1];
    if (backend != "d3d12" && backend != "vulkan") return EXIT_FAILURE;
    const std::uint32_t fanout = static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 10));
    const std::uint32_t warmup = argc > 3 ? static_cast<std::uint32_t>(std::strtoul(argv[3], nullptr, 10)) : 3;
    const std::uint32_t measured = argc > 4 ? static_cast<std::uint32_t>(std::strtoul(argv[4], nullptr, 10)) : 15;
    const std::uint32_t gridSide = argc > 5 ? static_cast<std::uint32_t>(std::strtoul(argv[5], nullptr, 10)) : 512;
    if (fanout < 2 || fanout > 16 || warmup < 1 || measured < 5 || gridSide < 64 || gridSide > 1024)
        return EXIT_FAILURE;

    HWND hwnd = rhi_test::CreateHiddenWindow(L"BlackMeshGpuCullingSpike");
    if (!hwnd) return EXIT_FAILURE;
    SetWindowPos(hwnd, HWND_NOTOPMOST, 30, 30, 820, 640, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);
    const bool ok = Run(hwnd, backend, fanout, warmup, measured, gridSide);
    DestroyWindow(hwnd);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
