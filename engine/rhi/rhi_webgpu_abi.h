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
//  - v1 surface is exactly what the renderer drives: fixed vertex layout,
//    one 64-byte uniform block per draw with dynamic offsets, one render pass
//    per frame to the canvas (the canvas IS the swap chain), depth32float,
//    triangle lists.

#include <cstdint>

namespace black::rhi {

// BufferUsage / TextureUsage bitmasks (engine/rhi/rhi_types.h) as plain ints
// for the C ABI. The shim translates them to WebGPU GPUBufferUsage flags and
// refuses anything the Modern tier cannot represent (IndirectArgs).
constexpr int kWebGpuBufferUsageVertex = 1 << 0;
constexpr int kWebGpuBufferUsageIndex = 1 << 1;
constexpr int kWebGpuBufferUsageUniform = 1 << 2;
constexpr int kWebGpuBufferUsageStorage = 1 << 3;
constexpr int kWebGpuBufferUsageIndirectArgs = 1 << 4; // refused: Modern tier
constexpr int kWebGpuBufferUsageCopySource = 1 << 5;
constexpr int kWebGpuBufferUsageCopyDestination = 1 << 6;

} // namespace black::rhi

extern "C" {

// --- Device lifecycle -------------------------------------------------------
// Returns 1 once the shim holds a WebGPUDevice (async acquisition completed),
// 0 while pending, -1 when acquisition failed permanently (see LastError).
int BE_WGPU_Ready();

// Configures the #be-canvas WebGPU context ('rgba8unorm', RENDER_ATTACHMENT |
// COPY_SRC so the verification readback can copy from it). Returns 1/0.
int BE_WGPU_Configure(int width, int height);
// Resizes the configured surface and its readback snapshot together.
int BE_WGPU_Resize(int width, int height);

// Copies the shim's last error (JS exception / device error) into out.
// Returns the number of bytes written (0 = no error recorded).
int BE_WGPU_CopyLastError(char* out, int capacity);

// Count of uncaptured device errors observed (the WebGL BE_GlError analog).
int BE_WGPU_DeviceErrorCount();

// --- Resources ---------------------------------------------------------------
// Creates a GPUBuffer for the given usage bitmask. Returns buffer id (>0) or 0.
// The shim translates usage flags and refuses Modern-tier-impossible ones.
int BE_WGPU_CreateBuffer(int sizeBytes, int usageFlags);

// queue.writeBuffer(buffer, 0, HEAPU8[ptr .. ptr+sizeBytes)). Ordered before
// the next submit; the engine calls this for initialData and push constants.
void BE_WGPU_WriteBuffer(int bufferId, int ptr, int sizeBytes);

// Creates a WGSL GPUShaderModule from the NUL-terminated source at ptr.
// Returns module id (>0) or 0. WGSL compilation is asynchronous in WebGPU:
// compile errors are captured asynchronously and surface through
// BE_WGPU_DeviceErrorCount / CopyLastError / the harness verification —
// the source is a DRAFT until the browser compile check passes (contract §9).
int BE_WGPU_CreateShaderModule(int codePtr);

// Builds the fixed v1 render pipeline from one WGSL module (VSMain + FSMain
// entry points): stride-24 {float3 pos, float3 color} vertex layout,
// 'rgba8unorm' target, 'depth32float' depth with LESS + write. Returns id or 0.
int BE_WGPU_CreatePipeline(int shaderModuleId);

// Frees the GPU object. The device calls this only after its fence-tagged
// deferred-retirement policy proves no submitted work references the object
// (the shim destroys immediately when called; deferral is device-side).
void BE_WGPU_DestroyBuffer(int bufferId);
void BE_WGPU_DestroyShaderModule(int shaderModuleId);
void BE_WGPU_DestroyPipeline(int pipelineId);

// --- Frame ------------------------------------------------------------------
// Begins a command encoder + render pass on the canvas texture with the given
// clear color (4 floats at ptr) and the depth texture created earlier.
int BE_WGPU_BeginFrame(int clearColorPtr, int depthId, int width, int height);

// Binds the pipeline and the vertex/index buffers for the current pass.
void BE_WGPU_SetPipeline(int pipelineId);
void BE_WGPU_SetVertexBuffer(int bufferId);
void BE_WGPU_SetIndexBuffer(int bufferId);

// Records one indexed draw using the dynamic-offset uniform slot for the
// current draw index. The 64-byte block was appended by the device before the
// draw (SetPushConstants) and is written to the uniform buffer at submit.
void BE_WGPU_DrawIndexed(int indexCount);

// Ends the render pass. The device then writes its accumulated push-constant
// staging (BE_WGPU_WriteBuffer) and submits.
void BE_WGPU_EndFrame();

// Submits the recorded commands. Returns the shim-side submission ordinal
// (monotonic), which the device maps onto its own fence counter.
int BE_WGPU_Submit();

// Frames whose onSubmittedWorkDone has resolved (real async completion —
// stronger than the WebGL glFinish emulation; no host blocking anywhere).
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

// Frees a depth texture created by BE_WGPU_CreateDepth. The device calls this
// only after fence-safe retirement (resize path).
void BE_WGPU_DestroyDepth(int depthId);

// Registers the engine's uniform buffer (the 64-byte push-constant blocks are
// written into it at submit, one 256-byte-aligned slot per draw) so the shim
// can create the dynamic-offset bind group used by every draw.
void BE_WGPU_SetUniformBuffer(int bufferId);

} // extern "C"
