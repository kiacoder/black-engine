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
#include "env.h"
#include "mesh.h"
#include "rhi/rhi_device.h"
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
#include <new>
#include <string>
#include <thread>
#include <vector>

namespace {

struct FrameSample {
    double cpuFrameMs;   // wall time around Render(scene)
    double totalFrameMs; // scene update + render
    double gpuFrameMs = 0.0;
    double gpuPercent = 0.0;
    double vramMiB = 0.0;
    double ramPrivateMiB = 0.0;
    double ramWorkingSetMiB = 0.0;
    bool gpuCountersAvailable = false;
    bool gpuTimingAvailable = false;
};

std::string AdapterNameUtf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, value.data(),
        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
        result.data(), length, nullptr, nullptr);
    return result;
}

std::uint64_t ProcessCpu100ns() {
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) return 0;
    ULARGE_INTEGER kernelValue{}, userValue{};
    kernelValue.LowPart = kernel.dwLowDateTime;
    kernelValue.HighPart = kernel.dwHighDateTime;
    userValue.LowPart = user.dwLowDateTime;
    userValue.HighPart = user.dwHighDateTime;
    return kernelValue.QuadPart + userValue.QuadPart;
}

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

bool CreateGridScene(black::Scene& scene, int instances, bool uniqueMeshes,
                     black::EntityHandle* firstEntity = nullptr) {
    using Vertex = black::MeshVertex;
    constexpr Vertex cube[] = {
        {{-0.5f, -0.5f, -0.5f}, {1.0f, 0.15f, 0.12f}}, {{0.5f, -0.5f, -0.5f}, {1.0f, 0.55f, 0.12f}},
        {{0.5f, 0.5f, -0.5f}, {0.95f, 0.9f, 0.15f}},   {{-0.5f, 0.5f, -0.5f}, {0.2f, 0.85f, 0.25f}},
        {{-0.5f, -0.5f, 0.5f}, {0.1f, 0.75f, 0.95f}},  {{0.5f, -0.5f, 0.5f}, {0.25f, 0.3f, 1.0f}},
        {{0.5f, 0.5f, 0.5f}, {0.75f, 0.2f, 0.95f}},    {{-0.5f, 0.5f, 0.5f}, {1.0f, 0.25f, 0.65f}},
    };
    constexpr std::uint32_t indices[] = {0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6, 0, 4, 5, 0, 5, 1,
                                         3, 2, 6, 3, 6, 7, 1, 5, 6, 1, 6, 2, 0, 3, 7, 0, 7, 4};
    auto sharedMesh = std::make_shared<black::MeshData>();
    for (const auto& vertex : cube) sharedMesh->vertices.push_back(vertex);
    for (const auto index : indices) sharedMesh->indices.push_back(index);
    // Grid layout: camera sits above the grid center; instances stay on
    // screen at the default FOV.
    const int side = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(instances))));
    const float spacing = 1.4f;
    const float offset = -static_cast<float>(side - 1) * spacing * 0.5f;
    int placed = 0;
    for (int gx = 0; gx < side && placed < instances; ++gx) {
        for (int gz = 0; gz < side && placed < instances; ++gz) {
            auto mesh = sharedMesh;
            if (uniqueMeshes) {
                mesh = std::make_shared<black::MeshData>(*sharedMesh);
            }
            black::MeshInstance instance{mesh};
            instance.world.at(3, 0) = offset + static_cast<float>(gx) * spacing;
            instance.world.at(3, 2) = offset + static_cast<float>(gz) * spacing;
            const auto handle = scene.Add(instance);
            if (!handle) return false;
            if (placed == 0 && firstEntity) *firstEntity = handle;
            ++placed;
        }
    }
    return true;
}

bool CreateBlackMeshGridScene(black::Scene& scene, int resolution,
                                black::EntityHandle& entity, bool enableLod = true) {
    if (resolution < 8 || resolution > 2300) return false;
    const std::uint64_t vertexCount = static_cast<std::uint64_t>(resolution) * resolution;
    const std::uint64_t cellCount = static_cast<std::uint64_t>(resolution - 1) *
                                    static_cast<std::uint64_t>(resolution - 1);
    if (vertexCount > UINT32_MAX || cellCount * 6u > UINT32_MAX) return false;

    try {
        auto mesh = std::make_shared<black::MeshData>();
        mesh->vertices.reserve(static_cast<std::size_t>(vertexCount));
        mesh->indices.reserve(static_cast<std::size_t>(cellCount * 6u));
        constexpr float extent = 80.0f;
        for (int z = 0; z < resolution; ++z) {
            const float fz = (static_cast<float>(z) / static_cast<float>(resolution - 1) - 0.5f) * extent;
            for (int x = 0; x < resolution; ++x) {
                const float fx = (static_cast<float>(x) / static_cast<float>(resolution - 1) - 0.5f) * extent;
                const float height =
                    0.65f * std::sin(fx * 0.12f) * std::cos(fz * 0.09f) +
                    0.22f * std::sin((fx + fz) * 0.31f) +
                    0.08f * std::cos((fx - fz) * 0.53f);
                const float blend = std::clamp(height * 0.5f + 0.5f, 0.0f, 1.0f);
                mesh->vertices.push_back({
                    {fx, height, fz},
                    {0.08f + blend * 0.18f, 0.24f + blend * 0.48f, 0.12f + blend * 0.22f}
                });
            }
        }
        for (int z = 0; z + 1 < resolution; ++z) {
            for (int x = 0; x + 1 < resolution; ++x) {
                const std::uint32_t a = static_cast<std::uint32_t>(z * resolution + x);
                const std::uint32_t b = a + 1u;
                const std::uint32_t c = a + static_cast<std::uint32_t>(resolution);
                const std::uint32_t d = c + 1u;
                // Consistent upward winding for the X/Z terrain surface.
                mesh->indices.insert(mesh->indices.end(), {a, c, b, b, c, d});
            }
        }
        entity = scene.Add(black::MeshInstance{mesh});
        return entity && (!enableLod || scene.SetBlackMeshLodEnabled(entity, true));
    } catch (const std::bad_alloc&) {
        return false;
    }
}

double Percentile(std::vector<double>& samples, double fraction) {
    if (samples.empty()) return 0.0;
    std::sort(samples.begin(), samples.end());
    const std::size_t index = static_cast<std::size_t>(fraction * static_cast<double>(samples.size() - 1));
    return samples[index];
}

} // namespace

int main() {
    LARGE_INTEGER qpcFreq{}, qpcStart{}, qpcInitDone{};
    QueryPerformanceFrequency(&qpcFreq);
    QueryPerformanceCounter(&qpcStart);

    const std::string backendEnv = black::EnvAnsi("BLACK_ENGINE_BACKEND");
    const char* backendName = backendEnv.empty() ? "d3d12" : backendEnv.c_str();
    const std::string gpuHint = black::EnvAnsi("BLACK_ENGINE_GPU");
    constexpr UINT kWidth = 1280;
    constexpr UINT kHeight = 720;
    int warmupFrames = 120;
    int measuredFrames = 600;
    if (const std::string requested = black::EnvAnsi("BLACK_ENGINE_BENCH_WARMUP"); !requested.empty()) {
        warmupFrames = std::clamp(std::atoi(requested.c_str()), 1, 10000);
    }
    if (const std::string requested = black::EnvAnsi("BLACK_ENGINE_BENCH_FRAMES"); !requested.empty()) {
        measuredFrames = std::clamp(std::atoi(requested.c_str()), 1, 100000);
    }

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

    if (const std::string mode = black::EnvAnsi("BLACK_ENGINE_BENCH_MODE"); mode == "upload") {
        black::rhi::DeviceDesc desc;
        desc.nativeWindow = hwnd;
        desc.surfaceWidth = surfaceW;
        desc.surfaceHeight = surfaceH;
        desc.gpuHint = gpuHint.empty() ? nullptr : gpuHint.c_str();
        desc.vsync = false;
        std::string error;
        auto device = black::rhi::CreateDevice(api, desc, error);
        if (!device) {
            std::fprintf(stderr, "upload benchmark device init failed: %s\n", error.c_str());
            return 2;
        }
        int iterations = 1000;
        if (const std::string requested = black::EnvAnsi("BLACK_ENGINE_BENCH_UPLOADS"); !requested.empty()) {
            iterations = std::atoi(requested.c_str());
            if (iterations < 1) iterations = 1;
        }
        std::uint64_t bytes = 4096;
        if (const std::string requested = black::EnvAnsi("BLACK_ENGINE_BENCH_UPLOAD_BYTES"); !requested.empty()) {
            const auto parsed = std::strtoull(requested.c_str(), nullptr, 10);
            if (parsed) bytes = parsed;
        }
        const std::string residencyEnv = black::EnvAnsi("BLACK_ENGINE_BENCH_RESIDENCY");
        const std::string residency = residencyEnv.empty() ? "host-visible" : residencyEnv;
        if (residency != "host-visible" && residency != "device-local") {
            std::fprintf(stderr, "BLACK_ENGINE_BENCH_RESIDENCY must be host-visible or device-local\n");
            return 2;
        }
        const bool deviceLocal = residency == "device-local";
        if (deviceLocal && std::string_view(backendName) != "d3d12" &&
            std::string_view(backendName) != "vulkan") {
            std::fprintf(stderr, "DeviceLocal staging is implemented on d3d12 and vulkan only (open tasks 4.1); "
                                 "refusing to time a silent host-visible downgrade on %s\n", backendName);
            return 2;
        }
        std::vector<std::uint8_t> payload(static_cast<std::size_t>(bytes), 0x5a);
        char timestamp[32]{};
        std::time_t now = std::time(nullptr);
        struct tm local{};
        localtime_s(&local, &now);
        std::strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S", &local);
        black::rhi::BufferDesc bufferDesc;
        bufferDesc.sizeBytes = bytes;
        bufferDesc.usage = static_cast<std::uint16_t>(black::rhi::BufferUsage::Vertex) |
                           static_cast<std::uint16_t>(black::rhi::BufferUsage::CopyDestination);
        bufferDesc.residency = deviceLocal ? black::rhi::MemoryResidency::DeviceLocal
                                           : black::rhi::MemoryResidency::HostVisible;
        bufferDesc.initialData = payload.data();
        const auto start = std::chrono::steady_clock::now();
        double totalMs = 0.0;
        if (!deviceLocal) {
            // HostVisible methodology unchanged from the archived experiment
            // rows: create+destroy per iteration, no submit in the loop.
            for (int i = 0; i < iterations; ++i) {
                const auto buffer = device->CreateBuffer(bufferDesc);
                if (!buffer) {
                    std::fprintf(stderr, "upload benchmark CreateBuffer failed at %d: %s\n",
                                 i, device->LastError().c_str());
                    return 2;
                }
                device->Destroy(buffer);
            }
        } else {
            // 4.1 batched path: create all, then the copies ride ONE command
            // list (BeginCommandList records them ahead of any draw), one
            // submit, one fence wait. The timed unit is the whole batch.
            std::vector<black::rhi::BufferHandle> buffers;
            buffers.reserve(static_cast<size_t>(iterations));
            for (int i = 0; i < iterations; ++i) {
                const auto buffer = device->CreateBuffer(bufferDesc);
                if (!buffer) {
                    std::fprintf(stderr, "upload benchmark CreateBuffer failed at %d: %s\n",
                                 i, device->LastError().c_str());
                    return 2;
                }
                buffers.push_back(buffer);
            }
            const auto list = device->BeginCommandList();
            if (!list) {
                std::fprintf(stderr, "upload benchmark encode failed: %s\n", device->LastError().c_str());
                return 2;
            }
            device->EndCommandList(list);
            const std::uint64_t fence = device->Submit(list);
            if (!fence || !device->WaitForValue(fence)) {
                std::fprintf(stderr, "upload benchmark submit failed: %s\n", device->LastError().c_str());
                return 2;
            }
            for (const auto buffer : buffers) device->Destroy(buffer);
        }
        const auto end = std::chrono::steady_clock::now();
        totalMs = std::chrono::duration<double, std::milli>(end - start).count();
        std::printf("{\"type\":\"upload-bench\",\"backend\":\"%s\","
                    "\"residency\":\"%s\",\"uploadMode\":\"%s\",\"bytesPerUpload\":%llu,"
                    "\"iterations\":%d,\"totalMs\":%.3f,\"usPerUpload\":%.3f,"
                    "\"timestamp\":\"%s\"}\n",
                    backendName,
                    deviceLocal ? "device-local" : "host-visible",
                    deviceLocal ? "batched-ring" : "per-create",
                    static_cast<unsigned long long>(bytes), iterations, totalMs,
                    totalMs * 1000.0 / iterations, timestamp);
        return 0;
    }

    black::Renderer renderer;
    if (!gpuHint.empty()) renderer.SetGpuHint(gpuHint.c_str());
    renderer.SetVsync(false); // measure the engine, not the compositor cadence
    if (!renderer.Initialize(hwnd, surfaceW, surfaceH, api)) {
        std::fprintf(stderr, "renderer init failed: %s\n", renderer.LastError().c_str());
        return 2;
    }
    QueryPerformanceCounter(&qpcInitDone);
    const double coldInitMs = static_cast<double>(qpcInitDone.QuadPart - qpcStart.QuadPart) * 1000.0 /
                              static_cast<double>(qpcFreq.QuadPart);
    double binaryMiB = 0.0;
    {
        wchar_t exePath[MAX_PATH]{};
        if (GetModuleFileNameW(nullptr, exePath, MAX_PATH)) {
            WIN32_FILE_ATTRIBUTE_DATA fad{};
            if (GetFileAttributesExW(exePath, GetFileExInfoStandard, &fad)) {
                const std::uint64_t bytes = (static_cast<std::uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
                binaryMiB = static_cast<double>(bytes) / 1048576.0;
            }
        }
    }
    int instances = 2;
    char label[64] = "baseline";
    if (const std::string requested = black::EnvAnsi("BLACK_ENGINE_BENCH_LABEL"); !requested.empty()) {
        std::snprintf(label, sizeof(label), "%.63s", requested.c_str());
    }
    if (const std::string requested = black::EnvAnsi("BLACK_ENGINE_BENCH_INSTANCES"); !requested.empty()) {
        instances = std::atoi(requested.c_str());
        if (instances < 1) instances = 1;
    }
    const std::string workloadEnv = black::EnvAnsi("BLACK_ENGINE_BENCH_WORKLOAD");
    const std::string workload = workloadEnv.empty() ? "shared-static" : workloadEnv;
    const bool atlasMeshWorkload = workload == "black-mesh-grid";
    const bool worldMeshMotionWorkload = workload == "world-mesh-moving";
    const bool worldMeshRebuildWorkload = workload == "world-mesh-rebuild";
    const bool blackMeshWorkload = atlasMeshWorkload || worldMeshMotionWorkload || worldMeshRebuildWorkload;
    const bool verbose = black::EnvAnsi("BLACK_ENGINE_BENCH_VERBOSE") == "1";
    const bool mutation = workload == "transform-mutation";
    const bool uniqueMeshes = workload == "unique-static" || workload == "unique-mutation" ||
                              workload == "structural-churn-unique" || workload == "mesh-replacement-unique";
    const bool uniqueMutation = workload == "unique-mutation";
    const bool structuralChurn = workload == "structural-churn-shared" ||
                                 workload == "structural-churn-unique";
    const bool meshReplacement = workload == "mesh-replacement-shared" ||
                                 workload == "mesh-replacement-unique" || worldMeshRebuildWorkload;
    const bool needsMovable = mutation || uniqueMutation || structuralChurn || meshReplacement ||
                              worldMeshMotionWorkload;
    if (workload != "shared-static" && workload != "transform-mutation" &&
        workload != "unique-static" && workload != "unique-mutation" &&
        !structuralChurn && !meshReplacement && !blackMeshWorkload) {
        std::fprintf(stderr, "BLACK_ENGINE_BENCH_WORKLOAD must be shared-static, transform-mutation, unique-static, unique-mutation, structural-churn-shared/unique, mesh-replacement-shared/unique, black-mesh-grid, world-mesh-moving, or world-mesh-rebuild\n");
        return 2;
    }
    black::Scene scene;
    black::EntityHandle movable;
    struct MovingMesh { black::EntityHandle handle; black::math::Mat4 home; };
    std::vector<MovingMesh> movingMeshes;
    float motionScale = 1.0f;
    int meshResolution = 0;
    if (blackMeshWorkload) {
        if (!worldMeshMotionWorkload || black::EnvAnsi("BLACK_ENGINE_BENCH_INSTANCES").empty()) instances = 1;
        const std::string requestedResolution = black::EnvAnsi("BLACK_ENGINE_BENCH_MESH_RESOLUTION");
        meshResolution = requestedResolution.empty() ? 128 : std::atoi(requestedResolution.c_str());
        meshResolution = std::clamp(meshResolution, 8, 2300);
        // Keep total vertices bounded. Each moving tile owns its own mesh.
        if (instances > 64 || static_cast<std::uint64_t>(instances) * meshResolution * meshResolution > 2300ull * 2300ull) {
            std::fprintf(stderr, "Black-Mesh grid instance/vertex limit exceeded\n");
            return 2;
        }
        const int side = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(instances))));
        motionScale = 1.0f / static_cast<float>(side);
        for (int i = 0; i < instances; ++i) {
            black::EntityHandle handle;
            if (!CreateBlackMeshGridScene(scene, meshResolution, handle, atlasMeshWorkload)) {
                std::fprintf(stderr, "Black-Mesh grid scene rejected at resolution %d\n", meshResolution);
                return 2;
            }
            if (i == 0) movable = handle;
            if (!worldMeshMotionWorkload) continue;
            black::math::Mat4 home{};
            if (!scene.GetTransform(handle, home)) return 2;
            if (instances > 1) {
                home.at(0, 0) = motionScale;
                home.at(1, 1) = motionScale;
                home.at(2, 2) = motionScale;
                const float center = (static_cast<float>(side) - 1.0f) * 0.5f;
                const float spacing = 82.0f * motionScale;
                home.at(3, 0) = (static_cast<float>(i % side) - center) * spacing;
                home.at(3, 2) = (static_cast<float>(i / side) - center) * spacing;
                if (!scene.UpdateTransform(handle, home)) return 2;
            }
            movingMeshes.push_back({handle, home});
        }
    } else if (!CreateGridScene(scene, instances, uniqueMeshes,
                                needsMovable ? &movable : nullptr)) {
        std::fprintf(stderr, "scene rejected\n");
        return 2;
    }
    std::shared_ptr<const black::MeshData> replacementA;
    std::shared_ptr<black::MeshData> replacementBMutable;
    std::shared_ptr<const black::MeshData> replacementB;
    if (meshReplacement || structuralChurn) {
        const auto initialMesh = scene.GetMesh(movable);
        if (!initialMesh) {
            std::fprintf(stderr, "structural workload initial entity missing\n");
            return 2;
        }
        replacementA = initialMesh;
        if (uniqueMeshes) replacementA = std::make_shared<black::MeshData>(*initialMesh);
        replacementBMutable = std::make_shared<black::MeshData>(*initialMesh);
        replacementB = replacementBMutable;
    }
    if (meshReplacement) {
        // Different vertices but identical topology; construction is excluded
        // from the measured loop so this workload isolates mesh-cache changes.
        replacementBMutable->vertices[0].color[0] = 0.75f;
    }
    unsigned motionFrame = 0;
    unsigned replacementFrame = 0;
    const auto updateWorldMeshMotion = [&]() {
        const float phase = static_cast<float>(motionFrame++) * 0.17f;
        for (std::size_t i = 0; i < movingMeshes.size(); ++i) {
            const auto& mesh = movingMeshes[i];
            auto moved = mesh.home;
            const float objectPhase = phase + static_cast<float>(i) * 0.31f;
            moved.at(3, 0) += 0.35f * motionScale * std::sin(objectPhase);
            moved.at(3, 2) += 0.20f * motionScale * std::cos(objectPhase);
            black::math::Mat4 previous{};
            if (!scene.GetTransform(mesh.handle, previous) || previous.values == moved.values ||
                !scene.UpdateTransform(mesh.handle, moved)) return false;
        }
        return movingMeshes.size() == static_cast<std::size_t>(instances);
    };
    const auto updateWorldMeshReplacement = [&]() {
        black::math::Mat4 currentWorld{};
        if (!scene.GetTransform(movable, currentWorld)) return false;
        black::MeshInstance changed{};
        changed.world = currentWorld;
        changed.mesh = (replacementFrame++ & 1u) ? replacementA : replacementB;
        return scene.Update(movable, std::move(changed));
    };
    black::Camera camera;
    black::math::Vec3 eye{0.0f, 2.0f, instances > 2 ? 8.0f + static_cast<float>(instances) * 0.1f : 4.0f};
    const std::string requestedMeshCamera = blackMeshWorkload
        ? black::EnvAnsi("BLACK_ENGINE_BENCH_MESH_CAMERA") : "";
    const std::string blackMeshCameraMode = !blackMeshWorkload ? "none"
        : (requestedMeshCamera == "far" ? "far" : "near");
    float farPlane = 100.0f;
    if (blackMeshWorkload) {
        const float distance = blackMeshCameraMode == "far" ? 320.0f : 85.0f;
        eye = {0.0f, distance * 0.38f, distance};
        renderer.SetView(black::math::LookAtRH(eye, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
        farPlane = 1000.0f;
    } else {
        camera.position = eye;
        renderer.SetView(camera.View());
    }
    renderer.SetProjection(black::math::PerspectiveFovRH(1.0471975512f,
        surfaceH ? static_cast<float>(surfaceW) / static_cast<float>(surfaceH) : 1.0f, 0.1f, farPlane));

    const std::string adapter = AdapterNameUtf8(renderer.Diagnostics().adapterName);

    if (verbose) std::fprintf(stderr, "[bench] renderer initialized; starting warmup\\n");
    // Warmup: shader/PSO creation, atlas construction, swap chain acquisition,
    // and retirement settling. Preserve the first frame separately because it
    // includes the cold Black-Mesh atlas build for this workload.
    double firstFrameMs = 0.0;
    for (int frame = 0; frame < warmupFrames; ++frame) {
        if (verbose) std::fprintf(stderr, "[bench] warmup frame %d start\\n", frame);
        if (worldMeshMotionWorkload && !updateWorldMeshMotion()) {
            std::fprintf(stderr, "world-mesh motion update failed during warmup\\n");
            return 2;
        }
        if (worldMeshRebuildWorkload && !updateWorldMeshReplacement()) {
            std::fprintf(stderr, "world-mesh replacement update failed during warmup\\n");
            return 2;
        }
        const auto firstFrameStart = std::chrono::steady_clock::now();
        if (!renderer.Render(scene)) {
            std::fprintf(stderr, "render failed during warmup: %s\n", renderer.LastError().c_str());
            return 2;
        }
        if (frame == 0) {
            firstFrameMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - firstFrameStart).count();
        }
        if (verbose) std::fprintf(stderr, "[bench] warmup frame %d complete\\n", frame);
    }
    if (verbose) std::fprintf(stderr, "[bench] warmup complete; draining GPU\\n");

    // Path counters are cumulative in RendererDiagnostics. Keep a separate
    // warmup boundary so the A/B validator cannot mistake earlier setup work
    // for activity in the measured frames.
    const auto measuredStartDiagnostics = renderer.Diagnostics();
    const auto measuredStartTransformRevision = scene.TransformRevision();

    // Capture memory and CPU counters after setup/warmup so steady-state
    // changes are separated from device and scene initialization.
    const auto processBefore = black::QueryProcessDiagnostics();
    const std::uint64_t cpuBefore100ns = ProcessCpu100ns();
    std::uint64_t privatePeak = processBefore.ramPrivateBytes;
    std::uint64_t workingSetPeak = processBefore.ramWorkingSetBytes;
    double gpuPercentSum = 0.0;
    std::uint64_t gpuSamples = 0;
    bool gpuCountersAvailable = processBefore.gpuCountersAvailable;
    double gpuDedicatedPeakMiB = static_cast<double>(processBefore.gpuDedicatedBytes) / 1048576.0;
    // Measured run: CPU wall time around the render call, GPU/RAM sampled
    // once per second (the PDH contract).
    std::vector<FrameSample> samples;
    // Nested compute/draw scopes share a submission serial with Frame. Keep
    // only Frame scope so those samples cannot be mistaken for frame time.
    std::vector<black::rhi::GpuTimestampResult> gpuTimestampResults;
    std::vector<double> gpuFrameTimes;
    samples.reserve(static_cast<std::size_t>(measuredFrames));
    gpuTimestampResults.reserve(static_cast<std::size_t>(measuredFrames) + 8);
    gpuFrameTimes.reserve(static_cast<std::size_t>(measuredFrames));
    const std::uint64_t warmupEndSerial = renderer.Diagnostics().lastSubmittedSerial;
    bool gpuTimingAvailable = false;
    const auto runStart = std::chrono::steady_clock::now();
    auto lastSample = runStart;
    for (int frame = 0; frame < measuredFrames; ++frame) {
        const auto frameStart = std::chrono::steady_clock::now();
        // Isolate ordinary rendering from explicit scene reconciliation cost.
        if (worldMeshMotionWorkload) {
            if (!updateWorldMeshMotion()) {
                std::fprintf(stderr, "world-mesh motion update failed\\n");
                return 2;
            }
        } else if (worldMeshRebuildWorkload) {
            if (!updateWorldMeshReplacement()) {
                std::fprintf(stderr, "world-mesh replacement update failed\\n");
                return 2;
            }
        } else if (mutation) {
            black::math::Mat4 moved{};
            if (!scene.GetTransform(movable, moved)) {
                std::fprintf(stderr, "transform workload lost its entity handle\n");
                return 2;
            }
            moved.at(3, 0) += 0.002f;
            if (moved.at(3, 0) > 1.0f) moved.at(3, 0) = -1.0f;
            if (!scene.UpdateTransform(movable, moved)) {
                std::fprintf(stderr, "transform workload update failed\n");
                return 2;
            }
        } else if (structuralChurn) {
            black::math::Mat4 retainedWorld{};
            if (!scene.GetTransform(movable, retainedWorld)) {
                std::fprintf(stderr, "structural churn lost its entity handle\n");
                return 2;
            }
            if (!scene.Remove(movable)) {
                std::fprintf(stderr, "structural churn remove failed\n");
                return 2;
            }
            // Shared churn keeps the same owner as the other entities. Unique
            // churn alternates between two prebuilt owners so each operation
            // changes one cache owner without timing mesh construction.
            const auto churnMesh = uniqueMeshes && (frame & 1) ? replacementB : replacementA;
            black::MeshInstance recycled{churnMesh};
            recycled.world = retainedWorld;
            movable = scene.Add(std::move(recycled));
            if (!movable) {
                std::fprintf(stderr, "structural churn add failed\n");
                return 2;
            }
        } else if (meshReplacement) {
            black::math::Mat4 currentWorld{};
            if (!scene.GetTransform(movable, currentWorld)) {
                std::fprintf(stderr, "mesh replacement lost its entity handle\n");
                return 2;
            }
            black::MeshInstance changed{};
            changed.world = currentWorld;
            changed.mesh = (frame & 1) ? replacementA : replacementB;
            if (!scene.Update(movable, std::move(changed))) {
                std::fprintf(stderr, "mesh replacement update failed\n");
                return 2;
            }
        }
        const auto start = std::chrono::steady_clock::now();
        if (!renderer.Render(scene)) {
            std::fprintf(stderr, "render failed at frame %d: %s\n", frame, renderer.LastError().c_str());
            return 2;
        }
        const auto end = std::chrono::steady_clock::now();
        FrameSample sample;
        sample.cpuFrameMs = std::chrono::duration<double, std::milli>(end - start).count();
        sample.totalFrameMs = std::chrono::duration<double, std::milli>(end - frameStart).count();
        const auto frameDiagnostics = renderer.Diagnostics();
        sample.gpuTimingAvailable = frameDiagnostics.gpuTimingAvailable;
        sample.gpuFrameMs = static_cast<double>(frameDiagnostics.gpuTimeNanoseconds) / 1000000.0;
        gpuTimingAvailable = gpuTimingAvailable || frameDiagnostics.gpuTimingAvailable;
        for (std::uint32_t gpuIndex = 0; gpuIndex < frameDiagnostics.gpuTimestampCount; ++gpuIndex) {
            const auto& result = frameDiagnostics.gpuTimestampResults[gpuIndex];
            if (result.scope == black::rhi::GpuTimestampScope::Frame)
                gpuTimestampResults.push_back(result);
        }
        sample.ramPrivateMiB = samples.empty()
            ? static_cast<double>(processBefore.ramPrivateBytes) / 1048576.0
            : samples.back().ramPrivateMiB;
        sample.ramWorkingSetMiB = samples.empty()
            ? static_cast<double>(processBefore.ramWorkingSetBytes) / 1048576.0
            : samples.back().ramWorkingSetMiB;
        sample.vramMiB = static_cast<double>(processBefore.gpuDedicatedBytes) / 1048576.0;
        sample.gpuCountersAvailable = processBefore.gpuCountersAvailable;
        if (end - lastSample >= std::chrono::seconds(1)) {
            const auto diagnostics = black::QueryProcessDiagnostics();
            sample.gpuPercent = diagnostics.gpuUtilizationPercent;
            sample.vramMiB = static_cast<double>(diagnostics.gpuDedicatedBytes) / 1048576.0;
            sample.ramPrivateMiB = static_cast<double>(diagnostics.ramPrivateBytes) / 1048576.0;
            sample.ramWorkingSetMiB = static_cast<double>(diagnostics.ramWorkingSetBytes) / 1048576.0;
            sample.gpuCountersAvailable = diagnostics.gpuCountersAvailable;
            privatePeak = std::max(privatePeak, diagnostics.ramPrivateBytes);
            workingSetPeak = std::max(workingSetPeak, diagnostics.ramWorkingSetBytes);
            gpuDedicatedPeakMiB = std::max(gpuDedicatedPeakMiB, sample.vramMiB);
            gpuPercentSum += sample.gpuPercent;
            ++gpuSamples;
            gpuCountersAvailable = gpuCountersAvailable && diagnostics.gpuCountersAvailable;
            lastSample = end;
        } else if (!samples.empty()) {
            sample.gpuPercent = samples.back().gpuPercent;
            sample.vramMiB = samples.back().vramMiB;
            sample.ramPrivateMiB = samples.back().ramPrivateMiB;
            sample.ramWorkingSetMiB = samples.back().ramWorkingSetMiB;
            sample.gpuCountersAvailable = samples.back().gpuCountersAvailable;
        }
        samples.push_back(sample);
    }
    const auto runEnd = std::chrono::steady_clock::now();
    const double wallSeconds = std::chrono::duration<double>(runEnd - runStart).count();
    // Snapshot measured-frame counters before the drain frames below.
    const auto rendererDiagnostics = renderer.Diagnostics();
    if (rendererDiagnostics.geometryRefitCount < measuredStartDiagnostics.geometryRefitCount ||
        rendererDiagnostics.geometryRebuildCount < measuredStartDiagnostics.geometryRebuildCount) {
        std::fprintf(stderr, "geometry path counters moved backwards during the measured run\\n");
        return 2;
    }
    const std::uint64_t measuredRefitCount =
        rendererDiagnostics.geometryRefitCount - measuredStartDiagnostics.geometryRefitCount;
    const std::uint64_t measuredRebuildCount =
        rendererDiagnostics.geometryRebuildCount - measuredStartDiagnostics.geometryRebuildCount;
    const std::uint64_t measuredTransformUpdates = scene.TransformRevision() - measuredStartTransformRevision;
    const std::uint64_t measuredEndSerial = rendererDiagnostics.lastSubmittedSerial;
    // Extra frames force in-flight slots to complete. They are outside the CPU
    // timing window and their timestamps are excluded by the serial boundary,
    // but ensure final measured frames enter the GPU sample set. WARP can need
    // more than the two slots used by hardware backends to retire a sample.
    for (int drain = 0; drain < 8 && gpuTimingAvailable; ++drain) {
        if (!renderer.Render(scene)) {
            std::fprintf(stderr, "GPU timestamp drain failed: %s\\n", renderer.LastError().c_str());
            return 2;
        }
        const auto drainDiagnostics = renderer.Diagnostics();
        for (std::uint32_t i = 0; i < drainDiagnostics.gpuTimestampCount; ++i) {
            const auto& result = drainDiagnostics.gpuTimestampResults[i];
            if (result.scope == black::rhi::GpuTimestampScope::Frame)
                gpuTimestampResults.push_back(result);
        }
    }
    if (gpuTimingAvailable) {
        std::sort(gpuTimestampResults.begin(), gpuTimestampResults.end(),
            [](const auto& a, const auto& b) { return a.submissionSerial < b.submissionSerial; });
        gpuTimestampResults.erase(std::remove_if(gpuTimestampResults.begin(), gpuTimestampResults.end(),
            [&](const auto& result) {
                return result.submissionSerial <= warmupEndSerial ||
                       result.submissionSerial > measuredEndSerial;
            }), gpuTimestampResults.end());
        for (std::size_t i = 1; i < gpuTimestampResults.size(); ++i) {
            if (gpuTimestampResults[i - 1].submissionSerial == gpuTimestampResults[i].submissionSerial) {
                std::fprintf(stderr, "GPU timestamp sample mismatch: duplicate frame serial %llu\\n",
                    static_cast<unsigned long long>(gpuTimestampResults[i].submissionSerial));
                return 3;
            }
        }
        for (const auto& result : gpuTimestampResults)
            gpuFrameTimes.push_back(static_cast<double>(result.durationNanoseconds) / 1000000.0);
    }
    if (gpuTimingAvailable && gpuFrameTimes.size() != static_cast<std::size_t>(measuredFrames)) {
        std::fprintf(stderr, "GPU timestamp sample mismatch: expected %d measured frames, collected %zu\\n",
                     measuredFrames, gpuFrameTimes.size());
        return 3;
    }
    const auto processAfter = black::QueryProcessDiagnostics();
    const std::uint64_t cpuAfter100ns = ProcessCpu100ns();
    const double cpuCoresUsed = wallSeconds > 0.0
        ? static_cast<double>(cpuAfter100ns - cpuBefore100ns) / 10000000.0 / wallSeconds
        : 0.0;
    const double cpuPercent = cpuCoresUsed * 100.0 / static_cast<double>(std::max(1u, std::thread::hardware_concurrency()));
    privatePeak = std::max(privatePeak, processAfter.ramPrivateBytes);
    workingSetPeak = std::max(workingSetPeak, processAfter.ramWorkingSetBytes);
    gpuDedicatedPeakMiB = std::max(gpuDedicatedPeakMiB,
        static_cast<double>(processAfter.gpuDedicatedBytes) / 1048576.0);
    gpuCountersAvailable = gpuCountersAvailable && processAfter.gpuCountersAvailable;

    std::vector<double> frameTimes;
    std::vector<double> totalFrameTimes;
    frameTimes.reserve(samples.size());
    totalFrameTimes.reserve(samples.size());
    for (const auto& sample : samples) {
        frameTimes.push_back(sample.cpuFrameMs);
        totalFrameTimes.push_back(sample.totalFrameMs);
    }
    const double p50 = Percentile(frameTimes, 0.50);
    const double p95 = Percentile(frameTimes, 0.95);
    const double p99 = Percentile(frameTimes, 0.99);
    const double totalP50 = Percentile(totalFrameTimes, 0.50);
    const double totalP95 = Percentile(totalFrameTimes, 0.95);
    const double totalP99 = Percentile(totalFrameTimes, 0.99);
    const double gpuTimeP50 = Percentile(gpuFrameTimes, 0.50);
    const double gpuTimeP95 = Percentile(gpuFrameTimes, 0.95);
    const double gpuTimeP99 = Percentile(gpuFrameTimes, 0.99);
    const double gpuPercentAvg = gpuSamples
        ? gpuPercentSum / static_cast<double>(gpuSamples) : 0.0;
    const double privateMiB = static_cast<double>(processAfter.ramPrivateBytes) / 1048576.0;
    const double workingSetMiB = static_cast<double>(processAfter.ramWorkingSetBytes) / 1048576.0;
    const double privateDeltaMiB = (static_cast<double>(processAfter.ramPrivateBytes) -
                                    static_cast<double>(processBefore.ramPrivateBytes)) / 1048576.0;
    const double workingSetDeltaMiB = (static_cast<double>(processAfter.ramWorkingSetBytes) -
                                       static_cast<double>(processBefore.ramWorkingSetBytes)) / 1048576.0;
    const double privatePeakMiB = static_cast<double>(privatePeak) / 1048576.0;
    const double workingSetPeakMiB = static_cast<double>(workingSetPeak) / 1048576.0;
    const std::uint64_t blackMeshSourceTriangles = rendererDiagnostics.blackMeshLodSourceTriangles;
    const std::uint64_t blackMeshSelectedTriangles = rendererDiagnostics.blackMeshLodSelectedTriangles;
    const double blackMeshTriangleReductionPercent = blackMeshSourceTriangles
        ? (1.0 - static_cast<double>(blackMeshSelectedTriangles) /
                    static_cast<double>(blackMeshSourceTriangles)) * 100.0
        : 0.0;

    char timestamp[32]{};
    std::time_t now = std::time(nullptr);
    struct tm local{};
    localtime_s(&local, &now);
    std::strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S", &local);

    // One JSON record per line — grep-able, committed as the baseline.
    std::printf("{\"type\":\"bench\",\"backend\":\"%s\",\"gpuHint\":\"%s\",\"adapter\":\"%s\","
                "\"surface\":\"%ux%u\",\"vsync\":false,\"workload\":\"%s\",\"instances\":%d,\"opt\":\"%s\","
                "\"warmupFrames\":%d,\"measuredFrames\":%zu,\"coldInitMs\":%.2f,\"firstFrameMs\":%.2f,\"binaryMiB\":%.2f,"
                "\"cpuRenderMs\":{\"p50\":%.3f,\"p95\":%.3f,\"p99\":%.3f},"
                "\"cpuTotalMs\":{\"p50\":%.3f,\"p95\":%.3f,\"p99\":%.3f},"
                "\"fpsEquivalent\":%.1f,\"wallSeconds\":%.2f,\"processCpuCores\":%.3f,\"processCpuPercent\":%.2f,"
                "\"gpuCountersAvailable\":%s,\"gpuPercentAvg\":%.1f,\"vramPeakMiB\":%.1f,"
                "\"dxgiVramBudgetMiB\":%.1f,\"dxgiVramUsageMiB\":%.1f,\"vramPressureWarning\":%s,"
                "\"ramPrivateMiB\":%.1f,\"ramPrivateDeltaMiB\":%.1f,\"ramPrivatePeakMiB\":%.1f,"
                "\"ramWorkingSetMiB\":%.1f,\"ramWorkingSetDeltaMiB\":%.1f,\"ramWorkingSetPeakMiB\":%.1f,"
                "\"rendererFrameSerial\":%llu,\"lastFrameDirectDrawCalls\":%u,"
                "\"lastFrameInstancedDrawCalls\":%u,\"lastFrameInstancesSubmitted\":%llu,"
                "\"lastFrameBufferUpdateBytes\":%llu,\"totalSceneReconciliations\":%u,"
                "\"totalTransformRefreshes\":%u,\"lastFrameArenaUsedBytes\":%llu,"
                "\"frameArenaCapacityBytes\":%llu,\"frameArenaHighWaterBytes\":%llu,"
                "\"transientTextureSlots\":%u,\"transientTexturePerSlotBytes\":%llu,"
                "\"transientTextureBytes\":%llu,\"transientTextureAlignmentBytes\":%llu,"
                "\"gpuTimestampScope\":\"Frame\",\"gpuTimestampAvailable\":%s,\"gpuTimestampSamples\":%zu,"
                "\"gpuFrameMs\":{\"p50\":%.3f,\"p95\":%.3f,\"p99\":%.3f},"
                "\"frameGraphEnabled\":%s,"
                "\"blackMesh\":%s,\"meshResolution\":%d,\"blackMeshCamera\":\"%s\","
                "\"blackMeshSourceTriangles\":%llu,\"blackMeshSelectedTriangles\":%llu,"
                "\"blackMeshTriangleReductionPercent\":%.2f,"
                "\"blackMeshAtlasClusters\":%u,\"blackMeshSelectedClusters\":%u,"
                "\"blackMeshAtlasBuilds\":%u,\"blackMeshAtlasTransformUpdates\":%u,"
                "\"path\":{\"gpuCullingEnabled\":%s,\"adaptiveDirect\":%s,\"sharedInstances\":%s,"
                "\"refitCount\":%llu,\"refitCountMeasured\":%llu,\"rebuildCount\":%llu,\"rebuildCountMeasured\":%llu,\"gpuCullingClusters\":%u,\"atlasBuilds\":%u,"
                "\"transformUpdatesMeasured\":%llu,\"cpuGpuSceneBuildMs\":%.3f},\"timestamp\":\"%s\"}\n",
                backendName, gpuHint.c_str(), adapter.c_str(), surfaceW, surfaceH,
                workload.c_str(), instances, label, warmupFrames, samples.size(), coldInitMs, firstFrameMs, binaryMiB,
                p50, p95, p99, totalP50, totalP95, totalP99,
                p50 > 0.0 ? 1000.0 / p50 : 0.0, wallSeconds, cpuCoresUsed,
                cpuPercent, gpuCountersAvailable ? "true" : "false", gpuPercentAvg,
                gpuDedicatedPeakMiB,
                static_cast<double>(processAfter.dxgiVramBudgetBytes) / 1048576.0,
                static_cast<double>(processAfter.dxgiVramUsageBytes) / 1048576.0,
                processAfter.vramPressureWarning ? "true" : "false",
                privateMiB, privateDeltaMiB, privatePeakMiB,
                workingSetMiB, workingSetDeltaMiB, workingSetPeakMiB,
                static_cast<unsigned long long>(rendererDiagnostics.frameSerial),
                rendererDiagnostics.directDrawCalls, rendererDiagnostics.instancedDrawCalls,
                static_cast<unsigned long long>(rendererDiagnostics.instancesSubmitted),
                static_cast<unsigned long long>(rendererDiagnostics.bufferUpdateBytes),
                rendererDiagnostics.sceneReconciliations, rendererDiagnostics.transformRefreshes,
                static_cast<unsigned long long>(rendererDiagnostics.frameArenaUsedBytes),
                static_cast<unsigned long long>(rendererDiagnostics.frameArenaCapacityBytes),
                static_cast<unsigned long long>(rendererDiagnostics.frameArenaHighWaterBytes),
                rendererDiagnostics.transientTextureSlots,
                static_cast<unsigned long long>(rendererDiagnostics.transientTexturePerSlotBytes),
                static_cast<unsigned long long>(rendererDiagnostics.transientTextureBytes),
                static_cast<unsigned long long>(rendererDiagnostics.transientTextureAlignmentBytes),
                gpuTimingAvailable ? "true" : "false", gpuFrameTimes.size(),
                gpuTimeP50, gpuTimeP95, gpuTimeP99,
                rendererDiagnostics.frameGraphEnabled ? "true" : "false",
                blackMeshWorkload ? "true" : "false", meshResolution, blackMeshCameraMode.c_str(),
                static_cast<unsigned long long>(blackMeshSourceTriangles),
                static_cast<unsigned long long>(blackMeshSelectedTriangles),
                blackMeshTriangleReductionPercent,
                rendererDiagnostics.blackMeshLodAtlasClusters,
                rendererDiagnostics.blackMeshLodSelectedClusters,
                rendererDiagnostics.blackMeshLodAtlasBuilds,
                rendererDiagnostics.blackMeshLodAtlasTransformUpdates,
                rendererDiagnostics.gpuCullingEnabled ? "true" : "false",
                rendererDiagnostics.adaptiveGeometryDirect ? "true" : "false",
                rendererDiagnostics.sharedInstanceGeometryActive ? "true" : "false",
                static_cast<unsigned long long>(rendererDiagnostics.geometryRefitCount),
                static_cast<unsigned long long>(measuredRefitCount),
                static_cast<unsigned long long>(rendererDiagnostics.geometryRebuildCount),
                static_cast<unsigned long long>(measuredRebuildCount),
                rendererDiagnostics.gpuCullingClusterCount,
                rendererDiagnostics.blackMeshLodAtlasBuilds,
                static_cast<unsigned long long>(measuredTransformUpdates),
                static_cast<double>(rendererDiagnostics.cpuGpuSceneBuildNanoseconds) / 1000000.0,
                timestamp);
    // Path evidence is emitted after the timed region. The CI A/B harness uses
    // this to reject a run that silently took a different submission path.
    std::fprintf(stderr,
        "[bench-path] gpuCullingEnabled=%d adaptiveDirect=%d sharedInstances=%d refitCount=%llu refitCountMeasured=%llu rebuildCount=%llu rebuildCountMeasured=%llu cpuGpuSceneBuildMs=%.3f\n",
        rendererDiagnostics.gpuCullingEnabled ? 1 : 0,
        rendererDiagnostics.adaptiveGeometryDirect ? 1 : 0,
        rendererDiagnostics.sharedInstanceGeometryActive ? 1 : 0,
        static_cast<unsigned long long>(rendererDiagnostics.geometryRefitCount),
        static_cast<unsigned long long>(measuredRefitCount),
        static_cast<unsigned long long>(rendererDiagnostics.geometryRebuildCount),
        static_cast<unsigned long long>(measuredRebuildCount),
        static_cast<double>(rendererDiagnostics.cpuGpuSceneBuildNanoseconds) / 1000000.0);
    return 0;
}
