// Direct3D 12 backend tests. Environment-gated: requires a D3D12 adapter.
// Since verification hardening (contract v1.4) the suite also renders 30
// frames through a hidden-window swap chain and asserts rendered pixels via
// ReadSwapChainPixels — execution + sync alone was never pixel truth.
#include "rhi/rhi_device.h"
#include "crash_diagnostics.h"
#include "../engine/shaders/black_mesh_topdown_sources.h"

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

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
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

static int RunLongPipelineCachePathTest() {
    wchar_t tempPath[MAX_PATH]{};
    const DWORD tempLength = GetTempPathW(MAX_PATH, tempPath);
    if (!tempLength || tempLength >= MAX_PATH) return EXIT_FAILURE;
    std::wstring tempRoot = L"\\\\?\\" + std::wstring(tempPath);
    if (!tempRoot.empty() && tempRoot.back() != L'\\') tempRoot.push_back(L'\\');
    tempRoot += L"BlackEnginePsoPath-" + std::to_wstring(GetCurrentProcessId());
    if (!CreateDirectoryW(tempRoot.c_str(), nullptr)) return EXIT_FAILURE;
    std::wstring longLocalAppData = tempRoot + L"\\" + std::wstring(210, L'x');
    if (!CreateDirectoryW(longLocalAppData.c_str(), nullptr)) {
        std::wcerr << L"long cache directory creation failed: " << GetLastError() << L'\n';
        return EXIT_FAILURE;
    }

    const DWORD oldLength = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    std::wstring oldLocalAppData;
    if (oldLength) {
        oldLocalAppData.resize(oldLength);
        const DWORD copied = GetEnvironmentVariableW(L"LOCALAPPDATA", oldLocalAppData.data(), oldLength);
        if (!copied || copied >= oldLength) return EXIT_FAILURE;
        oldLocalAppData.resize(copied);
    }
    if (!SetEnvironmentVariableW(L"LOCALAPPDATA", longLocalAppData.c_str())) return EXIT_FAILURE;

    const auto createPipeline = [](std::unique_ptr<IDevice>& device, std::string& error) {
        DeviceDesc desc{};
        desc.gpuHint = "nvidia";
        device = CreateDevice(Api::Direct3D, desc, error);
        if (!device) return false;
        const auto vertex = device->CreateShader(
            ShaderStage::Vertex, kVertexShader, sizeof(kVertexShader) - 1, "VSMain", "vs_5_0");
        const auto pixel = device->CreateShader(
            ShaderStage::Pixel, kPixelShader, sizeof(kPixelShader) - 1, "PSMain", "ps_5_0");
        PipelineDesc pipelineDesc{};
        pipelineDesc.vertexShader = vertex;
        pipelineDesc.pixelShader = pixel;
        pipelineDesc.renderTargetCount = 1;
        pipelineDesc.renderTargetFormats[0] = TextureFormat::RGBA8_Unorm;
        pipelineDesc.depthFormat = TextureFormat::Depth32_Float;
        const auto pipeline = device->CreatePipeline(pipelineDesc);
        const bool ok = vertex && pixel && pipeline;
        if (pipeline) device->Destroy(pipeline);
        if (vertex) device->Destroy(vertex);
        if (pixel) device->Destroy(pixel);
        return ok;
    };

    std::string error;
    std::unique_ptr<IDevice> first;
    const bool firstCreated = createPipeline(first, error);
    first.reset();
    const std::wstring cacheDirectory = longLocalAppData + L"\\BlackEngine\\pso_cache";
    WIN32_FIND_DATAW findData{};
    HANDLE cacheFiles = FindFirstFileW((cacheDirectory + L"\\*.bin").c_str(), &findData);
    const bool cacheSaved = cacheFiles != INVALID_HANDLE_VALUE;
    if (cacheSaved) FindClose(cacheFiles);

    std::unique_ptr<IDevice> second;
    const bool secondCreated = createPipeline(second, error);
    const bool cacheLoaded = second && second->ShaderStartupStats().graphicsLibraryHits != 0;
    second.reset();
    SetEnvironmentVariableW(L"LOCALAPPDATA", oldLength ? oldLocalAppData.c_str() : nullptr);
    const auto deleteCacheFiles = [](const std::wstring& directory) {
        WIN32_FIND_DATAW entry{};
        HANDLE files = FindFirstFileW((directory + L"\\*.bin").c_str(), &entry);
        if (files == INVALID_HANDLE_VALUE) return;
        do { DeleteFileW((directory + L"\\" + entry.cFileName).c_str()); }
        while (FindNextFileW(files, &entry));
        FindClose(files);
    };
    if (cacheSaved) DeleteFileW((cacheDirectory + L"\\" + findData.cFileName).c_str());
    RemoveDirectoryW(cacheDirectory.c_str());
    RemoveDirectoryW((longLocalAppData + L"\\BlackEngine").c_str());
    const std::wstring legacyTruncatedPath = longLocalAppData.substr(0, MAX_PATH - 1);
    const std::wstring legacyCacheDirectory = legacyTruncatedPath + L"\\BlackEngine\\pso_cache";
    deleteCacheFiles(legacyCacheDirectory);
    RemoveDirectoryW(legacyCacheDirectory.c_str());
    RemoveDirectoryW((legacyTruncatedPath + L"\\BlackEngine").c_str());
    RemoveDirectoryW(legacyTruncatedPath.c_str());
    RemoveDirectoryW(longLocalAppData.c_str());
    RemoveDirectoryW(tempRoot.c_str());

    const bool ok = firstCreated && cacheSaved && secondCreated && cacheLoaded;
    std::cout << "long LOCALAPPDATA PSO cache: " << (ok ? "PASS" : "FAIL")
              << " | saved=" << cacheSaved << " loaded=" << cacheLoaded << '\n';
    if (!ok && !error.empty()) std::cerr << error << '\n';
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

static int RunD3D12Tests(HWND& hiddenWindow, std::string_view shard) {
    // Emit each checkpoint immediately so a late crash cannot hide the actual last phase.
    std::cout << std::unitbuf;
    int failures = 0;
    const auto selected = [shard](std::string_view phase) { return shard == "all" || shard == phase; };
    std::cout << "[rhi-shard] " << shard << std::endl;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    struct TeardownTrace { const char* message; ~TeardownTrace() { std::cout << message << std::endl; } };
    TeardownTrace afterDevice{"D3D12 device teardown complete"};
    std::string error;
    DeviceDesc desc;
    // v1.4 potato-tier support: BLACK_ENGINE_GPU=igpu runs the integrated GPU
    // on purpose (CMake registers an iGPU variant of this suite).
    desc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
    const bool requireWarp = desc.gpuHint && std::strcmp(desc.gpuHint, "warp") == 0;
    auto device = CreateDevice(Api::Direct3D, desc, error);
    TeardownTrace beforeDevice{"D3D12 device teardown begin"};
    if (!device) {
        if (requireWarp) {
            std::cerr << "FAIL: explicitly requested software WARP unavailable: " << error << "\n";
            return EXIT_FAILURE;
        }
        std::cout << "note: D3D12 backend unavailable in this environment (" << error
                  << "); backend suite skipped\n";
        return EXIT_SUCCESS;
    }
    if (requireWarp) {
        if (!device->IsVerifiedSoftwareAdapterV1()) {
            std::cerr << "FAIL: WARP RHI suite did not select a verified software adapter\n";
            return EXIT_FAILURE;
        }
        std::cout << "D3D12 RHI suite verified software WARP adapter\n";
    }

    for (const char* invalidHint : {"index:", "index:0tail", "index:-1",
                                    "index:4294967296", "index:999999"}) {
        DeviceDesc invalidIndexDesc = desc;
        invalidIndexDesc.gpuHint = invalidHint;
        std::string invalidIndexError;
        auto invalidIndexDevice = CreateDevice(Api::Direct3D, invalidIndexDesc, invalidIndexError);
        check(!invalidIndexDevice &&
              invalidIndexError.find("No D3D12 adapter matches gpuHint") != std::string::npos,
              "invalid D3D12 adapter index hint rejected");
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
    PipelineDesc lightingDesc = pipelineDesc;
    lightingDesc.directionalLightingV1 = true;
    const PipelineHandle lightingPipeline = device->CreatePipeline(lightingDesc);
    check(static_cast<bool>(lightingPipeline), "BH-001B opt-in graphics root signature is valid");
    if (lightingPipeline) device->Destroy(lightingPipeline);
    check(pipeline.operator bool(), "pipeline created");

    // --- hidden-window swap chain + 30-frame render loop (v1.4) ---------------
    hiddenWindow = rhi_test::CreateHiddenWindow(L"BlackEngineRhiD3D12Test");
    const HWND hwnd = hiddenWindow;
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
    depthDesc.usage = static_cast<std::uint16_t>(TextureUsage::DepthStencil) |
                      static_cast<std::uint16_t>(TextureUsage::CopySource);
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

    if (selected("surface")) {
        const rhi_test::PhaseTimer phaseTimer("surface-reference", failures);
    runTrianglePass(vertexBuffer, indexBuffer, 30, 15, "host-visible render");
    }

    if (selected("surface")) {
    const rhi_test::PhaseTimer phaseTimer("surface-lighting", failures);
    // BH-001C: actual shader consumption + GPU pixel response, not just layout creation.
    const ShaderHandle bhPixel = device->CreateShader(
        ShaderStage::Pixel, black::horizon::shaders::kLitPixelHlsl,
        sizeof(black::horizon::shaders::kLitPixelHlsl) - 1,
        "PSMain", "ps_5_0");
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
                surfaceW, surfaceH, true, bhError);
            check(bhPixels, (std::string("BH-001C lit pixel readback: ") + bhError).c_str());
            device->Destroy(bhPipeline);
        }
        device->Destroy(bhPixel);
    }

    // BH-001C.3: change actual normal *buffer* with a fixed light.
    const auto normalVs = device->CreateShader(
        ShaderStage::Vertex, black::horizon::shaders::kNormalVertexHlsl,
        sizeof(black::horizon::shaders::kNormalVertexHlsl) - 1,
        "VSMain", "vs_5_0");
    const auto normalPs = device->CreateShader(
        ShaderStage::Pixel, black::horizon::shaders::kNormalPixelHlsl,
        sizeof(black::horizon::shaders::kNormalPixelHlsl) - 1,
        "PSMain", "ps_5_0");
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
                surfaceW, surfaceH, true, normalError);
            check(normalPixels,(std::string("BH-001C.3 actual mesh normal pixels: ")+normalError).c_str());
            device->Destroy(normalPipeline);
        }
    }
    // BH-001C.4: fixed vertex normals transformed by GPU vertex normal matrix.
    const auto matrixVs = device->CreateShader(
        ShaderStage::Vertex, black::horizon::shaders::kMatrixVertexHlsl,
        sizeof(black::horizon::shaders::kMatrixVertexHlsl) - 1,
        "VSMain", "vs_5_0");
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
                surfaceW,surfaceH,true,matrixError);
            check(matrixPixels,(std::string("BH-001C.4 actual normal matrix GPU pixels: ")+matrixError).c_str());
            device->Destroy(matrixPipeline);
        }
    }
    // BH-001C.5: GGX GPU pixel oracle across five material variants.
    const auto materialPs = device->CreateShader(
        ShaderStage::Pixel, black::horizon::shaders::kMaterialPixelHlsl,
        sizeof(black::horizon::shaders::kMaterialPixelHlsl)-1,
        "PSMain", "ps_5_0");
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
                surfaceW,surfaceH,true,materialError);
            check(ggxPixels,(std::string("BH-001C.5 GPU GGX CPU parity: ")+materialError).c_str());
            device->Destroy(materialPipeline);
        }
    }
    if(materialPs)device->Destroy(materialPs);
    if(matrixVs) device->Destroy(matrixVs);
    if (normalVs) device->Destroy(normalVs);
    if (normalPs) device->Destroy(normalPs);



    // DeviceLocal indirect buffers are suballocated from the shared D3D12
    // arena. The command argument offset passed to ExecuteIndirect must include
    // that suballocation base. Put a zero-draw command immediately before the
    // real command so an arena-offset regression produces a clean pixel miss.
    DrawIndexedIndirectArgs zeroIndirect{};
    DrawIndexedIndirectArgs validIndirect{};
    validIndirect.indexCountPerInstance = 3u;
    validIndirect.instanceCount = 1u;
    validIndirect.firstIndex = 0u;
    validIndirect.vertexOffset = 0;
    validIndirect.firstInstance = 0u;
    auto makeIndirect = [&](const DrawIndexedIndirectArgs& initialArgs) {
        BufferDesc d;
        d.sizeBytes = sizeof(DrawIndexedIndirectArgs);
        d.usage = static_cast<std::uint16_t>(BufferUsage::IndirectArgs);
        d.residency = MemoryResidency::DeviceLocal;
        d.initialData = &initialArgs;
        return device->CreateBuffer(d);
    };
    const BufferHandle zeroIndirectBuffer = makeIndirect(zeroIndirect);
    const BufferHandle validIndirectBuffer = makeIndirect(validIndirect);
    check(zeroIndirectBuffer && validIndirectBuffer,
          "D3D12 DeviceLocal indirect arena buffers created");
    if (zeroIndirectBuffer && validIndirectBuffer) {
        const CommandListHandle indirectCommands = device->BeginCommandList();
        bool indirectOk = static_cast<bool>(indirectCommands);
        if (indirectOk) {
            indirectOk &= device->BeginRenderPass(
                indirectCommands, swapChain, depth,
                rhi_test::ReferenceTriangle::clearColor);
            device->SetViewport(indirectCommands, surfaceW, surfaceH);
            device->SetPipeline(indirectCommands, pipeline);
            device->SetPushConstants(indirectCommands, identity, 64);
            device->BindVertexBuffer(
                indirectCommands, vertexBuffer,
                sizeof(rhi_test::ReferenceTriangle::Vertex));
            device->BindIndexBuffer(indirectCommands, indexBuffer);
            indirectOk &= device->TransitionBuffer(
                indirectCommands, validIndirectBuffer,
                BufferState::IndirectArgument);
            indirectOk &= device->DrawIndexedIndirect(
                indirectCommands, validIndirectBuffer, 0u, 1u,
                sizeof(DrawIndexedIndirectArgs));
            device->EndRenderPass(indirectCommands);
        }
        if (indirectCommands) device->EndCommandList(indirectCommands);
        const std::uint64_t indirectFence =
            indirectOk ? device->Submit(indirectCommands) : 0u;
        indirectOk &= indirectFence != 0u &&
                      device->WaitForValue(indirectFence);
        std::string indirectReport;
        if (indirectOk) {
            indirectOk = rhi_test::CheckRenderedPixels(
                *device, swapChain, surfaceW, surfaceH,
                /*flipY=*/true, indirectReport);
        }
        std::cout << "D3D12 DeviceLocal indirect arena pixel verification: "
                  << (indirectOk ? "PASS" : "FAIL")
                  << " | " << indirectReport << "\n";
        check(indirectOk,
              "D3D12 non-counted indirect draw honors DeviceLocal arena offset");
        check(device->Present(swapChain),
              "D3D12 indirect arena verification presents");
    }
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
            std::string report;
            const bool pixels = rhi_test::CheckRenderedPixels(*device, swapChain, surfaceW, surfaceH,
                                                               /*flipY=*/true, report);
            std::cout << "offscreen composite pixel verification: "
                      << (pixels ? "PASS" : "FAIL") << " | " << report << "\n";
            check(pixels, "offscreen image survives native copy into the swap chain");
        }
        check(device->Present(swapChain), "present offscreen composite");
    }

    }

    if (selected("sampling")) {
    const rhi_test::PhaseTimer phaseTimer("sampling", failures);
    // Horizon One H0.1A: render-to-texture -> shader-read -> sample to swap.
    // Red and green clears must produce distinct actual GPU pixel readbacks.
    // The shader does not use vertex colors, so a passing comparison proves
    // a real SRV and sampler path, not the legacy vertex-color pipeline.
    const auto sampledPs = device->CreateShader(
        ShaderStage::Pixel, black::horizon::shaders::kSampledPixelHlsl,
        sizeof(black::horizon::shaders::kSampledPixelHlsl)-1, "PSMain", "ps_5_0");
    check(static_cast<bool>(sampledPs), "H0.1A sampled HLSL shader compiled");
    if (sampledPs) {
        PipelineDesc sampledDesc=pipelineDesc;
        sampledDesc.pixelShader=sampledPs;
        sampledDesc.sampledColorTextureV1=true;
        const auto sampledPipeline=device->CreatePipeline(sampledDesc);
        check(static_cast<bool>(sampledPipeline), "H0.1A descriptor-table pipeline created");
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
                    vertexBuffer,indexBuffer,surfaceW,surfaceH,true,depthSampleReport);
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
                    true,
                    black::horizon::shaders::kWeatherDualHdrDepthPixelHlsl,weatherReport);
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
                    vertexBuffer,indexBuffer,surfaceW,surfaceH,true,
                    black::horizon::shaders::kWeatherPerPixelHlsl,pixelReport);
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
            check(static_cast<bool>(sampledTexture), "H0.1A RGBA8 sampled render target created");
            if(sampledTexture){
                for(int colorCase=0;colorCase<2;++colorCase) {
                    const float clearColor[4]={
                        colorCase==0?0.85f:0.08f,
                        colorCase==0?0.08f:0.85f,
                        0.13f,1.0f
                    };
                    const auto command=device->BeginCommandList();
                    check(static_cast<bool>(command), "H0.1A frame began");
                    if(!command)break;
                    check(device->TransitionTexture(command,sampledTexture,TextureState::ColorAttachment),
                          "H0.1A sampled texture as render target");
                    check(device->TransitionTexture(command,depth,TextureState::DepthAttachment),
                          "H0.1A shared depth ready");
                    check(device->BeginTextureRenderPass(command,sampledTexture,depth,clearColor),
                          "H0.1A source color pass");
                    device->EndRenderPass(command);
                    check(device->TransitionTexture(command,sampledTexture,TextureState::ShaderRead),
                          "H0.1A source transitions to shader-read");
                    const float swapClear[4]={0.0f,0.0f,0.0f,1.0f};
                    check(device->BeginRenderPass(command,swapChain,depth,swapClear),
                          "H0.1A destination graphics pass");
                    device->SetViewport(command,surfaceW,surfaceH);
                    device->SetPipeline(command,sampledPipeline);
                    device->SetPushConstants(command,identity,64);
                    // Existing non-sampled offscreen texture must be refused.
                    check(!device->BindSampledColorTextureV1(command,offscreen),
                          "H0.1A non-sampled resource rejected");
                    check(device->BindSampledColorTextureV1(command,sampledTexture),
                          "H0.1A SRV bound with correct texture state");
                    device->BindVertexBuffer(command,vertexBuffer,
                        sizeof(rhi_test::ReferenceTriangle::Vertex));
                    device->BindIndexBuffer(command,indexBuffer);
                    device->DrawIndexed(command,3);
                    device->EndRenderPass(command);
                    device->EndCommandList(command);
                    const auto signal=device->Submit(command);
                    check(signal && device->WaitForValue(signal),
                          "H0.1A completed GPU sampling frame");
                    std::uint32_t x=0,y=0;
                    rhi_test::ReferenceTriangle::CentroidPixel(surfaceW,surfaceH,true,x,y);
                    std::vector<std::uint8_t> sample;
                    const bool read=device->ReadSwapChainPixels(
                        swapChain,x,y,1,1,sample);
                    check(read && sample.size()>=3,"H0.1A GPU sampled pixel readback");
                    if(read && sample.size()>=3){
                        const bool colorsDiffer=colorCase==0
                            ? sample[0]>180 && sample[1]<55
                            : sample[1]>180 && sample[0]<55;
                        check(colorsDiffer, "H0.1A sampled pixel changes from red to green");
                        std::cout<<"H0.1A GPU sample case "<<colorCase<<": "
                                 <<int(sample[0])<<","<<int(sample[1])
                                 <<","<<int(sample[2])<<"\n";
                    }
                    check(device->Present(swapChain),"H0.1A sample presented");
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
                    ShaderStage::Pixel, black::horizon::shaders::kSampledLayoutPixelHlsl,
                    sizeof(black::horizon::shaders::kSampledLayoutPixelHlsl)-1,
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
                                surfaceW,surfaceH,true,x,y);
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
                // H0.1C: two draw calls, different textures, SAME command
                // list; overrun the 1024-slot descriptor page to force growth.
                // Both source descriptors must stay immutable until GPU work
                // completes and the originating ring slot is fence-recycled.
                const auto secondTexture=device->CreateTexture(sampledTextureDesc);
                check(static_cast<bool>(secondTexture),
                      "H0.1C second sampled image created without per-texture GPU heap");
                if(secondTexture){
                    const float red[4]={0.90f,0.05f,0.10f,1.0f};
                    const float black[4]={0.0f,0.0f,0.0f,1.0f};
                    const auto command=device->BeginCommandList();
                    check(static_cast<bool>(command),"H0.1C two-draw frame began");
                    if(command){
                        check(device->TransitionTexture(command,secondTexture,TextureState::ColorAttachment),
                              "H0.1C second image render-target transition");
                        check(device->TransitionTexture(command,depth,TextureState::DepthAttachment),
                              "H0.1C shared depth ready");
                        check(device->BeginTextureRenderPass(command,secondTexture,depth,red),
                              "H0.1C second texture cleared red");
                        device->EndRenderPass(command);
                        check(device->TransitionTexture(command,secondTexture,TextureState::ShaderRead),
                              "H0.1C second texture shader-read transition");
                        check(device->BeginRenderPass(command,swapChain,depth,black),
                              "H0.1C two-draw destination pass");
                        device->SetViewport(command,surfaceW,surfaceH);
                        device->SetPipeline(command,pipeline);
                        check(!device->BindSampledColorTextureV1(command,sampledTexture),
                              "H0.1C untextured pipeline rejects sampled bind");
                        device->SetPipeline(command,sampledPipeline);
                        device->BindVertexBuffer(command,vertexBuffer,
                            sizeof(rhi_test::ReferenceTriangle::Vertex));
                        device->BindIndexBuffer(command,indexBuffer);
                        float left[16],right[16];
                        std::memcpy(left,identity,sizeof(left));
                        std::memcpy(right,identity,sizeof(right));
                        left[12]=-0.55f;
                        right[12]=0.55f;
                        device->SetPushConstants(command,left,64);
                        check(device->BindSampledColorTextureV1(command,sampledTexture),
                              "H0.1C first immutable SRV snapshot bound");
                        device->DrawIndexed(command,3);
                        // Cross the descriptor page boundary while retaining
                        // the already-recorded first draw's GPU descriptor.
                        for(int snapshot=0;snapshot<1040;++snapshot)
                            check(device->BindSampledColorTextureV1(command,
                                snapshot%2 ? sampledTexture : secondTexture),
                                "H0.1C shared descriptor page grows safely");
                        device->SetPushConstants(command,right,64);
                        check(device->BindSampledColorTextureV1(command,secondTexture),
                              "H0.1C red texture bound after page growth");
                        device->DrawIndexed(command,3);
                        device->EndRenderPass(command);
                        device->EndCommandList(command);
                        const auto fence=device->Submit(command);
                        device->Destroy(secondTexture);
                        device->Destroy(sampledPipeline);
                        sampledPipelineRetiredInFlight = true;
                        check(fence && device->WaitForValue(fence),
                              "H0.1C in-flight texture/pipeline retirement safe");
                        const std::uint32_t y=surfaceH/2;
                        std::vector<std::uint8_t> greenPixel,redPixel;
                        const bool greenRead=device->ReadSwapChainPixels(
                            swapChain,surfaceW*24/100,y,1,1,greenPixel);
                        const bool redRead=device->ReadSwapChainPixels(
                            swapChain,surfaceW*76/100,y,1,1,redPixel);
                        check(greenRead && greenPixel.size()>=3 &&
                              greenPixel[1]>180 && greenPixel[0]<55,
                              "H0.1C earlier draw retains GREEN after page switch");
                        check(redRead && redPixel.size()>=3 &&
                              redPixel[0]>180 && redPixel[1]<55,
                              "H0.1C later draw samples RED after page switch");
                        if(greenRead && redRead && greenPixel.size()>=3 && redPixel.size()>=3)
                            std::cout<<"H0.1C D3D12 same-frame snapshots: left="
                                <<int(greenPixel[0])<<","<<int(greenPixel[1])
                                <<" right="<<int(redPixel[0])<<","<<int(redPixel[1])<<"\\n";
                        check(device->Present(swapChain),"H0.1C two-draw present");
                    } else {
                        device->Destroy(secondTexture);
                    }
                }
                device->Destroy(sampledTexture);
            }
            if(!sampledPipelineRetiredInFlight) device->Destroy(sampledPipeline);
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
            black::horizon::shaders::kTextureLightPixelHlsl,
            sizeof(black::horizon::shaders::kTextureLightPixelHlsl)-1,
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
                            std::cout<<"H0.1C.3 "+std::string("D3D12")+" left="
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
            black::horizon::shaders::kHdrRadiancePixelHlsl,
            sizeof(black::horizon::shaders::kHdrRadiancePixelHlsl)-1,
            "PSMain","ps_5_0");
        const auto toneShader=device->CreateShader(ShaderStage::Pixel,
            black::horizon::shaders::kHdrTonePixelHlsl,
            sizeof(black::horizon::shaders::kHdrTonePixelHlsl)-1,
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
                        surfaceW,surfaceH,true,x,y);
                    std::vector<std::uint8_t> pixels;
                    const bool read=device->ReadSwapChainPixels(swapChain,x,y,1,1,pixels);
                    check(read && pixels.size()>=3 &&
                          pixels[0]>=201 && pixels[0]<=207 &&
                          pixels[1]>=125 && pixels[1]<=131 &&
                          pixels[2]>=48 && pixels[2]<=54,
                          "H0.2A Reinhard tone map yields 204,128,51");
                    if(readHalf && read && pixels.size()>=3)
                        std::cout<<"H0.2A D3D12 HDR raw half="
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
                black::horizon::shaders::kAtmosphereTransmittancePixelHlsl,
                sizeof(black::horizon::shaders::kAtmosphereTransmittancePixelHlsl)-1,
                black::horizon::shaders::kAtmosphereMultipleScatteringPixelHlsl,
                sizeof(black::horizon::shaders::kAtmosphereMultipleScatteringPixelHlsl)-1,
                black::horizon::shaders::kAtmosphereSkyViewPixelHlsl,
                sizeof(black::horizon::shaders::kAtmosphereSkyViewPixelHlsl)-1,
                black::horizon::shaders::kAtmosphereBackgroundPixelHlsl,
                sizeof(black::horizon::shaders::kAtmosphereBackgroundPixelHlsl)-1,
                atmosphereReport);
        if (!atmosphereLutVerified)
            std::cerr<<"H3.2 D3D12 atmosphere LUT error: "
                     <<atmosphereReport<<"\n";
        check(atmosphereLutVerified,
              "H3.2 native RGBA16F transmittance LUT matches CPU atmosphere oracle");
        if (atmosphereLutVerified)
            std::cout<<"H3.2 D3D12 atmosphere LUT: "
                     <<atmosphereReport<<"\n";
    }

    // H0.2B real cube image: six HDR faces, two mips, typed direction sampling.
    {
        std::string cubeReport;
        const bool cubeVerified = rhi_test::VerifyHdrCubeFaceMips(
            *device, pipelineDesc, swapChain, depth, indexBuffer,
            surfaceW, surfaceH, identity, true,
            black::horizon::shaders::kCubeLod0PixelHlsl,
            sizeof(black::horizon::shaders::kCubeLod0PixelHlsl)-1,
            black::horizon::shaders::kCubeLod1PixelHlsl,
            sizeof(black::horizon::shaders::kCubeLod1PixelHlsl)-1,
            cubeReport);
        if (!cubeVerified)
            std::cerr << "H0.2B D3D12 GPU cube verification error: "
                      << cubeReport << "\n";
        check(cubeVerified, "H0.2B six HDR cube faces and mip1 sampled on native GPU");
        if (cubeVerified)
            std::cout << "H0.2B D3D12 GPU cube:"
                      << cubeReport << "\n";
    }

    // H0.2C.1: prove CPU-sourced HDR subresource data really reaches
    // all 6 cube faces and both mips (no GPU face clear/render).
    {
        std::string importedCubeReport;
        const bool uploaded = rhi_test::VerifyHdrCubeFaceMips(
            *device, pipelineDesc, swapChain, depth, indexBuffer,
            surfaceW, surfaceH, identity, true,
            black::horizon::shaders::kCubeLod0PixelHlsl,
            sizeof(black::horizon::shaders::kCubeLod0PixelHlsl)-1,
            black::horizon::shaders::kCubeLod1PixelHlsl,
            sizeof(black::horizon::shaders::kCubeLod1PixelHlsl)-1,
            importedCubeReport, true);
        if (!uploaded)
            std::cerr << "H0.2C.1 D3D12 CPU HDR cubemap upload FAIL: "
                      << importedCubeReport << "\n";
        check(uploaded, "H0.2C.1 12 real HDR cube face/mip CPU uploads GPU-verified");
        if (uploaded)
            std::cout << "H0.2C.1 D3D12 CPU HDR cubemap:"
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
                surfaceW,surfaceH,identity,true,
                black::horizon::shaders::kCubeLod0PixelHlsl,
                sizeof(black::horizon::shaders::kCubeLod0PixelHlsl)-1,
                black::horizon::shaders::kCubeLod1PixelHlsl,
                sizeof(black::horizon::shaders::kCubeLod1PixelHlsl)-1,
                hdrEnvironmentReport,true,&prepared);
            if (!gpuVerified)
                std::cerr << "H0.2C.2 D3D12 RGB32F env -> GPU FAIL: "
                          << hdrEnvironmentReport << "\n";
            check(gpuVerified,
                  "H0.2C.2 prepared equirect HDR environment GPU readback");
            if (gpuVerified)
                std::cout << "H0.2C.2 D3D12 GPU equirect HDRI:"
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
            std::cerr << "H0.2C.3A D3D12 .hdr decoder: "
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
                    surfaceW,surfaceH,identity,true,
                    black::horizon::shaders::kCubeLod0PixelHlsl,
                    sizeof(black::horizon::shaders::kCubeLod0PixelHlsl)-1,
                    black::horizon::shaders::kCubeLod1PixelHlsl,
                    sizeof(black::horizon::shaders::kCubeLod1PixelHlsl)-1,
                    pixelReport,true,&cubeAsset);
                check(readback,"H0.2C.3A file-backed Radiance HDR -> GPU pixels");
                if (!readback)
                    std::cerr << "H0.2C.3A D3D12 file HDR GPU: "
                              << pixelReport << "\n";
                else
                    std::cout << "H0.2C.3A D3D12 file HDR -> GPU:"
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
            black::horizon::shaders::kEnvironmentMaterialPixelHlsl,
            sizeof(black::horizon::shaders::kEnvironmentMaterialPixelHlsl)-1,
            environmentReport);
        check(verified,"H0.2C.3B.2 GPU mixed Cube/material/light binding");
        if (!verified)
            std::cerr<<"H0.2C.3B.2 D3D12 mixed GPU: "<<environmentReport<<"\n";
        else
            std::cout<<"H0.2C.3B.2 D3D12 mixed GPU: "<<environmentReport<<"\n";
    }

    // Exercise the SAME logical resources in a shuffled declaration order.
    // Descriptor table packing must follow declared kinds, not register order.
    {
        std::string shuffledReport;
        const bool shuffled=rhi_test::VerifyEnvironmentMaterialBinding(
            *device,pipelineDesc,swapChain,depth,indexBuffer,
            surfaceW,surfaceH,identity,
            black::horizon::shaders::kEnvironmentMaterialPixelHlsl,
            sizeof(black::horizon::shaders::kEnvironmentMaterialPixelHlsl)-1,
            shuffledReport,true);
        check(shuffled,"H0.2C.3B.2 shuffled descriptor bindings GPU pixels");
        if (!shuffled)
            std::cerr<<"H0.2C.3B.2 D3D12 shuffled GPU: "<<shuffledReport<<"\n";
        else
            std::cout<<"H0.2C.3B.2 D3D12 shuffled GPU: "<<shuffledReport<<"\n";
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
            surfaceW,surfaceH,identity,true,
            black::horizon::shaders::kMatrixVertexHlsl,
            sizeof(black::horizon::shaders::kMatrixVertexHlsl)-1,
            black::horizon::shaders::kTexturedPbrPixelHlsl,
            sizeof(black::horizon::shaders::kTexturedPbrPixelHlsl)-1,
            black::horizon::shaders::kHdrSceneCompositePixelHlsl,
            sizeof(black::horizon::shaders::kHdrSceneCompositePixelHlsl)-1,
            texturedPbrReport);
        check(verified,"H1.0A GPU textured GGX -> HDR tone-map CPU parity");
        if(!verified)
            std::cerr<<"H1.0A D3D12 textured PBR GPU FAIL: "
                     <<texturedPbrReport<<"\n";
        else
            std::cout<<"H1.0A D3D12 textured PBR GPU:"
                     <<texturedPbrReport<<"\n";
    }

    // H1.0B.1: separate UV0 vertex stream selects genuinely distinct
    // texels, passes through world-normal GGX and HDR tone mapping.
    {
        std::string uvReport;
        const bool verified=rhi_test::VerifyTexturedPbrGpu(
            *device,pipelineDesc,swapChain,depth,vertexBuffer,indexBuffer,
            surfaceW,surfaceH,identity,true,
            black::horizon::shaders::kUvNormalVertexHlsl,
            sizeof(black::horizon::shaders::kUvNormalVertexHlsl)-1,
            black::horizon::shaders::kUvTexturedPbrPixelHlsl,
            sizeof(black::horizon::shaders::kUvTexturedPbrPixelHlsl)-1,
            black::horizon::shaders::kHdrSceneCompositePixelHlsl,
            sizeof(black::horizon::shaders::kHdrSceneCompositePixelHlsl)-1,
            uvReport,true);
        check(verified,"H1.0B.1 GPU UV-mapped normal/GGX/material test");
        if(!verified)
            std::cerr<<"H1.0B.1 D3D12 UV/GGX FAIL: "<<uvReport<<"\n";
        else
            std::cout<<"H1.0B.1 D3D12 UV/GGX GPU: "<<uvReport<<"\n";
    }

    // H1.0B.2: RGBA8_SRGB hardware encode at render time, raw texel
    // readback validates encoded values; material sampling must
    // hardware-decode to linear BEFORE Cook-Torrance GGX.
    {
        std::string srgbReport;
        const bool verified=rhi_test::VerifyTexturedPbrGpu(
            *device,pipelineDesc,swapChain,depth,vertexBuffer,indexBuffer,
            surfaceW,surfaceH,identity,true,
            black::horizon::shaders::kUvNormalVertexHlsl,
            sizeof(black::horizon::shaders::kUvNormalVertexHlsl)-1,
            black::horizon::shaders::kUvTexturedPbrPixelHlsl,
            sizeof(black::horizon::shaders::kUvTexturedPbrPixelHlsl)-1,
            black::horizon::shaders::kHdrSceneCompositePixelHlsl,
            sizeof(black::horizon::shaders::kHdrSceneCompositePixelHlsl)-1,
            srgbReport,true,true);
        check(verified,"H1.0B.2 native sRGB UV/GGX hardware color-space decoding");
        if(!verified)
            std::cerr<<"H1.0B.2 D3D12 sRGB GPU FAIL: "<<srgbReport<<"\n";
        else
            std::cout<<"H1.0B.2 D3D12 sRGB UV/GGX GPU: "<<srgbReport<<"\n";
    }

    // H1.0B.4: UV0 must genuinely interpolate across one rasterized
    // triangle. The centroid UV is not equal to any submitted vertex UV.
    {
        std::string varyingUvReport;
        const bool verified=rhi_test::VerifyVaryingUvGpu(
            *device,pipelineDesc,swapChain,depth,vertexBuffer,indexBuffer,
            surfaceW,surfaceH,identity,true,
            black::horizon::shaders::kUvNormalVertexHlsl,
            sizeof(black::horizon::shaders::kUvNormalVertexHlsl)-1,
            black::horizon::shaders::kUvTexturedPbrPixelHlsl,
            sizeof(black::horizon::shaders::kUvTexturedPbrPixelHlsl)-1,
            black::horizon::shaders::kHdrSceneCompositePixelHlsl,
            sizeof(black::horizon::shaders::kHdrSceneCompositePixelHlsl)-1,
            varyingUvReport);
        check(verified,"H1.0B.4 D3D12 varying UV0 centroid CPU/GPU parity");
        if(!verified)
            std::cerr<<"H1.0B.4 D3D12 varying UV FAIL: "<<varyingUvReport<<"\n";
        else
            std::cout<<"H1.0B.4 D3D12 varying UV: "<<varyingUvReport<<"\n";
    }

    // H1.0B.5: logical sampler address state must be independent per axis
    // and per sampled binding in the production Texture2D+UBO+Cube layout.
    {
        std::string addressReport;
        const bool verified=rhi_test::VerifyTextureAddressModesGpu(
            *device,pipelineDesc,swapChain,depth,vertexBuffer,indexBuffer,
            surfaceW,surfaceH,identity,true,
            black::horizon::shaders::kAddressProbePixelHlsl,
            sizeof(black::horizon::shaders::kAddressProbePixelHlsl)-1,
            black::horizon::shaders::kMipProbePixelHlsl,
            sizeof(black::horizon::shaders::kMipProbePixelHlsl)-1,
            addressReport);
        check(verified,"H1.0B.5 D3D12 independent Repeat/Clamp sampler addressing");
        if(!verified)
            std::cerr<<"H1.0B.5 D3D12 sampler address FAIL: "<<addressReport<<"\n";
        else
            std::cout<<"H1.0B.5 D3D12 sampler address: "<<addressReport<<"\n";
    }

    // H1.0B.4: authored CPU RGBA8 bytes -> native Texture2D upload.
    // Verify both linear and hardware-sRGB formats round-trip exactly.
    {
        std::string uploadReport;
        bool verified=rhi_test::VerifyTexture2DUploadGpu(*device,false,uploadReport);
        check(verified,"H1.0B.4 D3D12 RGBA8_UNORM CPU texture upload");
        if(!verified)
            std::cerr<<"H1.0B.4 D3D12 UNORM upload FAIL: "<<uploadReport<<"\n";
        else
            std::cout<<"H1.0B.4 D3D12 UNORM upload: "<<uploadReport<<"\n";
        verified=rhi_test::VerifyTexture2DUploadGpu(*device,true,uploadReport);
        check(verified,"H1.0B.4 D3D12 RGBA8_SRGB CPU texture upload");
        if(!verified)
            std::cerr<<"H1.0B.4 D3D12 sRGB upload FAIL: "<<uploadReport<<"\n";
        else
            std::cout<<"H1.0B.4 D3D12 sRGB upload: "<<uploadReport<<"\n";
    }

    }

    if (selected("sampling") && !selected("surface")) device->Destroy(offscreen);
    BufferHandle deviceLocalVertexBuffer{};
    BufferHandle deviceLocalIndexBuffer{};
    if (selected("surface")) {
    const rhi_test::PhaseTimer phaseTimer("surface-transfer", failures);
    std::string depthCopyReport;
    const bool depthCopyOk = rhi_test::CheckDepthTextureCopyToBuffer(
        *device, offscreen, depth, pipeline, vertexBuffer, indexBuffer,
        surfaceW, surfaceH, depthCopyReport);
    std::cout << "D3D12 depth texture->buffer verification: "
              << (depthCopyOk ? "PASS" : "FAIL") << " | "
              << depthCopyReport << std::endl;
    check(depthCopyOk,
          "D3D12 D32 CopySource reaches padded readback buffer with raster depth intact");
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
    deviceLocalVertexBuffer = device->CreateBuffer([] {
        BufferDesc d;
        d.sizeBytes = sizeof(rhi_test::ReferenceTriangle::vertices);
        d.usage = static_cast<std::uint16_t>(BufferUsage::Vertex);
        d.residency = MemoryResidency::DeviceLocal;
        d.initialData = rhi_test::ReferenceTriangle::vertices;
        return d;
    }());
    check(deviceLocalVertexBuffer.operator bool(), "device-local vertex buffer created via staging ring");
    deviceLocalIndexBuffer = device->CreateBuffer([] {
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

    }

    if (selected("compute")) {
    const rhi_test::PhaseTimer phaseTimer("compute", failures);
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
            // D3D12 read-only storage uses a root SRV, not a UAV. Check the
            // invalid logical state at bind time, never dispatch with it.
            ok &= device->TransitionBuffer(computeCommands, computeIntermediate, BufferState::StorageReadWrite);
            ok &= device->BindComputePipeline(computeCommands, readerWriterPipeline);
            if (ok) {
                const bool rejected = !device->BindStorageBuffer(computeCommands, 0, computeIntermediate, 0,
                                                                 sizeof(std::uint32_t) * kComputeWords);
                check(rejected, "D3D12 read-only SRV rejects StorageReadWrite UAV state");
                std::cout << "D3D12 read-only SRV state check: " << (rejected ? "PASS" : "FAIL") << "\n";
            }
            // Rebind after the negative check, transition to the legal state,
            // and continue with the original exact readback regression.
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

    }

    device->Destroy(vertexBuffer);
    device->Destroy(indexBuffer);
    if (selected("surface")) {
        device->Destroy(deviceLocalVertexBuffer);
        device->Destroy(deviceLocalIndexBuffer);
    }
    device->Destroy(depth);
    device->Destroy(pipeline);
    device->Destroy(vertex);
    device->Destroy(pixel);

    if (selected("compute")) {
    const rhi_test::PhaseTimer phaseTimer("compute-fences", failures);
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

    }

    if (selected("lifecycle")) {
    const rhi_test::PhaseTimer phaseTimer("lifecycle", failures);
    // Verify that a failed queue wait cannot retire the existing resize state.
    // The test seam reports failure only after real fence completion, so this
    // check does not intentionally submit GPU work against released resources.
    if (GetEnvironmentVariableW(L"BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", nullptr, 0) == 0 &&
        GetLastError() == ERROR_ENVVAR_NOT_FOUND) {
        const bool armed = SetEnvironmentVariableW(L"BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", L"1") != 0;
        check(armed, "resize wait-failure seam armed");
        if (armed) {
            const bool resized = device->ResizeSwapChain(surfaceW, surfaceH);
            const std::string reason = device->LastError();
            check(SetEnvironmentVariableW(L"BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", nullptr) != 0,
                  "resize wait-failure seam cleared");
            const bool rejected = !resized && reason.find("injected D3D12 device loss") != std::string::npos;
            check(rejected, "failed queue wait refuses resize before releasing the surface");
            const bool recovered = device->ResizeSwapChain(surfaceW, surfaceH);
            check(recovered, "resize succeeds after a fresh completed queue wait");
            std::cout << "D3D12 resize wait-failure/recovery: " << (rejected && recovered ? "PASS" : "FAIL") << '\n';
        }
    }

    HWND resizeWindow = rhi_test::CreateHiddenWindow(L"BlackEngineResizeRecoveryTest");
    check(resizeWindow != nullptr, "resize recovery hidden window created");
    if (resizeWindow) {
        DeviceDesc resizeDesc = desc;
        resizeDesc.nativeWindow = resizeWindow;
        resizeDesc.surfaceWidth = surfaceW;
        resizeDesc.surfaceHeight = surfaceH;
        resizeDesc.vsync = false;
        resizeDesc.gpuHint = "warp";
        std::string resizeError;
        auto resizeDevice = CreateDevice(Api::Direct3D, resizeDesc, resizeError);
        check(resizeDevice && resizeDevice->IsVerifiedSoftwareAdapterV1(),
              "resize recovery uses verified software WARP");
        if (resizeDevice && resizeDevice->IsVerifiedSoftwareAdapterV1()) {
            const auto resizeSwap = resizeDevice->CreateSwapChain(resizeDesc);
            TextureDesc resizeDepthDesc = depthDesc;
            const auto resizeDepth = resizeDevice->CreateTexture(resizeDepthDesc);
            check(resizeSwap && resizeDepth, "resize recovery surface resources created");
            if (resizeSwap && resizeDepth) {
                const auto copyDepthCommand = resizeDevice->BeginCommandList();
                const bool movedToCopySource = copyDepthCommand &&
                    resizeDevice->TransitionTexture(copyDepthCommand, resizeDepth, TextureState::CopySource);
                if (movedToCopySource) resizeDevice->EndCommandList(copyDepthCommand);
                const auto copyDepthFence = movedToCopySource ? resizeDevice->Submit(copyDepthCommand) : 0;
                const bool copyDepthReady = copyDepthFence && resizeDevice->WaitForValue(copyDepthFence);
                check(copyDepthReady, "D3D12 depth target transitions to CopySource for pass validation");
                const auto invalidDepthCommand = resizeDevice->BeginCommandList();
                const bool invalidDepthAccepted = copyDepthReady && invalidDepthCommand &&
                    resizeDevice->BeginRenderPass(invalidDepthCommand, resizeSwap, resizeDepth,
                                                  rhi_test::ReferenceTriangle::clearColor);
                check(!invalidDepthAccepted, "D3D12 rejects non-attachment depth state before swapchain work");
                if (invalidDepthCommand) {
                    if (invalidDepthAccepted) resizeDevice->EndRenderPass(invalidDepthCommand);
                    resizeDevice->AbortCommandList(invalidDepthCommand);
                }
                const auto restoreDepthCommand = resizeDevice->BeginCommandList();
                const bool restoredDepth = restoreDepthCommand &&
                    resizeDevice->TransitionTexture(restoreDepthCommand, resizeDepth, TextureState::DepthAttachment);
                if (restoredDepth) resizeDevice->EndCommandList(restoreDepthCommand);
                const auto restoreDepthFence = restoredDepth ? resizeDevice->Submit(restoreDepthCommand) : 0;
                check(restoreDepthFence && resizeDevice->WaitForValue(restoreDepthFence),
                      "D3D12 depth target restores to attachment state");
                const auto nullColorCommand = resizeDevice->BeginCommandList();

                const bool nullColorRejected = nullColorCommand &&
                    !resizeDevice->BeginRenderPass(nullColorCommand, resizeSwap, resizeDepth, nullptr);
                check(nullColorRejected, "D3D12 rejects null swapchain clear color");
                if (nullColorCommand) resizeDevice->AbortCommandList(nullColorCommand);
                const bool rejected = !resizeDevice->ResizeSwapChain(0xFFFFFFFFu, 0xFFFFFFFFu);
                check(rejected, "oversized resize is rejected");
                if (rejected) {
                    const auto command = resizeDevice->BeginCommandList();
                    const bool began = command && resizeDevice->BeginRenderPass(
                        command, resizeSwap, resizeDepth, rhi_test::ReferenceTriangle::clearColor);
                    check(began, "old surface begins a render pass after resize failure");
                    if (began) {
                        resizeDevice->EndRenderPass(command);
                        resizeDevice->EndCommandList(command);
                        const auto fence = resizeDevice->Submit(command);
                        if (!fence)
                            std::cout << "resize recovery submit error: " << resizeDevice->LastError() << '\n';
                        check(fence != 0, "old surface render submits after resize failure");
                        const bool waited = fence != 0 && resizeDevice->WaitForValue(fence);
                        if (!waited)
                            std::cout << "resize recovery wait error: " << resizeDevice->LastError() << '\n';
                        check(waited, "old surface render completes after resize failure");
                        const bool presented = waited && resizeDevice->Present(resizeSwap);
                        if (waited && !presented)
                            std::cout << "resize recovery present error: " << resizeDevice->LastError() << '\n';
                        check(presented, "old surface presents after resize failure");
                    } else {
                        std::cout << "resize recovery pass setup error: "
                                  << resizeDevice->LastError() << '\n';
                    }
                }
            }
            if (resizeDepth) resizeDevice->Destroy(resizeDepth);
        }
        resizeDevice.reset();
        DestroyWindow(resizeWindow);
        UnregisterClassW(L"BlackEngineResizeRecoveryTest", GetModuleHandleW(nullptr));
    }

    }

    std::cout << (failures ? "D3D12 backend tests FAILED\n" : "D3D12 backend tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

int main(int argc, char** argv) {
    black::CrashDiagnosticsScope crashDiagnostics;
    if (argc == 2 && std::strcmp(argv[1], "--long-pso-cache-path-only") == 0)
        return RunLongPipelineCachePathTest();
    const bool warpOnly=argc==2&&std::strcmp(argv[1],"--warp-placed-buffers-only")==0;
    if(warpOnly||(argc==2&&std::strcmp(argv[1],"--placed-buffers-only")==0)){
        const char* configuredHint=std::getenv("BLACK_ENGINE_GPU");
        const bool requireWarp=warpOnly||(configuredHint&&std::strcmp(configuredHint,"warp")==0);
        if(requireWarp){
            // An independent, explicit WARP capability probe. No hardware
            // enumeration or null adapter is permitted. Only known platform
            // capability-absence errors count as NOT RUN; unexpected
            // errors and any failures after a successful probe are failures.
            using Microsoft::WRL::ComPtr;
            auto probeError=[](const char* stage,HRESULT hr){
                const bool absent=hr==DXGI_ERROR_NOT_FOUND||hr==DXGI_ERROR_UNSUPPORTED||
                    hr==E_NOINTERFACE||hr==DXGI_ERROR_SDK_COMPONENT_MISSING;
                std::cerr<<(absent?"NOT RUN: ":"FAIL: ")<<"WARP probe "<<stage
                         <<" HRESULT=0x"<<std::hex<<static_cast<unsigned long>(hr)<<std::dec<<"\n";
                return absent?77:EXIT_FAILURE;
            };
            ComPtr<IDXGIFactory4> factory;
            HRESULT hr=CreateDXGIFactory2(0,IID_PPV_ARGS(&factory));
            if(FAILED(hr))return probeError("DXGI factory",hr);
            ComPtr<IDXGIAdapter1> adapter;
            hr=factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter));
            if(FAILED(hr))return probeError("EnumWarpAdapter",hr);
            if(!adapter){std::cerr<<"FAIL: WARP probe returned no adapter\n";return EXIT_FAILURE;}
            DXGI_ADAPTER_DESC1 adapterDesc{};
            hr=adapter->GetDesc1(&adapterDesc);
            if(FAILED(hr)||!(adapterDesc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)){
                std::cerr<<"FAIL: WARP probe did not identify a software adapter\n";return EXIT_FAILURE;
            }
            ComPtr<ID3D12Device> probeDevice;
            hr=D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&probeDevice));
            if(FAILED(hr))return probeError("D3D12CreateDevice",hr);
            if(!probeDevice){std::cerr<<"FAIL: WARP probe returned no device\n";return EXIT_FAILURE;}
            const LUID deviceLuid=probeDevice->GetAdapterLuid();
            if(deviceLuid.LowPart!=adapterDesc.AdapterLuid.LowPart||
               deviceLuid.HighPart!=adapterDesc.AdapterLuid.HighPart){
                std::cerr<<"FAIL: WARP probe device LUID differs from verified software adapter\n";
                return EXIT_FAILURE;
            }
            std::cout<<"WARP probe passed: DXGI software flag and D3D12 device LUID verified\n";
        } // release independent probe objects before creating the RHI device
        DeviceDesc desc{};desc.gpuHint=requireWarp?"warp":configuredHint;
        std::string error;auto device=CreateDevice(Api::Direct3D,desc,error);
        if(!device){std::cerr<<error<<"\n";return requireWarp?EXIT_FAILURE:77;}
        if(requireWarp&&!device->IsVerifiedSoftwareAdapterV1()){
            std::cerr<<"FAIL: RHI device is not a verified software adapter\n";
            return EXIT_FAILURE;
        }
        std::cout<<"Adapter: "<<device->AdapterName()
                 <<" (software verified="<<(device->IsVerifiedSoftwareAdapterV1()?"yes":"no")<<")\n";
        unsigned failures=0;
        auto check=[&](bool ok,const char* msg){if(!ok){++failures;std::cerr<<"FAIL: "<<msg<<" | "<<device->LastError()<<"\n";}};
        const auto initial=device->SubmissionStats();
        std::array<BufferHandle,8> storage{},upload{};
        std::array<std::array<std::uint32_t,64>,8> data{};
        for(unsigned i=0;i<storage.size();++i){
            data[i].fill(0x10203040u+i);
            BufferDesc b{};b.sizeBytes=sizeof(data[i]);
            b.usage=static_cast<std::uint16_t>(i%2?BufferUsage::Storage:BufferUsage::StorageReadOnly)|
                    static_cast<std::uint16_t>(BufferUsage::CopySource);
            b.residency=MemoryResidency::DeviceLocal;b.initialData=data[i].data();
            storage[i]=device->CreateBuffer(b);
            b.usage=static_cast<std::uint16_t>(BufferUsage::CopySource)|static_cast<std::uint16_t>(BufferUsage::Vertex);
            b.residency=MemoryResidency::HostVisible;b.persistentMap=true;b.initialData=nullptr;
            upload[i]=device->CreateBuffer(b);
            check(storage[i]&&upload[i]&&device->UpdateBuffer(upload[i],0,data[i].data(),sizeof(data[i])),"placed storage/upload initialized");
        }
        const auto pooled=device->SubmissionStats();
        check(pooled.placedBufferHeapCreates-initial.placedBufferHeapCreates==2&&
              pooled.placedBufferResources-initial.placedBufferResources==16&&
              pooled.independentCommittedBuffers==initial.independentCommittedBuffers,
              "16 independent buffers share two heaps");
        BufferDesc rb{};rb.sizeBytes=16*sizeof(data[0]);rb.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        rb.residency=MemoryResidency::Readback;const auto readback=device->CreateBuffer(rb);
        const auto cmd=device->BeginCommandList();
        bool copied=readback&&cmd&&device->TransitionBuffer(cmd,readback,BufferState::CopyDestination);
        for(unsigned i=0;copied&&i<storage.size();++i){
            copied=device->TransitionBuffer(cmd,storage[i],BufferState::CopySource)&&
                   device->TransitionBuffer(cmd,upload[i],BufferState::CopySource)&&
                   device->CopyBuffer(cmd,storage[i],0,readback,i*sizeof(data[i]),sizeof(data[i]))&&
                   device->CopyBuffer(cmd,upload[i],0,readback,(i+8)*sizeof(data[i]),sizeof(data[i]));
        }
        copied=copied&&device->TransitionBuffer(cmd,readback,BufferState::HostRead);
        if(copied)device->EndCommandList(cmd);
        const auto serial=copied?device->Submit(cmd):0;
        std::array<std::array<std::uint32_t,64>,16> actual{};
        check(serial&&device->WaitForValue(serial)&&device->ReadBuffer(readback,0,actual.data(),sizeof(actual)),"native readback");
        for(unsigned i=0;i<storage.size();++i)check(actual[i]==data[i]&&actual[i+8]==data[i],"exact nonaliasing readback");
        for(auto h:storage)if(h)device->Destroy(h);
        for(auto h:upload)if(h)device->Destroy(h);
        if(readback)device->Destroy(readback);
        // Retiring the last child must not recycle a physical heap while
        // earlier references remain pending. A fresh heap serves new buffers.
        BufferDesc again{};again.sizeBytes=256;again.usage=static_cast<std::uint16_t>(BufferUsage::CopySource);
        again.residency=MemoryResidency::HostVisible;again.initialData=data[0].data();
        auto newBuffer=device->CreateBuffer(again);
        check(newBuffer&&device->SubmissionStats().placedBufferHeapCreates==pooled.placedBufferHeapCreates+1,
              "empty old heap retired; fresh physical heap for new buffer");
        if(newBuffer)device->Destroy(newBuffer);
        const auto sweep=device->BeginCommandList();
        if(sweep)device->EndCommandList(sweep);
        const auto done=sweep?device->Submit(sweep):0;
        check(done&&device->WaitForValue(done),"ordered heap retirement");
        device.reset();
        if(failures){
            std::cerr<<"FAIL: placed-buffer qualification had "<<failures<<" failed assertions\n";
            return EXIT_FAILURE;
        }
        std::cout<<"placed resources="<<pooled.placedBufferResources-initial.placedBufferResources
                 <<" heaps="<<pooled.placedBufferHeapCreates-initial.placedBufferHeapCreates<<" exact 4096 bytes\n";
        if(requireWarp)
            std::cout<<"PASS: WARP software-only D3D12 placed-buffer readback and ordered heap retirement (not physical GPU qualification)\n";
        return EXIT_SUCCESS;
    }
    if (argc == 2 && std::strcmp(argv[1], "--transient-only") == 0) {
        DeviceDesc desc{};
        desc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
        std::string error;
        auto device = CreateDevice(Api::Direct3D, desc, error);
        if (!device) {
            std::cerr << error << '\n';
            return 77;
        }
        std::cout << "Adapter: " << device->AdapterName() << '\n';
        std::string report;
        const bool ok = rhi_test::CheckTransientTextureAllocator(*device, 257, 145, report);
        std::cout << "D3D12 transient allocator: " << (ok ? "PASS" : "FAIL") << " | " << report << '\n';
        device.reset();
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    const std::string_view shard = argc == 1 ? "all" :
        argc == 2 ? rhi_test::ParseShard(argv[1]) : std::string_view{};
    if (shard.empty()) {
        std::cerr << "invalid RHI shard; expected --shard=surface|sampling|environment|material|compute|lifecycle\n";
        return EXIT_FAILURE;
    }
    HWND hiddenWindow = nullptr;
    // RunD3D12Tests owns the device (including its swap chain). Its complete
    // destruction precedes window/class cleanup on this same thread.
    const int result = RunD3D12Tests(hiddenWindow, shard);
    if (!hiddenWindow) return result;
    std::cout << "D3D12 hidden window cleanup begin" << std::endl;
    if (!DestroyWindow(hiddenWindow)) {
        std::cerr << "FAIL: D3D12 hidden window cleanup failed\n";
        return EXIT_FAILURE;
    }
    if (!UnregisterClassW(L"BlackEngineRhiD3D12Test", GetModuleHandleW(nullptr))) {
        std::cerr << "FAIL: D3D12 hidden window class cleanup failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "D3D12 hidden window cleanup complete" << std::endl;
    return result;
}
