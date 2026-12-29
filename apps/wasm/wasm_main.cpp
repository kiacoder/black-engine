// Black Engine — WASM host entry point (first-party, Article Zero).
//
// The Win32 wWinMain cannot compile to WASM, so this flat C ABI is the host
// contract between the browser harness and the engine. It owns the same
// Scene/Camera/Renderer stack as the native demo and renders through the
// browser backend of the RHI selected at build time:
//   - BLACK_RHI_WEBGL_ONLY  → WebGL 2.0  (backend #4)
//   - BLACK_RHI_WEBGPU_ONLY → WebGPU     (backend #5, first-party C ABI shim)
// No third-party runtime code.

#include "black_math.h"
#include "camera.h"
#include "mesh.h"
#include "renderer.h"
#include "wasm_host_contract.h"
#include "scene.h"

#if defined(BLACK_RHI_WEBGPU_ONLY)
#include "rhi/rhi_webgpu_abi.h"
#include "rhi/rhi_webgpu.h"
#else
#include <GLES3/gl3.h>
#include <emscripten/html5_webgl.h>
#if defined(BLACK_RHI_WEBGL1_ONLY)
#include "rhi/rhi_webgl1.h"
#else
#include "rhi/rhi_webgl.h"
#endif
#endif

#include <emscripten.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <memory>
#include <string>

namespace {

black::Scene gScene;
black::Camera gCamera;
std::unique_ptr<black::Renderer> gRenderer;
black::EntityHandle gMovableCube;
#if !defined(BLACK_RHI_WEBGPU_ONLY)
EMSCRIPTEN_WEBGL_CONTEXT_HANDLE gContext = 0;
#endif
std::uint32_t gWidth = 0;
std::uint32_t gHeight = 0;
std::uint32_t gFrames = 0;
bool gKeys[256]{};
char gStatus[256]{};
char gLastError[512]{};
#if defined(BLACK_RHI_WEBGPU_ONLY)
bool gReadbackRequested = false;
int gReadbackX = 0;
int gReadbackY = 0;
std::unique_ptr<black::rhi::IDevice> gQueueProbeDevice;
std::uint64_t gQueueProbeFence = 0;
int gQueueProbePipeline = 0;
int gQueueProbeFirstId=0,gQueueProbeLastId=0;
int gShaderProbeModule = 0;
std::unique_ptr<black::rhi::IDevice> gInstanceProbeDevice;
std::uint64_t gInstanceProbeFence=0;
int gInstanceProbePipeline=0,gInstanceProbeFirst=0,gInstanceProbeLast=0;
black::math::Mat4 gVerificationSavedWorld{};
bool gVerificationInstanceMoved=false;
#endif

constexpr const char* kBackendName =
#if defined(BLACK_RHI_WEBGPU_ONLY)
    "WebGPU";
#elif defined(BLACK_RHI_WEBGL1_ONLY)
    "WebGL 1.0";
#else
    "WebGL 2.0";
#endif

void UpdateProjection() {
    if (!gRenderer || !gHeight) return;
    constexpr float verticalFov = 1.0471975512f; // 60 degrees
    const float aspect = static_cast<float>(gWidth) / static_cast<float>(gHeight);
    black::math::Mat4 projection{};
    if (black::math::TryPerspectiveFovRH(verticalFov, aspect, 0.1f, 100.0f, projection))
        gRenderer->SetProjection(projection);
}

bool CreateSampleScene() {
    using Vertex = black::MeshVertex;
    constexpr Vertex cube[] = {
        {{-0.5f,-0.5f,-0.5f},{1.0f,0.15f,0.12f}}, {{0.5f,-0.5f,-0.5f},{1.0f,0.55f,0.12f}},
        {{0.5f,0.5f,-0.5f},{0.95f,0.9f,0.15f}}, {{-0.5f,0.5f,-0.5f},{0.2f,0.85f,0.25f}},
        {{-0.5f,-0.5f,0.5f},{0.1f,0.75f,0.95f}}, {{0.5f,-0.5f,0.5f},{0.25f,0.3f,1.0f}},
        {{0.5f,0.5f,0.5f},{0.75f,0.2f,0.95f}}, {{-0.5f,0.5f,0.5f},{1.0f,0.25f,0.65f}},
    };
    constexpr std::uint32_t indices[] = {0,1,2,0,2,3, 4,6,5,4,7,6, 0,4,5,0,5,1,
        3,2,6,3,6,7, 1,5,6,1,6,2, 0,3,7,0,7,4};
    auto mesh = std::make_shared<black::MeshData>();
    for (const auto& vertex : cube) mesh->vertices.push_back(vertex);
    for (const auto index : indices) mesh->indices.push_back(index);
    black::MeshInstance left{mesh};
    left.world.at(3, 0) = -0.8f;
    gMovableCube = gScene.Add(left);
    if (!gMovableCube) return false;
    black::MeshInstance right{mesh};
    right.world.at(3, 0) = 0.8f;
    right.world.at(3, 2) = -0.6f;
    return static_cast<bool>(gScene.Add(right));
}

} // namespace

extern "C" {

// Host contract (see tools/browser/harness.html / harness_webgpu.html):
//   BE_Init(w,h), BE_Frame(dt), BE_Resize(w,h), BE_Key(code,down),
//   BE_Look(dx,dy), BE_Status(), BE_ReadPixel(x,y), BE_BackendName(),
//   plus one backend-error hook (BE_GlError on WebGL, BE_DeviceError on
//   WebGPU). WebGPU builds additionally expose BE_WGPU_Startup (shim).

EMSCRIPTEN_KEEPALIVE int BE_Init(int width, int height) {
    // Validate the signed browser ABI before converting or creating a context.
    // Rejected calls do not replace the last valid renderer or its extent.
    if (!black::wasm::ValidInitialExtent(width,height)) {
        std::snprintf(gStatus, sizeof(gStatus), "invalid initial surface extent");
        return 0;
    }
    gWidth = static_cast<std::uint32_t>(width);
    gHeight = static_cast<std::uint32_t>(height);
#if defined(BLACK_RHI_WEBGPU_ONLY)
    // The harness awaits BE_WGPU_Startup() (adapter/device acquisition)
    // before calling here; this is the defensive path for early callers.
    if (BE_WGPU_Ready() != 1) {
        std::snprintf(gStatus, sizeof(gStatus), "WebGPU device not ready (%s)",
                      BE_WGPU_Ready() == 0 ? "startup pending" : "startup failed");
        return 0;
    }
    gRenderer = std::make_unique<black::Renderer>();
    if (!gRenderer->Initialize(nullptr, gWidth, gHeight, black::rhi::Api::WebGPU)) {
        std::snprintf(gStatus, sizeof(gStatus), "WebGPU init failed: %s [deviceErrors=%u]",
                      gRenderer->LastError().c_str(), BE_WGPU_DeviceErrorCount());
        return 0;
    }
#else
    // Create the exact requested WebGL version explicitly on both SDK
    // profiles. Preserve the drawing buffer for verification readback.
    EmscriptenWebGLContextAttributes attributes;
    emscripten_webgl_init_context_attributes(&attributes);
#if defined(BLACK_RHI_WEBGL1_ONLY)
    attributes.majorVersion = 1;
#else
    attributes.majorVersion = 2;
#endif
    attributes.minorVersion = 0;
    attributes.depth = true;
    attributes.stencil = false;
    attributes.antialias = false;
    attributes.preserveDrawingBuffer = true;
    gContext = emscripten_webgl_create_context("#be-canvas", &attributes);
    if (gContext <= 0) {
        std::snprintf(gStatus, sizeof(gStatus), "%s context creation failed", kBackendName);
        return 0;
    }
    if (emscripten_webgl_make_context_current(gContext) != EMSCRIPTEN_RESULT_SUCCESS) {
        std::snprintf(gStatus, sizeof(gStatus), "%s make-current failed", kBackendName);
        emscripten_webgl_destroy_context(gContext);
        gContext = 0;
        return 0;
    }
    gRenderer = std::make_unique<black::Renderer>();
    if (!gRenderer->Initialize(nullptr, gWidth, gHeight, black::rhi::Api::WebGL)) {
        std::snprintf(gStatus, sizeof(gStatus), "WebGL init failed: %s", gRenderer->LastError().c_str());
        return 0;
    }
#endif
    UpdateProjection();
    gRenderer->SetView(gCamera.View());
    if (!CreateSampleScene()) {
        std::snprintf(gStatus, sizeof(gStatus), "sample scene rejected");
        return 0;
    }
    std::snprintf(gStatus, sizeof(gStatus), "Black Engine [%s] | %ux%u | initializing", kBackendName, gWidth, gHeight);
    return 1;
}

EMSCRIPTEN_KEEPALIVE void BE_Resize(int width, int height) {
    if (width <= 0 || height <= 0 || !gRenderer) return;
    const auto nextWidth = static_cast<std::uint32_t>(width);
    const auto nextHeight = static_cast<std::uint32_t>(height);
    if (!gRenderer->Resize(nextWidth, nextHeight)) {
        std::snprintf(gStatus, sizeof(gStatus), "resize failed");
        return;
    }
    gWidth = nextWidth;
    gHeight = nextHeight;
    UpdateProjection();
}

EMSCRIPTEN_KEEPALIVE void BE_Key(int code, int down) {
    if (code >= 0 && code < 256) gKeys[code] = down != 0;
}

// Used by the isolated browser input regression to verify actual movement
// and zero drift after key release, independently of pixel rounding.
EMSCRIPTEN_KEEPALIVE float BE_CameraCoordinate(int axis) {
    switch (axis) {
    case 0: return gCamera.position.x;
    case 1: return gCamera.position.y;
    case 2: return gCamera.position.z;
    default: return 0.0f;
    }
}

EMSCRIPTEN_KEEPALIVE void BE_Look(int dx, int dy) {
    if (!gRenderer) return;
    gCamera.LookRaw(dx, dy);
    gRenderer->SetView(gCamera.View());
}

EMSCRIPTEN_KEEPALIVE void BE_Frame(double dtSeconds) {
    if (!gRenderer) return;
    float dt=0.f;
    if (!black::wasm::TryFrameSeconds(dtSeconds,dt)) {
        std::snprintf(gStatus, sizeof(gStatus), "invalid frame timestep");
        return;
    }
    const float strafe = static_cast<float>(gKeys['D']) - static_cast<float>(gKeys['A']);
    // Browser input uses Q for descend; retain the legacy flat-ABI
    // control action for programmatic callers without binding browser Ctrl.
    const float vertical = static_cast<float>(gKeys[' ']) -
                           static_cast<float>(gKeys['Q'] || gKeys[17]);
    const float forward = static_cast<float>(gKeys['W']) - static_cast<float>(gKeys['S']);
    if (strafe || vertical || forward) {
        gCamera.Move(strafe, vertical, forward, dt);
        gRenderer->SetView(gCamera.View());
    }
    const bool rendered = gRenderer->Render(gScene);
    if (!rendered) {
        std::snprintf(gStatus, sizeof(gStatus), "render failed");
        return;
    }
    ++gFrames;
    const auto diagnostics = gRenderer->Diagnostics();
    std::snprintf(gStatus, sizeof(gStatus), "Black Engine [%s] | %ux%u | %u frames rendered",
                  kBackendName, diagnostics.width, diagnostics.height, gFrames);
}

EMSCRIPTEN_KEEPALIVE const char* BE_Status() { return gStatus; }
EMSCRIPTEN_KEEPALIVE int BE_VerifyRendererInstancing() {
    if(!gRenderer)return -1;
    const auto diag=gRenderer->Diagnostics();
    // instancesSubmitted includes ordinary direct draws too. Only the
    // hardware instanced-draw counter distinguishes the non-instanced path.
    if(diag.instancedDrawCalls==0)return 0;
    return diag.instancesSubmitted>=2 ? 1 : -1;
}


// Last renderer failure diagnostic (errors are data). Empty when nothing has
// failed; populated by the renderer's own LastError contract.
EMSCRIPTEN_KEEPALIVE const char* BE_LastError() {
    if (gRenderer) {
        const std::string& error = gRenderer->LastError();
        if (!error.empty()) std::snprintf(gLastError, sizeof(gLastError), "%s", error.c_str());
    }
    return gLastError;
}

EMSCRIPTEN_KEEPALIVE const char* BE_BackendName() { return kBackendName; }

#if defined(BLACK_RHI_WEBGPU_ONLY)

// WebGPU verification hooks. Pixel readback is asynchronous (copyTextureToBuffer
// + mapAsync): the first BE_ReadPixel call starts the copy, subsequent calls
// poll — -1 = pending, -2 = failed, otherwise 0xRRGGBBAA.
EMSCRIPTEN_KEEPALIVE int BE_DeviceError() { return BE_WGPU_DeviceErrorCount(); }
EMSCRIPTEN_KEEPALIVE int BE_SetVerificationCapture(int enabled) {
    return BE_WGPU_SetVerificationCapture(enabled);
}
EMSCRIPTEN_KEEPALIVE int BE_VerificationSnapshotCopies() { return BE_WGPU_SnapshotCopies(); }


EMSCRIPTEN_KEEPALIVE double BE_ReadPixel(int x, int y) {
    if (!gReadbackRequested) {
        if (!BE_WGPU_RequestReadback(x, y)) return -2;
        gReadbackRequested = true;
        gReadbackX = x;
        gReadbackY = y;
        return -1;
    }
    if (x != gReadbackX || y != gReadbackY) return -2;
    const double value = BE_WGPU_ReadbackResult();
    if (value != -1) gReadbackRequested = false;
    return value;
}

// Browser regression hook: a real GPUShaderModule has no destroy method.
// Exercise the production retirement operation (including a repeated release)
// without disturbing the renderer-owned pipeline or creating another device.
EMSCRIPTEN_KEEPALIVE int BE_VerifyShaderRetirement() {
    constexpr char source[] =
        "@vertex fn main() -> @builtin(position) vec4<f32> {"
        " return vec4<f32>(0.0, 0.0, 0.0, 1.0); }";
    const int module = BE_WGPU_CreateShaderModule(
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(source)), sizeof(source) - 1);
    if (!module) return 0;
    BE_WGPU_DestroyShaderModule(module);
    BE_WGPU_DestroyShaderModule(module);
    return 1;
}

// Actual RHI Signal probe sharing the browser's queue, with a real vertex
// buffer upload/retirement. The polling owner lives until completion.
EMSCRIPTEN_KEEPALIVE int BE_VerifyQueueSignalStart() {
    if (!gRenderer || gQueueProbeDevice) return 0;
    const int priorResource=BE_WGPU_LastResourceId();
    if(priorResource<0||priorResource==2147483647)return 0;
    black::rhi::DeviceDesc desc{};
    std::string error;
    auto device = black::rhi::CreateWebGPUDevice(desc,error);
    if(!device)return 0;
    // Distinct non-canonical vertex/fragment modules and custom entry names.
    // The ordinary sample separately verifies real pixel drawing with the
    // preferred canvas format. This probe requires actual pipeline validation.
    constexpr char vertexSource[]=
        "@vertex fn probeVertex(@location(0) p: vec3<f32>) -> @builtin(position) vec4<f32>"
        "{return vec4<f32>(p,1.0);}";
    constexpr char fragmentSource[]=
        "@fragment fn probeFragment() -> @location(0) vec4<f32>"
        "{return vec4<f32>(0.25,0.5,0.75,1.0);}";
    const auto vs=device->CreateShader(black::rhi::ShaderStage::Vertex,vertexSource,sizeof(vertexSource)-1,"probeVertex","wgsl");
    const auto fs=device->CreateShader(black::rhi::ShaderStage::Pixel,fragmentSource,sizeof(fragmentSource)-1,"probeFragment","wgsl");
    if(!vs||!fs)return 0;
    black::rhi::PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=fs;
    pd.renderTargetFormats[0]=black::rhi::TextureFormat::RGBA8_Unorm;
    pd.depthFormat=black::rhi::TextureFormat::Depth32_Float;
    const auto pipeline=device->CreatePipeline(pd);
    if(!pipeline)return 0;
    const int pipelineId=BE_WGPU_LastPipelineId();
    if(pipelineId<=0)return 0;
    // Independent expected bytes: odd logical size, unaligned/overlapping
    // writes, aligned middle write and final-byte write across padded tail.
    const std::uint8_t initial[15]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14};
    const std::uint8_t first[5]={0xa1,0xa2,0xa3,0xa4,0xa5};
    const std::uint8_t overlap[4]={0xb4,0xb5,0xb6,0xb7};
    const std::uint8_t middle[4]={0xc8,0xc9,0xca,0xcb};
    const std::uint8_t tail=0xce;
    const std::uint8_t expected[16]={0,0xa1,0xa2,0xa3,0xb4,0xb5,0xb6,0xb7,
                                    0xc8,0xc9,0xca,0xcb,12,13,0xce,0};
    black::rhi::BufferDesc bufferDesc{};
    bufferDesc.sizeBytes=sizeof(initial);
    bufferDesc.usage=static_cast<std::uint16_t>(black::rhi::BufferUsage::Vertex) |
                     static_cast<std::uint16_t>(black::rhi::BufferUsage::CopySource);
    bufferDesc.residency=black::rhi::MemoryResidency::HostVisible;
    bufferDesc.persistentMap=true;
    bufferDesc.initialData=initial;
    const auto buffer=device->CreateBuffer(bufferDesc);
    const int bufferId=BE_WGPU_LastResourceId();
    if(!buffer||!device->SupportsBufferUpdates()||
       !device->UpdateBuffer(buffer,1,first,sizeof(first))||
       !device->UpdateBuffer(buffer,4,overlap,sizeof(overlap))||
       !device->UpdateBuffer(buffer,8,middle,sizeof(middle))||
       !device->UpdateBuffer(buffer,14,&tail,1)||
       device->UpdateBuffer(buffer,14,first,2)||
       !BE_WGPU_VerifyBufferUpdateStart(bufferId,
          static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(expected)),sizeof(expected)))
        return 0;
    const int before=BE_WGPU_SubmittedFrames();
    const auto fence=device->Signal();
    if(!fence||before<0||fence!=static_cast<std::uint64_t>(before)+1u){
        device->Destroy(buffer);return 0;
    }
    device->Destroy(buffer);
    gQueueProbeFirstId=priorResource+1;gQueueProbeLastId=BE_WGPU_LastResourceId();
    gQueueProbePipeline=pipelineId;gQueueProbeFence=fence;gQueueProbeDevice=std::move(device);
    return static_cast<int>(fence);
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyQueueSignalPoll() {
    if(!gQueueProbeDevice||!gQueueProbeFence||!gQueueProbePipeline)return -1;
    const int pipelineState=BE_WGPU_PipelineValidationState(gQueueProbePipeline);
    const int bufferState=BE_WGPU_VerifyBufferUpdatePoll();
    if(pipelineState<0||bufferState<0){gQueueProbeDevice.reset();gQueueProbeFence=0;gQueueProbePipeline=0;return -1;}
    if(pipelineState==0||bufferState==0||gQueueProbeDevice->CompletedValue()<gQueueProbeFence)return 0;
    if(!gQueueProbeDevice->WaitForValue(gQueueProbeFence))return -1;
    gQueueProbeDevice.reset();gQueueProbeFence=0;gQueueProbePipeline=0;return 1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyQueueSignalRetired() {
    if(gQueueProbeDevice||gQueueProbeFirstId<=0||gQueueProbeLastId<gQueueProbeFirstId)return -1;
    const int remaining=BE_WGPU_LiveResourcesInRange(gQueueProbeFirstId,gQueueProbeLastId);
    return remaining<0?-1:remaining==0?1:0;
}
// Render actual RHI native instancing on a bounded isolated texture on the
// existing WebGPU device. No second canvas/context, no normal snapshot change.
// Real standalone compute: two immutable dispatch snapshots, a GPU-written
// intermediate consumed by the next pass, and exact asynchronous readback.
static std::unique_ptr<black::rhi::IDevice> gStorageProbe;
static std::uint64_t gStorageProbeFence=0;
static int gStorageProbePipeline=0,gStorageProbeFirst=0,gStorageProbeLast=0;
static std::uint32_t gStorageExpected[20]{};
EMSCRIPTEN_KEEPALIVE int BE_VerifyStorageComputeStart() {
    using namespace black::rhi;
    if(!gRenderer||gStorageProbe)return 0;
    const int prior=BE_WGPU_LastResourceId();if(prior<0||prior==2147483647)return 0;
    DeviceDesc desc{};std::string error;auto d=CreateWebGPUDevice(desc,error);
    if(!d||!d->SupportsStorageComputeV1()||!d->SupportsComputeUniformTransferV1()||d->SupportsCompute())return 0;
    constexpr char wgsl[]=
        "@group(0) @binding(1) var<storage,read> src:array<u32>;"
        "@group(0) @binding(4) var<storage,read_write> dst:array<u32>;"
        "struct Params{scale:u32,bias:u32,pad:vec2<u32>,} @group(0) @binding(6) var<uniform> params:Params;"
        "@compute @workgroup_size(4) fn transform(@builtin(global_invocation_id) id:vec3<u32>){"
        "if(id.x<16u){dst[id.x]=src[id.x]*params.scale+params.bias;}}";
    auto shader=d->CreateShader(ShaderStage::Compute,wgsl,sizeof(wgsl)-1,"transform","wgsl");
    const ComputeStorageBindingDesc layout[]={{1,StorageBufferAccess::ReadOnly},{4,StorageBufferAccess::ReadWrite},{6,StorageBufferAccess::ReadOnly,false,true}};
    ComputePipelineDesc pd{shader,layout,3};
    auto pipeline=d->CreateComputePipeline(pd);
    const int pipelineId=BE_WGPU_LastPipelineId();
    if(!shader||!pipeline||pipelineId<=0)return 0;
    std::uint32_t input[16]{},transferInitial[20]{};
    for(std::uint32_t i=0;i<4;++i)gStorageExpected[i]=transferInitial[i]=0x12345678u+i;
    for(std::uint32_t i=0;i<16;++i){input[i]=i*123456789u;gStorageExpected[i+4]=(input[i]*3u+7u)*3u+7u;}
    BufferDesc bd{};bd.sizeBytes=sizeof(input);bd.initialData=input;
    bd.usage=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly);
    auto src=d->CreateBuffer(bd);
    bd.initialData=nullptr;bd.usage=static_cast<std::uint16_t>(BufferUsage::Storage);
    auto scratch=d->CreateBuffer(bd);
    bd.usage|=static_cast<std::uint16_t>(BufferUsage::CopySource);
    auto dst=d->CreateBuffer(bd);
    bd.sizeBytes=sizeof(transferInitial);bd.initialData=transferInitial;
    bd.usage=static_cast<std::uint16_t>(BufferUsage::CopySource)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    auto transfer=d->CreateBuffer(bd);
    const std::uint32_t params[4]={3,7,0,0};
    bd.sizeBytes=sizeof(params);bd.initialData=params;bd.residency=MemoryResidency::HostVisible;bd.persistentMap=true;
    bd.usage=static_cast<std::uint16_t>(BufferUsage::Uniform)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    auto uniform=d->CreateBuffer(bd);
    if(!src||!scratch||!dst||!transfer||!uniform)return 0;
    auto cmd=d->BeginCommandList();
    if(!cmd||!d->BindComputePipeline(cmd,pipeline)||
       d->BindStorageBuffer(cmd,4,src,0,64)||d->BindStorageBuffer(cmd,1,src,4,60)||
       !d->BindStorageBuffer(cmd,1,src,0,64)||!d->BindStorageBuffer(cmd,4,scratch,0,64)||
       d->BindStorageBuffer(cmd,6,src,0,64)||d->BindComputeUniformBuffer(cmd,6,src)||
       !d->BindComputeUniformBuffer(cmd,6,uniform)||!d->Dispatch(cmd,4,1,1)||d->BindStorageBuffer(cmd,1,scratch,0,64)||
       !d->BindComputePipeline(cmd,pipeline)||!d->BindStorageBuffer(cmd,1,scratch,0,64)||
       !d->BindStorageBuffer(cmd,4,dst,0,64)||!d->BindComputeUniformBuffer(cmd,6,uniform)||!d->Dispatch(cmd,4,1,1)||
       d->CopyBuffer(cmd,dst,0,transfer,16,64)||d->TransitionBuffer(cmd,uniform,BufferState::CopyDestination)||
       !d->TransitionBuffer(cmd,dst,BufferState::CopySource)||!d->TransitionBuffer(cmd,transfer,BufferState::CopyDestination)||
       d->CopyBuffer(cmd,dst,2,transfer,16,60)||!d->CopyBuffer(cmd,dst,0,transfer,16,64)||
       d->BeginBufferReadbackV1(transfer,0,80))return 0;
    d->EndCommandList(cmd);const auto fence=d->Submit(cmd);
    std::uint32_t notReady[20]{};
    if(!fence||d->BeginBufferReadbackV1(transfer,4,80)||!d->BeginBufferReadbackV1(transfer,0,80)||
       d->BeginBufferReadbackV1(transfer,0,80)||d->PollBufferReadbackV1(notReady,76)!=-2||
       d->PollBufferReadbackV1(notReady,80)!=0)return 0;
    const int after=BE_WGPU_SubmittedFrames();
    // Reject stale resource and alias without changing the queue ordinal.
    d->Destroy(src);cmd=d->BeginCommandList();
    if(!cmd||!d->BindComputePipeline(cmd,pipeline)||d->BindStorageBuffer(cmd,1,src,0,64)||
       !d->BindStorageBuffer(cmd,1,scratch,0,64)||!d->BindStorageBuffer(cmd,4,scratch,0,64)||
       !d->BindComputeUniformBuffer(cmd,6,uniform)||d->Dispatch(cmd,4,1,1)||!d->AbortCommandList(cmd)||BE_WGPU_SubmittedFrames()!=after)return 0;
    gStorageProbeFirst=prior+1;gStorageProbeLast=BE_WGPU_LastResourceId();
    gStorageProbePipeline=pipelineId;gStorageProbeFence=fence;gStorageProbe=std::move(d);return 1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyStorageComputePoll() {
    if(!gStorageProbe)return -1;
    const int pipeline=BE_WGPU_PipelineValidationState(gStorageProbePipeline);
    if(pipeline<0){gStorageProbe.reset();return -1;}
    if(!pipeline||gStorageProbe->CompletedValue()<gStorageProbeFence)return 0;
    std::uint32_t actual[20]{};
    const int read=gStorageProbe->PollBufferReadbackV1(actual,sizeof(actual));
    if(read==0)return 0;
    bool same=read==1;
    for(std::size_t i=0;i<20&&same;++i)same=actual[i]==gStorageExpected[i];
    gStorageProbe.reset();return same?1:-1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyStorageComputeRetired() {
    if(gStorageProbe||gStorageProbeFirst<=0||gStorageProbeLast<gStorageProbeFirst)return -1;
    const int live=BE_WGPU_LiveResourcesInRange(gStorageProbeFirst,gStorageProbeLast);
    return live<0?-1:live==0?1:0;
}
// Actual sampled 2D fixture: odd-width pitched upload, independent mip 1,
// linear and SRGB views, samplerless textureLoad and asynchronous GPU bytes.
static std::unique_ptr<black::rhi::IDevice> gSampledProbe;
static std::uint64_t gSampledFence=0;
static int gSampledPipeline=0,gSampledFirst=0,gSampledLast=0;
static std::uint32_t gSampledExpected[14]{};
EMSCRIPTEN_KEEPALIVE int BE_VerifySampledComputeStart() {
    using namespace black::rhi;
    if(!gRenderer||gSampledProbe)return 0;
    const int prior=BE_WGPU_LastResourceId();if(prior<0||prior==2147483647)return 0;
    DeviceDesc dd{};std::string error;auto d=CreateWebGPUDevice(dd,error);
    if(!d||!d->SupportsSampledComputeTextureUploadV1()||d->SupportsComputeSampledTexture2D())return 0;
    constexpr char code[]=
        "@group(0) @binding(0) var linearTex:texture_2d<f32>;"
        "@group(0) @binding(3) var srgbTex:texture_2d<f32>;"
        "@group(0) @binding(5) var<storage,read_write> output:array<u32>;"
        "@compute @workgroup_size(1) fn sampleTex(@builtin(global_invocation_id) id:vec3<u32>){"
        "if(id.x<7u){var xy=vec2<i32>(i32(id.x%3u),i32(id.x/3u));var level=0;"
        "if(id.x==6u){xy=vec2<i32>(0,0);level=1;}"
        "output[id.x]=pack4x8unorm(textureLoad(linearTex,xy,level));"
        "output[id.x+7u]=pack4x8unorm(textureLoad(srgbTex,xy,level));}}";
    auto shader=d->CreateShader(ShaderStage::Compute,code,sizeof(code)-1,"sampleTex","wgsl");
    const ComputeStorageBindingDesc layout[]={{0,StorageBufferAccess::ReadOnly,true,false},
        {3,StorageBufferAccess::ReadOnly,true,false},{5,StorageBufferAccess::ReadWrite}};
    auto pipeline=d->CreateComputePipeline({shader,layout,3});const int pipelineId=BE_WGPU_LastPipelineId();
    TextureDesc td{};td.width=3;td.height=2;td.mipLevels=2;td.format=TextureFormat::RGBA8_Unorm;
    td.usage=static_cast<std::uint16_t>(TextureUsage::Sampled)|static_cast<std::uint16_t>(TextureUsage::CopyDestination);
    auto linear=d->CreateTexture(td);td.format=TextureFormat::RGBA8_SRGB;auto srgb=d->CreateTexture(td);
    const std::uint8_t pixels[7][4]={{0,128,255,255},{64,192,32,17},{255,0,128,238},
      {16,255,0,128},{128,32,192,64},{192,64,16,0},{32,128,64,255}};
    std::uint8_t upload[768];std::fill_n(upload,sizeof(upload),0xe7);
    for(std::uint32_t i=0;i<7;++i){
        std::uint32_t linearValue=0,srgbValue=0;
        for(std::uint32_t c=0;c<4;++c){
            const auto v=pixels[i][c];upload[(i/3u)*256u+(i%3u)*4u+c]=v;
            const double n=static_cast<double>(v)/255.0;
            const double converted=c==3?n:n<=0.04045?n/12.92:std::pow((n+0.055)/1.055,2.4);
            linearValue|=static_cast<std::uint32_t>(v)<<(c*8u);
            srgbValue|=static_cast<std::uint32_t>(std::lround(converted*255.0))<<(c*8u);
        }
        gSampledExpected[i]=linearValue;gSampledExpected[i+7]=srgbValue;
    }
    BufferDesc bd{};bd.sizeBytes=sizeof(upload);bd.initialData=upload;bd.residency=MemoryResidency::HostVisible;
    bd.usage=static_cast<std::uint16_t>(BufferUsage::CopySource);auto source=d->CreateBuffer(bd);
    bd.sizeBytes=sizeof(gSampledExpected);bd.initialData=nullptr;bd.residency=MemoryResidency::DeviceLocal;
    bd.usage=static_cast<std::uint16_t>(BufferUsage::Storage)|static_cast<std::uint16_t>(BufferUsage::CopySource);
    auto output=d->CreateBuffer(bd);
    if(!shader||!pipeline||!linear||!srgb||!source||!output)return 0;
    auto cmd=d->BeginCommandList();
    if(!cmd||d->CopyBufferToTexture2DMipV1(cmd,source,0,256,linear,0)||
       !d->TransitionBuffer(cmd,source,BufferState::CopySource)||
       !d->TransitionTexture(cmd,linear,TextureState::CopyDestination)||
       !d->TransitionTexture(cmd,srgb,TextureState::CopyDestination)||
       d->CopyBufferToTexture2DMipV1(cmd,source,4,256,linear,0)||
       d->CopyBufferToTexture2DMipV1(cmd,source,0,128,linear,0)||
       d->CopyBufferToTexture2DMipV1(cmd,source,0,256,linear,2)||
       !d->CopyBufferToTexture2DMipV1(cmd,source,0,256,linear,0)||
       !d->CopyBufferToTexture2DMipV1(cmd,source,512,256,linear,1)||
       !d->CopyBufferToTexture2DMipV1(cmd,source,0,256,srgb,0)||
       !d->CopyBufferToTexture2DMipV1(cmd,source,512,256,srgb,1)||
       !d->BindComputePipeline(cmd,pipeline)||d->BindComputeSampledTexture2D(cmd,0,linear)||
       !d->TransitionTexture(cmd,linear,TextureState::ShaderRead)||!d->TransitionTexture(cmd,srgb,TextureState::ShaderRead)||
       !d->BindComputeSampledTexture2D(cmd,0,linear)||!d->BindComputeSampledTexture2D(cmd,3,srgb)||
       !d->BindStorageBuffer(cmd,5,output,0,sizeof(gSampledExpected))||!d->Dispatch(cmd,7,1,1))return 0;
    // Destroy immediately after recording; WebGPU must keep both textures alive
    // through the mixed upload/compute submission and queue-tail retirement.
    d->Destroy(linear);d->Destroy(srgb);d->Destroy(source);
    d->EndCommandList(cmd);const auto fence=d->Submit(cmd);
    if(!fence||!d->BeginBufferReadbackV1(output,0,sizeof(gSampledExpected)))return 0;
    gSampledFirst=prior+1;gSampledLast=BE_WGPU_LastResourceId();gSampledFence=fence;gSampledPipeline=pipelineId;
    gSampledProbe=std::move(d);return 1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifySampledComputePoll() {
    if(!gSampledProbe)return -1;
    const int pipeline=BE_WGPU_PipelineValidationState(gSampledPipeline);
    if(pipeline<0){gSampledProbe.reset();return -1;}
    if(!pipeline||gSampledProbe->CompletedValue()<gSampledFence)return 0;
    std::uint32_t actual[14]{};
    const int bytes=gSampledProbe->PollBufferReadbackV1(actual,sizeof(actual));
    if(bytes==0)return 0;
    bool same=bytes==1;for(std::uint32_t i=0;i<14&&same;++i)same=actual[i]==gSampledExpected[i];
    gSampledProbe.reset();return same?1:-1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifySampledComputeRetired() {
    if(gSampledProbe||gSampledFirst<=0||gSampledLast<gSampledFirst)return -1;
    const int live=BE_WGPU_LiveResourcesInRange(gSampledFirst,gSampledLast);return live<0?-1:live==0?1:0;
}
// Actual ordinary textured preview: four independent UV-stream draws use
// alternating RGBA8 and SRGB textures, linear filtering and explicit mip 1.
static std::unique_ptr<black::rhi::IDevice> gTexturedProbe;
static std::uint64_t gTexturedFence=0;
static int gTexturedFirst=0,gTexturedLast=0,gTexturedPipeline=0;
EMSCRIPTEN_KEEPALIVE int BE_VerifyTexturedPreviewStart() {
    using namespace black::rhi;
    if(!gRenderer||gTexturedProbe)return 0;
    const int prior=BE_WGPU_LastResourceId();if(prior<0||prior==2147483647)return 0;
    DeviceDesc dd{};dd.surfaceWidth=dd.surfaceHeight=64;
    std::string error;auto d=CreateWebGPUInstanceProbeDevice(dd,error);
    if(!d||!d->SupportsSampledColorPreviewV1())return 0;
    auto swap=d->CreateSwapChain(dd);
    constexpr char vs[]=
        "@group(0) @binding(0) var<uniform> wvp:mat4x4<f32>;"
        "struct Out{@builtin(position) pos:vec4<f32>,@location(0) uv:vec2<f32>,@location(1) level:f32,}"
        "@vertex fn vert(@location(0) p:vec3<f32>,@location(1) c:vec3<f32>,@location(6) uv:vec2<f32>)->Out{"
        "var o:Out;o.pos=wvp*vec4<f32>(p,1.0);o.uv=uv;o.level=c.x;return o;}";
    constexpr char fs[]=
        "@group(1) @binding(0) var img:texture_2d<f32>;@group(1) @binding(1) var linearSampler:sampler;"
        "@fragment fn frag(@location(0) uv:vec2<f32>,@location(1) level:f32)->@location(0) vec4<f32>{"
        "return textureSampleLevel(img,linearSampler,uv,level);}";
    PipelineDesc pd{};pd.vertexShader=d->CreateShader(ShaderStage::Vertex,vs,sizeof(vs)-1,"vert","wgsl");
    pd.pixelShader=d->CreateShader(ShaderStage::Pixel,fs,sizeof(fs)-1,"frag","wgsl");
    pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;
    pd.texcoordStreamV1=true;pd.sampledColorTextureV1=true;
    auto pipeline=d->CreatePipeline(pd);const int pipelineId=BE_WGPU_LastPipelineId();
    TextureDesc td{};td.width=td.height=64;td.format=TextureFormat::Depth32_Float;td.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    auto depth=d->CreateTexture(td);
    td.width=td.height=2;td.mipLevels=2;td.format=TextureFormat::RGBA8_Unorm;
    td.usage=static_cast<std::uint16_t>(TextureUsage::Sampled)|static_cast<std::uint16_t>(TextureUsage::CopyDestination);
    auto linear=d->CreateTexture(td);td.format=TextureFormat::RGBA8_SRGB;auto srgb=d->CreateTexture(td);
    std::uint8_t upload[2048];std::fill_n(upload,sizeof(upload),0xe7);
    const std::uint8_t linearPixels[4][4]={{252,0,0,255},{0,252,0,255},{0,0,252,255},{252,252,252,255}};
    const std::uint8_t srgbBase[4]={128,64,255,255},srgbMip[4]={255,0,128,255};
    for(std::size_t i=0;i<4;++i)for(std::size_t c=0;c<4;++c){
        upload[(i/2)*256+(i%2)*4+c]=linearPixels[i][c];
        upload[1024+(i/2)*256+(i%2)*4+c]=srgbBase[c];
    }
    for(std::size_t c=0;c<4;++c){upload[512+c]=linearPixels[0][c];upload[1536+c]=srgbMip[c];}
    BufferDesc bd{};bd.sizeBytes=sizeof(upload);bd.initialData=upload;bd.residency=MemoryResidency::HostVisible;
    bd.usage=static_cast<std::uint16_t>(BufferUsage::CopySource);auto source=d->CreateBuffer(bd);
    bd.residency=MemoryResidency::DeviceLocal;bd.usage=static_cast<std::uint16_t>(BufferUsage::Index);
    const std::uint32_t indexes[3]={0,1,2};bd.sizeBytes=sizeof(indexes);bd.initialData=indexes;auto index=d->CreateBuffer(bd);
    const float xs[4]={-.70f,-.23f,.23f,.70f};
    const float uv[4][2]={{.25f,.25f},{.25f,.25f},{.5f,.5f},{.25f,.25f}};
    BufferHandle vertex[4]{},texcoord[4]{};
    for(std::uint32_t i=0;i<4;++i){
        const float level=i==3?1.f:0.f;
        const float vertices[3][6]={{xs[i]-.16f,-.2f,0,level,0,0},{xs[i]+.16f,-.2f,0,level,0,0},{xs[i],.2f,0,level,0,0}};
        const float uvs[3][2]={{uv[i][0],uv[i][1]},{uv[i][0],uv[i][1]},{uv[i][0],uv[i][1]}};
        bd.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);bd.sizeBytes=sizeof(vertices);bd.initialData=vertices;
        vertex[i]=d->CreateBuffer(bd);bd.sizeBytes=sizeof(uvs);bd.initialData=uvs;texcoord[i]=d->CreateBuffer(bd);
        if(!vertex[i]||!texcoord[i])return 0;
    }
    if(!swap||!pipeline||!depth||!linear||!srgb||!source||!index)return 0;
    auto cmd=d->BeginCommandList();
    const float clear[4]={0,0,0,1},identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    if(!cmd||!d->TransitionBuffer(cmd,source,BufferState::CopySource)||
       !d->TransitionTexture(cmd,linear,TextureState::CopyDestination)||!d->TransitionTexture(cmd,srgb,TextureState::CopyDestination)||
       !d->CopyBufferToTexture2DMipV1(cmd,source,0,256,linear,0)||!d->CopyBufferToTexture2DMipV1(cmd,source,512,256,linear,1)||
       !d->CopyBufferToTexture2DMipV1(cmd,source,1024,256,srgb,0)||!d->CopyBufferToTexture2DMipV1(cmd,source,1536,256,srgb,1)||
       !d->TransitionTexture(cmd,linear,TextureState::ShaderRead)||!d->TransitionTexture(cmd,srgb,TextureState::ShaderRead)||
       !d->BeginRenderPass(cmd,swap,depth,clear))return 0;
    d->SetPipeline(cmd,pipeline);d->SetPushConstants(cmd,identity,sizeof(identity));d->BindIndexBuffer(cmd,index);
    if(d->BindTexcoordBufferV1(cmd,texcoord[0],12)||d->BindSampledColorTextureV1(cmd,depth))return 0;
    for(std::uint32_t i=0;i<4;++i){
        d->BindVertexBuffer(cmd,vertex[i],24);
        if(!d->BindTexcoordBufferV1(cmd,texcoord[i],8)||!d->BindSampledColorTextureV1(cmd,i%2?srgb:linear))return 0;
        d->DrawIndexed(cmd,3);
    }
    d->Destroy(linear);d->Destroy(srgb);d->Destroy(source);
    d->EndRenderPass(cmd);d->EndCommandList(cmd);const auto fence=d->Submit(cmd);
    const std::uint8_t expected[4][4]={{252,0,0,255},{55,13,255,255},{126,126,126,255},{255,0,55,255}};
    if(!fence||!BE_WGPU_VerifyTexturedPixelsStart(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(expected)),sizeof(expected)))return 0;
    gTexturedFirst=prior+1;gTexturedLast=BE_WGPU_LastResourceId();gTexturedFence=fence;gTexturedPipeline=pipelineId;
    gTexturedProbe=std::move(d);return 1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyTexturedPreviewPoll() {
    if(!gTexturedProbe)return -1;
    const int pipeline=BE_WGPU_PipelineValidationState(gTexturedPipeline),pixels=BE_WGPU_VerifyInstancePixelsPoll();
    if(pipeline<0||pixels<0){gTexturedProbe.reset();return -1;}
    if(!pipeline||!pixels||gTexturedProbe->CompletedValue()<gTexturedFence)return 0;
    gTexturedProbe.reset();return 1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyTexturedPreviewRetired() {
    if(gTexturedProbe||gTexturedFirst<=0||gTexturedLast<gTexturedFirst)return -1;
    const int live=BE_WGPU_LiveResourcesInRange(gTexturedFirst,gTexturedLast),surface=BE_WGPU_InstanceProbeSurfaceRetired();
    return live<0||surface<0?-1:live==0&&surface==1?1:0;
}
// GPU generates a nonzero-offset dispatch record, then that indirect dispatch
// generates four indexed draw records. A single mixed compute/render encoder
// consumes them without a host readback or blocking wait.
static std::unique_ptr<black::rhi::IDevice> gIndirectProbe;
static std::uint64_t gIndirectFence=0;
static int gIndirectFirst=0,gIndirectLast=0,gIndirectPipelines[3]{};
EMSCRIPTEN_KEEPALIVE int BE_VerifyIndirectComputeDrawStart() {
    using namespace black::rhi;
    if(!gRenderer||gIndirectProbe)return 0;
    const int prior=BE_WGPU_LastResourceId();if(prior<0||prior==2147483647)return 0;
    DeviceDesc desc{};desc.surfaceWidth=desc.surfaceHeight=64;
    std::string error;auto d=CreateWebGPUInstanceProbeDevice(desc,error);
    if(!d||!d->SupportsStorageComputeIndirectV1()||d->SupportsIndirectDispatch()||d->SupportsIndirectDraw())return 0;
    auto swap=d->CreateSwapChain(desc);
    constexpr char dimsCode[]="@group(0) @binding(1) var<storage,read_write> a:array<u32>;"
        "@compute @workgroup_size(1) fn dims(){a[1]=4u;a[2]=1u;a[3]=1u;}";
    constexpr char drawCode[]="@group(0) @binding(1) var<storage,read_write> a:array<u32>;"
        "@compute @workgroup_size(1) fn commands(@builtin(global_invocation_id) id:vec3<u32>){"
        "if(id.x<4u){let b=1u+id.x*5u;a[b]=3u;a[b+1u]=select(1u,0u,id.x==0u);"
        "a[b+2u]=id.x*3u;a[b+3u]=0u;a[b+4u]=0u;}}";
    constexpr char vsText[]="@vertex fn vert(@location(0) p:vec3<f32>,@location(1) c:vec3<f32>)->@builtin(position) vec4<f32>{return vec4<f32>(p,1.0);}";
    constexpr char fsText[]="@fragment fn frag()->@location(0) vec4<f32>{return vec4<f32>(0,1,0,1);}";
    const ComputeStorageBindingDesc binding{1,StorageBufferAccess::ReadWrite};
    auto ds=d->CreateShader(ShaderStage::Compute,dimsCode,sizeof(dimsCode)-1,"dims","wgsl");
    auto cs=d->CreateShader(ShaderStage::Compute,drawCode,sizeof(drawCode)-1,"commands","wgsl");
    auto dimsPipe=d->CreateComputePipeline({ds,&binding,1});const int dimsId=BE_WGPU_LastPipelineId();
    auto commandPipe=d->CreateComputePipeline({cs,&binding,1});const int commandId=BE_WGPU_LastPipelineId();
    PipelineDesc pd{};pd.vertexShader=d->CreateShader(ShaderStage::Vertex,vsText,sizeof(vsText)-1,"vert","wgsl");
    pd.pixelShader=d->CreateShader(ShaderStage::Pixel,fsText,sizeof(fsText)-1,"frag","wgsl");
    pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;
    auto graphics=d->CreatePipeline(pd);const int graphicsId=BE_WGPU_LastPipelineId();
    TextureDesc td{};td.width=td.height=64;td.format=TextureFormat::Depth32_Float;
    td.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);auto depth=d->CreateTexture(td);
    BufferDesc bd{};bd.sizeBytes=16;
    bd.usage=static_cast<std::uint16_t>(BufferUsage::Storage)|static_cast<std::uint16_t>(BufferUsage::IndirectArgs);
    auto dims=d->CreateBuffer(bd);
    bd.sizeBytes=84;auto args=d->CreateBuffer(bd);
    const float xs[4]={-.70f,-.23f,.23f,.70f};
    float vertices[12][6]{};std::uint32_t indexes[12]{};
    for(std::uint32_t i=0;i<4;++i){
        vertices[i*3][0]=xs[i]-.16f;vertices[i*3][1]=-.2f;
        vertices[i*3+1][0]=xs[i]+.16f;vertices[i*3+1][1]=-.2f;
        vertices[i*3+2][0]=xs[i];vertices[i*3+2][1]=.2f;
        for(std::uint32_t j=0;j<3;++j)indexes[i*3+j]=i*3+j;
    }
    bd.sizeBytes=sizeof(vertices);bd.initialData=vertices;bd.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    auto vertex=d->CreateBuffer(bd);
    bd.sizeBytes=sizeof(indexes);bd.initialData=indexes;bd.usage=static_cast<std::uint16_t>(BufferUsage::Index);
    auto index=d->CreateBuffer(bd);
    if(!swap||!dimsPipe||!commandPipe||!graphics||!depth||!dims||!args||!vertex||!index)return 0;
    auto cmd=d->BeginCommandList();
    const float clear[4]={0,0,0,1},identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    if(!cmd||!d->BindComputePipeline(cmd,dimsPipe)||!d->BindStorageBuffer(cmd,1,dims,0,16)||
       !d->Dispatch(cmd,1,1,1)||!d->BindComputePipeline(cmd,commandPipe)||!d->BindStorageBuffer(cmd,1,args,0,84)||
       d->DispatchIndirect(cmd,dims,4)||!d->TransitionBuffer(cmd,dims,BufferState::IndirectArgument)||
       d->DispatchIndirect(cmd,dims,2)||d->DispatchIndirect(cmd,dims,8)||
       !d->DispatchIndirect(cmd,dims,4)||!d->TransitionBuffer(cmd,args,BufferState::IndirectArgument)||
       !d->BeginRenderPass(cmd,swap,depth,clear))return 0;
    d->SetPipeline(cmd,graphics);d->SetPushConstants(cmd,identity,sizeof(identity));
    d->BindVertexBuffer(cmd,vertex,24);d->BindIndexBuffer(cmd,index);
    if(d->DrawIndexedIndirect(cmd,args,2,4,20)||d->DrawIndexedIndirect(cmd,args,4,5,20)||
       d->DrawIndexedIndirect(cmd,args,4,4,24)||!d->DrawIndexedIndirect(cmd,args,4,4,20))return 0;
    d->EndRenderPass(cmd);d->EndCommandList(cmd);const auto fence=d->Submit(cmd);
    if(!fence||!BE_WGPU_VerifyIndirectPixelsStart())return 0;
    gIndirectFirst=prior+1;gIndirectLast=BE_WGPU_LastResourceId();gIndirectFence=fence;
    gIndirectPipelines[0]=dimsId;gIndirectPipelines[1]=commandId;gIndirectPipelines[2]=graphicsId;
    gIndirectProbe=std::move(d);return 1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyIndirectComputeDrawPoll() {
    if(!gIndirectProbe)return -1;
    const int pixels=BE_WGPU_VerifyInstancePixelsPoll();
    if(pixels<0){gIndirectProbe.reset();return -1;}
    for(int id:gIndirectPipelines){
        const int state=BE_WGPU_PipelineValidationState(id);
        if(state<0){gIndirectProbe.reset();return -1;}
        if(!state)return 0;
    }
    if(!pixels||gIndirectProbe->CompletedValue()<gIndirectFence)return 0;
    gIndirectProbe.reset();return 1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyIndirectComputeDrawRetired() {
    if(gIndirectProbe||gIndirectFirst<=0||gIndirectLast<gIndirectFirst)return -1;
    const int live=BE_WGPU_LiveResourcesInRange(gIndirectFirst,gIndirectLast),surface=BE_WGPU_InstanceProbeSurfaceRetired();
    return live<0||surface<0?-1:live==0&&surface==1?1:0;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyInstanceStreamStart() {
    using namespace black::rhi;
    if(!gRenderer||gInstanceProbeDevice)return 0;
    const int prior=BE_WGPU_LastResourceId();if(prior<0||prior==2147483647)return 0;
    DeviceDesc desc{};desc.surfaceWidth=desc.surfaceHeight=64;
    std::string error;auto d=CreateWebGPUInstanceProbeDevice(desc,error);
    if(!d||!d->SupportsInstanceStream()||d->SupportsCompletionWait()||
       !d->SupportsQueueOrderedInstanceUpdateV1())return 0;
    auto swap=d->CreateSwapChain(desc);
    constexpr char vsText[]=
        "struct Out{@builtin(position) pos:vec4<f32>,@location(0) color:vec3<f32>,} "
        "@vertex fn VSInst(@location(0) p:vec3<f32>,@location(1) c:vec3<f32>,"
        "@location(2) a:vec4<f32>,@location(3) b:vec4<f32>,@location(4) e:vec4<f32>,@location(5) f:vec4<f32>)->Out{"
        "var o:Out;o.pos=mat4x4<f32>(a,b,e,f)*vec4<f32>(p,1.0);o.color=c;return o;}";
    constexpr char fsText[]=
        "@fragment fn FSInst(@location(0) c:vec3<f32>)->@location(0) vec4<f32>{return vec4<f32>(c,1.0);}";
    auto vs=d->CreateShader(ShaderStage::Vertex,vsText,sizeof(vsText)-1,"VSInst","wgsl");
    auto fs=d->CreateShader(ShaderStage::Pixel,fsText,sizeof(fsText)-1,"FSInst","wgsl");
    PipelineDesc pd{};pd.vertexShader=vs;pd.pixelShader=fs;
    pd.renderTargetFormats[0]=TextureFormat::RGBA8_Unorm;pd.depthFormat=TextureFormat::Depth32_Float;
    auto pipeline=d->CreateInstancePipelineV1(pd);
    const int pipelineId=BE_WGPU_LastPipelineId();
    TextureDesc td{};td.width=td.height=64;td.format=TextureFormat::Depth32_Float;
    td.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    auto depth=d->CreateTexture(td);
    const float vertices[3][6]={{-.8f,-.8f,0,0,1,0},{.8f,-.8f,0,0,1,0},{0,.8f,0,0,1,0}};
    const std::uint32_t indexes[3]={0,1,2};
    const float xs[4]={-.70f,-.23f,.23f,.70f};
    float matrices[4][16]{};
    for(std::size_t i=0;i<4;++i){
        matrices[i][0]=matrices[i][5]=.24f;matrices[i][10]=matrices[i][15]=1.f;matrices[i][12]=xs[i];
    }
    // Initially record 1 is at record 0's location. A second queued frame
    // must observe its new matrix without any host wait for the first frame.
    matrices[1][12]=xs[0];
    BufferDesc bd{};bd.sizeBytes=sizeof(vertices);bd.initialData=vertices;
    bd.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    auto vertex=d->CreateBuffer(bd);
    bd.sizeBytes=sizeof(indexes);bd.initialData=indexes;bd.usage=static_cast<std::uint16_t>(BufferUsage::Index);
    auto index=d->CreateBuffer(bd);
    bd.sizeBytes=sizeof(matrices);bd.initialData=matrices;bd.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    bd.residency=MemoryResidency::HostVisible;bd.persistentMap=true;
    auto instance=d->CreateBuffer(bd);
    if(!swap||!vs||!fs||!pipeline||!depth||!vertex||!index||!instance||pipelineId<=0)return 0;
    const float updated=.26f;
    if(!d->UpdateBuffer(instance,3*64,&updated,sizeof(updated)))return 0;
    const float clear[4]={0,0,0,1},identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    auto begin=[&](BufferHandle stream,std::uint32_t stride){
        auto cmd=d->BeginCommandList();
        if(!cmd||!d->BeginRenderPass(cmd,swap,depth,clear))return CommandListHandle{};
        d->SetPipeline(cmd,pipeline);d->SetPushConstants(cmd,identity,sizeof(identity));
        d->BindVertexBuffer(cmd,vertex,24);d->BindIndexBuffer(cmd,index);
        d->BindInstanceBuffer(cmd,stream,stride);return cmd;
    };
    auto cmd=begin(instance,64);if(!cmd)return 0;
    d->DrawIndexedInstanced(cmd,3,1,1);
    d->EndRenderPass(cmd);d->EndCommandList(cmd);
    const auto priorFence=d->Submit(cmd);if(!priorFence)return 0;
    cmd=begin({},0);if(!cmd)return 0;
    matrices[1][12]=xs[1];
    if(!d->QueueOrderedInstanceUpdateV1(cmd,instance,64,matrices[1],64))return 0;
    d->BindInstanceBuffer(cmd,instance,64);
    // Reject a late write; it would precede earlier draws in this encoder.
    if(d->QueueOrderedInstanceUpdateV1(cmd,instance,64,matrices[0],64))return 0;
    d->DrawIndexedInstanced(cmd,3,2,1);d->DrawIndexedInstanced(cmd,3,1,3);
    d->EndRenderPass(cmd);d->EndCommandList(cmd);
    const auto fence=d->Submit(cmd);
    if(fence<=priorFence||!BE_WGPU_VerifyInstancePixelsStart())return 0;
    // Refused range and invalidated stream must abort only the new recording,
    // never submit a partially valid frame or change shared queue ordinals.
    const int after=BE_WGPU_SubmittedFrames();
    cmd=begin(instance,64);if(!cmd)return 0;
    d->DrawIndexedInstanced(cmd,3,2,3);
    d->EndRenderPass(cmd);d->EndCommandList(cmd);
    if(d->Submit(cmd)!=0||BE_WGPU_SubmittedFrames()!=after)return 0;
    d->Destroy(instance);
    cmd=begin(instance,64);if(!cmd)return 0;
    d->DrawIndexedInstanced(cmd,3,1,0);
    d->EndRenderPass(cmd);d->EndCommandList(cmd);
    if(d->Submit(cmd)!=0||BE_WGPU_SubmittedFrames()!=after)return 0;
    gInstanceProbeFirst=prior+1;gInstanceProbeLast=BE_WGPU_LastResourceId();
    gInstanceProbePipeline=pipelineId;gInstanceProbeFence=fence;gInstanceProbeDevice=std::move(d);
    return 1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyInstanceStreamPoll() {
    if(!gInstanceProbeDevice)return -1;
    const int pixels=BE_WGPU_VerifyInstancePixelsPoll(), pipeline=BE_WGPU_PipelineValidationState(gInstanceProbePipeline);
    if(pixels<0||pipeline<0){gInstanceProbeDevice.reset();return -1;}
    if(!pixels||!pipeline||gInstanceProbeDevice->CompletedValue()<gInstanceProbeFence)return 0;
    gInstanceProbeDevice.reset();return 1;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyInstanceStreamRetired() {
    if(gInstanceProbeDevice||gInstanceProbeFirst<=0||gInstanceProbeLast<gInstanceProbeFirst)return -1;
    const auto count=BE_WGPU_LiveResourcesInRange(gInstanceProbeFirst,gInstanceProbeLast);
    const int surface=BE_WGPU_InstanceProbeSurfaceRetired();
    return count<0||surface<0?-1:count==0&&surface==1?1:0;
}
EMSCRIPTEN_KEEPALIVE int BE_DrawCount() { return BE_WGPU_LastDrawCount(); }
EMSCRIPTEN_KEEPALIVE double BE_VerifyRendererInstanceUpdateBytes() {
    return gRenderer?static_cast<double>(gRenderer->Diagnostics().bufferUpdateBytes):-1.0;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyRendererMoveInstance(int move) {
    if(!gRenderer||!gMovableCube)return 0;
    if(move==1&&!gVerificationInstanceMoved) {
        if(!gScene.GetTransform(gMovableCube,gVerificationSavedWorld))return 0;
        auto moved=gVerificationSavedWorld;moved.at(3,0)=-20.f;
        if(!gScene.UpdateTransform(gMovableCube,moved))return 0;
        gVerificationInstanceMoved=true;return 1;
    }
    if(move==0&&gVerificationInstanceMoved) {
        if(!gScene.UpdateTransform(gMovableCube,gVerificationSavedWorld))return 0;
        gVerificationInstanceMoved=false;return 1;
    }
    return 0;
}

// Optional harness regression: two original cubes + 31 small background
// cubes + one bright marker force draws across three uniform pages.
EMSCRIPTEN_KEEPALIVE int BE_VerifyDrawPages() {
    const auto mesh = gScene.GetMesh(gMovableCube);
    if (!mesh) return 0;
    std::vector<black::EntityHandle> added;
    const auto add = [&](black::MeshInstance instance) {
        const auto handle = gScene.Add(std::move(instance));
        if (handle) added.push_back(handle);
        return static_cast<bool>(handle);
    };
    for (int i = 0; i < 31; ++i) {
        // Distinct geometry owners deliberately preserve the multi-page
        // draw regression even when automatic instancing collapses the
        // two ordinary shared cubes. The single green marker is unchanged.
        auto distinct=std::make_shared<black::MeshData>(*mesh);
        distinct->vertices[0].color[0]=static_cast<float>(i+1)/32.f;
        black::MeshInstance instance{distinct};
        for (int axis = 0; axis < 3; ++axis) instance.world.at(axis, axis) = 0.12f;
        instance.world.at(3, 0) = -1.5f + 0.42f * static_cast<float>(i % 8);
        instance.world.at(3, 1) = -0.75f + 0.35f * static_cast<float>(i / 8);
        instance.world.at(3, 2) = -2.5f;
        if (!add(std::move(instance))) {
            for (auto handle : added) gScene.Remove(handle);
            return 0;
        }
    }
    auto green = std::make_shared<black::MeshData>(*mesh);
    for (auto& vertex : green->vertices) {
        vertex.color[0] = 0.0f; vertex.color[1] = 1.0f; vertex.color[2] = 0.0f;
    }
    black::MeshInstance marker{green};
    for (int axis = 0; axis < 3; ++axis) marker.world.at(axis, axis) = 0.4f;
    marker.world.at(3, 1) = 1.0f;
    if (!add(std::move(marker))) {
        for (auto handle : added) gScene.Remove(handle);
        return 0;
    }
    return 1;
}

// Run only when the isolated verifier explicitly requests a diagnostic probe.
EMSCRIPTEN_KEEPALIVE int BE_VerifyShaderDiagnostics() {
    constexpr char invalid[] =
        "@vertex fn broken() -> @builtin(position) vec4<f32> { return; }";
    if(gShaderProbeModule)return 0;
    gShaderProbeModule = BE_WGPU_CreateShaderModule(
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(invalid)), sizeof(invalid) - 1);
    return gShaderProbeModule;
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyShaderDiagnosticPoll() {
    if(!gShaderProbeModule)return -1;
    const int state=BE_WGPU_ShaderValidationState(gShaderProbeModule);
    if(state==0)return 0;
    const bool rejected=state==-1&&BE_WGPU_CreatePipeline(gShaderProbeModule)==0;
    BE_WGPU_DestroyShaderModule(gShaderProbeModule);
    gShaderProbeModule=0;
    return rejected?1:-1;
}

#else

// WebGL verification hooks (synchronous glReadPixels on the default
// framebuffer, called by the harness in the SAME JS task as BE_Frame).
EMSCRIPTEN_KEEPALIVE int BE_GlError() { return static_cast<int>(glGetError()); }
EMSCRIPTEN_KEEPALIVE std::uint32_t BE_VerifyGLExplicitFinishes() {
#if defined(BLACK_RHI_WEBGL1_ONLY)
    return 0;
#else
    return black::rhi::WebGL2ExplicitFinishCount();
#endif
}
EMSCRIPTEN_KEEPALIVE int BE_VerifyGLBufferUpdates() {
    if(!gRenderer||!gContext)return -14;
    black::rhi::DeviceDesc desc{};desc.surfaceWidth=gWidth;desc.surfaceHeight=gHeight;
#if defined(BLACK_RHI_WEBGL1_ONLY)
    return black::rhi::VerifyWebGL1BufferUpdates(desc);
#else
    return black::rhi::VerifyWebGL2BufferUpdates(desc);
#endif
}

EMSCRIPTEN_KEEPALIVE int BE_ReadPixel(int x, int y) {
    unsigned char pixel[4]{};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    return (static_cast<int>(pixel[0]) << 24) | (static_cast<int>(pixel[1]) << 16) |
           (static_cast<int>(pixel[2]) << 8) | static_cast<int>(pixel[3]);
}

#endif

} // extern "C"
