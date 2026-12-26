// Direct3D 11 backend tests (the fallback tier, contract v1.5). Environment-
// gated: requires a D3D11 adapter. The suite renders 30 frames through a
// hidden-window swap chain and asserts rendered pixels via
// ReadSwapChainPixels — execution alone was never pixel truth.
#include "rhi/rhi_device.h"
#include "rhi/rhi_d3d11.h"

#include "rhi_test_common.h"

#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string_view>

using namespace black::rhi;

namespace {
// Independent OS oracle: the default hardware selection is queried on an
// independently created bare D3D11 device; a hinted selection must match the
// first actual hardware DXGI adapter for that vendor. No graphics submission.
std::string DescriptorUtf8(const wchar_t* text) {
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                         text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string result(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                            text, -1, result.data(), size, nullptr, nullptr) != size)
        return {};
    result.pop_back();
    return result;
}

std::string ExpectedAdapterName(const char* gpuHint) {
    using Microsoft::WRL::ComPtr;
    if (gpuHint && *gpuHint) {
        const std::string_view hint(gpuHint);
        const UINT vendor = hint == "intel" || hint == "igpu" ? 0x8086u :
                            hint == "nvidia" ? 0x10DEu : hint == "amd" ? 0x1002u : 0u;
        if (!vendor) return {};
        ComPtr<IDXGIFactory1> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.ReleaseAndGetAddressOf()))))
            return {};
        for (UINT i = 0; ; ++i) {
            ComPtr<IDXGIAdapter1> adapter;
            const HRESULT result = factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf());
            if (FAILED(result) || !adapter) return {};
            DXGI_ADAPTER_DESC1 desc{};
            if (FAILED(adapter->GetDesc1(&desc))) return {};
            if (!(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && desc.VendorId == vendor)
                return DescriptorUtf8(desc.Description);
        }
    }

    constexpr D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
    };
    ComPtr<ID3D11Device> reference;
    for (const auto level : levels) {
        const HRESULT result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE,
            nullptr, 0, &level, 1, D3D11_SDK_VERSION,
            reference.ReleaseAndGetAddressOf(), nullptr, nullptr);
        if (SUCCEEDED(result) && reference) break;
    }
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC desc{};
    if (!reference || FAILED(reference.As(&dxgi)) || !dxgi ||
        FAILED(dxgi->GetAdapter(adapter.ReleaseAndGetAddressOf())) || !adapter ||
        FAILED(adapter->GetDesc(&desc))) return {};
    return DescriptorUtf8(desc.Description);
}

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

int main(int argc, char** argv) {
    const bool identityOnly = argc == 2 && std::strcmp(argv[1], "--adapter-identity-only") == 0;
    if (argc != 1 && !identityOnly) {
        std::cerr << "usage: rhi_d3d11_tests [--adapter-identity-only]\n";
        return EXIT_FAILURE;
    }
    int failures = 0;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    HWND hwnd = rhi_test::CreateHiddenWindow(L"BlackEngineRhiD3D11Test");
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
    desc.direct3DGeneration = {11, 0};
    desc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
    const auto expectedAdapter = ExpectedAdapterName(desc.gpuHint);
    // An unsupported explicit hint must never silently become default hardware.
    DeviceDesc invalidHint = desc;
    invalidHint.gpuHint = "not-a-supported-vendor";
    auto rejected = CreateDevice(Api::Direct3D, invalidHint, error);
    const bool unsupportedHintRefused = !rejected &&
        error.find("No D3D11 adapter matches gpuHint") != std::string::npos;
    rejected.reset();
    auto device = CreateDevice(Api::Direct3D, desc, error);
    if (!device) {
        std::cout << "note: D3D11 backend unavailable in this environment (" << error
                  << "); backend suite skipped\n";
        DestroyWindow(hwnd);
        UnregisterClassW(L"BlackEngineRhiD3D11Test", GetModuleHandleW(nullptr));
        return std::getenv("BLACK_ENGINE_REQUIRE_GPU") ? EXIT_FAILURE : EXIT_SUCCESS;
    }

    check(unsupportedHintRefused, "unsupported explicit hint refused");
    check(device->Api() == Api::Direct3D, "device reports its family");
    check(device->SupportsBufferUpdates(), "D3D11 advertises dynamic update support");
    check(device->SupportsInstanceStream(), "D3D11 binds the instance stream");
    check(!device->SupportsCompletionWait(), "D3D11 does not claim a completion fence wait");
    check(!expectedAdapter.empty(), "independent OS adapter description available");
    check(!expectedAdapter.empty() && device->AdapterName() == expectedAdapter,
          "D3D11 reports exact selected hardware adapter description");
    std::cout << "adapter: " << device->AdapterName() << "\n";
    std::cout << "DXGI reference name: " << expectedAdapter << "\n";
    std::cout << "backend: " << device->BackendName() << " (tier "
              << static_cast<int>(device->CapabilityTier()) << ")\n";
    // Tier honesty: the fallback tier never claims Crown (that is D3D12's).
    check(device->CapabilityTier() != Tier::Crown, "fallback tier never claims Crown");

    if (identityOnly) {
        device.reset();
        check(DestroyWindow(hwnd) != FALSE, "window destroyed after device");
        check(UnregisterClassW(L"BlackEngineRhiD3D11Test", GetModuleHandleW(nullptr)) != FALSE, "window class unregistered");
        std::cout << (failures ? "D3D11 adapter identity FAILED\n" : "D3D11 adapter identity PASS\n");
        return failures ? EXIT_FAILURE : EXIT_SUCCESS;
    }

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
                                                     sizeof(kVertexShader) - 1, "VSMain", "vs_5_0");
    if (!vertex) std::cerr << "vertex shader error: " << device->LastError() << '\n';
    check(vertex.operator bool(), "vertex shader compiles");
    const ShaderHandle pixel = device->CreateShader(ShaderStage::Pixel, kPixelShader,
                                                    sizeof(kPixelShader) - 1, "PSMain", "ps_5_0");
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

    check(device->SupportsBufferUpdates(), "D3D11 advertises dynamic buffer updates");
    const auto report=device->RuntimeCapabilities();
    check(report.devicePresent&&report.Has(RuntimeFeatureV1::BufferUpdates)&&report.Has(RuntimeFeatureV1::InstanceStream)&&
          !report.Has(RuntimeFeatureV1::Compute)&&!report.Has(RuntimeFeatureV1::StorageBuffers)&&
          !report.Has(RuntimeFeatureV1::IndirectDraw)&&!report.Has(RuntimeFeatureV1::CompletionWait),
          "D3D11 actual report distinguishes exposed lanes from theoretical tier");
    check(device->SupportsInstanceStream(), "D3D11 advertises instance-stream support");
    std::uint32_t updateWords[4] = {1, 2, 3, 4};
    BufferDesc updateDesc;
    updateDesc.sizeBytes = sizeof(updateWords);
    updateDesc.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    updateDesc.residency = MemoryResidency::HostVisible;
    updateDesc.persistentMap = true;
    updateDesc.initialData = updateWords;
    const BufferHandle updateBuffer = device->CreateBuffer(updateDesc);
    check(static_cast<bool>(updateBuffer), "D3D11 dynamic update buffer created");
    const std::uint32_t patch = 77;
    check(device->UpdateBuffer(updateBuffer, sizeof(std::uint32_t), &patch, sizeof(patch)),
          "D3D11 partial dynamic update succeeds");
    check(device->UpdateBuffer(updateBuffer, 0, updateWords, sizeof(updateWords)),
          "D3D11 whole-buffer dynamic update succeeds");
    check(!device->UpdateBuffer(updateBuffer, 0, nullptr, sizeof(patch)), "D3D11 null update rejected");
    check(!device->UpdateBuffer(updateBuffer, 0, updateWords, 0), "D3D11 zero-size update rejected");
    check(!device->UpdateBuffer(updateBuffer, sizeof(updateWords), updateWords, sizeof(patch)),
          "D3D11 out-of-range update rejected");
    check(!device->UpdateBuffer(updateBuffer, UINT64_MAX - 3, updateWords, 8),
          "D3D11 overflow-shaped update rejected");
    BufferDesc invalidResidency = updateDesc;
    invalidResidency.residency = MemoryResidency::DeviceLocal;
    check(!device->CreateBuffer(invalidResidency), "D3D11 rejects persistentMap on DeviceLocal");
    device->Destroy(updateBuffer);

    TextureDesc depthDesc;
    depthDesc.width = surfaceW;
    depthDesc.height = surfaceH;
    depthDesc.format = TextureFormat::Depth32_Float;
    depthDesc.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    TextureHandle depth = device->CreateTexture(depthDesc);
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

    const float identity[16] = {
        1.0f, 0, 0, 0,  0, 1.0f, 0, 0,  0, 0, 1.0f, 0,  0, 0, 0, 1.0f};
    int renderedFrames = 0;
    int pixelChecks = 0;
    std::uint64_t expectedViewCreations = 1;
    check(detail::D3D11BackBufferViewCreationCount(*device) == expectedViewCreations,
          "one initial swap-chain view created");
    std::uint32_t frameW = surfaceW, frameH = surfaceH;
    for (int frame = 0; frame < 30; ++frame) {
        if (frame == 1 || frame == 10 || frame == 20) {
            const auto nextW = frame == 10 ? surfaceW : (frame == 1 ? 320u : 400u);
            const auto nextH = frame == 10 ? surfaceH : (frame == 1 ? 240u : 280u);
            if (!device->ResizeSwapChain(nextW, nextH)) {
                check(false, (std::string("ResizeSwapChain after present: ") + device->LastError()).c_str());
                break;
            }
            ++expectedViewCreations;
            device->Destroy(depth);
            depthDesc.width = nextW;
            depthDesc.height = nextH;
            depth = device->CreateTexture(depthDesc);
            if (!depth) { check(false, "resized depth target created"); break; }
            frameW = nextW;
            frameH = nextH;
            check(device->ResizeSwapChain(0, 0), "collapsed extent preserves live swap chain");
            std::cout << "resize: " << frameW << "x" << frameH << "\n";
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
        if (frame == 0) {
            check(!device->ResizeSwapChain(320, 240) &&
                  device->LastError().find("active render pass") != std::string::npos,
                  "resize rejected during active render pass without changing current draw");
        }
        device->SetViewport(commandList, frameW, frameH);
        device->SetPipeline(commandList, pipeline);
        device->SetPushConstants(commandList, identity, 64);
        device->BindVertexBuffer(commandList, vertexBuffer, sizeof(rhi_test::ReferenceTriangle::Vertex));
        device->BindIndexBuffer(commandList, indexBuffer);
        device->DrawIndexed(commandList, 3);
        device->EndRenderPass(commandList);
        device->EndCommandList(commandList);
        const std::uint64_t fence = device->Submit(commandList);
        if (!fence) { check(false, device->LastError().c_str()); break; }
        if (frame == 0 || frame == 1 || frame == 10 || frame == 20 || frame == 29) {
            check(!device->SupportsCompletionWait(), "D3D11 does not advertise a host completion wait");
            check(device->CompletedValue() < fence, "D3D11 does not equate submission with completion");
            check(!device->WaitForValue(fence), "D3D11 refuses to treat Flush as GPU completion");
            std::string report;
            const bool pixels = rhi_test::CheckRenderedPixels(*device, swapChain, frameW, frameH,
                                                              /*flipY=*/true, report);
            std::cout << "pixel verification: " << (pixels ? "PASS" : "FAIL") << " | " << report << "\n";
            check(pixels, "rendered pixels match the reference triangle");
            ++pixelChecks;
        }
        if (!device->Present(swapChain)) { check(false, device->LastError().c_str()); break; }
        check(detail::D3D11BackBufferViewCreationCount(*device) == expectedViewCreations,
              "render and present reuse cached swap-chain view until resize");
        ++renderedFrames;
    }
    check(renderedFrames == 30, "30 frames rendered through the D3D11 backend");
    check(pixelChecks == 5, "five pixel checks cover initial extent, resize and survivor frames");
    check(expectedViewCreations == 4 && detail::D3D11BackBufferViewCreationCount(*device) == 4,
          "30 frames and three resizes require exactly four swap-chain views");
    std::cout << "swap-chain views created: " << detail::D3D11BackBufferViewCreationCount(*device) << '\n';
    std::cout << "frames rendered through D3D11: " << renderedFrames << "\n";

    device->Destroy(vertexBuffer);
    device->Destroy(indexBuffer);
    device->Destroy(depth);
    device->Destroy(pipeline);
    device->Destroy(vertex);
    device->Destroy(pixel);

    device.reset();
    check(DestroyWindow(hwnd) != FALSE, "window destroyed after device");
    check(UnregisterClassW(L"BlackEngineRhiD3D11Test", GetModuleHandleW(nullptr)) != FALSE, "window class unregistered");
    std::cout << (failures ? "D3D11 backend tests FAILED\n" : "D3D11 backend tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
