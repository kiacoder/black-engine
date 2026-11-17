// Direct3D 12 backend tests. Environment-gated: requires a D3D12 adapter.
// Since verification hardening (contract v1.4) the suite also renders 30
// frames through a hidden-window swap chain and asserts rendered pixels via
// ReadSwapChainPixels — execution + sync alone was never pixel truth.
#include "rhi/rhi_device.h"
#include "../engine/shaders/black_mesh_topdown_sources.h"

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
    check(device->SupportsBufferUpdates(), "D3D12 advertises buffer update support");
    check(device->SupportsInstanceStream(), "D3D12 advertises instance-stream support");
    check(device->SupportsCompletionWait(), "D3D12 provides fence completion waits");
    std::uint32_t updateWords[4] = {1u, 2u, 3u, 4u};
    BufferDesc updateDesc;
    updateDesc.sizeBytes = sizeof(updateWords);
    updateDesc.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    updateDesc.residency = MemoryResidency::HostVisible;
    updateDesc.persistentMap = true;
    updateDesc.initialData = updateWords;
    const BufferHandle updateBuffer = device->CreateBuffer(updateDesc);
    check(static_cast<bool>(updateBuffer), "persistent update buffer created");
    const std::uint32_t patch = 99u;
    check(device->UpdateBuffer(updateBuffer, sizeof(std::uint32_t), &patch, sizeof(patch)),
          "partial D3D12 update succeeds");
    check(device->UpdateBuffer(updateBuffer, 0, updateWords, sizeof(updateWords)),
          "full D3D12 update succeeds");
    check(!device->UpdateBuffer(updateBuffer, 0, nullptr, sizeof(patch)), "null D3D12 update rejected");
    check(!device->UpdateBuffer(updateBuffer, 0, updateWords, 0), "zero-size D3D12 update rejected");
    check(!device->UpdateBuffer(updateBuffer, sizeof(updateWords), updateWords, sizeof(patch)),
          "out-of-range D3D12 update rejected");
    check(!device->UpdateBuffer(updateBuffer, UINT64_MAX - 3, updateWords, 8),
          "overflow-shaped D3D12 update rejected");
    BufferDesc nonUpdateDesc = updateDesc;
    nonUpdateDesc.persistentMap = false;
    const BufferHandle nonUpdateBuffer = device->CreateBuffer(nonUpdateDesc);
    check(static_cast<bool>(nonUpdateBuffer), "ordinary D3D12 host-visible buffer created");
    check(!device->UpdateBuffer(nonUpdateBuffer, 0, updateWords, sizeof(patch)),
          "ordinary buffer rejects UpdateBuffer");
    BufferDesc invalidMapDesc = updateDesc;
    invalidMapDesc.residency = MemoryResidency::DeviceLocal;
    check(!device->CreateBuffer(invalidMapDesc), "persistentMap with DeviceLocal residency rejected");
    device->Destroy(updateBuffer);
    check(!device->UpdateBuffer(updateBuffer, 0, updateWords, sizeof(patch)),
          "destroyed D3D12 update handle is rejected");
    device->Destroy(nonUpdateBuffer);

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
    const TextureHandle offscreen = device->CreateTexture(offscreenDesc);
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
            std::string report;
            const bool pixels = rhi_test::CheckRenderedPixels(*device, swapChain, surfaceW, surfaceH,
                                                               /*flipY=*/true, report);
            std::cout << "offscreen composite pixel verification: "
                      << (pixels ? "PASS" : "FAIL") << " | " << report << "\n";
            check(pixels, "offscreen image survives native copy into the swap chain");
        }
        check(device->Present(swapChain), "present offscreen composite");
    }
    device->Destroy(offscreen);

    std::string allocatorReport;
    const bool allocatorOk = rhi_test::CheckTransientTextureAllocator(
        *device, surfaceW, surfaceH, allocatorReport);
    std::cout << "D3D12 transient allocator verification: "
              << (allocatorOk ? "PASS" : "FAIL") << " | " << allocatorReport << std::endl;
    check(allocatorOk, "D3D12 three-slot allocator is fence-safe and resize-safe");

    std::string aliasReport;
    const bool aliasPixels = rhi_test::CheckPhysicalTextureAliasing(
        *device, swapChain, depth, pipeline, vertexBuffer, indexBuffer,
        surfaceW, surfaceH, true, aliasReport);
    std::cout << "D3D12 physical texture alias verification: "
              << (aliasPixels ? "PASS" : "FAIL") << " | " << aliasReport << std::endl;
    check(aliasPixels, "D3D12 distinct placed textures safely alias one native allocation");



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
    std::cout << "frames rendered through D3D12: " << renderedFrames << std::endl;

    std::string timestampReport;
    const bool timestampOk = rhi_test::CheckGpuTimestamps(*device, timestampReport);
    std::cout << "D3D12 native GPU timestamp verification: "
              << (timestampOk ? "PASS" : "FAIL") << " | " << timestampReport << std::endl;
    check(timestampOk, "D3D12 native GPU timestamps produce completed nonzero measurements");

    // --- isolated multi-pipeline compute handoff -----------------------------
    // Pipeline A writes a storage buffer. Pipeline B switches root signature,
    // reads A's output through an SRV, and writes a second UAV. A fenced copy
    // to a Readback buffer verifies the actual GPU results (not submission only).
    constexpr char kComputeWrite[] = R"(
RWStructuredBuffer<uint> values : register(u0);
[numthreads(1, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) { values[id.x] = id.x + 1; }
)";
    constexpr char kComputeReadWrite[] = R"(
StructuredBuffer<uint> sourceValues : register(t0);
RWStructuredBuffer<uint> destinationValues : register(u0);
[numthreads(1, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    destinationValues[id.x] = sourceValues[id.x] * 3 + 7;
}
)";
    constexpr char kComputeIncrement[] = R"(
RWStructuredBuffer<uint> values : register(u0);
[numthreads(1, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) { values[id.x] += 1; }
)";
    const ShaderHandle computeWriteShader = device->CreateShader(
        ShaderStage::Compute, kComputeWrite, sizeof(kComputeWrite) - 1, "CSMain", "cs_5_0");
    const ShaderHandle computeReadWriteShader = device->CreateShader(
        ShaderStage::Compute, kComputeReadWrite, sizeof(kComputeReadWrite) - 1, "CSMain", "cs_5_0");
    const ShaderHandle computeIncrementShader = device->CreateShader(
        ShaderStage::Compute, kComputeIncrement, sizeof(kComputeIncrement) - 1, "CSMain", "cs_5_0");
    check(static_cast<bool>(computeWriteShader), "multi-pipeline compute writer shader compiles");
    check(static_cast<bool>(computeReadWriteShader), "multi-pipeline compute reader/writer shader compiles");
    check(static_cast<bool>(computeIncrementShader), "multi-dispatch UAV increment shader compiles");
    const ComputeStorageBindingDesc writerBindings[] = {
        {0, StorageBufferAccess::WriteOnly},
    };
    const ComputeStorageBindingDesc readerWriterBindings[] = {
        {0, StorageBufferAccess::ReadOnly},
        {1, StorageBufferAccess::WriteOnly},
    };
    ComputePipelineDesc writerDesc;
    writerDesc.computeShader = computeWriteShader;
    writerDesc.storageBindings = writerBindings;
    writerDesc.storageBindingCount = 1;
    ComputePipelineDesc readerWriterDesc;
    readerWriterDesc.computeShader = computeReadWriteShader;
    readerWriterDesc.storageBindings = readerWriterBindings;
    readerWriterDesc.storageBindingCount = 2;
    const ComputeStorageBindingDesc incrementBindings[] = {
        {0, StorageBufferAccess::ReadWrite},
    };
    ComputePipelineDesc incrementDesc;
    incrementDesc.computeShader = computeIncrementShader;
    incrementDesc.storageBindings = incrementBindings;
    incrementDesc.storageBindingCount = 1;
    const ComputePipelineHandle writerPipeline = device->CreateComputePipeline(writerDesc);
    const ComputePipelineHandle readerWriterPipeline = device->CreateComputePipeline(readerWriterDesc);
    const ComputePipelineHandle incrementPipeline = device->CreateComputePipeline(incrementDesc);
    check(static_cast<bool>(writerPipeline), "multi-pipeline writer pipeline created");
    check(static_cast<bool>(readerWriterPipeline), "multi-pipeline reader/writer pipeline created");
    check(static_cast<bool>(incrementPipeline), "repeated-dispatch read/write pipeline created");

    constexpr std::uint32_t kComputeWords = 4;
    constexpr std::uint16_t storageCopySource =
        static_cast<std::uint16_t>(BufferUsage::Storage) |
        static_cast<std::uint16_t>(BufferUsage::CopySource);
    const BufferHandle computeIntermediate = device->CreateBuffer([] {
        BufferDesc d;
        d.sizeBytes = sizeof(std::uint32_t) * kComputeWords;
        d.usage = static_cast<std::uint16_t>(BufferUsage::Storage);
        d.residency = MemoryResidency::DeviceLocal;
        return d;
    }());
    const BufferHandle computeOutput = device->CreateBuffer([] {
        BufferDesc d;
        d.sizeBytes = sizeof(std::uint32_t) * kComputeWords;
        d.usage = storageCopySource;
        d.residency = MemoryResidency::DeviceLocal;
        return d;
    }());
    const BufferHandle computeReadback = device->CreateBuffer([] {
        BufferDesc d;
        d.sizeBytes = sizeof(std::uint32_t) * kComputeWords;
        d.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        d.residency = MemoryResidency::Readback;
        return d;
    }());
    check(static_cast<bool>(computeIntermediate), "compute intermediate storage buffer created");
    check(static_cast<bool>(computeOutput), "compute output storage/copy buffer created");
    check(static_cast<bool>(computeReadback), "compute readback buffer created");

    bool computeRecorded = false;
    const CommandListHandle computeCommands = device->BeginCommandList();
    if (computeCommands && computeIntermediate && computeOutput && computeReadback &&
        writerPipeline && readerWriterPipeline) {
        bool ok = true;
        ok &= device->TransitionBuffer(computeCommands, computeIntermediate, BufferState::StorageWrite);
        ok &= device->TransitionBuffer(computeCommands, computeOutput, BufferState::StorageWrite);
        ok &= device->BindComputePipeline(computeCommands, writerPipeline);
        ok &= device->BindStorageBuffer(computeCommands, 0, computeIntermediate, 0,
                                        sizeof(std::uint32_t) * kComputeWords);
        ok &= device->Dispatch(computeCommands, kComputeWords, 1, 1);
        check(ok, ok ? "first compute dispatch recorded" : device->LastError().c_str());
        if (ok) {
            ok &= device->TransitionBuffer(computeCommands, computeIntermediate, BufferState::StorageRead);
            ok &= device->BindComputePipeline(computeCommands, readerWriterPipeline);
            ok &= device->BindStorageBuffer(computeCommands, 0, computeIntermediate, 0,
                                            sizeof(std::uint32_t) * kComputeWords);
            ok &= device->BindStorageBuffer(computeCommands, 1, computeOutput, 0,
                                            sizeof(std::uint32_t) * kComputeWords);
            ok &= device->Dispatch(computeCommands, kComputeWords, 1, 1);
            check(ok, ok ? "second compute dispatch recorded after pipeline switch" : device->LastError().c_str());
        }
        // Repeatedly dispatch a read/write pipeline against the same UAV.
        // StorageWrite -> StorageReadWrite emits a D3D12 UAV barrier even
        // though both map to UNORDERED_ACCESS; this models per-level passes.
        if (ok) {
            ok &= device->TransitionBuffer(computeCommands, computeOutput, BufferState::StorageReadWrite);
            ok &= device->BindComputePipeline(computeCommands, incrementPipeline);
            ok &= device->BindStorageBuffer(computeCommands, 0, computeOutput, 0,
                                            sizeof(std::uint32_t) * kComputeWords);
            ok &= device->Dispatch(computeCommands, kComputeWords, 1, 1);
            check(ok, ok ? "third compute dispatch recorded after UAV barrier" : device->LastError().c_str());
        }
        if (ok) {
            ok &= device->TransitionBuffer(computeCommands, computeOutput, BufferState::StorageReadWrite);
            ok &= device->BindComputePipeline(computeCommands, incrementPipeline);
            ok &= device->BindStorageBuffer(computeCommands, 0, computeOutput, 0,
                                            sizeof(std::uint32_t) * kComputeWords);
            ok &= device->Dispatch(computeCommands, kComputeWords, 1, 1);
            check(ok, ok ? "fourth compute dispatch recorded after repeated UAV barrier" : device->LastError().c_str());
        }
        if (ok) {
            ok &= device->TransitionBuffer(computeCommands, computeOutput, BufferState::CopySource);
            ok &= device->TransitionBuffer(computeCommands, computeReadback, BufferState::CopyDestination);
            ok &= device->CopyBuffer(computeCommands, computeOutput, 0, computeReadback, 0,
                                     sizeof(std::uint32_t) * kComputeWords);
            ok &= device->TransitionBuffer(computeCommands, computeReadback, BufferState::HostRead);
            check(ok, ok ? "compute result copied to readback" : device->LastError().c_str());
        }
        if (ok) {
            device->EndCommandList(computeCommands);
            const std::uint64_t computeFence = device->Submit(computeCommands);
            check(computeFence != 0, "multi-pipeline compute submitted");
            if (computeFence && device->WaitForValue(computeFence)) {
                std::uint32_t actual[kComputeWords]{};
                const bool read = device->ReadBuffer(computeReadback, 0, actual, sizeof(actual));
                check(read, read ? "compute readback mapped" : device->LastError().c_str());
                constexpr std::uint32_t expected[kComputeWords] = {12, 15, 18, 21};
                bool matches = read;
                for (std::uint32_t i = 0; i < kComputeWords && matches; ++i)
                    matches &= actual[i] == expected[i];
                std::cout << "D3D12 multi-pipeline compute readback: "
                          << (matches ? "PASS" : "FAIL") << " | actual="
                          << actual[0] << "," << actual[1] << "," << actual[2] << "," << actual[3] << "\n";
                check(matches, "multi-pipeline and repeated UAV dispatches produce exact readback");
                computeRecorded = true;
            } else check(false, "multi-pipeline compute fence completes");
        }
    } else {
        check(false, "multi-pipeline compute resources and command list created");
    }
    (void)computeRecorded;
    device->Destroy(computeIntermediate);
    device->Destroy(computeOutput);
    device->Destroy(computeReadback);
    device->Destroy(writerPipeline);
    device->Destroy(readerWriterPipeline);
    device->Destroy(incrementPipeline);
    device->Destroy(computeWriteShader);
    device->Destroy(computeReadWriteShader);
    device->Destroy(computeIncrementShader);

    // Isolate the exact five-binding compact-leaf emission pipeline used by Black-Mesh.
    struct TestClusterInput {
        float boundsMin[4]{};
        float boundsMax[4]{};
        std::uint32_t draw[4]{};
    };
    static_assert(sizeof(TestClusterInput) == 48);
    TestClusterInput leafCluster{};
    leafCluster.draw[0] = 3;
    leafCluster.draw[1] = 7;
    leafCluster.draw[2] = 5;
    const std::uint32_t leafVisibleClusters[2] = {1u, 0u};
    float leafFrustum[28]{};
    for (std::uint32_t p = 0; p < 6; ++p) leafFrustum[p * 4 + 3] = 1.0f;
    const std::uint32_t leafCapacity = 1u;
    std::memcpy(&leafFrustum[24], &leafCapacity, sizeof(leafCapacity));
    std::memcpy(&leafFrustum[25], &leafCapacity, sizeof(leafCapacity));
    std::memcpy(&leafFrustum[26], &leafCapacity, sizeof(leafCapacity));
    const std::uint32_t zeroLeafDrawCount = 0;
    const std::uint16_t leafStorageUpload =
        static_cast<std::uint16_t>(BufferUsage::Storage) |
        static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    auto createLeafInput = [&](std::uint64_t bytes, const void* initial) {
        BufferDesc d;
        d.sizeBytes = bytes;
        d.usage = leafStorageUpload;
        d.residency = MemoryResidency::DeviceLocal;
        d.initialData = initial;
        return device->CreateBuffer(d);
    };
    const BufferHandle leafVisibleClustersBuffer =
        createLeafInput(sizeof(leafVisibleClusters), leafVisibleClusters);
    const BufferHandle leafClusterBuffer = createLeafInput(sizeof(leafCluster), &leafCluster);
    const BufferHandle leafFrustumBuffer = createLeafInput(sizeof(leafFrustum), leafFrustum);
    BufferDesc leafArgsDesc;
    leafArgsDesc.sizeBytes = 32;
    leafArgsDesc.usage = storageCopySource;
    leafArgsDesc.residency = MemoryResidency::DeviceLocal;
    const BufferHandle leafArgsBuffer = device->CreateBuffer(leafArgsDesc);
    BufferDesc leafDrawCountDesc;
    leafDrawCountDesc.sizeBytes = sizeof(std::uint32_t);
    leafDrawCountDesc.usage = static_cast<std::uint16_t>(BufferUsage::Storage) |
                              static_cast<std::uint16_t>(BufferUsage::CopySource);
    leafDrawCountDesc.residency = MemoryResidency::DeviceLocal;
    leafDrawCountDesc.initialData = &zeroLeafDrawCount;
    const BufferHandle leafDrawCountBuffer = device->CreateBuffer(leafDrawCountDesc);
    BufferDesc leafReadbackDesc;
    leafReadbackDesc.sizeBytes = 32;
    leafReadbackDesc.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    leafReadbackDesc.residency = MemoryResidency::Readback;
    const BufferHandle leafReadbackBuffer = device->CreateBuffer(leafReadbackDesc);
    const ShaderHandle leafCullShader = device->CreateShader(
        ShaderStage::Compute, black::shaders::kLeafCullHlsl,
        sizeof(black::shaders::kLeafCullHlsl) - 1, "main", "cs_5_0");
    const ComputeStorageBindingDesc leafCullBindings[] = {
        {0, StorageBufferAccess::ReadOnly}, {1, StorageBufferAccess::ReadOnly},
        {2, StorageBufferAccess::ReadOnly}, {3, StorageBufferAccess::WriteOnly},
        {4, StorageBufferAccess::ReadWrite},
    };
    ComputePipelineDesc leafCullDesc;
    leafCullDesc.computeShader = leafCullShader;
    leafCullDesc.storageBindings = leafCullBindings;
    leafCullDesc.storageBindingCount = 5;
    const ComputePipelineHandle leafCullPipeline = device->CreateComputePipeline(leafCullDesc);
    check(leafVisibleClustersBuffer && leafClusterBuffer && leafFrustumBuffer &&
          leafArgsBuffer && leafDrawCountBuffer && leafReadbackBuffer,
          "D3D12 leaf-cull test buffers created");
    check(static_cast<bool>(leafCullShader), "D3D12 canonical leaf-cull HLSL compiles");
    check(static_cast<bool>(leafCullPipeline), "D3D12 five-binding compact-leaf pipeline created");
    bool leafCullOk = leafVisibleClustersBuffer && leafClusterBuffer && leafFrustumBuffer &&
        leafArgsBuffer && leafDrawCountBuffer && leafReadbackBuffer && leafCullShader && leafCullPipeline;
    const CommandListHandle leafCommands = device->BeginCommandList();
    leafCullOk = leafCullOk && static_cast<bool>(leafCommands);
    if (leafCommands) {
        leafCullOk &= device->TransitionBuffer(leafCommands, leafVisibleClustersBuffer, BufferState::StorageRead);
        leafCullOk &= device->TransitionBuffer(leafCommands, leafClusterBuffer, BufferState::StorageRead);
        leafCullOk &= device->TransitionBuffer(leafCommands, leafFrustumBuffer, BufferState::StorageRead);
        leafCullOk &= device->TransitionBuffer(leafCommands, leafArgsBuffer, BufferState::StorageWrite);
        leafCullOk &= device->TransitionBuffer(leafCommands, leafDrawCountBuffer, BufferState::StorageWrite);
        leafCullOk &= device->BindComputePipeline(leafCommands, leafCullPipeline);
        leafCullOk &= device->BindStorageBuffer(leafCommands, 0, leafVisibleClustersBuffer, 0,
                                                sizeof(leafVisibleClusters));
        leafCullOk &= device->BindStorageBuffer(leafCommands, 1, leafClusterBuffer, 0, sizeof(leafCluster));
        leafCullOk &= device->BindStorageBuffer(leafCommands, 2, leafFrustumBuffer, 0, sizeof(leafFrustum));
        leafCullOk &= device->BindStorageBuffer(leafCommands, 3, leafArgsBuffer, 0, 32);
        leafCullOk &= device->BindStorageBuffer(leafCommands, 4, leafDrawCountBuffer, 0,
                                                sizeof(std::uint32_t));
        leafCullOk &= device->Dispatch(leafCommands, 1, 1, 1);
        if (leafCullOk) {
            leafCullOk &= device->TransitionBuffer(leafCommands, leafArgsBuffer, BufferState::CopySource);
            leafCullOk &= device->TransitionBuffer(leafCommands, leafDrawCountBuffer, BufferState::CopySource);
            leafCullOk &= device->TransitionBuffer(leafCommands, leafReadbackBuffer, BufferState::CopyDestination);
            leafCullOk &= device->CopyBuffer(leafCommands, leafArgsBuffer, 0, leafReadbackBuffer, 0,
                                             sizeof(DrawIndexedIndirectArgs));
            leafCullOk &= device->CopyBuffer(leafCommands, leafDrawCountBuffer, 0, leafReadbackBuffer, 20,
                                             sizeof(std::uint32_t));
            leafCullOk &= device->TransitionBuffer(leafCommands, leafReadbackBuffer, BufferState::HostRead);
        }
        device->EndCommandList(leafCommands);
        const std::uint64_t leafFence = device->Submit(leafCommands);
        check(leafCullOk && leafFence != 0, "D3D12 compact-leaf dispatch and readback submitted");
        if (leafCullOk && leafFence && device->WaitForValue(leafFence)) {
            DrawIndexedIndirectArgs actual{};
            std::uint32_t actualDrawCount = 0;
            const bool read = device->ReadBuffer(leafReadbackBuffer, 0, &actual, sizeof(actual)) &&
                device->ReadBuffer(leafReadbackBuffer, 20, &actualDrawCount, sizeof(actualDrawCount));
            const bool matches = read && actual.indexCountPerInstance == 3 &&
                actual.instanceCount == 1 && actual.firstIndex == 7 &&
                actual.vertexOffset == 5 && actual.firstInstance == 0 && actualDrawCount == 1;
            std::cout << "D3D12 compact-leaf pipeline readback: " << (matches ? "PASS" : "FAIL")
                      << " | actual=" << actual.indexCountPerInstance << "/" << actual.instanceCount
                      << "/" << actual.firstIndex << "/" << actual.vertexOffset
                      << " | drawCount=" << actualDrawCount << "\n";
            check(read, read ? "D3D12 compact-leaf readback mapped" : device->LastError().c_str());
            check(matches, "D3D12 five-binding leaf shader writes exact indirect arguments and draw count");
        } else check(false, "D3D12 compact-leaf fence completes");
    } else check(false, "D3D12 compact-leaf command list created");
    // Adversarial leaf-emission cases: malformed upstream compacted data must
    // fail closed before dereferencing payload entries or reserving an
    // indirect-argument slot.
    auto runLeafFailClosedCase = [&](const std::uint32_t visible[2], const char* message) {
        const BufferHandle caseVisible =
            createLeafInput(sizeof(std::uint32_t) * 2u, visible);
        BufferDesc caseDrawCountDesc = leafDrawCountDesc;
        caseDrawCountDesc.initialData = &zeroLeafDrawCount;
        const BufferHandle caseDrawCount = device->CreateBuffer(caseDrawCountDesc);
        bool ok = caseVisible && caseDrawCount;
        const CommandListHandle commands = device->BeginCommandList();
        ok = ok && static_cast<bool>(commands);
        if (commands) {
            ok &= device->TransitionBuffer(commands, caseVisible, BufferState::StorageRead);
            ok &= device->TransitionBuffer(commands, leafClusterBuffer, BufferState::StorageRead);
            ok &= device->TransitionBuffer(commands, leafFrustumBuffer, BufferState::StorageRead);
            ok &= device->TransitionBuffer(commands, leafArgsBuffer, BufferState::StorageWrite);
            ok &= device->TransitionBuffer(commands, caseDrawCount, BufferState::StorageWrite);
            ok &= device->BindComputePipeline(commands, leafCullPipeline);
            ok &= device->BindStorageBuffer(commands, 0, caseVisible, 0,
                                            sizeof(std::uint32_t) * 2u);
            ok &= device->BindStorageBuffer(commands, 1, leafClusterBuffer, 0, sizeof(leafCluster));
            ok &= device->BindStorageBuffer(commands, 2, leafFrustumBuffer, 0, sizeof(leafFrustum));
            ok &= device->BindStorageBuffer(commands, 3, leafArgsBuffer, 0, 32);
            ok &= device->BindStorageBuffer(commands, 4, caseDrawCount, 0,
                                            sizeof(std::uint32_t));
            ok &= device->Dispatch(commands, 1, 1, 1);
            if (ok) {
                ok &= device->TransitionBuffer(commands, caseDrawCount, BufferState::CopySource);
                ok &= device->TransitionBuffer(commands, leafReadbackBuffer, BufferState::CopyDestination);
                ok &= device->CopyBuffer(commands, caseDrawCount, 0, leafReadbackBuffer, 20,
                                         sizeof(std::uint32_t));
                ok &= device->TransitionBuffer(commands, leafReadbackBuffer, BufferState::HostRead);
            }
            device->EndCommandList(commands);
            const std::uint64_t fence = device->Submit(commands);
            ok &= fence != 0 && device->WaitForValue(fence);
        }
        std::uint32_t actualDrawCount = UINT32_MAX;
        if (ok) {
            ok &= device->ReadBuffer(leafReadbackBuffer, 20, &actualDrawCount,
                                     sizeof(actualDrawCount));
        }
        check(ok && actualDrawCount == 0u, message);
        device->Destroy(caseDrawCount);
        device->Destroy(caseVisible);
    };
    const std::uint32_t malformedLeafCount[2] = {2u, 0u};
    runLeafFailClosedCase(
        malformedLeafCount,
        "D3D12 leaf shader rejects encoded count beyond visible-buffer capacity");
    const std::uint32_t malformedLeafCluster[2] = {1u, 1u};
    runLeafFailClosedCase(
        malformedLeafCluster,
        "D3D12 leaf shader rejects out-of-range compacted cluster ID");

    // Output-capacity stress: two valid clusters race for one indirect draw
    // slot. The CAS reservation must cap drawCount at one and never write a
    // second command past the declared output capacity.
    TestClusterInput saturationClusters[2] = {leafCluster, leafCluster};
    saturationClusters[1].draw[1] = 11u;
    saturationClusters[1].draw[2] = 9u;
    const std::uint32_t saturationVisible[3] = {2u, 0u, 1u};
    float saturationFrustum[28]{};
    for (std::uint32_t p = 0; p < 6; ++p) saturationFrustum[p * 4 + 3] = 1.0f;
    const std::uint32_t twoCapacity = 2u;
    const std::uint32_t oneDrawCapacity = 1u;
    std::memcpy(&saturationFrustum[24], &twoCapacity, sizeof(twoCapacity));
    std::memcpy(&saturationFrustum[25], &twoCapacity, sizeof(twoCapacity));
    std::memcpy(&saturationFrustum[26], &oneDrawCapacity, sizeof(oneDrawCapacity));
    const BufferHandle saturationVisibleBuffer =
        createLeafInput(sizeof(saturationVisible), saturationVisible);
    const BufferHandle saturationClusterBuffer =
        createLeafInput(sizeof(saturationClusters), saturationClusters);
    const BufferHandle saturationFrustumBuffer =
        createLeafInput(sizeof(saturationFrustum), saturationFrustum);
    BufferDesc saturationDrawCountDesc = leafDrawCountDesc;
    saturationDrawCountDesc.initialData = &zeroLeafDrawCount;
    const BufferHandle saturationDrawCountBuffer = device->CreateBuffer(saturationDrawCountDesc);
    bool saturationOk = saturationVisibleBuffer && saturationClusterBuffer &&
        saturationFrustumBuffer && saturationDrawCountBuffer;
    const CommandListHandle saturationCommands = device->BeginCommandList();
    saturationOk = saturationOk && static_cast<bool>(saturationCommands);
    if (saturationCommands) {
        saturationOk &= device->TransitionBuffer(
            saturationCommands, saturationVisibleBuffer, BufferState::StorageRead);
        saturationOk &= device->TransitionBuffer(
            saturationCommands, saturationClusterBuffer, BufferState::StorageRead);
        saturationOk &= device->TransitionBuffer(
            saturationCommands, saturationFrustumBuffer, BufferState::StorageRead);
        saturationOk &= device->TransitionBuffer(
            saturationCommands, leafArgsBuffer, BufferState::StorageWrite);
        saturationOk &= device->TransitionBuffer(
            saturationCommands, saturationDrawCountBuffer, BufferState::StorageWrite);
        saturationOk &= device->BindComputePipeline(saturationCommands, leafCullPipeline);
        saturationOk &= device->BindStorageBuffer(
            saturationCommands, 0, saturationVisibleBuffer, 0, sizeof(saturationVisible));
        saturationOk &= device->BindStorageBuffer(
            saturationCommands, 1, saturationClusterBuffer, 0, sizeof(saturationClusters));
        saturationOk &= device->BindStorageBuffer(
            saturationCommands, 2, saturationFrustumBuffer, 0, sizeof(saturationFrustum));
        saturationOk &= device->BindStorageBuffer(
            saturationCommands, 3, leafArgsBuffer, 0, sizeof(DrawIndexedIndirectArgs));
        saturationOk &= device->BindStorageBuffer(
            saturationCommands, 4, saturationDrawCountBuffer, 0, sizeof(std::uint32_t));
        saturationOk &= device->Dispatch(saturationCommands, 1, 1, 1);
        if (saturationOk) {
            saturationOk &= device->TransitionBuffer(
                saturationCommands, saturationDrawCountBuffer, BufferState::CopySource);
            saturationOk &= device->TransitionBuffer(
                saturationCommands, leafReadbackBuffer, BufferState::CopyDestination);
            saturationOk &= device->CopyBuffer(
                saturationCommands, saturationDrawCountBuffer, 0, leafReadbackBuffer, 20,
                sizeof(std::uint32_t));
            saturationOk &= device->TransitionBuffer(
                saturationCommands, leafReadbackBuffer, BufferState::HostRead);
        }
        device->EndCommandList(saturationCommands);
        const std::uint64_t saturationFence = device->Submit(saturationCommands);
        saturationOk &= saturationFence != 0 && device->WaitForValue(saturationFence);
    }
    std::uint32_t saturationDrawCount = UINT32_MAX;
    if (saturationOk) {
        saturationOk &= device->ReadBuffer(
            leafReadbackBuffer, 20, &saturationDrawCount, sizeof(saturationDrawCount));
    }
    check(saturationOk && saturationDrawCount == 1u,
          "D3D12 leaf shader caps indirect emission at declared draw capacity");
    device->Destroy(saturationDrawCountBuffer);
    device->Destroy(saturationFrustumBuffer);
    device->Destroy(saturationClusterBuffer);
    device->Destroy(saturationVisibleBuffer);

    constexpr char kStructArgsWriter[] = R"(
RWStructuredBuffer<uint> args : register(u0);
[numthreads(1, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    uint base = id.x * 5u;
    args[base + 0u] = 3;
    args[base + 1u] = 1;
    args[base + 2u] = 7;
    args[base + 3u] = 5;
    args[base + 4u] = 0;
}
)";
    const ShaderHandle structArgsShader = device->CreateShader(
        ShaderStage::Compute, kStructArgsWriter, sizeof(kStructArgsWriter) - 1, "main", "cs_5_0");
    const ComputeStorageBindingDesc structArgsBindings[] = {{0, StorageBufferAccess::WriteOnly}};
    ComputePipelineDesc structArgsDesc;
    structArgsDesc.computeShader = structArgsShader;
    structArgsDesc.storageBindings = structArgsBindings;
    structArgsDesc.storageBindingCount = 1;
    const ComputePipelineHandle structArgsPipeline = device->CreateComputePipeline(structArgsDesc);
    bool structArgsOk = structArgsShader && structArgsPipeline;
    const CommandListHandle structArgsCommands = device->BeginCommandList();
    structArgsOk = structArgsOk && static_cast<bool>(structArgsCommands);
    if (structArgsCommands) {
        structArgsOk &= device->TransitionBuffer(structArgsCommands, leafArgsBuffer, BufferState::StorageWrite);
        structArgsOk &= device->BindComputePipeline(structArgsCommands, structArgsPipeline);
        structArgsOk &= device->BindStorageBuffer(structArgsCommands, 0, leafArgsBuffer, 0, 32);
        structArgsOk &= device->Dispatch(structArgsCommands, 1, 1, 1);
        structArgsOk &= device->TransitionBuffer(structArgsCommands, leafArgsBuffer, BufferState::CopySource);
        structArgsOk &= device->TransitionBuffer(structArgsCommands, leafReadbackBuffer, BufferState::CopyDestination);
        structArgsOk &= device->CopyBuffer(structArgsCommands, leafArgsBuffer, 0, leafReadbackBuffer, 0,
                                           sizeof(DrawIndexedIndirectArgs));
        structArgsOk &= device->TransitionBuffer(structArgsCommands, leafReadbackBuffer, BufferState::HostRead);
        device->EndCommandList(structArgsCommands);
        const std::uint64_t structArgsFence = device->Submit(structArgsCommands);
        structArgsOk &= structArgsFence != 0 && device->WaitForValue(structArgsFence);
        if (structArgsOk) {
            DrawIndexedIndirectArgs actual{};
            const bool read = device->ReadBuffer(leafReadbackBuffer, 0, &actual, sizeof(actual));
            const bool matches = read && actual.indexCountPerInstance == 3 &&
                actual.instanceCount == 1 && actual.firstIndex == 7 &&
                actual.vertexOffset == 5 && actual.firstInstance == 0;
            std::cout << "D3D12 structured indirect-args writer: " << (matches ? "PASS" : "FAIL")
                      << " | actual=" << actual.indexCountPerInstance << "/" << actual.instanceCount
                      << "/" << actual.firstIndex << "/" << actual.vertexOffset << "\n";
            check(read, read ? "D3D12 structured indirect-args readback mapped" : device->LastError().c_str());
            check(matches, "D3D12 one-binding structured indirect-args writer readback");
        } else check(false, "D3D12 one-binding structured indirect-args writer completes");
    } else check(false, "D3D12 one-binding structured indirect-args resources created");
    device->Destroy(structArgsPipeline);
    device->Destroy(structArgsShader);

    // --- GPU-generated indirect dispatch -------------------------------------
    check(device->SupportsIndirectDispatch(), "D3D12 reports native indirect dispatch support");
    check(device->SupportsIndirectDrawCount(), "D3D12 reports native GPU count-buffer indirect draws");
    constexpr char kIndirectDispatchWriter[] = R"(
StructuredBuffer<uint> activeCount : register(t0);
RWStructuredBuffer<uint> dispatchArgs : register(u0);
[numthreads(1, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    dispatchArgs[0] = (activeCount[0] / 64u) + ((activeCount[0] % 64u) != 0u ? 1u : 0u);
    dispatchArgs[1] = 1u;
    dispatchArgs[2] = 1u;
}
)";
    constexpr char kIndirectDispatchTarget[] = R"(
RWStructuredBuffer<uint> output : register(u0);
[numthreads(1, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) { output[id.x] = 0x00C0FFEEu + id.x; }
)";
    const ShaderHandle indirectDispatchWriterShader = device->CreateShader(
        ShaderStage::Compute, kIndirectDispatchWriter, sizeof(kIndirectDispatchWriter) - 1, "main", "cs_5_0");
    const ShaderHandle indirectDispatchTargetShader = device->CreateShader(
        ShaderStage::Compute, kIndirectDispatchTarget, sizeof(kIndirectDispatchTarget) - 1, "main", "cs_5_0");
    const ComputeStorageBindingDesc indirectDispatchWriterBindings[] = {
        {0, StorageBufferAccess::ReadOnly}, {1, StorageBufferAccess::WriteOnly}};
    const ComputeStorageBindingDesc indirectDispatchTargetBindings[] = {
        {0, StorageBufferAccess::WriteOnly}};
    ComputePipelineDesc indirectDispatchWriterDesc;
    indirectDispatchWriterDesc.computeShader = indirectDispatchWriterShader;
    indirectDispatchWriterDesc.storageBindings = indirectDispatchWriterBindings;
    indirectDispatchWriterDesc.storageBindingCount = 2;
    const ComputePipelineHandle indirectDispatchWriterPipeline =
        device->CreateComputePipeline(indirectDispatchWriterDesc);
    ComputePipelineDesc indirectDispatchTargetDesc;
    indirectDispatchTargetDesc.computeShader = indirectDispatchTargetShader;
    indirectDispatchTargetDesc.storageBindings = indirectDispatchTargetBindings;
    indirectDispatchTargetDesc.storageBindingCount = 1;
    const ComputePipelineHandle indirectDispatchTargetPipeline =
        device->CreateComputePipeline(indirectDispatchTargetDesc);
    const std::uint32_t activeCountValue = 65u;
    BufferDesc indirectDispatchCountDesc;
    indirectDispatchCountDesc.sizeBytes = sizeof(activeCountValue);
    indirectDispatchCountDesc.usage = static_cast<std::uint16_t>(BufferUsage::Storage) |
                                      static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    indirectDispatchCountDesc.residency = MemoryResidency::DeviceLocal;
    indirectDispatchCountDesc.initialData = &activeCountValue;
    const BufferHandle indirectDispatchCountBuffer = device->CreateBuffer(indirectDispatchCountDesc);
    BufferDesc indirectDispatchArgsDesc;
    indirectDispatchArgsDesc.sizeBytes = sizeof(DispatchIndirectArgs);
    indirectDispatchArgsDesc.usage = static_cast<std::uint16_t>(BufferUsage::Storage) |
                                     static_cast<std::uint16_t>(BufferUsage::IndirectArgs);
    indirectDispatchArgsDesc.residency = MemoryResidency::DeviceLocal;
    const BufferHandle indirectDispatchArgsBuffer = device->CreateBuffer(indirectDispatchArgsDesc);
    BufferDesc indirectDispatchOutputDesc;
    indirectDispatchOutputDesc.sizeBytes = sizeof(std::uint32_t) * 2;
    indirectDispatchOutputDesc.usage = static_cast<std::uint16_t>(BufferUsage::Storage) |
                                        static_cast<std::uint16_t>(BufferUsage::CopySource);
    indirectDispatchOutputDesc.residency = MemoryResidency::DeviceLocal;
    const BufferHandle indirectDispatchOutput = device->CreateBuffer(indirectDispatchOutputDesc);
    BufferDesc indirectDispatchReadbackDesc;
    indirectDispatchReadbackDesc.sizeBytes = sizeof(std::uint32_t) * 2;
    indirectDispatchReadbackDesc.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    indirectDispatchReadbackDesc.residency = MemoryResidency::Readback;
    const BufferHandle indirectDispatchReadback = device->CreateBuffer(indirectDispatchReadbackDesc);
    bool indirectDispatchOk = indirectDispatchWriterShader && indirectDispatchTargetShader &&
        indirectDispatchWriterPipeline && indirectDispatchTargetPipeline && indirectDispatchCountBuffer &&
        indirectDispatchArgsBuffer && indirectDispatchOutput && indirectDispatchReadback;
    const CommandListHandle indirectDispatchCommands = device->BeginCommandList();
    indirectDispatchOk = indirectDispatchOk && static_cast<bool>(indirectDispatchCommands);
    if (indirectDispatchCommands) {
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchCountBuffer,
                                                        BufferState::StorageRead);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchArgsBuffer,
                                                        BufferState::StorageWrite);
        indirectDispatchOk &= device->BindComputePipeline(indirectDispatchCommands, indirectDispatchWriterPipeline);
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 0,
            indirectDispatchCountBuffer, 0, sizeof(activeCountValue));
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 1,
            indirectDispatchArgsBuffer, 0, sizeof(DispatchIndirectArgs));
        indirectDispatchOk &= device->Dispatch(indirectDispatchCommands, 1, 1, 1);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchArgsBuffer,
                                                        BufferState::IndirectArgument);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchOutput,
                                                        BufferState::StorageWrite);
        indirectDispatchOk &= device->BindComputePipeline(indirectDispatchCommands, indirectDispatchTargetPipeline);
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 0,
            indirectDispatchOutput, 0, sizeof(std::uint32_t) * 2);
        indirectDispatchOk &= device->DispatchIndirect(indirectDispatchCommands, indirectDispatchArgsBuffer, 0);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchOutput,
                                                        BufferState::CopySource);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchReadback,
                                                        BufferState::CopyDestination);
        indirectDispatchOk &= device->CopyBuffer(indirectDispatchCommands, indirectDispatchOutput, 0,
            indirectDispatchReadback, 0, sizeof(std::uint32_t) * 2);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchReadback,
                                                        BufferState::HostRead);
        device->EndCommandList(indirectDispatchCommands);
        const std::uint64_t indirectDispatchFence = device->Submit(indirectDispatchCommands);
        indirectDispatchOk &= indirectDispatchFence != 0 && device->WaitForValue(indirectDispatchFence);
    }
    std::uint32_t indirectDispatchValues[2]{};
    const bool indirectDispatchRead = indirectDispatchOk &&
        device->ReadBuffer(indirectDispatchReadback, 0, indirectDispatchValues, sizeof(indirectDispatchValues));
    const bool indirectDispatchMatches = indirectDispatchRead &&
        indirectDispatchValues[0] == 0x00C0FFEEu && indirectDispatchValues[1] == 0x00C0FFEFu;
    check(indirectDispatchOk, indirectDispatchOk ? "D3D12 GPU-generated indirect dispatch submitted and completed"
                                                 : device->LastError().c_str());
    std::cout << "D3D12 GPU-generated indirect-dispatch readback: "
              << (indirectDispatchMatches ? "PASS" : "FAIL")
              << " | groups=2 | values=0x" << std::hex << indirectDispatchValues[0]
              << "/0x" << indirectDispatchValues[1] << std::dec << "\n";
    check(indirectDispatchMatches,
          "D3D12 GPU count produces two indirect workgroups and both execute");
    device->Destroy(indirectDispatchReadback);
    device->Destroy(indirectDispatchOutput);
    device->Destroy(indirectDispatchArgsBuffer);
    device->Destroy(indirectDispatchCountBuffer);
    device->Destroy(indirectDispatchTargetPipeline);
    device->Destroy(indirectDispatchTargetShader);
    device->Destroy(indirectDispatchWriterPipeline);
    device->Destroy(indirectDispatchWriterShader);
    device->Destroy(leafVisibleClustersBuffer);
    device->Destroy(leafClusterBuffer);
    device->Destroy(leafFrustumBuffer);
    device->Destroy(leafArgsBuffer);
    device->Destroy(leafDrawCountBuffer);
    device->Destroy(leafReadbackBuffer);
    device->Destroy(leafCullPipeline);
    device->Destroy(leafCullShader);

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
    check(device->LastSubmittedSerial() == signaled, "D3D12 LastSubmittedSerial includes standalone Signal");
    check(!device->WaitForValue(0), "zero D3D12 fence value is rejected");
    check(!device->WaitForValue(signaled + 1), "unknown future D3D12 fence value is rejected");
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
