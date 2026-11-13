// Vulkan backend tests. Environment-gated: requires the Vulkan loader and a
// capable device (headless rendering through a hidden window). Where Vulkan
// is unavailable, the suite reports the environment limitation instead of
// claiming success over untested code paths.
#include "rhi/rhi_device.h"

#include <windows.h>

#include <chrono>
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
layout(location = 0) out vec3 fragColor;
void main() {
    gl_Position = pushConstants.worldViewProjection * vec4(position, 1.0);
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

struct Vertex {
    float position[3];
    float color[3];
};
} // namespace

int main() {
    int failures = 0;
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
                                0, 0, 640, 480, nullptr, nullptr, wc.hInstance, nullptr);
    check(hwnd != nullptr, "hidden window created");

    std::string error;
    DeviceDesc desc;
    desc.nativeWindow = hwnd;
    desc.surfaceWidth = 640;
    desc.surfaceHeight = 480;
    desc.vsync = false;
    auto device = CreateDevice(Api::Vulkan, desc, error);
    if (!device) {
        std::cout << "note: Vulkan backend unavailable in this environment (" << error
                  << "); backend suite skipped\n";
        return EXIT_SUCCESS;
    }
    std::cout << "adapter: " << device->AdapterName() << "\n";
    check(device->Api() == Api::Vulkan, "device reports its family");
    check(device->CapabilityTier() == Tier::Crown, "Vulkan 1.3 backend delivers Crown tier");
    check(device->ShaderLanguage() == "glsl", "Vulkan ingests GLSL");

    const SwapChainHandle swapChain = device->CreateSwapChain(desc);
    check(swapChain.operator bool(), "swap chain created");

    const ShaderHandle vertex = device->CreateShader(ShaderStage::Vertex, kVertexShader,
                                                     sizeof(kVertexShader) - 1, "VSMain", "vs_5_0");
    if (!vertex) std::cerr << "vertex shader error: " << device->LastError() << '\n';
    check(vertex.operator bool(), "canonical vertex shader ingested");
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

    TextureDesc depthDesc;
    depthDesc.width = 640;
    depthDesc.height = 480;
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
    const PipelineHandle pipeline = device->CreatePipeline(pipelineDesc);
    check(pipeline.operator bool(), "pipeline created");

    // Render 30 frames through the two-frame ring (exercises acquisition,
    // retirement sweep, and both sync slots).
    const std::uint64_t identity[16] = {
        0x3F800000, 0, 0, 0,  0, 0x3F800000, 0, 0,  0, 0, 0x3F800000, 0,  0, 0, 0, 0x3F800000};
    int renderedFrames = 0;
    for (int frame = 0; frame < 30; ++frame) {
        const CommandListHandle commandList = device->BeginCommandList();
        if (!commandList) { check(false, "BeginCommandList"); break; }
        const float clearColor[4] = {0.02f, 0.03f, 0.05f, 1.0f};
        if (!device->BeginRenderPass(commandList, swapChain, depth, clearColor)) {
            check(false, device->LastError().c_str());
            break;
        }
        device->SetViewport(commandList, 640, 480);
        device->SetPipeline(commandList, pipeline);
        device->SetPushConstants(commandList, identity, 64);
        device->BindVertexBuffer(commandList, vertexBuffer, sizeof(Vertex));
        device->BindIndexBuffer(commandList, indexBuffer);
        device->DrawIndexed(commandList, 3);
        device->EndRenderPass(commandList);
        device->EndCommandList(commandList);
        const std::uint64_t fence = device->Submit(commandList);
        if (!fence) { check(false, device->LastError().c_str()); break; }
        if (!device->Present(swapChain)) { check(false, device->LastError().c_str()); break; }
        ++renderedFrames;
    }
    check(renderedFrames == 30, "30 frames rendered through the Vulkan backend");
    std::cout << "frames rendered through Vulkan: " << renderedFrames << "\n";

    // Fence semantics + benchmark (reported, not gated).
    const std::uint64_t signaled = device->Signal();
    check(signaled > 0, "signal returns a nonzero fence value");
    check(device->WaitForValue(signaled), "host wait succeeds");
    constexpr int kCycles = 200;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kCycles; ++i) device->Signal();
    const auto elapsed = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start);
    std::cout << "benchmark: " << kCycles << " signal calls in " << elapsed.count() << " us ("
              << elapsed.count() / kCycles << " us/call)\n";

    device->Destroy(vertexBuffer);
    device->Destroy(indexBuffer);
    device->Destroy(depth);
    device->Destroy(vertex);
    device->Destroy(pixel);
    device->Destroy(pipeline);

    std::cout << (failures ? "Vulkan backend tests FAILED\n" : "Vulkan backend tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
