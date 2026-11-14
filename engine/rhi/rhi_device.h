#pragma once

// Black Engine RHI — device interface and backend factory.
//
// This is the frozen contract every graphics backend implements. It is
// platform-free (no windows.h) and deliberately small (afternoon pillar).
//
// IMPORTANT (honesty rule): as of 2026-11-13 this contract is FROZEN but no
// backend is migrated behind it yet. The existing verified D3D12 renderer
// (engine/renderer.h) becomes backend #1 in a follow-up increment. Until a
// backend is migrated, CreateDevice reports its absence honestly — it never
// returns a fake or half-working device.

#include "rhi_capabilities.h"
#include "rhi_types.h"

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
    // (ordinal in the backend's own enumeration). A backend that cannot honor
    // the hint fails with LastError — it never silently uses another GPU
    // (errors-are-data; the potato-tier verification depends on this honesty).
    const char* gpuHint = nullptr;
};

class IDevice {
public:
    virtual ~IDevice() = default;

    // --- identity -----------------------------------------------------------
    virtual Api Api() const noexcept = 0;
    virtual std::string_view BackendName() const noexcept = 0;
    virtual Tier CapabilityTier() const noexcept = 0; // tier the device actually delivers
    virtual std::string AdapterName() const = 0;      // for diagnostics surfaces
    // The shading language this backend ingests via CreateShader ("hlsl",
    // "glsl", "wgsl", ...). The renderer keeps one source per language and
    // supplies the matching variant.
    virtual std::string_view ShaderLanguage() const noexcept = 0;

    // --- errors as data (never dialogs) ------------------------------------
    virtual std::string LastError() const = 0;

    // --- resources ----------------------------------------------------------
    // Creation returns a null handle on failure; LastError() explains. Every
    // resource is generation-checked: destroying it invalidates all handles.
    virtual BufferHandle CreateBuffer(const BufferDesc& desc) = 0;
    // Updates a byte sub-range of a persistently mapped HostVisible buffer
    // in-place (zero allocation, zero command-list overhead). Returns false
    // if the buffer was not created with persistentMap = true or is out of bounds.
    virtual bool UpdateBuffer(BufferHandle handle, std::uint64_t offsetBytes,
                              const void* data, std::uint64_t sizeBytes) = 0;
    virtual TextureHandle CreateTexture(const TextureDesc& desc) = 0;
    // Ingests shading-language source (Direct3D backend: HLSL via the OS
    // compiler). Returns a null handle plus LastError() on compile failure;
    // the compiler diagnostic text is part of the error.
    virtual ShaderHandle CreateShader(ShaderStage stage, const void* source,
                                      std::uint64_t sourceSize, const char* entryPoint,
                                      const char* stageTarget) = 0;
    virtual PipelineHandle CreatePipeline(const PipelineDesc& desc) = 0;

    // Destruction is deferred and fence-safe by contract: the device holds
    // retired resources until submitted work provably no longer references
    // them (the engine's DeferredRetirement policy, per backend).
    virtual void Destroy(BufferHandle handle) = 0;
    virtual void Destroy(TextureHandle handle) = 0;
    virtual void Destroy(ShaderHandle handle) = 0;
    virtual void Destroy(PipelineHandle handle) = 0;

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
    virtual bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target,
                                 TextureHandle depth, const float clearColor[4]) = 0;
    virtual void SetViewport(CommandListHandle handle, std::uint32_t width, std::uint32_t height) = 0;
    virtual void SetPipeline(CommandListHandle handle, PipelineHandle pipeline) = 0;
    // One root-constant block per draw; byteSize must be 64 (16 floats).
    virtual void SetPushConstants(CommandListHandle handle, const void* data,
                                  std::uint32_t byteSize) = 0;
    virtual void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer,
                                  std::uint32_t stride) = 0;
    virtual void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) = 0; // R32_UINT
    virtual void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) = 0;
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

    // --- submission & synchronization ---------------------------------------
    // Submit returns the fence value the completed work will signal. Callers
    // use it with the engine's retirement queue; TimelineFences backends map
    // it onto native timeline semaphores, binary-fence backends emulate.
    virtual std::uint64_t Submit(CommandListHandle handle) = 0;
    virtual std::uint64_t Signal() = 0;
    virtual std::uint64_t CompletedValue() const = 0;
    virtual bool WaitForValue(std::uint64_t fenceValue) = 0; // host wait

    // --- presentation -------------------------------------------------------
    virtual bool Present(SwapChainHandle handle) = 0;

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
