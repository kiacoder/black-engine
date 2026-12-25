// Black Engine RHI — Direct3D 11 backend (the fallback tier, Api::Direct3D at
// generation {11,0}; ApiVersion carries the generation, contract v1.5).
//
// Article Zero: d3d11.dll and d3dcompiler_47.dll are OS components — the same
// boundary as d3d12.dll. We ship zero compilers and zero runtime code.
//
// Honest emulation (contract §7): D3D11 is an immediate-context API, so
// the IDevice command-list surface executes inline and Submit advances only
// a submission serial. D3D11 has no completion query in this backend;
// SupportsCompletionWait() is false, CompletedValue() reports no known
// completion, and WaitForValue() refuses to treat Flush as a GPU wait.
// Push constants (the 64-byte WVP block) map to a dynamic constant buffer
// via Map(WRITE_DISCARD) — same broad role the WebGL backend fills with a UBO.
//
// Feature levels: creation cascades 11_1 → 11_0 → 10_1 → 10_0; the tier and
// backend name report the feature level actually obtained (11_1+ Advanced,
// 11_0 Modern, 10_x Classic per the normative registry). Feature level 10_x
// requires DXGI_SWAP_EFFECT_SEQUENTIAL (FLIP needs Windows 8+); recorded
// honestly in CreateSwapChain.

#include "rhi_d3d11.h"
#include "rhi_capabilities.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <array>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace black::rhi {
namespace {

constexpr UINT kBackBufferCount = 1; // DISCARD swap chains own a single back buffer

struct Vertex {
    float position[3];
    float color[3];
};

template <std::size_t N>
std::string AdapterDescriptionUtf8(const wchar_t (&text)[N]) {
    std::size_t count = 0;
    while (count < N && text[count] != L'\0') ++count;
    if (count == 0 || count == N) return {};
    const int chars = static_cast<int>(count);
    const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                           text, chars, nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                            text, chars, result.data(), length, nullptr, nullptr) != length)
        return {};
    return result;
}

std::string ReadAdapterName(IDXGIAdapter* adapter) {
    DXGI_ADAPTER_DESC desc{};
    if (!adapter || FAILED(adapter->GetDesc(&desc))) return {};
    return AdapterDescriptionUtf8(desc.Description);
}

DXGI_FORMAT ToDxgiFormat(TextureFormat format) {
    switch (format) {
    case TextureFormat::RGBA8_Unorm: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case TextureFormat::BGRA8_Unorm: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case TextureFormat::RGBA16_Float: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case TextureFormat::R32_Float: return DXGI_FORMAT_R32_FLOAT;
    case TextureFormat::Depth32_Float: return DXGI_FORMAT_D32_FLOAT;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}

// Generation-checked slot storage (index 0 = null handle) — same pattern as
// the shipped backends (contract §3.1 tracks graduating this shared type).
template <typename T>
class SlotTable {
public:
    Handle Add(T&& value) {
        std::uint32_t slotIndex;
        if (!freeList_.empty()) {
            slotIndex = freeList_.back();
            freeList_.pop_back();
        } else {
            slotIndex = static_cast<std::uint32_t>(slots_.size());
            slots_.emplace_back();
        }
        Slot& slot = slots_[slotIndex];
        slot.value = std::move(value);
        slot.occupied = true;
        return Handle{slotIndex + 1, slot.generation};
    }

    T* Get(Handle handle) {
        if (handle.index == 0 || handle.index > slots_.size()) return nullptr;
        Slot& slot = slots_[handle.index - 1];
        if (!slot.occupied || slot.generation != handle.generation) return nullptr;
        return &slot.value;
    }

    bool Take(Handle handle, T& out) {
        T* value = Get(handle);
        if (!value) return false;
        out = std::move(*value);
        Slot& slot = slots_[handle.index - 1];
        slot.occupied = false;
        slot.value = T{};
        ++slot.generation;
        freeList_.push_back(handle.index - 1);
        return true;
    }

private:
    struct Slot {
        T value{};
        std::uint32_t generation = 1;
        bool occupied = false;
    };
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> freeList_;
};

class D3D11Device final : public IDevice {
public:
    ~D3D11Device() override {
        if (context_) {
            ReleaseBackBufferViews();
            context_->Flush();
        }
    }

    bool Initialize(const DeviceDesc& initDesc) {
        gpuHint_ = initDesc.gpuHint ? initDesc.gpuHint : "";
        HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(factory_.ReleaseAndGetAddressOf()));
        if (FAILED(hr)) return Fail("CreateDXGIFactory1", hr);

        // gpuHint adapter selection (v1.4 contract): match by vendor id, refuse
        // honestly when no adapter matches — never silent fallback.
        ComPtr<IDXGIAdapter1> adapter;
        if (!gpuHint_.empty()) {
            const bool wantIntel = gpuHint_ == "intel" || gpuHint_ == "igpu";
            const bool wantNvidia = gpuHint_ == "nvidia";
            const bool wantAmd = gpuHint_ == "amd";
            constexpr UINT kIntelVendorId = 0x8086;
            constexpr UINT kNvidiaVendorId = 0x10DE;
            constexpr UINT kAmdVendorId = 0x1002;
            for (UINT i = 0; ; ++i) {
                ComPtr<IDXGIAdapter1> candidate;
                hr = factory_->EnumAdapters1(i, candidate.ReleaseAndGetAddressOf());
                if (hr == DXGI_ERROR_NOT_FOUND) break;
                if (FAILED(hr)) return Fail("EnumAdapters1", hr);
                if (!candidate) return FailText("EnumAdapters1 returned no adapter");
                DXGI_ADAPTER_DESC1 desc{};
                hr = candidate->GetDesc1(&desc);
                if (FAILED(hr)) return Fail("GetDesc1 (adapter selection)", hr);
                if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
                const UINT vendor = desc.VendorId;
                const bool match = (wantIntel && vendor == kIntelVendorId) ||
                                   (wantNvidia && vendor == kNvidiaVendorId) ||
                                   (wantAmd && vendor == kAmdVendorId);
                if (match) { adapter = std::move(candidate); break; }
            }
            if (!adapter) {
                return FailText(("No D3D11 adapter matches gpuHint \"" + gpuHint_ + "\"").c_str());
            }
        }

        // Feature-level cascade; the tier reports what was actually obtained.
        const D3D_FEATURE_LEVEL levels[] = {
            D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0,
        };
        constexpr UINT kLevelCount = sizeof(levels) / sizeof(levels[0]);
        UINT flags = 0;
        if (::GetEnvironmentVariableW(L"BLACK_ENGINE_D3D11_DEBUG", nullptr, 0) != 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND)
            flags |= D3D11_CREATE_DEVICE_DEBUG;
        // One-shot device + legacy DISCARD swap chain: GetBuffer(0) is fully
        // supported (the FLIP upgrade — better latency/tearing — is deferred
        // to the measured optimization rewrite as a tracked item; D3D11's
        // D3D11CreateDeviceAndSwapChain rejects FLIP effects with
        // E_INVALIDARG, and factory-created FLIP chains reject GetBuffer).
        // Recorded honestly in the fallback-tier contract note.
        DXGI_SWAP_CHAIN_DESC swapDesc{};
        swapDesc.BufferDesc.Width = initDesc.surfaceWidth;
        swapDesc.BufferDesc.Height = initDesc.surfaceHeight;
        swapDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swapDesc.SampleDesc.Count = 1;
        swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapDesc.BufferCount = 1;
        swapDesc.OutputWindow = static_cast<HWND>(initDesc.nativeWindow);
        swapDesc.Windowed = TRUE;
        swapDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        D3D_FEATURE_LEVEL obtained = D3D_FEATURE_LEVEL_11_0;
        // UNKNOWN is only valid with an explicit adapter; the default path
        // (no hint) lets the driver pick via D3D_DRIVER_TYPE_HARDWARE.
        const D3D_DRIVER_TYPE driverType = adapter ? D3D_DRIVER_TYPE_UNKNOWN
                                                   : D3D_DRIVER_TYPE_HARDWARE;
        for (UINT i = 0; i < kLevelCount; ++i) {
            ComPtr<IDXGISwapChain> baseSwap;
            hr = D3D11CreateDeviceAndSwapChain(
                adapter.Get(), driverType, nullptr, flags, &levels[i], 1,
                D3D11_SDK_VERSION, &swapDesc, baseSwap.ReleaseAndGetAddressOf(),
                device_.ReleaseAndGetAddressOf(), &obtained,
                context_.ReleaseAndGetAddressOf());
            if (SUCCEEDED(hr)) {
                // The legacy one-shot API returns IDXGISwapChain; the backend
                // needs IDXGISwapChain1 for GetCurrentBackBufferIndex.
                hr = baseSwap.As(&swapChain_);
                if (FAILED(hr)) lastError_ = "Query IDXGISwapChain1 failed";
            }
            if (SUCCEEDED(hr)) break;
        }
        if (FAILED(hr)) return Fail("D3D11CreateDeviceAndSwapChain", hr);
        featureLevel_ = obtained;
        switch (featureLevel_) {
        case D3D_FEATURE_LEVEL_11_1: capabilityTier_ = Tier::Advanced; break;
        case D3D_FEATURE_LEVEL_11_0: capabilityTier_ = Tier::Modern; break;
        default: capabilityTier_ = Tier::Classic; break;
        }
        generation_ = static_cast<float>(featureLevel_ >= D3D_FEATURE_LEVEL_11_1 ? 11.1f
                                        : featureLevel_ >= D3D_FEATURE_LEVEL_11_0 ? 11.0f
                                        : featureLevel_ >= D3D_FEATURE_LEVEL_10_1 ? 10.1f : 10.0f);

        // The created ID3D11Device, not its immediate context, exposes
        // IDXGIDevice. Ask that actual device even for a hinted adapter.
        // GetAdapter returns IDXGIAdapter, whose GetDesc is sufficient.
        ComPtr<IDXGIDevice> dxgiDevice;
        ComPtr<IDXGIAdapter> resolved;
        if (SUCCEEDED(device_.As(&dxgiDevice)) && dxgiDevice &&
            SUCCEEDED(dxgiDevice->GetAdapter(&resolved)) && resolved) {
            adapterName_ = ReadAdapterName(resolved.Get());
        }
        // An explicitly selected adapter is known: creation used that
        // pointer with D3D_DRIVER_TYPE_UNKNOWN, never a fallback driver.
        // If name retrieval fails with no hint, do not guess an enumerated
        // adapter's identity.
        if (adapterName_.empty() && adapter) adapterName_ = ReadAdapterName(adapter.Get());
        if (adapterName_.empty()) adapterName_ = "Direct3D 11 adapter (name unavailable)";

        // Depth stencil for the fixed depth format.
        D3D11_TEXTURE2D_DESC depthDesc{};
        depthDesc.Width = initDesc.surfaceWidth;
        depthDesc.Height = initDesc.surfaceHeight;
        depthDesc.MipLevels = 1;
        depthDesc.ArraySize = 1;
        depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
        depthDesc.SampleDesc.Count = 1;
        depthDesc.Usage = D3D11_USAGE_DEFAULT;
        depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        hr = device_->CreateTexture2D(&depthDesc, nullptr, &depth_);
        if (FAILED(hr)) return Fail("Create depth texture", hr);

        // Constant buffer for the 64-byte push-constant block (v1 emulation).
        D3D11_BUFFER_DESC constantDesc{};
        constantDesc.ByteWidth = 64;
        constantDesc.Usage = D3D11_USAGE_DYNAMIC;
        constantDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        constantDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        hr = device_->CreateBuffer(&constantDesc, nullptr, &constantBuffer_);
        if (FAILED(hr)) return Fail("Create constant buffer", hr);

        initialized_ = true;
        return true;
    }

    // --- IDevice: identity ---------------------------------------------------
    black::rhi::Api Api() const noexcept override { return Api::Direct3D; }
    std::string_view BackendName() const noexcept override {
        // Generation-honest: the fallback tier names itself.
        return generation_ >= 11.0f ? "Direct3D 11" : "Direct3D 11 (FL10)";
    }
    Tier CapabilityTier() const noexcept override { return capabilityTier_; }
    std::string AdapterName() const override { return adapterName_; }
    std::string_view ShaderLanguage() const noexcept override { return "hlsl"; }
    std::string LastError() const override { return lastError_; }
    bool SupportsBufferUpdates() const noexcept override { return true; }
    bool SupportsInstanceStream() const noexcept override { return true; }
    bool SupportsCompletionWait() const noexcept override { return false; }
    std::uint64_t BackBufferViewCreationCount() const noexcept { return backBufferViewCreations_; }

    // --- IDevice: swap chain -------------------------------------------------
    SwapChainHandle CreateSwapChain(const DeviceDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.nativeWindow) return FailHandle("CreateSwapChain requires a native window");
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        vsync_ = desc.vsync;

        if (!CreateBackBufferViews()) return Handle{};
        return SwapChainHandle(Handle{1, 1});
    }

    bool ResizeSwapChain(std::uint32_t width, std::uint32_t height) override {
        if (!width || !height) return true;
        if (!initialized_ || !swapChain_) return FailText("ResizeSwapChain: device not initialized");
        if (renderingActive_) return FailText("ResizeSwapChain: active render pass");
        // DXGI requires all references to the old back buffer to be released,
        // including the immediate context's OM binding and cached RTVs.
        ReleaseBackBufferViews();
        context_->Flush();
        const HRESULT hr = swapChain_->ResizeBuffers(kBackBufferCount, width, height,
                                                      DXGI_FORMAT_R8G8B8A8_UNORM, 0);
        if (FAILED(hr)) {
            Fail("ResizeBuffers", hr);
            const auto resizeError = lastError_;
            // A refused resize leaves the previous buffers in place. Recover
            // their views when possible without publishing a new extent.
            if (!CreateBackBufferViews()) lastError_ = resizeError + "; restore views: " + lastError_;
            else lastError_ = resizeError;
            return false;
        }
        width_ = width;
        height_ = height;
        return CreateBackBufferViews();
    }

    // --- IDevice: resources --------------------------------------------------
    BufferHandle CreateBuffer(const BufferDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.sizeBytes || !desc.usage) return FailHandle("CreateBuffer: zero size or usage");
        if (desc.persistentMap && desc.residency != MemoryResidency::HostVisible)
            return FailHandle("CreateBuffer: persistentMap requires HostVisible residency");
        if (desc.persistentMap &&
            (desc.usage & static_cast<std::uint16_t>(BufferUsage::Index)))
            return FailHandle("CreateBuffer: D3D11 dynamic updates are only enabled for vertex buffers");
        if (desc.sizeBytes > UINT_MAX ||
            desc.sizeBytes > static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)()))
            return FailHandle("CreateBuffer: size exceeds D3D11 or host addressable limit");
        D3D11_BUFFER_DESC bufferDesc{};
        bufferDesc.ByteWidth = static_cast<UINT>(desc.sizeBytes);
        if (desc.persistentMap) {
            bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
            bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        } else {
            bufferDesc.Usage = D3D11_USAGE_DEFAULT;
        }
        bufferDesc.BindFlags = (desc.usage & static_cast<std::uint16_t>(BufferUsage::Index))
                                   ? D3D11_BIND_INDEX_BUFFER
                                   : D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = desc.initialData;
        ID3D11Buffer* buffer = nullptr;
        HRESULT hr = device_->CreateBuffer(&bufferDesc, desc.initialData ? &data : nullptr, &buffer);
        if (FAILED(hr)) return FailHandle("CreateBuffer", hr);
        return buffers_.Add(BufferEntry{buffer, desc.sizeBytes, desc.persistentMap});
    }

    bool UpdateBuffer(BufferHandle handle, std::uint64_t offsetBytes,
                      const void* data, std::uint64_t sizeBytes) override {
        if (!initialized_) return FailText("Device not initialized");
        BufferEntry* entry = buffers_.Get(handle);
        if (!entry || !entry->dynamic)
            return FailText("UpdateBuffer: buffer is not updateable");
        if (!data || !sizeBytes || offsetBytes > entry->sizeBytes ||
            sizeBytes > entry->sizeBytes - offsetBytes)
            return FailText("UpdateBuffer: invalid range");
        const D3D11_MAP mapType = (offsetBytes == 0 && sizeBytes == entry->sizeBytes)
                                      ? D3D11_MAP_WRITE_DISCARD
                                      : D3D11_MAP_WRITE_NO_OVERWRITE;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context_->Map(entry->buffer.Get(), 0, mapType, 0, &mapped)))
            return FailText("UpdateBuffer: Map failed");
        std::memcpy(static_cast<std::uint8_t*>(mapped.pData) + offsetBytes, data,
                    static_cast<size_t>(sizeBytes));
        context_->Unmap(entry->buffer.Get(), 0);
        return true;
    }

    TextureHandle CreateTexture(const TextureDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        // H0.2B is native D3D12/Vulkan only; do not silently convert a
        // requested cube or mip chain into a single-layer legacy texture.
        if (desc.dimension != TextureDimensionV1::Texture2D || desc.mipLevels != 1)
            return FailHandle("CreateTexture: cube/mip resources unsupported on this backend");
        if (!(desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)))
            return FailHandle("CreateTexture: only DepthStencil supported in v1");
        if (ToDxgiFormat(desc.format) == DXGI_FORMAT_UNKNOWN)
            return FailHandle("CreateTexture: unsupported format");
        D3D11_TEXTURE2D_DESC textureDesc{};
        textureDesc.Width = desc.width;
        textureDesc.Height = desc.height;
        textureDesc.MipLevels = 1;
        textureDesc.ArraySize = 1;
        textureDesc.Format = ToDxgiFormat(desc.format);
        textureDesc.SampleDesc.Count = 1;
        textureDesc.Usage = D3D11_USAGE_DEFAULT;
        textureDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ID3D11Texture2D* texture = nullptr;
        HRESULT hr = device_->CreateTexture2D(&textureDesc, nullptr, &texture);
        if (FAILED(hr)) return FailHandle("CreateTexture", hr);
        D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
        dsvDesc.Format = textureDesc.Format;
        dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        ComPtr<ID3D11DepthStencilView> view;
        if (FAILED(device_->CreateDepthStencilView(texture, &dsvDesc, &view))) {
            texture->Release();
            return FailHandle("CreateDepthStencilView", E_FAIL);
        }
        return textures_.Add(TextureEntry{texture, view});
    }

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!source || !sourceSize) return FailHandle("CreateShader: missing source");
        // Feature-level honesty: FL10_x hardware cannot run 5_0 targets — the
        // backend downcompiles the target to 4_0 while the source stays the
        // same canonical text.
        std::string target = stageTarget ? stageTarget : "";
        if (featureLevel_ < D3D_FEATURE_LEVEL_11_0) {
            if (target == "vs_5_0") target = "vs_4_0";
            if (target == "ps_5_0") target = "ps_4_0";
        }
        ComPtr<ID3DBlob> blob;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3DCompile(source, sourceSize, "BlackEngineD3D11", nullptr, nullptr,
                                entryPoint, target.c_str(), D3DCOMPILE_ENABLE_STRICTNESS, 0,
                                &blob, &errors);
        if (FAILED(hr)) {
            std::string message = stage == ShaderStage::Vertex ? "Compile vertex shader: "
                                                               : "Compile pixel shader: ";
            if (errors && errors->GetBufferPointer())
                message += std::string(static_cast<const char*>(errors->GetBufferPointer()),
                                       std::min<size_t>(errors->GetBufferSize(), 400));
            lastError_ = message;
            return Handle{};
        }
        return shaders_.Add(ShaderEntry{blob, stage});
    }

    PipelineHandle CreatePipeline(const PipelineDesc& desc) override {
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
        const ShaderEntry* vertex = shaders_.Get(desc.vertexShader);
        const ShaderEntry* pixel = shaders_.Get(desc.pixelShader);
        if (!vertex || !pixel) return FailHandle("CreatePipeline: invalid shader handles");

        const D3D11_INPUT_ELEMENT_DESC layout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"INSTANCE_WVP", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1},
            {"INSTANCE_WVP", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1},
            {"INSTANCE_WVP", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1},
            {"INSTANCE_WVP", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 48, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        };
        ComPtr<ID3D11InputLayout> inputLayout;
        HRESULT hr = device_->CreateInputLayout(layout, 6, vertex->blob->GetBufferPointer(),
                                                vertex->blob->GetBufferSize(), &inputLayout);
        if (FAILED(hr)) return FailHandle("CreateInputLayout", hr);

        ComPtr<ID3D11VertexShader> vertexShader;
        hr = device_->CreateVertexShader(vertex->blob->GetBufferPointer(),
                                         vertex->blob->GetBufferSize(), nullptr, &vertexShader);
        if (FAILED(hr)) return FailHandle("CreateVertexShader", hr);
        ComPtr<ID3D11PixelShader> pixelShader;
        hr = device_->CreatePixelShader(pixel->blob->GetBufferPointer(),
                                        pixel->blob->GetBufferSize(), nullptr, &pixelShader);
        if (FAILED(hr)) return FailHandle("CreatePixelShader", hr);

        // Depth state from the pipeline description.
        D3D11_DEPTH_STENCIL_DESC depthDesc{};
        depthDesc.DepthEnable = desc.depthTest;
        depthDesc.DepthWriteMask = desc.depthWrite ? D3D11_DEPTH_WRITE_MASK_ALL
                                                   : D3D11_DEPTH_WRITE_MASK_ZERO;
        depthDesc.DepthFunc = D3D11_COMPARISON_LESS;
        ComPtr<ID3D11DepthStencilState> depthState;
        if (FAILED(device_->CreateDepthStencilState(&depthDesc, &depthState)))
            return FailHandle("CreateDepthStencilState", E_FAIL);

        return pipelines_.Add(PipelineEntry{vertexShader, pixelShader, inputLayout, depthState});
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
        if (buffers_.Take(handle, entry)) entry.buffer.Reset();
    }
    void Destroy(TextureHandle handle) override {
        TextureEntry entry;
        if (textures_.Take(handle, entry)) { entry.view.Reset(); entry.texture.Reset(); }
    }
    void Destroy(ShaderHandle handle) override {
        ShaderEntry entry;
        if (shaders_.Take(handle, entry)) entry.blob.Reset();
    }
    void Destroy(PipelineHandle handle) override {
        PipelineEntry entry;
        if (pipelines_.Take(handle, entry)) {
            entry.vertexShader.Reset();
            entry.pixelShader.Reset();
            entry.inputLayout.Reset();
            entry.depthState.Reset();
        }
    }

    // --- IDevice: command encoding (immediate-mode emulation, contract §7) ---
    CommandListHandle BeginCommandList() override {
        if (!initialized_) return FailHandle("Device not initialized");
        return CommandListHandle(Handle{1, 1});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        if (!ValidCommandList(handle) || target != SwapChainHandle(Handle{1, 1}))
            return FailText("BeginRenderPass: invalid command list or target");
        if (renderingActive_) return FailText("BeginRenderPass: render pass already active");
        TextureEntry* depthEntry = textures_.Get(depth);
        if (!depthEntry) return FailText("BeginRenderPass: invalid depth target");

        // DISCARD uses buffer zero for the lifetime of this swap-chain extent.
        // The cached view is recreated only when DXGI buffers are replaced.
        ID3D11RenderTargetView* rtv = renderTargetViews_[0].Get();
        if (!rtv) return FailText("BeginRenderPass: back buffer view unavailable");

        context_->OMSetRenderTargets(1, &rtv, depthEntry->view.Get());
        const float clear[4] = {clearColor[0], clearColor[1], clearColor[2], clearColor[3]};
        context_->ClearRenderTargetView(rtv, clear);
        context_->ClearDepthStencilView(depthEntry->view.Get(),
                                        D3D11_CLEAR_DEPTH, 1.0f, 0);
        renderingActive_ = true;
        return true;
    }

    void SetViewport(CommandListHandle handle, std::uint32_t width, std::uint32_t height) override {
        if (!ValidCommandList(handle)) return;
        const D3D11_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(width),
                                      static_cast<float>(height), 0.0f, 1.0f};
        context_->RSSetViewports(1, &viewport);
    }

    void SetPipeline(CommandListHandle handle, PipelineHandle pipelineHandle) override {
        if (!ValidCommandList(handle)) return;
        const PipelineEntry* entry = pipelines_.Get(pipelineHandle);
        if (!entry) { lastError_ = "SetPipeline: invalid pipeline"; return; }
        context_->IASetInputLayout(entry->inputLayout.Get());
        context_->VSSetShader(entry->vertexShader.Get(), nullptr, 0);
        context_->PSSetShader(entry->pixelShader.Get(), nullptr, 0);
        ID3D11Buffer* constantBuffer = constantBuffer_.Get();
        context_->VSSetConstantBuffers(0, 1, &constantBuffer);
        context_->OMSetDepthStencilState(entry->depthState.Get(), 0);
        context_->PSSetShaderResources(0, 0, nullptr);
    }

    void SetPushConstants(CommandListHandle handle, const void* data, std::uint32_t byteSize) override {
        if (!ValidCommandList(handle)) return;
        if (!data || byteSize != 64) { lastError_ = "SetPushConstants: expected 64 bytes"; return; }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        HRESULT hr = context_->Map(constantBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(hr)) { lastError_ = "Map constant buffer failed"; return; }
        std::memcpy(mapped.pData, data, byteSize);
        context_->Unmap(constantBuffer_.Get(), 0);
    }

    void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer, std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        if (stride != sizeof(float) * 6) { lastError_ = "BindVertexBuffer: fixed 24-byte layout expected"; return; }
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindVertexBuffer: invalid handle"; return; }
        const UINT offset = 0;
        ID3D11Buffer* vertexBuffer = entry->buffer.Get();
        context_->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
    }

    void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) override {
        if (!ValidCommandList(handle)) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindIndexBuffer: invalid handle"; return; }
        context_->IASetIndexBuffer(entry->buffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    }

    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        if (!ValidCommandList(handle)) return;
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->DrawIndexed(indexCount, 0, 0);
    }

    void BindInstanceBuffer(CommandListHandle handle, BufferHandle buffer,
                            std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        if (!buffer) {
            ID3D11Buffer* nullBuf = nullptr;
            const UINT zero = 0;
            context_->IASetVertexBuffers(1, 1, &nullBuf, &zero, &zero);
            return;
        }
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || !stride) { lastError_ = "BindInstanceBuffer: invalid handle"; return; }
        const UINT offset = 0;
        ID3D11Buffer* instanceBuffer = entry->buffer.Get();
        context_->IASetVertexBuffers(1, 1, &instanceBuffer, &stride, &offset);
    }

    void DrawIndexedInstanced(CommandListHandle handle, std::uint32_t indexCount,
                              std::uint32_t instanceCount,
                              std::uint32_t firstInstance = 0) override {
        if (!ValidCommandList(handle) || !instanceCount) return;
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->DrawIndexedInstanced(indexCount, instanceCount, 0, 0, firstInstance);
    }

    void EndRenderPass(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        ReleaseRenderPassTargets();
    }

    void EndCommandList(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
    }

    // --- IDevice: submission & synchronization -------------------------------
    std::uint64_t Submit(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) { lastError_ = "Submit: invalid command list"; return 0; }
        // Immediate-context submission serial only; D3D11 exposes no GPU
        // completion query here. SupportsCompletionWait() remains false.
        return ++submittedFrames_;
    }
    std::uint64_t Signal() override { return ++submittedFrames_; }
    std::uint64_t CompletedValue() const override {
        // D3D11's immediate context exposes no completion query here.
        // Do not mistake the submission counter for completed GPU work.
        return 0;
    }
    bool WaitForValue(std::uint64_t fenceValue) override {
        (void)fenceValue;
        context_->Flush();
        return FailText("WaitForValue: D3D11 Flush submits work but does not prove GPU completion");
    }

    // --- IDevice: presentation ----------------------------------------------
    bool Present(SwapChainHandle handle) override {
        if (handle != SwapChainHandle(Handle{1, 1})) return FailText("Present: invalid swap chain");
        if (FAILED(swapChain_->Present(vsync_ ? 1 : 0, 0))) return FailText("Present failed");
        return true;
    }

    // --- IDevice: verification readback (v1.4) -------------------------------
    bool ReadSwapChainPixels(SwapChainHandle handle, std::uint32_t x, std::uint32_t y,
                             std::uint32_t width, std::uint32_t height,
                             std::vector<std::uint8_t>& outRgba) override {
        if (handle != SwapChainHandle(Handle{1, 1})) return FailText("ReadSwapChainPixels: invalid swap chain");
        if (!width || !height) return FailText("ReadSwapChainPixels: empty region");
        ComPtr<ID3D11Texture2D> backBuffer;
        HRESULT hr = swapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
        if (FAILED(hr)) return FailText("ReadSwapChainPixels: GetBuffer failed");
        D3D11_TEXTURE2D_DESC backDesc{};
        backBuffer->GetDesc(&backDesc);
        if (x + width > backDesc.Width || y + height > backDesc.Height)
            return FailText("ReadSwapChainPixels: region outside the back buffer");

        D3D11_TEXTURE2D_DESC stagingDesc = backDesc;
        stagingDesc.BindFlags = 0;
        stagingDesc.Usage = D3D11_USAGE_STAGING;
        stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        stagingDesc.MiscFlags = 0;
        ComPtr<ID3D11Texture2D> staging;
        hr = device_->CreateTexture2D(&stagingDesc, nullptr, &staging);
        if (FAILED(hr)) return FailText("ReadSwapChainPixels: CreateTexture2D (staging) failed");

        D3D11_BOX box{static_cast<UINT>(x), static_cast<UINT>(y), 0,
                      static_cast<UINT>(x + width), static_cast<UINT>(y + height), 1};
        context_->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, backBuffer.Get(), 0, &box);

        D3D11_MAPPED_SUBRESOURCE mapped{};
        hr = context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
        if (FAILED(hr)) return FailText("ReadSwapChainPixels: Map staging failed");
        outRgba.assign(static_cast<std::size_t>(width) * height * 4, 0);
        const auto* base = static_cast<const std::uint8_t*>(mapped.pData);
        for (std::uint32_t row = 0; row < height; ++row) {
            std::memcpy(outRgba.data() + static_cast<std::size_t>(row) * width * 4,
                        base + static_cast<std::size_t>(row) * mapped.RowPitch,
                        static_cast<std::size_t>(width) * 4);
        }
        context_->Unmap(staging.Get(), 0);
        return true;
    }

private:
    struct BufferEntry { ComPtr<ID3D11Buffer> buffer; std::uint64_t sizeBytes = 0; bool dynamic = false; };
    struct TextureEntry { ComPtr<ID3D11Texture2D> texture; ComPtr<ID3D11DepthStencilView> view; };
    struct ShaderEntry { ComPtr<ID3DBlob> blob; ShaderStage stage; };
    struct PipelineEntry {
        ComPtr<ID3D11VertexShader> vertexShader;
        ComPtr<ID3D11PixelShader> pixelShader;
        ComPtr<ID3D11InputLayout> inputLayout;
        ComPtr<ID3D11DepthStencilState> depthState;
    };

    bool ValidCommandList(CommandListHandle handle) const {
        return initialized_ && handle == CommandListHandle(Handle{1, 1});
    }
    bool FailText(const char* text) { lastError_ = text; return false; }
    Handle FailHandle(const char* text) { lastError_ = text; return Handle{}; }
    Handle FailHandle(const char* text, HRESULT hr) {
        char code[16]{};
        sprintf_s(code, "0x%08X", static_cast<unsigned>(hr));
        lastError_ = std::string(text) + " (hr=" + std::string(code) + ")";
        return Handle{};
    }
    bool Fail(const char* text, HRESULT hr) { FailHandle(text, hr); return false; }

    bool ResizeTargets(std::uint32_t width, std::uint32_t height) {
        // FL10_0 hardware requires SEQUENTIAL (no FLIP); recorded honestly.
        DXGI_MODE_DESC mode{};
        mode.Width = width;
        mode.Height = height;
        mode.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        HRESULT hr = swapChain_->ResizeTarget(&mode);
        if (FAILED(hr)) return Fail("ResizeTarget", hr);
        return true;
    }

    void ReleaseRenderPassTargets() {
        if (context_) context_->OMSetRenderTargets(0, nullptr, nullptr);
        renderingActive_ = false;
    }

    void ReleaseBackBufferViews() {
        ReleaseRenderPassTargets();
        renderTargetViews_.fill(nullptr);
        backBuffers_.fill(nullptr);
    }

    bool CreateBackBufferViews() {
        // Construct the complete cache first so a failed view creation does
        // not publish a partially initialized set of back-buffer references.
        std::array<ComPtr<ID3D11Texture2D>, kBackBufferCount> buffers;
        std::array<ComPtr<ID3D11RenderTargetView>, kBackBufferCount> views;
        DXGI_SWAP_CHAIN_DESC scDesc{};
        if (FAILED(swapChain_->GetDesc(&scDesc))) return Fail("GetDesc (swap chain)", E_FAIL);
        char dump[128]{};
        sprintf_s(dump, "swap: %ux%u count=%u effect=%d | ", scDesc.BufferDesc.Width,
                  scDesc.BufferDesc.Height, scDesc.BufferCount, static_cast<int>(scDesc.SwapEffect));
        D3D11_RENDER_TARGET_VIEW_DESC rtvDesc{};
        rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        for (UINT i = 0; i < kBackBufferCount; ++i) {
            HRESULT hr = swapChain_->GetBuffer(i, IID_PPV_ARGS(buffers[i].GetAddressOf()));
            if (FAILED(hr)) return Fail((std::string(dump) + "GetBuffer (back buffer)").c_str(), hr);
            hr = device_->CreateRenderTargetView(buffers[i].Get(), &rtvDesc, views[i].GetAddressOf());
            if (FAILED(hr)) return Fail("CreateRenderTargetView (back buffer cache)", hr);
            ++backBufferViewCreations_;
        }
        backBuffers_ = std::move(buffers);
        renderTargetViews_ = std::move(views);
        return true;
    }

    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool initialized_ = false;
    bool renderingActive_ = false;
    bool vsync_ = true;
    float generation_ = 11.0f;
    D3D_FEATURE_LEVEL featureLevel_ = D3D_FEATURE_LEVEL_11_0;
    Tier capabilityTier_ = Tier::Modern;
    std::string gpuHint_;
    std::string adapterName_;
    std::string lastError_;
    std::uint64_t submittedFrames_ = 0;

    ComPtr<IDXGIFactory2> factory_;
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain1> swapChain_;
    ComPtr<ID3D11Texture2D> depth_;
    ComPtr<ID3D11Buffer> constantBuffer_;
    std::array<ComPtr<ID3D11Texture2D>, kBackBufferCount> backBuffers_;
    std::array<ComPtr<ID3D11RenderTargetView>, kBackBufferCount> renderTargetViews_;
    std::uint64_t backBufferViewCreations_ = 0;

    SlotTable<BufferEntry> buffers_;
    SlotTable<TextureEntry> textures_;
    SlotTable<ShaderEntry> shaders_;
    SlotTable<PipelineEntry> pipelines_;
};

} // namespace

std::uint64_t detail::D3D11BackBufferViewCreationCount(const IDevice& device) noexcept {
    const auto* native = dynamic_cast<const D3D11Device*>(&device);
    return native ? native->BackBufferViewCreationCount() : 0;
}

std::unique_ptr<IDevice> CreateD3D11Device(const DeviceDesc& desc, std::string& outError) {
    auto device = std::make_unique<D3D11Device>();
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

} // namespace black::rhi
