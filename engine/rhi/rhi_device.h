#pragma once

#include <cstddef>

// Black Engine RHI — device interface and backend factory.
//
// This is the platform-free device contract implemented by the compiled
// graphics backends. Capability queries describe usable engine data paths,
// not merely features that the underlying graphics API could theoretically do.
// Unsupported operations fail honestly; no backend silently emulates a stronger
// synchronization or resource-update guarantee than it can actually provide.

#include "rhi_capabilities.h"
#include "rhi_types.h"
#include "platform/platform.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct HWND__; // opaque; keeps windows.h out of the RHI
using HWND = HWND__*;

namespace black::rhi {

// ---------------------------------------------------------------------------
// Device creation. `nativeWindow` is a platform window handle (HWND on
// Windows). Backends validate everything and fail with data, not dialogs.
// ---------------------------------------------------------------------------
struct DeviceDesc {
    void* nativeWindow = nullptr;   // HWND on Windows backends
    std::uint32_t surfaceWidth = 0;
    std::uint32_t surfaceHeight = 0;
    bool vsync = true;
    const wchar_t* debugName = nullptr;
    // Direct3D generation selector (v1.5): which D3D generation the Direct3D
    // backend realizes. Default {12,0}; the factory refuses honestly when the
    // requested generation cannot initialize (never silent fallback).
    ApiVersion direct3DGeneration = {12, 0};
    // Optional adapter hint (v1.4): null = backend default (discrete-first).
    // Values: "igpu"/"intel"/"nvidia"/"amd" (vendor/type match) or "index:N"
    // (ordinal in the backend's own enumeration). Direct3D 12 additionally
    // accepts exactly "warp" for explicit software-adapter qualification.
    // A backend that cannot honor
    // the hint fails with LastError — it never silently uses another GPU
    // (errors-are-data; the potato-tier verification depends on this honesty).
    const char* gpuHint = nullptr;
    // Optional typed surface; legacy nativeWindow remains for existing callers.
    platform::NativeWindow window{};
};

class IDevice {
public:
    virtual ~IDevice() = default;

    // --- identity -----------------------------------------------------------
    virtual black::rhi::Api Api() const noexcept = 0;
    virtual std::string_view BackendName() const noexcept = 0;
    virtual Tier CapabilityTier() const noexcept = 0; // tier the device actually delivers
    virtual std::string AdapterName() const = 0;      // for diagnostics surfaces
    // Optional API capability report; not a promise of enabled shader execution modes.
    virtual std::string FloatingPointDiagnosticsV1() const { return {}; }
    // The shading language this backend ingests via CreateShader ("hlsl",
    // "glsl", "wgsl", ...). The renderer keeps one source per language and
    // supplies the matching variant.
    virtual std::string_view ShaderLanguage() const noexcept = 0;

    // --- errors as data (never dialogs) ------------------------------------
    virtual std::string LastError() const = 0;
    virtual ShaderStartupStatsV1 ShaderStartupStats() const noexcept {return {};}
    virtual MaterialSnapshotStatsV1 MaterialSnapshotStats() const noexcept {return {};}
    virtual SubmissionStatsV1 SubmissionStats() const noexcept {return {};}

    // --- resources ----------------------------------------------------------
    // Creation returns a null handle on failure; LastError() explains. Every
    // resource is generation-checked: destroying it invalidates all handles.
    virtual BufferHandle CreateBuffer(const BufferDesc& desc) = 0;
    // Updates a byte sub-range. HostVisible+persistentMap uses a retained
    // mapping/dynamic map. D3D12/Vulkan also accept DeviceLocal+CopyDestination
    // buffers while their tracked state is Undefined; those writes are staged
    // and copied at the next BeginCommandList. The call does not synchronize
    // with in-flight GPU use: callers must fence-protect reused storage.
    // Offsets are bytes; valid range requires offset <= capacity and
    // size <= capacity - offset.
    virtual bool SupportsBufferUpdates() const noexcept = 0;
    // True only if this backend binds and consumes the instance vertex stream
    // through BindInstanceBuffer/DrawIndexedInstanced with correct per-run offsets.
    // Tier::Instancing alone describes API capability, not an engine data path.
    virtual bool SupportsInstanceStream() const noexcept = 0;
    // True only if WaitForValue proves GPU completion for a submitted frame.
    // Immediate/emulated counters are not sufficient for safe mapped-buffer reuse.
    virtual bool SupportsCompletionWait() const noexcept = 0;
    virtual bool SupportsWireframeRasterV1() const noexcept { return false; }
    // Optional native GPU timestamp scopes in the current command list.
    // Results are tagged with their scope and submission serial, and are
    // harvested only after the owning submission fence completes.
    virtual bool SupportsGpuTimestamps() const noexcept { return false; }
    // The legacy overload records the Frame scope. Scoped pairs may overlap
    // (for example, Compute nested inside Frame) and are harvested only after
    // the owning submission fence completes. Unsupported backends refuse all scopes.
    virtual bool BeginGpuTimestamp(CommandListHandle handle) {
        return BeginGpuTimestamp(handle, GpuTimestampScope::Frame);
    }
    virtual bool EndGpuTimestamp(CommandListHandle handle) {
        return EndGpuTimestamp(handle, GpuTimestampScope::Frame);
    }
    virtual bool BeginGpuTimestamp(CommandListHandle, GpuTimestampScope) { return false; }
    virtual bool EndGpuTimestamp(CommandListHandle, GpuTimestampScope) { return false; }
    virtual std::uint64_t LastGpuTimeNanoseconds() const noexcept { return 0; }
    // Serial of the latest completed timestamp pair; unchanged while a newer
    // frame is still in flight, allowing benchmark clients to avoid duplicates.
    virtual std::uint64_t LastGpuTimestampSerial() const noexcept { return 0; }
    // Highest timestamp-bearing submission serial issued so far (may still be
    // in flight). Benchmark warmup uses this boundary to exclude late results.
    virtual std::uint64_t LastSubmittedSerial() const noexcept { return 0; }
    // Drains every newly completed timestamp pair, ordered by submission serial.
    // This avoids dropping measurements when multiple frame slots complete at once.
    virtual std::size_t CollectGpuTimestamps(GpuTimestampResult*, std::size_t) { return 0; }
    // Queue-ordered DeviceLocal updates before BeginCommandList. All
    // prior access uses this graphics queue and destinations end Undefined.
    // Host data copied immediately; no mapped-buffer access.
    struct OrderedBufferUpdateV1 {
        BufferHandle buffer{};
        std::uint64_t offset=0;
        const void* data=nullptr;
        std::uint64_t bytes=0;
    };
    virtual bool SupportsOrderedBufferUpdatesV1() const noexcept {return false;}
    virtual bool QueueOrderedBufferUpdatesV1(const OrderedBufferUpdateV1*,std::size_t){return false;}
    // Explicit queue-ordered CPU-owned matrix upload during recording, only
    // before this encoder references the destination. Prior submitted draws
    // precede the queued write; future submitted draws follow it. This is
    // not a synchronous completion wait or a general mapped-buffer API.
    virtual bool SupportsQueueOrderedInstanceUpdateV1() const noexcept { return false; }
    virtual bool QueueOrderedInstanceUpdateV1(CommandListHandle,BufferHandle,std::uint64_t,
                                              const void*,std::uint64_t) { return false; }
    virtual bool UpdateBuffer(BufferHandle handle, std::uint64_t offsetBytes,
                              const void* data, std::uint64_t sizeBytes) = 0;
    virtual TextureHandle CreateTexture(const TextureDesc& desc) = 0;
    // H3.6B-004: verified native ability to create a D32 texture as both
    // depth attachment and sampled Texture2D, then transition and bind it.
    // This does not imply multi-texture weather compositor support.
    virtual bool SupportsSampledDepth32V1() const noexcept { return false; }
    // Driver-reported image allocation requirements (not an estimate from pixel count).
    // Vulkan exposes size/alignment/type bits; D3D12 exposes GetResourceAllocationInfo.
    virtual bool GetTextureMemoryRequirements(const TextureDesc&, TextureMemoryRequirements&) { return false; }
    // Shared native backing for non-overlapping transient resources. The caller
    // must satisfy each image's native size/alignment/type requirements and
    // issue AliasingBarrier before switching the active occupant.
    virtual TextureHeapHandle CreateTextureHeap(const TextureHeapDesc&) { return {}; }
    virtual TextureHandle CreatePlacedTexture(const TextureDesc&, TextureHeapHandle, std::uint64_t) { return {}; }
    virtual bool AliasingBarrier(CommandListHandle, TextureHandle, TextureHandle) { return false; }
    // Explicit texture-state transition. `before` must match the tracked state;
    // Undefined is valid only for a newly created image/resource. Unsupported
    // backends return false rather than pretending to provide a barrier.
    virtual bool TransitionTexture(CommandListHandle, TextureHandle, TextureState) { return false; }
    // Offscreen color-attachment pass. The target must have RenderTarget usage.
    // Default implementation is unsupported; D3D12/Vulkan provide native paths.
    virtual bool BeginTextureRenderPass(CommandListHandle, TextureHandle, TextureHandle,
                                       const float[4]) { return false; }
    // V1: two ordered opaque 2D color attachments, matching extent, D32 depth.
    // Optional three-target extension is separately advertised.
    // Caller transitions each resource before entry. Unsupported backends refuse.
    virtual bool SupportsTextureMrtV1() const noexcept { return false; }
    virtual bool SupportsTextureMrt3V1() const noexcept { return false; }
    virtual bool SupportsTextureMrt4V1() const noexcept { return false; }
    virtual bool BeginTextureMrtPassV1(CommandListHandle, const TextureHandle*, std::uint32_t,
                                      TextureHandle, const float (*)[4]) { return false; }
    // Clear and rasterize only this rectangle of matching 2D attachments.
    // Outside pixels are preserved; viewport and scissor are set to region.
    // Caller supplies attachment states, and initializes all regions before sampling.
    virtual bool BeginTextureRegionPassV1(CommandListHandle,TextureHandle,TextureHandle,
        std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,const float[4]) {return false;}
    // BEP038: native vertex-only D32 raster pipeline and depth-region clear.
    // The caller must transition the 2D depth target to DepthAttachment.
    // Clears only the specified rectangle to 1; preserves outside pixels.
    virtual bool SupportsDepthOnlyRegionPassV1() const noexcept {return false;}
    virtual bool BeginDepthRegionPassV1(CommandListHandle,TextureHandle,
        std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t){return false;}
    // H0.2B: render one selected face/mip of a native cubemap, with a
    // same-sized depth attachment. Face order +X,-X,+Y,-Y,+Z,-Z.
    virtual bool BeginTextureCubeFacePass(CommandListHandle, TextureHandle, TextureHandle,
                                          std::uint32_t, std::uint32_t,
                                          const float[4]) { return false; }
    // Copies a same-extent RGBA8 offscreen image to the acquired swap-chain image.
    // The backend records transfer and presentation transitions on the current list.
    virtual bool CopyTextureToSwapChain(CommandListHandle, TextureHandle, SwapChainHandle) { return false; }
    // Copies an entire 2D texture into a buffer using an explicit byte row pitch.
    // Source must be CopySource, destination CopyDestination. Current native
    // implementations support 4-byte RGBA8/D32 and 8-byte RGBA16_Float
    // texels. Row pitch is measured in bytes and must be 256-byte aligned;
    // the destination offset must be 512-byte aligned on both backends.
    virtual bool CopyTextureToBuffer(CommandListHandle, TextureHandle,
                                     BufferHandle, std::uint64_t,
                                     std::uint32_t) { return false; }
    // H1.0B.4: upload one complete RGBA8 2D image from an immutable
    // HostVisible CopySource buffer to a Texture2D in CopyDestination state.
    // Supports RGBA8_Unorm and RGBA8_SRGB. rowPitchBytes must be a multiple
    // of 256 and >= width*4; bufferOffset must be a multiple of 512.
    // No implicit state transition or synchronization is performed.
    virtual bool CopyBufferToTexture2DV1(CommandListHandle command, BufferHandle upload,
                                         std::uint64_t offset, std::uint32_t rowPitch,
                                         TextureHandle texture) {
        return CopyBufferToTexture2DMipV1(command,upload,offset,rowPitch,texture,0u);
    }
    // H1.0B.6: same upload contract for one explicit Texture2D mip.
    // mip must exist in the destination resource; width/height validation uses
    // max(1, baseExtent >> mip). State transition still covers all subresources.
    virtual bool CopyBufferToTexture2DMipV1(CommandListHandle, BufferHandle,
                                            std::uint64_t, std::uint32_t,
                                            TextureHandle, std::uint32_t) { return false; }
    // H0.2C.1: upload one RGBA16_Float cube face/mip from an immutable
    // HostVisible CopySource buffer to a Cube in CopyDestination state.
    // rowPitchBytes: multiple of 256, >= mipWidth*8; bufferOffset: multiple
    // of 512. Host bytes must outlive the GPU copy's completion fence.
    // No implicit state transition, CPU wait or on-disk file decoding.
    virtual bool CopyBufferToCubeFaceMipV1(CommandListHandle, BufferHandle,
                                           std::uint64_t, std::uint32_t,
                                           TextureHandle, std::uint32_t,
                                           std::uint32_t) { return false; }
    // Ingests shading-language source (Direct3D backend: HLSL via the OS
    // compiler). Returns a null handle plus LastError() on compile failure;
    // the compiler diagnostic text is part of the error.
    virtual ShaderHandle CreateShader(ShaderStage stage, const void* source,
                                      std::uint64_t sourceSize, const char* entryPoint,
                                      const char* stageTarget) = 0;
    virtual PipelineHandle CreatePipeline(const PipelineDesc& desc) = 0;
    // Explicit matrix-stream vertex layout for backends that require a
    // separate pipeline layout (WebGPU preview). Default refusal does not
    // change existing native pipelines which already include that stream.
    virtual PipelineHandle CreateInstancePipelineV1(const PipelineDesc&) { return {}; }
    // Explicit GPU-driven path. These report complete engine RHI support, not
    // merely API-level shader capability. Default implementations refuse
    // unsupported backends. Current native implementations are D3D12/Vulkan;
    // dispatch is recorded on the graphics queue and buffer state is whole-buffer.
    // Explicit standalone storage-only compute commands (automatic WebGPU
    // synchronization); not the complete native GPU-driven RHI contract.
    virtual bool SupportsStorageComputeV1() const noexcept { return false; }
    // Scoped GPU-generated arguments, automatic pass synchronization, ordinary
    // preview indexed draws. Not the full native modern/indirect capability.
    virtual bool SupportsStorageComputeIndirectV1() const noexcept { return false; }
    // Explicit scoped buffer transfer and poll-based host access; no blocking.
    virtual bool SupportsComputeUniformTransferV1() const noexcept { return false; }
    // Scoped RGBA8 2D mip uploads and samplerless sampled compute input.
    virtual bool SupportsSampledComputeTextureUploadV1() const noexcept { return false; }
    // Scoped ordinary UV0 + one sampled RGBA8 color texture, linear clamp sampler.
    virtual bool SupportsSampledColorPreviewV1() const noexcept { return false; }
    virtual bool BeginBufferReadbackV1(BufferHandle,std::uint64_t,std::uint64_t) { return false; }
    // 0 pending, 1 exact bytes delivered (consumed), -1 failed, -2 invalid.
    // Invalid output span does not consume an otherwise live request.
    virtual int PollBufferReadbackV1(void*,std::uint64_t) { return -2; }
    virtual void CancelBufferReadbackV1() {}
    virtual bool SupportsCompute() const noexcept { return false; }
    virtual bool SupportsComputeSampledTexture2D() const noexcept { return false; }
    virtual bool SupportsStorageBuffers() const noexcept { return false; }
    virtual bool SupportsIndirectDraw() const noexcept { return false; }
    virtual bool SupportsIndirectDrawCount() const noexcept { return false; }
    virtual bool SupportsIndirectDispatch() const noexcept { return false; }
    virtual ComputePipelineHandle CreateComputePipeline(const ComputePipelineDesc&) { return {}; }
    // BindComputePipeline starts a fresh storage-binding snapshot. After a
    // Dispatch, callers must bind the pipeline again before changing any
    // storage-buffer binding; unchanged bindings may be dispatched repeatedly.
    // Backends preserve each recorded dispatch's descriptor/resource snapshot.
    virtual bool BindComputePipeline(CommandListHandle, ComputePipelineHandle) { return false; }
    virtual bool BindComputeUniformBuffer(CommandListHandle, std::uint32_t, BufferHandle) { return false; }
    virtual bool BindComputeSampledTexture2D(CommandListHandle, std::uint32_t, TextureHandle) { return false; }
    virtual bool BindStorageBuffer(CommandListHandle, std::uint32_t, BufferHandle,
                                   std::uint64_t, std::uint64_t) { return false; }
    virtual bool Dispatch(CommandListHandle, std::uint32_t, std::uint32_t, std::uint32_t) { return false; }
    // GPU-generated dispatch dimensions. The argument buffer must carry IndirectArgs usage
    // and be in IndirectArgument state; this records one native indirect dispatch.
    virtual bool DispatchIndirect(CommandListHandle, BufferHandle, std::uint64_t) { return false; }
    virtual bool TransitionBuffer(CommandListHandle, BufferHandle, BufferState) { return false; }
    virtual bool CopyBuffer(CommandListHandle, BufferHandle, std::uint64_t,
                            BufferHandle, std::uint64_t, std::uint64_t) { return false; }
    // ReadBuffer accepts only Readback-residency buffers in HostRead state
    // after the exact last-write submission has completed; it never waits implicitly.
    virtual bool ReadBuffer(BufferHandle, std::uint64_t, void*, std::uint64_t) { return false; }
    // Vulkan replay diagnostic: map/unmap completed readback memory without touching it.
    virtual bool ProbeReadbackMappingV1(BufferHandle) { return false; }
    // Indexed indirect draw with a GPU-generated command count. The count
    // buffer must be an IndirectArgs buffer in IndirectArgument state.
    virtual bool DrawIndexedIndirectCount(CommandListHandle, BufferHandle, std::uint64_t,
                                          BufferHandle, std::uint64_t,
                                          std::uint32_t, std::uint32_t) { return false; }
    // Fixed-count fallback remains available on backends without count draws.
    virtual bool DrawIndexedIndirect(CommandListHandle, BufferHandle, std::uint64_t,
                                     std::uint32_t, std::uint32_t) { return false; }

    // Destruction must respect in-flight GPU use. Backends may defer resource
    // release behind completion fences or complete/block before releasing; the
    // exact policy is backend-specific and documented by each implementation.
    virtual void Destroy(BufferHandle handle) = 0;
    virtual void Destroy(TextureHandle handle) = 0;
    // Optional resources still require an explicit destruction contract.
    // Backends that cannot create one must diagnose a non-null handle.
    virtual void Destroy(TextureHeapHandle handle) = 0;
    virtual void Destroy(ShaderHandle handle) = 0;
    virtual void Destroy(PipelineHandle handle) = 0;
    virtual void Destroy(ComputePipelineHandle handle) = 0;

    // --- swap chain ---------------------------------------------------------
    // One swap chain per device for now (the engine's current scope); the
    // frame-graph contract generalizes this later without breaking this one.
    virtual SwapChainHandle CreateSwapChain(const DeviceDesc& desc) = 0;
    virtual bool ResizeSwapChain(std::uint32_t width, std::uint32_t height) = 0;

    // --- command encoding ---------------------------------------------------
    // Tier 3+ backends record into native command lists. Tier 1-2 backends
    // (D3D9, GLES 2.0) implement the same interface over immediate calls and
    // report that emulation honestly via CapabilityTier().
    //
    // One frame = Begin → BeginRenderPass → encode → EndRenderPass →
    // End → Submit → Present. The encoder surface is the verified demo's
    // exact draw loop: clear, viewport, pipeline, one 64-byte root-constant
    // block (world-view-projection), indexed draws.
    virtual CommandListHandle BeginCommandList() = 0;
    // clearColor must be non-null. Depth must already be in DepthAttachment
    // state, except a fresh Undefined target which the backend transitions.
    virtual bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target,
                                 TextureHandle depth, const float clearColor[4]) = 0;
    virtual void SetViewport(CommandListHandle handle, std::uint32_t width, std::uint32_t height) = 0;
    virtual void SetPipeline(CommandListHandle handle, PipelineHandle pipeline) = 0;
    // One root-constant block per draw; byteSize must be 64 (16 floats).
    virtual void SetPushConstants(CommandListHandle handle, const void* data,
                                  std::uint32_t byteSize) = 0;
    // BH-001B: bind 64 bytes of fragment lighting constants only on a pipeline
    // created with PipelineDesc::directionalLightingV1. Unsupported backends refuse.
    virtual bool SetDirectionalLightingV1(CommandListHandle, const void*,
                                          std::uint32_t) { return false; }
    virtual void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer,
                                  std::uint32_t stride) = 0;
    // Explicit native subranges for packed geometry. Offsets and sizes are
    // logical-buffer-relative; the backend also adds any physical slab base.
    virtual bool SupportsVertexIndexBufferRangesV1() const noexcept {return false;}
    virtual bool BindVertexBufferRangeV1(CommandListHandle,BufferHandle,std::uint64_t,std::uint64_t,std::uint32_t){return false;}
    virtual bool BindIndexBufferRangeV1(CommandListHandle,BufferHandle,std::uint64_t,std::uint64_t){return false;}
    // Packed material geometry: bind explicit logical vertex sidecar ranges.
    // Requires an active pipeline declaring the corresponding stream; offsets
    // are relative to the logical buffer (not its underlying allocation).
    virtual bool SupportsMaterialVertexBufferRangesV1() const noexcept {return false;}
    virtual bool BindNormalBufferRangeV1(CommandListHandle,BufferHandle,std::uint64_t,std::uint64_t,std::uint32_t){return false;}
    virtual bool BindTexcoordBufferRangeV1(CommandListHandle,BufferHandle,std::uint64_t,std::uint64_t,std::uint32_t){return false;}
    virtual bool BindTangentBufferRangeV1(CommandListHandle,BufferHandle,std::uint64_t,std::uint64_t,std::uint32_t){return false;}
    // BH-001C.3: per-vertex float3 normals, separate from 24-byte position/color ABI.
    virtual bool BindNormalBuffer(CommandListHandle, BufferHandle, std::uint32_t) { return false; }
    // H1.0B.1: optional per-vertex float2 UV0 in separate slot 3.
    // Requires PipelineDesc::texcoordStreamV1; stride is exactly 8 bytes.
    virtual bool BindTexcoordBufferV1(CommandListHandle, BufferHandle, std::uint32_t) { return false; }
    // H1.0D.2: authored float4 tangent stream in slot 4; xyz tangent and
    // w handedness. Requires PipelineDesc::tangentStreamV1; stride is 16.
    virtual bool BindTangentBufferV1(CommandListHandle, BufferHandle, std::uint32_t) { return false; }
    // 48 bytes (three float4 rows); requires PipelineDesc::normalMatrixV1.
    virtual bool SetNormalMatrixV1(CommandListHandle, const void*, std::uint32_t) { return false; }
    // H1.0D.2: 96-byte normal+tangent frame block at the same logical b2 /
    // Vulkan push offset 128. Requires PipelineDesc::tangentFrameV1.
    virtual bool SetTangentFrameV1(CommandListHandle, const void*, std::uint32_t) { return false; }
    // BH-001C.5: 32-byte material block, separate from lighting + transforms.
    virtual bool SetMaterialV1(CommandListHandle, const void*, std::uint32_t) { return false; }
    // H0.1: bind a sampled RGBA8 2D image, already in ShaderRead state.
    // Requires PipelineDesc::sampledColorTextureV1; unsupported APIs refuse.
    virtual bool BindSampledColorTextureV1(CommandListHandle, TextureHandle) { return false; }
    // H0.1C.2: bind the explicitly declared graphics sampled 2D texture
    // by logical binding number, translated to tN/sN or set=0,binding=N.
    // Unsupported bindings/resource kinds fail instead of guessing.
    virtual bool BindGraphicsTexture2DV1(CommandListHandle, std::uint32_t,
                                         TextureHandle) { return false; }
    // H0.2B: bind a fragment TextureCube to a declared Cube resource slot.
    virtual bool BindGraphicsCubeV1(CommandListHandle, std::uint32_t,
                                    TextureHandle) { return false; }
    // H0.1C.3: descriptor-backed fragment uniform buffer (logical bN).
    // Requires a declared graphics uniform binding. Bind the entire buffer,
    // 256-byte aligned size in [256,16384] (native portable minimum limit).
    // The buffer must be immutable during in-flight use.
    virtual bool BindGraphicsUniformBufferV1(CommandListHandle, std::uint32_t,
                                             BufferHandle) { return false; }
    // Whole DeviceLocal uint32 structured buffer, explicit fragment-read state.
    virtual bool BindGraphicsStorageBufferV1(CommandListHandle,std::uint32_t,BufferHandle){return false;}
    virtual void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) = 0; // R32_UINT
    virtual void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) = 0;
    // Validated R32 triangle-list range, using the supplied index buffer.
    virtual bool DrawIndexedRangeV1(CommandListHandle,BufferHandle,std::uint32_t,std::uint32_t){return false;}
    // Hardware instanced draw (Tier 2+ Classic and above; Tier 1 Minimal may
    // loop or refuse honestly). Instance transforms live in a vertex-stream
    // slot 1 buffer (4x float4 rows = 64 bytes per instance) or bound storage.
    virtual void BindInstanceBuffer(CommandListHandle handle, BufferHandle buffer,
                                    std::uint32_t stride) = 0;
    virtual void DrawIndexedInstanced(CommandListHandle handle, std::uint32_t indexCount,
                                      std::uint32_t instanceCount,
                                      std::uint32_t firstInstance = 0) = 0;
    virtual void EndRenderPass(CommandListHandle handle) = 0;
    virtual void EndCommandList(CommandListHandle handle) = 0;

    // Discard an open or closed-but-unsubmitted encoder without executing it.
    // True means the backend restored its pre-recording state and may record
    // again. False means unsupported or recovery/device recreation required;
    // never submit the abandoned command list as a fallback.
    virtual bool AbortCommandList(CommandListHandle) { return false; }

    // --- submission & synchronization ---------------------------------------
    // Submit returns a monotonically increasing submission value. On
    // fence-backed backends it is associated with native completion; on
    // immediate/emulated backends it may be only a submission serial. It is
    // not proof of GPU completion. CompletedValue reports only known completed
    // work (0 when the backend cannot observe completion), and WaitForValue
    // proves completion only when SupportsCompletionWait() is true.
    virtual std::uint64_t Submit(CommandListHandle handle) = 0;
    // Issues a synchronization/submission serial without a command list.
    virtual std::uint64_t Signal() = 0;
    // Last value known complete; may conservatively be 0 on unsupported APIs.
    virtual std::uint64_t CompletedValue() const = 0;
    // True only for a value returned by Submit/Signal that this backend can
    // synchronously prove complete. Check SupportsCompletionWait() first.
    virtual bool WaitForValue(std::uint64_t fenceValue) = 0;

    // --- presentation -------------------------------------------------------
    virtual bool Present(SwapChainHandle handle) = 0;
    // Diagnostic-only: rotate the native frame slot after a completed
    // offscreen submission without acquiring or presenting a WSI image.
    virtual bool FinishOffscreenReplayFrameV1(std::uint64_t) { return false; }

    // Snapshot the actually exposed paths; never derive capabilities from the
    // aspirational family tier. The snapshot is cheap, immutable and portable.
    RuntimeCapabilitiesV1 RuntimeCapabilities() const noexcept {
        RuntimeCapabilitiesV1 result{true,Api(),CapabilityTier(),0};
        auto set=[&](RuntimeFeatureV1 f,bool yes){
            if(yes)result.features|=std::uint64_t(1)<<static_cast<unsigned>(f);
        };
        using F=RuntimeFeatureV1;
        set(F::BufferUpdates,SupportsBufferUpdates());set(F::InstanceStream,SupportsInstanceStream());
        set(F::CompletionWait,SupportsCompletionWait());set(F::GpuTimestamps,SupportsGpuTimestamps());
        set(F::OrderedBufferUpdates,SupportsOrderedBufferUpdatesV1());
        set(F::SampledDepth32,SupportsSampledDepth32V1());set(F::TextureMrt2,SupportsTextureMrtV1());
        set(F::TextureMrt3,SupportsTextureMrt3V1());set(F::TextureMrt4,SupportsTextureMrt4V1());
        set(F::DepthOnlyRegionPass,SupportsDepthOnlyRegionPassV1());set(F::Compute,SupportsCompute());
        set(F::ComputeSampledTexture,SupportsComputeSampledTexture2D());set(F::StorageBuffers,SupportsStorageBuffers());
        set(F::IndirectDraw,SupportsIndirectDraw());set(F::IndirectDrawCount,SupportsIndirectDrawCount());
        set(F::IndirectDispatch,SupportsIndirectDispatch());set(F::VertexIndexBufferRanges,SupportsVertexIndexBufferRangesV1());
        return result;
    }

    // --- verification readback (v1.4) ----------------------------------------
    // Copies a region of the swap chain's current image to host memory as
    // 8-bit RGBA (top-left origin, tightly packed, w*h*4 bytes). Call after
    // Submit (work complete via WaitForValue where the backend requires it)
    // and before Present where the backend's surface semantics demand it.
    // Verification consumers: the per-backend test suites assert rendered
    // pixels; browser-hosted backends may refuse honestly (their verification
    // reads pixels through the harness).
    virtual bool ReadSwapChainPixels(SwapChainHandle handle, std::uint32_t x, std::uint32_t y,
                                     std::uint32_t width, std::uint32_t height,
                                     std::vector<std::uint8_t>& outRgba) = 0;

    // True only when the backend has verified software-adapter identity
    // against platform metadata and the actual created device. False is not
    // a general proof of hardware execution (an adapter may be unclassified).
    virtual bool IsVerifiedSoftwareAdapterV1() const noexcept { return false; }
    // Rasterizer coordinate fractional precision for sampled depth tolerance.
    // Unknown/unreported is zero; do not infer from API family or tier.
    virtual std::uint32_t RasterSubpixelPrecisionBitsV1() const noexcept { return 0; }
};

// ---------------------------------------------------------------------------
// Backend factory. Returns nullptr (with reason in `outError`) when the
// requested backend is not yet migrated behind this contract, is not compiled
// into the binary, or cannot initialize on this machine.
// ---------------------------------------------------------------------------
std::unique_ptr<IDevice> CreateDevice(Api api, const DeviceDesc& desc, std::string& outError);

// Which families are compiled into this binary (may be fewer than the
// registry lists — the registry is the roadmap, this is the shipping truth).
std::vector<BackendInfo> CompiledBackends();

} // namespace black::rhi
