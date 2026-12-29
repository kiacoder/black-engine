// Black Engine RHI — Direct3D 9 backend (the ancient Minimal tier, Api::
// Direct3D at generation {9,0}; contract v1.5).
//
// Article Zero: d3d9.dll ships with every Windows installation back to
// Windows XP; d3dcompiler_47.dll compiles the SM 2.0/3.0 shaders (OS
// components — the same boundary as d3d12.dll). We ship zero compilers and
// zero runtime code.
//
// Honest Minimal tier: indexed triangles and present — no instancing, no
// MRT, no compute (registry is normative). v1 realizations:
//  - The 64-byte push-constant block feeds SetVertexShaderConstantF(0..15).
//  - Buffers are drawn from UP pointers (DrawIndexedPrimitiveUP) — the
//    backend stores the CPU-side data; index buffers convert R32_UINT to
//    D3DFMT_INDEX16 at creation because D3D9 UP draws only accept 16-bit
//    indices (values > 65535 are refused with LastError, never truncated).
//  - Depth32_Float requests are served by the device's auto-depth-stencil
//    as D3DFMT_D24S8 — D3D9 has no float depth and D24S8 is the universally
//    supported auto-depth format. The substitution is a documented D3D9
    // realization, surfaced in BackendName() — never claimed as float depth.
//  - Synchronization: D3D9 has no completion fence/query in this backend.
//    Submit/Signal advance submission serials only; CompletedValue reports 0
//    and WaitForValue refuses to claim that Present proves GPU completion.
//  - ReadSwapChainPixels: GetBackBuffer → StretchRect to an offscreen
//    A8R8G8B8 sysmem surface → LockRect; ARGB bytes are reordered to RGBA.

#include "rhi_d3d9.h"
#include "rhi_slot_table.h"
#include "rhi_capabilities.h"

#include <d3d9.h>
#include <d3dcompiler.h>

#include <wrl/client.h>

#include <array>
#include <cstring>
#include <string>
#include <vector>

namespace black::rhi {

using Microsoft::WRL::ComPtr;

namespace {

constexpr UINT kBackBufferCount = 1;

struct Vertex {
    float position[3];
    float color[3];
};

// Canonical D3D9 SM 3.0 sources — MUST stay byte-identical to the
// "hlsl-d3d9" entries in Renderer::Impl::kShaderSources (engine/renderer.cpp).
constexpr char kCanonicalVertex[] = R"(
float4x4 worldViewProjection : register(c0);
struct VertexInput { float3 position : POSITION; float3 color : COLOR; };
struct PixelInput { float4 position : POSITION; float3 color : COLOR; };
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    output.position = mul(float4(input.position, 1.0), worldViewProjection);
    output.color = input.color;
    return output;
}
)";
constexpr char kCanonicalPixel[] = R"(
struct PixelInput { float4 position : POSITION; float3 color : COLOR; };
float4 PSMain(PixelInput input) : COLOR0 { return float4(input.color, 1.0); }
)";

std::string WideToUtf8(const wchar_t* text) {
    if (!text) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<size_t>(length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), length, nullptr, nullptr);
    return result;
}

// Generation-checked slot storage (index 0 = null handle) — same pattern as
// the shipped backends (contract §3.1 tracks graduating this shared type).
using detail::SlotTable;
using detail::InvalidSlotHandle;

class D3D9Device final : public IDevice {
public:
    explicit D3D9Device(D3D9RecoveryTestProbeV1* probe = nullptr) noexcept : probe_(probe) {}
    ~D3D9Device() override = default;

    bool Initialize(const DeviceDesc& initDesc) {
        gpuHint_ = initDesc.gpuHint ? initDesc.gpuHint : "";
        d3d9_ = Direct3DCreate9(D3D_SDK_VERSION);
        if (!d3d9_) return FailText("Direct3DCreate9 failed (d3d9.dll runtime missing?)");

        // gpuHint adapter selection (v1.4 contract): match by vendor id, refuse
        // honestly when no adapter matches — never silent fallback.
        const UINT adapterCount = d3d9_->GetAdapterCount();
        int chosen = -1;
        if (!gpuHint_.empty()) {
            const bool wantIntel = gpuHint_ == "intel" || gpuHint_ == "igpu";
            const bool wantNvidia = gpuHint_ == "nvidia";
            const bool wantAmd = gpuHint_ == "amd";
            constexpr UINT kIntelVendorId = 0x8086;
            constexpr UINT kNvidiaVendorId = 0x10DE;
            constexpr UINT kAmdVendorId = 0x1002;
            for (UINT i = 0; i < adapterCount; ++i) {
                D3DADAPTER_IDENTIFIER9 id{};
                if (FAILED(d3d9_->GetAdapterIdentifier(i, 0, &id))) continue;
                const bool match = (wantIntel && id.VendorId == kIntelVendorId) ||
                                   (wantNvidia && id.VendorId == kNvidiaVendorId) ||
                                   (wantAmd && id.VendorId == kAmdVendorId);
                if (match) { chosen = static_cast<int>(i); break; }
            }
            if (chosen < 0)
                return FailText(("No D3D9 adapter matches gpuHint \"" + gpuHint_ + "\"").c_str());
        } else {
            chosen = D3DADAPTER_DEFAULT;
        }
        adapter_ = chosen;

        D3DADAPTER_IDENTIFIER9 identifier{};
        if (FAILED(d3d9_->GetAdapterIdentifier(adapter_, 0, &identifier)))
            return FailText("GetAdapterIdentifier failed");
        adapterName_ = std::string("Direct3D 9 | ") + identifier.Description;

        D3DDISPLAYMODE mode{};
        if (FAILED(d3d9_->GetAdapterDisplayMode(adapter_, &mode)))
            return FailText("GetAdapterDisplayMode failed");
        presentParams_.BackBufferWidth = initDesc.surfaceWidth;
        presentParams_.BackBufferHeight = initDesc.surfaceHeight;
        presentParams_.BackBufferFormat = mode.Format;
        presentParams_.BackBufferCount = kBackBufferCount;
        presentParams_.EnableAutoDepthStencil = TRUE;
        // D3D9 realization note: D24S8 is the universally supported auto-depth
        // format (D32 requests are served by it — see file header).
        presentParams_.AutoDepthStencilFormat = D3DFMT_D24S8;
        presentParams_.Windowed = TRUE;
        presentParams_.SwapEffect = D3DSWAPEFFECT_COPY;
        presentParams_.hDeviceWindow = static_cast<HWND>(initDesc.nativeWindow);
        presentParams_.PresentationInterval = initDesc.vsync ? D3DPRESENT_INTERVAL_ONE
                                                             : D3DPRESENT_INTERVAL_IMMEDIATE;
        const DWORD behavior = D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE;
        auto initialParams = presentParams_; // CreateDevice may mutate its in/out parameters.
        if (FAILED(d3d9_->CreateDevice(adapter_, D3DDEVTYPE_HAL,
                                       static_cast<HWND>(initDesc.nativeWindow),
                                       behavior, &initialParams, &device_)))
            return FailText("CreateDevice failed (D3D9 HAL device unavailable)");
        width_ = initDesc.surfaceWidth;
        height_ = initDesc.surfaceHeight;
        vsync_ = initDesc.vsync;
        ownerThread_ = GetCurrentThreadId();
        initialized_ = true;
        return true;
    }

    // --- IDevice: identity ---------------------------------------------------
    black::rhi::Api Api() const noexcept override { return Api::Direct3D; }
    std::string_view BackendName() const noexcept override { return "Direct3D 9"; }
    Tier CapabilityTier() const noexcept override { return Tier::Minimal; }
    std::string AdapterName() const override { return adapterName_; }
    std::string_view ShaderLanguage() const noexcept override { return "hlsl-d3d9"; }
    std::string LastError() const override { return lastError_; }
    bool SupportsBufferUpdates() const noexcept override { return false; }
    bool SupportsInstanceStream() const noexcept override { return false; }
    // The emulated submission counter and Present ordering do not prove that
    // the GPU has completed reading a buffer; never advertise a host wait.
    bool SupportsCompletionWait() const noexcept override { return false; }

    // --- IDevice: swap chain -------------------------------------------------
    SwapChainHandle CreateSwapChain(const DeviceDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!EnsureReady(desc.surfaceWidth, desc.surfaceHeight, desc.vsync))
            return {};
        return SwapChainHandle(Handle{1, 1}); // the device owns its swap chain
    }

    bool ResizeSwapChain(std::uint32_t width, std::uint32_t height) override {
        if (!width || !height) return true;
        // The accepted extent changes only after native Reset succeeds.
        return EnsureReady(width, height, vsync_, true);
    }

    // --- IDevice: resources --------------------------------------------------
    BufferHandle CreateBuffer(const BufferDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.sizeBytes || !desc.usage) return FailHandle("CreateBuffer: zero size or usage");
        if (desc.persistentMap)
            return FailHandle("CreateBuffer: D3D9 does not support updateable buffers");
        const bool isIndex = (desc.usage & static_cast<std::uint16_t>(BufferUsage::Index)) != 0;
        BufferEntry entry;
        entry.sizeBytes = desc.sizeBytes;
        if (desc.initialData) {
            entry.data.assign(static_cast<const std::uint8_t*>(desc.initialData),
                              static_cast<const std::uint8_t*>(desc.initialData) + desc.sizeBytes);
        } else {
            entry.data.assign(desc.sizeBytes, 0);
        }
        if (isIndex) {
            // D3D9 UP draws accept only 16-bit indices; convert and refuse
            // honestly when a vertex index exceeds 65535 (never truncate).
            const auto count = desc.sizeBytes / sizeof(std::uint32_t);
            if (!desc.initialData)
                return FailHandle("CreateBuffer: index buffer requires initialData", E_FAIL);
            entry.indices16.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                std::uint32_t index = 0;
                std::memcpy(&index, static_cast<const std::uint8_t*>(desc.initialData) + i * sizeof(std::uint32_t),
                            sizeof(std::uint32_t));
                if (index > 0xFFFF)
                    return FailHandle("CreateBuffer: D3D9 UP draws accept only 16-bit indices "
                                      "(a vertex index exceeds 65535)", E_INVALIDARG);
                entry.indices16.push_back(static_cast<std::uint16_t>(index));
            }
            entry.data.assign(reinterpret_cast<const std::uint8_t*>(entry.indices16.data()),
                              reinterpret_cast<const std::uint8_t*>(entry.indices16.data()) +
                                  entry.indices16.size() * sizeof(std::uint16_t));
            entry.sizeBytes = entry.indices16.size() * sizeof(std::uint16_t);
        }
        return buffers_.Add(std::move(entry));
    }

    bool UpdateBuffer(BufferHandle, std::uint64_t, const void*, std::uint64_t) override {
        return FailText("UpdateBuffer: not supported on Tier 1 Minimal D3D9");
    }

    TextureHandle CreateTexture(const TextureDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        // H0.2B is native D3D12/Vulkan only; do not silently convert a
        // requested cube or mip chain into a single-layer legacy texture.
        if (desc.dimension != TextureDimensionV1::Texture2D || desc.mipLevels != 1)
            return FailHandle("CreateTexture: cube/mip resources unsupported on this backend");
        if (!(desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)))
            return FailHandle("CreateTexture: only DepthStencil supported in v1");
        // D3D9 realization: depth comes from the device's auto-depth-stencil
        // (D24S8 — see the file header). The handle is fixed and valid.
        return textures_.Add(TextureEntry{});
    }

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        (void)stageTarget; // Minimal tier: SM 3.0/2.0 profile is chosen by stage, not per-target.
        if (!initialized_) return FailHandle("Device not initialized");
        if (!source || !sourceSize) return FailHandle("CreateShader: missing source");
        const char* text = static_cast<const char*>(source);
        const std::uint64_t length = std::strlen(text);
        if (length != sourceSize && length + 1 != sourceSize)
            return FailHandle("CreateShader: source size mismatch");
        const char* canonical = stage == ShaderStage::Vertex ? kCanonicalVertex : kCanonicalPixel;
        if (length != std::strlen(canonical) || std::memcmp(text, canonical, length) != 0) {
            lastError_ = "CreateShader: source is not the canonical D3D9 HLSL v1 shader";
            return {};
        }
        // SM 3.0 first (the OS compiler supports 3_0 on any D3D9 HAL that can
        // run it); SM 2.0 fallback keeps truly ancient hardware honest.
        const char* targets[] = {"vs_3_0", "ps_3_0", "vs_2_0", "ps_2_0"};
        ComPtr<ID3DBlob> blob;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = E_FAIL;
        if (stage == ShaderStage::Vertex) {
            hr = D3DCompile(text, length, "BlackEngineD3D9", nullptr, nullptr, entryPoint,
                            targets[0], D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &errors);
            if (FAILED(hr)) {
                hr = D3DCompile(text, length, "BlackEngineD3D9", nullptr, nullptr, entryPoint,
                                targets[2], D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &errors);
            }
        } else {
            hr = D3DCompile(text, length, "BlackEngineD3D9", nullptr, nullptr, entryPoint,
                            targets[1], D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &errors);
            if (FAILED(hr)) {
                hr = D3DCompile(text, length, "BlackEngineD3D9", nullptr, nullptr, entryPoint,
                                targets[3], D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &errors);
            }
        }
        if (FAILED(hr)) {
            std::string message = "Compile D3D9 shader: ";
            if (errors && errors->GetBufferPointer())
                message += std::string(static_cast<const char*>(errors->GetBufferPointer()),
                                       std::min<size_t>(errors->GetBufferSize(), 400));
            lastError_ = message;
            return {};
        }
        return shaders_.Add(ShaderEntry{blob, stage});
    }

    PipelineHandle CreatePipeline(const PipelineDesc& desc) override {
        if(desc.fillModeV1!=GraphicsFillModeV1::Solid)return FailHandle("CreatePipeline: fill mode unsupported");
        if(desc.depthEqualV1)return FailHandle("CreatePipeline: depth equality unsupported");
        if (!initialized_) return FailHandle("Device not initialized");
        // H3.6B-007: only D3D12/Vulkan implement opt-in RGB-only writes.
        // Other backends must refuse rather than silently ignore the mask.
        if (desc.colorWriteMaskV1 != 0xFu)
            return FailHandle("CreatePipeline: color write mask V1 unsupported");
        // H0.1C.2 native-only for now: never silently accept an unbound
        // versioned graphics resource layout on a reduced backend.
        if (desc.graphicsResourceLayoutV1)
            return FailHandle("CreatePipeline: graphics resource layout V1 unsupported on this backend");
        if (!EnsureReady(width_, height_, vsync_)) return {};
        const ShaderEntry* vertex = shaders_.Get(desc.vertexShader);
        const ShaderEntry* pixel = shaders_.Get(desc.pixelShader);
        if (!vertex || !pixel || vertex->stage != ShaderStage::Vertex ||
            pixel->stage != ShaderStage::Pixel)
            return FailHandle("CreatePipeline: invalid shader handles or stages");
        // Build into a local owning entry. A failed creation cannot replace
        // another pipeline's objects or publish a partially built handle.
        PipelineEntry entry;
        if (FAILED(device_->CreateVertexShader(
                reinterpret_cast<const DWORD*>(vertex->blob->GetBufferPointer()), entry.vertex.GetAddressOf())))
            return FailHandle("CreateVertexShader", E_FAIL);
        if (FAILED(device_->CreatePixelShader(
                reinterpret_cast<const DWORD*>(pixel->blob->GetBufferPointer()), entry.pixel.GetAddressOf())))
            return FailHandle("CreatePixelShader", E_FAIL);
        // Vertex declaration: D3D9 routes stream data to shader inputs through
        // a declaration (no FVF shortcut for shader pipelines) — without it the
        // shader reads garbage and the triangle degenerates (found by pixel
        // verification).
        const D3DVERTEXELEMENT9 elements[] = {
            {0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
            {0, 12, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
            D3DDECL_END(),
        };
        if (FAILED(device_->CreateVertexDeclaration(elements, entry.declaration.GetAddressOf())))
            return FailHandle("CreateVertexDeclaration", E_FAIL);
        return pipelines_.Add(std::move(entry));
    }

    using IDevice::Destroy;
    void Destroy(TextureHeapHandle handle) override {
        if (handle) lastError_ = "Destroy: texture heaps unsupported by this backend";
    }
    void Destroy(ComputePipelineHandle handle) override {
        if (handle) lastError_ = "Destroy: compute pipelines unsupported by this backend";
    }
    void Destroy(BufferHandle handle) override {
        BufferEntry entry;
        if (buffers_.Take(handle, entry)) entry.indices16.clear();
    }
    void Destroy(TextureHandle handle) override { TextureEntry entry; (void)textures_.Take(handle, entry); }
    void Destroy(ShaderHandle handle) override {
        ShaderEntry entry;
        if (shaders_.Take(handle, entry)) entry.blob.Reset();
    }
    void Destroy(PipelineHandle handle) override {
        PipelineEntry entry;
        if (!pipelines_.Take(handle, entry)) return;
        // The entry's ComPtrs own exactly one reference each. Destruction
        // releases those references once; D3D9 separately owns bound state.
        if (activePipeline_ == handle) activePipeline_ = {};
        // Do not touch the objects owned by any surviving pipeline.
    }

    // --- IDevice: command encoding (immediate-mode emulation, contract §7) ---
    CommandListHandle BeginCommandList() override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (sceneOpen_) return FailHandle("BeginCommandList: scene already open");
        // Poll once, never wait/spin on a lost device. The caller's next frame
        // is the next recovery attempt; no resize or device recreation needed.
        if (!EnsureReady(width_, height_, vsync_)) return {};
        return CommandListHandle(Handle{1, 1});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        (void)depth; // Minimal tier: the auto-depth-stencil surface is fixed at device creation.
        if (!ValidCommandList(handle) || target != SwapChainHandle(Handle{1, 1}))
            return FailText("BeginRenderPass: invalid command list or target");
        if (sceneOpen_) return FailText("BeginRenderPass: scene already open");
        const HRESULT begin = device_->BeginScene();
        if (FAILED(begin)) return ReportNativeFailure("BeginScene", begin);
        sceneOpen_ = true;
        // Clear color (ARGB DWORD from the float clear color) and depth.
        const DWORD clearArgb =
            (static_cast<DWORD>(clearColor[3] * 255.0f + 0.5f) << 24) |
            (static_cast<DWORD>(clearColor[0] * 255.0f + 0.5f) << 16) |
            (static_cast<DWORD>(clearColor[1] * 255.0f + 0.5f) << 8) |
            static_cast<DWORD>(clearColor[2] * 255.0f + 0.5f);
        device_->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, clearArgb, 1.0f, 0);
        return true;
    }

    void SetViewport(CommandListHandle handle, std::uint32_t width, std::uint32_t height) override {
        if (!ValidCommandList(handle)) return;
        const D3DVIEWPORT9 viewport{0, 0, width, height, 0.0f, 1.0f};
        device_->SetViewport(&viewport);
    }

    void SetPipeline(CommandListHandle handle, PipelineHandle pipelineHandle) override {
        if (!ValidCommandList(handle)) return;
        activePipeline_ = {};
        const PipelineEntry* entry = pipelines_.Get(pipelineHandle);
        if (!entry) { lastError_ = "SetPipeline: invalid pipeline"; return; }
        if (FAILED(device_->SetVertexShader(entry->vertex.Get())) ||
            FAILED(device_->SetPixelShader(entry->pixel.Get())) ||
            FAILED(device_->SetVertexDeclaration(entry->declaration.Get()))) {
            lastError_ = "SetPipeline: shader/declaration state failed";
            return;
        }
        activePipeline_ = pipelineHandle;
    }

    void SetPushConstants(CommandListHandle handle, const void* data, std::uint32_t byteSize) override {
        if (!ValidCommandList(handle)) return;
        if (!data || byteSize != 64) { lastError_ = "SetPushConstants: expected 64 bytes"; return; }
        // Row-major rows feed four consecutive c-registers each: c0..c15.
        device_->SetVertexShaderConstantF(0, static_cast<const float*>(data), 16);
    }

    void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer, std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        if (stride != sizeof(float) * 6) { lastError_ = "BindVertexBuffer: fixed 24-byte layout expected"; return; }
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindVertexBuffer: invalid handle"; return; }
        vertexData_ = entry->data.data();
        vertexStride_ = stride;
    }

    void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) override {
        if (!ValidCommandList(handle)) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindIndexBuffer: invalid handle"; return; }
        indexData_ = entry->indices16.data();
        indexCount_ = static_cast<std::uint32_t>(entry->indices16.size());
    }

    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        if (!ValidCommandList(handle)) return;
        if (!pipelines_.Get(activePipeline_)) { lastError_ = "DrawIndexed: no valid pipeline bound"; return; }
        if (!indexData_ || !vertexData_) { lastError_ = "DrawIndexed: missing bindings"; return; }
        if (indexCount > indexCount_) { lastError_ = "DrawIndexed: count exceeds bound index data"; return; }
        if (FAILED(device_->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0,
                                                   static_cast<UINT>(indexCount_ ? indexCount_ : 0),
                                                   indexCount / 3, indexData_, D3DFMT_INDEX16,
                                                   vertexData_, vertexStride_))) {
            lastError_ = "DrawIndexedPrimitiveUP failed";
        }
    }

    void BindInstanceBuffer(CommandListHandle handle, BufferHandle, std::uint32_t) override {
        if (!ValidCommandList(handle)) return;
        // Tier 1 Minimal: D3D9 UP path does not use stream-1 instance buffers.
    }

    void DrawIndexedInstanced(CommandListHandle handle, std::uint32_t indexCount,
                              std::uint32_t instanceCount,
                              std::uint32_t firstInstance = 0) override {
        if (!ValidCommandList(handle) || !instanceCount) return;
        (void)firstInstance;
        for (std::uint32_t i = 0; i < instanceCount; ++i) DrawIndexed(handle, indexCount);
    }

    void EndRenderPass(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        if (!sceneOpen_) return;
        const HRESULT end = device_->EndScene();
        sceneOpen_ = false;
        if (FAILED(end)) (void)ReportNativeFailure("EndScene", end);
    }

    void EndCommandList(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
    }

    // --- IDevice: submission & synchronization -------------------------------
    std::uint64_t Submit(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) { lastError_ = "Submit: invalid command list"; return 0; }
        return ++submittedFrames_;
    }
    std::uint64_t Signal() override { return ++submittedFrames_; }
    std::uint64_t CompletedValue() const override {
        // D3D9 has no completion fence/query in this backend.
        return 0;
    }
    bool WaitForValue(std::uint64_t fenceValue) override {
        (void)fenceValue;
        return FailText("WaitForValue: D3D9 does not expose a GPU-completion fence");
    }

    // --- IDevice: presentation ----------------------------------------------
    bool Present(SwapChainHandle handle) override {
        if (handle != SwapChainHandle(Handle{1, 1})) return FailText("Present: invalid swap chain");
        if (!initialized_ || ownerThread_ != GetCurrentThreadId()) return FailText("Present: wrong device thread");
        if (sceneOpen_) return FailText("Present: scene still open");
        if (deviceLost_ || resetting_) return FailText("D3D9 recovery pending: present refused until pre-frame poll");
        HRESULT result;
        if (probe_ && probe_->loseNextPresent) {
            probe_->loseNextPresent = false;
            simulatedLoss_ = true;
            result = D3DERR_DEVICELOST;
        } else {
            result = device_->Present(nullptr, nullptr, nullptr, nullptr);
        }
        if (FAILED(result)) return ReportNativeFailure("Present", result);
        return true;
    }

    // --- IDevice: verification readback (v1.4) -------------------------------
    bool ReadSwapChainPixels(SwapChainHandle handle, std::uint32_t x, std::uint32_t y,
                             std::uint32_t width, std::uint32_t height,
                             std::vector<std::uint8_t>& outRgba) override {
        if (handle != SwapChainHandle(Handle{1, 1})) return FailText("ReadSwapChainPixels: invalid swap chain");
        if (!width || !height) return FailText("ReadSwapChainPixels: empty region");
        if (!initialized_ || ownerThread_ != GetCurrentThreadId()) return FailText("ReadSwapChainPixels: wrong device thread");
        if (deviceLost_ || resetting_) return FailText("D3D9 recovery pending: readback refused");
        ComPtr<IDirect3DSurface9> backBuffer;
        if (FAILED(device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, backBuffer.ReleaseAndGetAddressOf())))
            return FailText("ReadSwapChainPixels: GetBackBuffer failed");
        D3DSURFACE_DESC backDesc{};
        backBuffer->GetDesc(&backDesc);
        if (x + width > backDesc.Width || y + height > backDesc.Height)
            return FailText("ReadSwapChainPixels: region outside the back buffer");

        ComPtr<IDirect3DSurface9> sysmem;
        if (FAILED(device_->CreateOffscreenPlainSurface(backDesc.Width, backDesc.Height,
                                                        backDesc.Format, D3DPOOL_SYSTEMMEM,
                                                        &sysmem, nullptr)))
            return FailText("ReadSwapChainPixels: CreateOffscreenPlainSurface failed");
        if (FAILED(device_->GetRenderTargetData(backBuffer.Get(), sysmem.Get())))
            return FailText("ReadSwapChainPixels: GetRenderTargetData failed");
        D3DLOCKED_RECT locked{};
        if (FAILED(sysmem->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
            return FailText("ReadSwapChainPixels: LockRect failed");

        outRgba.assign(static_cast<std::size_t>(width) * height * 4, 0);
        const auto* base = static_cast<const std::uint8_t*>(locked.pBits);
        for (std::uint32_t row = 0; row < height; ++row) {
            const auto* source = base + static_cast<std::size_t>(y + row) * locked.Pitch +
                                 static_cast<std::size_t>(x) * 4;
            auto* out = outRgba.data() + static_cast<std::size_t>(row) * width * 4;
            for (std::uint32_t col = 0; col < width; ++col) {
                // A8R8G8B8 memory order = B,G,R,A — reorder to RGBA.
                out[col * 4 + 0] = source[col * 4 + 2];
                out[col * 4 + 1] = source[col * 4 + 1];
                out[col * 4 + 2] = source[col * 4 + 0];
                out[col * 4 + 3] = source[col * 4 + 3];
            }
        }
        sysmem->UnlockRect();
        return true;
    }

private:
    struct BufferEntry {
        std::vector<std::uint8_t> data;
        std::vector<std::uint16_t> indices16;
        std::uint64_t sizeBytes = 0;
    };
    struct TextureEntry {};
    struct ShaderEntry { ComPtr<ID3DBlob> blob; ShaderStage stage; };
    struct PipelineEntry {
        ComPtr<IDirect3DVertexShader9> vertex;
        ComPtr<IDirect3DPixelShader9> pixel;
        ComPtr<IDirect3DVertexDeclaration9> declaration;
    };

    void ClearBindings() noexcept {
        activePipeline_ = {};
        vertexData_ = nullptr;
        vertexStride_ = 0;
        indexData_ = nullptr;
        indexCount_ = 0;
    }

    bool ReportNativeFailure(const char* operation, HRESULT hr) {
        if (hr == D3DERR_DEVICELOST || hr == D3DERR_DEVICENOTRESET) {
            deviceLost_ = true;
            ClearBindings();
            lastError_ = std::string("D3D9 recovery pending: ") + operation +
                (hr == D3DERR_DEVICELOST ? " reported DEVICELOST" : " reported DEVICENOTRESET");
        } else {
            lastError_ = std::string("D3D9 ") + operation + " failed (HRESULT " +
                std::to_string(static_cast<long>(hr)) + ")";
        }
        return false;
    }

    HRESULT CooperativeLevel() {
        if (probe_ && simulatedLoss_) {
            if (probe_->lostPollsRemaining) {
                --probe_->lostPollsRemaining;
                return D3DERR_DEVICELOST;
            }
            return D3DERR_DEVICENOTRESET;
        }
        return device_->TestCooperativeLevel();
    }

    bool EnsureReady(std::uint32_t width, std::uint32_t height, bool vsync, bool forceReset = false) {
        if (!initialized_ || ownerThread_ != GetCurrentThreadId())
            return FailText("D3D9 recovery: wrong device thread");
        if (resetting_) return FailText("D3D9 recovery pending: reentrant reset refused");
        const HRESULT cooperative = CooperativeLevel();
        if (cooperative == D3DERR_DEVICELOST)
            return ReportNativeFailure("TestCooperativeLevel", cooperative);
        if (cooperative != D3D_OK && cooperative != D3DERR_DEVICENOTRESET)
            return ReportNativeFailure("TestCooperativeLevel", cooperative);
        const bool changed = width != width_ || height != height_ || vsync != vsync_;
        if (cooperative == D3D_OK && !deviceLost_ && !forceReset && !changed)
            return true;
        if (sceneOpen_) return FailText("D3D9 recovery pending: reset refused inside open scene");
        if (!width || !height) return FailText("D3D9 recovery: invalid extent");

        // No explicit default-pool resources survive between calls: buffers
        // are CPU-owned, depth uses the implicit auto surface, readbacks own
        // temporary surface references, and shader/declaration COM objects
        // survive native D3D9 Reset. Invalidate all cached immediate bindings.
        ClearBindings();
        deviceLost_ = true;
        auto params = presentParams_;
        params.BackBufferWidth = width;
        params.BackBufferHeight = height;
        params.BackBufferCount = kBackBufferCount;
        params.BackBufferFormat = D3DFMT_UNKNOWN; // windowed: actual desktop format
        params.PresentationInterval = vsync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
        const auto accepted = params; // Reset can mutate the in/out structure.
        struct Guard { bool& flag; ~Guard() { flag = false; } } guard{resetting_};
        resetting_ = true;
        HRESULT reset;
        if (probe_) ++probe_->resetAttempts;
        if (probe_ && simulatedLoss_ && probe_->failNextReset) {
            probe_->failNextReset = false;
            reset = D3DERR_DEVICELOST;
        } else {
            reset = device_->Reset(&params);
            if (SUCCEEDED(reset) && probe_) ++probe_->nativeResets;
        }
        if (FAILED(reset)) return ReportNativeFailure("Reset", reset);
        presentParams_ = accepted;
        width_ = width;
        height_ = height;
        vsync_ = vsync;
        deviceLost_ = false;
        simulatedLoss_ = false;
        lastError_.clear();
        return true;
    }

    bool ValidCommandList(CommandListHandle handle) const {
        return initialized_ && !deviceLost_ && !resetting_ &&
            ownerThread_ == GetCurrentThreadId() && handle == CommandListHandle(Handle{1, 1});
    }
    bool FailText(const char* text) { lastError_ = text; return false; }
    InvalidSlotHandle FailHandle(const char* text) { lastError_ = text; return {}; }
    InvalidSlotHandle FailHandle(const char* text, HRESULT) { lastError_ = text; return {}; }

    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool initialized_ = false;
    bool deviceLost_ = false, resetting_ = false, sceneOpen_ = false;
    bool simulatedLoss_ = false;
    DWORD ownerThread_ = 0;
    D3D9RecoveryTestProbeV1* probe_ = nullptr;
    bool vsync_ = true;
    UINT adapter_ = D3DADAPTER_DEFAULT;
    std::string gpuHint_;
    std::string adapterName_;
    std::string lastError_;
    std::uint64_t submittedFrames_ = 0;

    ComPtr<IDirect3D9> d3d9_;
    ComPtr<IDirect3DDevice9> device_;
    D3DPRESENT_PARAMETERS presentParams_{};
    PipelineHandle activePipeline_{};

    SlotTable<BufferEntry, BufferHandle> buffers_;
    SlotTable<TextureEntry, TextureHandle> textures_;
    SlotTable<ShaderEntry, ShaderHandle> shaders_;
    SlotTable<PipelineEntry, PipelineHandle> pipelines_;

    const std::uint8_t* vertexData_ = nullptr;
    std::uint32_t vertexStride_ = 0;
    const std::uint16_t* indexData_ = nullptr;
    std::uint32_t indexCount_ = 0;
};

} // namespace

std::unique_ptr<IDevice> CreateD3D9Device(const DeviceDesc& desc, std::string& outError) {
    auto device = std::make_unique<D3D9Device>();
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

std::unique_ptr<IDevice> CreateD3D9DeviceForRecoveryTestV1(
    const DeviceDesc& desc, std::string& outError, D3D9RecoveryTestProbeV1& probe) {
    auto device = std::make_unique<D3D9Device>(&probe);
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

} // namespace black::rhi
