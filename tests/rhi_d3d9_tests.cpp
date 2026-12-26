// Direct3D 9 backend tests (the ancient Minimal tier, contract v1.5). Environment-
// gated: requires a D3D9 adapter. The suite renders 30 frames through a
// hidden-window swap chain and asserts rendered pixels via
// ReadSwapChainPixels — execution alone was never pixel truth.
#include "rhi/rhi_device.h"
#include "rhi/rhi_d3d9.h"

#include "rhi_test_common.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>

using namespace black::rhi;

namespace {
constexpr char kVertexShader[] = R"(
float4x4 worldViewProjection : register(c0);
struct VertexInput { float3 position : POSITION; float3 color : COLOR; };
struct PixelInput { float4 position : POSITION; float3 color : COLOR; };
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    output.position = mul(float4(input.position, 1.0), worldViewProjection);
    output.color = input.color;
    return output;
}
)";
constexpr char kPixelShader[] = R"(
struct PixelInput { float4 position : POSITION; float3 color : COLOR; };
float4 PSMain(PixelInput input) : COLOR0 { return float4(input.color, 1.0); }
)";
} // namespace

int main(int argc, char** argv) {
    const bool recoveryProbe = argc == 2 && std::strcmp(argv[1], "--recovery-probe") == 0;
    if (argc != 1 && !recoveryProbe) return EXIT_FAILURE;
    int failures = 0;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    HWND hwnd = rhi_test::CreateHiddenWindow(L"BlackEngineRhiD3D9Test");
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
    // The fallback tier is requested explicitly (v1.5: never silent fallback);
    // BLACK_ENGINE_GPU=igpu runs the integrated GPU on purpose.
    desc.direct3DGeneration = {9, 0};
    desc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
    D3D9RecoveryTestProbeV1 probe{};
    auto device = recoveryProbe ? CreateD3D9DeviceForRecoveryTestV1(desc, error, probe)
                                : CreateDevice(Api::Direct3D, desc, error);
    if (!device) {
        std::cout << "note: D3D9 backend unavailable in this environment (" << error
                  << "); backend suite skipped\n";
        DestroyWindow(hwnd);
        UnregisterClassW(L"BlackEngineRhiD3D9Test", GetModuleHandleW(nullptr));
        return std::getenv("BLACK_ENGINE_REQUIRE_GPU") ? EXIT_FAILURE : EXIT_SUCCESS;
    }

    check(device->Api() == Api::Direct3D, "device reports its family");
    check(!device->SupportsBufferUpdates(), "D3D9 rejects buffer updates");
    check(!device->SupportsInstanceStream(), "D3D9 uses direct UP draws");
    check(!device->SupportsCompletionWait(), "D3D9 emulated counter is not a GPU completion wait");
    check(device->BackendName() == "Direct3D 9", "device reports its backend name");
    check(device->ShaderLanguage() == "hlsl-d3d9", "D3D9 ingests its own HLSL dialect");
    check(!device->AdapterName().empty(), "adapter name is reported");
    std::cout << "adapter: " << device->AdapterName() << "\n";
    std::cout << "backend: " << device->BackendName() << " (tier "
              << static_cast<int>(device->CapabilityTier()) << ")\n";
    check(device->CapabilityTier() == Tier::Minimal, "D3D9 delivers Minimal tier");

    check(!device->CreateTextureHeap({}) && !device->CreateComputePipeline({}),
          "unsupported optional resource creation must return null");
    const auto previousError = device->LastError();
    device->Destroy(TextureHeapHandle{});
    device->Destroy(ComputePipelineHandle{});
    check(device->LastError() == previousError, "null optional destruction is harmless");
    device->Destroy(TextureHeapHandle(Handle{1, 1}));
    check(device->LastError().find("texture heaps unsupported") != std::string::npos,
          "unsupported texture heap destruction is diagnosed");
    device->Destroy(ComputePipelineHandle(Handle{1, 1}));
    check(device->LastError().find("compute pipelines unsupported") != std::string::npos,
          "unsupported compute pipeline destruction is diagnosed");

    const SwapChainHandle swapChain = device->CreateSwapChain(desc);
    if (!swapChain.operator bool()) std::cerr << "swap chain error: " << device->LastError() << '\n';
    check(swapChain.operator bool(), "swap chain created");

    const ShaderHandle vertex = device->CreateShader(ShaderStage::Vertex, kVertexShader,
                                                     sizeof(kVertexShader) - 1, "VSMain", "vs_2_0");
    if (!vertex) std::cerr << "vertex shader error: " << device->LastError() << '\n';
    check(vertex.operator bool(), "vertex shader compiles");
    const ShaderHandle pixel = device->CreateShader(ShaderStage::Pixel, kPixelShader,
                                                    sizeof(kPixelShader) - 1, "PSMain", "ps_2_0");
    check(pixel.operator bool(), "pixel shader compiles");

    const BufferHandle vertexBuffer = device->CreateBuffer([] {
        BufferDesc d;
        d.sizeBytes = sizeof(rhi_test::ReferenceTriangle::vertices);
        d.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
        d.residency = MemoryResidency::HostVisible;
        d.initialData = rhi_test::ReferenceTriangle::vertices;
        return d;
    }());
    check(vertexBuffer.operator bool(), "vertex buffer created");
    static constexpr std::uint32_t indices[3] = {0, 1, 2};
    const BufferHandle indexBuffer = device->CreateBuffer([] {
        BufferDesc d;
        d.sizeBytes = sizeof(indices);
        d.usage = static_cast<std::uint16_t>(BufferUsage::Index);
        d.residency = MemoryResidency::HostVisible;
        d.initialData = indices;
        return d;
    }());
    check(indexBuffer.operator bool(), "index buffer created");
    check(!device->SupportsBufferUpdates(), "D3D9 reports UpdateBuffer unsupported");
    const auto report=device->RuntimeCapabilities();
    check(report.devicePresent&&report.features==0,"D3D9 actual runtime capability report does not infer modern features");
    check(!device->SupportsInstanceStream(), "D3D9 reports instance stream unsupported");
    check(!device->UpdateBuffer(vertexBuffer, 0, indices, sizeof(std::uint32_t)),
          "D3D9 refuses UpdateBuffer explicitly");
    BufferDesc unsupportedDynamic;
    unsupportedDynamic.sizeBytes = sizeof(std::uint32_t) * 4;
    unsupportedDynamic.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    unsupportedDynamic.residency = MemoryResidency::HostVisible;
    unsupportedDynamic.persistentMap = true;
    check(!device->CreateBuffer(unsupportedDynamic), "D3D9 refuses persistentMap requests");

    TextureDesc depthDesc;
    depthDesc.width = surfaceW;
    depthDesc.height = surfaceH;
    depthDesc.format = TextureFormat::Depth32_Float;
    depthDesc.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const TextureHandle depth = device->CreateTexture(depthDesc);
    check(depth.operator bool(), "depth texture created");

    PipelineDesc pipelineDesc;
    pipelineDesc.vertexShader = vertex;
    pipelineDesc.pixelShader = pixel;
    pipelineDesc.renderTargetCount = 1;
    pipelineDesc.renderTargetFormats[0] = TextureFormat::RGBA8_Unorm;
    pipelineDesc.depthFormat = TextureFormat::Depth32_Float;
    pipelineDesc.depthTest = true;
    pipelineDesc.depthWrite = true;
    const PipelineHandle pipeline = device->CreatePipeline(pipelineDesc);
    check(pipeline.operator bool(), "pipeline created");
    const auto peer = device->CreatePipeline(pipelineDesc);
    check(peer && peer != pipeline, "two distinct owning pipelines created");
    device->Destroy(peer);
    device->Destroy(peer); // stale repeated retirement must be a no-op
    const auto replacement = device->CreatePipeline(pipelineDesc);
    check(replacement && replacement != peer, "reused pipeline slot has new generation");
    PipelineDesc invalid = pipelineDesc;
    invalid.vertexShader = pixel;
    invalid.pixelShader = vertex;
    check(!device->CreatePipeline(invalid), "wrong shader stages rejected transactionally");
    // Created native pipeline objects must outlive the compiled blob handles.
    device->Destroy(vertex);
    device->Destroy(pixel);

    const float identity[16] = {
        1.0f, 0, 0, 0,  0, 1.0f, 0, 0,  0, 0, 1.0f, 0,  0, 0, 0, 1.0f};
    if (recoveryProbe) {
        auto drawCapture = [&](std::vector<std::uint8_t>& out) {
            const auto cmd = device->BeginCommandList();
            if (!cmd || !device->BeginRenderPass(cmd, swapChain, depth,
                                                 rhi_test::ReferenceTriangle::clearColor)) return false;
            device->SetViewport(cmd, surfaceW, surfaceH);
            device->SetPipeline(cmd, pipeline);
            device->SetPushConstants(cmd, identity, 64);
            device->BindVertexBuffer(cmd, vertexBuffer, sizeof(rhi_test::ReferenceTriangle::Vertex));
            device->BindIndexBuffer(cmd, indexBuffer);
            device->DrawIndexed(cmd, 3);
            device->EndRenderPass(cmd);
            device->EndCommandList(cmd);
            return device->Submit(cmd) &&
                device->ReadSwapChainPixels(swapChain, 0, 0, surfaceW, surfaceH, out);
        };
        std::vector<std::uint8_t> before, after;
        check(drawCapture(before) && !before.empty(), "actual pre-loss pixel baseline");
        std::string report;
        check(rhi_test::CheckRenderedPixels(*device, swapChain, surfaceW, surfaceH, true, report),
              "pre-loss reference pixels");
        probe.loseNextPresent = true;
        probe.lostPollsRemaining = 2;
        probe.failNextReset = true;
        check(!device->Present(swapChain) &&
            device->LastError().find("DEVICELOST") != std::string::npos,
            "lost Present returns failure, not a fake successful frame");
        std::vector<std::uint8_t> untouched{0x5a};
        check(!device->ReadSwapChainPixels(swapChain,0,0,1,1,untouched) &&
              untouched == std::vector<std::uint8_t>{0x5a}, "lost readback refused transactionally");
        check(!device->BeginCommandList() && probe.resetAttempts == 0,
              "first lost cooperative poll does not Reset");
        check(!device->ResizeSwapChain(surfaceW+16,surfaceH+16) && probe.resetAttempts == 0,
              "resize while still lost refuses without Reset");
        check(!device->BeginCommandList() && probe.resetAttempts == 1 && probe.nativeResets == 0,
              "resettable status attempts once; failed Reset still refuses commands");
        check(drawCapture(after) && probe.resetAttempts == 2 && probe.nativeResets == 1,
              "next pre-frame poll performs real Reset without user resize");
        check(!before.empty() && before == after, "same live buffers, shaders and pipelines produce byte-identical pixels");
        check(device->Present(swapChain), "real present after native Reset");
        std::cout << "D3D9 recovery probe: two blocked polls, one refused reset, "
                  << probe.nativeResets << " actual native reset, "
                  << after.size() << " bytes compared, identical=" << (before == after) << "\n";
    }

    int renderedFrames = 0;
    int pixelChecks = 0;
    for (int frame = 0; frame < 30; ++frame) {
        if (frame == 6) {
            device->Destroy(replacement); // it was the previously active pipeline
            device->Destroy(peer); // old generation cannot touch any surviving entry
        }
        const CommandListHandle commandList = device->BeginCommandList();
        if (!commandList) {
            check(false, (std::string("BeginCommandList: ") + device->LastError()).c_str());
            break;
        }
        if (!device->BeginRenderPass(commandList, swapChain, depth,
                                     rhi_test::ReferenceTriangle::clearColor)) {
            check(false, device->LastError().c_str());
            break;
        }
        device->SetViewport(commandList, surfaceW, surfaceH);
        device->SetPipeline(commandList, frame < 6 && (frame % 2) ? replacement : pipeline);
        device->SetPushConstants(commandList, identity, 64);
        device->BindVertexBuffer(commandList, vertexBuffer, sizeof(rhi_test::ReferenceTriangle::Vertex));
        device->BindIndexBuffer(commandList, indexBuffer);
        device->DrawIndexed(commandList, 3);
        device->EndRenderPass(commandList);
        device->EndCommandList(commandList);
        const std::uint64_t fence = device->Submit(commandList);
        if (!fence) { check(false, device->LastError().c_str()); break; }
        if (frame == 0 || frame == 5 || frame == 6 || frame == 15 || frame == 29) {
            check(!device->SupportsCompletionWait(), "D3D9 does not advertise a host completion wait");
            check(device->CompletedValue() < fence, "D3D9 does not equate submission with completion");
            check(!device->WaitForValue(fence), "D3D9 refuses to fake a GPU-completion fence");
            std::string report;
            const bool pixels = rhi_test::CheckRenderedPixels(*device, swapChain, surfaceW, surfaceH,
                                                              /*flipY=*/true, report);
            std::cout << "pixel verification: " << (pixels ? "PASS" : "FAIL") << " | " << report << "\n";
            check(pixels, "rendered pixels match the reference triangle");
            ++pixelChecks;
        }
        if (!device->Present(swapChain)) { check(false, device->LastError().c_str()); break; }
        ++renderedFrames;
    }
    check(renderedFrames == 30, "30 frames rendered through the D3D9 backend");
    check(pixelChecks == 5, "five pixel checks cover both pipelines and survivor after retirement");
    std::cout << "frames rendered through D3D9: " << renderedFrames << "\n";

    device->Destroy(vertexBuffer);
    device->Destroy(indexBuffer);
    device->Destroy(depth);
    device->Destroy(pipeline);
    device->Destroy(replacement); // repeated retirement is safe
    device->Destroy(pipeline);    // repeated retirement is safe
    device.reset();
    check(DestroyWindow(hwnd) != FALSE, "hidden window destroyed after device");
    check(UnregisterClassW(L"BlackEngineRhiD3D9Test", GetModuleHandleW(nullptr)) != FALSE, "window class unregistered");
    std::cout << (failures ? "D3D9 backend tests FAILED\n" : "D3D9 backend tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
