// Vulkan backend tests. Environment-gated: requires the Vulkan loader and a
// capable device (headless rendering through a hidden window). Where Vulkan
// is unavailable, the suite reports the environment limitation instead of
// claiming success over untested code paths.
#include "rhi/rhi_device.h"
#include "rhi_arena_regression.h"

#include "rhi_test_common.h"
#include "black_horizon_depth_sampled_rhi_test.h"
#include "black_horizon_weather_dual_gpu_test.h"
#include "black_horizon_weather_per_pixel_gpu_test.h"
#include "../engine/shaders/black_horizon_weather_per_pixel_sources.h"
#include "black_horizon_cube_rhi_test.h"
#include "black_horizon_atmosphere_rhi_test.h"
#include "black_horizon_environment_material_rhi_test.h"
#include "black_horizon_rgbe_fixture.h"
#include "black_horizon_rhi_test.h"
#include "../engine/shaders/black_horizon_lit_sources.h"
#include "../engine/shaders/black_horizon_matrix_sources.h"
#include "../engine/shaders/black_horizon_material_sources.h"
#include "black_horizon_material_rhi_test.h"
#include "black_horizon_textured_pbr_rhi_test.h"
#include "../engine/shaders/black_horizon_uv_normal_sources.h"
#include "../engine/shaders/black_horizon_uv_textured_pbr_sources.h"
#include "../engine/shaders/black_horizon_sampled_sources.h"

#include <windows.h>

#include <atomic>
#include <chrono>
#include <thread>
#include <cstdlib>
#include <cstring>
#include <iostream>

using namespace black::rhi;

namespace {
// MUST stay byte-identical to the "glsl" entries in Renderer::Impl and the
// canonical sources in rhi_vulkan.cpp.
constexpr char kVertexShader[] = R"(#version 450
layout(push_constant) uniform Push { mat4 worldViewProjection; } pushConstants;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 0) out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : pushConstants.worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";
constexpr char kPixelShader[] = R"(#version 450
layout(location = 0) in vec3 fragColor;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)";
constexpr char kBlackMeshComputeShader[] = R"(#version 450
// Black-Mesh: conservative GPU hierarchy + leaf frustum culling.
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
struct ClusterCullInput { vec4 boundsMin; vec4 boundsMax; uvec4 draw; };
struct HierarchyNodeInput { vec4 boundsMin; vec4 boundsMax; uvec4 meta; };
struct DrawIndexedArgs {
    uint indexCountPerInstance; uint instanceCount; uint firstIndex;
    int vertexOffset; uint firstInstance;
};
layout(std430, set = 0, binding = 0) readonly buffer Clusters { ClusterCullInput clusters[]; };
layout(std430, set = 0, binding = 1) readonly buffer Frustum { vec4 planes[6]; };
layout(std430, set = 0, binding = 2) writeonly buffer Arguments { DrawIndexedArgs args[]; };
layout(std430, set = 0, binding = 3) readonly buffer Params { uint counts[2]; };
layout(std430, set = 0, binding = 4) readonly buffer Hierarchy { HierarchyNodeInput nodes[]; };
bool intersectsFrustum(vec3 boundsMin, vec3 boundsMax) {
    for (uint p = 0; p < 6; ++p) {
        vec3 positive = mix(boundsMin, boundsMax, greaterThanEqual(planes[p].xyz, vec3(0.0)));
        if (dot(planes[p].xyz, positive) + planes[p].w < 0.0) return false;
    }
    return true;
}
void main() {
    uint id = gl_GlobalInvocationID.x;
    if (id >= counts[0]) return;
    ClusterCullInput cluster = clusters[id];
    bool visible = true;
    uint parent = cluster.draw.w;
    uint visited = 0;
    while (parent != 0xffffffffu && visited < counts[1]) {
        uint safeParent = parent < counts[1] ? parent : 0u;
        if (parent >= counts[1]) { visible = false; break; }
        HierarchyNodeInput node = nodes[safeParent];
        if (!intersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz)) {
            visible = false;
            break;
        }
        parent = node.meta.x;
        ++visited;
    }
    if (parent != 0xffffffffu && visited >= counts[1]) visible = false;
    if (visible) visible = intersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz);
    args[id].indexCountPerInstance = visible ? cluster.draw.x : 0u;
    args[id].instanceCount = visible ? 1u : 0u;
    args[id].firstIndex = cluster.draw.y;
    args[id].vertexOffset = int(cluster.draw.z);
    args[id].firstInstance = 0u;
})";

struct Vertex {
    float position[3];
    float color[3];
};
} // namespace

int main(int argc, char** argv) {
    std::cout << std::unitbuf; // unbuffered: survive crashes with full context
    const bool timelineOnly=argc==2&&std::strcmp(argv[1],"--submission-timeline-only")==0;
    const bool phaseOnly = argc == 2 && std::strcmp(argv[1], "--begin-recovery-phase-only") == 0;
    const bool abortOnly = argc == 2 && std::strcmp(argv[1], "--abort-recovery-only") == 0;
    const bool failedSubmitOnly = argc == 2 && std::strcmp(argv[1], "--failed-submit-only") == 0;
    const bool arenaOnly = argc == 2 && std::strcmp(argv[1], "--arena-recovery-only") == 0;
    if (arenaOnly && !rhi_arena_test::VerifyPolicy()) { std::cerr << "Arena CPU policy FAIL\n"; return 1; }
    const bool wsiAbortOnly = argc == 2 && std::strcmp(argv[1], "--wsi-abort-recovery-only") == 0;
    const bool beginRecoveryOnly = phaseOnly ||
        (argc == 2 && std::strcmp(argv[1], "--begin-recovery-only") == 0);
    const bool legacyMode = beginRecoveryOnly || abortOnly || wsiAbortOnly || failedSubmitOnly || arenaOnly || timelineOnly;
    const std::string_view shard = argc == 1 || legacyMode ? "all" :
        argc == 2 ? rhi_test::ParseShard(argv[1]) : std::string_view{};
    if (shard.empty()) {
        std::cerr << "invalid RHI shard; expected --shard=surface|sampling|environment|material|compute|lifecycle\n";
        return EXIT_FAILURE;
    }
    int failures = 0;
    const auto selected = [shard](std::string_view phase) { return shard == "all" || shard == phase; };
    std::cout << "[rhi-shard] " << shard << std::endl;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    // Hidden window for the swap chain (works headless — never shown).
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"BlackEngineRhiVulkanTest";
    check(RegisterClassExW(&wc) != 0, "window class registered");
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Black Engine Vulkan Test", WS_OVERLAPPEDWINDOW,
                                0, 0, wsiAbortOnly ? 320 : 640, wsiAbortOnly ? 200 : 480,
                                nullptr, nullptr, wc.hInstance, nullptr);
    check(hwnd != nullptr, "hidden window created");
    RECT clientRect{};
    GetClientRect(hwnd, &clientRect);
    const std::uint32_t surfaceW = static_cast<std::uint32_t>(clientRect.right);
    const std::uint32_t surfaceH = static_cast<std::uint32_t>(clientRect.bottom);
    check(surfaceW != 0 && surfaceH != 0, "client area queried");

    std::string error;
    DeviceDesc desc;
    desc.nativeWindow = hwnd;
    desc.surfaceWidth = surfaceW;
    desc.surfaceHeight = surfaceH;
    desc.vsync = false;
    // v1.4 potato-tier support: BLACK_ENGINE_GPU=igpu runs the integrated GPU
    // on purpose (CMake registers an iGPU variant of this suite).
    desc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
    auto device = CreateDevice(Api::Vulkan, desc, error);
    if (!device) {
        std::cout << "note: Vulkan backend unavailable in this environment (" << error
                  << "); backend suite skipped\n";
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return (legacyMode || shard != "all") ? (failures ? EXIT_FAILURE : 77) : EXIT_SUCCESS;
    }
    for (const char* invalidHint : {"index:", "index:0tail", "index:-1",
                                    "index:4294967296", "index:999999"}) {
        DeviceDesc invalidIndexDesc = desc;
        invalidIndexDesc.gpuHint = invalidHint;
        std::string invalidIndexError;
        auto invalidIndexDevice = CreateDevice(Api::Vulkan, invalidIndexDesc, invalidIndexError);
        check(!invalidIndexDevice &&
              invalidIndexError.find("no Vulkan device matches gpuHint") != std::string::npos,
              "invalid Vulkan adapter index hint rejected");
    }
    std::cout << "adapter: " << device->AdapterName() << "\n" << std::flush;
    check(device->Api() == Api::Vulkan, "device reports its family");
    check(device->SupportsBufferUpdates(), "Vulkan supports mapped HostVisible updates");
    check(device->SupportsInstanceStream(), "Vulkan consumes instance streams");
    check(device->SupportsCompletionWait(), "Vulkan exposes fence-backed completion waits");
    check(device->CapabilityTier() == Tier::Crown, "Vulkan 1.3 backend delivers Crown tier");
    check(device->ShaderLanguage() == "glsl", "Vulkan ingests GLSL");

    if(timelineOnly){
        const auto initial=device->SubmissionStats();
        std::uint64_t last=device->LastSubmittedSerial();
        std::atomic<bool> monotonic{true};
        std::jthread reader([&]{
            auto previous=device->CompletedValue();
            for(unsigned i=0;i<128;++i){
                const auto now=device->CompletedValue();
                if(now<previous)monotonic=false;
                previous=now;
                std::this_thread::yield();
            }
        });
        for(unsigned i=0;i<32;++i){
            const auto next=device->Signal();
            check(next==last+1,"adjacent standalone serial");
            if(!next)break;
            last=next;
        }
        check(last&&device->WaitForValue(last)&&device->CompletedValue()>=last,"ordered standalone batch completion");
        reader.join();check(monotonic.load(),"concurrent completion observations never regress");
        const auto cmd=device->BeginCommandList();
        if(cmd)device->EndCommandList(cmd);
        const auto frame=cmd?device->Submit(cmd):0;
        check(frame==last+1&&device->WaitForValue(frame),"frame in shared serial order");
        const auto after=device->Signal();
        check(after==frame+1&&device->WaitForValue(after),"standalone after frame completes");
        std::array<BufferHandle,32> buffers{};
        BufferDesc buffer{};
        buffer.sizeBytes=64;
        buffer.usage=static_cast<std::uint16_t>(BufferUsage::CopySource);
        buffer.residency=MemoryResidency::HostVisible;
        for(auto& h:buffers){h=device->CreateBuffer(buffer);check(bool(h),"live native buffer");}
        for(unsigned i=0;i<buffers.size();i+=2)if(buffers[i])device->Destroy(buffers[i]);
        for(unsigned i=1;i<buffers.size();i+=2)if(buffers[i])device->Destroy(buffers[i]);
        const auto sweep=device->BeginCommandList();
        if(sweep)device->EndCommandList(sweep);
        const auto final=sweep?device->Submit(sweep):0;
        check(final&&device->WaitForValue(final),"retirement ordered submit completes");
        const auto stats=device->SubmissionStats();
        check(stats.indexedRetirements-initial.indexedRetirements==32,"32 indexed live-object removals");
        if(stats.timelineActive)
            check(stats.timelineSignals-initial.timelineSignals==33 &&
                  stats.standaloneFenceCreates==initial.standaloneFenceCreates,"no standalone fence creates on timeline path");
        else
            check(stats.standaloneFenceCreates-initial.standaloneFenceCreates==33,"legacy fence fallback accounted");
        std::cout<<"submission timeline="<<stats.timelineActive<<" signals="<<stats.timelineSignals
                 <<" fallback_fences="<<stats.standaloneFenceCreates<<" indexed_retirements="<<stats.indexedRetirements<<"\n";
        // Logical 4 KiB staging ring; force many small overflow copies
        // without allocating a large workload or deliberately hanging hardware.
        SetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_SMALL","1");
        BufferDesc targetDesc{};
        targetDesc.sizeBytes=1024;
        targetDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopySource)|
                         static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        targetDesc.residency=MemoryResidency::DeviceLocal;
        auto target=device->CreateBuffer(targetDesc);
        SetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_SMALL",nullptr);
        check(bool(target),"small staging target");
        std::array<std::uint32_t,256> payload{};
        std::array<IDevice::OrderedBufferUpdateV1,8> updates{};
        for(unsigned i=0;i<updates.size();++i)updates[i]={target,i*128u,payload.data()+i*32u,128u};
        const auto beforeOverflow=device->SubmissionStats();
        for(unsigned batch=0;batch<8;++batch){
            payload.fill(0x10203040u+batch);
            check(device->QueueOrderedBufferUpdatesV1(updates.data(),updates.size()),"ordered staging batch");
            if(batch==4){
                SetEnvironmentVariableA("BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL","1");
                check(!device->QueueOrderedBufferUpdatesV1(updates.data(),updates.size()),"reject partial overflow batch");
                SetEnvironmentVariableA("BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL",nullptr);
            }
        }
        const auto spill=device->SubmissionStats();
        check(spill.overflowSlabCreates-beforeOverflow.overflowSlabCreates==1 &&
              spill.overflowCopies-beforeOverflow.overflowCopies==33,"32 queued overflow copies plus rollback use one slab");
        const auto abandoned=device->BeginCommandList();
        check(abandoned&&device->AbortCommandList(abandoned),"overflow abort requeues mapped slab");
        BufferDesc readDesc{};
        readDesc.sizeBytes=targetDesc.sizeBytes;
        readDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        readDesc.residency=MemoryResidency::Readback;
        auto readback=device->CreateBuffer(readDesc);
        const auto copy=device->BeginCommandList();
        check(readback&&copy&&device->TransitionBuffer(copy,target,BufferState::CopySource)&&
              device->TransitionBuffer(copy,readback,BufferState::CopyDestination)&&
              device->CopyBuffer(copy,target,0,readback,0,readDesc.sizeBytes)&&
              device->TransitionBuffer(copy,readback,BufferState::HostRead),"overflow readback copy");
        if(copy)device->EndCommandList(copy);
        const auto done=copy?device->Submit(copy):0;
        std::array<std::uint32_t,256> actual{};
        check(done&&device->WaitForValue(done)&&device->ReadBuffer(readback,0,actual.data(),sizeof(actual))&&
              actual==payload,"overflow slab rollback/abort/replay exact words");
        std::cout<<"staging overflow slabs="<<spill.overflowSlabCreates-beforeOverflow.overflowSlabCreates
                 <<" logical copies="<<spill.overflowCopies-beforeOverflow.overflowCopies<<" exact 1024 bytes\n";
        if(readback)device->Destroy(readback);
        if(target)device->Destroy(target);
        device.reset();
        check(DestroyWindow(hwnd)!=FALSE,"window destroyed after device");
        check(UnregisterClassW(wc.lpszClassName,wc.hInstance)!=FALSE,"class unregistered");
        return failures?EXIT_FAILURE:EXIT_SUCCESS;
    }
    if (arenaOnly) {
        const bool ok = rhi_arena_test::VerifyNative(*device);
        device.reset();
        check(DestroyWindow(hwnd) != FALSE, "window destroyed after device");
        check(UnregisterClassW(wc.lpszClassName, wc.hInstance) != FALSE, "class unregistered");
        std::cout << (ok && !failures ? "Vulkan arena CPU/native regression PASS\n" : "Vulkan arena regression FAIL\n");
        return ok && !failures ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    if (failedSubmitOnly) {
        // Fresh device, no swapchain or GPU draws. Submit one ordinary empty
        // frame, then fail the next frame after the real fence reset, without
        // invoking vkQueueSubmit. The failed slot must never be treated as free.
        const auto first = device->BeginCommandList();
        check(static_cast<bool>(first), "ordinary frame begins");
        if (first) device->EndCommandList(first);
        const auto baseline = first ? device->Submit(first) : 0;
        check(baseline && device->WaitForValue(baseline), "ordinary frame completes");
        const auto next = device->BeginCommandList();
        check(static_cast<bool>(next), "second frame begins");
        if (next) device->EndCommandList(next);
        check(SetEnvironmentVariableA("BLACK_ENGINE_TEST_VK_SUBMIT_FAILURE_ONCE", "1") != FALSE,
              "post-reset failure seam enabled");
        const bool refused = next && device->Submit(next) == 0 &&
            device->LastError().find("vkQueueSubmit failed; device recovery required") != std::string::npos;
        SetEnvironmentVariableA("BLACK_ENGINE_TEST_VK_SUBMIT_FAILURE_ONCE", nullptr);
        check(refused, "native submit failure classification after fence reset");
        check(device->CompletedValue() == baseline, "failed submit publishes no completion or serial");
        check(!device->WaitForValue(baseline + 1) &&
              device->LastError().find("unknown or future") != std::string::npos,
              "failed submit value is not a known fence");
        check(!device->BeginCommandList() &&
              device->LastError().find("device recovery required") != std::string::npos,
              "poisoned encoder refuses reuse without waiting on reset fence");
        check(!device->AbortCommandList(next) && !device->Submit(next) && !device->Signal(),
              "uncertain submission cannot be aborted, retried or signaled");
        device.reset(); // ordinary queue idle; no native work was submitted by the seam
        check(DestroyWindow(hwnd) != FALSE, "window destroyed after poisoned device");
        check(UnregisterClassW(wc.lpszClassName, wc.hInstance) != FALSE, "class unregistered");
        std::cout << (failures ? "Vulkan failed-submit regression FAILED\n" :
                                 "Vulkan failed-submit regression PASS\n");
        return failures ? EXIT_FAILURE : EXIT_SUCCESS;
    }

    if (wsiAbortOnly) {
        // Two small hidden-window clear-only frames; no shaders or draws.
        // Prove both native acquire paths, open and closed-list discard,
        // same-device swapchain recreation and real subsequent presentation.
        const auto verify = [&](bool ok, const char* message) {
            check(ok, message);
            if (!ok) std::cerr << "  backend: " << device->LastError() << '\n';
            return ok;
        };
        const auto run = [&]() {
            const auto swap = device->CreateSwapChain(desc);
            TextureDesc depthDesc{};
            depthDesc.width = surfaceW; depthDesc.height = surfaceH;
            depthDesc.format = TextureFormat::Depth32_Float;
            depthDesc.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil);
            const auto depth = device->CreateTexture(depthDesc);
            TextureDesc colorDesc{};
            colorDesc.width = surfaceW; colorDesc.height = surfaceH;
            colorDesc.format = TextureFormat::RGBA8_Unorm;
            colorDesc.usage = static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                              static_cast<std::uint16_t>(TextureUsage::CopySource);
            const auto offscreen = device->CreateTexture(colorDesc);
            const std::uint32_t expected = 0x1234abcdu;
            BufferDesc upload{};
            upload.sizeBytes = sizeof(expected);
            upload.usage = static_cast<std::uint16_t>(BufferUsage::CopySource) |
                           static_cast<std::uint16_t>(BufferUsage::CopyDestination);
            upload.residency = MemoryResidency::DeviceLocal;
            upload.initialData = &expected;
            const auto source = device->CreateBuffer(upload);
            BufferDesc readDesc{};
            readDesc.sizeBytes = sizeof(expected);
            readDesc.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
            readDesc.residency = MemoryResidency::Readback;
            const auto readback = device->CreateBuffer(readDesc);
            if (!verify(swap && depth && offscreen && source && readback,
                        "WSI abort fixtures created")) return false;
            const auto baseline = device->Signal();
            if (!verify(baseline && device->WaitForValue(baseline), "baseline completed")) return false;
            const float red[4] = {1,0,0,1};
            const float green[4] = {0,1,0,1};
            const float blue[4] = {0,0,1,1};

            // ReadSwapChainPixels distinguishes a genuine acquired image from
            // an out-of-date/empty frame, but rejects unsubmitted commands.
            std::vector<std::uint8_t> pixels;
            const auto actualAcquirePending = [&]() {
                return !device->ReadSwapChainPixels(swap, 0, 0, 2, 2, pixels) &&
                    device->LastError().find("requires completed frame submission") != std::string::npos;
            };
            const auto pixelColor = [&](unsigned char r, unsigned char g, unsigned char b) {
                if (!device->ReadSwapChainPixels(swap, 0, 0, 2, 2, pixels) || pixels.size() != 16)
                    return false;
                for (std::size_t i = 0; i < pixels.size(); i += 4)
                    if (pixels[i] != r || pixels[i+1] != g || pixels[i+2] != b || pixels[i+3] != 255)
                        return false;
                return true;
            };
            const auto timedOut = device->BeginCommandList();
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_VK_ACQUIRE_TIMEOUT_ONCE", "1");
            const bool timeout = timedOut && !device->BeginRenderPass(timedOut, swap, depth, red) &&
                device->LastError().find("acquire timed out") != std::string::npos;
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_VK_ACQUIRE_TIMEOUT_ONCE", nullptr);
            if (!verify(timeout && device->AbortCommandList(timedOut) &&
                        device->CompletedValue() == baseline,
                        "simulated acquire timeout owns no image; abort and retry safe")) return false;
            const auto first = device->BeginCommandList();
            if (!verify(first && device->BeginRenderPass(first, swap, depth, red) &&
                        actualAcquirePending(), "direct WSI image really acquired; pass unsubmitted")) return false;
            if (!verify(!device->CopyTextureToSwapChain(first, offscreen, swap) &&
                        !device->Present(swap),
                        "duplicate acquire and premature Present refused")) return false;
            if (!verify(device->AbortCommandList(first) && !device->Submit(first) &&
                        !device->Present(swap) && device->CompletedValue() == baseline,
                        "active WSI abort drains acquire, recreates, and publishes no serial")) return false;

            const auto second = device->BeginCommandList();
            if (!verify(second &&
                        device->TransitionBuffer(second, source, BufferState::CopySource) &&
                        device->TransitionBuffer(second, readback, BufferState::CopyDestination) &&
                        device->CopyBuffer(second, source, 0, readback, 0, sizeof(expected)) &&
                        device->TransitionBuffer(second, readback, BufferState::HostRead) &&
                        device->BeginRenderPass(second, swap, depth, green),
                        "recreated swapchain and preserved upload record")) return false;
            device->EndRenderPass(second);
            device->EndCommandList(second);
            const auto good = device->Submit(second);
            if (!verify(good == baseline + 1 && device->WaitForValue(good),
                        "only the replacement real submission advances serial")) return false;
            std::uint32_t actual = 0;
            if (!verify(!device->BeginCommandList() && !device->AbortCommandList(second),
                        "submitted image remains owned until Present")) return false;
            if (!verify(device->ReadBuffer(readback, 0, &actual, sizeof(actual)) &&
                        actual == expected && pixelColor(0,255,0) && device->Present(swap),
                        "staged upload, real green pixels and present after direct abort")) return false;

            const auto third = device->BeginCommandList();
            if (!verify(third && device->TransitionTexture(third, offscreen, TextureState::ColorAttachment) &&
                        device->TransitionTexture(third, depth, TextureState::DepthAttachment) &&
                        device->BeginTextureRenderPass(third, offscreen, depth, red),
                        "offscreen composite fixture records clear")) return false;
            device->EndRenderPass(third);
            if (!verify(device->TransitionTexture(third, offscreen, TextureState::CopySource) &&
                        device->CopyTextureToSwapChain(third, offscreen, swap),
                        "offscreen composite acquires WSI image")) return false;
            device->EndCommandList(third);
            if (!verify(actualAcquirePending() && device->AbortCommandList(third) &&
                        !device->Submit(third) && !device->Present(swap) &&
                        device->CompletedValue() == good,
                        "closed-unsubmitted composite WSI abort drains and recreates")) return false;

            const auto fourth = device->BeginCommandList();
            if (!verify(fourth && device->BeginRenderPass(fourth, swap, depth, blue),
                        "second recreated swapchain records")) return false;
            device->EndRenderPass(fourth);
            device->EndCommandList(fourth);
            const auto last = device->Submit(fourth);
            if (!verify(last == good + 1 && device->WaitForValue(last) &&
                        pixelColor(0,0,255) && device->Present(swap),
                        "real blue pixels and present after closed composite abort")) return false;
            if (!verify(!device->Present(swap), "duplicate Present refused")) return false;
            device->Destroy(depth); device->Destroy(offscreen);
            device->Destroy(source); device->Destroy(readback);
            return failures == 0;
        };
        const bool ok = run();
        device.reset();
        check(DestroyWindow(hwnd) != FALSE, "window destroyed after device");
        check(UnregisterClassW(wc.lpszClassName, wc.hInstance) != FALSE, "class unregistered");
        std::cout << (ok && !failures ? "Vulkan WSI abort recovery PASS\n" :
                                      "Vulkan WSI abort recovery FAILED\n");
        return ok && !failures ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    if (abortOnly) {
        // Offscreen-only, bounded actual GPU proof: two tiny uploads, a 2x2
        // clear and readback. No shaders, draw, swapchain acquire or present.
        const auto verify = [&](bool ok, const char* message) {
            check(ok, message);
            if (!ok) std::cerr << "  backend: " << device->LastError() << '\n';
            return ok;
        };
        const auto run = [&]() {
            const std::uint32_t a = 0x11223344u, b = 0x55667788u;
            BufferDesc upload{};
            upload.sizeBytes = sizeof(a);
            upload.usage = static_cast<std::uint16_t>(BufferUsage::CopySource) |
                           static_cast<std::uint16_t>(BufferUsage::CopyDestination);
            upload.residency = MemoryResidency::DeviceLocal;
            upload.initialData = &a;
            const auto sourceA = device->CreateBuffer(upload);
            BufferDesc readDesc{};
            readDesc.sizeBytes = 1024;
            readDesc.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
            readDesc.residency = MemoryResidency::Readback;
            const auto readback = device->CreateBuffer(readDesc);
            TextureDesc colorDesc{};
            colorDesc.width = 2; colorDesc.height = 2;
            colorDesc.format = TextureFormat::RGBA8_Unorm;
            colorDesc.usage = static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                              static_cast<std::uint16_t>(TextureUsage::CopySource);
            const auto color = device->CreateTexture(colorDesc);
            TextureDesc depthDesc{};
            depthDesc.width = 2; depthDesc.height = 2;
            depthDesc.format = TextureFormat::Depth32_Float;
            depthDesc.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil);
            const auto depth = device->CreateTexture(depthDesc);
            if (!verify(sourceA && readback && color && depth, "abort fixtures created")) return false;
            const auto baseline = device->Signal();
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_GPU_WAIT_TIMEOUT_ONCE", "1");
            const bool timeout = baseline && !device->WaitForValue(baseline) &&
                device->LastError().find("GPU fence timeout") != std::string::npos;
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_GPU_WAIT_TIMEOUT_ONCE", nullptr);
            if (!verify(timeout && device->WaitForValue(baseline),
                        "simulated timeout leaves actual serial available for successful retry")) return false;

            const auto abandoned = device->BeginCommandList();
            if (!verify(static_cast<bool>(abandoned), "open aborted list")) return false;
            // Another staged upload is queued after Begin; abort must prepend
            // the already recorded first upload before the newly queued one.
            upload.initialData = &b;
            const auto sourceB = device->CreateBuffer(upload);
            if (!verify(static_cast<bool>(sourceB), "upload queued while encoder open")) return false;
            if (device->SupportsGpuTimestamps() &&
                !verify(device->BeginGpuTimestamp(abandoned) && device->EndGpuTimestamp(abandoned),
                        "discarded timestamp recorded")) return false;
            if (!verify(device->TransitionBuffer(abandoned, sourceA, BufferState::CopySource) &&
                        device->TransitionBuffer(abandoned, readback, BufferState::CopyDestination) &&
                        device->CopyBuffer(abandoned, sourceA, 0, readback, 0, sizeof(a)) &&
                        device->TransitionBuffer(abandoned, readback, BufferState::HostRead),
                        "write and repeated buffer transitions recorded")) return false;
            const float red[4] = {1, 0, 0, 1};
            const float green[4] = {0, 1, 0, 1};
            if (!verify(device->TransitionTexture(abandoned, color, TextureState::ColorAttachment) &&
                        device->TransitionTexture(abandoned, depth, TextureState::DepthAttachment) &&
                        device->BeginTextureRenderPass(abandoned, color, depth, red),
                        "active offscreen pass recorded")) return false;
            if (!verify(device->AbortCommandList(abandoned), "abort discards active offscreen pass")) return false;
            if (!verify(!device->AbortCommandList(abandoned) && !device->Submit(abandoned),
                        "duplicate abort and abandoned submission refused")) return false;
            std::uint32_t discarded = 0;
            if (!verify(!device->ReadBuffer(readback, 0, &discarded, sizeof(discarded)) &&
                        device->CompletedValue() == baseline,
                        "discarded write and serial are not published")) return false;

            const auto retry = device->BeginCommandList();
            if (!verify(static_cast<bool>(retry), "same slot reopens after abort")) return false;
            // Old texture state must not pretend the discarded attachment
            // transition executed; native render pass needs fresh transitions.
            if (!verify(!device->BeginTextureRenderPass(retry, color, depth, green),
                        "discarded texture transitions rolled back")) return false;
            if (!verify(!device->CopyBuffer(retry, sourceA, 0, readback, 0, sizeof(a)),
                        "discarded buffer transitions rolled back")) return false;
            if (!verify(device->TransitionBuffer(retry, sourceA, BufferState::CopySource) &&
                        device->TransitionBuffer(retry, sourceB, BufferState::CopySource) &&
                        device->TransitionBuffer(retry, readback, BufferState::CopyDestination) &&
                        device->CopyBuffer(retry, sourceA, 0, readback, 0, sizeof(a)) &&
                        device->CopyBuffer(retry, sourceB, 0, readback, sizeof(a), sizeof(b)) &&
                        device->TransitionTexture(retry, color, TextureState::ColorAttachment) &&
                        device->TransitionTexture(retry, depth, TextureState::DepthAttachment) &&
                        device->BeginTextureRenderPass(retry, color, depth, green),
                        "retry records preserved uploads and replacement clear")) return false;
            device->EndRenderPass(retry);
            if (!verify(device->TransitionTexture(retry, color, TextureState::CopySource) &&
                        device->CopyTextureToBuffer(retry, color, readback, 512, 256) &&
                        device->TransitionBuffer(retry, readback, BufferState::HostRead),
                        "replacement clear copied for readback")) return false;
            device->EndCommandList(retry);
            const auto fence = device->Submit(retry);
            if (!verify(fence == baseline + 1 && device->WaitForValue(fence),
                        "replacement submission alone advances the serial")) return false;
            std::uint32_t values[2]{};
            unsigned char pixel[4]{};
            if (!verify(device->ReadBuffer(readback, 0, values, sizeof(values)) &&
                        values[0] == a && values[1] == b &&
                        device->ReadBuffer(readback, 512, pixel, sizeof(pixel)) &&
                        pixel[0] == 0 && pixel[1] == 255 && pixel[2] == 0 && pixel[3] == 255,
                        "both requeued uploads and actual green clear verified")) return false;

            const auto closed = device->BeginCommandList();
            if (!verify(static_cast<bool>(closed) &&
                        device->TransitionBuffer(closed, readback, BufferState::CopyDestination) &&
                        device->CopyBuffer(closed, sourceB, 0, readback, 0, sizeof(b)),
                        "second overwrite recorded for closed-list abort")) return false;
            device->EndCommandList(closed);
            if (!verify(device->AbortCommandList(closed) && !device->Submit(closed),
                        "closed-unsubmitted list discarded")) return false;
            std::uint32_t preserved = 0;
            if (!verify(device->ReadBuffer(readback, 0, &preserved, sizeof(preserved)) && preserved == a,
                        "prior completed bytes and HostRead state survive abort")) return false;
            const auto empty = device->BeginCommandList();
            if (!verify(static_cast<bool>(empty), "slot reopens after closed-list abort")) return false;
            device->EndCommandList(empty);
            const auto finalFence = device->Submit(empty);
            if (!verify(finalFence == fence + 1 && device->WaitForValue(finalFence),
                        "next valid serial completes after closed-list abort")) return false;
            if (device->SupportsGpuTimestamps())
                verify(device->LastGpuTimestampSerial() != baseline + 1,
                       "discarded timestamp not published under replacement serial");
            device->Destroy(sourceA); device->Destroy(sourceB); device->Destroy(readback);
            device->Destroy(color); device->Destroy(depth);
            // Exercise logical-device teardown ownership without additional
            // GPU work: leave one persistent mapping and a placed image/heap
            // live so teardown must release children before backing memory.
            BufferDesc mappedDesc{};
            mappedDesc.sizeBytes = sizeof(a);
            mappedDesc.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
            mappedDesc.residency = MemoryResidency::HostVisible;
            mappedDesc.persistentMap = true;
            mappedDesc.initialData = &a;
            if (!verify(static_cast<bool>(device->CreateBuffer(mappedDesc)),
                        "live mapped buffer left for teardown")) return false;
            TextureMemoryRequirements req{};
            if (!verify(device->GetTextureMemoryRequirements(colorDesc, req),
                        "placed teardown fixture requirements")) return false;
            if (!req.dedicatedAllocationRequired) {
                TextureHeapDesc heapDesc{};
                heapDesc.sizeBytes = req.sizeBytes;
                heapDesc.alignmentBytes = req.alignmentBytes;
                heapDesc.memoryTypeBits = req.memoryTypeBits;
                const auto heap = device->CreateTextureHeap(heapDesc);
                if (!verify(heap && device->CreatePlacedTexture(colorDesc, heap, 0),
                            "live placed image and heap left for teardown")) return false;
            } else {
                std::cout << "note: dedicated-only texture; placed teardown fixture not supported\n";
            }
            return failures == 0;
        };
        const bool ok = run();
        device.reset();
        check(DestroyWindow(hwnd) != FALSE, "window destroyed after device");
        check(UnregisterClassW(wc.lpszClassName, wc.hInstance) != FALSE, "class unregistered");
        std::cout << (ok && !failures ? "Vulkan offscreen abort recovery PASS\n" :
                                      "Vulkan offscreen abort recovery FAILED\n");
        return ok && !failures ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    if (beginRecoveryOnly) {
        // Small bounded regression: no heavy GPU workload. Inject a
        // safe pre-recording refusal and verify the same slot can retry.
        check(SetEnvironmentVariableA("BLACK_ENGINE_TEST_VK_BEGIN_REFUSAL_ONCE", "1") != FALSE,
              "pre-recording refusal enabled");
        auto refused = device->BeginCommandList();
        check(!refused && device->LastError().find("injected pre-recording refusal") != std::string::npos,
              "pre-recording refusal observed");
        SetEnvironmentVariableA("BLACK_ENGINE_TEST_VK_BEGIN_REFUSAL_ONCE", nullptr);
        for (int attempt = 0; attempt < 2; ++attempt) {
            const auto retry = device->BeginCommandList();
            check(static_cast<bool>(retry), "same encoder slot retried");
            if (!retry) break;
            check(!device->Submit(retry), "open-list submit refused");
            device->EndCommandList(retry);
            check(!device->BeginCommandList(), "closed unsubmitted list is not overwritten");
            const auto fence = device->Submit(retry);
            check(fence != 0 && device->WaitForValue(fence), "closed list submitted and completed");
            if (!fence) break;
            check(!device->Submit(retry), "duplicate submission refused");
        }
        if (phaseOnly || failures) {
            device.reset();
            check(DestroyWindow(hwnd) != FALSE, "window destroyed after device");
            check(UnregisterClassW(wc.lpszClassName, wc.hInstance) != FALSE, "class unregistered");
            std::cout << (failures ? "Vulkan begin recovery FAILED\n" : "Vulkan begin recovery phase PASS\n");
            return failures ? EXIT_FAILURE : EXIT_SUCCESS;
        }
        // Continue through the existing reference-triangle setup to prove
        // actual swapchain submission, readback and Present after retry.
    }

    const SwapChainHandle swapChain = device->CreateSwapChain(desc);
    check(swapChain.operator bool(), "swap chain created");
    std::cout << "stage: swap chain\n" << std::flush;

    const ShaderHandle vertex = device->CreateShader(ShaderStage::Vertex, kVertexShader,
                                                     sizeof(kVertexShader) - 1, "VSMain", "vs_5_0");
    if (!vertex) std::cerr << "vertex shader error: " << device->LastError() << '\n';
    check(vertex.operator bool(), "canonical vertex shader ingested");
    // The supported source contract accepts both explicit text bytes and a
    // conventional trailing NUL. No runtime custom shader compiler is needed.
    const std::vector<char> canonicalBytes(kVertexShader, kVertexShader + sizeof(kVertexShader) - 1);
    const auto spanShader = device->CreateShader(ShaderStage::Vertex, canonicalBytes.data(),
                                                  canonicalBytes.size(), "main", "vert");
    check(static_cast<bool>(spanShader), "exact canonical byte span ingested");
    if (spanShader) device->Destroy(spanShader);
    const auto terminatedShader = device->CreateShader(ShaderStage::Vertex, kVertexShader,
                                                        sizeof(kVertexShader), "main", "vert");
    check(static_cast<bool>(terminatedShader), "canonical source with final NUL ingested");
    if (terminatedShader) device->Destroy(terminatedShader);
    const ShaderHandle pixel = device->CreateShader(ShaderStage::Pixel, kPixelShader,
                                                    sizeof(kPixelShader) - 1, "PSMain", "ps_5_0");
    check(pixel.operator bool(), "canonical pixel shader ingested");
    constexpr char kUnknownShader[] = "#version 450\nvoid main() {}\n";
    const ShaderHandle unknown = device->CreateShader(ShaderStage::Vertex, kUnknownShader,
                                                      sizeof(kUnknownShader) - 1, "main", "vert");
    check(!unknown.operator bool(), "non-canonical shader rejected honestly");

    // One colored triangle (spans the canonical cube's data shape).
    const Vertex vertices[3] = {
        {{0.0f, 0.6f, 0.0f}, {1.0f, 0.2f, 0.1f}},
        {{0.6f, -0.4f, 0.0f}, {0.1f, 0.8f, 0.3f}},
        {{-0.6f, -0.4f, 0.0f}, {0.2f, 0.4f, 1.0f}},
    };
    const std::uint32_t indices[3] = {0, 1, 2};
    BufferDesc vertexDesc;
    vertexDesc.sizeBytes = sizeof(vertices);
    vertexDesc.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    vertexDesc.residency = MemoryResidency::HostVisible;
    vertexDesc.initialData = vertices;
    const BufferHandle vertexBuffer = device->CreateBuffer(vertexDesc);
    check(vertexBuffer.operator bool(), "vertex buffer created");
    BufferDesc indexDesc;
    indexDesc.sizeBytes = sizeof(indices);
    indexDesc.usage = static_cast<std::uint16_t>(BufferUsage::Index);
    indexDesc.residency = MemoryResidency::HostVisible;
    indexDesc.initialData = indices;
    const BufferHandle indexBuffer = device->CreateBuffer(indexDesc);
    check(indexBuffer.operator bool(), "index buffer created");

    check(device->SupportsBufferUpdates(), "Vulkan advertises host-visible update support");
    check(device->SupportsInstanceStream(), "Vulkan advertises instance-stream support");
    check(device->SupportsCompletionWait(), "Vulkan provides fence completion waits");
    std::uint32_t updateSource[3] = {2, 1, 0};
    BufferDesc updateDesc;
    updateDesc.sizeBytes = sizeof(updateSource);
    updateDesc.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    updateDesc.residency = MemoryResidency::HostVisible;
    updateDesc.persistentMap = true;
    updateDesc.initialData = updateSource;
    const BufferHandle updateBuffer = device->CreateBuffer(updateDesc);
    check(static_cast<bool>(updateBuffer), "persistent host-visible update buffer created");
    check(device->UpdateBuffer(updateBuffer, sizeof(std::uint32_t), updateSource + 1, sizeof(std::uint32_t)),
          "partial Vulkan buffer update succeeds");
    check(!device->UpdateBuffer(updateBuffer, 0, updateSource, 0), "zero-size Vulkan buffer update rejected");
    check(!device->UpdateBuffer(updateBuffer, 0, nullptr, sizeof(std::uint32_t)), "null Vulkan update data rejected");
    check(!device->UpdateBuffer(updateBuffer, sizeof(updateSource), updateSource, sizeof(std::uint32_t)),
          "out-of-range Vulkan update rejected");
    check(!device->UpdateBuffer(updateBuffer, UINT64_MAX - 3, updateSource, 8),
          "overflow-shaped Vulkan update rejected");
    BufferDesc notUpdateableDesc = updateDesc;
    notUpdateableDesc.persistentMap = false;
    const BufferHandle notUpdateable = device->CreateBuffer(notUpdateableDesc);
    check(static_cast<bool>(notUpdateable), "non-updateable Vulkan buffer created");
    check(!device->UpdateBuffer(notUpdateable, 0, updateSource, sizeof(std::uint32_t)),
          "buffer without update request rejects updates");
    device->Destroy(updateBuffer);
    check(!device->UpdateBuffer(updateBuffer, 0, updateSource, sizeof(std::uint32_t)),
          "destroyed Vulkan update handle is rejected");
    BufferDesc invalidMapDesc = updateDesc;
    invalidMapDesc.residency = MemoryResidency::DeviceLocal;
    check(!device->CreateBuffer(invalidMapDesc), "persistentMap with DeviceLocal residency is rejected");
    device->Destroy(notUpdateable);

    TextureDesc depthDesc;
    depthDesc.width = surfaceW;
    depthDesc.height = surfaceH;
    depthDesc.format = TextureFormat::Depth32_Float;
    depthDesc.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil) |
                      static_cast<std::uint16_t>(TextureUsage::CopySource);
    const TextureHandle depth = device->CreateTexture(depthDesc);
    check(depth.operator bool(), "depth texture created");
    std::cout << "stage: depth\n" << std::flush;

    PipelineDesc pipelineDesc;
    pipelineDesc.vertexShader = vertex;
    pipelineDesc.pixelShader = pixel;
    pipelineDesc.renderTargetCount = 1;
    pipelineDesc.renderTargetFormats[0] = TextureFormat::RGBA8_Unorm;
    pipelineDesc.depthFormat = TextureFormat::Depth32_Float;
    const PipelineHandle pipeline = device->CreatePipeline(pipelineDesc);
    PipelineDesc lightingDesc = pipelineDesc;
    lightingDesc.directionalLightingV1 = true;
    const PipelineHandle lightingPipeline = device->CreatePipeline(lightingDesc);
    check(static_cast<bool>(lightingPipeline), "BH-001B opt-in graphics pipeline layout is valid");
    if (lightingPipeline) device->Destroy(lightingPipeline);
    check(pipeline.operator bool(), "pipeline created");
    std::cout << "stage: pipeline\n" << std::flush;

    // Render 30 frames through the two-frame ring (exercises acquisition,
    // retirement sweep, and both sync slots).
    // Correct float identity (the earlier uint64-hex array produced a
    // half-zero matrix — w column zero — which clipped the triangle away;
    // found by the pixel-readback verification, v1.4).
    const float identity[16] = {
        1.0f, 0, 0, 0,  0, 1.0f, 0, 0,  0, 0, 1.0f, 0,  0, 0, 0, 1.0f};
    int renderedFrames = 0;
    auto runTrianglePass = [&](BufferHandle vertexBuffer, BufferHandle indexBuffer, const char* label) {
        const int frameLimit = beginRecoveryOnly ? 3 : 30;
        for (int frame = 0; frame < frameLimit; ++frame) {
            const CommandListHandle commandList = device->BeginCommandList();
            if (!commandList) { check(false, (std::string("BeginCommandList: ") + device->LastError()).c_str()); break; }
            const float clearColor[4] = {0.02f, 0.03f, 0.05f, 1.0f};
            if (!device->BeginRenderPass(commandList, swapChain, depth, clearColor)) {
                check(false, device->LastError().c_str());
                break;
            }
            device->SetViewport(commandList, surfaceW, surfaceH);
            device->SetPipeline(commandList, pipeline);
            device->SetPushConstants(commandList, identity, 64);
            device->BindVertexBuffer(commandList, vertexBuffer, sizeof(Vertex));
            device->BindIndexBuffer(commandList, indexBuffer);
            device->DrawIndexed(commandList, 3);
            device->EndRenderPass(commandList);
            device->EndCommandList(commandList);
            const std::uint64_t fence = device->Submit(commandList);
            if (!fence) { check(false, device->LastError().c_str()); break; }
            if (beginRecoveryOnly || frame == 15) {
                // Pixel truth (v1.4): read back between the fence completing and
                // Present — the swap chain image is ours until vkQueuePresentKHR.
                check(device->WaitForValue(fence), "frame fence completes for readback");
                check(device->CompletedValue() >= fence, "CompletedValue reflects the signaled Vulkan fence");
                std::string report;
                const bool pixels = rhi_test::CheckRenderedPixels(*device, swapChain, surfaceW, surfaceH, /*flipY=*/false, report);
                std::cout << label << " pixel verification: " << (pixels ? "PASS" : "FAIL") << " | " << report << "\n";
                check(pixels, label);
            }
            if (!device->Present(swapChain)) { check(false, device->LastError().c_str()); break; }
            ++renderedFrames;
        }
        check(renderedFrames == frameLimit, label);
        renderedFrames = 0;
    };

    if (selected("surface") || beginRecoveryOnly) {
        const rhi_test::PhaseTimer phaseTimer("surface-reference", failures);
    runTrianglePass(vertexBuffer, indexBuffer, "host-visible render");
    }
    if (beginRecoveryOnly) {
        device->Destroy(pipeline);
        device->Destroy(vertex);
        device->Destroy(pixel);
        device->Destroy(depth);
        device->Destroy(indexBuffer);
        device->Destroy(vertexBuffer);
        device.reset();
        check(DestroyWindow(hwnd) != FALSE, "window destroyed after device");
        check(UnregisterClassW(wc.lpszClassName, wc.hInstance) != FALSE, "class unregistered");
        std::cout << (failures ? "Vulkan begin recovery FAILED\n" : "Vulkan begin recovery and three reference frames PASS\n");
        return failures ? EXIT_FAILURE : EXIT_SUCCESS;
    }

    if (selected("surface")) {
    const rhi_test::PhaseTimer phaseTimer("surface-lighting", failures);
    // BH-001C: actual shader consumption + GPU pixel response, not just layout creation.
    const ShaderHandle bhPixel = device->CreateShader(
        ShaderStage::Pixel, black::horizon::shaders::kLitPixelGlsl,
        sizeof(black::horizon::shaders::kLitPixelGlsl) - 1,
        "PSMain", "frag");
    check(static_cast<bool>(bhPixel), "BH-001C fragment shader available");
    if (!bhPixel) std::cerr << "BH shader: " << device->LastError() << '\n';
    if (bhPixel) {
        PipelineDesc bhDesc = pipelineDesc;
        bhDesc.pixelShader = bhPixel;
        bhDesc.directionalLightingV1 = true;
        const PipelineHandle bhPipeline = device->CreatePipeline(bhDesc);
        check(static_cast<bool>(bhPipeline), "BH-001C graphics pipeline created");
        if (bhPipeline) {
            std::string bhError;
            const bool bhPixels = rhi_test::CheckBlackHorizonLighting(
                *device, swapChain, depth, bhPipeline, vertexBuffer, indexBuffer,
                surfaceW, surfaceH, false, bhError);
            check(bhPixels, (std::string("BH-001C lit pixel readback: ") + bhError).c_str());
            device->Destroy(bhPipeline);
        }
        device->Destroy(bhPixel);
    }

    // BH-001C.3: change actual normal *buffer* with a fixed light.
    const auto normalVs = device->CreateShader(
        ShaderStage::Vertex, black::horizon::shaders::kNormalVertexGlsl,
        sizeof(black::horizon::shaders::kNormalVertexGlsl) - 1,
        "VSMain", "vert");
    const auto normalPs = device->CreateShader(
        ShaderStage::Pixel, black::horizon::shaders::kNormalPixelGlsl,
        sizeof(black::horizon::shaders::kNormalPixelGlsl) - 1,
        "PSMain", "frag");
    check(static_cast<bool>(normalVs) && static_cast<bool>(normalPs),
          "BH-001C.3 normal vertex and pixel shaders created");
    if (!normalVs || !normalPs)
        std::cerr << "BH normal shader: " << device->LastError() << '\\n';
    if (normalVs && normalPs) {
        PipelineDesc normalDesc = pipelineDesc;
        normalDesc.vertexShader = normalVs;
        normalDesc.pixelShader = normalPs;
        normalDesc.directionalLightingV1 = true;
        normalDesc.normalStreamV1 = true;
        const auto normalPipeline = device->CreatePipeline(normalDesc);
        check(static_cast<bool>(normalPipeline), "BH-001C.3 normal-stream pipeline created");
        if (normalPipeline) {
            std::string normalError;
            const bool normalPixels = rhi_test::CheckBlackHorizonMeshNormals(
                *device, swapChain, depth, normalPipeline, vertexBuffer, indexBuffer,
                surfaceW, surfaceH, false, normalError);
            check(normalPixels,(std::string("BH-001C.3 actual mesh normal pixels: ")+normalError).c_str());
            device->Destroy(normalPipeline);
        }
    }
    // BH-001C.4: fixed vertex normals transformed by GPU vertex normal matrix.
    const auto matrixVs = device->CreateShader(
        ShaderStage::Vertex, black::horizon::shaders::kMatrixVertexGlsl,
        sizeof(black::horizon::shaders::kMatrixVertexGlsl) - 1,
        "VSMain", "vert");
    check(static_cast<bool>(matrixVs), "BH-001C.4 normal matrix vertex shader created");
    if (!matrixVs) std::cerr << "matrix vertex: " << device->LastError() << '\\n';
    if (matrixVs && normalPs) {
        PipelineDesc matrixDesc = pipelineDesc;
        matrixDesc.vertexShader = matrixVs;
        matrixDesc.pixelShader = normalPs;
        matrixDesc.directionalLightingV1 = true;
        matrixDesc.normalStreamV1 = true;
        matrixDesc.normalMatrixV1 = true;
        const auto matrixPipeline = device->CreatePipeline(matrixDesc);
        check(static_cast<bool>(matrixPipeline), "BH-001C.4 opt-in matrix pipeline created");
        if (matrixPipeline) {
            std::string matrixError;
            const bool matrixPixels = rhi_test::CheckBlackHorizonNormalMatrix(
                *device,swapChain,depth,matrixPipeline,vertexBuffer,indexBuffer,
                surfaceW,surfaceH,false,matrixError);
            check(matrixPixels,(std::string("BH-001C.4 actual normal matrix GPU pixels: ")+matrixError).c_str());
            device->Destroy(matrixPipeline);
        }
    }
    // BH-001C.5: GGX GPU pixel oracle across five material variants.
    const auto materialPs = device->CreateShader(
        ShaderStage::Pixel, black::horizon::shaders::kMaterialPixelGlsl,
        sizeof(black::horizon::shaders::kMaterialPixelGlsl)-1,
        "PSMain", "frag");
    check(static_cast<bool>(materialPs),"BH-001C.5 GGX pixel shader created");
    if(!materialPs) std::cerr<<"GGX shader: "<<device->LastError()<<'\\n';
    if(matrixVs && materialPs) {
        PipelineDesc materialDesc=pipelineDesc;
        materialDesc.vertexShader=matrixVs;
        materialDesc.pixelShader=materialPs;
        materialDesc.directionalLightingV1=true;
        materialDesc.normalStreamV1=true;
        materialDesc.normalMatrixV1=true;
        materialDesc.materialV1=true;
        const auto materialPipeline=device->CreatePipeline(materialDesc);
        check(static_cast<bool>(materialPipeline),
              "BH-001C.5 GGX material pipeline created");
        if(!materialPipeline)std::cerr<<"GGX pipeline: "<<device->LastError()<<'\\n';
        if(materialPipeline){
            std::string materialError;
            const bool ggxPixels=rhi_test::CheckBlackHorizonGgxMaterials(
                *device,swapChain,depth,materialPipeline,vertexBuffer,indexBuffer,
                surfaceW,surfaceH,false,materialError);
            check(ggxPixels,(std::string("BH-001C.5 GPU GGX CPU parity: ")+materialError).c_str());
            device->Destroy(materialPipeline);
        }
    }
    if(materialPs)device->Destroy(materialPs);
    if(matrixVs) device->Destroy(matrixVs);
    if (normalVs) device->Destroy(normalVs);
    if (normalPs) device->Destroy(normalPs);


    }

    TextureHandle offscreen{};
    if (selected("surface") || selected("sampling")) {
    const rhi_test::PhaseTimer phaseTimer("offscreen-fixture", failures);
    // Offscreen frame-graph execution: render into a color image, transition
    // COLOR_ATTACHMENT -> COPY_SOURCE, copy into the swap chain, and verify pixels.
    TextureDesc offscreenDesc;
    offscreenDesc.width = surfaceW;
    offscreenDesc.height = surfaceH;
    offscreenDesc.format = TextureFormat::RGBA8_Unorm;
    offscreenDesc.usage = static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                         static_cast<std::uint16_t>(TextureUsage::CopySource);
    TextureMemoryRequirements offscreenRequirements{};
    check(device->GetTextureMemoryRequirements(offscreenDesc, offscreenRequirements) &&
          offscreenRequirements.sizeBytes > 0 && offscreenRequirements.alignmentBytes > 0,
          "native offscreen texture allocation requirements reported");
    offscreen = device->CreateTexture(offscreenDesc);
    check(static_cast<bool>(offscreen), "offscreen color target created");
    for (int frame = 0; frame < 3; ++frame) {
        const CommandListHandle commandList = device->BeginCommandList();
        check(static_cast<bool>(commandList), "offscreen BeginCommandList");
        check(device->TransitionTexture(commandList, offscreen, TextureState::ColorAttachment),
              "offscreen transition to color attachment");
        check(device->TransitionTexture(commandList, depth, TextureState::DepthAttachment),
              "depth transition to depth attachment");
        check(device->BeginTextureRenderPass(commandList, offscreen, depth,
                                              rhi_test::ReferenceTriangle::clearColor),
              "begin offscreen render pass");
        device->SetViewport(commandList, surfaceW, surfaceH);
        device->SetPipeline(commandList, pipeline);
        device->SetPushConstants(commandList, identity, 64);
        device->BindVertexBuffer(commandList, vertexBuffer, sizeof(rhi_test::ReferenceTriangle::Vertex));
        device->BindIndexBuffer(commandList, indexBuffer);
        device->DrawIndexed(commandList, 3);
        device->EndRenderPass(commandList);
        check(device->TransitionTexture(commandList, offscreen, TextureState::CopySource),
              "offscreen transition to copy source");
        check(device->CopyTextureToSwapChain(commandList, offscreen, swapChain),
              "offscreen copy composite to swap chain");
        device->EndCommandList(commandList);
        const std::uint64_t fence = device->Submit(commandList);
        check(fence != 0, "offscreen frame submitted");
        if (frame == 1) {
            check(device->WaitForValue(fence), "offscreen frame fence completes");
            check(device->CompletedValue() >= fence, "offscreen fence advances completed serial");
            std::string report;
            const bool pixels = rhi_test::CheckRenderedPixels(*device, swapChain, surfaceW, surfaceH,
                                                               /*flipY=*/false, report);
            std::cout << "offscreen composite pixel verification: "
                      << (pixels ? "PASS" : "FAIL") << " | " << report << "\n";
            check(pixels, "offscreen image survives native copy into the swap chain");
        }
        check(device->Present(swapChain), "present offscreen composite");
    }
    }

    if (selected("sampling")) {
    const rhi_test::PhaseTimer phaseTimer("sampling", failures);
    // Horizon One H0.1B: render-to-texture -> shader-read -> sample to swap.
    // Red and green clears must produce distinct actual GPU pixel readbacks.
    // The shader does not use vertex colors, so a passing comparison proves
    // a real SRV and sampler path, not the legacy vertex-color pipeline.
    const auto sampledPs = device->CreateShader(
        ShaderStage::Pixel, black::horizon::shaders::kSampledPixelGlsl,
        sizeof(black::horizon::shaders::kSampledPixelGlsl)-1, "PSMain", "ps_5_0");
    check(static_cast<bool>(sampledPs), "H0.1B sampled GLSL shader ingested");
    if (sampledPs) {
        PipelineDesc sampledDesc=pipelineDesc;
        sampledDesc.pixelShader=sampledPs;
        sampledDesc.sampledColorTextureV1=true;
        const auto sampledPipeline=device->CreatePipeline(sampledDesc);
        check(static_cast<bool>(sampledPipeline), "H0.1B Vulkan sampled descriptor-set pipeline created");
        if(sampledPipeline){
            // H3.6B-004: capability-gated D32 GPU pixel proof.
            if (device->SupportsSampledDepth32V1()) {
                TextureDesc forbidden{};
                forbidden.width=8;forbidden.height=8;
                forbidden.format=TextureFormat::Depth32_Float;
                forbidden.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil) |
                                static_cast<std::uint16_t>(TextureUsage::Sampled);
                forbidden.mipLevels=2;
                check(!device->CreateTexture(forbidden),
                      "H3.6B sampled D32 with mipmaps refused");
                forbidden.mipLevels=1;
                forbidden.usage|=static_cast<std::uint16_t>(TextureUsage::Storage);
                check(!device->CreateTexture(forbidden),
                      "H3.6B sampled D32 with storage usage refused");
                std::string depthSampleReport;
                const bool depthSampleOk=rhi_test::VerifySampledDepthGpu(
                    *device,depth,swapChain,pipeline,sampledPipeline,
                    vertexBuffer,indexBuffer,surfaceW,surfaceH,false,depthSampleReport);
                std::cout<<"H3.6B sampled D32 GPU probe: "
                         <<(depthSampleOk?"PASS":"FAIL")<<" | "
                         <<depthSampleReport<<"\n";
                check(depthSampleOk,"H3.6B sampled D32 pixel readback");
            } else {
                std::cout<<"H3.6B sampled D32: unsupported on adapter; "
                            "GPU probe deliberately skipped\n";
            }
            if (device->SupportsSampledDepth32V1()) {
                std::string weatherReport;
                const bool weatherPass=rhi_test::VerifyWeatherDualGpuV1(
                    *device,depth,pipeline,pipelineDesc,
                    vertexBuffer,indexBuffer,surfaceW,surfaceH,
                    false,
                    black::horizon::shaders::kWeatherDualHdrDepthPixelGlsl,weatherReport);
                std::cout<<"H3.6B-005 HDR+D32 dual GPU oracle: "
                         <<(weatherPass?"PASS":"FAIL")<<" | "<<weatherReport<<"\n";
                check(weatherPass,
                      "H3.6B-005 actual HDR+D32 shader pixels match CPU weather oracle");
            }
            // H3.6B-006: three distinct fragment rays, sky and geometry,
            // against independent CPU off-axis forward-Z perspective math.
            if (device->SupportsSampledDepth32V1()) {
                std::string pixelReport;
                const bool pixelPass=rhi_test::VerifyWeatherPerPixelGpuV1(
                    *device,depth,pipeline,pipelineDesc,
                    vertexBuffer,indexBuffer,surfaceW,surfaceH,false,
                    black::horizon::shaders::kWeatherPerPixelGlsl,pixelReport);
                std::cout<<"H3.6B-006 per-pixel HDR fog oracle: "
                         <<(pixelPass?"PASS":"FAIL")<<" | "<<pixelReport<<"\n";
                check(pixelPass,
                    "H3.6B-006 multiple real GPU pixel results match CPU perspective weather");
            }
            bool sampledPipelineRetiredInFlight = false;
            TextureDesc sampledTextureDesc{};
            sampledTextureDesc.width=surfaceW;
            sampledTextureDesc.height=surfaceH;
            sampledTextureDesc.format=TextureFormat::RGBA8_Unorm;
            sampledTextureDesc.usage=
                static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                static_cast<std::uint16_t>(TextureUsage::Sampled);
            const auto sampledTexture=device->CreateTexture(sampledTextureDesc);
            check(static_cast<bool>(sampledTexture), "H0.1B RGBA8 sampled render target created");
            if(sampledTexture){
                for(int colorCase=0;colorCase<2;++colorCase) {
                    const float clearColor[4]={
                        colorCase==0?0.85f:0.08f,
                        colorCase==0?0.08f:0.85f,
                        0.13f,1.0f
                    };
                    const auto command=device->BeginCommandList();
                    check(static_cast<bool>(command), "H0.1B frame began");
                    if(!command)break;
                    check(device->TransitionTexture(command,sampledTexture,TextureState::ColorAttachment),
                          "H0.1B sampled texture as render target");
                    check(device->TransitionTexture(command,depth,TextureState::DepthAttachment),
                          "H0.1B shared depth ready");
                    check(device->BeginTextureRenderPass(command,sampledTexture,depth,clearColor),
                          "H0.1B source color pass");
                    device->EndRenderPass(command);
                    check(device->TransitionTexture(command,sampledTexture,TextureState::ShaderRead),
                          "H0.1B source transitions to shader-read");
                    const float swapClear[4]={0.0f,0.0f,0.0f,1.0f};
                    check(device->BeginRenderPass(command,swapChain,depth,swapClear),
                          "H0.1B destination graphics pass");
                    device->SetViewport(command,surfaceW,surfaceH);
                    device->SetPipeline(command,sampledPipeline);
                    device->SetPushConstants(command,identity,64);
                    // Existing non-sampled offscreen texture must be refused.
                    check(!device->BindSampledColorTextureV1(command,offscreen),
                          "H0.1B non-sampled resource rejected");
                    check(device->BindSampledColorTextureV1(command,sampledTexture),
                          "H0.1B Vulkan combined sampler descriptor bound");
                    device->BindVertexBuffer(command,vertexBuffer,
                        sizeof(rhi_test::ReferenceTriangle::Vertex));
                    device->BindIndexBuffer(command,indexBuffer);
                    device->DrawIndexed(command,3);
                    device->EndRenderPass(command);
                    device->EndCommandList(command);
                    const auto signal=device->Submit(command);
                    check(signal && device->WaitForValue(signal),
                          "H0.1B completed GPU sampling frame");
                    std::uint32_t x=0,y=0;
                    rhi_test::ReferenceTriangle::CentroidPixel(surfaceW,surfaceH,false,x,y);
                    std::vector<std::uint8_t> sample;
                    const bool read=device->ReadSwapChainPixels(
                        swapChain,x,y,1,1,sample);
                    check(read && sample.size()>=3,"H0.1B GPU sampled pixel readback");
                    if(read && sample.size()>=3){
                        const bool colorsDiffer=colorCase==0
                            ? sample[0]>180 && sample[1]<55
                            : sample[1]>180 && sample[0]<55;
                        check(colorsDiffer, "H0.1B sampled pixel changes from red to green");
                        std::cout<<"H0.1B GPU sample case "<<colorCase<<": "
                                 <<int(sample[0])<<","<<int(sample[1])
                                 <<","<<int(sample[2])<<"\n";
                    }
                    check(device->Present(swapChain),"H0.1B sample presented");
                }
                // H0.1C.2: one versioned, backend-neutral binding at
                // logical slot 3 -> HLSL t3/s3 or Vulkan set 0 binding 3.
                GraphicsResourceBindingV1 layoutBinding{};
                layoutBinding.binding=3;
                GraphicsResourceLayoutV1 layoutV1{1,&layoutBinding,1};
                { GraphicsResourceBindingV1 afBinding{}; GraphicsResourceLayoutV1 afLayout{1,&afBinding,1};
                  for(auto level:{1u,2u,4u,8u,16u}){afBinding.maxAnisotropy=level;check(ValidateGraphicsResourceLayoutV1(afLayout),"valid anisotropy level");}
                  for(auto level:{0u,3u,17u}){afBinding.maxAnisotropy=level;check(!ValidateGraphicsResourceLayoutV1(afLayout),"invalid anisotropy level");}
                  afBinding.maxAnisotropy=4;afBinding.kind=GraphicsResourceKindV1::SampledTextureCube;check(!ValidateGraphicsResourceLayoutV1(afLayout),"anisotropy restricted to 2D"); }
                check(ValidateGraphicsResourceLayoutV1(layoutV1),
                      "H0.1C.2 valid versioned binding layout");
                GraphicsResourceLayoutV1 invalidLayout=layoutV1;
                invalidLayout.version=99;
                check(!ValidateGraphicsResourceLayoutV1(invalidLayout),
                      "H0.1C.2 invalid ABI version rejected");
                GraphicsResourceBindingV1 duplicated[2]={layoutBinding,layoutBinding};
                invalidLayout={1,duplicated,2};
                check(!ValidateGraphicsResourceLayoutV1(invalidLayout),
                      "H0.1C.2 duplicate resource numbers rejected");
                const auto layoutPs=device->CreateShader(
                    ShaderStage::Pixel, black::horizon::shaders::kSampledLayoutPixelGlsl,
                    sizeof(black::horizon::shaders::kSampledLayoutPixelGlsl)-1,
                    "PSMain","ps_5_0");
                check(static_cast<bool>(layoutPs),
                      "H0.1C.2 nonzero-slot shader compiled");
                if(layoutPs){
                    PipelineDesc layoutDesc=pipelineDesc;
                    layoutDesc.pixelShader=layoutPs;
                    layoutDesc.graphicsResourceLayoutV1=&layoutV1;
                    const auto layoutPipeline=device->CreatePipeline(layoutDesc);
                    check(static_cast<bool>(layoutPipeline),
                          "H0.1C.2 versioned sampled layout pipeline created");
                    PipelineDesc invalidDesc=layoutDesc;
                    invalidDesc.sampledColorTextureV1=true;
                    check(!device->CreatePipeline(invalidDesc),
                          "H0.1C.2 mixed legacy and versioned layout rejected");
                    GraphicsResourceBindingV1 futureBinding=layoutBinding;
                    futureBinding.kind=GraphicsResourceKindV1::UniformBuffer;
                    GraphicsResourceLayoutV1 futureLayout{1,&futureBinding,1};
                    check(IsGraphicsUniformOnlyLayoutV1(futureLayout),
                          "H3.2 uniform-only graphics layout is explicitly supported");
                    GraphicsResourceBindingV1 unsupportedBinding=layoutBinding;
                    unsupportedBinding.kind=
                        GraphicsResourceKindV1::ReadOnlyStorageBuffer;
                    GraphicsResourceLayoutV1 unsupportedLayout{
                        1,&unsupportedBinding,1};
                    invalidDesc=layoutDesc;
                    invalidDesc.graphicsResourceLayoutV1=&unsupportedLayout;
                    check(!device->CreatePipeline(invalidDesc),
                          "H3.2 unsupported graphics storage layout still fails closed");
                    // Native pipeline must own the logical binding number,
                    // not retain a pointer to the caller's stack descriptor.
                    layoutBinding.binding=8;
                    if(layoutPipeline){
                        // Source remains green after the two-color pixel test.
                        const auto command=device->BeginCommandList();
                        check(static_cast<bool>(command),
                              "H0.1C.2 versioned draw command began");
                        if(command){
                            check(device->TransitionTexture(command,depth,TextureState::DepthAttachment),
                                  "H0.1C.2 depth state valid");
                            const float clear[4]={0,0,0,1};
                            check(device->BeginRenderPass(command,swapChain,depth,clear),
                                  "H0.1C.2 destination pass began");
                            device->SetViewport(command,surfaceW,surfaceH);
                            device->SetPipeline(command,layoutPipeline);
                            device->SetPushConstants(command,identity,64);
                            check(!device->BindSampledColorTextureV1(command,sampledTexture),
                                  "H0.1C.2 legacy slot 0 rejected on layout slot 3");
                            check(!device->BindGraphicsTexture2DV1(command,0,sampledTexture),
                                  "H0.1C.2 wrong declared binding rejected");
                            check(device->BindGraphicsTexture2DV1(command,3,sampledTexture),
                                  "H0.1C.2 logical texture binding 3 bound");
                            device->BindVertexBuffer(command,vertexBuffer,
                                sizeof(rhi_test::ReferenceTriangle::Vertex));
                            device->BindIndexBuffer(command,indexBuffer);
                            device->DrawIndexed(command,3);
                            device->EndRenderPass(command);
                            device->EndCommandList(command);
                            const auto fence=device->Submit(command);
                            check(fence && device->WaitForValue(fence),
                                  "H0.1C.2 graphics binding 3 GPU completed");
                            std::uint32_t x=0,y=0;
                            rhi_test::ReferenceTriangle::CentroidPixel(
                                surfaceW,surfaceH,false,x,y);
                            std::vector<std::uint8_t> pixels;
                            const bool read=device->ReadSwapChainPixels(
                                swapChain,x,y,1,1,pixels);
                            check(read && pixels.size()>=3 &&
                                  pixels[1]>180 && pixels[0]<55,
                                  "H0.1C.2 GPU sampled green at nonzero binding");
                            if(read && pixels.size()>=3)
                                std::cout<<"H0.1C.2 binding=3 GPU pixel: "
                                    <<int(pixels[0])<<","<<int(pixels[1])
                                    <<","<<int(pixels[2])<<"\n";
                            check(device->Present(swapChain),
                                  "H0.1C.2 frame presented");
                        }
                        device->Destroy(layoutPipeline);
                    }
                    device->Destroy(layoutPs);
                }
                // H0.1B descriptor immutability: two texture bindings and
                // two draws in ONE GPU submission. Updating the second set
                // must not change the first draw's sampled texture.
                const auto secondTexture=device->CreateTexture(sampledTextureDesc);
                check(static_cast<bool>(secondTexture),
                      "H0.1B second independently sampleable image created");
                if(secondTexture){
                    const float red[4]={0.90f,0.05f,0.10f,1.0f};
                    const float black[4]={0.0f,0.0f,0.0f,1.0f};
                    const auto command=device->BeginCommandList();
                    check(static_cast<bool>(command),"H0.1B two-draw frame began");
                    if(command){
                        check(device->TransitionTexture(command,secondTexture,TextureState::ColorAttachment),
                              "H0.1B second image transition to render target");
                        check(device->TransitionTexture(command,depth,TextureState::DepthAttachment),
                              "H0.1B two-draw depth ready");
                        check(device->BeginTextureRenderPass(command,secondTexture,depth,red),
                              "H0.1B second source cleared red");
                        device->EndRenderPass(command);
                        check(device->TransitionTexture(command,secondTexture,TextureState::ShaderRead),
                              "H0.1B red image shader-read ready");
                        check(device->BeginRenderPass(command,swapChain,depth,black),
                              "H0.1B two-draw swapchain pass");
                        device->SetViewport(command,surfaceW,surfaceH);
                        device->SetPipeline(command,pipeline);
                        check(!device->BindSampledColorTextureV1(command,sampledTexture),
                              "H0.1B untextured pipeline rejects texture bind");
                        device->SetPipeline(command,sampledPipeline);
                        device->BindVertexBuffer(command,vertexBuffer,
                            sizeof(rhi_test::ReferenceTriangle::Vertex));
                        device->BindIndexBuffer(command,indexBuffer);
                        float left[16];
                        float right[16];
                        std::memcpy(left,identity,sizeof(left));
                        std::memcpy(right,identity,sizeof(right));
                        left[12]=-0.55f;
                        right[12]=0.55f;
                        device->SetPushConstants(command,left,64);
                        check(device->BindSampledColorTextureV1(command,sampledTexture),
                              "H0.1B first immutable descriptor snapshot bound");
                        device->DrawIndexed(command,3);
                        // Force a second graphics descriptor pool page while
                        // the first draw still references the first snapshot.
                        for (int snapshot=0;snapshot<40;++snapshot)
                            check(device->BindSampledColorTextureV1(command,
                                snapshot%2 ? sampledTexture : secondTexture),
                                "H0.1B descriptor page grows without invalidating prior draw");
                        device->SetPushConstants(command,right,64);
                        check(device->BindSampledColorTextureV1(command,secondTexture),
                              "H0.1B second immutable descriptor snapshot bound");
                        device->DrawIndexed(command,3);
                        device->EndRenderPass(command);
                        device->EndCommandList(command);
                        const auto fence=device->Submit(command);
                        // Deliberately retire the second sampled image while
                        // its descriptor is still referenced by in-flight GPU
                        // commands. Fence retirement must preserve its view.
                        device->Destroy(secondTexture);
                        // Pipeline retirement also owns the sampler, set
                        // layout, and both descriptor pool pages. All must
                        // survive until the submitted frame completes.
                        device->Destroy(sampledPipeline);
                        sampledPipelineRetiredInFlight = true;
                        check(fence && device->WaitForValue(fence),
                              "H0.1B in-flight sampled image safely retired");
                        const std::uint32_t y=surfaceH/2;
                        std::vector<std::uint8_t> greenPixel, redPixel;
                        const bool greenRead=device->ReadSwapChainPixels(
                            swapChain,surfaceW*24/100,y,1,1,greenPixel);
                        const bool redRead=device->ReadSwapChainPixels(
                            swapChain,surfaceW*76/100,y,1,1,redPixel);
                        check(greenRead && greenPixel.size()>=3 &&
                              greenPixel[1]>180 && greenPixel[0]<55,
                              "H0.1B earlier draw retains its GREEN descriptor");
                        check(redRead && redPixel.size()>=3 &&
                              redPixel[0]>180 && redPixel[1]<55,
                              "H0.1B later draw uses its own RED descriptor");
                        if(greenRead && redRead && greenPixel.size()>=3 && redPixel.size()>=3)
                            std::cout<<"H0.1B same-frame descriptor snapshots: left="
                                <<int(greenPixel[0])<<","<<int(greenPixel[1])
                                <<" right="<<int(redPixel[0])<<","<<int(redPixel[1])<<"\n";
                        check(device->Present(swapChain),"H0.1B two-draw frame presented");
                    }
                }
                device->Destroy(sampledTexture);
            }
            if (!sampledPipelineRetiredInFlight) device->Destroy(sampledPipeline);
        }
        device->Destroy(sampledPs);
    }


    // H0.1C.3: a single draw consumes TWO graphics textures and a
    // descriptor-backed fragment uniform buffer. Draws within one command
    // buffer use different uniform snapshots (with shared texture handles).
    {
        const GraphicsResourceBindingV1 resources[3] = {
            {3,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment},
            {5,GraphicsResourceKindV1::UniformBuffer,GraphicsResourceStageV1::Fragment},
            {7,GraphicsResourceKindV1::SampledTexture2D,GraphicsResourceStageV1::Fragment}
        };
        const GraphicsResourceLayoutV1 resourceLayout{1,resources,3};
        check(ValidateGraphicsResourceLayoutV1(resourceLayout) &&
              IsGraphicsTextureLightLayoutV1(resourceLayout),
              "H0.1C.3 multi-resource layout accepted");
        const auto shader=device->CreateShader(ShaderStage::Pixel,
            black::horizon::shaders::kTextureLightPixelGlsl,
            sizeof(black::horizon::shaders::kTextureLightPixelGlsl)-1,
            "PSMain","ps_5_0");
        check(static_cast<bool>(shader),"H0.1C.3 multi-resource pixel shader");
        if(shader){
            PipelineDesc multiDesc=pipelineDesc;
            // Overlapping right-side stress draws must show the LAST
            // buffer's weights rather than being masked by depth testing.
            multiDesc.depthTest=false;
            multiDesc.depthWrite=false;
            multiDesc.pixelShader=shader;
            multiDesc.graphicsResourceLayoutV1=&resourceLayout;
            const auto multiPipeline=device->CreatePipeline(multiDesc);
            check(static_cast<bool>(multiPipeline),"H0.1C.3 multi-resource GPU pipeline");
            if(multiPipeline){
                TextureDesc texDesc{};
                texDesc.width=surfaceW;texDesc.height=surfaceH;
                texDesc.format=TextureFormat::RGBA8_Unorm;
                texDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                              static_cast<std::uint16_t>(TextureUsage::Sampled);
                const auto greenTex=device->CreateTexture(texDesc);
                const auto redTex=device->CreateTexture(texDesc);
                check(greenTex && redTex,"H0.1C.3 two live sampled GPU textures");
                alignas(16) float weightsLeft[64]={.75f,.25f};
                alignas(16) float weightsRight[64]={.25f,.75f};
                BufferDesc uniformDesc{};
                uniformDesc.sizeBytes=256;
                uniformDesc.usage=static_cast<std::uint16_t>(BufferUsage::Uniform);
                uniformDesc.residency=MemoryResidency::HostVisible;
                uniformDesc.initialData=weightsLeft;
                const auto leftUniform=device->CreateBuffer(uniformDesc);
                uniformDesc.initialData=weightsRight;
                const auto rightUniform=device->CreateBuffer(uniformDesc);
                check(leftUniform && rightUniform,
                      "H0.1C.3 two GPU uniform buffers with different light weights");
                if(greenTex && redTex && leftUniform && rightUniform){
                    const float greenClear[4]={.08f,.85f,.13f,1.0f};
                    const float redClear[4]={.90f,.05f,.10f,1.0f};
                    const float black[4]={0,0,0,1};
                    auto command=device->BeginCommandList();
                    check(static_cast<bool>(command),"H0.1C.3 command list");
                    if(command){
                        check(device->TransitionTexture(command,depth,TextureState::DepthAttachment),
                              "H0.1C.3 depth attachment ready");
                        check(device->TransitionTexture(command,greenTex,TextureState::ColorAttachment),
                              "H0.1C.3 green source attachment");
                        check(device->BeginTextureRenderPass(command,greenTex,depth,greenClear),
                              "H0.1C.3 clear green source");
                        device->EndRenderPass(command);
                        check(device->TransitionTexture(command,greenTex,TextureState::ShaderRead),
                              "H0.1C.3 green source shader-read");
                        check(device->TransitionTexture(command,redTex,TextureState::ColorAttachment),
                              "H0.1C.3 red source attachment");
                        check(device->BeginTextureRenderPass(command,redTex,depth,redClear),
                              "H0.1C.3 clear red source");
                        device->EndRenderPass(command);
                        check(device->TransitionTexture(command,redTex,TextureState::ShaderRead),
                              "H0.1C.3 red source shader-read");
                        check(device->BeginRenderPass(command,swapChain,depth,black),
                              "H0.1C.3 destination pass");
                        device->SetViewport(command,surfaceW,surfaceH);
                        device->SetPipeline(command,multiPipeline);
                        device->BindVertexBuffer(command,vertexBuffer,
                            sizeof(rhi_test::ReferenceTriangle::Vertex));
                        device->BindIndexBuffer(command,indexBuffer);
                        float left[16],right[16];
                        std::memcpy(left,identity,64);std::memcpy(right,identity,64);
                        left[12]=-.55f;right[12]=.55f;
                        device->SetPushConstants(command,left,64);
                        check(!device->BindGraphicsTexture2DV1(command,5,greenTex),
                              "H0.1C.3 texture cannot occupy uniform binding");
                        check(!device->BindGraphicsUniformBufferV1(command,3,leftUniform),
                              "H0.1C.3 uniform cannot occupy texture binding");
                        check(!device->BindGraphicsUniformBufferV1(command,5,vertexBuffer),
                              "H0.1C.3 vertex buffer rejected as uniform");
                        check(device->BindGraphicsTexture2DV1(command,3,greenTex),
                              "H0.1C.3 green bound at texture slot 3");
                        check(device->BindGraphicsTexture2DV1(command,7,redTex),
                              "H0.1C.3 red bound at texture slot 7");
                        // Missing uniform must refuse the draw. DrawIndexed is a
                        // void API; the backend sets LastError and emits no draw.
                        device->DrawIndexed(command,3);
                        const std::string missingUniformError=device->LastError();
                        check(missingUniformError.find("uniform")!=std::string::npos,
                              "H0.1C.3 incomplete binding refuses draw");
                        check(device->BindGraphicsUniformBufferV1(command,5,leftUniform),
                              "H0.1C.3 left GPU uniform bound at slot 5");
                        device->DrawIndexed(command,3);
                        device->SetPushConstants(command,right,64);
                        // 352 recorded multi-resource draws consume 1056
                        // immutable D3D12 descriptors (crosses its 1024-slot
                        // page) and several Vulkan 32-set pool pages.
                        // Alternate uniform colors and end with the RED one.
                        for (int n=0;n<352;++n) {
                            check(device->BindGraphicsUniformBufferV1(command,5,
                                (n&1) ? rightUniform : leftUniform),
                                "H0.1C.3 bind material/light snapshot during page growth");
                            device->DrawIndexed(command,3);
                        }
                        check(device->BindGraphicsUniformBufferV1(command,5,rightUniform),
                              "H0.1C.3 right GPU uniform bound independently");
                        device->DrawIndexed(command,3);
                        device->EndRenderPass(command);
                        device->EndCommandList(command);
                        const auto fence=device->Submit(command);
                        // Resource destruction after submit must not invalidate
                        // descriptors already consumed by in-flight GPU draws.
                        device->Destroy(redTex);
                        device->Destroy(rightUniform);
                        check(fence && device->WaitForValue(fence),
                              "H0.1C.3 two-draw GPU fence and safe retirement");
                        std::vector<std::uint8_t> lp,rp;
                        const std::uint32_t y=surfaceH/2;
                        const bool leftRead=device->ReadSwapChainPixels(swapChain,
                            surfaceW*24/100,y,1,1,lp);
                        const bool rightRead=device->ReadSwapChainPixels(swapChain,
                            surfaceW*76/100,y,1,1,rp);
                        check(leftRead && lp.size()>=3 && lp[0]>60 && lp[0]<95 &&
                              lp[1]>150 && lp[1]<185,
                              "H0.1C.3 first draw blends textures with 75% GREEN light");
                        check(rightRead && rp.size()>=3 && rp[0]>160 && rp[0]<195 &&
                              rp[1]>50 && rp[1]<80,
                              "H0.1C.3 second draw blends textures with 75% RED light");
                        if(leftRead && rightRead && lp.size()>=3 && rp.size()>=3)
                            std::cout<<"H0.1C.3 "+std::string("Vulkan")+" left="
                                <<int(lp[0])<<","<<int(lp[1])<<","<<int(lp[2])
                                <<" right="<<int(rp[0])<<","<<int(rp[1])<<","
                                <<int(rp[2])<<"\n";
                        check(device->Present(swapChain),"H0.1C.3 presented");
                    } else {
                        device->Destroy(redTex);
                        device->Destroy(rightUniform);
                    }
                } else {
                    if(redTex)device->Destroy(redTex);
                    if(rightUniform)device->Destroy(rightUniform);
                }
                if(greenTex)device->Destroy(greenTex);
                if(leftUniform)device->Destroy(leftUniform);
                device->Destroy(multiPipeline);
            }
            device->Destroy(shader);
        }
    }


    }

    if (selected("environment")) {
    const rhi_test::PhaseTimer phaseTimer("environment", failures);
    // Horizon One H0.2A: GPU-written linear HDR >1.0, raw half-float
    // readback BEFORE tone mapping, then sample HDR and display-map to RGBA8.
    {
        const auto radianceShader=device->CreateShader(ShaderStage::Pixel,
            black::horizon::shaders::kHdrRadiancePixelGlsl,
            sizeof(black::horizon::shaders::kHdrRadiancePixelGlsl)-1,
            "PSMain","ps_5_0");
        const auto toneShader=device->CreateShader(ShaderStage::Pixel,
            black::horizon::shaders::kHdrTonePixelGlsl,
            sizeof(black::horizon::shaders::kHdrTonePixelGlsl)-1,
            "PSMain","ps_5_0");
        check(radianceShader && toneShader,
              "H0.2A HDR radiance and tone-map shaders compiled");
        if(radianceShader && toneShader){
            PipelineDesc hdrPipelineDesc=pipelineDesc;
            hdrPipelineDesc.renderTargetFormats[0]=TextureFormat::RGBA16_Float;
            hdrPipelineDesc.pixelShader=radianceShader;
            const auto hdrPipeline=device->CreatePipeline(hdrPipelineDesc);
            PipelineDesc toneDesc=pipelineDesc;
            toneDesc.pixelShader=toneShader;
            toneDesc.sampledColorTextureV1=true;
            const auto tonePipeline=device->CreatePipeline(toneDesc);
            check(hdrPipeline && tonePipeline,
                  "H0.2A HDR render pipeline and RGBA8 tone-map pipeline created");
            constexpr std::uint32_t hdrW=64,hdrH=64,bytesPerRow=512;
            TextureDesc hdrTexDesc{};
            hdrTexDesc.width=hdrW;hdrTexDesc.height=hdrH;
            hdrTexDesc.format=TextureFormat::RGBA16_Float;
            hdrTexDesc.usage=static_cast<std::uint16_t>(TextureUsage::RenderTarget) |
                static_cast<std::uint16_t>(TextureUsage::Sampled) |
                static_cast<std::uint16_t>(TextureUsage::CopySource);
            TextureMemoryRequirements hdrReq{};
            check(device->GetTextureMemoryRequirements(hdrTexDesc,hdrReq) &&
                  hdrReq.sizeBytes>0,"H0.2A RGBA16_Float memory requirements");
            const auto hdrTex=device->CreateTexture(hdrTexDesc);
            TextureDesc hdrDepthDesc{};
            hdrDepthDesc.width=hdrW;hdrDepthDesc.height=hdrH;
            hdrDepthDesc.format=TextureFormat::Depth32_Float;
            hdrDepthDesc.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
            const auto hdrDepth=device->CreateTexture(hdrDepthDesc);
            BufferDesc hdrReadbackDesc{};
            hdrReadbackDesc.sizeBytes=static_cast<std::uint64_t>(bytesPerRow)*hdrH;
            hdrReadbackDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
            hdrReadbackDesc.residency=MemoryResidency::Readback;
            const auto hdrReadback=device->CreateBuffer(hdrReadbackDesc);
            check(hdrTex && hdrDepth && hdrReadback,
                  "H0.2A native HDR color/depth/readback resources allocated");
            if(hdrPipeline && tonePipeline && hdrTex && hdrDepth && hdrReadback){
                const auto command=device->BeginCommandList();
                check(static_cast<bool>(command),"H0.2A command list created");
                if(command){
                    const float black[4]={0,0,0,1};
                    check(device->TransitionTexture(command,hdrTex,TextureState::ColorAttachment),
                          "H0.2A HDR render target transition");
                    check(device->TransitionTexture(command,hdrDepth,TextureState::DepthAttachment),
                          "H0.2A HDR depth transition");
                    check(device->BeginTextureRenderPass(command,hdrTex,hdrDepth,black),
                          "H0.2A HDR offscreen render pass");
                    device->SetViewport(command,hdrW,hdrH);
                    device->SetPipeline(command,hdrPipeline);
                    device->SetPushConstants(command,identity,64);
                    device->BindVertexBuffer(command,vertexBuffer,
                        sizeof(rhi_test::ReferenceTriangle::Vertex));
                    device->BindIndexBuffer(command,indexBuffer);
                    device->DrawIndexed(command,3);
                    device->EndRenderPass(command);
                    check(device->TransitionTexture(command,hdrTex,TextureState::CopySource),
                          "H0.2A HDR pixels transition to readback");
                    check(device->CopyTextureToBuffer(command,hdrTex,hdrReadback,0,bytesPerRow),
                          "H0.2A copy 8-byte RGBA16 texels into readback");
                    check(device->TransitionBuffer(command,hdrReadback,BufferState::HostRead),
                          "H0.2A readback enters HostRead state");
                    check(device->TransitionTexture(command,hdrTex,TextureState::ShaderRead),
                          "H0.2A HDR texture transitions to shader read");
                    check(device->TransitionTexture(command,depth,TextureState::DepthAttachment),
                          "H0.2A swapchain depth ready");
                    check(device->BeginRenderPass(command,swapChain,depth,black),
                          "H0.2A SDR presentation render pass");
                    device->SetViewport(command,surfaceW,surfaceH);
                    device->SetPipeline(command,tonePipeline);
                    device->SetPushConstants(command,identity,64);
                    check(device->BindSampledColorTextureV1(command,hdrTex),
                          "H0.2A sample real RGBA16_Float texture");
                    device->BindVertexBuffer(command,vertexBuffer,
                        sizeof(rhi_test::ReferenceTriangle::Vertex));
                    device->BindIndexBuffer(command,indexBuffer);
                    device->DrawIndexed(command,3);
                    device->EndRenderPass(command);
                    device->EndCommandList(command);
                    const auto fence=device->Submit(command);
                    check(fence && device->WaitForValue(fence),
                          "H0.2A HDR and tone-map GPU submission completed");
                    std::array<std::uint16_t,4> half{};
                    const std::uint64_t centerOffset =
                        static_cast<std::uint64_t>(hdrH/2)*bytesPerRow + (hdrW/2)*8u;
                    const bool readHalf=device->ReadBuffer(
                        hdrReadback,centerOffset,half.data(),sizeof(half));
                    check(readHalf && half[0]==0x4400 && half[1]==0x3c00 &&
                          half[2]==0x3400 && half[3]==0x3c00,
                          "H0.2A RAW half floats preserve HDR 4.0,1.0,0.25,1.0");
                    std::uint32_t x=0,y=0;
                    rhi_test::ReferenceTriangle::CentroidPixel(
                        surfaceW,surfaceH,false,x,y);
                    std::vector<std::uint8_t> pixels;
                    const bool read=device->ReadSwapChainPixels(swapChain,x,y,1,1,pixels);
                    check(read && pixels.size()>=3 &&
                          pixels[0]>=201 && pixels[0]<=207 &&
                          pixels[1]>=125 && pixels[1]<=131 &&
                          pixels[2]>=48 && pixels[2]<=54,
                          "H0.2A Reinhard tone map yields 204,128,51");
                    if(readHalf && read && pixels.size()>=3)
                        std::cout<<"H0.2A Vulkan HDR raw half="
                            <<half[0]<<","<<half[1]<<","<<half[2]
                            <<" mapped="<<int(pixels[0])<<","<<int(pixels[1])
                            <<","<<int(pixels[2])<<"\n";
                    check(device->Present(swapChain),"H0.2A tone-mapped frame presented");
                }
            }
            if(hdrReadback)device->Destroy(hdrReadback);
            if(hdrDepth)device->Destroy(hdrDepth);
            if(hdrTex)device->Destroy(hdrTex);
            if(hdrPipeline)device->Destroy(hdrPipeline);
            if(tonePipeline)device->Destroy(tonePipeline);
        }
        if(radianceShader)device->Destroy(radianceShader);
        if(toneShader)device->Destroy(toneShader);
    }

    // H3.2 / BH-040: physical-atmosphere transmittance LUT.
    {
        std::string atmosphereReport;
        const bool atmosphereLutVerified =
            rhi_test::VerifyAtmosphereTransmittanceLut(
                *device,pipelineDesc,indexBuffer,identity,
                black::horizon::shaders::kAtmosphereTransmittancePixelGlsl,
                sizeof(black::horizon::shaders::kAtmosphereTransmittancePixelGlsl)-1,
                black::horizon::shaders::kAtmosphereMultipleScatteringPixelGlsl,
                sizeof(black::horizon::shaders::kAtmosphereMultipleScatteringPixelGlsl)-1,
                black::horizon::shaders::kAtmosphereSkyViewPixelGlsl,
                sizeof(black::horizon::shaders::kAtmosphereSkyViewPixelGlsl)-1,
                black::horizon::shaders::kAtmosphereBackgroundPixelGlsl,
                sizeof(black::horizon::shaders::kAtmosphereBackgroundPixelGlsl)-1,
                atmosphereReport);
        if (!atmosphereLutVerified)
            std::cerr<<"H3.2 Vulkan atmosphere LUT error: "
                     <<atmosphereReport<<"\n";
        check(atmosphereLutVerified,
              "H3.2 native RGBA16F transmittance LUT matches CPU atmosphere oracle");
        if (atmosphereLutVerified)
            std::cout<<"H3.2 Vulkan atmosphere LUT: "
                     <<atmosphereReport<<"\n";
    }

    // H0.2B real cube image: six HDR faces, two mips, typed direction sampling.
    {
        std::string cubeReport;
        const bool cubeVerified = rhi_test::VerifyHdrCubeFaceMips(
            *device, pipelineDesc, swapChain, depth, indexBuffer,
            surfaceW, surfaceH, identity, false,
            black::horizon::shaders::kCubeLod0PixelGlsl,
            sizeof(black::horizon::shaders::kCubeLod0PixelGlsl)-1,
            black::horizon::shaders::kCubeLod1PixelGlsl,
            sizeof(black::horizon::shaders::kCubeLod1PixelGlsl)-1,
            cubeReport);
        if (!cubeVerified)
            std::cerr << "H0.2B Vulkan GPU cube verification error: "
                      << cubeReport << "\n";
        check(cubeVerified, "H0.2B six HDR cube faces and mip1 sampled on native GPU");
        if (cubeVerified)
            std::cout << "H0.2B Vulkan GPU cube:"
                      << cubeReport << "\n";
    }

    // H0.2C.1: prove CPU-sourced HDR subresource data really reaches
    // all 6 cube faces and both mips (no GPU face clear/render).
    {
        std::string importedCubeReport;
        const bool uploaded = rhi_test::VerifyHdrCubeFaceMips(
            *device, pipelineDesc, swapChain, depth, indexBuffer,
            surfaceW, surfaceH, identity, false,
            black::horizon::shaders::kCubeLod0PixelGlsl,
            sizeof(black::horizon::shaders::kCubeLod0PixelGlsl)-1,
            black::horizon::shaders::kCubeLod1PixelGlsl,
            sizeof(black::horizon::shaders::kCubeLod1PixelGlsl)-1,
            importedCubeReport, true);
        if (!uploaded)
            std::cerr << "H0.2C.1 Vulkan CPU HDR cubemap upload FAIL: "
                      << importedCubeReport << "\n";
        check(uploaded, "H0.2C.1 12 real HDR cube face/mip CPU uploads GPU-verified");
        if (uploaded)
            std::cout << "H0.2C.1 Vulkan CPU HDR cubemap:"
                      << importedCubeReport << "\n";
    }

    // H0.2C.2 end-to-end: decoded RGB32F equirectangular sky data is
    // converted into aligned RGBA16F cubemap texels and then GPU-uploaded.
    {
        std::vector<float> hdrPixels(16u*8u*3u);
        for (std::size_t i=0;i<hdrPixels.size();i+=3) {
            hdrPixels[i]=4.0f; hdrPixels[i+1]=1.0f;
            hdrPixels[i+2]=0.25f;
        }
        black::horizon::PreparedHdrCube prepared;
        std::string conversionError;
        const bool converted = black::horizon::PrepareHdrCubeFromEquirectangular(
            hdrPixels,16,8,64,2,prepared,conversionError);
        check(converted,"H0.2C.2 equirectangular RGB32F environment prepared");
        if (converted) {
            std::string hdrEnvironmentReport;
            const bool gpuVerified=rhi_test::VerifyHdrCubeFaceMips(
                *device,pipelineDesc,swapChain,depth,indexBuffer,
                surfaceW,surfaceH,identity,false,
                black::horizon::shaders::kCubeLod0PixelGlsl,
                sizeof(black::horizon::shaders::kCubeLod0PixelGlsl)-1,
                black::horizon::shaders::kCubeLod1PixelGlsl,
                sizeof(black::horizon::shaders::kCubeLod1PixelGlsl)-1,
                hdrEnvironmentReport,true,&prepared);
            if (!gpuVerified)
                std::cerr << "H0.2C.2 Vulkan RGB32F env -> GPU FAIL: "
                          << hdrEnvironmentReport << "\n";
            check(gpuVerified,
                  "H0.2C.2 prepared equirect HDR environment GPU readback");
            if (gpuVerified)
                std::cout << "H0.2C.2 Vulkan GPU equirect HDRI:"
                          << hdrEnvironmentReport << "\n";
        } else {
            std::cerr << "H0.2C.2 HDR env prep: " << conversionError << "\n";
        }
    }

    // H0.2C.3A: exercise a REAL disk-backed, binary Radiance .hdr file,
    // decode RGBE+RLE, convert to an HDR cube and sample on native GPU.
    {
        const auto encoded = rhi_test::MakeRadianceRleFixture(
            16,8,{},std::array<std::uint8_t,4>{255,63,15,130});
        black::horizon::DecodedRadianceHdr decodedFile;
        std::string hdrFileError;
        const bool loaded = rhi_test::LoadTemporaryRadianceFixture(
            encoded,decodedFile,hdrFileError);
        check(loaded,"H0.2C.3A Radiance .hdr file parsed from disk");
        if (!loaded)
            std::cerr << "H0.2C.3A Vulkan .hdr decoder: "
                      << hdrFileError << "\n";
        if (loaded) {
            black::horizon::PreparedHdrCube cubeAsset;
            const bool prepared=black::horizon::PrepareHdrCubeFromEquirectangular(
                decodedFile.rgb32f,decodedFile.width,decodedFile.height,
                64,2,cubeAsset,hdrFileError);
            check(prepared,"H0.2C.3A decoded Radiance file prepared for Cube");
            if (prepared) {
                std::string pixelReport;
                const bool readback=rhi_test::VerifyHdrCubeFaceMips(
                    *device,pipelineDesc,swapChain,depth,indexBuffer,
                    surfaceW,surfaceH,identity,false,
                    black::horizon::shaders::kCubeLod0PixelGlsl,
                    sizeof(black::horizon::shaders::kCubeLod0PixelGlsl)-1,
                    black::horizon::shaders::kCubeLod1PixelGlsl,
                    sizeof(black::horizon::shaders::kCubeLod1PixelGlsl)-1,
                    pixelReport,true,&cubeAsset);
                check(readback,"H0.2C.3A file-backed Radiance HDR -> GPU pixels");
                if (!readback)
                    std::cerr << "H0.2C.3A Vulkan file HDR GPU: "
                              << pixelReport << "\n";
                else
                    std::cout << "H0.2C.3A Vulkan file HDR -> GPU:"
                              << pixelReport << "\n";
            }
        }
    }

    // H0.2C.3B.2: a single fragment draw combines an RGBA8 material
    // Texture2D, HDR TextureCube and descriptor-backed light UBO.
    {
        std::string environmentReport;
        const bool verified=rhi_test::VerifyEnvironmentMaterialBinding(
            *device,pipelineDesc,swapChain,depth,indexBuffer,
            surfaceW,surfaceH,identity,
            black::horizon::shaders::kEnvironmentMaterialPixelGlsl,
            sizeof(black::horizon::shaders::kEnvironmentMaterialPixelGlsl)-1,
            environmentReport);
        check(verified,"H0.2C.3B.2 GPU mixed Cube/material/light binding");
        if (!verified)
            std::cerr<<"H0.2C.3B.2 Vulkan mixed GPU: "<<environmentReport<<"\n";
        else
            std::cout<<"H0.2C.3B.2 Vulkan mixed GPU: "<<environmentReport<<"\n";
    }

    // Exercise the SAME logical resources in a shuffled declaration order.
    // Descriptor table packing must follow declared kinds, not register order.
    {
        std::string shuffledReport;
        const bool shuffled=rhi_test::VerifyEnvironmentMaterialBinding(
            *device,pipelineDesc,swapChain,depth,indexBuffer,
            surfaceW,surfaceH,identity,
            black::horizon::shaders::kEnvironmentMaterialPixelGlsl,
            sizeof(black::horizon::shaders::kEnvironmentMaterialPixelGlsl)-1,
            shuffledReport,true);
        check(shuffled,"H0.2C.3B.2 shuffled descriptor bindings GPU pixels");
        if (!shuffled)
            std::cerr<<"H0.2C.3B.2 Vulkan shuffled GPU: "<<shuffledReport<<"\n";
        else
            std::cout<<"H0.2C.3B.2 Vulkan shuffled GPU: "<<shuffledReport<<"\n";
    }

    }

    if (selected("material")) {
    const rhi_test::PhaseTimer phaseTimer("material", failures);
    // H1.0A: sampled linear material texture + world-space normal
    // + descriptor UBO -> Cook-Torrance GGX HDR target -> tone-map pass.
    {
        std::string texturedPbrReport;
        const bool verified=rhi_test::VerifyTexturedPbrGpu(
            *device,pipelineDesc,swapChain,depth,vertexBuffer,indexBuffer,
            surfaceW,surfaceH,identity,false,
            black::horizon::shaders::kMatrixVertexGlsl,
            sizeof(black::horizon::shaders::kMatrixVertexGlsl)-1,
            black::horizon::shaders::kTexturedPbrPixelGlsl,
            sizeof(black::horizon::shaders::kTexturedPbrPixelGlsl)-1,
            black::horizon::shaders::kHdrSceneCompositePixelGlsl,
            sizeof(black::horizon::shaders::kHdrSceneCompositePixelGlsl)-1,
            texturedPbrReport);
        check(verified,"H1.0A GPU textured GGX -> HDR tone-map CPU parity");
        if(!verified)
            std::cerr<<"H1.0A Vulkan textured PBR GPU FAIL: "
                     <<texturedPbrReport<<"\n";
        else
            std::cout<<"H1.0A Vulkan textured PBR GPU:"
                     <<texturedPbrReport<<"\n";
    }

    // H1.0B.1: separate UV0 vertex stream selects genuinely distinct
    // texels, passes through world-normal GGX and HDR tone mapping.
    {
        std::string uvReport;
        const bool verified=rhi_test::VerifyTexturedPbrGpu(
            *device,pipelineDesc,swapChain,depth,vertexBuffer,indexBuffer,
            surfaceW,surfaceH,identity,false,
            black::horizon::shaders::kUvNormalVertexGlsl,
            sizeof(black::horizon::shaders::kUvNormalVertexGlsl)-1,
            black::horizon::shaders::kUvTexturedPbrPixelGlsl,
            sizeof(black::horizon::shaders::kUvTexturedPbrPixelGlsl)-1,
            black::horizon::shaders::kHdrSceneCompositePixelGlsl,
            sizeof(black::horizon::shaders::kHdrSceneCompositePixelGlsl)-1,
            uvReport,true);
        check(verified,"H1.0B.1 GPU UV-mapped normal/GGX/material test");
        if(!verified)
            std::cerr<<"H1.0B.1 Vulkan UV/GGX FAIL: "<<uvReport<<"\n";
        else
            std::cout<<"H1.0B.1 Vulkan UV/GGX GPU: "<<uvReport<<"\n";
    }

    // H1.0B.2: RGBA8_SRGB hardware encode at render time, raw texel
    // readback validates encoded values; material sampling must
    // hardware-decode to linear BEFORE Cook-Torrance GGX.
    {
        std::string srgbReport;
        const bool verified=rhi_test::VerifyTexturedPbrGpu(
            *device,pipelineDesc,swapChain,depth,vertexBuffer,indexBuffer,
            surfaceW,surfaceH,identity,false,
            black::horizon::shaders::kUvNormalVertexGlsl,
            sizeof(black::horizon::shaders::kUvNormalVertexGlsl)-1,
            black::horizon::shaders::kUvTexturedPbrPixelGlsl,
            sizeof(black::horizon::shaders::kUvTexturedPbrPixelGlsl)-1,
            black::horizon::shaders::kHdrSceneCompositePixelGlsl,
            sizeof(black::horizon::shaders::kHdrSceneCompositePixelGlsl)-1,
            srgbReport,true,true);
        check(verified,"H1.0B.2 native sRGB UV/GGX hardware color-space decoding");
        if(!verified)
            std::cerr<<"H1.0B.2 Vulkan sRGB GPU FAIL: "<<srgbReport<<"\n";
        else
            std::cout<<"H1.0B.2 Vulkan sRGB UV/GGX GPU: "<<srgbReport<<"\n";
    }

    // H1.0B.4: UV0 must genuinely interpolate across one rasterized
    // triangle. The centroid UV is not equal to any submitted vertex UV.
    {
        std::string varyingUvReport;
        const bool verified=rhi_test::VerifyVaryingUvGpu(
            *device,pipelineDesc,swapChain,depth,vertexBuffer,indexBuffer,
            surfaceW,surfaceH,identity,false,
            black::horizon::shaders::kUvNormalVertexGlsl,
            sizeof(black::horizon::shaders::kUvNormalVertexGlsl)-1,
            black::horizon::shaders::kUvTexturedPbrPixelGlsl,
            sizeof(black::horizon::shaders::kUvTexturedPbrPixelGlsl)-1,
            black::horizon::shaders::kHdrSceneCompositePixelGlsl,
            sizeof(black::horizon::shaders::kHdrSceneCompositePixelGlsl)-1,
            varyingUvReport);
        check(verified,"H1.0B.4 Vulkan varying UV0 centroid CPU/GPU parity");
        if(!verified)
            std::cerr<<"H1.0B.4 Vulkan varying UV FAIL: "<<varyingUvReport<<"\n";
        else
            std::cout<<"H1.0B.4 Vulkan varying UV: "<<varyingUvReport<<"\n";
    }

    // H1.0B.5: logical sampler address state must be independent per axis
    // and per sampled binding in the production Texture2D+UBO+Cube layout.
    {
        std::string addressReport;
        const bool verified=rhi_test::VerifyTextureAddressModesGpu(
            *device,pipelineDesc,swapChain,depth,vertexBuffer,indexBuffer,
            surfaceW,surfaceH,identity,false,
            black::horizon::shaders::kAddressProbePixelGlsl,
            sizeof(black::horizon::shaders::kAddressProbePixelGlsl)-1,
            black::horizon::shaders::kMipProbePixelGlsl,
            sizeof(black::horizon::shaders::kMipProbePixelGlsl)-1,
            addressReport);
        check(verified,"H1.0B.5 Vulkan independent Repeat/Clamp sampler addressing");
        if(!verified)
            std::cerr<<"H1.0B.5 Vulkan sampler address FAIL: "<<addressReport<<"\n";
        else
            std::cout<<"H1.0B.5 Vulkan sampler address: "<<addressReport<<"\n";
    }

    // H1.0B.4: authored CPU RGBA8 bytes -> native Texture2D upload.
    // Verify both linear and hardware-sRGB formats round-trip exactly.
    {
        std::string uploadReport;
        bool verified=rhi_test::VerifyTexture2DUploadGpu(*device,false,uploadReport);
        check(verified,"H1.0B.4 Vulkan RGBA8_UNORM CPU texture upload");
        if(!verified)
            std::cerr<<"H1.0B.4 Vulkan UNORM upload FAIL: "<<uploadReport<<"\n";
        else
            std::cout<<"H1.0B.4 Vulkan UNORM upload: "<<uploadReport<<"\n";
        verified=rhi_test::VerifyTexture2DUploadGpu(*device,true,uploadReport);
        check(verified,"H1.0B.4 Vulkan RGBA8_SRGB CPU texture upload");
        if(!verified)
            std::cerr<<"H1.0B.4 Vulkan sRGB upload FAIL: "<<uploadReport<<"\n";
        else
            std::cout<<"H1.0B.4 Vulkan sRGB upload: "<<uploadReport<<"\n";
    }

    }

    if (selected("sampling") && !selected("surface")) device->Destroy(offscreen);
    BufferHandle vertexBufferDL{};
    BufferHandle indexBufferDL{};
    if (selected("surface")) {
    const rhi_test::PhaseTimer phaseTimer("surface-transfer", failures);
    std::string depthCopyReport;
    const bool depthCopyOk = rhi_test::CheckDepthTextureCopyToBuffer(
        *device, offscreen, depth, pipeline, vertexBuffer, indexBuffer,
        surfaceW, surfaceH, depthCopyReport);
    std::cout << "Vulkan depth texture->buffer verification: "
              << (depthCopyOk ? "PASS" : "FAIL") << " | "
              << depthCopyReport << std::endl;
    check(depthCopyOk,
          "Vulkan D32 CopySource reaches padded readback buffer with raster depth intact");
    device->Destroy(offscreen);

    std::string allocatorReport;
    const bool allocatorOk = rhi_test::CheckTransientTextureAllocator(
        *device, surfaceW, surfaceH, allocatorReport);
    std::cout << "Vulkan transient allocator verification: "
              << (allocatorOk ? "PASS" : "FAIL") << " | " << allocatorReport << std::endl;
    check(allocatorOk, "Vulkan three-slot allocator is fence-safe and resize-safe");

    std::string aliasReport;
    const bool aliasPixels = rhi_test::CheckPhysicalTextureAliasing(
        *device, swapChain, depth, pipeline, vertexBuffer, indexBuffer,
        surfaceW, surfaceH, false, aliasReport);
    std::cout << "Vulkan physical texture alias verification: "
              << (aliasPixels ? "PASS" : "FAIL") << " | " << aliasReport << std::endl;
    check(aliasPixels, "Vulkan distinct placed textures safely alias one native allocation");

    // The alias fixture records the timestamp pair. Keep the harvest in
    // its producer shard so compute-only runs never depend on surface work.
    std::string timestampReport;
    const bool timestampOk = rhi_test::CheckGpuTimestamps(*device, timestampReport);
    std::cout << "Vulkan native GPU timestamp verification: "
              << (timestampOk ? "PASS" : "FAIL") << " | " << timestampReport << std::endl;
    check(timestampOk, "Vulkan native GPU timestamps produce completed nonzero measurements");

    BufferDesc vertexDescDL;
    vertexDescDL.sizeBytes = sizeof(vertices);
    vertexDescDL.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    vertexDescDL.residency = MemoryResidency::DeviceLocal;
    vertexDescDL.initialData = vertices;
    vertexBufferDL = device->CreateBuffer(vertexDescDL);
    check(vertexBufferDL.operator bool(), "vertex buffer DL created");
    BufferDesc indexDescDL;
    indexDescDL.sizeBytes = sizeof(indices);
    indexDescDL.usage = static_cast<std::uint16_t>(BufferUsage::Index);
    indexDescDL.residency = MemoryResidency::DeviceLocal;
    indexDescDL.initialData = indices;
    indexBufferDL = device->CreateBuffer(indexDescDL);
    check(indexBufferDL.operator bool(), "index buffer DL created");

    runTrianglePass(vertexBufferDL, indexBufferDL, "device-local render");

    }

    if (selected("compute")) {
    const rhi_test::PhaseTimer phaseTimer("compute", failures);
    // Fence semantics + benchmark (reported, not gated).
    const std::uint64_t signaled = device->Signal();
    check(signaled > 0, "signal returns a nonzero fence value");
    check(device->LastSubmittedSerial() == signaled, "Vulkan LastSubmittedSerial includes standalone Signal");
    check(!device->WaitForValue(0), "zero Vulkan fence value is rejected");
    check(!device->WaitForValue(signaled + 1), "unknown future Vulkan fence value is rejected");
    check(device->WaitForValue(signaled), "host wait succeeds");
    check(device->CompletedValue() >= signaled, "standalone Signal advances completed serial after wait");
    constexpr int kCycles = 200;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kCycles; ++i) device->Signal();
    const auto elapsed = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start);
    std::cout << "benchmark: " << kCycles << " signal calls in " << elapsed.count() << " us ("
              << elapsed.count() / kCycles << " us/call)" << std::endl;

    // --- immutable descriptor snapshot regression ----------------------------
    // Record two dispatches through the SAME pipeline with different output
    // buffers. Each command must retain the descriptor set bound at its own
    // dispatch; reusing/mutating one set would redirect both writes to argsB.
    struct TestClusterInput {
        float boundsMin[4]{};
        float boundsMax[4]{};
        std::uint32_t draw[4]{};
    };
    struct TestHierarchyNodeInput {
        float boundsMin[4]{};
        float boundsMax[4]{};
        std::uint32_t meta[4]{};
    };
    static_assert(sizeof(TestClusterInput) == 48);
    static_assert(sizeof(TestHierarchyNodeInput) == 48);
    TestClusterInput testCluster{};
    testCluster.draw[0] = 3;
    testCluster.draw[1] = 7;
    testCluster.draw[2] = 5;
    testCluster.draw[3] = UINT32_MAX;
    TestHierarchyNodeInput testDummyNode{};
    float testFrustum[24]{};
    for (std::uint32_t p = 0; p < 6; ++p) testFrustum[p * 4 + 3] = 1.0f;
    const std::uint32_t testParams[2] = {1, 0};
    const std::uint16_t storageUpload =
        static_cast<std::uint16_t>(BufferUsage::Storage) |
        static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    auto makeInputBuffer = [&](std::uint64_t bytes, const void* initial) {
        BufferDesc d;
        d.sizeBytes = bytes;
        d.usage = storageUpload;
        d.residency = MemoryResidency::DeviceLocal;
        d.initialData = initial;
        return device->CreateBuffer(d);
    };
    const BufferHandle testClusters = makeInputBuffer(sizeof(testCluster), &testCluster);
    const BufferHandle testFrustumBuffer = makeInputBuffer(sizeof(testFrustum), testFrustum);
    const BufferHandle testParamsBuffer = makeInputBuffer(sizeof(testParams), testParams);
    const BufferHandle testHierarchyBuffer = makeInputBuffer(sizeof(testDummyNode), &testDummyNode);
    const std::uint16_t storageCopySource =
        static_cast<std::uint16_t>(BufferUsage::Storage) |
        static_cast<std::uint16_t>(BufferUsage::CopySource);
    BufferDesc testArgsDesc;
    testArgsDesc.sizeBytes = sizeof(DrawIndexedIndirectArgs);
    testArgsDesc.usage = storageCopySource;
    testArgsDesc.residency = MemoryResidency::DeviceLocal;
    const BufferHandle testArgsA = device->CreateBuffer(testArgsDesc);
    const BufferHandle testArgsB = device->CreateBuffer(testArgsDesc);
    BufferDesc testReadbackDesc;
    testReadbackDesc.sizeBytes = sizeof(DrawIndexedIndirectArgs);
    testReadbackDesc.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    testReadbackDesc.residency = MemoryResidency::Readback;
    const BufferHandle testReadbackA = device->CreateBuffer(testReadbackDesc);
    const BufferHandle testReadbackB = device->CreateBuffer(testReadbackDesc);
    const ShaderHandle testComputeShader = device->CreateShader(
        ShaderStage::Compute, kBlackMeshComputeShader,
        sizeof(kBlackMeshComputeShader) - 1, "main", "comp");
    const ComputeStorageBindingDesc testBindings[] = {
        {0, StorageBufferAccess::ReadOnly},
        {1, StorageBufferAccess::ReadOnly},
        {2, StorageBufferAccess::WriteOnly},
        {3, StorageBufferAccess::ReadOnly},
        {4, StorageBufferAccess::ReadOnly},
    };
    ComputePipelineDesc testComputeDesc;
    testComputeDesc.computeShader = testComputeShader;
    testComputeDesc.storageBindings = testBindings;
    testComputeDesc.storageBindingCount = 5;
    const ComputePipelineHandle testComputePipeline = device->CreateComputePipeline(testComputeDesc);
    check(static_cast<bool>(testClusters) && static_cast<bool>(testFrustumBuffer) &&
          static_cast<bool>(testParamsBuffer) && static_cast<bool>(testHierarchyBuffer),
          "Vulkan descriptor snapshot input buffers created");
    check(static_cast<bool>(testArgsA) && static_cast<bool>(testArgsB) &&
          static_cast<bool>(testReadbackA) && static_cast<bool>(testReadbackB),
          "Vulkan descriptor snapshot output/readback buffers created");
    check(static_cast<bool>(testComputeShader), "canonical Black-Mesh compute shader ingested for descriptor test");
    check(static_cast<bool>(testComputePipeline), "Vulkan descriptor snapshot compute pipeline created");

    bool descriptorSnapshotOk = testClusters && testFrustumBuffer && testParamsBuffer &&
        testHierarchyBuffer && testArgsA && testArgsB && testReadbackA && testReadbackB &&
        testComputeShader && testComputePipeline;
    const CommandListHandle descriptorCommands = device->BeginCommandList();
    descriptorSnapshotOk = descriptorSnapshotOk && static_cast<bool>(descriptorCommands);
    if (descriptorSnapshotOk) {
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testClusters, BufferState::StorageRead);
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testFrustumBuffer, BufferState::StorageRead);
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testParamsBuffer, BufferState::StorageRead);
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testHierarchyBuffer, BufferState::StorageRead);
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testArgsA, BufferState::StorageWrite);
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testArgsB, BufferState::StorageWrite);
        auto bindSnapshot = [&](BufferHandle output) {
            bool ok = device->BindComputePipeline(descriptorCommands, testComputePipeline);
            ok &= device->BindStorageBuffer(descriptorCommands, 0, testClusters, 0, sizeof(testCluster));
            ok &= device->BindStorageBuffer(descriptorCommands, 1, testFrustumBuffer, 0, sizeof(testFrustum));
            ok &= device->BindStorageBuffer(descriptorCommands, 2, output, 0, sizeof(DrawIndexedIndirectArgs));
            ok &= device->BindStorageBuffer(descriptorCommands, 3, testParamsBuffer, 0, sizeof(testParams));
            ok &= device->BindStorageBuffer(descriptorCommands, 4, testHierarchyBuffer, 0, sizeof(testDummyNode));
            ok &= device->Dispatch(descriptorCommands, 1, 1, 1);
            return ok;
        };
        descriptorSnapshotOk &= bindSnapshot(testArgsA);
        descriptorSnapshotOk &= bindSnapshot(testArgsB);
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testArgsA, BufferState::CopySource);
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testArgsB, BufferState::CopySource);
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testReadbackA, BufferState::CopyDestination);
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testReadbackB, BufferState::CopyDestination);
        descriptorSnapshotOk &= device->CopyBuffer(descriptorCommands, testArgsA, 0, testReadbackA, 0,
                                                   sizeof(DrawIndexedIndirectArgs));
        descriptorSnapshotOk &= device->CopyBuffer(descriptorCommands, testArgsB, 0, testReadbackB, 0,
                                                   sizeof(DrawIndexedIndirectArgs));
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testReadbackA, BufferState::HostRead);
        descriptorSnapshotOk &= device->TransitionBuffer(descriptorCommands, testReadbackB, BufferState::HostRead);
    }
    check(descriptorSnapshotOk, descriptorSnapshotOk ? "Vulkan descriptor snapshots recorded" : device->LastError().c_str());
    if (descriptorSnapshotOk) {
        device->EndCommandList(descriptorCommands);
        const std::uint64_t descriptorFence = device->Submit(descriptorCommands);
        check(descriptorFence != 0, "Vulkan descriptor snapshot test submitted");
        if (descriptorFence && device->WaitForValue(descriptorFence)) {
            DrawIndexedIndirectArgs actualA{}, actualB{};
            const bool readA = device->ReadBuffer(testReadbackA, 0, &actualA, sizeof(actualA));
            const bool readB = device->ReadBuffer(testReadbackB, 0, &actualB, sizeof(actualB));
            const auto matches = [](const DrawIndexedIndirectArgs& args) {
                return args.indexCountPerInstance == 3 && args.instanceCount == 1 &&
                       args.firstIndex == 7 && args.vertexOffset == 5 && args.firstInstance == 0;
            };
            const bool bothMatch = readA && readB && matches(actualA) && matches(actualB);
            std::cout << "Vulkan per-dispatch descriptor snapshot readback: "
                      << (bothMatch ? "PASS" : "FAIL") << " | A="
                      << actualA.indexCountPerInstance << "/" << actualA.instanceCount
                      << "/" << actualA.firstIndex << "/" << actualA.vertexOffset
                      << " B=" << actualB.indexCountPerInstance << "/" << actualB.instanceCount
                      << "/" << actualB.firstIndex << "/" << actualB.vertexOffset << "\n";
            check(readA && readB, "Vulkan descriptor snapshot readbacks mapped");
            check(bothMatch, "each Vulkan dispatch writes to its own bound output buffer");
        } else check(false, "Vulkan descriptor snapshot fence completes");
    }
    // --- GPU-generated indirect dispatch -------------------------------------
    // Vulkan intentionally accepts only build-time-compiled canonical shaders.
    // Reuse the canonical Black-Mesh compute shader: its first direct dispatch
    // writes {indexCount=3, instanceCount=1, firstIndex=1} into the first 12
    // bytes of a DrawIndexedIndirectArgs record. Those GPU-written words are
    // then consumed as DispatchIndirectArgs {groupCountX=3, groupCountY=1,
    // groupCountZ=1} by a second dispatch through the same canonical pipeline.
    // The shader indexes only x, so y/z must remain one: otherwise multiple
    // invocations write the same output record concurrently. Use a separate
    // producer input, leaving the consumer's distinct firstIndex=7 intact.
    TestClusterInput dispatchCluster = testCluster;
    dispatchCluster.draw[1] = 1;
    const BufferHandle dispatchClusters = makeInputBuffer(sizeof(dispatchCluster), &dispatchCluster);
    check(device->SupportsIndirectDispatch(), "Vulkan reports native indirect dispatch support");
    check(device->SupportsIndirectDrawCount(), "Vulkan reports native GPU count-buffer indirect draws");
    BufferDesc indirectDispatchArgsDesc;
    indirectDispatchArgsDesc.sizeBytes = sizeof(DrawIndexedIndirectArgs);
    indirectDispatchArgsDesc.usage = static_cast<std::uint16_t>(BufferUsage::Storage) |
                                     static_cast<std::uint16_t>(BufferUsage::IndirectArgs) |
                                     static_cast<std::uint16_t>(BufferUsage::CopySource);
    indirectDispatchArgsDesc.residency = MemoryResidency::DeviceLocal;
    const BufferHandle indirectDispatchArgsBuffer = device->CreateBuffer(indirectDispatchArgsDesc);
    BufferDesc indirectDispatchOutputDesc;
    indirectDispatchOutputDesc.sizeBytes = sizeof(DrawIndexedIndirectArgs);
    indirectDispatchOutputDesc.usage = static_cast<std::uint16_t>(BufferUsage::Storage) |
                                        static_cast<std::uint16_t>(BufferUsage::CopySource) |
                                        static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    indirectDispatchOutputDesc.residency = MemoryResidency::DeviceLocal;
    const DrawIndexedIndirectArgs untouched{91, 92, 93, 94, 95};
    indirectDispatchOutputDesc.initialData = &untouched;
    const BufferHandle indirectDispatchOutput = device->CreateBuffer(indirectDispatchOutputDesc);
    BufferDesc indirectDispatchReadbackDesc;
    indirectDispatchReadbackDesc.sizeBytes = sizeof(DrawIndexedIndirectArgs);
    indirectDispatchReadbackDesc.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    indirectDispatchReadbackDesc.residency = MemoryResidency::Readback;
    const BufferHandle indirectDispatchReadback = device->CreateBuffer(indirectDispatchReadbackDesc);
    const BufferHandle indirectArgsReadback = device->CreateBuffer(indirectDispatchReadbackDesc);
    bool indirectDispatchOk = testComputePipeline && dispatchClusters && indirectDispatchArgsBuffer &&
        indirectDispatchOutput && indirectDispatchReadback && indirectArgsReadback;
    const CommandListHandle indirectDispatchCommands = device->BeginCommandList();
    indirectDispatchOk = indirectDispatchOk && static_cast<bool>(indirectDispatchCommands);
    if (indirectDispatchCommands && indirectDispatchOk) {
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, dispatchClusters,
                                                        BufferState::StorageRead);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchArgsBuffer,
                                                        BufferState::StorageWrite);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchOutput,
                                                        BufferState::StorageWrite);

        // Pass 1: GPU writes the dispatch dimensions into the argument buffer.
        indirectDispatchOk &= device->BindComputePipeline(indirectDispatchCommands, testComputePipeline);
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 0, dispatchClusters, 0,
                                                         sizeof(dispatchCluster));
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 1, testFrustumBuffer, 0,
                                                         sizeof(testFrustum));
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 2, indirectDispatchArgsBuffer, 0,
                                                         sizeof(DrawIndexedIndirectArgs));
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 3, testParamsBuffer, 0,
                                                         sizeof(testParams));
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 4, testHierarchyBuffer, 0,
                                                         sizeof(testDummyNode));
        indirectDispatchOk &= device->Dispatch(indirectDispatchCommands, 1, 1, 1);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchArgsBuffer,
                                                        BufferState::IndirectArgument);

        // Pass 2: the GPU-written {3, 1, 1} dimensions launch the same shader.
        indirectDispatchOk &= device->BindComputePipeline(indirectDispatchCommands, testComputePipeline);
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 0, testClusters, 0,
                                                         sizeof(testCluster));
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 1, testFrustumBuffer, 0,
                                                         sizeof(testFrustum));
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 2, indirectDispatchOutput, 0,
                                                         sizeof(DrawIndexedIndirectArgs));
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 3, testParamsBuffer, 0,
                                                         sizeof(testParams));
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 4, testHierarchyBuffer, 0,
                                                         sizeof(testDummyNode));
        indirectDispatchOk &= device->DispatchIndirect(indirectDispatchCommands, indirectDispatchArgsBuffer, 0);
        // Read the actual producer dimensions as well as the consumer record.
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchArgsBuffer,
                                                        BufferState::CopySource);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectArgsReadback,
                                                        BufferState::CopyDestination);
        indirectDispatchOk &= device->CopyBuffer(indirectDispatchCommands, indirectDispatchArgsBuffer, 0,
                                                 indirectArgsReadback, 0, sizeof(DrawIndexedIndirectArgs));
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectArgsReadback,
                                                        BufferState::HostRead);

        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchOutput,
                                                        BufferState::CopySource);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchReadback,
                                                        BufferState::CopyDestination);
        indirectDispatchOk &= device->CopyBuffer(indirectDispatchCommands, indirectDispatchOutput, 0,
                                                 indirectDispatchReadback, 0, sizeof(DrawIndexedIndirectArgs));
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchReadback,
                                                        BufferState::HostRead);
        device->EndCommandList(indirectDispatchCommands);
        const std::uint64_t indirectDispatchFence = device->Submit(indirectDispatchCommands);
        indirectDispatchOk &= indirectDispatchFence != 0 && device->WaitForValue(indirectDispatchFence);
    } else if (indirectDispatchCommands) {
        device->AbortCommandList(indirectDispatchCommands);
    }
    DrawIndexedIndirectArgs producedArgs{};
    const bool producerRead = indirectDispatchOk &&
        device->ReadBuffer(indirectArgsReadback, 0, &producedArgs, sizeof(producedArgs));
    const bool producerExact = producerRead && producedArgs.indexCountPerInstance == 3 &&
        producedArgs.instanceCount == 1 && producedArgs.firstIndex == 1 &&
        producedArgs.vertexOffset == 5 && producedArgs.firstInstance == 0;
    check(producerExact, "Vulkan GPU-generated {3,1,1} indirect dimensions read back exactly");
    DrawIndexedIndirectArgs indirectDispatchResult{};
    const bool indirectDispatchRead = indirectDispatchOk &&
        device->ReadBuffer(indirectDispatchReadback, 0, &indirectDispatchResult, sizeof(indirectDispatchResult));
    check(indirectDispatchOk, indirectDispatchOk ? "Vulkan GPU-generated indirect dispatch submitted and completed"
                                                 : device->LastError().c_str());
    const bool consumerExact = indirectDispatchRead && indirectDispatchResult.indexCountPerInstance == 3 &&
        indirectDispatchResult.instanceCount == 1 && indirectDispatchResult.firstIndex == 7 &&
        indirectDispatchResult.vertexOffset == 5 && indirectDispatchResult.firstInstance == 0;
    check(consumerExact, "Vulkan GPU-generated {3,1,1} dispatch writes the distinct canonical consumer record");
    std::cout << "Vulkan indirect dispatch producer/consumer: "
              << (producerExact && consumerExact ? "PASS" : "FAIL") << " | groups="
              << producedArgs.indexCountPerInstance << "/" << producedArgs.instanceCount
              << "/" << producedArgs.firstIndex << " consumer="
              << indirectDispatchResult.indexCountPerInstance << "/" << indirectDispatchResult.instanceCount
              << "/" << indirectDispatchResult.firstIndex << "/" << indirectDispatchResult.vertexOffset << "\n";
    device->Destroy(indirectArgsReadback);
    device->Destroy(dispatchClusters);
    device->Destroy(indirectDispatchReadback);
    device->Destroy(indirectDispatchOutput);
    device->Destroy(indirectDispatchArgsBuffer);
    device->Destroy(testClusters);
    device->Destroy(testFrustumBuffer);
    device->Destroy(testParamsBuffer);
    device->Destroy(testHierarchyBuffer);
    device->Destroy(testArgsA);
    device->Destroy(testArgsB);
    device->Destroy(testReadbackA);
    device->Destroy(testReadbackB);
    device->Destroy(testComputePipeline);
    device->Destroy(testComputeShader);

    }

    if (selected("lifecycle")) {
    const rhi_test::PhaseTimer phaseTimer("lifecycle", failures);
    // WSI lifecycle: actual client resize, image-indexed present semaphore
    // reuse over many frames, pixel readback, then rejection after Present.
    bool resizeOk = true;
    unsigned resizeFrames = 0;
    std::uint32_t restoreWidth = 0;
    std::uint32_t restoreHeight = 0;
    for (unsigned round = 0; round < 3 && resizeOk; ++round) {
        const int windowW = round % 2 ? 640 : 720;
        const int windowH = round % 2 ? 480 : 540;
        if (!SetWindowPos(hwnd, nullptr, 0, 0, windowW, windowH,
                          SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE)) { resizeOk = false; break; }
        RECT resized{};
        GetClientRect(hwnd, &resized);
        const auto rw = static_cast<std::uint32_t>(resized.right);
        const auto rh = static_cast<std::uint32_t>(resized.bottom);
        if (!rw || !rh || !device->ResizeSwapChain(rw, rh)) { resizeOk = false; break; }
        restoreWidth = rw;
        restoreHeight = rh;
        auto resizedDepthDesc = depthDesc;
        resizedDepthDesc.width = rw;
        resizedDepthDesc.height = rh;
        const auto resizedDepth = device->CreateTexture(resizedDepthDesc);
        if (!resizedDepth) { resizeOk = false; break; }
        for (unsigned frame = 0; frame < 9 && resizeOk; ++frame) {
            const auto cmd = device->BeginCommandList();
            const float color[4] = {0.25f, 0.5f, 0.75f, 1.0f};
            if (!cmd || !device->BeginRenderPass(cmd, swapChain, resizedDepth, color)) {
                resizeOk = false; break;
            }
            device->EndRenderPass(cmd);
            device->EndCommandList(cmd);
            const auto serial = device->Submit(cmd);
            if (!serial) { resizeOk = false; break; }
            if (frame == 8) {
                std::vector<std::uint8_t> pixels;
                resizeOk = device->WaitForValue(serial) &&
                    !device->ReadSwapChainPixels(swapChain, rw, 0, 1, 1, pixels) &&
                    device->ReadSwapChainPixels(swapChain, rw/2, rh/2, 1, 1, pixels) &&
                    pixels.size() == 4 && pixels[0] >= 63 && pixels[0] <= 65 &&
                    pixels[1] >= 127 && pixels[1] <= 129 &&
                    pixels[2] >= 190 && pixels[2] <= 192 && pixels[3] == 255;
            }
            const bool presented = device->Present(swapChain);
            resizeOk &= presented;
            if (frame == 8 && presented) {
                std::vector<std::uint8_t> pixels;
                resizeOk &= !device->ReadSwapChainPixels(swapChain, 0, 0, 1, 1, pixels);
            }
            if (resizeOk) ++resizeFrames;
        }
        device->Destroy(resizedDepth);
    }
    std::cout << "WSI resize/present frames: " << resizeFrames << "/27\n";
    check(resizeOk && resizeFrames == 27, "Vulkan resize, semaphore reuse and readback lifecycle");
    if (resizeOk) {
        const auto copyDepthCommand = device->BeginCommandList();
        const bool movedToCopySource = copyDepthCommand &&
            device->TransitionTexture(copyDepthCommand, depth, TextureState::CopySource);
        if (movedToCopySource) device->EndCommandList(copyDepthCommand);
        const auto copyDepthSerial = movedToCopySource ? device->Submit(copyDepthCommand) : 0;
        const bool copyDepthReady = copyDepthSerial && device->WaitForValue(copyDepthSerial);
        check(copyDepthReady, "Vulkan depth target transitions to CopySource for pass validation");
        const auto invalidDepthCommand = device->BeginCommandList();
        const float invalidDepthClear[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        const bool invalidDepthAccepted = copyDepthReady && invalidDepthCommand &&
            device->BeginRenderPass(invalidDepthCommand, swapChain, depth, invalidDepthClear);
        check(!invalidDepthAccepted, "Vulkan rejects non-attachment depth state before image acquire");
        if (invalidDepthCommand) {
            if (invalidDepthAccepted) device->EndRenderPass(invalidDepthCommand);
            device->AbortCommandList(invalidDepthCommand);
        }
        const auto nullColorCommand = device->BeginCommandList();
        const bool nullColorRejected = nullColorCommand &&
            !device->BeginRenderPass(nullColorCommand, swapChain, depth, nullptr);
        check(nullColorRejected, "Vulkan rejects null swapchain clear color");
        if (nullColorCommand) device->AbortCommandList(nullColorCommand);
        const bool rejected = !device->ResizeSwapChain(0x10000u, restoreHeight);
        check(rejected, "Vulkan over-limit resize is rejected");
        if (rejected) {
            auto recoveryDepthDesc = depthDesc;
            recoveryDepthDesc.width = restoreWidth;
            recoveryDepthDesc.height = restoreHeight;
            const auto recoveryDepth = device->CreateTexture(recoveryDepthDesc);
            const auto command = device->BeginCommandList();
            const float clear[4] = {0.1f, 0.2f, 0.3f, 1.0f};
            const bool began = command && recoveryDepth &&
                device->BeginRenderPass(command, swapChain, recoveryDepth, clear);
            if (!began && command) device->AbortCommandList(command);
            check(began, "Vulkan old surface begins after resize failure");
            if (began) {
                device->EndRenderPass(command);
                device->EndCommandList(command);
                const auto serial = device->Submit(command);
                const bool presented = serial && device->WaitForValue(serial) &&
                                       device->Present(swapChain);
                check(presented, "Vulkan old surface presents after resize failure");
            }
            if (recoveryDepth) device->Destroy(recoveryDepth);
        }
    }

    }

    device->Destroy(vertexBuffer);
    device->Destroy(indexBuffer);
    if (selected("surface")) {
        device->Destroy(vertexBufferDL);
        device->Destroy(indexBufferDL);
    }
    device->Destroy(depth);
    device->Destroy(vertex);
    device->Destroy(pixel);
    device->Destroy(pipeline);

    device.reset();
    check(DestroyWindow(hwnd) != FALSE, "window destroyed after device");
    check(UnregisterClassW(wc.lpszClassName, wc.hInstance) != FALSE, "class unregistered");
    std::cout << (failures ? "Vulkan backend tests FAILED\n" : "Vulkan backend tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
