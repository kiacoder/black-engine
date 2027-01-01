// OpenGL backend tests. Environment-gated: requires a GL driver context
// (hidden window; every Windows machine with a GPU driver has one).
#include "rhi/rhi_device.h"
#include "rhi/rhi_opengl.h"

#include "rhi_test_common.h"

#include <windows.h>
#include <GL/gl.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>

using namespace black::rhi;

namespace {
// MUST stay byte-identical to the "glsl-gl" entries in Renderer::Impl and the
// canonical sources in rhi_opengl.cpp.
constexpr char kVertexShader[] = R"(#version 460 core
layout(std140, binding = 0) uniform Transform { mat4 worldViewProjection; };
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
        ? instanceWvp : worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";
constexpr char kPixelShader[] = R"(#version 460 core
layout(location = 0) in vec3 fragColor;
out vec4 outColor;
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

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"BlackEngineRhiOpenGLTest";
    check(RegisterClassExW(&wc) != 0, "window class registered");
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Black Engine OpenGL Test", WS_OVERLAPPEDWINDOW,
                                0, 0, 640, 480, nullptr, nullptr, wc.hInstance, nullptr);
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
    // v1.4: WGL cannot select an adapter — the backend refuses a gpuHint
    // honestly, so the iGPU variant of this suite is expected to report that
    // limitation (documented, not hidden).
    desc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
    static_assert(!detail::IsUsableWglAddress(0));
    static_assert(!detail::IsUsableWglAddress(1));
    static_assert(!detail::IsUsableWglAddress(2));
    static_assert(!detail::IsUsableWglAddress(3));
    static_assert(!detail::IsUsableWglAddress((std::numeric_limits<std::uintptr_t>::max)()));
    static_assert(detail::IsUsableWglAddress(4096));
    if (!desc.gpuHint || !*desc.gpuHint) {
        auto legacy = detail::CreateOpenGLDeviceForBootstrapTest(desc, error, detail::WglBootstrapProbe::LegacyOnly);
        check(!legacy && error.find("modern core context") != std::string::npos,
              "legacy-only bootstrap refused without publishing device");
        auto missing = detail::CreateOpenGLDeviceForBootstrapTest(desc, error, detail::WglBootstrapProbe::MissingRequiredProc);
        check(!missing && error.find("glBlackEngineMissingBootstrapRegression") != std::string::npos,
              "missing required entry point refused and reported");
    }
    auto device = CreateDevice(Api::OpenGL, desc, error);
    if (!device) {
        std::cout << "note: OpenGL backend unavailable in this environment (" << error
                  << "); backend suite skipped\n";
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return (failures || std::getenv("BLACK_ENGINE_REQUIRE_GPU")) ? EXIT_FAILURE : EXIT_SUCCESS;
    }
    HDC dc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR actual{};
    const int format = dc ? GetPixelFormat(dc) : 0;
    constexpr DWORD required = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    check(format != 0 && DescribePixelFormat(dc, format, sizeof(actual), &actual) &&
          (actual.dwFlags & required) == required && !(actual.dwFlags & PFD_STEREO),
          "actual window pixel format supports mono double-buffer OpenGL");
    if (dc) ReleaseDC(hwnd, dc);
    std::cout << "adapter: " << device->AdapterName() << " (" << device->BackendName() << ")\n";
    check(device->Api() == Api::OpenGL, "device reports its family");
    check(device->SupportsBufferUpdates(), "OpenGL supports buffer subrange updates");
    check(!device->SupportsInstanceStream(), "OpenGL v1 disables runs needing unsupported base-instance offsets");
    check(device->SupportsCompletionWait(), "OpenGL supports explicit bounded fence waits");
    check(device->ShaderLanguage() == "glsl-gl", "OpenGL ingests the glsl-gl dialect");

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
    check(swapChain.operator bool(), "swap chain created");

    const ShaderHandle vertex = device->CreateShader(ShaderStage::Vertex, kVertexShader,
                                                     sizeof(kVertexShader) - 1, "VSMain", "vs_5_0");
    if (!vertex) std::cerr << "vertex shader error: " << device->LastError() << '\n';
    check(vertex.operator bool(), "canonical vertex shader ingested");
    const ShaderHandle pixel = device->CreateShader(ShaderStage::Pixel, kPixelShader,
                                                    sizeof(kPixelShader) - 1, "PSMain", "ps_5_0");
    check(pixel.operator bool(), "canonical pixel shader ingested");
    constexpr char kUnknownShader[] = "#version 460 core\nvoid main() {}\n";
    const ShaderHandle unknown = device->CreateShader(ShaderStage::Vertex, kUnknownShader,
                                                      sizeof(kUnknownShader) - 1, "VSMain", "vs_5_0");
    check(!unknown.operator bool(), "non-canonical shader rejected honestly");

    BufferDesc injectedFailureDesc{};
    injectedFailureDesc.sizeBytes = 16;
    injectedFailureDesc.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    injectedFailureDesc.residency = MemoryResidency::HostVisible;
    SetEnvironmentVariableA("BLACK_ENGINE_TEST_GL_BUFFER_CREATE_FAIL_ONCE", "1");
    const auto injectedFailureBuffer = device->CreateBuffer(injectedFailureDesc);
    SetEnvironmentVariableA("BLACK_ENGINE_TEST_GL_BUFFER_CREATE_FAIL_ONCE", nullptr);
    check(!injectedFailureBuffer, "OpenGL failed buffer creation does not publish a handle");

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

    check(device->SupportsBufferUpdates(), "OpenGL advertises buffer update support");
    const auto report=device->RuntimeCapabilities();
    check(report.devicePresent&&report.Has(RuntimeFeatureV1::BufferUpdates)&&report.Has(RuntimeFeatureV1::CompletionWait)&&
          !report.Has(RuntimeFeatureV1::InstanceStream)&&!report.Has(RuntimeFeatureV1::Compute)&&
          !report.Has(RuntimeFeatureV1::IndirectDraw),"OpenGL actual report excludes unimplemented modern paths");
    check(!device->SupportsInstanceStream(), "OpenGL v1 excludes multi-run base-instance mismatch");
    std::uint32_t updateWords[4] = {1, 2, 3, 4};
    BufferDesc updateDesc;
    updateDesc.sizeBytes = sizeof(updateWords);
    updateDesc.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    updateDesc.residency = MemoryResidency::HostVisible;
    updateDesc.persistentMap = true;
    updateDesc.initialData = updateWords;
    const BufferHandle updateBuffer = device->CreateBuffer(updateDesc);
    check(static_cast<bool>(updateBuffer), "OpenGL dynamic update buffer created");
    const std::uint32_t patch = 41;
    check(device->UpdateBuffer(updateBuffer, sizeof(std::uint32_t), &patch, sizeof(patch)),
          "OpenGL partial buffer update succeeds");
    check(!device->UpdateBuffer(updateBuffer, 0, nullptr, sizeof(patch)), "OpenGL null update rejected");
    check(!device->UpdateBuffer(updateBuffer, 0, updateWords, 0), "OpenGL zero-size update rejected");
    check(!device->UpdateBuffer(updateBuffer, sizeof(updateWords), updateWords, sizeof(patch)),
          "OpenGL out-of-range update rejected");
    check(!device->UpdateBuffer(updateBuffer, UINT64_MAX - 3, updateWords, 8),
          "OpenGL overflow-shaped update rejected");
    BufferDesc notUpdateable = updateDesc;
    notUpdateable.persistentMap = false;
    const BufferHandle staticBuffer = device->CreateBuffer(notUpdateable);
    check(static_cast<bool>(staticBuffer), "static OpenGL buffer created");
    check(!device->UpdateBuffer(staticBuffer, 0, updateWords, sizeof(patch)),
          "static OpenGL buffer rejects updates");
    device->Destroy(staticBuffer);
    BufferDesc invalidResidency = updateDesc;
    invalidResidency.residency = MemoryResidency::DeviceLocal;
    check(!device->CreateBuffer(invalidResidency), "OpenGL rejects persistentMap on DeviceLocal");
    device->Destroy(updateBuffer);

    TextureDesc depthDesc;
    depthDesc.width = surfaceW;
    depthDesc.height = surfaceH;
    depthDesc.format = TextureFormat::Depth32_Float;
    depthDesc.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const TextureHandle depth = device->CreateTexture(depthDesc);
    check(depth.operator bool(), "depth renderbuffer created");

    PipelineDesc pipelineDesc;
    pipelineDesc.vertexShader = vertex;
    pipelineDesc.pixelShader = pixel;
    pipelineDesc.renderTargetCount = 1;
    pipelineDesc.renderTargetFormats[0] = TextureFormat::RGBA8_Unorm;
    pipelineDesc.depthFormat = TextureFormat::Depth32_Float;
    const PipelineHandle pipeline = device->CreatePipeline(pipelineDesc);
    if (!pipeline) std::cerr << "pipeline error: " << device->LastError() << '\n';
    check(pipeline.operator bool(), "pipeline created");

    // Correct float identity (the earlier uint64-hex array produced a
    // half-zero matrix — w column zero — which clipped the triangle away;
    // found by the pixel-readback verification, v1.4).
    const float identity[16] = {
        1.0f, 0, 0, 0,  0, 1.0f, 0, 0,  0, 0, 1.0f, 0,  0, 0, 0, 1.0f};
    using GetIntegerIndexed = void (APIENTRY*)(GLenum, GLuint, GLint*);
    const auto indexedAddress = wglGetProcAddress("glGetIntegeri_v");
    const auto getIntegerIndexed = detail::IsUsableWglAddress(
        reinterpret_cast<std::uintptr_t>(indexedAddress))
        ? reinterpret_cast<GetIntegerIndexed>(indexedAddress) : nullptr;
    check(getIntegerIndexed != nullptr, "indexed GL binding query available");
    constexpr GLenum uniformBufferBinding = 0x8A28;
    GLint sharedUniformBuffer = 0;
    PipelineHandle alternate{};
    int renderedFrames = 0;
    std::uint64_t lastSubmittedFence = 0;
    for (int frame = 0; frame < 30; ++frame) {
        if (frame == 1 || frame == 10) {
            alternate = device->CreatePipeline(pipelineDesc);
            check(static_cast<bool>(alternate), "additional pipeline created");
        }
        if (frame == 9 || frame == 20) {
            device->Destroy(alternate);
            alternate = {};
        }
        const CommandListHandle commandList = device->BeginCommandList();
        if (!commandList) { check(false, "BeginCommandList"); break; }
        const float clearColor[4] = {0.02f, 0.03f, 0.05f, 1.0f};
        if (!device->BeginRenderPass(commandList, swapChain, depth, clearColor)) {
            check(false, device->LastError().c_str());
            break;
        }
        device->SetViewport(commandList, surfaceW, surfaceH);
        device->SetPipeline(commandList, alternate && frame % 2 ? alternate : pipeline);
        device->SetPushConstants(commandList, identity, 64);
        if (getIntegerIndexed) {
            GLint binding = 0;
            getIntegerIndexed(uniformBufferBinding, 0, &binding);
            if (frame == 0) sharedUniformBuffer = binding;
            check(binding != 0 && binding == sharedUniformBuffer,
                  "all pipelines use the same live context uniform buffer");
        }
        device->BindVertexBuffer(commandList, vertexBuffer, sizeof(Vertex));
        device->BindIndexBuffer(commandList, indexBuffer);
        device->DrawIndexed(commandList, 3);
        device->EndRenderPass(commandList);
        device->EndCommandList(commandList);
        const std::uint64_t fence = device->Submit(commandList);
        if (!fence) { check(false, device->LastError().c_str()); break; }
        lastSubmittedFence = fence;
        if (frame == 0 || frame == 15 || frame == 21) {
            // Pixel truth (v1.4): the back buffer is valid between Submit and
            // Present (double-buffer swap invalidates it afterwards).
            std::string report;
            const bool pixels = rhi_test::CheckRenderedPixels(*device, swapChain, surfaceW, surfaceH, /*flipY=*/true, report);
            std::cout << "pixel verification: " << (pixels ? "PASS" : "FAIL") << " | " << report << "\n";
            check(pixels, "rendered pixels match the reference triangle");
        }
        if (!device->Present(swapChain)) { check(false, device->LastError().c_str()); break; }
        ++renderedFrames;
    }
    check(renderedFrames == 30, "30 frames rendered through the OpenGL backend");
    check(lastSubmittedFence != 0 && device->CompletedValue() <= lastSubmittedFence,
          "OpenGL polling never reports an unsubmitted fence");
    check(device->WaitForValue(lastSubmittedFence), "OpenGL wait accepts a submitted fence");
    check(device->CompletedValue() == lastSubmittedFence,
          "OpenGL completion remains proven after explicit wait");
    check(!device->WaitForValue(lastSubmittedFence + 1),
          "OpenGL wait rejects a fence value that was never submitted");
    std::cout << "frames rendered through OpenGL: " << renderedFrames << "\n";

    device->Destroy(vertexBuffer);
    device->Destroy(indexBuffer);
    device->Destroy(depth);
    device->Destroy(vertex);
    device->Destroy(pixel);
    if (alternate) device->Destroy(alternate);
    device->Destroy(pipeline);

    device.reset();
    check(DestroyWindow(hwnd) != FALSE, "window destroyed after device");
    check(UnregisterClassW(wc.lpszClassName, wc.hInstance) != FALSE, "class unregistered");
    std::cout << (failures ? "OpenGL backend tests FAILED\n" : "OpenGL backend tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
