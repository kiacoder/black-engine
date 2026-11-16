// Vulkan backend tests. Environment-gated: requires the Vulkan loader and a
// capable device (headless rendering through a hidden window). Where Vulkan
// is unavailable, the suite reports the environment limitation instead of
// claiming success over untested code paths.
#include "rhi/rhi_device.h"

#include "rhi_test_common.h"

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
    depthDesc.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil);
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
