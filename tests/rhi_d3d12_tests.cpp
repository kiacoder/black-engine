// Direct3D 12 backend tests. Environment-gated: requires a D3D12 adapter.
// Since verification hardening (contract v1.4) the suite also renders 30
// frames through a hidden-window swap chain and asserts rendered pixels via
// ReadSwapChainPixels — execution + sync alone was never pixel truth.
#include "rhi/rhi_device.h"

#include "rhi_test_common.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>

using namespace black::rhi;

namespace {
constexpr char kVertexShader[] = R"(
struct VertexInput { float3 position : POSITION; float3 color : COLOR; };
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    output.position = mul(float4(input.position, 1.0), worldViewProjection);
    output.color = input.color;
    return output;
}
)";
constexpr char kPixelShader[] = R"(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
float4 PSMain(PixelInput input) : SV_TARGET { return float4(input.color, 1.0); }
)";
} // namespace

int main() {
    int failures = 0;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    std::string error;
    DeviceDesc desc;
    // v1.4 potato-tier support: BLACK_ENGINE_GPU=igpu runs the integrated GPU
    // on purpose (CMake registers an iGPU variant of this suite).
    desc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
    auto device = CreateDevice(Api::Direct3D, desc, error);
    if (!device) {
        std::cout << "note: D3D12 backend unavailable in this environment (" << error
                  << "); backend suite skipped\n";
        return EXIT_SUCCESS;
    }

    check(device->Api() == Api::Direct3D, "device reports its family");
    check(device->BackendName() == "Direct3D 12", "device reports its backend name");
    check(device->CapabilityTier() == Tier::Crown, "D3D12 backend delivers Crown tier");
    check(!device->AdapterName().empty(), "adapter name is reported");
    std::cout << "adapter: " << device->AdapterName() << "\n";

    // --- buffers with initial data ------------------------------------------
    float initial[64] = {};
    for (int i = 0; i < 64; ++i) initial[i] = static_cast<float>(i);
    BufferDesc bufferDesc;
    bufferDesc.sizeBytes = sizeof(initial);
    bufferDesc.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    bufferDesc.residency = MemoryResidency::HostVisible;
    bufferDesc.initialData = initial;
    const BufferHandle buffer = device->CreateBuffer(bufferDesc);
    check(buffer.operator bool(), "buffer with initial data created");

    // Stale handles must be rejected after destruction (generation check).
    device->Destroy(buffer);
    BufferHandle stale = buffer;
    device->Destroy(stale); // double destroy is a no-op, not a crash
    const BufferHandle recreated = device->CreateBuffer(bufferDesc);
    check(recreated.operator bool(), "buffer recreated after destroy");
    check(recreated.index == buffer.index && recreated.generation != buffer.generation,
          "slot reuse bumps the generation");
    device->Destroy(recreated);

    // --- shader ingestion ----------------------------------------------------
    const ShaderHandle vertex = device->CreateShader(ShaderStage::Vertex, kVertexShader,
                                                     sizeof(kVertexShader) - 1, "VSMain", "vs_5_0");
    if (!vertex) std::cerr << "vertex shader error: " << device->LastError() << '\n';
    check(vertex.operator bool(), "vertex shader compiles");
    const ShaderHandle pixel = device->CreateShader(ShaderStage::Pixel, kPixelShader,
                                                    sizeof(kPixelShader) - 1, "PSMain", "ps_5_0");
    check(pixel.operator bool(), "pixel shader compiles");
    constexpr char kBrokenShader[] = "this is not HLSL at all === {{{";
    const ShaderHandle broken = device->CreateShader(ShaderStage::Vertex, kBrokenShader,
                                                     sizeof(kBrokenShader) - 1, "VSMain", "vs_5_0");
    check(!broken.operator bool(), "broken shader is rejected");
    check(!device->LastError().empty(), "compile failure carries a diagnostic");
    std::cout << "compiler diagnostic present: " << device->LastError().size() << " bytes\n";

    // --- pipeline creation ----------------------------------------------------
    PipelineDesc pipelineDesc;
    pipelineDesc.vertexShader = vertex;
    pipelineDesc.pixelShader = pixel;
    pipelineDesc.renderTargetCount = 1;
    pipelineDesc.renderTargetFormats[0] = TextureFormat::RGBA8_Unorm;
    pipelineDesc.depthFormat = TextureFormat::Depth32_Float;
    const PipelineHandle pipeline = device->CreatePipeline(pipelineDesc);
    check(pipeline.operator bool(), "pipeline created");

    // --- hidden-window swap chain + 30-frame render loop (v1.4) ---------------
    HWND hwnd = rhi_test::CreateHiddenWindow(L"BlackEngineRhiD3D12Test");
    check(hwnd != nullptr, "hidden window created");
    RECT clientRect{};
    GetClientRect(hwnd, &clientRect);
    const std::uint32_t surfaceW = static_cast<std::uint32_t>(clientRect.right);
    const std::uint32_t surfaceH = static_cast<std::uint32_t>(clientRect.bottom);
    check(surfaceW != 0 && surfaceH != 0, "client area queried");
    DeviceDesc swapDesc = desc;
    swapDesc.nativeWindow = hwnd;
    swapDesc.surfaceWidth = surfaceW;
    swapDesc.surfaceHeight = surfaceH;
    swapDesc.vsync = false;
    const SwapChainHandle swapChain = device->CreateSwapChain(swapDesc);
    check(swapChain.operator bool(), "swap chain created");
    TextureDesc depthDesc;
    depthDesc.width = surfaceW;
    depthDesc.height = surfaceH;
    depthDesc.format = TextureFormat::Depth32_Float;
    depthDesc.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const TextureHandle depth = device->CreateTexture(depthDesc);
    check(depth.operator bool(), "depth texture created");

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

    // Render 30 frames; frame 15 asserts pixel truth between the fence
    // completing and Present (the back buffer is ours until Present).
    const float identity[16] = {
        1.0f, 0, 0, 0,  0, 1.0f, 0, 0,  0, 0, 1.0f, 0,  0, 0, 0, 1.0f};
    int renderedFrames = 0;
    bool pixelCheckDone = false;
    auto runTrianglePass = [&](BufferHandle vertexBuffer, BufferHandle indexBuffer,
                               int frames, int checkAt, const char* label) {
        renderedFrames = 0;
        pixelCheckDone = false;
        for (int frame = 0; frame < frames; ++frame) {
            const CommandListHandle commandList = device->BeginCommandList();
            if (!commandList) { check(false, "BeginCommandList"); break; }
            if (!device->BeginRenderPass(commandList, swapChain, depth,
                                         rhi_test::ReferenceTriangle::clearColor)) {
                check(false, device->LastError().c_str());
                break;
            }
            device->SetViewport(commandList, surfaceW, surfaceH);
            device->SetPipeline(commandList, pipeline);
            device->SetPushConstants(commandList, identity, 64);
            device->BindVertexBuffer(commandList, vertexBuffer, sizeof(rhi_test::ReferenceTriangle::Vertex));
            device->BindIndexBuffer(commandList, indexBuffer);
            device->DrawIndexed(commandList, 3);
            device->EndRenderPass(commandList);
            device->EndCommandList(commandList);
            const std::uint64_t fence = device->Submit(commandList);
            if (!fence) { check(false, device->LastError().c_str()); break; }
            if (frame == checkAt && !pixelCheckDone) {
                check(device->WaitForValue(fence), "frame fence completes for readback");
                std::string report;
                const bool pixels = rhi_test::CheckRenderedPixels(*device, swapChain, surfaceW, surfaceH, /*flipY=*/true, report);
                std::cout << label << " pixel verification: " << (pixels ? "PASS" : "FAIL") << " | " << report << "\n";
                check(pixels, label);
                pixelCheckDone = true;
            }
            if (!device->Present(swapChain)) { check(false, device->LastError().c_str()); break; }
            ++renderedFrames;
        }
        check(renderedFrames == frames, label);
        check(pixelCheckDone, "pixel verification ran");
    };

    runTrianglePass(vertexBuffer, indexBuffer, 30, 15, "host-visible render");

    // --- 4.1 device-local staging path (open tasks §4.1) ----------------------
    // Same triangle, buffers created as DeviceLocal with initialData: the
    // contents ride the batched staging ring into default-heap resources.
    // Identical pixels prove the copies actually landed before the draws.
    static constexpr std::uint32_t deviceLocalIndices[3] = {0, 1, 2};
    const BufferHandle deviceLocalVertexBuffer = device->CreateBuffer([] {
        BufferDesc d;
        d.sizeBytes = sizeof(rhi_test::ReferenceTriangle::vertices);
        d.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
        d.residency = MemoryResidency::DeviceLocal;
        d.initialData = rhi_test::ReferenceTriangle::vertices;
        return d;
    }());
    check(deviceLocalVertexBuffer.operator bool(), "device-local vertex buffer created via staging ring");
    const BufferHandle deviceLocalIndexBuffer = device->CreateBuffer([] {
        BufferDesc d;
        d.sizeBytes = sizeof(deviceLocalIndices);
        d.usage = static_cast<std::uint16_t>(BufferUsage::Index);
        d.residency = MemoryResidency::DeviceLocal;
        d.initialData = deviceLocalIndices;
        return d;
    }());
    check(deviceLocalIndexBuffer.operator bool(), "device-local index buffer created via staging ring");
    runTrianglePass(deviceLocalVertexBuffer, deviceLocalIndexBuffer, 30, 15,
                    "device-local (staging) render");
    std::cout << "frames rendered through D3D12: " << renderedFrames << "\n";

    device->Destroy(vertexBuffer);
    device->Destroy(indexBuffer);
    device->Destroy(deviceLocalVertexBuffer);
    device->Destroy(deviceLocalIndexBuffer);
    device->Destroy(depth);
    device->Destroy(pipeline);
    device->Destroy(vertex);
    device->Destroy(pixel);

    // --- fence semantics -------------------------------------------------------
    const std::uint64_t signaled = device->Signal();
    check(signaled > 0, "signal returns a nonzero fence value");
    check(device->WaitForValue(signaled), "host wait on signaled value succeeds");
    check(device->CompletedValue() >= signaled, "completed value reaches signaled value");

    // --- benchmark: submission latency over the fence path (reported, not gated)
    constexpr int kCycles = 200;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kCycles; ++i) {
        const std::uint64_t value = device->Signal();
        if (!value || !device->WaitForValue(value)) { check(false, "benchmark submission failed"); break; }
    }
    const auto elapsed = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start);
    std::cout << "benchmark: " << kCycles << " signal+wait cycles in " << elapsed.count() << " us ("
              << elapsed.count() / kCycles << " us/cycle)\n";

    std::cout << (failures ? "D3D12 backend tests FAILED\n" : "D3D12 backend tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
