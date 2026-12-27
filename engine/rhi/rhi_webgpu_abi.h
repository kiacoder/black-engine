#pragma once

// Black Engine — first-party WebGPU C ABI (Article Zero).
//
// The hosting contract (docs/RHI_HOSTING_CONTRACT.md §4.2) forbids the
// emdawnwebgpu Emscripten port: it downloads Dawn-derived third-party runtime
// code. The toolchain sysroot therefore ships no webgpu.h, and this header IS
// the WebGPU platform ABI for Black Engine: a hand-declared, minimal C surface
// implemented by the first-party JS shim (tools/browser/webgpu_shim.js) on
// navigator.gpu. Emitted emcc glue remains toolchain output (permitted).
//
// Design rules (from the RHI contract):
//  - Errors are data, never exceptions or dialogs. JS-side failures are stored
//    in the shim and copied out via BE_WGPU_CopyLastError.
//  - Asynchrony stays in JS: adapter/device acquisition and pixel readback are
//    promise-based on the JS side; the C surface is poll-based
//    (BE_WGPU_Ready / BE_WGPU_ReadbackResult) so the engine stays synchronous.
//  - Preview rendering uses a fixed vertex layout; storage compute and
//    scoped indirect commands may precede that render pass. Rendering uses
//    one 64-byte uniform block per draw with dynamic offsets, one render pass
//    per frame to the canvas (the canvas IS the swap chain), depth32float,
//    triangle lists.

#include <cstdint>

namespace black::rhi {

// BufferUsage / TextureUsage bitmasks (engine/rhi/rhi_types.h) as plain ints
// for the C ABI. The shim translates them to WebGPU GPUBufferUsage flags and
// refuses unsupported bits; scoped WebGPU indirect arguments are opt-in.
constexpr int kWebGpuBufferUsageVertex = 1 << 0;
constexpr int kWebGpuBufferUsageIndex = 1 << 1;
constexpr int kWebGpuBufferUsageUniform = 1 << 2;
constexpr int kWebGpuBufferUsageStorage = 1 << 3;
constexpr int kWebGpuBufferUsageIndirectArgs = 1 << 4; // explicit scoped GPU-driven path
constexpr int kWebGpuBufferUsageCopySource = 1 << 5;
constexpr int kWebGpuBufferUsageCopyDestination = 1 << 6;

} // namespace black::rhi

extern "C" {

// --- Device lifecycle -------------------------------------------------------
// Returns 1 once the shim holds a WebGPUDevice (async acquisition completed),
// 0 while pending, -1 when acquisition failed permanently (see LastError).
int BE_WGPU_Ready();

// Configures #be-canvas in the browser's preferred RGBA/BGRA format (RENDER_ATTACHMENT |
// COPY_SRC so the verification readback can copy from it). Returns 1/0.
int BE_WGPU_Configure(int width, int height);
// Resizes the configured surface and its readback snapshot together.
int BE_WGPU_Resize(int width, int height);
// Opt-in full-frame verification snapshot. Normal rendering allocates/copies
// no snapshot; an already pending readback can still drain after disabling.
int BE_WGPU_SetVerificationCapture(int enabled);
int BE_WGPU_SnapshotCopies();

// Copies the shim's last error (JS exception / device error) into out.
// Returns the number of bytes written (0 = no error recorded).
int BE_WGPU_CopyLastError(char* out, int capacity);

// Count of uncaptured device errors observed (the WebGL BE_GlError analog).
int BE_WGPU_DeviceErrorCount();

// --- Resources ---------------------------------------------------------------
// Creates a GPUBuffer for the given usage bitmask. Returns buffer id (>0) or 0.
// The shim translates usage flags and refuses Modern-tier-impossible ones.
int BE_WGPU_CreateBuffer(std::uint32_t sizeBytes, int usageFlags);
// CPU-owned HostVisible preview buffers: logical byte sizes are padded for
// WebGPU's four-byte write alignment. The shim retains a bounded CPU shadow.
int BE_WGPU_CreateUpdateableBuffer(std::uint32_t logicalBytes, int usageFlags);
int BE_WGPU_UpdateBufferRange(int bufferId, std::uint32_t offsetBytes,
                             std::uint32_t ptr, std::uint32_t sizeBytes);
// Verification only: compare a tiny real COPY_SRC buffer, including padding,
// with an independently supplied byte sequence after asynchronous mapAsync.
int BE_WGPU_VerifyBufferUpdateStart(int bufferId, std::uint32_t expectedPtr,
                                   std::uint32_t expectedBytes);
int BE_WGPU_VerifyBufferUpdatePoll();

// queue.writeBuffer(buffer, 0, HEAPU8[ptr .. ptr+sizeBytes)). Ordered before
// the next submit; the engine calls this for initialData and push constants.
int BE_WGPU_WriteBuffer(int bufferId, std::uint32_t ptr, std::uint32_t sizeBytes);

// Creates a WGSL GPUShaderModule from the exact UTF-8 byte span at ptr.
// Returns module id (>0) or 0. WGSL compilation is asynchronous in WebGPU:
// compile errors are captured asynchronously and surface through
// BE_WGPU_DeviceErrorCount / CopyLastError / the harness verification —
// the source is a DRAFT until the browser compile check passes (contract §9).
int BE_WGPU_CreateShaderModule(std::uint32_t codePtr, std::uint32_t codeBytes);
// Asynchronous module validation: pending 0, validated 1, failed -1,
// missing/retired -2. Known-failed modules cannot create pipelines.
int BE_WGPU_ShaderValidationState(int shaderModuleId);

// Builds the fixed v1 render pipeline from one WGSL module (VSMain + FSMain
// entry points): stride-24 {float3 pos, float3 color} vertex layout,
// preferred canvas target, depth32float depth with LESS + write. Returns id or 0.
int BE_WGPU_CreatePipeline(int shaderModuleId);
// Independent WGSL vertex/fragment modules and bounded ASCII entry names.
// Retains the fixed preview vertex, uniform, depth and color layout.
int BE_WGPU_CreatePipelineStages(int vertexModuleId,int fragmentModuleId,
    std::uint32_t vertexEntryPtr,std::uint32_t vertexEntryBytes,
    std::uint32_t fragmentEntryPtr,std::uint32_t fragmentEntryBytes);
int BE_WGPU_CreateInstancePipelineStages(int vertexModuleId,int fragmentModuleId,
    std::uint32_t vertexEntryPtr,std::uint32_t vertexEntryBytes,
    std::uint32_t fragmentEntryPtr,std::uint32_t fragmentEntryBytes);
// Compute layout: uint32 binding/type pairs (0 read, 1 writable, 2 uniform, 3 sampled 2D).
int BE_WGPU_CreateStorageComputePipeline(int moduleId,std::uint32_t entryPtr,
    std::uint32_t entryBytes,std::uint32_t layoutPtr,std::uint32_t count);
// Per-dispatch immutable triples of buffer id/byte offset/byte size.
int BE_WGPU_DispatchStorageCompute(int pipelineId,std::uint32_t bindingsPtr,
    std::uint32_t count,std::uint32_t x,std::uint32_t y,std::uint32_t z);
int BE_WGPU_DispatchStorageComputeIndirect(int pipelineId,std::uint32_t bindingsPtr,
    std::uint32_t count,int argsId,std::uint32_t argsOffset);
int BE_WGPU_SubmitStorageCompute();
int BE_WGPU_CopyBufferRange(int src,std::uint32_t srcOffset,int dst,std::uint32_t dstOffset,std::uint32_t bytes);
int BE_WGPU_BeginBufferReadback(int src,std::uint32_t offset,std::uint32_t bytes);
int BE_WGPU_PollBufferReadback(int request,std::uint32_t dst,std::uint32_t bytes);
void BE_WGPU_CancelBufferReadback(int request);
int BE_WGPU_VerifyStorageBufferStart(int bufferId,std::uint32_t expectedPtr,std::uint32_t bytes);
int BE_WGPU_CreateTexturedPipelineStages(int vertexModuleId,int fragmentModuleId,
    std::uint32_t vertexEntryPtr,std::uint32_t vertexEntryBytes,
    std::uint32_t fragmentEntryPtr,std::uint32_t fragmentEntryBytes);
int BE_WGPU_LastPipelineId();
int BE_WGPU_PipelineValidationState(int pipelineId);

// Frees the GPU object. The device calls this only after its fence-tagged
// deferred-retirement policy proves no submitted work references the object
// (the shim destroys immediately when called; deferral is device-side).
void BE_WGPU_DestroyBuffer(int bufferId);
void BE_WGPU_DestroyShaderModule(int shaderModuleId);
void BE_WGPU_DestroyPipeline(int pipelineId);
// Async queue-tail retirement, batched by the shim. The kind is
// 0 buffer, 1 depth, 2 shader, 3 pipeline, 4 sampled texture. No synchronous GPU wait.
void BE_WGPU_RetireResource(int kind, int resourceId);
// Only the C++ owner of a configured canvas calls this.
void BE_WGPU_ReleaseSurface();
// Bounded diagnostic range for actual browser lifetime regression probes.
int BE_WGPU_LastResourceId();
int BE_WGPU_LiveResourcesInRange(int first,int last);

// --- Frame ------------------------------------------------------------------
// Begins a command encoder + render pass on the canvas texture with the given
// clear color (4 floats at ptr) and the depth texture created earlier.
int BE_WGPU_BeginFrame(std::uint32_t clearColorPtr, int depthId, int width, int height);
int BE_WGPU_CreateInstanceProbeSurface(int width,int height);
void BE_WGPU_ReleaseInstanceProbeSurface();
int BE_WGPU_BeginInstanceProbeFrame(std::uint32_t clearColorPtr,int depthId,int width,int height);
int BE_WGPU_VerifyInstancePixelsStart();
int BE_WGPU_VerifyIndirectPixelsStart();
int BE_WGPU_VerifyTexturedPixelsStart(std::uint32_t expectedPtr,std::uint32_t expectedBytes);
int BE_WGPU_VerifyInstancePixelsPoll();
int BE_WGPU_InstanceProbeSurfaceRetired();

// Binds the pipeline and the vertex/index buffers for the current pass.
void BE_WGPU_SetPipeline(int pipelineId);
void BE_WGPU_SetVertexBuffer(int bufferId);
void BE_WGPU_SetIndexBuffer(int bufferId);

// Records one indexed draw using an explicitly identified uniform page/slot.
// Page data is written by the device before submitting the encoder.
int BE_WGPU_DrawIndexed(int indexCount, int uniformPageId, int offsetBytes);
int BE_WGPU_DrawIndexedInstanced(int indexCount,int instanceCount,int firstInstance,
                                int instanceBufferId,int uniformPageId,int offsetBytes);
int BE_WGPU_DrawIndexedTextured(int indexCount,int uvId,int textureId,int uniformPageId,int offsetBytes);
int BE_WGPU_DrawIndexedIndirect(int argsId,std::uint32_t argsOffset,std::uint32_t count,
    int uniformPageId,int uniformOffset);
void BE_WGPU_AbortFrame();
int BE_WGPU_LastDrawCount();

// Ends the render pass. The device then writes its accumulated push-constant
// staging (BE_WGPU_WriteBuffer) and submits.
void BE_WGPU_EndFrame();

// Submits recorded commands or places a queue completion marker, using
// one shared positive i32 ordinal. Zero means no work/marker was issued.
// Exhausted ordinal space refuses new submissions rather than wrapping.
int BE_WGPU_Submit();
int BE_WGPU_Signal();
int BE_WGPU_SubmittedFrames();

// Highest known-completed queue ordinal. Asynchronous: no host blocking.
int BE_WGPU_CompletedFrames();

// --- Verification readback (async, poll-based) -------------------------------
// Starts copying the current canvas texture into a MAP_READ staging buffer at
// (x, y). Returns 1 when started, 0 on failure (LastError has the reason).
int BE_WGPU_RequestReadback(int x, int y);

// Returns -1 pending, -2 failed, or the exact unsigned 0xRRGGBBAA word
// as a double (all 32-bit words are exactly representable, including white).
double BE_WGPU_ReadbackResult();

// --- Internal (device-created depth texture) --------------------------------
// Creates the frame's depth attachment ('depth32float', RENDER_ATTACHMENT).
// Returns texture id or 0.
int BE_WGPU_CreateDepth(int width, int height);
int BE_WGPU_CreateSampledTexture2D(std::uint32_t width,std::uint32_t height,std::uint32_t mips,int srgb);
int BE_WGPU_CopyBufferToSampledTexture2D(int src,std::uint32_t offset,std::uint32_t pitch,int texture,std::uint32_t mip);
void BE_WGPU_DestroySampledTexture2D(int texture);

// Frees a depth texture created by BE_WGPU_CreateDepth. The device calls this
// only after fence-safe retirement (resize path).
void BE_WGPU_DestroyDepth(int depthId);

// Releases a private uniform page after queue completion (device teardown).
void BE_WGPU_RetireUniformPage(int bufferId);

} // extern "C"
