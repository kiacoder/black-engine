#include "black_mesh_hzb.h"
#include "black_mesh_hzb_gpu.h"
#include "rhi/rhi_device.h"
#include "rhi_test_common.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>
#include <string>
#include <string_view>
#include <vector>

// Local, single-shot allocation failure in the calling test thread only.
namespace { thread_local int hzbAllocationsUntilFailure = -1; }
void* operator new(std::size_t size) {
    if (hzbAllocationsUntilFailure == 0) {
        hzbAllocationsUntilFailure = -1;
        throw std::bad_alloc{};
    }
    if (hzbAllocationsUntilFailure > 0) --hzbAllocationsUntilFailure;
    if (auto* p = std::malloc(size ? size : 1u)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

using namespace black::rhi;

namespace {

constexpr char kD3DVertex[] = R"(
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

constexpr char kD3DPixel[] = R"(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
float4 PSMain(PixelInput input) : SV_TARGET { return float4(input.color, 1.0); }
)";

// Must stay byte-identical to the canonical Vulkan demo shaders recognized by
// rhi_vulkan.cpp.
constexpr char kVkVertex[] = R"(#version 450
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

constexpr char kVkPixel[] = R"(#version 450
layout(location = 0) in vec3 fragColor;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)";

Api ParseApi(const char* text) {
    if (!text) return Api::Direct3D;
    if (std::strcmp(text, "d3d12") == 0) return Api::Direct3D;
    if (std::strcmp(text, "vulkan") == 0) return Api::Vulkan;
    return static_cast<Api>(0);
}

} // namespace

int main(int argc, char** argv) {
    int failures = 0;
    auto check = [&](bool value, const char* message) {
        if (!value) {
            std::cerr << "FAIL: " << message << '\n';
            ++failures;
        }
    };

    const Api api = ParseApi(argc > 1 ? argv[1] : nullptr);
    if (api != Api::Direct3D && api != Api::Vulkan) {
        std::cerr << "usage: black_mesh_hzb_gpu_tests <d3d12|vulkan>\n";
        return EXIT_FAILURE;
    }

    HWND hwnd = rhi_test::CreateHiddenWindow(
        api == Api::Direct3D
            ? L"BlackMeshGpuHzbD3D12"
            : L"BlackMeshGpuHzbVulkan");
    check(hwnd != nullptr, "hidden hardware-HZB window created");

    std::uint32_t width = 127u;
    std::uint32_t height = 93u;
    if (const char* value = std::getenv("BLACK_MESH_HZB_TEST_WIDTH")) {
        const unsigned long parsed = std::strtoul(value, nullptr, 10);
        if (parsed != 0u && parsed <= UINT32_MAX)
            width = static_cast<std::uint32_t>(parsed);
    }
    if (const char* value = std::getenv("BLACK_MESH_HZB_TEST_HEIGHT")) {
        const unsigned long parsed = std::strtoul(value, nullptr, 10);
        if (parsed != 0u && parsed <= UINT32_MAX)
            height = static_cast<std::uint32_t>(parsed);
    }

    std::string error;
    DeviceDesc deviceDesc;
    deviceDesc.nativeWindow = hwnd;
    deviceDesc.surfaceWidth = width;
    deviceDesc.surfaceHeight = height;
    deviceDesc.vsync = false;
    deviceDesc.gpuHint = std::getenv("BLACK_ENGINE_GPU");
    auto device = CreateDevice(api, deviceDesc, error);
    if (!device) {
        std::cout << "note: requested backend unavailable (" << error
                  << "); GPU HZB suite skipped\n";
        if (hwnd) DestroyWindow(hwnd);
        return 77;
    }
    const auto adapter=device->AdapterName();
    const bool verifiedSoftware=device->IsVerifiedSoftwareAdapterV1();
    std::cout<<"HZB adapter: "<<adapter<<" (software verified="<<(verifiedSoftware?"yes":"no")<<")"<<std::endl;
    if(deviceDesc.gpuHint&&std::string_view(deviceDesc.gpuHint)=="nvidia")
        check(!verifiedSoftware&&adapter.find("NVIDIA")!=std::string::npos,"requested native NVIDIA adapter verified");
    if(deviceDesc.gpuHint&&std::string_view(deviceDesc.gpuHint)=="warp")
        check(verifiedSoftware,"requested WARP software adapter verified");
    check(device->CapabilityTier() >= Tier::Modern,
          "GPU HZB backend exposes compute/storage tier");

    const bool useSwapChainPass =
        std::getenv("BLACK_MESH_HZB_TEST_SWAPCHAIN") != nullptr;
    SwapChainHandle swapChain{};
    if (useSwapChainPass) {
        swapChain = device->CreateSwapChain(deviceDesc);
        check(static_cast<bool>(swapChain),
              "hardware-HZB swapchain test target created");
    }

    const char* vertexSource =
        api == Api::Direct3D ? kD3DVertex : kVkVertex;
    const char* pixelSource =
        api == Api::Direct3D ? kD3DPixel : kVkPixel;
    const char* vertexEntry =
        api == Api::Direct3D ? "VSMain" : "main";
    const char* pixelEntry =
        api == Api::Direct3D ? "PSMain" : "main";
    const char* vertexTarget =
        api == Api::Direct3D ? "vs_5_0" : "vert";
    const char* pixelTarget =
        api == Api::Direct3D ? "ps_5_0" : "frag";

    const ShaderHandle vertex = device->CreateShader(
        ShaderStage::Vertex, vertexSource,
        std::strlen(vertexSource), vertexEntry, vertexTarget);
    const ShaderHandle pixel = device->CreateShader(
        ShaderStage::Pixel, pixelSource,
        std::strlen(pixelSource), pixelEntry, pixelTarget);
    check(vertex && pixel, "hardware-HZB graphics shaders created");

    PipelineDesc pipelineDesc;
    pipelineDesc.vertexShader = vertex;
    pipelineDesc.pixelShader = pixel;
    pipelineDesc.renderTargetCount = 1u;
    pipelineDesc.renderTargetFormats[0] = TextureFormat::RGBA8_Unorm;
    pipelineDesc.depthFormat = TextureFormat::Depth32_Float;
    const PipelineHandle pipeline = device->CreatePipeline(pipelineDesc);
    check(static_cast<bool>(pipeline),
          "hardware-HZB graphics pipeline created");

    TextureDesc colorDesc;
    colorDesc.width = width;
    colorDesc.height = height;
    colorDesc.format = TextureFormat::RGBA8_Unorm;
    colorDesc.usage =
        static_cast<std::uint16_t>(TextureUsage::RenderTarget);
    const TextureHandle color = device->CreateTexture(colorDesc);

    TextureDesc depthDesc;
    depthDesc.width = width;
    depthDesc.height = height;
    depthDesc.format = TextureFormat::Depth32_Float;
    depthDesc.usage =
        static_cast<std::uint16_t>(TextureUsage::DepthStencil) |
        static_cast<std::uint16_t>(TextureUsage::CopySource);
    const TextureHandle depth = device->CreateTexture(depthDesc);
    check(color && depth, "odd-sized color/depth HZB targets created");

    // Bind actual nonzero subranges of one packed vertex/index buffer.
    // The zero prefix would produce degenerate geometry if either offset
    // were accidentally ignored by the backend.
    constexpr std::uint32_t indices[3]={0,1,2};
    constexpr std::uint64_t vertexOffset=256,indexOffset=512;
    std::vector<std::uint8_t> packedGeometry(indexOffset+sizeof(indices),0);
    std::memcpy(packedGeometry.data()+vertexOffset,rhi_test::ReferenceTriangle::vertices,sizeof(rhi_test::ReferenceTriangle::vertices));
    std::memcpy(packedGeometry.data()+indexOffset,indices,sizeof(indices));
    BufferDesc geometryDesc{};
    geometryDesc.sizeBytes=packedGeometry.size();
    geometryDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex)|static_cast<std::uint16_t>(BufferUsage::Index);
    geometryDesc.residency=MemoryResidency::HostVisible;geometryDesc.initialData=packedGeometry.data();
    const auto vertexBuffer=device->CreateBuffer(geometryDesc);
    const auto indexBuffer=vertexBuffer;
    check(vertexBuffer&&device->SupportsVertexIndexBufferRangesV1(),"packed native range triangle buffer");

    std::vector<BufferHandle> dummyStorageBuffers;
    if (const char* value = std::getenv("BLACK_MESH_HZB_TEST_DUMMY_STORAGE")) {
        const unsigned long count = std::strtoul(value, nullptr, 10);
        dummyStorageBuffers.reserve(static_cast<std::size_t>(count));
        std::vector<std::uint8_t> dummyInitial(64u * 1024u, 0x5au);
        const bool uploadDummyStorage =
            std::getenv("BLACK_MESH_HZB_TEST_DUMMY_UPLOADS") != nullptr;
        for (unsigned long i = 0; i < count; ++i) {
            BufferDesc dummyDesc;
            dummyDesc.sizeBytes = 64u * 1024u;
            dummyDesc.usage = static_cast<std::uint16_t>(BufferUsage::Storage) |
                              static_cast<std::uint16_t>(BufferUsage::CopyDestination);
            dummyDesc.residency = MemoryResidency::DeviceLocal;
            dummyDesc.initialData = uploadDummyStorage
                ? dummyInitial.data() : nullptr;
            const BufferHandle dummy = device->CreateBuffer(dummyDesc);
            if (!dummy) break;
            dummyStorageBuffers.push_back(dummy);
        }
        check(dummyStorageBuffers.size() == count,
              "requested dummy D3D12 storage-buffer population created");
    }

    BufferHandle dummyReadback{};
    if (const char* value =
            std::getenv("BLACK_MESH_HZB_TEST_DUMMY_READBACK")) {
        const unsigned long long parsed = std::strtoull(value, nullptr, 10);
        BufferDesc dummyReadbackDesc;
        dummyReadbackDesc.sizeBytes = parsed != 0u
            ? static_cast<std::uint64_t>(parsed) : 4u;
        dummyReadbackDesc.usage =
            static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        dummyReadbackDesc.residency = MemoryResidency::Readback;
        dummyReadback = device->CreateBuffer(dummyReadbackDesc);
        check(static_cast<bool>(dummyReadback),
              "dummy readback sentinel created");
    }

    std::cout<<"Adapter: "<<device->AdapterName()<<"\n";
    const bool enableHzbReadback =
        std::getenv("BLACK_MESH_HZB_TEST_NO_READBACK") == nullptr;
    const bool captureHzbReadback = enableHzbReadback &&
        std::getenv("BLACK_MESH_HZB_TEST_NO_CAPTURE") == nullptr;
    const std::uint32_t independentPitch=static_cast<std::uint32_t>(((std::uint64_t(width)*4+255)/256)*256);
    BufferHandle independentDepth{};
    if(captureHzbReadback){
        BufferDesc desc{};desc.sizeBytes=std::uint64_t(independentPitch)*height;
        desc.usage=static_cast<std::uint16_t>(BufferUsage::CopyDestination);
        desc.residency=MemoryResidency::Readback;
        independentDepth=device->CreateBuffer(desc);
        check(bool(independentDepth),"independent padded raster depth readback");
    }
    black::mesh::BlackMeshGpuHzb gpuHzb;
    // Two independent CPU preparation allocation failures, followed by the
    // ordinary initialization and full GPU reference check below.
    error.reserve(128u);
    const int initializationFailures = failures;
    for (int failAfter : {0, 1}) {
        hzbAllocationsUntilFailure = failAfter;
        const bool initialized = gpuHzb.Initialize(
            *device, width, height, enableHzbReadback, error);
        const bool faultConsumed = hzbAllocationsUntilFailure == -1;
        hzbAllocationsUntilFailure = -1;
        check(faultConsumed && !initialized &&
                  error == "GPU HZB CPU allocation failed",
              "HZB CPU preparation allocation rejected");
        check(!gpuHzb.Valid() && gpuHzb.Width() == 0u &&
                  gpuHzb.Height() == 0u && gpuHzb.RowPitchBytes() == 0u &&
                  gpuHzb.PyramidBytes() == 0u && gpuHzb.Levels().empty() &&
                  !gpuHzb.PyramidBuffer(),
              "failed HZB CPU preparation leaves no valid device or state");
    }
    const bool initialized = gpuHzb.Initialize(
        *device, width, height, enableHzbReadback, error);
    check(initialized && gpuHzb.Valid() && error.empty() &&
              gpuHzb.Width() == width && gpuHzb.Height() == height &&
              gpuHzb.PyramidBuffer() && !gpuHzb.Levels().empty(),
          "GPU HZB initializes on retry with valid committed state");
    if (failures == initializationFailures)
        std::cout << "PASS: HZB two CPU preparation failures leave invalid state; retry succeeds\n";

    const float identity[16] = {
        1.0f, 0, 0, 0,
        0, 1.0f, 0, 0,
        0, 0, 1.0f, 0,
        0, 0, 0, 1.0f
    };

    bool recorded = true;
    const CommandListHandle command = device->BeginCommandList();
    recorded &= static_cast<bool>(command);
    if (recorded)
        recorded &= device->TransitionTexture(
            command, color, TextureState::ColorAttachment);
    if (recorded)
        recorded &= device->TransitionTexture(
            command, depth, TextureState::DepthAttachment);
    if (recorded) {
        recorded &= useSwapChainPass
            ? device->BeginRenderPass(
                  command, swapChain, depth,
                  rhi_test::ReferenceTriangle::clearColor)
            : device->BeginTextureRenderPass(
                  command, color, depth,
                  rhi_test::ReferenceTriangle::clearColor);
    }
    if (recorded) {
        device->SetViewport(command, width, height);
        device->SetPipeline(command, pipeline);
        device->SetPushConstants(command, identity, sizeof(identity));
        recorded &= device->BindVertexBufferRangeV1(command,vertexBuffer,vertexOffset,
            sizeof(rhi_test::ReferenceTriangle::vertices),sizeof(rhi_test::ReferenceTriangle::Vertex))&&
            device->BindIndexBufferRangeV1(command,indexBuffer,indexOffset,sizeof(indices));
        device->DrawIndexed(command, 3u);
        device->EndRenderPass(command);
        if(captureHzbReadback){
            recorded &= independentDepth&&device->TransitionTexture(command,depth,TextureState::CopySource)&&
                device->TransitionBuffer(command,independentDepth,BufferState::CopyDestination)&&
                device->CopyTextureToBuffer(command,depth,independentDepth,0,independentPitch)&&
                device->TransitionBuffer(command,independentDepth,BufferState::HostRead)&&
                device->TransitionTexture(command,depth,TextureState::DepthAttachment);
        }
        recorded &= gpuHzb.RecordBuild(
            command, depth, captureHzbReadback, error);
    }
    if (command)
        device->EndCommandList(command);
    const std::uint64_t fence =
        recorded ? device->Submit(command) : 0u;
    check(recorded && fence != 0u,
          recorded ? "GPU HZB build submitted"
                   : error.c_str());
    check(fence != 0u && device->WaitForValue(fence),
          "GPU HZB proving fence completes");

    if (!captureHzbReadback) {
        std::cout << (api == Api::Direct3D ? "D3D12" : "Vulkan")
                  << " GPU HZB production-mode build fence completed at "
                  << width << 'x' << height << '\n';
        gpuHzb.Reset();
        device->Destroy(vertexBuffer);
        device->Destroy(depth);
        device->Destroy(color);
        device->Destroy(pipeline);
        device->Destroy(pixel);
        device->Destroy(vertex);
        device.reset();
        if (hwnd) DestroyWindow(hwnd);
        return failures ? EXIT_FAILURE : EXIT_SUCCESS;
    }

    std::vector<float> gpuDepths;
    check(gpuHzb.ReadbackPyramid(gpuDepths, error),
          error.empty() ? "GPU HZB pyramid readback succeeds"
                        : error.c_str());

    const std::uint64_t basePixels =
        static_cast<std::uint64_t>(width) * height;
    check(gpuDepths.size() >= basePixels,
          "GPU HZB readback contains full base level");

    std::vector<std::uint8_t> independent(std::size_t(independentPitch)*height);
    bool exactBase=independentDepth&&gpuDepths.size()>=basePixels&&
        device->ReadBuffer(independentDepth,0,independent.data(),independent.size());
    if(exactBase)for(std::uint32_t y=0;y<height;++y)
        exactBase &= std::memcmp(independent.data()+std::size_t(y)*independentPitch,
            gpuDepths.data()+std::size_t(y)*width,std::size_t(width)*4)==0;
    check(exactBase,"pyramid base equals independent raw D32 raster bytes on every row");
    if(independentDepth)device->Destroy(independentDepth);
    std::cout<<"HZB independent base bytes="<<basePixels*4<<" tight row="<<width*4
             <<" native pitch="<<independentPitch<<" exact="<<exactBase<<"\n";
    std::uint64_t written = 0u;
    std::uint64_t clear = 0u;
    if (gpuDepths.size() >= basePixels) {
        for (std::uint64_t i = 0; i < basePixels; ++i) {
            const float value = gpuDepths[static_cast<std::size_t>(i)];
            if (value < 0.999f) ++written;
            if (std::fabs(value - 1.0f) <= 1.0e-6f) ++clear;
        }
    }
    check(written > 0u && clear > 0u,
          "GPU HZB level zero preserves both raster depth and clear depth");

    black::mesh::BlackMeshHzbPyramid cpuReference;
    if (gpuDepths.size() >= basePixels) {
        const std::span<const float> base(
            gpuDepths.data(),
            static_cast<std::size_t>(basePixels));
        check(static_cast<bool>(
                  black::mesh::BuildBlackMeshHzbPyramid(
                      base, width, height,
                      cpuReference, error)),
              error.empty() ? "CPU HZB oracle builds from GPU level zero"
                            : error.c_str());
    }

    const auto& gpuLevels = gpuHzb.Levels();
    check(cpuReference.Valid() &&
          gpuLevels.size() == cpuReference.levels.size(),
          "GPU HZB level topology matches CPU oracle");
    bool levelLayoutMatches =
        gpuLevels.size() == cpuReference.levels.size();
    for (std::size_t i = 0;
         i < gpuLevels.size() &&
         i < cpuReference.levels.size(); ++i) {
        levelLayoutMatches &=
            gpuLevels[i].width == cpuReference.levels[i].width &&
            gpuLevels[i].height == cpuReference.levels[i].height &&
            gpuLevels[i].offset == cpuReference.levels[i].offset;
    }
    check(levelLayoutMatches,
          "GPU HZB odd-size level offsets/extents exactly match CPU oracle");

    bool exactPyramid =
        gpuDepths.size() == cpuReference.depths.size();
    if (exactPyramid && !gpuDepths.empty()) {
        exactPyramid =
            std::memcmp(
                gpuDepths.data(),
                cpuReference.depths.data(),
                gpuDepths.size() * sizeof(float)) == 0;
    }
    check(exactPyramid,
          "GPU forward-Z max pyramid is byte-exact with CPU HZB oracle");
    check(!gpuDepths.empty() &&
          std::fabs(gpuDepths.back() - 1.0f) <= 1.0e-6f,
          "GPU HZB conservative 1x1 root preserves clear-depth maximum");

    std::vector<black::mesh::BlackMeshHzbRect> queries;
    std::size_t writtenPixel = gpuDepths.size();
    std::size_t clearPixel = gpuDepths.size();
    if (gpuDepths.size() >= basePixels) {
        for (std::size_t i = 0;
             i < static_cast<std::size_t>(basePixels); ++i) {
            if (writtenPixel == gpuDepths.size() &&
                gpuDepths[i] < 0.999f)
                writtenPixel = i;
            if (clearPixel == gpuDepths.size() &&
                std::fabs(gpuDepths[i] - 1.0f) <= 1.0e-6f)
                clearPixel = i;
        }
    }
    check(writtenPixel != gpuDepths.size() &&
          clearPixel != gpuDepths.size(),
          "GPU HZB query fixture finds written and clear base texels");
    if (writtenPixel != gpuDepths.size() &&
        clearPixel != gpuDepths.size()) {
        const auto writtenX =
            static_cast<std::uint32_t>(writtenPixel % width);
        const auto writtenY =
            static_cast<std::uint32_t>(writtenPixel / width);
        const auto clearX =
            static_cast<std::uint32_t>(clearPixel % width);
        const auto clearY =
            static_cast<std::uint32_t>(clearPixel / width);

        queries.push_back({
            writtenX, writtenY,
            writtenX + 1u, writtenY + 1u,
            0.8f, 1.0e-5f});
        queries.push_back({
            clearX, clearY,
            clearX + 1u, clearY + 1u,
            0.8f, 1.0e-5f});
        queries.push_back({
            writtenX, writtenY,
            writtenX + 1u, writtenY + 1u,
            gpuDepths[writtenPixel], 0.0f});
        queries.push_back({
            0u, 0u, width, height,
            0.8f, 1.0e-5f});
        queries.push_back({
            0u, 0u, width + 1u, height,
            0.8f, 0.0f});

        // Select actual raster-covered elongated rectangles for which the
        // old enclosing square mip inherited a clear texel. Require useful
        // refinement in both orientations, then verify GPU verdict and mip.
        if(width>=64u && height>=64u) {
            for(bool vertical:{false,true}) {
                bool found=false;
                for(std::uint32_t length:{64u,32u,16u,8u}) {
                    const auto rw=vertical?1u:length,rh=vertical?length:1u;
                    if(rw>width||rh>height)continue;
                    for(std::uint32_t y=0;!found&&y<=height-rh;y+=(std::max)(1u,height/32u))
                        for(std::uint32_t x=0;!found&&x<=width-rw;x+=(std::max)(1u,width/32u)) {
                            const black::mesh::BlackMeshHzbRect strip{x,y,x+rw,y+rh,0.95f,1.0e-5f};
                            std::uint32_t chosen=0,legacy=0,footprint=length;
                            while(footprint>1u&&legacy+1u<cpuReference.levels.size()) {
                                footprint=(footprint+1u)/2u;++legacy;
                            }
                            if(black::mesh::TestBlackMeshHzbOcclusion(cpuReference,strip,&chosen)!=
                               black::mesh::BlackMeshHzbVisibility::occluded||chosen>=legacy)continue;
                            const auto& mip=cpuReference.levels[legacy];
                            float coarseMax=0.0f;
                            for(auto sy=y>>legacy;sy<=((strip.maxY-1u)>>legacy);++sy)
                                for(auto sx=x>>legacy;sx<=((strip.maxX-1u)>>legacy);++sx)
                                    coarseMax=(std::max)(coarseMax,cpuReference.depths[
                                        static_cast<std::size_t>(mip.offset+std::uint64_t(sy)*mip.width+sx)]);
                            if(coarseMax+strip.depthBias>=strip.nearestDepth) {
                                queries.push_back(strip);found=true;
                                std::cout<<"Refined "<<(vertical?"vertical":"horizontal")
                                         <<" raster strip "<<length<<"x1: legacy mip "<<legacy
                                         <<", bounded mip "<<chosen<<std::endl;
                            }
                        }
                    if(found)break;
                }
                check(found,vertical?"refined vertical raster strip eliminates coarse false-visible":
                                     "refined horizontal raster strip eliminates coarse false-visible");
            }
        }

        std::vector<black::mesh::BlackMeshGpuHzbQueryResult>
            expected(queries.size());
        std::uint32_t expectedOccluded = 0u;
        std::uint32_t expectedVisible = 0u;
        for (std::size_t i = 0; i < queries.size(); ++i) {
            expected[i].visibility =
                black::mesh::TestBlackMeshHzbOcclusion(
                    cpuReference, queries[i],
                    &expected[i].selectedLevel);
            if (expected[i].visibility ==
                black::mesh::BlackMeshHzbVisibility::occluded)
                ++expectedOccluded;
            else
                ++expectedVisible;
        }
        check(expectedOccluded > 0u && expectedVisible > 0u,
              "CPU HZB query oracle fixture covers visible and occluded outcomes");

        const CommandListHandle queryCommand =
            device->BeginCommandList();
        bool queryRecorded = static_cast<bool>(queryCommand);
        if (queryRecorded)
            queryRecorded = gpuHzb.RecordOcclusionQueries(
                queryCommand, queries, true, error);
        if (queryCommand)
            device->EndCommandList(queryCommand);
        const std::uint64_t queryFence =
            queryRecorded ? device->Submit(queryCommand) : 0u;
        check(queryRecorded && queryFence != 0u,
              queryRecorded ? "GPU HZB occlusion batch submitted"
                            : error.c_str());
        check(queryFence != 0u &&
              device->WaitForValue(queryFence),
              "GPU HZB occlusion proving fence completes");

        std::vector<black::mesh::BlackMeshGpuHzbQueryResult>
            actual;
        check(gpuHzb.ReadbackOcclusionResults(
                  static_cast<std::uint32_t>(queries.size()),
                  actual, error),
              error.empty()
                  ? "GPU HZB occlusion readback succeeds"
                  : error.c_str());
        bool queryParity = actual.size() == expected.size();
        for (std::size_t i = 0;
             queryParity && i < actual.size(); ++i) {
            queryParity &=
                actual[i].visibility == expected[i].visibility &&
                actual[i].selectedLevel ==
                    expected[i].selectedLevel;
        }
        check(queryParity,
              "GPU HZB visibility verdicts and mip choices exactly match BM-85 CPU oracle");
        if(queryParity)std::cout<<"PASS: HZB query parity "<<actual.size()
                                <<" exact visibility/mip results"<<std::endl;
    }

    std::cout
        << (api == Api::Direct3D ? "D3D12" : "Vulkan")
        << " GPU HZB: "
        << gpuLevels.size() << " levels, "
        << gpuDepths.size() << " floats, "
        << written << " raster-depth texels, "
        << clear << " clear texels\n";

    gpuHzb.Reset();
    device->Destroy(vertexBuffer);
    device->Destroy(depth);
    device->Destroy(color);
    device->Destroy(pipeline);
    device->Destroy(pixel);
    device->Destroy(vertex);
    device.reset();

    if (hwnd) DestroyWindow(hwnd);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
