// Vulkan backend tests. Environment-gated: requires the Vulkan loader and a
// capable device (headless rendering through a hidden window). Where Vulkan
// is unavailable, the suite reports the environment limitation instead of
// claiming success over untested code paths.
#include "rhi/rhi_device.h"

#include "rhi_test_common.h"
#include "black_horizon_rhi_test.h"
#include "../engine/shaders/black_horizon_lit_sources.h"
#include "../engine/shaders/black_horizon_matrix_sources.h"
#include "../engine/shaders/black_horizon_material_sources.h"
#include "black_horizon_material_rhi_test.h"
#include "../engine/shaders/black_horizon_sampled_sources.h"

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

int main() {
    std::cout << std::unitbuf; // unbuffered: survive crashes with full context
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
        return EXIT_SUCCESS;
    }
    std::cout << "adapter: " << device->AdapterName() << "\n" << std::flush;
    check(device->Api() == Api::Vulkan, "device reports its family");
    check(device->SupportsBufferUpdates(), "Vulkan supports mapped HostVisible updates");
    check(device->SupportsInstanceStream(), "Vulkan consumes instance streams");
    check(device->SupportsCompletionWait(), "Vulkan exposes fence-backed completion waits");
    check(device->CapabilityTier() == Tier::Crown, "Vulkan 1.3 backend delivers Crown tier");
    check(device->ShaderLanguage() == "glsl", "Vulkan ingests GLSL");

    const SwapChainHandle swapChain = device->CreateSwapChain(desc);
    check(swapChain.operator bool(), "swap chain created");
    std::cout << "stage: swap chain\n" << std::flush;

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
        for (int frame = 0; frame < 30; ++frame) {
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
            if (frame == 15) {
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
        check(renderedFrames == 30, label);
        renderedFrames = 0;
    };

    runTrianglePass(vertexBuffer, indexBuffer, "host-visible render");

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
                    invalidDesc=layoutDesc;
                    invalidDesc.graphicsResourceLayoutV1=&futureLayout;
                    check(!device->CreatePipeline(invalidDesc),
                          "H0.1C.2 unimplemented uniform buffer fails closed");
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

    BufferDesc vertexDescDL;
    vertexDescDL.sizeBytes = sizeof(vertices);
    vertexDescDL.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
    vertexDescDL.residency = MemoryResidency::DeviceLocal;
    vertexDescDL.initialData = vertices;
    const BufferHandle vertexBufferDL = device->CreateBuffer(vertexDescDL);
    check(vertexBufferDL.operator bool(), "vertex buffer DL created");
    BufferDesc indexDescDL;
    indexDescDL.sizeBytes = sizeof(indices);
    indexDescDL.usage = static_cast<std::uint16_t>(BufferUsage::Index);
    indexDescDL.residency = MemoryResidency::DeviceLocal;
    indexDescDL.initialData = indices;
    const BufferHandle indexBufferDL = device->CreateBuffer(indexDescDL);
    check(indexBufferDL.operator bool(), "index buffer DL created");

    runTrianglePass(vertexBufferDL, indexBufferDL, "device-local render");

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

    std::string timestampReport;
    const bool timestampOk = rhi_test::CheckGpuTimestamps(*device, timestampReport);
    std::cout << "Vulkan native GPU timestamp verification: "
              << (timestampOk ? "PASS" : "FAIL") << " | " << timestampReport << std::endl;
    check(timestampOk, "Vulkan native GPU timestamps produce completed nonzero measurements");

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
    // writes {indexCount=3, instanceCount=1, firstIndex=7} into the first 12
    // bytes of a DrawIndexedIndirectArgs record. Those GPU-written words are
    // then consumed as DispatchIndirectArgs {groupCountX=3, groupCountY=1,
    // groupCountZ=7} by a second dispatch through the same canonical pipeline.
    check(device->SupportsIndirectDispatch(), "Vulkan reports native indirect dispatch support");
    check(device->SupportsIndirectDrawCount(), "Vulkan reports native GPU count-buffer indirect draws");
    BufferDesc indirectDispatchArgsDesc;
    indirectDispatchArgsDesc.sizeBytes = sizeof(DrawIndexedIndirectArgs);
    indirectDispatchArgsDesc.usage = static_cast<std::uint16_t>(BufferUsage::Storage) |
                                     static_cast<std::uint16_t>(BufferUsage::IndirectArgs);
    indirectDispatchArgsDesc.residency = MemoryResidency::DeviceLocal;
    const BufferHandle indirectDispatchArgsBuffer = device->CreateBuffer(indirectDispatchArgsDesc);
    BufferDesc indirectDispatchOutputDesc;
    indirectDispatchOutputDesc.sizeBytes = sizeof(DrawIndexedIndirectArgs);
    indirectDispatchOutputDesc.usage = static_cast<std::uint16_t>(BufferUsage::Storage) |
                                        static_cast<std::uint16_t>(BufferUsage::CopySource);
    indirectDispatchOutputDesc.residency = MemoryResidency::DeviceLocal;
    const BufferHandle indirectDispatchOutput = device->CreateBuffer(indirectDispatchOutputDesc);
    BufferDesc indirectDispatchReadbackDesc;
    indirectDispatchReadbackDesc.sizeBytes = sizeof(DrawIndexedIndirectArgs);
    indirectDispatchReadbackDesc.usage = static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    indirectDispatchReadbackDesc.residency = MemoryResidency::Readback;
    const BufferHandle indirectDispatchReadback = device->CreateBuffer(indirectDispatchReadbackDesc);
    bool indirectDispatchOk = testComputePipeline && indirectDispatchArgsBuffer &&
        indirectDispatchOutput && indirectDispatchReadback;
    const CommandListHandle indirectDispatchCommands = device->BeginCommandList();
    indirectDispatchOk = indirectDispatchOk && static_cast<bool>(indirectDispatchCommands);
    if (indirectDispatchCommands) {
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchArgsBuffer,
                                                        BufferState::StorageWrite);
        indirectDispatchOk &= device->TransitionBuffer(indirectDispatchCommands, indirectDispatchOutput,
                                                        BufferState::StorageWrite);

        // Pass 1: GPU writes the dispatch dimensions into the argument buffer.
        indirectDispatchOk &= device->BindComputePipeline(indirectDispatchCommands, testComputePipeline);
        indirectDispatchOk &= device->BindStorageBuffer(indirectDispatchCommands, 0, testClusters, 0,
                                                         sizeof(testCluster));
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

        // Pass 2: the GPU-written {3, 1, 7} dimensions launch the same shader.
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
    }
    DrawIndexedIndirectArgs indirectDispatchResult{};
    const bool indirectDispatchRead = indirectDispatchOk &&
        device->ReadBuffer(indirectDispatchReadback, 0, &indirectDispatchResult, sizeof(indirectDispatchResult));
    check(indirectDispatchOk, indirectDispatchOk ? "Vulkan GPU-generated indirect dispatch submitted and completed"
                                                 : device->LastError().c_str());
    check(indirectDispatchRead && indirectDispatchResult.indexCountPerInstance == 3 &&
              indirectDispatchResult.instanceCount == 1 && indirectDispatchResult.firstIndex == 7 &&
              indirectDispatchResult.vertexOffset == 5 && indirectDispatchResult.firstInstance == 0,
          "Vulkan GPU-generated {3,1,7} dispatch dimensions execute the canonical Black-Mesh shader");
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

    device->Destroy(vertexBuffer);
    device->Destroy(indexBuffer);
    device->Destroy(vertexBufferDL);
    device->Destroy(indexBufferDL);
    device->Destroy(depth);
    device->Destroy(vertex);
    device->Destroy(pixel);
    device->Destroy(pipeline);

    std::cout << (failures ? "Vulkan backend tests FAILED\n" : "Vulkan backend tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
