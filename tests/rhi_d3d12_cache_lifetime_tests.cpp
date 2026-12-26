// BE-001: repeatedly load a serialized PSO library and destroy its device.
// A warm cache must actually hit; merely creating empty devices is not proof.
#include "rhi/rhi_d3d12.h"
#include "rhi_arena_regression.h"
#include <array>
#include <windows.h>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

using namespace black::rhi;
namespace fs = std::filesystem;

// GPU-07/GPU-12: the production ring policy is exercised at compile time with a
// tiny synthetic ring. No hardware reset, real workload or timing race is
// necessary to prove the completion predicate.
namespace {
using d3d12_detail::ChooseStaging;
using d3d12_detail::StagingChoice;
struct Span { std::uint64_t fence; };
constexpr std::array<Span, 0> kEmpty{};
constexpr std::array<Span, 2> kCompleted{{{4}, {5}}};
constexpr std::array<Span, 2> kQueued{{{4}, {0}}};
constexpr std::array<Span, 2> kInFlight{{{4}, {6}}};
static_assert(ChooseStaging(64, 32, 32, 5, kInFlight) == StagingChoice::Tail);
static_assert(ChooseStaging(64, 64, 16, 5, kEmpty) == StagingChoice::Wrap);
static_assert(ChooseStaging(64, 64, 16, 5, kCompleted) == StagingChoice::Wrap);
static_assert(ChooseStaging(64, 64, 16, 5, kQueued) == StagingChoice::Spill);
static_assert(ChooseStaging(64, 64, 16, 5, kInFlight) == StagingChoice::Spill);
static_assert(ChooseStaging(64, 64, 16, 6, kInFlight) == StagingChoice::Wrap);
static_assert(ChooseStaging(64, 0, 80, 5, kEmpty) == StagingChoice::Spill);
static_assert(ChooseStaging(64, 0, 16, UINT64_MAX, kEmpty) == StagingChoice::Refuse);
static_assert(ChooseStaging(64, 64, 16, UINT64_MAX, kCompleted) == StagingChoice::Refuse);
static_assert(ChooseStaging(64, 0, 0, 5, kEmpty) == StagingChoice::Refuse);
static_assert(ChooseStaging(64, 80, 16, 5, kEmpty) == StagingChoice::Refuse);
}

constexpr char kVertex[] = R"(
struct Input { float3 p : POSITION; float3 c : COLOR; };
struct Output { float4 p : SV_POSITION; float3 c : COLOR; };
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
Output VSMain(Input v) { Output o; o.p=mul(float4(v.p,1),worldViewProjection); o.c=v.c; return o; }
)";
constexpr char kPixel[] = R"(
struct Input { float4 p : SV_POSITION; float3 c : COLOR; };
float4 PSMain(Input v) : SV_TARGET { return float4(v.c,1); }
)";

// One ordinary ring-sized upload, two tiny records, and exact readback on
// each adapter. Queued work forces a spill; a proven fence permits reuse.
static bool VerifyStaging(IDevice& device) {
    constexpr std::size_t ringWords = (64u << 20) / sizeof(std::uint32_t);
    std::vector<std::uint32_t> payload(ringWords, 0x12345678u);
    payload.back() = 0x87654321u;
    const auto source = [&](const void* data, std::size_t bytes) {
        BufferDesc d{};
        d.sizeBytes = bytes;
        d.usage = static_cast<std::uint16_t>(BufferUsage::StorageReadOnly) |
                  static_cast<std::uint16_t>(BufferUsage::CopySource);
        d.residency = MemoryResidency::DeviceLocal;
        d.initialData = data;
        return device.CreateBuffer(d);
    };
    constexpr std::uint32_t spillWord = 0x11223344u, wrapWord = 0x55667788u;
    auto big = source(payload.data(), payload.size() * sizeof(payload[0]));
    auto spill = source(&spillWord, sizeof(spillWord));
    BufferDesc r{};
    r.sizeBytes = 3 * sizeof(std::uint32_t);
    r.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    r.residency = MemoryResidency::Readback;
    auto readback = device.CreateBuffer(r);
    if (!big || !spill || !readback) return false;
    auto cmd = device.BeginCommandList();
    if (!cmd || !device.TransitionBuffer(cmd, big, BufferState::CopySource) ||
        !device.TransitionBuffer(cmd, spill, BufferState::CopySource) ||
        !device.TransitionBuffer(cmd, readback, BufferState::CopyDestination) ||
        !device.CopyBuffer(cmd, big, 0, readback, 0, 4) ||
        !device.CopyBuffer(cmd, big, (ringWords - 1) * 4, readback, 4, 4) ||
        !device.CopyBuffer(cmd, spill, 0, readback, 8, 4) ||
        !device.TransitionBuffer(cmd, readback, BufferState::HostRead)) return false;
    device.EndCommandList(cmd);
    const auto fence = device.Submit(cmd);
    std::uint32_t result[3]{};
    if (!fence || !device.WaitForValue(fence) ||
        !device.ReadBuffer(readback, 0, result, sizeof(result)) ||
        result[0] != payload.front() || result[1] != payload.back() ||
        result[2] != spillWord) return false;

    auto wrapped = source(&wrapWord, sizeof(wrapWord));
    auto secondReadback = device.CreateBuffer(r);
    cmd = device.BeginCommandList();
    if (!wrapped || !secondReadback || !cmd ||
        !device.TransitionBuffer(cmd, wrapped, BufferState::CopySource) ||
        !device.TransitionBuffer(cmd, secondReadback, BufferState::CopyDestination) ||
        !device.CopyBuffer(cmd, wrapped, 0, secondReadback, 0, 4) ||
        !device.TransitionBuffer(cmd, secondReadback, BufferState::HostRead)) return false;
    device.EndCommandList(cmd);
    const auto secondFence = device.Submit(cmd);
    std::uint32_t actual = 0;
    if (!secondFence || !device.WaitForValue(secondFence) ||
        !device.ReadBuffer(secondReadback, 0, &actual, sizeof(actual)) ||
        actual != wrapWord) return false;
    device.Destroy(big); device.Destroy(spill); device.Destroy(readback);
    device.Destroy(wrapped); device.Destroy(secondReadback);
    return true;
}

// Bounded teardown proof: a handful of real bytes, a placed texture, and
// live mapped/retired resources. No swapchain, large fill or repeated draws.
static bool VerifyMixedTeardown(IDevice& device, bool abandonEncoder) {
    constexpr std::uint32_t expected = 0x1234abcd;
    BufferDesc upload{};
    upload.sizeBytes = sizeof(expected);
    upload.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    upload.residency = MemoryResidency::HostVisible;
    upload.persistentMap = true;
    upload.initialData = &expected;
    const auto mapped = device.CreateBuffer(upload);

    BufferDesc source{};
    source.sizeBytes = sizeof(expected);
    source.usage = static_cast<std::uint16_t>(BufferUsage::CopySource) |
                   static_cast<std::uint16_t>(BufferUsage::StorageReadOnly);
    source.residency = MemoryResidency::DeviceLocal;
    source.initialData = &expected;
    const auto gpu = device.CreateBuffer(source);
    BufferDesc destination{};
    destination.sizeBytes = 2 * sizeof(expected);
    destination.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    destination.residency = MemoryResidency::Readback;
    const auto readback = device.CreateBuffer(destination);

    TextureDesc td{};
    td.width = td.height = 4;
    td.format = TextureFormat::RGBA8_Unorm;
    td.usage = static_cast<std::uint16_t>(TextureUsage::RenderTarget);
    TextureMemoryRequirements req{};
    if (!mapped || !gpu || !readback ||
        !device.GetTextureMemoryRequirements(td, req) ||
        req.dedicatedAllocationRequired || !req.sizeBytes || !req.alignmentBytes)
        return false;
    const auto heap = device.CreateTextureHeap({req.sizeBytes, req.alignmentBytes, req.memoryTypeBits});
    const auto texture = device.CreatePlacedTexture(td, heap, 0);
    TextureDesc dd = td;
    dd.format = TextureFormat::Depth32_Float;
    dd.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const auto depth = device.CreateTexture(dd);
    if (!heap || !texture || !depth) return false;

    const auto abandoned = device.BeginCommandList();
    // First staged copy is already recorded; the second remains queued.
    // Abort must preserve both in original order without publishing a fence.
    constexpr std::uint32_t expectedLater = 0x5678ef01;
    source.initialData = &expectedLater;
    const auto later = device.CreateBuffer(source);
    const float clear[4]{0.25f,0.5f,0.75f,1.f};
    const auto before = device.LastSubmittedSerial();
    if (!abandoned || !later ||
        !device.TransitionBuffer(abandoned, gpu, BufferState::CopySource) ||
        !device.TransitionTexture(abandoned, texture, TextureState::ColorAttachment) ||
        !device.TransitionTexture(abandoned, depth, TextureState::DepthAttachment) ||
        !device.BeginTextureRenderPass(abandoned, texture, depth, clear) ||
        !device.AbortCommandList(abandoned) ||
        device.LastSubmittedSerial() != before || device.Submit(abandoned) != 0)
        return false;

    const auto command = device.BeginCommandList();
    if (!command || command == abandoned ||
        device.TransitionBuffer(abandoned, gpu, BufferState::CopySource) ||
        !device.TransitionBuffer(command, gpu, BufferState::CopySource) ||
        !device.TransitionBuffer(command, later, BufferState::CopySource) ||
        !device.TransitionBuffer(command, readback, BufferState::CopyDestination) ||
        !device.CopyBuffer(command, gpu, 0, readback, 0, sizeof(expected)) ||
        !device.CopyBuffer(command, later, 0, readback, sizeof(expected), sizeof(expected)) ||
        !device.TransitionBuffer(command, readback, BufferState::HostRead) ||
        !device.TransitionTexture(command, texture, TextureState::ColorAttachment) ||
        !device.TransitionTexture(command, depth, TextureState::DepthAttachment) ||
        !device.BeginTextureRenderPass(command, texture, depth, clear))
        return false;
    device.EndRenderPass(command);
    device.EndCommandList(command);
    const auto fence = device.Submit(command);
    std::uint32_t actual[2]{};
    if (!fence || device.Submit(command) != 0 || !device.WaitForValue(fence) ||
        !device.ReadBuffer(readback, 0, actual, sizeof(actual)) ||
        actual[0] != expected || actual[1] != expectedLater)
        return false;
    const auto closed = device.BeginCommandList();
    if (!closed || !device.TransitionBuffer(closed, readback, BufferState::CopyDestination))
        return false;
    device.EndCommandList(closed);
    if (device.BeginCommandList() || !device.AbortCommandList(closed) ||
        device.Submit(closed) != 0 || device.LastSubmittedSerial() != fence ||
        !device.ReadBuffer(readback, 0, actual, sizeof(actual)) ||
        actual[0] != expected || actual[1] != expectedLater)
        return false;
    device.Destroy(readback); // retired resource still owned by the device
    // Keep the persistent map, arena source, placed texture and heap live
    // through destructor. On selected cycles abandon an unsubmitted encoder.
    if (abandonEncoder && !device.BeginCommandList()) return false;
    return true;
}

int main(int argc, char** argv) {
    const bool warpOnly = argc == 2 && std::string(argv[1]) == "--warp-ordered-teardown-only";
    const bool orderedOnly = warpOnly || (argc == 2 && std::string(argv[1]) == "--ordered-teardown-only");
    const bool arenaOnly = argc == 2 && std::string(argv[1]) == "--arena-recovery-only";
    const bool stagingOnly = argc == 2 && std::string(argv[1]) == "--staging-only";
    if (argc != 1 && !orderedOnly && !arenaOnly && !stagingOnly) return 1;
    std::cout << std::unitbuf;
    if (stagingOnly) {
        DeviceDesc desc{};
        desc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
        std::string error;
        auto device = CreateDevice(Api::Direct3D, desc, error);
        if (!device) { std::cerr << error << '\n'; return 77; }
        std::cout << "Adapter: " << device->AdapterName() << '\n';
        const bool ok = VerifyStaging(*device);
        if (!ok) std::cerr << device->LastError() << '\n';
        device.reset();
        std::cout << (ok ? "Staging ring fill, queued spill, completed wrap readback PASS\n" :
                           "Staging readback FAIL\n");
        return ok ? 0 : 1;
    }
    if (arenaOnly) {
        if (!rhi_arena_test::VerifyPolicy()) { std::cerr << "Arena CPU policy FAIL\n"; return 1; }
        DeviceDesc desc{};
        desc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
        std::string error;
        auto device = CreateDevice(Api::Direct3D, desc, error);
        if (!device) { std::cerr << error << '\n'; return 77; }
        std::cout << "Adapter: " << device->AdapterName() << '\n';
        const bool ok = rhi_arena_test::VerifyNative(*device);
        device.reset();
        std::cout << (ok ? "D3D12 arena CPU/native regression PASS\n" : "D3D12 arena regression FAIL\n");
        return ok ? 0 : 1;
    }
    // Isolate from the user's existing cache, never remove it.
    wchar_t temp[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, temp)) return 1;
    const auto runId = std::to_wstring(GetCurrentProcessId()) + L"-" +
        std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count());
    const fs::path testRoot = fs::path(temp) / (L"black-d3d12-lifetime-" + runId);
    if (!fs::create_directory(testRoot)) return 1;
    if (!SetEnvironmentVariableW(L"LOCALAPPDATA", testRoot.c_str())) return 1;
    DeviceDesc desc{};
    desc.gpuHint = warpOnly ? "warp" : std::getenv("BLACK_ENGINE_GPU");
    const unsigned loops = orderedOnly ? 4u : 12u;
    unsigned hits = 0;
    fs::path cacheFile;
    for (unsigned i = 0; i < loops; ++i) {
        std::string error;
        auto device = CreateDevice(Api::Direct3D, desc, error);
        if (!device) {
            std::cerr << "D3D12 unavailable: " << error << '\n';
            return (!warpOnly && i == 0) ? 77 : 1;
        }
        if (warpOnly && !device->IsVerifiedSoftwareAdapterV1()) {
            std::cerr << "FAIL: ordered teardown requires verified WARP adapter; no hardware fallback\n";
            return 1;
        }
        if (!i) {
            std::cout << "Adapter: " << device->AdapterName();
            if (warpOnly) std::cout << " (software verified=yes)";
            std::cout << '\n';
            if (!orderedOnly && !VerifyStaging(*device)) {
                std::cerr << "D3D12 staging readback failed: " << device->LastError() << '\n';
                return 1;
            }
            if (!orderedOnly) std::cout << "Staging ring fill, queued spill, completed wrap readback PASS\n";
        }
        const auto vs=device->CreateShader(ShaderStage::Vertex,kVertex,sizeof(kVertex)-1,"VSMain","vs_5_0");
        const auto ps=device->CreateShader(ShaderStage::Pixel,kPixel,sizeof(kPixel)-1,"PSMain","ps_5_0");
        PipelineDesc pd{};
        pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetCount=1;
        pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;
        const auto pipeline=device->CreatePipeline(pd);
        if(!vs||!ps||!pipeline) { std::cerr << device->LastError() << '\n';return 1; }
        const auto ss=device->ShaderStartupStats();
        if (i==0 && ss.graphicsPsoCreates!=1) return 1;
        if (i>0 && ss.graphicsLibraryHits!=1) {
            std::cerr<<"Warm pipeline failed to load from the persisted library at iteration "<<i<<'\n';
            return 1;
        }
        hits+=static_cast<unsigned>(ss.graphicsLibraryHits);
        // Retire one real pipeline and prove the queue fence before destroying it.
        // The small ordered mode alternates live and retired pipelines.
        if (!orderedOnly || i % 2 == 0) {
            device->Destroy(pipeline);device->Destroy(vs);device->Destroy(ps);
        }
        auto serial=device->Signal();
        if (i == 0) {
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_GPU_WAIT_TIMEOUT_ONCE", "1");
            const bool timeout = serial && !device->WaitForValue(serial) &&
                device->LastError().find("GPU fence timeout") != std::string::npos;
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_GPU_WAIT_TIMEOUT_ONCE", nullptr);
            if (!timeout) return 1;
            std::cout << "Simulated GPU fence timeout, retrying same serial\n";
        }
        if(!serial||!device->WaitForValue(serial)||device->CompletedValue()<serial)return 1;
        if (orderedOnly && !VerifyMixedTeardown(*device, i % 2 != 0)) {
            std::cerr << "Mixed teardown fixture failed: " << device->LastError() << '\n';
            return 1;
        }
        // Only this test process requests the existing one-shot error seam,
        // after normal work completed. The destructor must independently
        // prove its new signaled fence before cache publication.
        if (orderedOnly && i + 1 == loops)
            SetEnvironmentVariableA("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", "1");
        device.reset();
        if (orderedOnly && i + 1 == loops)
            SetEnvironmentVariableA("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", nullptr);
        std::cout<<"Cycle "<<i+1<<"/"<<loops<<" teardown succeeded; cache hits "<<hits<<'\n';
        if(i==0){
            const auto dir=testRoot/L"BlackEngine"/L"pso_cache";
            if(fs::exists(dir))for(auto const& entry:fs::directory_iterator(dir)) {
                if(entry.is_regular_file() && entry.path().extension()==L".bin" && entry.file_size()>0) {
                    if(!cacheFile.empty()) return 1;
                    cacheFile=entry.path();
                }
            }
            if(cacheFile.empty()){std::cerr<<"Pipeline library not persisted by this adapter\n";return warpOnly?1:77;}
        }
    }
    if (hits != loops-1) return 1;
    if (orderedOnly) {
        std::cout << "Ordered teardown PASS: " << loops
                  << " live-resource device lifetimes, " << hits
                  << " warm hits; open/closed abort, staged copy replay, exact readback, completed-wait error seam\n";
        if (warpOnly)
            std::cout << "PASS: WARP software-only ordered teardown; historical physical-adapter crash attribution remains open\n";
        return 0;
    }
    // A real replacement refusal must leave the previous known-good cache
    // byte-for-byte intact. Use only this test's private disposable cache.
    const auto readCache = [&]() {
        std::ifstream in(cacheFile, std::ios::binary);
        return std::vector<char>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>{});
    };
    const auto baseline = readCache();
    if (baseline.empty()) return 1;
    {
        struct Lock { HANDLE h; ~Lock() { if(h!=INVALID_HANDLE_VALUE) CloseHandle(h); } } lock{
            CreateFileW(cacheFile.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
        if(lock.h==INVALID_HANDLE_VALUE) return 1;
        std::string error;
        auto device=CreateDevice(Api::Direct3D,desc,error);
        if(!device) return 1;
        constexpr char kNewPixel[]=R"(
struct Input { float4 p : SV_POSITION; float3 c : COLOR; };
float4 PSMain(Input v) : SV_TARGET { return float4(v.c*0.5,1); }
)";
        const auto vs=device->CreateShader(ShaderStage::Vertex,kVertex,sizeof(kVertex)-1,"VSMain","vs_5_0");
        const auto ps=device->CreateShader(ShaderStage::Pixel,kNewPixel,sizeof(kNewPixel)-1,"PSMain","ps_5_0");
        PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetCount=1;
        pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;
        const auto pipeline=device->CreatePipeline(pd);
        if(!vs||!ps||!pipeline||device->ShaderStartupStats().graphicsPsoCreates!=1) return 1;
        device->Destroy(pipeline);device->Destroy(vs);device->Destroy(ps);
        const auto serial=device->Signal();
        if(!serial||!device->WaitForValue(serial)||device->CompletedValue()<serial) return 1;
        device.reset(); // the open read handle disallows replacement of the existing cache file
    }
    if(readCache()!=baseline) {std::cerr<<"Locked cache changed unexpectedly\n";return 1;}
    for(auto const& entry:fs::directory_iterator(cacheFile.parent_path()))
        if(entry.path()!=cacheFile) {std::cerr<<"Unexpected cache residue\n";return 1;}
    {
        std::string error;
        auto device=CreateDevice(Api::Direct3D,desc,error);
        if(!device) return 1;
        const auto vs=device->CreateShader(ShaderStage::Vertex,kVertex,sizeof(kVertex)-1,"VSMain","vs_5_0");
        const auto ps=device->CreateShader(ShaderStage::Pixel,kPixel,sizeof(kPixel)-1,"PSMain","ps_5_0");
        PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=ps;pd.renderTargetCount=1;
        pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;
        const auto pipeline=device->CreatePipeline(pd);
        if(!vs||!ps||!pipeline||device->ShaderStartupStats().graphicsLibraryHits!=1) return 1;
        device->Destroy(pipeline);device->Destroy(vs);device->Destroy(ps);
        const auto serial=device->Signal();
        if(!serial||!device->WaitForValue(serial)||device->CompletedValue()<serial) return 1;
    }
    std::cout<<"Locked cache publication refusal and original warm reload PASS\n";
    std::cout<<"BE-001 cache-lifetime PASS; "<<loops+2<<" device lifetimes, "<<hits+1<<" warm cache hits\n";
    // The test directory contains only newly generated, uniquely named cache evidence.
    return 0;
}
