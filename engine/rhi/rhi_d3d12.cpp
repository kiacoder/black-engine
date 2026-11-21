// Black Engine RHI — Direct3D 12 backend (backend #1).
//
// This is a PORT of the user-verified D3D12 renderer code (previously housed
// in Renderer::Impl) behind the frozen RHI contract — same API calls, same
// constants, same fence-tagged deferred retirement policy. Nothing here is a
// rewrite; behavioral parity with the verified demo is the milestone gate.
//
// v1 scope (honest): upload-heap buffers (matches the verified renderer),
// single depth-stencil texture, single command encoder, one swap chain.
// Article Zero: platform APIs only.

#include "rhi_device.h"

#include "deferred_retirement.h"
#include "rhi_capabilities.h"

#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace black::rhi {
namespace {

constexpr UINT kSwapChainBufferCount = 2;
// Black-Mesh can submit multiple command lists per presented frame (HZB query,
// main render, HZB build). Keep allocator/timestamp reuse independent from the
// 2-buffer swap chain so the CPU does not immediately recycle an in-flight
// allocator and block on its fence. Three slots match the current maximum of
// three submissions per presented frame and remove same-frame allocator reuse
// without allowing a deep GPU command backlog.
constexpr UINT kCommandAllocatorCount = 3;

// ---------------------------------------------------------------------------
// Generation-checked slot storage. Index 0 is reserved as the null handle.
// ---------------------------------------------------------------------------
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

    const T* Get(Handle handle) const {
        if (handle.index == 0 || handle.index > slots_.size()) return nullptr;
        const Slot& slot = slots_[handle.index - 1];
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

struct BufferEntry {
    ComPtr<ID3D12Resource> resource;
    D3D12_GPU_VIRTUAL_ADDRESS gpuAddress = 0;
    std::uint64_t sizeBytes = 0;
    std::uint16_t usage = 0;
    MemoryResidency residency = MemoryResidency::DeviceLocal;
    BufferState state = BufferState::Undefined;
    std::uint64_t lastWriteFence = 0;
    std::uint8_t* persistentMapped = nullptr;
    // Device-local arena bookkeeping (open tasks §4.1): sub-allocated range of
    // a shared slab; destroy frees the range (fence-tagged), never the slab.
    int arenaSlab = -1;
    std::uint64_t arenaOffset = 0;
    std::uint64_t arenaBytes = 0;
};

struct TextureEntry {
    ComPtr<ID3D12Resource> resource;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    bool depthStencil = false;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    ComPtr<ID3D12DescriptorHeap> dsvHeap;
    // H0.1C: texture views are emitted into immutable per-draw GPU
    // descriptor snapshots. No persistent per-texture descriptor heap.
    bool sampled = false;
    TextureState state = TextureState::Undefined;
    TextureHeapHandle heap{};
};
struct TextureHeapEntry {
    ComPtr<ID3D12Heap> heap;
    std::uint64_t sizeBytes = 0;
    std::uint64_t alignmentBytes = 0;
    std::uint32_t liveTextures = 0;
};

struct ShaderEntry {
    ComPtr<ID3DBlob> blob;
    ShaderStage stage = ShaderStage::Pixel;
};

struct PipelineEntry {
    ComPtr<ID3D12RootSignature> rootSignature;
    ComPtr<ID3D12PipelineState> pipelineState;
    bool directionalLightingV1 = false;
    bool normalStreamV1 = false;
    bool normalMatrixV1 = false;
    bool materialV1 = false;
    std::uint32_t sampledTextureRootIndex = UINT32_MAX;
    std::uint32_t sampledTextureBinding = UINT32_MAX;
};
struct ComputePipelineEntry {
    ComPtr<ID3D12RootSignature> rootSignature;
    ComPtr<ID3D12PipelineState> pipelineState;
    std::vector<ComputeStorageBindingDesc> bindings;
    std::vector<std::uint8_t> bound;
    bool dispatched = false;
};

struct SwapChainEntry {
    ComPtr<IDXGISwapChain3> swapChain;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    UINT rtvStride = 0;
    std::array<ComPtr<ID3D12Resource>, kSwapChainBufferCount> targets;
    UINT frameIndex = 0;
};

std::string WideToUtf8(const wchar_t* text) {
    if (!text) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<size_t>(length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), length, nullptr, nullptr);
    return result;
}

class D3D12Device final : public IDevice {
public:
    D3D12Device() = default;
    ~D3D12Device() override {
        if (initialized_) WaitAll();
        SavePipelineLibraryToDisk();
        retired_.Sweep(fence_ ? CompletedValue() : 0);
        retired_.Clear();
        if (fenceEvent_) CloseHandle(fenceEvent_);
        if (staging_ && stagingMapped_) staging_->Unmap(0, nullptr);
        stagingMapped_ = nullptr;
        for (auto& slab : pendingOverflowUploads_) {
            if (slab.resource && slab.mapped)
                slab.resource->Unmap(0, nullptr);
            slab.mapped = nullptr;
        }
        if (timestampReadback_ && timestampReadbackMapped_) timestampReadback_->Unmap(0, nullptr);
        timestampReadbackMapped_ = nullptr;
    }

    bool Initialize(const DeviceDesc& initDesc) {
        gpuHint_ = initDesc.gpuHint ? initDesc.gpuHint : "";
        HRESULT hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&factory_));
        if (FAILED(hr)) return Fail("CreateDXGIFactory2", hr);

        // v1.4 adapter selection: null hint keeps the verified discrete-first
        // behavior; a hint filters candidates and fails honestly on no match —
        // potato-tier verification must run the iGPU on purpose, never fall
        // back silently to the discrete GPU.
        const bool wantIntel = gpuHint_ == "intel" || gpuHint_ == "igpu";
        const bool wantNvidia = gpuHint_ == "nvidia";
        const bool wantAmd = gpuHint_ == "amd";
        const bool vendorHint = wantIntel || wantNvidia || wantAmd;
        constexpr UINT kIntelVendorId = 0x8086;
        constexpr UINT kNvidiaVendorId = 0x10DE;
        constexpr UINT kAmdVendorId = 0x1002;
        const DXGI_GPU_PREFERENCE preference = gpuHint_ == "igpu"
                                                   ? DXGI_GPU_PREFERENCE_MINIMUM_POWER
                                                   : DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE;
        bool adapterFound = false;
        for (UINT i = 0;
             factory_->EnumAdapterByGpuPreference(i, preference,
                                                  IID_PPV_ARGS(&adapter_)) != DXGI_ERROR_NOT_FOUND;
             ++i) {
            DXGI_ADAPTER_DESC1 desc{};
            adapter_->GetDesc1(&desc);
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) { adapter_.Reset(); continue; }
            if (!SUCCEEDED(D3D12CreateDevice(adapter_.Get(), D3D_FEATURE_LEVEL_11_0,
                                             __uuidof(ID3D12Device), nullptr))) {
                adapter_.Reset();
                continue;
            }
            if (vendorHint) {
                const UINT vendor = desc.VendorId;
                const bool match = (wantIntel && vendor == kIntelVendorId) ||
                                   (wantNvidia && vendor == kNvidiaVendorId) ||
                                   (wantAmd && vendor == kAmdVendorId);
                if (!match) { adapter_.Reset(); continue; }
            } else if (gpuHint_.rfind("index:", 0) == 0) {
                // Deduplicated hardware ordinal in enumeration order.
                bool seen = false;
                for (const LUID& luid : usedLuids_)
                    if (luid.LowPart == desc.AdapterLuid.LowPart &&
                        luid.HighPart == desc.AdapterLuid.HighPart) { seen = true; break; }
                if (seen) { adapter_.Reset(); continue; }
                const int ordinal = std::atoi(gpuHint_.c_str() + 6);
                if (ordinal != static_cast<int>(usedLuids_.size())) { adapter_.Reset(); continue; }
            }
            usedLuids_.push_back(desc.AdapterLuid);
            adapterName_ = WideToUtf8(desc.Description);
            adapterFound = true;
            break;
        }
        if (!adapterFound) {
            adapter_.Reset();
            if (gpuHint_.empty()) return FailText("No hardware D3D12 adapter found");
            const std::string hintError = "No D3D12 adapter matches gpuHint \"" + gpuHint_ + "\"";
            return FailText(hintError.c_str());
        }
        // Optional DRED diagnostics for GPU hangs/removals. Must be enabled
        // before device creation; keep it opt-in because breadcrumbs add
        // measurable command-stream overhead on production workloads.
        if (::GetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_DRED", nullptr, 0) != 0 ||
            GetLastError() != ERROR_ENVVAR_NOT_FOUND) {
            ComPtr<ID3D12DeviceRemovedExtendedDataSettings> dredSettings;
            if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dredSettings)))) {
                dredSettings->SetAutoBreadcrumbsEnablement(
                    D3D12_DRED_ENABLEMENT_FORCED_ON);
                dredSettings->SetPageFaultEnablement(
                    D3D12_DRED_ENABLEMENT_FORCED_ON);
            }
        }
        // Optional debug layer (BLACK_ENGINE_D3D12_DEBUG=1): device-level
        // validation messages land in LastError — errors are data.
        if (::GetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_DEBUG", nullptr, 0) != 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND) {
            ComPtr<ID3D12Debug> debug;
            if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) {
                debug->EnableDebugLayer();
                if (::GetEnvironmentVariableW(
                        L"BLACK_ENGINE_D3D12_GPU_VALIDATION", nullptr, 0) != 0 ||
                    GetLastError() != ERROR_ENVVAR_NOT_FOUND) {
                    ComPtr<ID3D12Debug1> debug1;
                    if (SUCCEEDED(debug.As(&debug1)) && debug1)
                        debug1->SetEnableGPUBasedValidation(TRUE);
                }
            }
        }
        if (FAILED(hr = D3D12CreateDevice(adapter_.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device_))))
            return Fail("D3D12CreateDevice", hr);
        if (FAILED(device_.As(&infoQueue_))) infoQueue_.Reset(); // diagnostics optional
        if (!infoQueue_) lastError_ += " | note: D3D12 debug layer unavailable (install the Graphics Tools optional feature)";

        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        if (FAILED(hr = device_->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue_))))
            return Fail("CreateCommandQueue", hr);
        if (FAILED(hr = device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_))))
            return Fail("CreateFence", hr);
        fenceEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!fenceEvent_) return Fail("CreateEvent", HRESULT_FROM_WIN32(GetLastError()));
        for (auto& allocator : allocators_) {
            if (FAILED(hr = device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                            IID_PPV_ARGS(&allocator))))
                return Fail("CreateCommandAllocator", hr);
        }
        if (FAILED(hr = device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocators_[0].Get(),
                                                   nullptr, IID_PPV_ARGS(&commandList_))))
            return Fail("CreateCommandList", hr);
        commandList_->Close();
        D3D12_INDIRECT_ARGUMENT_DESC indirectArgument{};
        indirectArgument.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;
        D3D12_COMMAND_SIGNATURE_DESC indirectDesc{};
        indirectDesc.ByteStride = sizeof(DrawIndexedIndirectArgs);
        indirectDesc.NumArgumentDescs = 1;
        indirectDesc.pArgumentDescs = &indirectArgument;
        if (FAILED(hr = device_->CreateCommandSignature(&indirectDesc, nullptr, IID_PPV_ARGS(&drawIndexedSignature_))))
            return Fail("Create indexed indirect command signature", hr);
        D3D12_INDIRECT_ARGUMENT_DESC dispatchArgument{};
        dispatchArgument.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH;
        D3D12_COMMAND_SIGNATURE_DESC dispatchDesc{};
        dispatchDesc.ByteStride = sizeof(DispatchIndirectArgs);
        dispatchDesc.NumArgumentDescs = 1;
        dispatchDesc.pArgumentDescs = &dispatchArgument;
        if (FAILED(hr = device_->CreateCommandSignature(&dispatchDesc, nullptr, IID_PPV_ARGS(&dispatchSignature_))))
            return Fail("Create dispatch indirect command signature", hr);
        if (!CreateGpuTimestampResources())
            lastError_ += " | note: native GPU timestamps unavailable";
        // Staging ring for device-local buffer uploads (open tasks §4.1).
        D3D12_HEAP_PROPERTIES stagingHeap{D3D12_HEAP_TYPE_UPLOAD};
        D3D12_RESOURCE_DESC stagingDesc{D3D12_RESOURCE_DIMENSION_BUFFER, 0, kStagingBytes, 1, 1, 1,
                                        DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
                                        D3D12_RESOURCE_FLAG_NONE};
        if (FAILED(hr = device_->CreateCommittedResource(&stagingHeap, D3D12_HEAP_FLAG_NONE, &stagingDesc,
                                                         D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                         IID_PPV_ARGS(&staging_))))
            return Fail("Create staging ring", hr);
        const D3D12_RANGE stagingNoRead{0, 0};
        if (FAILED(hr = staging_->Map(0, &stagingNoRead, reinterpret_cast<void**>(&stagingMapped_))))
            return Fail("Map staging ring", hr);
        // Device-local slabs are created lazily on the first DeviceLocal buffer.
        LoadPipelineLibraryFromDisk();
        initialized_ = true;
        return true;
    }

    // --- IDevice: identity ---------------------------------------------------
    // Return type fully qualified: the member name shadows the type name.
    black::rhi::Api Api() const noexcept override { return Api::Direct3D; }
    std::string_view BackendName() const noexcept override { return "Direct3D 12"; }
    Tier CapabilityTier() const noexcept override { return Tier::Crown; }
    std::string AdapterName() const override { return adapterName_; }
    std::string_view ShaderLanguage() const noexcept override { return "hlsl"; }
    std::string LastError() const override { return lastError_; }
    bool SupportsBufferUpdates() const noexcept override { return true; }
    bool SupportsInstanceStream() const noexcept override { return true; }
    bool SupportsCompletionWait() const noexcept override { return true; }
    bool SupportsGpuTimestamps() const noexcept override {
        return timestampQueryHeap_ && timestampReadbackMapped_ && timestampFrequency_ != 0;
    }
    bool BeginGpuTimestamp(CommandListHandle handle) override {
        return BeginGpuTimestamp(handle, GpuTimestampScope::Frame);
    }
    bool BeginGpuTimestamp(CommandListHandle handle, GpuTimestampScope scope) override {
        const std::size_t scopeIndex = static_cast<std::size_t>(scope);
        if (!SupportsGpuTimestamps() || !ValidCommandList(handle) ||
            scopeIndex >= kGpuTimestampScopeCount)
            return FailText("BeginGpuTimestamp: timestamp queries unavailable, scope invalid, or command list invalid");
        timestampSlot_ = allocatorFrame_;
        if (timestampRecording_[timestampSlot_][scopeIndex] ||
            timestampRecorded_[timestampSlot_][scopeIndex])
            return FailText("BeginGpuTimestamp: scope already active or recorded for this frame");
        const UINT first = static_cast<UINT>(
            (timestampSlot_ * kGpuTimestampScopeCount + scopeIndex) * 2);
        timestampQueryHeap_->SetName(L"Black Engine scoped GPU timestamps");
        commandList_->EndQuery(timestampQueryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first);
        timestampRecording_[timestampSlot_][scopeIndex] = true;
        return true;
    }
    bool EndGpuTimestamp(CommandListHandle handle) override {
        return EndGpuTimestamp(handle, GpuTimestampScope::Frame);
    }
    bool EndGpuTimestamp(CommandListHandle handle, GpuTimestampScope scope) override {
        const std::size_t scopeIndex = static_cast<std::size_t>(scope);
        if (!SupportsGpuTimestamps() || !ValidCommandList(handle) ||
            scopeIndex >= kGpuTimestampScopeCount ||
            !timestampRecording_[timestampSlot_][scopeIndex])
            return FailText("EndGpuTimestamp: no active timestamp scope");
        const UINT first = static_cast<UINT>(
            (timestampSlot_ * kGpuTimestampScopeCount + scopeIndex) * 2);
        commandList_->EndQuery(timestampQueryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first + 1);
        commandList_->ResolveQueryData(timestampQueryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP,
                                       first, 2, timestampReadback_.Get(),
                                       static_cast<UINT64>(first) * sizeof(UINT64));
        timestampRecording_[timestampSlot_][scopeIndex] = false;
        timestampRecorded_[timestampSlot_][scopeIndex] = true;
        return true;
    }
    std::uint64_t LastGpuTimeNanoseconds() const noexcept override {
        HarvestGpuTimestamps();
        return lastGpuTimeNanoseconds_;
    }
    std::uint64_t LastGpuTimestampSerial() const noexcept override {
        HarvestGpuTimestamps();
        return lastGpuTimestampSerial_;
    }
    std::uint64_t LastSubmittedSerial() const noexcept override {
        return fenceValue_;
    }
    std::size_t CollectGpuTimestamps(GpuTimestampResult* out, std::size_t capacity) override {
        if (!out || !capacity) return 0;
        HarvestGpuTimestamps();
        const std::size_t count = std::min(capacity, timestampResultCount_);
        for (std::size_t i = 0; i < count; ++i)
            out[i] = timestampResults_[(timestampResultHead_ + i) % kTimestampResultCapacity];
        timestampResultHead_ = (timestampResultHead_ + count) % kTimestampResultCapacity;
        timestampResultCount_ -= count;
        return count;
    }

    // --- IDevice: swap chain -------------------------------------------------
    SwapChainHandle CreateSwapChain(const DeviceDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.nativeWindow) return FailHandle("CreateSwapChain requires a native window");
        if (!desc.surfaceWidth || !desc.surfaceHeight) return FailHandle("CreateSwapChain requires a nonzero surface size");

        SwapChainEntry entry;
        DXGI_SWAP_CHAIN_DESC1 swapDesc{};
        swapDesc.Width = desc.surfaceWidth;
        swapDesc.Height = desc.surfaceHeight;
        swapDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swapDesc.SampleDesc.Count = 1;
        swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapDesc.BufferCount = kSwapChainBufferCount;
        swapDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        ComPtr<IDXGISwapChain1> baseSwap;
        HRESULT hr = factory_->CreateSwapChainForHwnd(queue_.Get(), static_cast<HWND>(desc.nativeWindow),
                                                      &swapDesc, nullptr, nullptr, &baseSwap);
        if (FAILED(hr)) return FailHandle("CreateSwapChainForHwnd", hr);
        if (FAILED(hr = baseSwap.As(&entry.swapChain))) return FailHandle("Query IDXGISwapChain3", hr);
        factory_->MakeWindowAssociation(static_cast<HWND>(desc.nativeWindow), DXGI_MWA_NO_ALT_ENTER);

        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
        heapDesc.NumDescriptors = kSwapChainBufferCount;
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        if (FAILED(hr = device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&entry.rtvHeap))))
            return FailHandle("Create RTV heap", hr);
        entry.rtvStride = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = entry.rtvHeap->GetCPUDescriptorHandleForHeapStart();
        for (UINT i = 0; i < kSwapChainBufferCount; ++i) {
            if (FAILED(hr = entry.swapChain->GetBuffer(i, IID_PPV_ARGS(&entry.targets[i]))))
                return FailHandle("Get swap-chain buffer", hr);
            device_->CreateRenderTargetView(entry.targets[i].Get(), nullptr, rtv);
            rtv.ptr += entry.rtvStride;
        }
        entry.frameIndex = entry.swapChain->GetCurrentBackBufferIndex();
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        vsync_ = desc.vsync;
        // v1: one swap chain per device (contract §6); the backend remembers
        // it so Encode/Resize/Present entry points that take no handle still
        // address the right target.
        swapChainHandle_ = swapChains_.Add(std::move(entry));
        return swapChainHandle_;
    }

    bool ResizeSwapChain(std::uint32_t width, std::uint32_t height) override {
        if (!width || !height) return true;
        SwapChainEntry* entry = swapChains_.Get(swapChainHandle_);
        if (!entry) return FailText("ResizeSwapChain: no swap chain");
        WaitAll();
        for (auto& value : frameFenceValues_) value = 0;
        for (auto& target : entry->targets) target.Reset();
        HRESULT hr = entry->swapChain->ResizeBuffers(kSwapChainBufferCount, width, height,
                                                     DXGI_FORMAT_R8G8B8A8_UNORM, 0);
        if (FAILED(hr)) {
            width_ = height_ = 0;
            return Fail("ResizeBuffers", hr);
        }
        width_ = width;
        height_ = height;
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = entry->rtvHeap->GetCPUDescriptorHandleForHeapStart();
        for (UINT i = 0; i < kSwapChainBufferCount; ++i) {
            if (FAILED(hr = entry->swapChain->GetBuffer(i, IID_PPV_ARGS(&entry->targets[i]))))
                return Fail("Get swap-chain buffer", hr);
            device_->CreateRenderTargetView(entry->targets[i].Get(), nullptr, rtv);
            rtv.ptr += entry->rtvStride;
        }
        entry->frameIndex = entry->swapChain->GetCurrentBackBufferIndex();
        return true;
    }

    // --- staging ring helpers (open tasks §4.1) ------------------------------
    // Returns a staging offset for `bytes`, or kStagingInvalid on honest
    // exhaustion: wrapping is only allowed once every outstanding span has
    // been provably consumed by the GPU. A queued (fence 0) span blocks the
    // wrap — refusing here beats faking progress.
    std::uint64_t AllocStaging(std::uint64_t bytes) {
        if (bytes == 0u || bytes > kStagingBytes)
            return kStagingInvalid;
        const std::uint64_t completed = CompletedValue();
        while (!stagingSpans_.empty() && stagingSpans_.front().fence &&
               stagingSpans_.front().fence <= completed) {
            stagingSpans_.erase(stagingSpans_.begin());
        }
        if (stagingHead_ + bytes > kStagingBytes) {
            for (const StagingSpan& span : stagingSpans_) {
                if (span.fence == 0) return kStagingInvalid;
                if (span.fence > completed) {
                    if (FAILED(fence_->SetEventOnCompletion(span.fence, fenceEvent_)))
                        return kStagingInvalid;
                    WaitForSingleObject(fenceEvent_, INFINITE);
                }
            }
            stagingSpans_.clear();
            stagingHead_ = 0;
        }
        const std::uint64_t offset = stagingHead_;
        stagingHead_ += (bytes + 15ull) & ~15ull; // 16-byte alignment
        stagingSpans_.push_back({offset, stagingHead_, 0});
        return offset;
    }

    bool QueueStagedCopy(
        ID3D12Resource* destination,
        std::uint64_t destinationOffset,
        const void* data,
        std::uint64_t bytes) {
        if (!destination || !data || bytes == 0u)
            return FailText("QueueStagedCopy: invalid arguments");

        const std::uint64_t ringOffset = AllocStaging(bytes);
        if (ringOffset != kStagingInvalid) {
            std::memcpy(
                stagingMapped_ + ringOffset, data,
                static_cast<std::size_t>(bytes));
            pendingCopies_.push_back({
                destination, destinationOffset,
                staging_.Get(), ringOffset, bytes
            });
            return true;
        }

        // Scene setup can legitimately queue more than the fixed fast-ring
        // capacity before the first command list begins. Spill into a small
        // number of persistently mapped upload slabs rather than allocating one
        // committed resource per logical copy. Large cold-start scenes can
        // otherwise create thousands of upload resources in a single frame.
        const std::uint64_t alignedBytes = (bytes + 15ull) & ~15ull;
        if (pendingOverflowUploads_.empty() ||
            pendingOverflowUploads_.back().head + alignedBytes >
                pendingOverflowUploads_.back().capacity) {
            const std::uint64_t capacity =
                (std::max)(kOverflowUploadSlabBytes, alignedBytes);
            D3D12_HEAP_PROPERTIES uploadHeap{D3D12_HEAP_TYPE_UPLOAD};
            D3D12_RESOURCE_DESC uploadDesc{};
            uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
            uploadDesc.Width = capacity;
            uploadDesc.Height = 1;
            uploadDesc.DepthOrArraySize = 1;
            uploadDesc.MipLevels = 1;
            uploadDesc.Format = DXGI_FORMAT_UNKNOWN;
            uploadDesc.SampleDesc.Count = 1;
            uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

            PendingOverflowUpload slab;
            HRESULT hr = device_->CreateCommittedResource(
                &uploadHeap, D3D12_HEAP_FLAG_NONE, &uploadDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                IID_PPV_ARGS(&slab.resource));
            if (FAILED(hr))
                return FailText(
                    "QueueStagedCopy: overflow upload slab allocation failed");
            void* mapped = nullptr;
            const D3D12_RANGE noRead{0, 0};
            hr = slab.resource->Map(0, &noRead, &mapped);
            if (FAILED(hr) || !mapped)
                return FailText(
                    "QueueStagedCopy: overflow upload slab map failed");
            slab.mapped = static_cast<std::uint8_t*>(mapped);
            slab.capacity = capacity;
            pendingOverflowUploads_.push_back(std::move(slab));
        }

        PendingOverflowUpload& slab = pendingOverflowUploads_.back();
        const std::uint64_t sourceOffset = slab.head;
        std::memcpy(slab.mapped + sourceOffset, data,
                    static_cast<std::size_t>(bytes));
        slab.head += alignedBytes;
        pendingCopies_.push_back({
            destination, destinationOffset,
            slab.resource.Get(), sourceOffset, bytes
        });
        return true;
    }

    // Records every queued copy into the freshly reset command list, grouped
    // per touched slab: one COMMON→COPY_DEST barrier, all copies into it, one
    // barrier back. Same-list ordering puts the copies before any draw;
    // buffers implicitly promote from COMMON for VB/IB use afterwards.
    void RecordPendingCopies() {
        if (pendingCopies_.empty()) return;
        if (std::getenv("BLACK_ENGINE_TRACE_STAGING")) {
            std::uint64_t totalBytes = 0u;
            for (const PendingCopy& copy : pendingCopies_)
                totalBytes += copy.bytes;
            std::fprintf(stderr,
                "D3D12 staging copies=%zu overflowSlabs=%zu bytes=%llu\n",
                pendingCopies_.size(), pendingOverflowUploads_.size(),
                static_cast<unsigned long long>(totalBytes));
            std::fflush(stderr);
        }
        std::vector<ID3D12Resource*> touched;
        for (const PendingCopy& copy : pendingCopies_) {
            if (std::find(touched.begin(), touched.end(), copy.dst) == touched.end())
                touched.push_back(copy.dst);
        }
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        for (ID3D12Resource* slab : touched) {
            barrier.Transition.pResource = slab;
            barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
            barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            commandList_->ResourceBarrier(1, &barrier);
        }
        for (const PendingCopy& copy : pendingCopies_)
            commandList_->CopyBufferRegion(
                copy.dst, copy.dstOffset,
                copy.srcResource, copy.srcOffset, copy.bytes);
        for (ID3D12Resource* slab : touched) {
            barrier.Transition.pResource = slab;
            barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
            barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COMMON;
            commandList_->ResourceBarrier(1, &barrier);
        }
        pendingCopies_.clear();
        for (auto& slab : pendingOverflowUploads_) {
            if (slab.resource && slab.mapped)
                slab.resource->Unmap(0, nullptr);
            slab.mapped = nullptr;
            ComPtr<ID3D12DeviceChild> child;
            if (slab.resource && SUCCEEDED(slab.resource.As(&child)))
                retired_.Retire(std::move(child));
        }
        pendingOverflowUploads_.clear();
    }

    // --- device-local arena helpers (open tasks §4.1) ------------------------
    // Returns {slabIndex, offset} for `aligned` bytes, or {-1,0} on honest
    // failure. Freed ranges are reusable only once their proving fence has
    // completed; a freed-but-unsubmitted range (fence 0) is never reused.
    // A full slab grows the arena by one placed slab (heap creation is the
    // only expensive step, amortized over 64 MiB).
    struct ArenaRange { int slab = -1; std::uint64_t offset = 0; };
    ArenaRange AllocArena(std::uint64_t aligned) {
        const std::uint64_t completed = CompletedValue();
        for (size_t s = 0; s < arenaSlabs_.size(); ++s) {
            ArenaSlab& slab = arenaSlabs_[s];
            for (size_t i = 0; i < slab.freeBlocks.size(); ++i) {
                if (slab.freeBlocks[i].bytes >= aligned && slab.freeBlocks[i].fenceFree &&
                    slab.freeBlocks[i].fenceFree <= completed) {
                    const std::uint64_t offset = slab.freeBlocks[i].offset;
                    slab.freeBlocks.erase(slab.freeBlocks.begin() + i);
                    return {static_cast<int>(s), offset};
                }
            }
            if (slab.head + aligned <= kArenaSlabBytes) {
                const std::uint64_t offset = slab.head;
                slab.head += aligned;
                return {static_cast<int>(s), offset};
            }
        }
        // Grow: new slab (heap + one placed 64 KiB-aligned mega-buffer).
        HRESULT hr;
        ArenaSlab slab;
        D3D12_HEAP_DESC heapDesc{};
        heapDesc.SizeInBytes = kArenaSlabBytes;
        heapDesc.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
        heapDesc.Flags = D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;
        if (FAILED(hr = device_->CreateHeap(&heapDesc, IID_PPV_ARGS(&slab.heap))))
            return {}; // honest failure; LastError set by caller's FailHandle
        D3D12_RESOURCE_DESC slabDesc{D3D12_RESOURCE_DIMENSION_BUFFER, 0, kArenaSlabBytes, 1, 1, 1,
                                     DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
                                     D3D12_RESOURCE_FLAG_NONE};
        if (FAILED(hr = device_->CreatePlacedResource(slab.heap.Get(), 0, &slabDesc,
                                                      D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                      IID_PPV_ARGS(&slab.buffer))))
            return {};
        slab.base = slab.buffer->GetGPUVirtualAddress();
        const std::uint64_t offset = slab.head; // 0
        slab.head += aligned;
        arenaSlabs_.push_back(std::move(slab));
        return {static_cast<int>(arenaSlabs_.size()) - 1, offset};
    }

    // --- IDevice: resources --------------------------------------------------
    BufferHandle CreateBuffer(const BufferDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.sizeBytes) return FailHandle("CreateBuffer: zero size");
        if (!desc.usage) return FailHandle("CreateBuffer: no usage");
        if (desc.sizeBytes > static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)()))
            return FailHandle("CreateBuffer: size exceeds host addressable range");
        if (desc.persistentMap && desc.residency != MemoryResidency::HostVisible)
            return FailHandle("CreateBuffer: persistentMap requires HostVisible residency");
        const std::uint16_t writableStorage =
            static_cast<std::uint16_t>(BufferUsage::Storage);
        const std::uint16_t readOnlyStorage =
            static_cast<std::uint16_t>(BufferUsage::StorageReadOnly);
        const std::uint16_t anyStorage = writableStorage | readOnlyStorage;
        if (desc.residency == MemoryResidency::Readback &&
            ((desc.usage & static_cast<std::uint16_t>(BufferUsage::CopyDestination)) == 0 ||
             (desc.usage & anyStorage) || desc.initialData || desc.persistentMap))
            return FailHandle("CreateBuffer: Readback requires CopyDestination and forbids storage/initialData/persistentMap");
        if (desc.residency == MemoryResidency::HostVisible &&
            (desc.usage & anyStorage))
            return FailHandle("CreateBuffer: storage buffers require DeviceLocal residency");
        if (desc.persistentMap &&
            (desc.usage & static_cast<std::uint16_t>(BufferUsage::Index)))
            return FailHandle("CreateBuffer: D3D12 updateable buffers are restricted to the vertex-stream path");
        D3D12_RESOURCE_DESC resourceDesc{D3D12_RESOURCE_DIMENSION_BUFFER, 0, desc.sizeBytes, 1, 1,
                                         1, DXGI_FORMAT_UNKNOWN, {1, 0},
                                         D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
                                         (desc.usage & writableStorage)
                                             ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE};
        BufferEntry entry;
        entry.sizeBytes = desc.sizeBytes;
        entry.usage = desc.usage;
        entry.residency = desc.residency;
        HRESULT hr;
        if (desc.residency == MemoryResidency::Readback) {
            D3D12_HEAP_PROPERTIES readbackHeap{D3D12_HEAP_TYPE_READBACK};
            hr = device_->CreateCommittedResource(&readbackHeap, D3D12_HEAP_FLAG_NONE, &resourceDesc,
                D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&entry.resource));
            if (FAILED(hr)) return FailHandle("CreateBuffer readback resource", hr);
            entry.gpuAddress = entry.resource->GetGPUVirtualAddress();
            entry.state = BufferState::CopyDestination;
            return buffers_.Add(std::move(entry));
        }
        if (desc.residency == MemoryResidency::DeviceLocal &&
            (desc.usage & anyStorage)) {
            D3D12_HEAP_PROPERTIES defaultHeap{D3D12_HEAP_TYPE_DEFAULT};
            hr = device_->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &resourceDesc,
                D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&entry.resource));
            if (FAILED(hr)) return FailHandle("CreateBuffer storage resource", hr);
            entry.gpuAddress = entry.resource->GetGPUVirtualAddress();
            entry.state = BufferState::Undefined;
            if (desc.initialData &&
                !QueueStagedCopy(entry.resource.Get(), 0u,
                                 desc.initialData, desc.sizeBytes))
                return {};
            return buffers_.Add(std::move(entry));
        }
        if (desc.residency == MemoryResidency::DeviceLocal) {
            // 4.1 iteration 4 (open tasks §4.1): a sub-allocated range of one
            // placed mega-buffer slab — no per-buffer heap commit, no per-buffer
            // placement alignment. Initial contents ride the batched staging
            // ring into the next command list before any draw; buffers decay
            // to COMMON after ExecuteCommandLists and implicitly promote for
            // VB/IB use, so no CPU wait is ever taken per buffer.
            const std::uint64_t aligned =
                (desc.sizeBytes + kArenaAllocAlign - 1) & ~(kArenaAllocAlign - 1);
            const ArenaRange range = AllocArena(aligned);
            if (range.slab < 0)
                return FailHandle("CreateBuffer: device-local arena slab creation failed", E_OUTOFMEMORY);
            ArenaSlab& slab = arenaSlabs_[static_cast<size_t>(range.slab)];
            entry.arenaSlab = range.slab;
            entry.arenaOffset = range.offset;
            entry.arenaBytes = aligned;
            entry.resource = slab.buffer; // shared slab; destroy frees the range, not the resource
            entry.gpuAddress = slab.base + range.offset;
            if (desc.initialData &&
                !QueueStagedCopy(slab.buffer.Get(), range.offset,
                                 desc.initialData, desc.sizeBytes))
                return {};
            return buffers_.Add(std::move(entry));
        }
        // v1 honesty (HostVisible path): the upload heap exactly like the
        // verified renderer.
        D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_UPLOAD};
        hr = device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &resourceDesc,
                                              D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                              IID_PPV_ARGS(&entry.resource));
        if (FAILED(hr)) return FailHandle("CreateBuffer resource", hr);
        if (desc.persistentMap) {
            void* mapped = nullptr;
            const D3D12_RANGE readRange{0, 0};
            if (FAILED(hr = entry.resource->Map(0, &readRange, &mapped)))
                return FailHandle("Map persistent buffer", hr);
            entry.persistentMapped = static_cast<std::uint8_t*>(mapped);
            if (desc.initialData) {
                std::memcpy(entry.persistentMapped, desc.initialData, static_cast<size_t>(desc.sizeBytes));
            }
        } else if (desc.initialData) {
            void* mapped = nullptr;
            const D3D12_RANGE readRange{0, 0};
            if (FAILED(hr = entry.resource->Map(0, &readRange, &mapped)))
                return FailHandle("Map buffer", hr);
            std::memcpy(mapped, desc.initialData, static_cast<size_t>(desc.sizeBytes));
            entry.resource->Unmap(0, nullptr);
        }
        entry.gpuAddress = entry.resource->GetGPUVirtualAddress();
        return buffers_.Add(std::move(entry));
    }

    bool UpdateBuffer(BufferHandle handle, std::uint64_t offsetBytes,
                      const void* data, std::uint64_t sizeBytes) override {
        if (!initialized_) return FailText("Device not initialized");
        BufferEntry* entry = buffers_.Get(handle);
        if (!entry || !data || !sizeBytes || offsetBytes > entry->sizeBytes ||
            sizeBytes > entry->sizeBytes - offsetBytes)
            return FailText("UpdateBuffer: invalid buffer or range");
        if (entry->persistentMapped) {
            std::memcpy(entry->persistentMapped + static_cast<size_t>(offsetBytes), data,
                        static_cast<size_t>(sizeBytes));
            return true;
        }
        if (entry->residency != MemoryResidency::DeviceLocal ||
            !(entry->usage & static_cast<std::uint16_t>(BufferUsage::CopyDestination)) ||
            entry->state != BufferState::Undefined)
            return FailText("UpdateBuffer: non-mapped updates require an idle DeviceLocal CopyDestination buffer in Undefined state");
        const std::uint64_t dstOffset =
            entry->arenaSlab >= 0
                ? entry->arenaOffset + offsetBytes
                : offsetBytes;
        return QueueStagedCopy(
            entry->resource.Get(), dstOffset, data, sizeBytes);
    }

    TextureHandle CreateTexture(const TextureDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.width || !desc.height || desc.residency != MemoryResidency::DeviceLocal)
            return FailHandle("CreateTexture: invalid extent or residency");
        const bool depth = (desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)) != 0;
        const bool color = (desc.usage & static_cast<std::uint16_t>(TextureUsage::RenderTarget)) != 0;
        if (depth == color) return FailHandle("CreateTexture: exactly one of DepthStencil or RenderTarget is required");
        if (depth && desc.format != TextureFormat::Depth32_Float)
            return FailHandle("CreateTexture: only D32_FLOAT depth is supported");
        if (color && desc.format != TextureFormat::RGBA8_Unorm)
            return FailHandle("CreateTexture: only RGBA8 render targets are supported");
        const bool sampled = (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)) != 0;
        if (sampled && depth)
            return FailHandle("CreateTexture: H0.1 sampled depth textures are not implemented");

        D3D12_RESOURCE_DESC resourceDesc{};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Width = desc.width;
        resourceDesc.Height = desc.height;
        resourceDesc.DepthOrArraySize = 1;
        resourceDesc.MipLevels = 1;
        resourceDesc.Format = color ? DXGI_FORMAT_R8G8B8A8_UNORM : DXGI_FORMAT_D32_FLOAT;
        resourceDesc.SampleDesc.Count = 1;
        resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resourceDesc.Flags = depth ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Storage))
            resourceDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_CLEAR_VALUE clearValue{};
        clearValue.Format = resourceDesc.Format;
        if (depth) clearValue.DepthStencil.Depth = 1.0f;
        else clearValue.Color[3] = 1.0f;
        TextureEntry entry;
        entry.format = resourceDesc.Format;
        entry.depthStencil = depth;
        entry.sampled = sampled;
        entry.state = TextureState::Undefined;
        const D3D12_RESOURCE_STATES initialState = D3D12_RESOURCE_STATE_COMMON;
        HRESULT hr = device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &resourceDesc,
                                                      initialState, &clearValue, IID_PPV_ARGS(&entry.resource));
        if (FAILED(hr)) return FailHandle("Create render/depth texture", hr);
        if (depth) {
            if (!dsvHeap_) {
                D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
                heapDesc.NumDescriptors = 1;
                heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
                hr = device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&dsvHeap_));
                if (FAILED(hr)) return FailHandle("Create DSV heap", hr);
            }
            device_->CreateDepthStencilView(entry.resource.Get(), nullptr,
                                            dsvHeap_->GetCPUDescriptorHandleForHeapStart());
            entry.state = TextureState::Undefined;
        } else {
            D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
            heapDesc.NumDescriptors = 1;
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            hr = device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&entry.rtvHeap));
            if (FAILED(hr)) return FailHandle("Create offscreen RTV heap", hr);
            device_->CreateRenderTargetView(entry.resource.Get(), nullptr,
                                            entry.rtvHeap->GetCPUDescriptorHandleForHeapStart());
        }
        return textures_.Add(std::move(entry));
    }

    TextureHeapHandle CreateTextureHeap(const TextureHeapDesc& desc) override {
        if (!initialized_ || !desc.sizeBytes || !desc.alignmentBytes)
            return FailHandle("CreateTextureHeap: invalid size/alignment");
        D3D12_HEAP_DESC heapDesc{};
        heapDesc.SizeInBytes = desc.sizeBytes;
        heapDesc.Alignment = desc.alignmentBytes;
        heapDesc.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
        heapDesc.Properties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        heapDesc.Properties.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
        heapDesc.Properties.CreationNodeMask = 1;
        heapDesc.Properties.VisibleNodeMask = 1;
        heapDesc.Flags = D3D12_HEAP_FLAG_ALLOW_ALL_BUFFERS_AND_TEXTURES;
        TextureHeapEntry entry;
        const HRESULT hr = device_->CreateHeap(&heapDesc, IID_PPV_ARGS(&entry.heap));
        if (FAILED(hr)) return FailHandle("Create transient texture heap", hr);
        entry.sizeBytes = desc.sizeBytes;
        entry.alignmentBytes = desc.alignmentBytes;
        return textureHeaps_.Add(std::move(entry));
    }

    TextureHandle CreatePlacedTexture(const TextureDesc& desc, TextureHeapHandle heapHandle,
                                      std::uint64_t offsetBytes) override {
        if (!initialized_) return FailHandle("CreatePlacedTexture: device not initialized");
        TextureHeapEntry* heap = textureHeaps_.Get(heapHandle);
        if (!heap) return FailHandle("CreatePlacedTexture: invalid heap");
        TextureMemoryRequirements requirements{};
        if (!GetTextureMemoryRequirements(desc, requirements) ||
            requirements.dedicatedAllocationRequired ||
            offsetBytes % requirements.alignmentBytes != 0 ||
            offsetBytes > heap->sizeBytes ||
            requirements.sizeBytes > heap->sizeBytes - offsetBytes)
            return FailHandle("CreatePlacedTexture: native allocation requirements are not satisfied");
        const bool depth = (desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)) != 0;
        const bool color = (desc.usage & static_cast<std::uint16_t>(TextureUsage::RenderTarget)) != 0;
        if (depth == color || (depth && desc.format != TextureFormat::Depth32_Float) ||
            (color && desc.format != TextureFormat::RGBA8_Unorm) ||
            (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)))
            return FailHandle("CreatePlacedTexture: sampled placed images require the next H0 descriptor step");
        D3D12_RESOURCE_DESC resourceDesc{};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Width = desc.width;
        resourceDesc.Height = desc.height;
        resourceDesc.DepthOrArraySize = 1;
        resourceDesc.MipLevels = 1;
        resourceDesc.Format = depth ? DXGI_FORMAT_D32_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
        resourceDesc.SampleDesc.Count = 1;
        resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resourceDesc.Flags = depth ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Storage))
            resourceDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        D3D12_CLEAR_VALUE clearValue{};
        clearValue.Format = resourceDesc.Format;
        if (depth) clearValue.DepthStencil.Depth = 1.0f;
        else clearValue.Color[3] = 1.0f;
        TextureEntry entry;
        entry.format = resourceDesc.Format;
        entry.depthStencil = depth;
        entry.state = TextureState::Undefined;
        entry.heap = heapHandle;
        const HRESULT hr = device_->CreatePlacedResource(heap->heap.Get(), offsetBytes, &resourceDesc,
            D3D12_RESOURCE_STATE_COMMON, &clearValue, IID_PPV_ARGS(&entry.resource));
        if (FAILED(hr)) return FailHandle("CreatePlacedResource transient texture", hr);
        if (depth) {
            D3D12_DESCRIPTOR_HEAP_DESC dsvDesc{};
            dsvDesc.NumDescriptors = 1;
            dsvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
            const HRESULT dsvHr = device_->CreateDescriptorHeap(&dsvDesc, IID_PPV_ARGS(&entry.dsvHeap));
            if (FAILED(dsvHr)) return FailHandle("Create placed texture DSV heap", dsvHr);
            device_->CreateDepthStencilView(entry.resource.Get(), nullptr,
                entry.dsvHeap->GetCPUDescriptorHandleForHeapStart());
        } else {
            D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
            rtvDesc.NumDescriptors = 1;
            rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            const HRESULT rtvHr = device_->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&entry.rtvHeap));
            if (FAILED(rtvHr)) return FailHandle("Create placed texture RTV heap", rtvHr);
            device_->CreateRenderTargetView(entry.resource.Get(), nullptr, entry.rtvHeap->GetCPUDescriptorHandleForHeapStart());
        }
        const TextureHandle result = textures_.Add(std::move(entry));
        ++heap->liveTextures;
        return result;
    }

    bool AliasingBarrier(CommandListHandle handle, TextureHandle beforeHandle,
                         TextureHandle afterHandle) override {
        if (!ValidCommandList(handle)) return FailText("AliasingBarrier: invalid command list");
        TextureEntry* before = textures_.Get(beforeHandle);
        TextureEntry* after = textures_.Get(afterHandle);
        if (!before || !after || !before->heap || before->heap != after->heap || beforeHandle == afterHandle)
            return FailText("AliasingBarrier: textures must be distinct occupants of the same placed heap");
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_ALIASING;
        barrier.Aliasing.pResourceBefore = before->resource.Get();
        barrier.Aliasing.pResourceAfter = after->resource.Get();
        commandList_->ResourceBarrier(1, &barrier);
        after->state = TextureState::Undefined;
        return true;
    }

    bool GetTextureMemoryRequirements(const TextureDesc& desc, TextureMemoryRequirements& out) override {
        if (!initialized_ || !desc.width || !desc.height) return FailText("GetTextureMemoryRequirements: invalid device or extent");
        const bool depth = (desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)) != 0;
        const bool color = (desc.usage & static_cast<std::uint16_t>(TextureUsage::RenderTarget)) != 0;
        if (depth == color || (depth && desc.format != TextureFormat::Depth32_Float) ||
            (color && desc.format != TextureFormat::RGBA8_Unorm))
            return FailText("GetTextureMemoryRequirements: unsupported texture description");
        D3D12_RESOURCE_DESC resourceDesc{};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Width = desc.width;
        resourceDesc.Height = desc.height;
        resourceDesc.DepthOrArraySize = 1;
        resourceDesc.MipLevels = 1;
        resourceDesc.Format = depth ? DXGI_FORMAT_D32_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
        resourceDesc.SampleDesc.Count = 1;
        resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resourceDesc.Flags = depth ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Storage))
            resourceDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        const D3D12_RESOURCE_ALLOCATION_INFO allocation = device_->GetResourceAllocationInfo(0, 1, &resourceDesc);
        if (allocation.SizeInBytes == UINT64_MAX || !allocation.Alignment)
            return FailText("GetTextureMemoryRequirements: GetResourceAllocationInfo failed");
        out = {};
        out.sizeBytes = allocation.SizeInBytes;
        out.alignmentBytes = allocation.Alignment;
        return true;
    }

    bool TransitionTexture(CommandListHandle handle, TextureHandle texture, TextureState after) override {
        if (!ValidCommandList(handle)) return FailText("TransitionTexture: invalid command list");
        TextureEntry* entry = textures_.Get(texture);
        if (!entry)
            return FailText("TransitionTexture: invalid texture");
        const TextureState before = entry->state;
        if (before == after) {
            if (after == TextureState::Storage) {
                D3D12_RESOURCE_BARRIER uavBarrier{};
                uavBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
                uavBarrier.UAV.pResource = entry->resource.Get();
                commandList_->ResourceBarrier(1, &uavBarrier);
            }
            return true;
        }
        const auto nativeState = [](TextureState state) -> D3D12_RESOURCE_STATES {
            switch (state) {
            case TextureState::Undefined: return D3D12_RESOURCE_STATE_COMMON;
            case TextureState::ColorAttachment: return D3D12_RESOURCE_STATE_RENDER_TARGET;
            case TextureState::DepthAttachment: return D3D12_RESOURCE_STATE_DEPTH_WRITE;
            case TextureState::ShaderRead: return D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
            case TextureState::Storage: return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
            case TextureState::CopySource: return D3D12_RESOURCE_STATE_COPY_SOURCE;
            case TextureState::CopyDestination: return D3D12_RESOURCE_STATE_COPY_DEST;
            case TextureState::Present: return D3D12_RESOURCE_STATE_COMMON;
            }
            return D3D12_RESOURCE_STATE_COMMON;
        };
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = entry->resource.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = nativeState(before);
        barrier.Transition.StateAfter = nativeState(after);
        commandList_->ResourceBarrier(1, &barrier);
        entry->state = after;
        return true;
    }

    bool BeginTextureRenderPass(CommandListHandle handle, TextureHandle color,
                                TextureHandle depth, const float clearColor[4]) override {
        if (!ValidCommandList(handle) || offscreenPassActive_ || !clearColor)
            return FailText("BeginTextureRenderPass: invalid command list or nested pass");
        TextureEntry* colorEntry = textures_.Get(color);
        const TextureEntry* depthEntry = textures_.Get(depth);
        if (!colorEntry || colorEntry->depthStencil || colorEntry->state != TextureState::ColorAttachment ||
            !depthEntry || !depthEntry->depthStencil)
            return FailText("BeginTextureRenderPass: invalid color/depth target state");
        const D3D12_CPU_DESCRIPTOR_HANDLE rtv = colorEntry->rtvHeap->GetCPUDescriptorHandleForHeapStart();
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsvHeap_->GetCPUDescriptorHandleForHeapStart();
        commandList_->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        commandList_->ClearRenderTargetView(rtv, clearColor, 0, nullptr);
        commandList_->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        activeOffscreenTexture_ = color;
        offscreenPassActive_ = true;
        renderPassActive_ = true;
        return true;
    }

    bool CopyTextureToSwapChain(CommandListHandle handle, TextureHandle source,
                                SwapChainHandle target) override {
        if (!ValidCommandList(handle) || offscreenPassActive_ || target != swapChainHandle_)
            return FailText("CopyTextureToSwapChain: invalid command list, pass state, or swap chain");
        const TextureEntry* src = textures_.Get(source);
        SwapChainEntry* swap = swapChains_.Get(target);
        if (!src || src->depthStencil || src->state != TextureState::CopySource || !swap)
            return FailText("CopyTextureToSwapChain: source must be an RGBA8 CopySource texture");
        const D3D12_RESOURCE_DESC srcDesc = src->resource->GetDesc();
        const D3D12_RESOURCE_DESC dstDesc = swap->targets[swap->frameIndex]->GetDesc();
        if (srcDesc.Width != dstDesc.Width || srcDesc.Height != dstDesc.Height || srcDesc.Format != dstDesc.Format)
            return FailText("CopyTextureToSwapChain: source extent/format mismatch");
        D3D12_RESOURCE_BARRIER toCopy{};
        toCopy.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toCopy.Transition.pResource = swap->targets[swap->frameIndex].Get();
        toCopy.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        toCopy.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        toCopy.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        commandList_->ResourceBarrier(1, &toCopy);
        commandList_->CopyResource(swap->targets[swap->frameIndex].Get(), src->resource.Get());
        std::swap(toCopy.Transition.StateBefore, toCopy.Transition.StateAfter);
        commandList_->ResourceBarrier(1, &toCopy);
        return true;
    }

    bool CopyTextureToBuffer(CommandListHandle handle, TextureHandle source,
                             BufferHandle destination,
                             std::uint64_t destinationOffset,
                             std::uint32_t rowPitchBytes) override {
        if (!ValidCommandList(handle) || offscreenPassActive_)
            return FailText("CopyTextureToBuffer: invalid command list or active render pass");
        TextureEntry* src = textures_.Get(source);
        BufferEntry* dst = buffers_.Get(destination);
        if (!src || !src->resource || src->state != TextureState::CopySource ||
            !dst || !dst->resource ||
            !(dst->usage & static_cast<std::uint16_t>(BufferUsage::CopyDestination)) ||
            dst->state != BufferState::CopyDestination)
            return FailText("CopyTextureToBuffer: source/destination state or usage mismatch");
        const D3D12_RESOURCE_DESC srcDesc = src->resource->GetDesc();
        if (srcDesc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
            srcDesc.DepthOrArraySize != 1 || srcDesc.MipLevels != 1 ||
            (srcDesc.Format != DXGI_FORMAT_R8G8B8A8_UNORM &&
             srcDesc.Format != DXGI_FORMAT_D32_FLOAT))
            return FailText("CopyTextureToBuffer: only single-mip RGBA8/D32 textures are supported");
        const std::uint64_t tightRowBytes =
            static_cast<std::uint64_t>(srcDesc.Width) * 4u;
        if (rowPitchBytes < tightRowBytes || (rowPitchBytes & 255u) != 0u ||
            (destinationOffset & 511u) != 0u)
            return FailText("CopyTextureToBuffer: row pitch/offset alignment mismatch");
        const std::uint64_t copyBytes =
            static_cast<std::uint64_t>(rowPitchBytes) * srcDesc.Height;
        if (destinationOffset > dst->sizeBytes ||
            copyBytes > dst->sizeBytes - destinationOffset)
            return FailText("CopyTextureToBuffer: destination range too small");

        D3D12_TEXTURE_COPY_LOCATION srcLocation{
            src->resource.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        srcLocation.SubresourceIndex = 0;
        D3D12_TEXTURE_COPY_LOCATION dstLocation{
            dst->resource.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        dstLocation.PlacedFootprint.Offset =
            dst->arenaSlab >= 0 ? dst->arenaOffset + destinationOffset
                                : destinationOffset;
        dstLocation.PlacedFootprint.Footprint.Format = srcDesc.Format;
        dstLocation.PlacedFootprint.Footprint.Width =
            static_cast<UINT>(srcDesc.Width);
        dstLocation.PlacedFootprint.Footprint.Height = srcDesc.Height;
        dstLocation.PlacedFootprint.Footprint.Depth = 1u;
        dstLocation.PlacedFootprint.Footprint.RowPitch = rowPitchBytes;
        commandList_->CopyTextureRegion(
            &dstLocation, 0u, 0u, 0u, &srcLocation, nullptr);
        if (std::find(pendingBufferWrites_.begin(), pendingBufferWrites_.end(),
                      destination) == pendingBufferWrites_.end())
            pendingBufferWrites_.push_back(destination);
        return true;
    }

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!source || !sourceSize || !entryPoint || !stageTarget)
            return FailHandle("CreateShader: missing source/entry/target");
        ComPtr<ID3DBlob> blob;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3DCompile(source, static_cast<SIZE_T>(sourceSize), "BlackEngine", nullptr, nullptr,
                                entryPoint, stageTarget, D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &errors);
        if (FAILED(hr)) {
            const char* stageName = stage == ShaderStage::Vertex ? "vertex" :
                                    stage == ShaderStage::Pixel ? "pixel" : "compute";
            std::string message = std::string("Compile ") + stageName +
                                  " shader failed (HRESULT 0x" + Hex(hr) + ")";
            if (errors && errors->GetBufferPointer())
                message += "\n" + std::string(static_cast<const char*>(errors->GetBufferPointer()),
                                              errors->GetBufferSize());
            lastError_ = message;
            return Handle{};
        }
        return shaders_.Add(ShaderEntry{std::move(blob), stage});
    }

    PipelineHandle CreatePipeline(const PipelineDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        const ShaderEntry* vertex = shaders_.Get(desc.vertexShader);
        const ShaderEntry* pixel = shaders_.Get(desc.pixelShader);
        if (!vertex || !pixel || vertex->stage != ShaderStage::Vertex || pixel->stage != ShaderStage::Pixel)
            return FailHandle("CreatePipeline: invalid vertex/pixel shader handles or stages");
        if (desc.sampledColorTextureV1 && desc.graphicsResourceLayoutV1)
            return FailHandle("CreatePipeline: legacy and versioned sampled layouts cannot be combined");
        bool sampledTextureEnabled = desc.sampledColorTextureV1;
        std::uint32_t sampledTextureBinding = 0;
        if (const auto* layout = desc.graphicsResourceLayoutV1) {
            if (!ValidateGraphicsResourceLayoutV1(*layout))
                return FailHandle("CreatePipeline: invalid graphics resource layout V1");
            // H0.1C.2's first live consumer supports one fragment Texture2D.
            // Other declared V1 resource kinds are reserved, not yet implemented.
            if (layout->bindingCount != 1 ||
                layout->bindings[0].kind != GraphicsResourceKindV1::SampledTexture2D ||
                layout->bindings[0].stage != GraphicsResourceStageV1::Fragment)
                return FailHandle("CreatePipeline: graphics resource layout kind/count unsupported");
            sampledTextureEnabled = true;
            sampledTextureBinding = layout->bindings[0].binding;
        }

        D3D12_ROOT_PARAMETER rootParameter{};
        rootParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        rootParameter.Constants.ShaderRegister = 0;
        rootParameter.Constants.RegisterSpace = 0;
        rootParameter.Constants.Num32BitValues = 16; // the v1 64-byte WVP block
        rootParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        D3D12_ROOT_PARAMETER lightingParameter{};
        lightingParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        lightingParameter.Constants.ShaderRegister = 1;
        lightingParameter.Constants.RegisterSpace = 0;
        lightingParameter.Constants.Num32BitValues = 16;
        lightingParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_PARAMETER normalParameter{};
        normalParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        normalParameter.Constants.ShaderRegister = 2;
        normalParameter.Constants.RegisterSpace = 0;
        normalParameter.Constants.Num32BitValues = 12;
        normalParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        if (desc.normalMatrixV1 && !desc.directionalLightingV1)
            return FailHandle("CreatePipeline: normal matrix needs lighting slot");
        D3D12_ROOT_PARAMETER materialParameter{};
        materialParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        materialParameter.Constants.ShaderRegister = 3;
        materialParameter.Constants.RegisterSpace = 0;
        materialParameter.Constants.Num32BitValues = 8;
        materialParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        if (desc.materialV1 && (!desc.normalMatrixV1 || !desc.normalStreamV1))
            return FailHandle("CreatePipeline: material V1 requires lit normal stream and normal matrix");
        D3D12_DESCRIPTOR_RANGE colorRange{};
        colorRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        colorRange.NumDescriptors = 1;
        colorRange.BaseShaderRegister = sampledTextureBinding;
        colorRange.RegisterSpace = 0;
        colorRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
        D3D12_ROOT_PARAMETER colorParameter{};
        colorParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        colorParameter.DescriptorTable.NumDescriptorRanges = 1;
        colorParameter.DescriptorTable.pDescriptorRanges = &colorRange;
        colorParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        const UINT previousRootCount = desc.materialV1 ? 4u :
            (desc.normalMatrixV1 ? 3u : (desc.directionalLightingV1 ? 2u : 1u));
        D3D12_ROOT_PARAMETER rootParameters[] = {
            rootParameter, lightingParameter, normalParameter, materialParameter, colorParameter};
        // Install the texture descriptor in the next *active* root slot.
        if (sampledTextureEnabled) rootParameters[previousRootCount] = colorParameter;
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.MipLODBias = 0.0f;
        sampler.MaxAnisotropy = 1;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        sampler.MinLOD = 0.0f;
        sampler.MaxLOD = D3D12_FLOAT32_MAX;
        sampler.ShaderRegister = sampledTextureBinding;
        sampler.RegisterSpace = 0;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC rootDesc{};
        rootDesc.NumParameters = previousRootCount + (sampledTextureEnabled ? 1u : 0u);
        rootDesc.pParameters = rootParameters;
        rootDesc.NumStaticSamplers = sampledTextureEnabled ? 1u : 0u;
        rootDesc.pStaticSamplers = sampledTextureEnabled ? &sampler : nullptr;
        rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> signature;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &errors);
        if (FAILED(hr)) return FailHandle("Serialize root signature", hr);

        PipelineEntry entry;
        entry.directionalLightingV1 = desc.directionalLightingV1;
        entry.normalStreamV1 = desc.normalStreamV1;
        entry.normalMatrixV1 = desc.normalMatrixV1;
        entry.materialV1 = desc.materialV1;
        entry.sampledTextureRootIndex = sampledTextureEnabled ? previousRootCount : UINT32_MAX;
        entry.sampledTextureBinding = sampledTextureEnabled ? sampledTextureBinding : UINT32_MAX;
        hr = device_->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                          IID_PPV_ARGS(&entry.rootSignature));
        if (FAILED(hr)) return FailHandle("CreateRootSignature", hr);

        const D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"INSTANCE_WVP", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
            {"INSTANCE_WVP", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
            {"INSTANCE_WVP", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
            {"INSTANCE_WVP", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 48, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        };
        D3D12_INPUT_ELEMENT_DESC litInputLayout[7]{};
        std::copy(std::begin(inputLayout), std::end(inputLayout), std::begin(litInputLayout));
        litInputLayout[6] = {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 2, 0,
                             D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
        pso.InputLayout = desc.normalStreamV1
            ? D3D12_INPUT_LAYOUT_DESC{litInputLayout, 7}
            : D3D12_INPUT_LAYOUT_DESC{inputLayout, static_cast<UINT>(std::size(inputLayout))};
        pso.pRootSignature = entry.rootSignature.Get();
        pso.VS = {vertex->blob->GetBufferPointer(), vertex->blob->GetBufferSize()};
        pso.PS = {pixel->blob->GetBufferPointer(), pixel->blob->GetBufferSize()};
        const bool wireframeDebug =
            ::GetEnvironmentVariableA(
                "BLACK_ENGINE_WIREFRAME", nullptr, 0) != 0;
        pso.RasterizerState = {wireframeDebug ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID, D3D12_CULL_MODE_NONE, FALSE, D3D12_DEFAULT_DEPTH_BIAS,
                               D3D12_DEFAULT_DEPTH_BIAS_CLAMP, D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS, TRUE, FALSE,
                               FALSE, 0, D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF};
        pso.BlendState.AlphaToCoverageEnable = FALSE;
        pso.BlendState.IndependentBlendEnable = FALSE;
        D3D12_RENDER_TARGET_BLEND_DESC blend{};
        blend.BlendEnable = FALSE;
        blend.LogicOpEnable = FALSE;
        blend.SrcBlend = D3D12_BLEND_ONE;
        blend.DestBlend = D3D12_BLEND_ZERO;
        blend.BlendOp = D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha = D3D12_BLEND_ONE;
        blend.DestBlendAlpha = D3D12_BLEND_ZERO;
        blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.LogicOp = D3D12_LOGIC_OP_NOOP;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        for (auto& target : pso.BlendState.RenderTarget) target = blend;
        pso.SampleMask = UINT_MAX;
        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.NumRenderTargets = desc.renderTargetCount;
        for (std::uint8_t i = 0; i < desc.renderTargetCount && i < 4; ++i)
            pso.RTVFormats[i] = ToDxgiFormat(desc.renderTargetFormats[i]);
        pso.SampleDesc.Count = 1;
        pso.DepthStencilState.DepthEnable = desc.depthTest ? TRUE : FALSE;
        pso.DepthStencilState.DepthWriteMask = desc.depthWrite ? D3D12_DEPTH_WRITE_MASK_ALL
                                                               : D3D12_DEPTH_WRITE_MASK_ZERO;
        pso.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        pso.DepthStencilState.StencilEnable = FALSE;
        pso.DSVFormat = ToDxgiFormat(desc.depthFormat);
        pso.NodeMask = 0;
        pso.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
        const std::wstring psoKey = ComputePsoCacheKey(pso);
        if (pipelineLibrary_) {
            hr = pipelineLibrary_->LoadGraphicsPipeline(psoKey.c_str(), &pso, IID_PPV_ARGS(&entry.pipelineState));
        } else {
            hr = E_FAIL;
        }
        if (FAILED(hr)) {
            hr = device_->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&entry.pipelineState));
            if (FAILED(hr)) return FailHandle("CreateGraphicsPipelineState", hr);
            if (pipelineLibrary_) {
                if (SUCCEEDED(pipelineLibrary_->StorePipeline(psoKey.c_str(), entry.pipelineState.Get()))) {
                    pipelineLibraryDirty_ = true;
                }
            }
        }
        return pipelines_.Add(std::move(entry));
    }

    bool SupportsCompute() const noexcept override { return initialized_ && device_ != nullptr; }
    bool SupportsStorageBuffers() const noexcept override { return SupportsCompute(); }
    bool SupportsIndirectDraw() const noexcept override { return initialized_ && drawIndexedSignature_ != nullptr; }
    bool SupportsIndirectDrawCount() const noexcept override { return SupportsIndirectDraw(); }
    bool SupportsIndirectDispatch() const noexcept override { return initialized_ && dispatchSignature_ != nullptr; }

    ComputePipelineHandle CreateComputePipeline(const ComputePipelineDesc& desc) override {
        if (!initialized_) return FailHandle("CreateComputePipeline: device not initialized");
        const ShaderEntry* shader = shaders_.Get(desc.computeShader);
        if (!shader || !shader->blob || shader->stage != ShaderStage::Compute)
            return FailHandle("CreateComputePipeline: shader handle is not a compute shader");
        if (!desc.storageBindings || !desc.storageBindingCount || desc.storageBindingCount > 24)
            return FailHandle("CreateComputePipeline: storage binding layout must contain 1..24 entries");
        std::vector<D3D12_ROOT_PARAMETER> parameters(desc.storageBindingCount);
        ComputePipelineEntry entry;
        entry.bindings.assign(desc.storageBindings, desc.storageBindings + desc.storageBindingCount);
        entry.bound.assign(desc.storageBindingCount, std::uint8_t{0});
        std::uint32_t srvRegister = 0, uavRegister = 0;
        for (std::uint32_t i = 0; i < desc.storageBindingCount; ++i) {
            for (std::uint32_t j = 0; j < i; ++j)
                if (entry.bindings[i].binding == entry.bindings[j].binding)
                    return FailHandle("CreateComputePipeline: duplicate logical binding");
            const bool writable = entry.bindings[i].access != StorageBufferAccess::ReadOnly;
            auto& p = parameters[i];
            p.ParameterType = writable ? D3D12_ROOT_PARAMETER_TYPE_UAV : D3D12_ROOT_PARAMETER_TYPE_SRV;
            p.Descriptor.ShaderRegister = writable ? uavRegister++ : srvRegister++;
            p.Descriptor.RegisterSpace = 0;
            p.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        }
        D3D12_ROOT_SIGNATURE_DESC rootDesc{};
        rootDesc.NumParameters = static_cast<UINT>(parameters.size());
        rootDesc.pParameters = parameters.data();
        ComPtr<ID3DBlob> signature, errors;
        HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &errors);
        if (FAILED(hr)) return FailHandle("CreateComputePipeline: serialize root signature", hr);
        hr = device_->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                          IID_PPV_ARGS(&entry.rootSignature));
        if (FAILED(hr)) return FailHandle("CreateComputePipeline: CreateRootSignature", hr);
        D3D12_COMPUTE_PIPELINE_STATE_DESC pso{};
        pso.pRootSignature = entry.rootSignature.Get();
        pso.CS = {shader->blob->GetBufferPointer(), shader->blob->GetBufferSize()};
        hr = device_->CreateComputePipelineState(&pso, IID_PPV_ARGS(&entry.pipelineState));
        if (FAILED(hr)) return FailHandle("CreateComputePipeline: CreateComputePipelineState", hr);
        return computePipelines_.Add(std::move(entry));
    }

    bool BindComputePipeline(CommandListHandle handle, ComputePipelineHandle pipeline) override {
        if (!ValidCommandList(handle) || renderPassActive_)
            return FailText("BindComputePipeline: invalid command list or active graphics pass");
        ComputePipelineEntry* entry = computePipelines_.Get(pipeline);
        if (!entry) return FailText("BindComputePipeline: invalid pipeline handle");
        commandList_->SetComputeRootSignature(entry->rootSignature.Get());
        commandList_->SetPipelineState(entry->pipelineState.Get());
        std::fill(entry->bound.begin(), entry->bound.end(), std::uint8_t{0});
        entry->dispatched = false;
        activeComputePipeline_ = pipeline;
        return true;
    }

    bool BindStorageBuffer(CommandListHandle handle, std::uint32_t binding, BufferHandle buffer,
                           std::uint64_t offsetBytes, std::uint64_t sizeBytes) override {
        if (!ValidCommandList(handle) || renderPassActive_)
            return FailText("BindStorageBuffer: invalid command list or active graphics pass");
        ComputePipelineEntry* pipeline = computePipelines_.Get(activeComputePipeline_);
        BufferEntry* entry = buffers_.Get(buffer);
        if (!pipeline || pipeline->dispatched)
            return FailText("BindStorageBuffer: rebind the compute pipeline before changing bindings after a dispatch");
        const std::uint16_t writableStorage =
            static_cast<std::uint16_t>(BufferUsage::Storage);
        const std::uint16_t readOnlyStorage =
            static_cast<std::uint16_t>(BufferUsage::StorageReadOnly);
        if (!entry || !(entry->usage & (writableStorage | readOnlyStorage)) ||
            !sizeBytes || offsetBytes > entry->sizeBytes || sizeBytes > entry->sizeBytes - offsetBytes ||
            (offsetBytes & 7u)) return FailText("BindStorageBuffer: invalid pipeline, storage buffer, or range");
        for (std::uint32_t i = 0; i < pipeline->bindings.size(); ++i) {
            const auto& desc = pipeline->bindings[i];
            if (desc.binding != binding) continue;
            const bool writable = desc.access != StorageBufferAccess::ReadOnly;
            if (writable && !(entry->usage & writableStorage))
                return FailText("BindStorageBuffer: writable binding requires BufferUsage::Storage");
            if (writable && entry->state != BufferState::StorageWrite && entry->state != BufferState::StorageReadWrite)
                return FailText("BindStorageBuffer: writable binding requires StorageWrite/StorageReadWrite state");
            if (!writable && entry->state != BufferState::StorageRead && entry->state != BufferState::StorageReadWrite)
                return FailText("BindStorageBuffer: read-only binding requires StorageRead/StorageReadWrite state");
            const D3D12_GPU_VIRTUAL_ADDRESS address = entry->gpuAddress + offsetBytes;
            if (writable) {
                commandList_->SetComputeRootUnorderedAccessView(i, address);
                if (std::find(pendingBufferWrites_.begin(), pendingBufferWrites_.end(), buffer) == pendingBufferWrites_.end())
                    pendingBufferWrites_.push_back(buffer);
            } else commandList_->SetComputeRootShaderResourceView(i, address);
            pipeline->bound[i] = 1;
            return true;
        }
        return FailText("BindStorageBuffer: binding is not declared by the compute pipeline");
    }

    bool Dispatch(CommandListHandle handle, std::uint32_t x, std::uint32_t y, std::uint32_t z) override {
        if (!ValidCommandList(handle) || renderPassActive_ || !computePipelines_.Get(activeComputePipeline_) ||
            !x || !y || !z || x > 65535 || y > 65535 || z > 65535)
            return FailText("Dispatch: invalid command list/pipeline/dimensions or active graphics pass");
        ComputePipelineEntry* pipeline = computePipelines_.Get(activeComputePipeline_);
        if (!pipeline || std::find(pipeline->bound.begin(), pipeline->bound.end(), std::uint8_t{0}) != pipeline->bound.end())
            return FailText("Dispatch: every declared storage binding must be populated");
        commandList_->Dispatch(x, y, z);
        pipeline->dispatched = true;
        return true;
    }

    bool TransitionBuffer(CommandListHandle handle, BufferHandle buffer, BufferState after) override {
        if (!ValidCommandList(handle)) return FailText("TransitionBuffer: invalid command list");
        BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || !entry->resource) return FailText("TransitionBuffer: invalid buffer");
        const auto nativeState = [](BufferState state) -> D3D12_RESOURCE_STATES {
            switch (state) {
            case BufferState::Undefined: return D3D12_RESOURCE_STATE_COMMON;
            case BufferState::VertexRead: return D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
            case BufferState::IndexRead: return D3D12_RESOURCE_STATE_INDEX_BUFFER;
            case BufferState::UniformRead: return D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
            case BufferState::StorageRead: return D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
            case BufferState::StorageWrite: case BufferState::StorageReadWrite: return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
            case BufferState::IndirectArgument: return D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
            case BufferState::CopySource: return D3D12_RESOURCE_STATE_COPY_SOURCE;
            case BufferState::CopyDestination: case BufferState::HostRead: return D3D12_RESOURCE_STATE_COPY_DEST;
            }
            return D3D12_RESOURCE_STATE_COMMON;
        };
        const D3D12_RESOURCE_STATES beforeNative = nativeState(entry->state);
        const D3D12_RESOURCE_STATES afterNative = nativeState(after);
        if (entry->state == after || beforeNative == afterNative) {
            if (after == BufferState::StorageWrite || after == BufferState::StorageReadWrite) {
                D3D12_RESOURCE_BARRIER uav{}; uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
                uav.UAV.pResource = entry->resource.Get(); commandList_->ResourceBarrier(1, &uav);
            }
            entry->state = after;
            return true;
        }
        D3D12_RESOURCE_BARRIER barrier{}; barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = entry->resource.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = beforeNative; barrier.Transition.StateAfter = afterNative;
        commandList_->ResourceBarrier(1, &barrier);
        entry->state = after;
        return true;
    }

    bool CopyBuffer(CommandListHandle handle, BufferHandle source, std::uint64_t sourceOffset,
                    BufferHandle destination, std::uint64_t destinationOffset, std::uint64_t bytes) override {
        if (!ValidCommandList(handle) || !bytes) return FailText("CopyBuffer: invalid command list or size");
        BufferEntry* src = buffers_.Get(source); BufferEntry* dst = buffers_.Get(destination);
        if (!src || !dst || !(src->usage & static_cast<std::uint16_t>(BufferUsage::CopySource)) ||
            !(dst->usage & static_cast<std::uint16_t>(BufferUsage::CopyDestination)) ||
            sourceOffset > src->sizeBytes || bytes > src->sizeBytes - sourceOffset ||
            destinationOffset > dst->sizeBytes || bytes > dst->sizeBytes - destinationOffset ||
            src->state != BufferState::CopySource || dst->state != BufferState::CopyDestination)
            return FailText("CopyBuffer: usage, range, or state mismatch");
        commandList_->CopyBufferRegion(dst->resource.Get(), destinationOffset, src->resource.Get(), sourceOffset, bytes);
        if (std::find(pendingBufferWrites_.begin(), pendingBufferWrites_.end(), destination) == pendingBufferWrites_.end())
            pendingBufferWrites_.push_back(destination);
        return true;
    }

    bool ReadBuffer(BufferHandle buffer, std::uint64_t offset, void* destination, std::uint64_t bytes) override {
        BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || entry->residency != MemoryResidency::Readback || entry->state != BufferState::HostRead ||
            !destination || !bytes || offset > entry->sizeBytes || bytes > entry->sizeBytes - offset ||
            entry->lastWriteFence > CompletedValue())
            return FailText("ReadBuffer: requires a completed Readback buffer and valid range");
        void* mapped = nullptr;
        const D3D12_RANGE readRange{static_cast<SIZE_T>(offset), static_cast<SIZE_T>(offset + bytes)};
        HRESULT hr = entry->resource->Map(0, &readRange, &mapped);
        if (FAILED(hr)) return FailText("ReadBuffer: readback Map failed");
        std::memcpy(destination, static_cast<const std::uint8_t*>(mapped) + offset, static_cast<size_t>(bytes));
        const D3D12_RANGE noWrite{0, 0}; entry->resource->Unmap(0, &noWrite);
        return true;
    }

    bool DispatchIndirect(CommandListHandle handle, BufferHandle args, std::uint64_t offset) override {
        if (!ValidCommandList(handle) || renderPassActive_ || !dispatchSignature_)
            return FailText("DispatchIndirect: invalid command list, active render pass, or unavailable signature");
        ComputePipelineEntry* pipeline = computePipelines_.Get(activeComputePipeline_);
        if (!pipeline || pipeline->dispatched)
            return FailText("DispatchIndirect: bind a fresh compute pipeline before dispatch");
        if (std::find(pipeline->bound.begin(), pipeline->bound.end(), std::uint8_t{0}) != pipeline->bound.end())
            return FailText("DispatchIndirect: every declared storage binding must be populated");
        BufferEntry* entry = buffers_.Get(args);
        if (!entry || !(entry->usage & static_cast<std::uint16_t>(BufferUsage::IndirectArgs)) ||
            entry->state != BufferState::IndirectArgument || (offset & 3u) ||
            offset > entry->sizeBytes || sizeof(DispatchIndirectArgs) > entry->sizeBytes - offset)
            return FailText("DispatchIndirect: invalid indirect buffer/range/state");
        const std::uint64_t argumentOffset = entry->arenaSlab >= 0 ? entry->arenaOffset + offset : offset;
        if (argumentOffset & 3u)
            return FailText("DispatchIndirect: effective argument offset is not four-byte aligned");
        commandList_->ExecuteIndirect(dispatchSignature_.Get(), 1, entry->resource.Get(), argumentOffset, nullptr, 0);
        pipeline->dispatched = true;
        return true;
    }

    bool DrawIndexedIndirectCount(CommandListHandle handle, BufferHandle args, std::uint64_t offset,
                                  BufferHandle countBuffer, std::uint64_t countOffset,
                                  std::uint32_t maxCount, std::uint32_t stride) override {
        if (!ValidCommandList(handle) || !renderPassActive_ || !drawIndexedSignature_ || !maxCount ||
            stride != sizeof(DrawIndexedIndirectArgs))
            return FailText("DrawIndexedIndirectCount: invalid pass/count/stride");
        BufferEntry* arguments = buffers_.Get(args);
        BufferEntry* count = buffers_.Get(countBuffer);
        const std::uint64_t argumentBytes = static_cast<std::uint64_t>(maxCount - 1) * stride +
                                            sizeof(DrawIndexedIndirectArgs);
        if (!arguments || !count ||
            !(arguments->usage & static_cast<std::uint16_t>(BufferUsage::IndirectArgs)) ||
            !(count->usage & static_cast<std::uint16_t>(BufferUsage::IndirectArgs)) ||
            arguments->state != BufferState::IndirectArgument ||
            count->state != BufferState::IndirectArgument ||
            (offset & 3u) || (countOffset & 3u) ||
            offset > arguments->sizeBytes || argumentBytes > arguments->sizeBytes - offset ||
            countOffset > count->sizeBytes || sizeof(std::uint32_t) > count->sizeBytes - countOffset)
            return FailText("DrawIndexedIndirectCount: invalid argument/count buffer range or state");
        const std::uint64_t argumentOffset =
            arguments->arenaSlab >= 0 ? arguments->arenaOffset + offset : offset;
        const std::uint64_t effectiveCountOffset =
            count->arenaSlab >= 0 ? count->arenaOffset + countOffset : countOffset;
        if ((argumentOffset & 3u) || (effectiveCountOffset & 3u))
            return FailText("DrawIndexedIndirectCount: effective offsets are not four-byte aligned");
        commandList_->ExecuteIndirect(drawIndexedSignature_.Get(), maxCount,
            arguments->resource.Get(), argumentOffset, count->resource.Get(), effectiveCountOffset);
        return true;
    }
    bool DrawIndexedIndirect(CommandListHandle handle, BufferHandle args, std::uint64_t offset,
                             std::uint32_t count, std::uint32_t stride) override {
        if (!ValidCommandList(handle) || !renderPassActive_ || !drawIndexedSignature_ || !count ||
            stride != sizeof(DrawIndexedIndirectArgs)) return FailText("DrawIndexedIndirect: invalid pass/count/stride");
        BufferEntry* entry = buffers_.Get(args);
        const std::uint64_t bytes = static_cast<std::uint64_t>(count - 1) * stride + sizeof(DrawIndexedIndirectArgs);
        if (!entry || !(entry->usage & static_cast<std::uint16_t>(BufferUsage::IndirectArgs)) ||
            entry->state != BufferState::IndirectArgument || (offset & 3u) || offset > entry->sizeBytes ||
            bytes > entry->sizeBytes - offset) return FailText("DrawIndexedIndirect: invalid indirect buffer/range/state");
        const std::uint64_t argumentOffset =
            entry->arenaSlab >= 0 ? entry->arenaOffset + offset : offset;
        if (argumentOffset & 3u)
            return FailText("DrawIndexedIndirect: effective offset is not four-byte aligned");
        commandList_->ExecuteIndirect(drawIndexedSignature_.Get(), count,
                                      entry->resource.Get(), argumentOffset,
                                      nullptr, 0);
        return true;
    }

    void Destroy(ComputePipelineHandle handle) override {
        ComputePipelineEntry entry;
        if (computePipelines_.Take(handle, entry)) {
            if (entry.pipelineState) retired_.Retire(ComPtr<ID3D12DeviceChild>(entry.pipelineState.Get()));
            if (entry.rootSignature) retired_.Retire(ComPtr<ID3D12DeviceChild>(entry.rootSignature.Get()));
        }
    }

    void Destroy(BufferHandle handle) override {
        BufferEntry entry;
        if (buffers_.Take(handle, entry)) {
            if (entry.persistentMapped && entry.resource) {
                entry.resource->Unmap(0, nullptr);
                entry.persistentMapped = nullptr;
            }
            if (entry.arenaSlab >= 0) {
                // Shared slab: free the range (fence-tagged at Submit); never
                // retire the slab resource other buffers are using.
                ArenaSlab& slab = arenaSlabs_[static_cast<size_t>(entry.arenaSlab)];
                slab.freeBlocks.push_back({entry.arenaOffset, entry.arenaBytes, 0});
            } else if (entry.resource) {
                RetireResource(entry.resource);
            }
        }
    }

    void Destroy(TextureHandle handle) override {
        TextureEntry entry;
        if (textures_.Take(handle, entry)) {
            if (entry.heap) {
                if (TextureHeapEntry* heap = textureHeaps_.Get(entry.heap); heap && heap->liveTextures)
                    --heap->liveTextures;
            }
            if (entry.resource) RetireResource(entry.resource);
            if (entry.rtvHeap) RetireResource(entry.rtvHeap);
            if (entry.dsvHeap) RetireResource(entry.dsvHeap);
        }
    }

    void Destroy(TextureHeapHandle handle) override {
        TextureHeapEntry* live = textureHeaps_.Get(handle);
        if (!live) return;
        if (live->liveTextures != 0) {
            lastError_ = "Destroy(TextureHeap): placed textures are still live";
            return;
        }
        TextureHeapEntry entry;
        if (textureHeaps_.Take(handle, entry) && entry.heap) RetireResource(entry.heap);
    }

    void Destroy(ShaderHandle handle) override {
        ShaderEntry entry;
        shaders_.Take(handle, entry); // CPU-only blob; retired uniformly for contract simplicity
    }

    void Destroy(PipelineHandle handle) override {
        PipelineEntry entry;
        if (pipelines_.Take(handle, entry)) {
            if (entry.pipelineState) RetireResource(entry.pipelineState);
            if (entry.rootSignature) RetireResource(entry.rootSignature);
        }
    }

    // --- IDevice: command encoding ------------------------------------------
    CommandListHandle BeginCommandList() override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (commandListOpen_) return FailHandle("BeginCommandList: encoder already open");
        // Wait for this ring slot's previous submission before resetting its
        // allocator. The allocator ring is independent from the swapchain and
        // sized for the renderer's current three-submission frame.
        if (CompletedValue() < frameFenceValues_[allocatorFrame_]) {
            if (!WaitForValue(frameFenceValues_[allocatorFrame_])) return Handle{};
        }
        LastGpuTimeNanoseconds(); // harvest this slot before its query pairs are reused
        timestampSlot_ = allocatorFrame_;
        timestampRecorded_[timestampSlot_].fill(false);
        timestampRecording_[timestampSlot_].fill(false);
        HRESULT hr = allocators_[allocatorFrame_]->Reset();
        if (FAILED(hr)) return FailHandle("Reset allocator", hr);
        if (FAILED(hr = commandList_->Reset(allocators_[allocatorFrame_].Get(), nullptr)))
            return FailHandle("Reset command list", hr);
        // 4.1: batched staging copies ride this frame's list, ahead of any draw.
        RecordPendingCopies();
        commandListOpen_ = true;
        graphicsLightingV1Bound_ = false;
        graphicsNormalStreamV1Bound_ = false;
        graphicsNormalMatrixV1Bound_ = false;
        graphicsMaterialV1Bound_ = false;
        graphicsSampledTextureRootIndex_ = UINT32_MAX;
        graphicsSampledTextureBinding_ = UINT32_MAX;
        // The ring-slot fence above proves all earlier recorded draws using
        // these descriptor pages have completed; only now may slots recycle.
        auto& sampledPages = graphicsSampledDescriptorPages_[allocatorFrame_];
        for (auto& page : sampledPages) page.used = 0;
        graphicsSampledPageCursor_[allocatorFrame_] = 0;
        graphicsActiveSampledDescriptorHeap_ = nullptr;
        renderPassActive_ = false;
        activeComputePipeline_ = {};
        return CommandListHandle(Handle{1, 1});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        if (!ValidCommandList(handle)) return FailText("BeginRenderPass: invalid command list");
        SwapChainEntry* swap = swapChains_.Get(target);
        const TextureEntry* depthEntry = textures_.Get(depth);
        if (!swap || !depthEntry || !depthEntry->depthStencil)
            return FailText("BeginRenderPass: invalid swap chain or depth target");
        if (depthEntry->state == TextureState::Undefined) {
            D3D12_RESOURCE_BARRIER depthBarrier{};
            depthBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            depthBarrier.Transition.pResource = depthEntry->resource.Get();
            depthBarrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            depthBarrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
            depthBarrier.Transition.StateAfter = D3D12_RESOURCE_STATE_DEPTH_WRITE;
            commandList_->ResourceBarrier(1, &depthBarrier);
            const_cast<TextureEntry*>(depthEntry)->state = TextureState::DepthAttachment;
        }
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = swap->targets[swap->frameIndex].Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        commandList_->ResourceBarrier(1, &barrier);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = swap->rtvHeap->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += static_cast<SIZE_T>(swap->frameIndex) * swap->rtvStride;
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsvHeap_->GetCPUDescriptorHandleForHeapStart();
        commandList_->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        commandList_->ClearRenderTargetView(rtv, clearColor, 0, nullptr);
        commandList_->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        renderPassActive_ = true;
        return true;
    }

    void SetViewport(CommandListHandle handle, std::uint32_t width, std::uint32_t height) override {
        if (!ValidCommandList(handle)) return;
        const D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height),
                                      0.0f, 1.0f};
        const D3D12_RECT scissor{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        commandList_->RSSetViewports(1, &viewport);
        commandList_->RSSetScissorRects(1, &scissor);
    }

    void SetPipeline(CommandListHandle handle, PipelineHandle pipelineHandle) override {
        if (!ValidCommandList(handle)) return;
        const PipelineEntry* entry = pipelines_.Get(pipelineHandle);
        if (!entry) { lastError_ = "SetPipeline: invalid pipeline handle"; return; }
        commandList_->SetGraphicsRootSignature(entry->rootSignature.Get());
        graphicsLightingV1Bound_ = entry->directionalLightingV1;
        graphicsNormalStreamV1Bound_ = entry->normalStreamV1;
        graphicsNormalMatrixV1Bound_ = entry->normalMatrixV1;
        graphicsMaterialV1Bound_ = entry->materialV1;
        graphicsSampledTextureRootIndex_ = entry->sampledTextureRootIndex;
        graphicsSampledTextureBinding_ = entry->sampledTextureBinding;
        commandList_->SetPipelineState(entry->pipelineState.Get());
        commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    void SetPushConstants(CommandListHandle handle, const void* data, std::uint32_t byteSize) override {
        if (!ValidCommandList(handle)) return;
        if (!data || byteSize != 64) { lastError_ = "SetPushConstants: expected 64 bytes (16 floats)"; return; }
        commandList_->SetGraphicsRoot32BitConstants(0, 16, data, 0);
    }

    bool SetDirectionalLightingV1(CommandListHandle handle, const void* data,
                                  std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsLightingV1Bound_ || !data || byteSize != 64) {
            lastError_ = "SetDirectionalLightingV1: requires active lit graphics pass and 64 bytes";
            return false;
        }
        commandList_->SetGraphicsRoot32BitConstants(1, 16, data, 0);
        return true;
    }

    void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer, std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || !stride) { lastError_ = "BindVertexBuffer: invalid buffer or stride"; return; }
        const D3D12_VERTEX_BUFFER_VIEW view{entry->gpuAddress, static_cast<UINT>(entry->sizeBytes), stride};
        commandList_->IASetVertexBuffers(0, 1, &view);
    }

    bool SetNormalMatrixV1(CommandListHandle handle, const void* data,
                           std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsNormalMatrixV1Bound_ || !data || byteSize != 48) {
            lastError_ = "SetNormalMatrixV1: requires normal-matrix pipeline and 48 bytes";
            return false;
        }
        commandList_->SetGraphicsRoot32BitConstants(2, 12, data, 0);
        return true;
    }

    bool SetMaterialV1(CommandListHandle handle, const void* data,
                       std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsMaterialV1Bound_ || !data || byteSize != 32) {
            lastError_ = "SetMaterialV1: requires opt-in graphics pipeline and 32 bytes";
            return false;
        }
        commandList_->SetGraphicsRoot32BitConstants(3, 8, data, 0);
        return true;
    }

    bool BindSampledColorTextureV1(CommandListHandle handle, TextureHandle texture) override {
        return BindGraphicsTexture2DV1(handle, 0, texture);
    }

    bool BindGraphicsTexture2DV1(CommandListHandle handle, std::uint32_t binding,
                                 TextureHandle texture) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            graphicsSampledTextureRootIndex_ == UINT32_MAX ||
            graphicsSampledTextureBinding_ != binding)
            return FailText("BindSampledColorTextureV1: sampled pipeline not bound in graphics pass");
        const TextureEntry* entry = textures_.Get(texture);
        if (!entry || !entry->sampled || !entry->resource || entry->depthStencil ||
            entry->state != TextureState::ShaderRead)
            return FailText("BindSampledColorTextureV1: texture requires Sampled usage and ShaderRead state");
        D3D12_CPU_DESCRIPTOR_HANDLE cpu{};
        D3D12_GPU_DESCRIPTOR_HANDLE gpu{};
        ID3D12DescriptorHeap* heap = nullptr;
        if (!AllocateGraphicsSampledDescriptor(cpu, gpu, heap)) return false;
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.Texture2D.MipLevels = 1;
        device_->CreateShaderResourceView(entry->resource.Get(), &srv, cpu);
        // Only change the bound GPU-visible heap when a page rollover
        // requires it; rebind the root table for every immutable snapshot.
        // Switching descriptor heaps invalidates root tables, so this order
        // is essential for multi-texture draws across page boundaries.
        if (graphicsActiveSampledDescriptorHeap_ != heap) {
            ID3D12DescriptorHeap* heaps[] = {heap};
            commandList_->SetDescriptorHeaps(1, heaps);
            graphicsActiveSampledDescriptorHeap_ = heap;
        }
        commandList_->SetGraphicsRootDescriptorTable(graphicsSampledTextureRootIndex_, gpu);
        return true;
    }

    bool BindNormalBuffer(CommandListHandle handle, BufferHandle buffer,
                          std::uint32_t stride) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsNormalStreamV1Bound_ || stride != 12) {
            lastError_ = "BindNormalBuffer: active graphics pass and float3 stride required";
            return false;
        }
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || entry->sizeBytes < 12) {
            lastError_ = "BindNormalBuffer: invalid normal buffer";
            return false;
        }
        const D3D12_VERTEX_BUFFER_VIEW view{entry->gpuAddress,
                                              static_cast<UINT>(entry->sizeBytes), stride};
        commandList_->IASetVertexBuffers(2, 1, &view);
        return true;
    }

    void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) override {
        if (!ValidCommandList(handle)) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindIndexBuffer: invalid buffer handle"; return; }
        const D3D12_INDEX_BUFFER_VIEW view{entry->gpuAddress, static_cast<UINT>(entry->sizeBytes),
                                           DXGI_FORMAT_R32_UINT};
        commandList_->IASetIndexBuffer(&view);
    }

    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        if (!ValidCommandList(handle)) return;
        commandList_->DrawIndexedInstanced(indexCount, 1, 0, 0, 0);
    }

    void BindInstanceBuffer(CommandListHandle handle, BufferHandle buffer,
                            std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        if (!buffer) {
            D3D12_VERTEX_BUFFER_VIEW nullView{};
            commandList_->IASetVertexBuffers(1, 1, &nullView);
            return;
        }
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || !stride) { lastError_ = "BindInstanceBuffer: invalid buffer or stride"; return; }
        const D3D12_VERTEX_BUFFER_VIEW view{entry->gpuAddress, static_cast<UINT>(entry->sizeBytes), stride};
        commandList_->IASetVertexBuffers(1, 1, &view);
    }

    void DrawIndexedInstanced(CommandListHandle handle, std::uint32_t indexCount,
                              std::uint32_t instanceCount,
                              std::uint32_t firstInstance = 0) override {
        if (!ValidCommandList(handle) || !instanceCount) return;
        commandList_->DrawIndexedInstanced(indexCount, instanceCount, 0, 0, firstInstance);
    }

    void EndRenderPass(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        renderPassActive_ = false;
        if (offscreenPassActive_) { offscreenPassActive_ = false; activeOffscreenTexture_ = {}; return; }
        SwapChainEntry* swap = swapChains_.Get(swapChainHandle_);
        if (!swap) { lastError_ = "EndRenderPass: no swap chain"; return; }
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = swap->targets[swap->frameIndex].Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        commandList_->ResourceBarrier(1, &barrier);
    }

    void EndCommandList(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        if (FAILED(commandList_->Close())) lastError_ = "Close command list failed";
        else commandListOpen_ = false;
    }

    // --- IDevice: submission & synchronization -------------------------------
    std::uint64_t Submit(CommandListHandle handle) override {
        if (!ValidCommandList(handle) || commandListOpen_) {
            lastError_ = "Submit: command list not closed or invalid";
            return 0;
        }
        ID3D12CommandList* lists[] = {commandList_.Get()};
        queue_->ExecuteCommandLists(1, lists);
        const std::uint64_t submittedFence = fenceValue_ + 1;
        if (FAILED(queue_->Signal(fence_.Get(), submittedFence))) {
            lastError_ = "Signal frame fence failed";
            return 0;
        }
        fenceValue_ = submittedFence;
        // Only publish the serial and tag reusable/retired ranges after the
        // native queue signal succeeds. A failed signal must never become a
        // known-but-unsignaled value that a future host wait could hang on.
        for (StagingSpan& span : stagingSpans_)
            if (!span.fence) span.fence = submittedFence;
        for (ArenaSlab& slab : arenaSlabs_)
            for (ArenaSlab::Block& block : slab.freeBlocks)
                if (!block.fenceFree) block.fenceFree = submittedFence;
        retired_.TagPendingWith(submittedFence);
        frameFenceValues_[allocatorFrame_] = submittedFence;
        for (BufferHandle written : pendingBufferWrites_)
            if (BufferEntry* buffer = buffers_.Get(written)) buffer->lastWriteFence = submittedFence;
        pendingBufferWrites_.clear();
        const bool hasTimestamps = std::any_of(
            timestampRecorded_[allocatorFrame_].begin(),
            timestampRecorded_[allocatorFrame_].end(), [](bool recorded) { return recorded; });
        if (hasTimestamps) gpuTimestampFenceValues_[allocatorFrame_] = submittedFence;
        retired_.Sweep(CompletedValue());
        allocatorFrame_ = (allocatorFrame_ + 1) % kCommandAllocatorCount;
        return submittedFence;
    }

    std::uint64_t Signal() override {
        const std::uint64_t value = fenceValue_ + 1;
        if (FAILED(queue_->Signal(fence_.Get(), value))) {
            lastError_ = "Signal failed";
            return 0;
        }
        fenceValue_ = value;
        return value;
    }

    std::uint64_t CompletedValue() const override {
        if (!fence_) return 0;
        const std::uint64_t completed = fence_->GetCompletedValue();
        // D3D12 reserves UINT64_MAX as the device-removed sentinel. Never let
        // callers interpret it as every outstanding fence having completed.
        return completed == UINT64_MAX ? 0 : completed;
    }

    bool WaitForValue(std::uint64_t fenceValue) override {
        if (!fence_ || fenceValue == 0 || fenceValue > fenceValue_) {
            lastError_ = "WaitForValue: unknown or future submission value";
            return false;
        }
        // Test-only deterministic failure seam. Completion is always proven
        // first; only then do we report a one-shot device-loss-style error.
        // This preserves the fence-safety contract while exercising renderer
        // transaction/recovery behavior without actually removing the GPU.
        const auto finishCompletedWait = [this]() {
            if (!injectedDeviceLossConsumed_) {
                char value[8]{};
                const DWORD length = GetEnvironmentVariableA(
                    "BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", value,
                    static_cast<DWORD>(sizeof(value)));
                if (length == 1u && value[0] == '1') {
                    injectedDeviceLossConsumed_ = true;
                    lastError_ =
                        "WaitForValue: injected D3D12 device loss after fence completion";
                    return false;
                }
            }
            return true;
        };
        const auto checkDeviceRemoved = [this]() {
            const HRESULT reason = device_ ? device_->GetDeviceRemovedReason() : E_FAIL;
            lastError_ = "WaitForValue: D3D12 device removed (reason 0x" + Hex(reason) + ")";
            if (device_ &&
                (::GetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_DRED", nullptr, 0) != 0 ||
                 GetLastError() != ERROR_ENVVAR_NOT_FOUND)) {
                ComPtr<ID3D12DeviceRemovedExtendedData> dred;
                if (SUCCEEDED(device_.As(&dred)) && dred) {
                    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT breadcrumbs{};
                    if (SUCCEEDED(dred->GetAutoBreadcrumbsOutput(&breadcrumbs))) {
                        const D3D12_AUTO_BREADCRUMB_NODE* node =
                            breadcrumbs.pHeadAutoBreadcrumbNode;
                        unsigned nodeIndex = 0u;
                        while (node && nodeIndex < 24u) {
                            if (node->pLastBreadcrumbValue) {
                                const UINT completed = *node->pLastBreadcrumbValue;
                                lastError_ += " | DRED[" +
                                    std::to_string(nodeIndex) + "]=" +
                                    std::to_string(completed) + "/" +
                                    std::to_string(node->BreadcrumbCount);
                                if (node->pCommandHistory) {
                                    const UINT historyCount =
                                        (std::min)(node->BreadcrumbCount, 48u);
                                    lastError_ += " ops=";
                                    for (UINT op = 0; op < historyCount; ++op) {
                                        if (op != 0u) lastError_ += ',';
                                        if (op == completed) lastError_ += '[';
                                        lastError_ += std::to_string(
                                            static_cast<unsigned>(
                                                node->pCommandHistory[op]));
                                        if (op == completed) lastError_ += ']';
                                    }
                                }
                                if (node->pCommandListDebugNameA) {
                                    lastError_ += " list=";
                                    lastError_ += node->pCommandListDebugNameA;
                                }
                            }
                            node = node->pNext;
                            ++nodeIndex;
                        }
                    }
                    D3D12_DRED_PAGE_FAULT_OUTPUT pageFault{};
                    if (SUCCEEDED(dred->GetPageFaultAllocationOutput(&pageFault)) &&
                        pageFault.PageFaultVA != 0u) {
                        lastError_ += " | DRED pageFaultVA=" +
                            std::to_string(static_cast<unsigned long long>(
                                pageFault.PageFaultVA));
                    }
                }
            }
            FlushInfoQueue();
            return false;
        };
        std::uint64_t completed = fence_->GetCompletedValue();
        if (completed == UINT64_MAX) return checkDeviceRemoved();
        if (completed >= fenceValue) return finishCompletedWait();
        if (FAILED(fence_->SetEventOnCompletion(fenceValue, fenceEvent_))) {
            lastError_ = "Fence event failed";
            return false;
        }
        for (;;) {
            // A device-removed fence may never signal its event. Poll with a
            // bounded wait so loss is reported instead of hanging the caller.
            const DWORD waitResult = WaitForSingleObject(fenceEvent_, 100);
            if (waitResult != WAIT_OBJECT_0 && waitResult != WAIT_TIMEOUT) {
                lastError_ = "WaitForValue: fence event wait failed";
                return false;
            }
            completed = fence_->GetCompletedValue();
            if (completed == UINT64_MAX) return checkDeviceRemoved();
            if (completed >= fenceValue) return finishCompletedWait();
        }
    }

    // Verification readback (v1.4): records PRESENT -> COPY_SOURCE ->
    // CopyTextureRegion -> PRESENT on the shared command list using the next
    // frame allocator's fence discipline (same wait pattern as
    // BeginCommandList), then maps the READBACK texture with row-pitch
    // handling. Called after Submit's fence completes and before Present.
    bool ReadSwapChainPixels(SwapChainHandle handle, std::uint32_t x, std::uint32_t y,
                             std::uint32_t width, std::uint32_t height,
                             std::vector<std::uint8_t>& outRgba) override {
        SwapChainEntry* swap = swapChains_.Get(handle);
        if (!swap) return FailText("ReadSwapChainPixels: invalid swap chain");
        if (!width || !height) return FailText("ReadSwapChainPixels: empty region");

        if (CompletedValue() < frameFenceValues_[allocatorFrame_]) {
            if (!WaitForValue(frameFenceValues_[allocatorFrame_])) return FailText(lastError_.c_str());
        }
        if (FAILED(allocators_[allocatorFrame_]->Reset()))
            return FailText("Reset allocator (readback)");
        if (FAILED(commandList_->Reset(allocators_[allocatorFrame_].Get(), nullptr)))
            return FailText("Reset command list (readback)");

        ID3D12Resource* source = swap->targets[swap->frameIndex].Get();
        // Flip-model back buffers may only transition between COMMON and
        // PRESENT — and PRESENT == COMMON (0), which copy commands can read
        // via implicit decay. No barrier: a PRESENT -> COPY_SOURCE transition
        // is invalid here and Close() rejected the list.

        // Buffer-based readback (the standard pattern): a READBACK buffer
        // with the region's placed footprint — CopyTextureRegion writes the
        // rows at the runtime-computed RowPitch (256-byte aligned).
        const UINT64 rowPitch = ((width * 4 + 255) / 256) * 256; // D3D12 row alignment
        D3D12_HEAP_PROPERTIES readbackHeap{D3D12_HEAP_TYPE_READBACK};
        D3D12_RESOURCE_DESC readbackDesc{};
        readbackDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        readbackDesc.Width = rowPitch * height;
        readbackDesc.Height = 1;
        readbackDesc.DepthOrArraySize = 1;
        readbackDesc.MipLevels = 1;
        readbackDesc.Format = DXGI_FORMAT_UNKNOWN;
        readbackDesc.SampleDesc.Count = 1;
        readbackDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> readback;
        HRESULT hr = device_->CreateCommittedResource(&readbackHeap, D3D12_HEAP_FLAG_NONE,
                                                      &readbackDesc, D3D12_RESOURCE_STATE_COPY_DEST,
                                                      nullptr, IID_PPV_ARGS(&readback));
        if (FAILED(hr)) {
            char code[16]{};
            sprintf_s(code, "0x%08X", static_cast<unsigned>(hr));
            const std::string message = "Create readback buffer (hr=" + std::string(code) + ")";
            return FailText(message.c_str());
        }

        D3D12_TEXTURE_COPY_LOCATION sourceLocation{source, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        sourceLocation.SubresourceIndex = 0;
        D3D12_TEXTURE_COPY_LOCATION destinationLocation{readback.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        destinationLocation.PlacedFootprint.Offset = 0;
        destinationLocation.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        destinationLocation.PlacedFootprint.Footprint.Width = width;
        destinationLocation.PlacedFootprint.Footprint.Height = height;
        destinationLocation.PlacedFootprint.Footprint.Depth = 1;
        destinationLocation.PlacedFootprint.Footprint.RowPitch = static_cast<UINT>(rowPitch);
        D3D12_BOX box{static_cast<UINT>(x), static_cast<UINT>(y), 0,
                      static_cast<UINT>(x + width), static_cast<UINT>(y + height), 1};
        commandList_->CopyTextureRegion(&destinationLocation, 0, 0, 0, &sourceLocation, &box);
        if (FAILED(commandList_->Close())) {
            FailText("Close command list (readback)");
            FlushInfoQueue(); // appends validation messages after the base text
            return false;
        }

        ID3D12CommandList* lists[] = {commandList_.Get()};
        queue_->ExecuteCommandLists(1, lists);
        const std::uint64_t readbackFence = ++fenceValue_;
        frameFenceValues_[allocatorFrame_] = readbackFence;
        if (FAILED(queue_->Signal(fence_.Get(), readbackFence)))
            return FailText("Signal readback fence");
        if (CompletedValue() < readbackFence) {
            if (!WaitForValue(readbackFence)) return FailText(lastError_.c_str());
        }

        D3D12_RANGE mapRange{0, static_cast<SIZE_T>(rowPitch * height)};
        void* mapped = nullptr;
        if (FAILED(readback->Map(0, &mapRange, &mapped)))
            return FailText("Map readback buffer");
        outRgba.assign(static_cast<std::size_t>(width) * height * 4, 0);
        const auto* base = static_cast<const std::uint8_t*>(mapped);
        for (std::uint32_t row = 0; row < height; ++row) {
            std::memcpy(outRgba.data() + static_cast<std::size_t>(row) * width * 4,
                        base + static_cast<std::size_t>(row) * rowPitch,
                        static_cast<std::size_t>(width) * 4);
        }
        const D3D12_RANGE written{0, 0};
        readback->Unmap(0, &written);
        return true;
    }

    // --- IDevice: presentation ----------------------------------------------
    bool Present(SwapChainHandle handle) override {
        SwapChainEntry* entry = swapChains_.Get(handle);
        if (!entry) return FailText("Present: invalid swap chain");
        if (FAILED(entry->swapChain->Present(vsync_ ? 1 : 0, 0))) return FailText("Present failed");
        entry->frameIndex = entry->swapChain->GetCurrentBackBufferIndex();
        return true;
    }

private:
    static DXGI_FORMAT ToDxgiFormat(TextureFormat format) {
        switch (format) {
        case TextureFormat::RGBA8_Unorm: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case TextureFormat::BGRA8_Unorm: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case TextureFormat::RGBA16_Float: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case TextureFormat::R32_Float: return DXGI_FORMAT_R32_FLOAT;
        case TextureFormat::Depth32_Float: return DXGI_FORMAT_D32_FLOAT;
        default: return DXGI_FORMAT_UNKNOWN;
        }
    }

    // H0.1C: shared shader-visible descriptor heap pages, fence-recycled by
    // the command allocator slot. Each graphics bind owns one immutable
    // descriptor slot until the slot's prior GPU submission completes.
    static constexpr UINT kGraphicsSampledPageSize = 1024;
    struct GraphicsSampledDescriptorPage {
        ComPtr<ID3D12DescriptorHeap> heap;
        UINT used = 0;
    };

    bool AllocateGraphicsSampledDescriptor(
        D3D12_CPU_DESCRIPTOR_HANDLE& cpu,
        D3D12_GPU_DESCRIPTOR_HANDLE& gpu,
        ID3D12DescriptorHeap*& heap) {
        const UINT slot = allocatorFrame_;
        auto& pages = graphicsSampledDescriptorPages_[slot];
        UINT& cursor = graphicsSampledPageCursor_[slot];
        if (!pages.empty() && pages[cursor].used == kGraphicsSampledPageSize)
            ++cursor;
        if (cursor >= pages.size()) {
            D3D12_DESCRIPTOR_HEAP_DESC desc{};
            desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
            desc.NumDescriptors = kGraphicsSampledPageSize;
            desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            GraphicsSampledDescriptorPage page{};
            const HRESULT hr = device_->CreateDescriptorHeap(
                &desc, IID_PPV_ARGS(&page.heap));
            if (FAILED(hr)) return Fail("Allocate graphics descriptor page", hr);
            pages.push_back(std::move(page));
        }
        auto& page = pages[cursor];
        if (!page.heap || page.used >= kGraphicsSampledPageSize)
            return FailText("H0.1C: graphics descriptor page exhausted or invalid");
        const UINT stride = device_->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        cpu = page.heap->GetCPUDescriptorHandleForHeapStart();
        gpu = page.heap->GetGPUDescriptorHandleForHeapStart();
        cpu.ptr += static_cast<SIZE_T>(page.used) * stride;
        gpu.ptr += static_cast<UINT64>(page.used) * stride;
        heap = page.heap.Get();
        ++page.used;
        return true;
    }

    void RetireResource(const ComPtr<IUnknown>& resource) {
        ComPtr<ID3D12DeviceChild> child;
        if (SUCCEEDED(resource.As(&child))) retired_.Retire(std::move(child));
    }

    static std::string Hex(HRESULT hr) {
        char buffer[16]{};
        std::snprintf(buffer, sizeof(buffer), "%08X", static_cast<unsigned>(hr));
        return buffer;
    }

    bool ValidCommandList(CommandListHandle handle) const {
        return initialized_ && handle == CommandListHandle(Handle{1, 1});
    }

    bool Fail(const char* what, HRESULT hr) {
        lastError_ = std::string(what) + " failed (HRESULT 0x" + Hex(hr) + ")";
        return false;
    }

    void FlushInfoQueue() {
        if (!infoQueue_) return;
        const UINT64 total = infoQueue_->GetNumStoredMessages();
        for (; infoQueueRead_ < total; ++infoQueueRead_) {
            SIZE_T length = 0;
            if (FAILED(infoQueue_->GetMessage(static_cast<UINT64>(infoQueueRead_), nullptr, &length)) || !length) continue;
            std::vector<char> buffer(length);
            if (FAILED(infoQueue_->GetMessage(static_cast<UINT64>(infoQueueRead_),
                                              reinterpret_cast<D3D12_MESSAGE*>(buffer.data()), &length))) continue;
            const auto* message = reinterpret_cast<const D3D12_MESSAGE*>(buffer.data());
            if (message->pDescription && message->DescriptionByteLength)
                lastError_ += std::string(" | debug: ") + std::string(message->pDescription,
                                                                      std::min<size_t>(message->DescriptionByteLength, 600));
        }
    }

    bool FailText(const char* text) {
        lastError_ = text;
        return false;
    }

    Handle FailHandle(const char* text) {
        lastError_ = text;
        return Handle{};
    }

    Handle FailHandle(const char* what, HRESULT hr) {
        lastError_ = std::string(what) + " failed (HRESULT 0x" + Hex(hr) + ")";
        return Handle{};
    }

    void HarvestGpuTimestamps() const noexcept {
        if (!SupportsGpuTimestamps() || timestampResultCount_ >= kTimestampResultCapacity) return;
        const UINT64 completed = CompletedValue();
        while (timestampResultCount_ < kTimestampResultCapacity) {
            UINT candidateSlot = UINT_MAX;
            UINT64 candidateFence = UINT64_MAX;
            for (UINT slot = 0; slot < kCommandAllocatorCount; ++slot) {
                const UINT64 value = gpuTimestampFenceValues_[slot];
                if (value != 0 && value <= completed && value < candidateFence) {
                    candidateFence = value;
                    candidateSlot = slot;
                }
            }
            if (candidateSlot == UINT_MAX) break;
            const UINT64* readback = reinterpret_cast<const UINT64*>(timestampReadbackMapped_);
            std::array<std::uint64_t, kGpuTimestampScopeCount> durations{};
            std::array<bool, kGpuTimestampScopeCount> present{};
            std::size_t resultCount = 0;
            for (std::size_t scope = 0; scope < kGpuTimestampScopeCount; ++scope) {
                if (!timestampRecorded_[candidateSlot][scope]) continue;
                const std::size_t first =
                    (static_cast<std::size_t>(candidateSlot) * kGpuTimestampScopeCount + scope) * 2;
                const UINT64 begin = readback[first];
                const UINT64 end = readback[first + 1];
                const UINT64 ticks = end >= begin ? end - begin : 0;
                const long double ns = static_cast<long double>(ticks) * 1000000000.0L /
                                       static_cast<long double>(timestampFrequency_);
                durations[scope] = static_cast<std::uint64_t>(ns);
                present[scope] = true;
                ++resultCount;
            }
            if (resultCount > kTimestampResultCapacity - timestampResultCount_) break;
            for (std::size_t scope = 0; scope < kGpuTimestampScopeCount; ++scope) {
                if (!present[scope]) continue;
                const std::uint64_t duration = durations[scope];
                const auto scopeId = static_cast<GpuTimestampScope>(scope);
                const std::size_t tail =
                    (timestampResultHead_ + timestampResultCount_) % kTimestampResultCapacity;
                timestampResults_[tail] = {candidateFence, duration, scopeId};
                ++timestampResultCount_;
                if (scopeId == GpuTimestampScope::Frame) {
                    lastGpuTimeNanoseconds_ = duration;
                    lastGpuTimestampSerial_ = candidateFence;
                }
            }
            gpuTimestampFenceValues_[candidateSlot] = 0;
            timestampRecorded_[candidateSlot].fill(false);
        }
    }

    bool CreateGpuTimestampResources() {
        D3D12_QUERY_HEAP_DESC queryDesc{};
        queryDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
        queryDesc.Count = kCommandAllocatorCount * kGpuTimestampScopeCount * 2;
        if (FAILED(device_->CreateQueryHeap(&queryDesc, IID_PPV_ARGS(&timestampQueryHeap_))))
            return false;
        D3D12_HEAP_PROPERTIES readbackHeap{D3D12_HEAP_TYPE_READBACK};
        D3D12_RESOURCE_DESC readbackDesc{};
        readbackDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        readbackDesc.Width = sizeof(UINT64) * kCommandAllocatorCount * kGpuTimestampScopeCount * 2;
        readbackDesc.Height = 1;
        readbackDesc.DepthOrArraySize = 1;
        readbackDesc.MipLevels = 1;
        readbackDesc.SampleDesc.Count = 1;
        readbackDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(device_->CreateCommittedResource(&readbackHeap, D3D12_HEAP_FLAG_NONE,
                &readbackDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                IID_PPV_ARGS(&timestampReadback_)))) {
            timestampQueryHeap_.Reset();
            return false;
        }
        const D3D12_RANGE noCpuRead{0, 0};
        if (FAILED(timestampReadback_->Map(0, &noCpuRead,
                reinterpret_cast<void**>(&timestampReadbackMapped_)))) {
            timestampReadback_.Reset();
            timestampQueryHeap_.Reset();
            return false;
        }
        if (FAILED(queue_->GetTimestampFrequency(&timestampFrequency_)) || !timestampFrequency_) {
            timestampReadback_->Unmap(0, nullptr);
            timestampReadbackMapped_ = nullptr;
            timestampReadback_.Reset();
            timestampQueryHeap_.Reset();
            timestampFrequency_ = 0;
            return false;
        }
        return true;
    }

    void WaitAll() {
        if (!queue_ || !fence_) return;
        const std::uint64_t value = fenceValue_ + 1;
        if (FAILED(queue_->Signal(fence_.Get(), value))) return;
        fenceValue_ = value;
        WaitForValue(value);
        retired_.Sweep(CompletedValue());
    }

    ComPtr<IDXGIFactory6> factory_;
    ComPtr<IDXGIAdapter1> adapter_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12Fence> fence_;
    HANDLE fenceEvent_ = nullptr;
    std::uint64_t fenceValue_ = 0;
    std::array<ComPtr<ID3D12CommandAllocator>, kCommandAllocatorCount> allocators_;
    std::array<UINT64, kCommandAllocatorCount> frameFenceValues_{};
    ComPtr<ID3D12QueryHeap> timestampQueryHeap_;
    ComPtr<ID3D12Resource> timestampReadback_;
    UINT64* timestampReadbackMapped_ = nullptr;
    UINT64 timestampFrequency_ = 0;
    mutable std::array<UINT64, kCommandAllocatorCount> gpuTimestampFenceValues_{};
    mutable std::array<std::array<bool, kGpuTimestampScopeCount>, kCommandAllocatorCount> timestampRecorded_{};
    std::array<std::array<bool, kGpuTimestampScopeCount>, kCommandAllocatorCount> timestampRecording_{};
    UINT timestampSlot_ = 0;
    static constexpr std::size_t kTimestampResultCapacity = 256;
    mutable std::array<GpuTimestampResult, kTimestampResultCapacity> timestampResults_{};
    mutable std::size_t timestampResultHead_ = 0;
    mutable std::size_t timestampResultCount_ = 0;
    mutable std::uint64_t lastGpuTimeNanoseconds_ = 0;
    mutable std::uint64_t lastGpuTimestampSerial_ = 0;
    UINT allocatorFrame_ = 0;
    ComPtr<ID3D12GraphicsCommandList> commandList_;
    ComPtr<ID3D12CommandSignature> drawIndexedSignature_;
    ComPtr<ID3D12CommandSignature> dispatchSignature_;
    ComputePipelineHandle activeComputePipeline_{};
    std::vector<BufferHandle> pendingBufferWrites_;
    bool renderPassActive_ = false;
    bool graphicsLightingV1Bound_ = false;
    bool graphicsNormalStreamV1Bound_ = false;
    bool graphicsNormalMatrixV1Bound_ = false;
    bool graphicsMaterialV1Bound_ = false;
    std::uint32_t graphicsSampledTextureRootIndex_ = UINT32_MAX;
    std::uint32_t graphicsSampledTextureBinding_ = UINT32_MAX;
    std::array<std::vector<GraphicsSampledDescriptorPage>, kCommandAllocatorCount>
        graphicsSampledDescriptorPages_{};
    std::array<UINT, kCommandAllocatorCount> graphicsSampledPageCursor_{};
    ID3D12DescriptorHeap* graphicsActiveSampledDescriptorHeap_ = nullptr;
    bool commandListOpen_ = false;
    // 4.1 batched staging ring (open tasks §4.1): one upload-heap buffer
    // sub-allocated linearly; spans are fence-tagged at Submit and reused only
    // after the fence proves the GPU consumed them. Copies ride the frame's
    // command list (same-queue ordering) — never a CPU wait per buffer.
    static constexpr std::uint64_t kStagingBytes = 64ull << 20; // 64 MiB
    static constexpr std::uint64_t kStagingInvalid = ~std::uint64_t{0};
    ComPtr<ID3D12Resource> staging_;
    std::uint8_t* stagingMapped_ = nullptr;
    std::uint64_t stagingHead_ = 0;
    struct StagingSpan { std::uint64_t begin = 0, end = 0, fence = 0; }; // fence 0 = queued, not yet submitted
    std::vector<StagingSpan> stagingSpans_;
    struct PendingCopy {
        ID3D12Resource* dst = nullptr;
        std::uint64_t dstOffset = 0;
        ID3D12Resource* srcResource = nullptr;
        std::uint64_t srcOffset = 0;
        std::uint64_t bytes = 0;
    };
    std::vector<PendingCopy> pendingCopies_;
    static constexpr std::uint64_t kOverflowUploadSlabBytes = 16ull << 20;
    struct PendingOverflowUpload {
        ComPtr<ID3D12Resource> resource;
        std::uint8_t* mapped = nullptr;
        std::uint64_t capacity = 0;
        std::uint64_t head = 0;
    };
    std::vector<PendingOverflowUpload> pendingOverflowUploads_;
    // 4.1 iteration 4: device-local arena as SUB-ALLOCATED SLABS. One placed
    // 64 MiB buffer per slab backs many logical buffers at 256-byte
    // granularity — a VB/IB only needs a GPU virtual address range, so there
    // is no per-buffer placement alignment at all. History: 64 KiB
    // placed-per-buffer wasted ~60 KiB per small mesh and exhausted the arena
    // at ~3k unique meshes; 4 KiB per-buffer placement was driver-accepted but
    // silently wrong, so refused. Freed ranges are fence-tagged at Submit and
    // reused first-fit; a new slab is created when the current one fills.
    static constexpr std::uint64_t kArenaSlabBytes = 64ull << 20; // 64 MiB
    static constexpr std::uint64_t kArenaAllocAlign = 256;
    struct ArenaSlab {
        ComPtr<ID3D12Heap> heap;
        ComPtr<ID3D12Resource> buffer; // the placed mega-buffer (shared)
        D3D12_GPU_VIRTUAL_ADDRESS base = 0;
        std::uint64_t head = 0;
        struct Block { std::uint64_t offset = 0, bytes = 0, fenceFree = 0; }; // fence 0 = freed, not yet submitted
        std::vector<Block> freeBlocks;
    };
    std::vector<ArenaSlab> arenaSlabs_;
    ComPtr<ID3D12DescriptorHeap> dsvHeap_;
    bool offscreenPassActive_ = false;
    TextureHandle activeOffscreenTexture_{};
    SlotTable<BufferEntry> buffers_;
    SlotTable<TextureEntry> textures_;
    SlotTable<TextureHeapEntry> textureHeaps_;
    SlotTable<ShaderEntry> shaders_;
    SlotTable<PipelineEntry> pipelines_;
    SlotTable<ComputePipelineEntry> computePipelines_;
    SlotTable<SwapChainEntry> swapChains_;
    DeferredRetirement<ComPtr<ID3D12DeviceChild>> retired_;
    SwapChainHandle swapChainHandle_;
    bool injectedDeviceLossConsumed_ = false;
    std::string lastError_;
    std::string adapterName_ = "Unknown adapter";
    std::string gpuHint_; // v1.4 adapter hint (empty = backend default)
    ComPtr<ID3D12InfoQueue> infoQueue_; // debug-layer messages (optional)
    UINT64 infoQueueRead_ = 0;
    std::vector<LUID> usedLuids_; // dedup for index:N selection
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool vsync_ = true;
    bool initialized_ = false;
    ComPtr<ID3D12PipelineLibrary> pipelineLibrary_;
    std::vector<std::uint8_t> pipelineLibraryBlob_;
    std::wstring pipelineCachePath_;
    bool pipelineLibraryDirty_ = false;

    static std::uint64_t Fnv1a64(const void* data, std::size_t bytes, std::uint64_t seed = 14695981039346656037ull) noexcept {
        const auto* p = static_cast<const std::uint8_t*>(data);
        std::uint64_t h = seed;
        for (std::size_t i = 0; i < bytes; ++i) {
            h ^= p[i];
            h *= 1099511628211ull;
        }
        return h;
    }

    std::wstring ComputePsoCacheKey(const D3D12_GRAPHICS_PIPELINE_STATE_DESC& pso) const {
        std::uint64_t h = Fnv1a64(pso.VS.pShaderBytecode, pso.VS.BytecodeLength);
        h = Fnv1a64(pso.PS.pShaderBytecode, pso.PS.BytecodeLength, h);
        h = Fnv1a64(&pso.NumRenderTargets, sizeof(pso.NumRenderTargets), h);
        h = Fnv1a64(pso.RTVFormats, sizeof(pso.RTVFormats), h);
        h = Fnv1a64(&pso.DSVFormat, sizeof(pso.DSVFormat), h);
        h = Fnv1a64(&pso.DepthStencilState, sizeof(pso.DepthStencilState), h);
        wchar_t buf[32]{};
        swprintf_s(buf, L"PSO_%016llX", static_cast<unsigned long long>(h));
        return buf;
    }

    void LoadPipelineLibraryFromDisk() {
        ComPtr<ID3D12Device1> device1;
        if (FAILED(device_.As(&device1))) return;
        wchar_t localAppData[MAX_PATH]{};
        if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH)) return;
        std::wstring dir = std::wstring(localAppData) + L"\\BlackEngine";
        CreateDirectoryW(dir.c_str(), nullptr);
        dir += L"\\pso_cache";
        CreateDirectoryW(dir.c_str(), nullptr);
        DXGI_ADAPTER_DESC1 ad{};
        adapter_->GetDesc1(&ad);
        wchar_t fileName[128]{};
        swprintf_s(fileName, L"\\d3d12_%04x_%04x.bin", ad.VendorId, ad.DeviceId);
        pipelineCachePath_ = dir + fileName;

        HANDLE file = CreateFileW(pipelineCachePath_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER size{};
            if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < (32ll << 20)) {
                pipelineLibraryBlob_.resize(static_cast<std::size_t>(size.QuadPart));
                DWORD read = 0;
                if (!ReadFile(file, pipelineLibraryBlob_.data(), static_cast<DWORD>(size.QuadPart), &read, nullptr) ||
                    read != static_cast<DWORD>(size.QuadPart)) {
                    pipelineLibraryBlob_.clear();
                }
            }
            CloseHandle(file);
        }
        if (!pipelineLibraryBlob_.empty()) {
            if (FAILED(device1->CreatePipelineLibrary(pipelineLibraryBlob_.data(),
                                                      pipelineLibraryBlob_.size(),
                                                      IID_PPV_ARGS(&pipelineLibrary_)))) {
                pipelineLibrary_.Reset();
                pipelineLibraryBlob_.clear();
            }
        }
        if (!pipelineLibrary_) {
            device1->CreatePipelineLibrary(nullptr, 0, IID_PPV_ARGS(&pipelineLibrary_));
        }
    }

    void SavePipelineLibraryToDisk() {
        if (!pipelineLibrary_ || !pipelineLibraryDirty_ || pipelineCachePath_.empty()) return;
        const SIZE_T bytes = pipelineLibrary_->GetSerializedSize();
        if (bytes == 0 || bytes > (32ull << 20)) return;
        std::vector<std::uint8_t> serialized(bytes);
        if (FAILED(pipelineLibrary_->Serialize(serialized.data(), bytes))) return;
        HANDLE file = CreateFileW(pipelineCachePath_.c_str(), GENERIC_WRITE, 0, nullptr,
                                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(file, serialized.data(), static_cast<DWORD>(bytes), &written, nullptr);
            CloseHandle(file);
        }
        pipelineLibraryDirty_ = false;
    }
};

} // namespace

std::unique_ptr<IDevice> CreateD3D12Device(const DeviceDesc& desc, std::string& outError) {
    auto device = std::make_unique<D3D12Device>();
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

} // namespace black::rhi
