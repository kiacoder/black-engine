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

#include "rhi_d3d12.h"
#include "rhi_slot_table.h"

#include "deferred_retirement.h"
#include "crash_diagnostics.h"
#include "rhi_capabilities.h"
#include "material_snapshot_cache.h"
#include "rhi_arena_allocator.h"
#include "black_d3d12_builtin_bytecode.h"
#include <chrono>

#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <iterator>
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
using detail::SlotTable;
using detail::InvalidSlotHandle;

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
    int placedBufferHeap=-1;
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
    bool copyDestination = false;
    bool cube = false;
    std::uint32_t mipLevels = 1;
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
    bool texcoordStreamV1 = false;
    bool tangentStreamV1 = false;
    bool normalMatrixV1 = false;
    bool tangentFrameV1 = false;
    bool materialV1 = false;
    std::uint32_t lightingRootIndex = UINT32_MAX;
    std::uint32_t normalMatrixRootIndex = UINT32_MAX;
    std::uint32_t materialRootIndex = UINT32_MAX;
    std::uint32_t sampledTextureRootIndex = UINT32_MAX;
    std::uint32_t sampledTextureBinding = UINT32_MAX;
    bool sampledCube = false;
    bool textureLightLayoutV1 = false;
    std::uint32_t resourceRootStart = UINT32_MAX;
    std::uint32_t resourceBindingCount = 0;
    std::array<GraphicsResourceBindingV1, 16> resourceBindings{};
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
    D3D12Device() {
        char path[2048]{};
        const DWORD length = GetEnvironmentVariableA(
            "BLACK_ENGINE_D3D12_SYNC_PROFILE", path,
            static_cast<DWORD>(sizeof(path)));
        if (length > 0 && length < sizeof(path)) syncProfilePath_ = path;
    }
    D3D12Device(D3D12Device&&) noexcept = default;
    static bool RestartRequired() noexcept { return quarantinedHead_.load() != nullptr; }
    ~D3D12Device() override {
        const bool trace = GetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_LIFETIME_TRACE", nullptr, 0) != 0;
        const auto checkpoint = [trace](const char* phase) noexcept {
            if (trace) { std::fprintf(stderr, "D3D12 teardown: %s\n", phase); std::fflush(stderr); }
        };
        black::RecordCrashPhase(black::CrashPhase::D3D12TeardownBegin);
        checkpoint("queue wait begin");
        const auto beforeWait = fenceValue_;
        bool idle = !initialized_ || WaitAll();
        // WaitForValue may report a test-injected error after completion.
        // Rechecking a NEW successfully signaled serial proves idle without
        // treating an older fence or a device-removed sentinel as completion.
        if (!idle && fence_ && fenceValue_ > beforeWait &&
            CompletedValue() >= fenceValue_) {
            idle = true;
            checkpoint("wait reported error; new fence independently proven complete");
        }
        black::RecordCrashPhase(idle ? black::CrashPhase::D3D12QueueWaitComplete : black::CrashPhase::D3D12QueueWaitUnproven);
        checkpoint(idle ? "queue wait complete" : "queue idle not verified");
        FlushSyncProfileRows();
        if (!idle && device_ && SUCCEEDED(device_->GetDeviceRemovedReason())) {
            // A live queue with unproven completion may still reference every
            // native child, including the borrowed pipeline-library backing blob.
            // Preserve the entire ownership graph until process exit, and refuse
            // further D3D12 creation in this process. This is not clean recovery.
            // If allocation itself fails, noexcept destruction terminates rather
            // than releasing potentially GPU-owned resource memory.
            std::fprintf(stderr, "D3D12 teardown: GPU completion unproven; resources quarantined, process restart required\n");
            auto* held = new D3D12Device(std::move(*this));
            auto* previous = quarantinedHead_.load();
            do { held->quarantinedNext_ = previous; }
            while (!quarantinedHead_.compare_exchange_weak(previous, held));
            return;
        }
        checkpoint("pipeline cache save begin");
        if (idle) {
            checkpoint(SavePipelineLibraryToDisk() ? "pipeline cache save complete" : "pipeline cache save failed; previous cache retained");
        } else {
            checkpoint("pipeline cache save skipped after failed wait");
        }

        // A failed/abandoned encoder must never be submitted by teardown.
        // Release the command list first; it can retain recorded references.
        black::RecordCrashPhase(black::CrashPhase::D3D12CommandListRelease);
        checkpoint("command list release begin");
        commandList_.Reset();
        pendingCopies_.clear();
        recordedCopies_.clear();
        pendingBufferWrites_.clear();
        materialSnapshotCache_.Clear();
        checkpoint("command list release complete");

        black::RecordCrashPhase(black::CrashPhase::D3D12MappedResources);
        checkpoint("mapped resource cleanup begin");
        buffers_.ForEachLive([](BufferEntry& entry) noexcept {
            if (entry.resource && entry.persistentMapped) entry.resource->Unmap(0, nullptr);
            entry.persistentMapped = nullptr;
        });
        if (staging_ && stagingMapped_) staging_->Unmap(0, nullptr);
        stagingMapped_ = nullptr;
        for (auto* slabs : {&pendingOverflowUploads_, &recordedOverflowUploads_}) {
            for (auto& slab : *slabs) {
                if (slab.resource && slab.mapped) slab.resource->Unmap(0, nullptr);
                slab.mapped = nullptr;
            }
        }
        if (timestampReadback_ && timestampReadbackMapped_) timestampReadback_->Unmap(0, nullptr);
        timestampReadbackMapped_ = nullptr;
        checkpoint("mapped resource cleanup complete");

        // Explicit release checkpoints isolate native ownership failures and
        // keep allocators, heaps, PSO backing bytes and fence event alive
        // through their dependents. Do not rely on reverse member order.
        black::RecordCrashPhase(black::CrashPhase::D3D12RetiredResources);
        checkpoint("retired resource release begin");
        retired_.Sweep(fence_ ? CompletedValue() : 0);
        retired_.Clear();
        retiredPlacedHeaps_.Clear(); // placed resources must be released first
        checkpoint("retired resource release complete");
        black::RecordCrashPhase(black::CrashPhase::D3D12LivePipelines);
        checkpoint("live swap chain and pipeline release begin");
        swapChains_.Clear();
        computePipelines_.Clear();
        pipelines_.Clear();
        shaders_.Clear();
        checkpoint("live swap chain and pipeline release complete");
        black::RecordCrashPhase(black::CrashPhase::D3D12Resources);
        checkpoint("resource and descriptor release begin");
        for (auto& pages : graphicsSampledDescriptorPages_) pages.clear();
        textures_.Clear();
        textureHeaps_.Clear();
        buffers_.Clear();
        arenaSlabs_.clear();
        placedBufferHeaps_.clear();
        pendingOverflowUploads_.clear();
        recordedOverflowUploads_.clear();
        staging_.Reset();
        uncertainReadback_.Reset();
        timestampReadback_.Reset();
        timestampQueryHeap_.Reset();
        checkpoint("resource and descriptor release complete");
        black::RecordCrashPhase(black::CrashPhase::D3D12Allocators);
        checkpoint("allocator and library release begin");
        drawIndexedSignature_.Reset();
        dispatchSignature_.Reset();
        for (auto& allocator : allocators_) allocator.Reset();
        pipelineLibrary_.Reset();
        // Its borrowed backing storage outlives every native object, even
        // in the event of a future driver-specific deferred release.
        checkpoint("allocator and library release complete");
        black::RecordCrashPhase(black::CrashPhase::D3D12QueueRelease);
        checkpoint("queue, fence and event release begin");
        queue_.Reset();
        fence_.Reset();
        checkpoint("queue, fence and event release complete");
        black::RecordCrashPhase(black::CrashPhase::D3D12DeviceRelease);
        checkpoint("device and adapter release begin");
        infoQueue_.Reset();
        device_.Reset();
        adapter_.Reset();
        factory_.Reset();
        checkpoint("device and adapter release complete");
        black::RecordCrashPhase(black::CrashPhase::D3D12TeardownComplete);
    }

    bool Initialize(const DeviceDesc& initDesc) {
        gpuHint_ = initDesc.gpuHint ? initDesc.gpuHint : "";
        std::uint32_t requestedOrdinal = 0;
        if (gpuHint_.rfind("index:", 0) == 0) {
            const char* begin = gpuHint_.data() + 6;
            const char* end = gpuHint_.data() + gpuHint_.size();
            const auto parsed = std::from_chars(begin, end, requestedOrdinal);
            if (parsed.ec != std::errc{} || parsed.ptr != end) {
                const std::string hintError = "No D3D12 adapter matches gpuHint \"" + gpuHint_ + "\"";
                return FailText(hintError.c_str());
            }
        }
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
        const bool wantWarp = gpuHint_ == "warp";
        DXGI_ADAPTER_DESC1 selectedDesc{};
        bool adapterFound = false;
        if (wantWarp) {
            // Software Direct3D is deliberately opt-in. Never enumerate or
            // fall back to a hardware adapter in response to this request.
            hr = factory_->EnumWarpAdapter(IID_PPV_ARGS(&adapter_));
            if (FAILED(hr)) return Fail("EnumWarpAdapter", hr);
            if (!adapter_) return FailText("EnumWarpAdapter returned no adapter");
            if (FAILED(hr = adapter_->GetDesc1(&selectedDesc)))
                return Fail("Get WARP adapter description", hr);
            if (!(selectedDesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
                return FailText("EnumWarpAdapter did not identify a software adapter");
            adapterFound = true;
        } else for (UINT i = 0;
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
                if (requestedOrdinal != usedLuids_.size()) { adapter_.Reset(); continue; }
            }
            usedLuids_.push_back(desc.AdapterLuid);
            selectedDesc = desc;
            adapterFound = true;
            break;
        }
        if (!adapterFound) {
            adapter_.Reset();
            if (gpuHint_.empty()) return FailText("No hardware D3D12 adapter found");
            const std::string hintError = "No D3D12 adapter matches gpuHint \"" + gpuHint_ + "\"";
            return FailText(hintError.c_str());
        }
        adapterName_ = WideToUtf8(selectedDesc.Description);
        if (black::CrashDiagnosticsEnabled()) {
            black::RecordCrashPhase(black::CrashPhase::D3D12Adapter,
                                    selectedDesc.VendorId, selectedDesc.DeviceId);
            LARGE_INTEGER driver{};
            const HRESULT versionStatus = adapter_->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver);
            black::RecordCrashPhase(black::CrashPhase::D3D12DriverVersion,
                SUCCEEDED(versionStatus) ? static_cast<std::uint64_t>(driver.QuadPart) : 0,
                static_cast<std::uint32_t>(versionStatus));
        }

        bool dredEnabled = false, debugEnabled = false, gpuValidationEnabled = false;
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
                dredEnabled = true;
            }
        }
        // Optional debug layer (BLACK_ENGINE_D3D12_DEBUG=1): device-level
        // validation messages land in LastError — errors are data.
        if (::GetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_DEBUG", nullptr, 0) != 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND) {
            ComPtr<ID3D12Debug> debug;
            if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) {
                debug->EnableDebugLayer();
                debugEnabled = true;
                if (::GetEnvironmentVariableW(
                        L"BLACK_ENGINE_D3D12_GPU_VALIDATION", nullptr, 0) != 0 ||
                    GetLastError() != ERROR_ENVVAR_NOT_FOUND) {
                    ComPtr<ID3D12Debug1> debug1;
                    if (SUCCEEDED(debug.As(&debug1)) && debug1) {
                        debug1->SetEnableGPUBasedValidation(TRUE);
                        gpuValidationEnabled = true;
                    }
                }
            }
        }
        if (FAILED(hr = D3D12CreateDevice(adapter_.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device_))))
            return Fail("D3D12CreateDevice", hr);
        if (wantWarp) {
            // Confirm the actual device came from the verified software
            // adapter, rather than inferring software from its name.
            const LUID deviceLuid = device_->GetAdapterLuid();
            if (deviceLuid.LowPart != selectedDesc.AdapterLuid.LowPart ||
                deviceLuid.HighPart != selectedDesc.AdapterLuid.HighPart)
                return FailText("D3D12 WARP device LUID does not match software adapter");
            verifiedSoftwareAdapter_ = true;
        }
        if (FAILED(device_.As(&infoQueue_))) infoQueue_.Reset(); // diagnostics optional
        if (!infoQueue_) lastError_ += " | note: D3D12 debug layer unavailable (install the Graphics Tools optional feature)";
        if (GetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_LIFETIME_TRACE", nullptr, 0) != 0) {
            std::fprintf(stderr, "D3D12 diagnostic configuration: DRED=%s debug=%s GPU-validation=%s info-queue=%s\n",
                         dredEnabled ? "enabled" : "not enabled",
                         debugEnabled ? "enabled" : "not enabled",
                         gpuValidationEnabled ? "enabled" : "not enabled",
                         infoQueue_ ? "available" : "unavailable");
            std::fflush(stderr);
        }

        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        if (FAILED(hr = device_->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue_))))
            return Fail("CreateCommandQueue", hr);
        if (FAILED(hr = device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_))))
            return Fail("CreateFence", hr);
        // Fence waits use a bounded monotonic poll, without a pending event.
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
    bool IsVerifiedSoftwareAdapterV1() const noexcept override { return verifiedSoftwareAdapter_; }
    std::uint32_t RasterSubpixelPrecisionBitsV1() const noexcept override {
        return D3D12_SUBPIXEL_FRACTIONAL_BIT_COUNT;
    }
    std::string_view ShaderLanguage() const noexcept override { return "hlsl"; }
    std::string LastError() const override { return lastError_; }
    bool SupportsBufferUpdates() const noexcept override { return true; }
    bool SupportsInstanceStream() const noexcept override { return true; }
    bool SupportsCompletionWait() const noexcept override { return true; }
    bool SupportsWireframeRasterV1() const noexcept override { return true; }
    bool SupportsSampledDepth32V1() const noexcept override {
        if (!initialized_ || !device_) return false;
        D3D12_FEATURE_DATA_FORMAT_SUPPORT depth{};
        depth.Format = DXGI_FORMAT_D32_FLOAT;
        D3D12_FEATURE_DATA_FORMAT_SUPPORT sampled{};
        sampled.Format = DXGI_FORMAT_R32_FLOAT;
        if (FAILED(device_->CheckFeatureSupport(
                D3D12_FEATURE_FORMAT_SUPPORT, &depth, sizeof(depth))) ||
            FAILED(device_->CheckFeatureSupport(
                D3D12_FEATURE_FORMAT_SUPPORT, &sampled, sizeof(sampled))))
            return false;
        const UINT depthBits = D3D12_FORMAT_SUPPORT1_TEXTURE2D |
                               D3D12_FORMAT_SUPPORT1_DEPTH_STENCIL;
        const UINT sampledBits = D3D12_FORMAT_SUPPORT1_TEXTURE2D |
                                 D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE;
        return (depth.Support1 & depthBits) == depthBits &&
               (sampled.Support1 & sampledBits) == sampledBits;
    }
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
        if (commandListOpen_ || closedUnsubmitted_ || encoderRecoveryRequired_)
            return FailText("ResizeSwapChain: active, abandoned or recovery-required encoder");
        if (!width || !height) return true;
        SwapChainEntry* entry = swapChains_.Get(swapChainHandle_);
        if (!entry) return FailText("ResizeSwapChain: no swap chain");
        if (!WaitAll()) return false;
        for (auto& value : frameFenceValues_) value = 0;
        const std::uint32_t oldWidth = width_;
        const std::uint32_t oldHeight = height_;
        for (auto& target : entry->targets) target.Reset();

        const auto acquireTargets = [entry](
            std::array<ComPtr<ID3D12Resource>, kSwapChainBufferCount>& targets) {
            for (UINT i = 0; i < kSwapChainBufferCount; ++i) {
                const HRESULT result = entry->swapChain->GetBuffer(i, IID_PPV_ARGS(&targets[i]));
                if (FAILED(result)) return result;
            }
            return S_OK;
        };
        const auto createRtvs = [this, entry](
            const std::array<ComPtr<ID3D12Resource>, kSwapChainBufferCount>& targets) {
            D3D12_CPU_DESCRIPTOR_HANDLE rtv = entry->rtvHeap->GetCPUDescriptorHandleForHeapStart();
            for (UINT i = 0; i < kSwapChainBufferCount; ++i) {
                device_->CreateRenderTargetView(targets[i].Get(), nullptr, rtv);
                rtv.ptr += entry->rtvStride;
            }
        };

        HRESULT hr = entry->swapChain->ResizeBuffers(kSwapChainBufferCount, width, height,
                                                     DXGI_FORMAT_R8G8B8A8_UNORM, 0);
        if (FAILED(hr)) {
            std::array<ComPtr<ID3D12Resource>, kSwapChainBufferCount> restoredTargets{};
            HRESULT restoreResult = acquireTargets(restoredTargets);
            if (FAILED(restoreResult)) {
                for (auto& target : restoredTargets) target.Reset();
                const HRESULT rollbackResult = entry->swapChain->ResizeBuffers(
                    kSwapChainBufferCount, oldWidth, oldHeight,
                    DXGI_FORMAT_R8G8B8A8_UNORM, 0);
                if (FAILED(rollbackResult)) {
                    width_ = height_ = 0;
                    return Fail("Rollback swap-chain buffers after ResizeBuffers", rollbackResult);
                }
                restoreResult = acquireTargets(restoredTargets);
                if (FAILED(restoreResult)) {
                    width_ = height_ = 0;
                    return Fail("Restore swap-chain buffers after ResizeBuffers", restoreResult);
                }
            }
            createRtvs(restoredTargets);
            entry->targets = std::move(restoredTargets);
            entry->frameIndex = entry->swapChain->GetCurrentBackBufferIndex();
            return Fail("ResizeBuffers", hr);
        }

        std::array<ComPtr<ID3D12Resource>, kSwapChainBufferCount> resizedTargets{};
        hr = acquireTargets(resizedTargets);
        if (FAILED(hr)) {
            for (auto& target : resizedTargets) target.Reset();
            const HRESULT rollbackResult = entry->swapChain->ResizeBuffers(
                kSwapChainBufferCount, oldWidth, oldHeight,
                DXGI_FORMAT_R8G8B8A8_UNORM, 0);
            if (FAILED(rollbackResult)) {
                width_ = height_ = 0;
                return Fail("Rollback swap-chain buffers after GetBuffer", rollbackResult);
            }
            std::array<ComPtr<ID3D12Resource>, kSwapChainBufferCount> restoredTargets{};
            const HRESULT restoreResult = acquireTargets(restoredTargets);
            if (FAILED(restoreResult)) {
                width_ = height_ = 0;
                return Fail("Restore swap-chain buffers after GetBuffer", restoreResult);
            }
            createRtvs(restoredTargets);
            entry->targets = std::move(restoredTargets);
            entry->frameIndex = entry->swapChain->GetCurrentBackBufferIndex();
            return Fail("Get swap-chain buffer", hr);
        }

        createRtvs(resizedTargets);
        entry->targets = std::move(resizedTargets);
        entry->frameIndex = entry->swapChain->GetCurrentBackBufferIndex();
        width_ = width;
        height_ = height;
        return true;
    }

    // --- staging ring helpers (open tasks §4.1) ------------------------------
    // Never block a CPU upload on a ring wrap. If even one span is queued
    // or in flight, use the existing overflow slab path instead. Only an
    // observed completed fence permits earlier bytes to be reused.
    std::uint64_t AllocStaging(std::uint64_t alignedBytes,
                              std::uint64_t completed) {
        using d3d12_detail::StagingChoice;
        const auto choice = d3d12_detail::ChooseStaging(
            kStagingBytes, stagingHead_, alignedBytes, completed, stagingSpans_);
        if (choice == StagingChoice::Refuse || choice == StagingChoice::Spill)
            return kStagingInvalid;
        if (choice == StagingChoice::Wrap) {
            stagingSpans_.clear();
            stagingHead_ = 0;
        } else {
            auto firstLive = std::find_if(stagingSpans_.begin(), stagingSpans_.end(),
                [completed](const StagingSpan& span) {
                    return !span.fence || span.fence > completed;
                });
            stagingSpans_.erase(stagingSpans_.begin(), firstLive);
        }
        const std::uint64_t offset = stagingHead_;
        stagingHead_ += alignedBytes;
        stagingSpans_.push_back({offset, stagingHead_, 0});
        return offset;
    }

    bool QueueStagedCopy(
        ID3D12Resource* destination,
        std::uint64_t destinationOffset,
        const void* data,
        std::uint64_t bytes) {
        if (!destination || !data || bytes == 0u || bytes > UINT64_MAX - 15ull ||
            bytes > (std::numeric_limits<std::size_t>::max)())
            return FailText("QueueStagedCopy: invalid arguments");
        // Preserve the removed-device sentinel instead of mapping it to 0.
        // Do not write to mapped upload memory or allocate spill slabs after
        // removal has been observed.
        const std::uint64_t completed = fence_->GetCompletedValue();
        if (completed == UINT64_MAX)
            return Fail("QueueStagedCopy: device removed", device_->GetDeviceRemovedReason());
        const std::uint64_t alignedBytes = (bytes + 15ull) & ~15ull;
        const std::uint64_t ringOffset = AllocStaging(alignedBytes, completed);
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
        if (pendingOverflowUploads_.empty() ||
            alignedBytes > pendingOverflowUploads_.back().capacity -
                pendingOverflowUploads_.back().head) {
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
        recordedCopies_.swap(pendingCopies_);
        recordedOverflowUploads_.swap(pendingOverflowUploads_);
        // Pending staging ranges at Begin belong to this list; ranges queued
        // while recording belong to a future list and must not be tagged.
        for (auto& span : stagingSpans_) if (!span.fence) span.recorded = true;
        if (recordedCopies_.empty()) return;
        if (std::getenv("BLACK_ENGINE_TRACE_STAGING")) {
            std::uint64_t totalBytes = 0u;
            for (const PendingCopy& copy : recordedCopies_)
                totalBytes += copy.bytes;
            std::fprintf(stderr,
                "D3D12 staging copies=%zu overflowSlabs=%zu bytes=%llu\n",
                recordedCopies_.size(), recordedOverflowUploads_.size(),
                static_cast<unsigned long long>(totalBytes));
            std::fflush(stderr);
        }
        std::vector<ID3D12Resource*> touched;
        for (const PendingCopy& copy : recordedCopies_) {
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
        bool copied=false;
        for (const PendingCopy& copy : recordedCopies_) {
            if(copy.orderedBatchStart&&copied){
                for(auto* slab:touched){
                    barrier.Transition.pResource=slab;
                    barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_DEST;
                    barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_COMMON;
                    commandList_->ResourceBarrier(1,&barrier);
                    barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_COMMON;
                    barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_COPY_DEST;
                    commandList_->ResourceBarrier(1,&barrier);
                }
            }
            copied=true;
            commandList_->CopyBufferRegion(
                copy.dst, copy.dstOffset,
                copy.srcResource, copy.srcOffset, copy.bytes);
        }
        for (ID3D12Resource* slab : touched) {
            barrier.Transition.pResource = slab;
            barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
            barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COMMON;
            commandList_->ResourceBarrier(1, &barrier);
        }
        // Ownership stays with the recording transaction until either
        // successful queue submission or explicit abort.
    }

    // --- device-local arena helpers (open tasks §4.1) ------------------------
    // Returns {slabIndex, offset} for `aligned` bytes, or {-1,0} on honest
    // failure. Freed ranges are reusable only once their proving fence has
    // completed; a freed-but-unsubmitted range (fence 0) is never reused.
    // A full slab grows the arena by one placed slab (heap creation is the
    // only expensive step, amortized over 64 MiB).
    struct ArenaRange { int slab = -1; ArenaAllocator::Reservation reservation{}; };
    ArenaRange AllocArena(std::uint64_t aligned) {
        if (!arenaTestModeRead_) {
            char smallArenaFlag[2]{};
            arenaTestSmall_ = GetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_SMALL", smallArenaFlag, 2) == 1 && smallArenaFlag[0] == '1';
            arenaTestModeRead_ = true;
        }
        const std::uint64_t capacity = arenaTestSmall_ ? 4096u : kArenaSlabBytes;
        if (!aligned || aligned > capacity) return {};
        const std::uint64_t completed = CompletedValue();
        for (size_t s = 0; s < arenaSlabs_.size(); ++s) {
            if (auto reservation = arenaSlabs_[s].ranges.Reserve(aligned, capacity, completed))
                return {static_cast<int>(s), reservation};
        }
        // Controlled tests use just one logical 4 KiB arena in the usual
        // native backing buffer. Production slabs grow normally.
        if (arenaTestSmall_ && !arenaSlabs_.empty()) return {};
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
        const auto reservation = slab.ranges.Reserve(aligned, capacity, completed);
        try { arenaSlabs_.push_back(std::move(slab)); }
        catch (...) {
            return {};
        }
        return {static_cast<int>(arenaSlabs_.size()) - 1, reservation};
    }

    struct PlacedBufferHeap {
        ComPtr<ID3D12Heap> heap;
        D3D12_HEAP_TYPE type=D3D12_HEAP_TYPE_DEFAULT;
        std::uint64_t head=0;
        std::uint32_t live=0;
    };
    static constexpr std::uint64_t kPlacedBufferHeapBytes=16ull<<20;

    // Distinct placed resources retain independent state/descriptor ranges.
    // Never alias two resources in a heap: bump monotonically, retire the
    // entire heap once its last logical resource dies, and allocate a new
    // physical heap on the next use. This trades bounded tail/holes for a
    // simple fence-safe lifetime (no alias barrier or inherited resource state).
    HRESULT AllocateIndependentBuffer(BufferEntry& entry,const D3D12_RESOURCE_DESC& desc,
                                      D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state) {
        const auto info=device_->GetResourceAllocationInfo(0,1,&desc);
        if(info.SizeInBytes!=UINT64_MAX&&info.SizeInBytes&&info.Alignment&&
           info.SizeInBytes<=kPlacedBufferHeapBytes/2&&info.Alignment<=kPlacedBufferHeapBytes){
            std::size_t empty=placedBufferHeaps_.size();
            for(std::size_t i=0;i<placedBufferHeaps_.size();++i){
                auto& slab=placedBufferHeaps_[i];
                if(!slab.heap){if(empty==placedBufferHeaps_.size())empty=i;continue;}
                if(slab.type!=type)continue;
                const auto offset=(slab.head+info.Alignment-1)&~(info.Alignment-1);
                if(offset>kPlacedBufferHeapBytes||info.SizeInBytes>kPlacedBufferHeapBytes-offset)continue;
                const auto hr=device_->CreatePlacedResource(slab.heap.Get(),offset,&desc,state,nullptr,IID_PPV_ARGS(&entry.resource));
                if(FAILED(hr))return hr;
                slab.head=offset+info.SizeInBytes;++slab.live;
                entry.placedBufferHeap=static_cast<int>(i);
                ++placedBufferResources_;
                return S_OK;
            }
            if(empty>static_cast<std::size_t>(INT_MAX))return E_OUTOFMEMORY;
            try {
                if(empty==placedBufferHeaps_.size())placedBufferHeaps_.emplace_back();
            } catch(...) {return E_OUTOFMEMORY;}
            auto& slab=placedBufferHeaps_[empty];
            D3D12_HEAP_DESC heapDesc{};
            heapDesc.SizeInBytes=kPlacedBufferHeapBytes;
            heapDesc.Properties.Type=type;
            heapDesc.Flags=D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;
            auto hr=device_->CreateHeap(&heapDesc,IID_PPV_ARGS(&slab.heap));
            if(FAILED(hr))return hr;
            ++placedBufferHeapCreates_;
            slab.type=type;
            hr=device_->CreatePlacedResource(slab.heap.Get(),0,&desc,state,nullptr,IID_PPV_ARGS(&entry.resource));
            if(FAILED(hr)){slab={};return hr;}
            slab.head=info.SizeInBytes;slab.live=1;
            entry.placedBufferHeap=static_cast<int>(empty);
            ++placedBufferResources_;
            return S_OK;
        }
        // Large resources remain independent committed allocations; do not
        // inflate a shared heap or force a new placement alignment on them.
        D3D12_HEAP_PROPERTIES heap{type};
        const auto hr=device_->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,state,nullptr,IID_PPV_ARGS(&entry.resource));
        if(SUCCEEDED(hr))++independentCommittedBuffers_;
        return hr;
    }
    void ReleaseIndependentHeap(BufferEntry& entry) {
        if(entry.placedBufferHeap<0)return;
        auto& slab=placedBufferHeaps_[static_cast<std::size_t>(entry.placedBufferHeap)];
        entry.placedBufferHeap=-1;
        if(slab.live&&--slab.live==0){
            if(slab.heap)retiredPlacedHeaps_.Retire(slab.heap);
            slab={};
        }
    }
    BufferHandle PublishIndependentBuffer(BufferEntry&& entry) {
        try {return buffers_.Add(std::move(entry));}
        catch(...) {
            if(entry.resource&&entry.persistentMapped)entry.resource->Unmap(0,nullptr);
            entry.persistentMapped=nullptr;
            entry.resource.Reset();ReleaseIndependentHeap(entry);
            return FailHandle("CreateBuffer: independent buffer tracking failed");
        }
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
            if(encoderRecoveryRequired_)return FailHandle("CreateBuffer: device recovery required");
            hr=AllocateIndependentBuffer(entry,resourceDesc,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COMMON);
            if(FAILED(hr))return FailHandle("CreateBuffer storage resource",hr);
            entry.gpuAddress=entry.resource->GetGPUVirtualAddress();
            entry.state=BufferState::Undefined;
            try {
                buffers_.PrepareRollback();
                if(desc.initialData){
                    if(pendingCopies_.size()==pendingCopies_.capacity())pendingCopies_.reserve(pendingCopies_.size()*2+1);
                    if(pendingOverflowUploads_.size()==pendingOverflowUploads_.capacity())pendingOverflowUploads_.reserve(pendingOverflowUploads_.size()*2+1);
                    if(stagingSpans_.size()==stagingSpans_.capacity())stagingSpans_.reserve(stagingSpans_.size()*2+1);
                }
            }catch(...){entry.resource.Reset();ReleaseIndependentHeap(entry);return FailHandle("CreateBuffer: storage upload tracking failed");}
            const auto handle=PublishIndependentBuffer(std::move(entry));
            if(!handle)return {};
            if(desc.initialData&&!QueueStagedCopy(buffers_.Get(handle)->resource.Get(),0,desc.initialData,desc.sizeBytes)){
                Destroy(handle);return {};
            }
            return handle;
        }
        if (desc.residency == MemoryResidency::DeviceLocal) {
            // 4.1 iteration 4 (open tasks §4.1): a sub-allocated range of one
            // placed mega-buffer slab — no per-buffer heap commit, no per-buffer
            // placement alignment. Initial contents ride the batched staging
            // ring into the next command list before any draw; buffers decay
            // to COMMON after ExecuteCommandLists and implicitly promote for
            // VB/IB use, so no CPU wait is ever taken per buffer.
            if (encoderRecoveryRequired_) return FailHandle("CreateBuffer: device recovery required");
            // An arena allocation is a single subrange of one slab. Requests
            // larger than the backing buffer were never valid (and must not
            // be allowed to create an out-of-bounds GPU address/range).
            if (desc.sizeBytes > kArenaSlabBytes)
                return FailHandle("CreateBuffer: device-local arena request exceeds slab capacity");
            const std::uint64_t aligned =
                (desc.sizeBytes + kArenaAllocAlign - 1) & ~(kArenaAllocAlign - 1);
            const ArenaRange range = AllocArena(aligned);
            if (range.slab < 0)
                return FailHandle("CreateBuffer: device-local arena slab creation failed", E_OUTOFMEMORY);
            ArenaSlab& slab = arenaSlabs_[static_cast<size_t>(range.slab)];
            entry.arenaSlab = range.slab;
            entry.arenaOffset = range.reservation.offset;
            entry.arenaBytes = aligned;
            entry.resource = slab.buffer; // shared slab; destroy frees the range, not the resource
            entry.gpuAddress = slab.base + range.reservation.offset;
            // Establish tracking before queuing any upload. Reserve vector
            // capacity so a CPU allocation failure cannot leave a half-queued
            // copy referencing an arena reservation that is rolled back.
            BufferHandle handle{};
            try {
                buffers_.PrepareRollback();
                if (desc.initialData) {
                    if (pendingCopies_.size() == pendingCopies_.capacity())
                        pendingCopies_.reserve(pendingCopies_.size() * 2 + 1);
                    if (pendingOverflowUploads_.size() == pendingOverflowUploads_.capacity())
                        pendingOverflowUploads_.reserve(pendingOverflowUploads_.size() * 2 + 1);
                    if (stagingSpans_.size() == stagingSpans_.capacity())
                        stagingSpans_.reserve(stagingSpans_.size() * 2 + 1);
                }
                handle = buffers_.Add(std::move(entry));
                char fail[2]{};
                const bool simulateFailure = arenaTestSmall_ &&
                    GetEnvironmentVariableA("BLACK_ENGINE_TEST_ARENA_UPLOAD_FAIL", fail, 2) == 1 && fail[0] == '1';
                if (!desc.initialData || (!simulateFailure &&
                    QueueStagedCopy(slab.buffer.Get(), range.reservation.offset, desc.initialData, desc.sizeBytes))) {
                    slab.ranges.Commit(range.reservation);
                    return handle;
                }
                if (simulateFailure) lastError_ = "CreateBuffer: injected arena upload refusal";
            } catch (...) {
                lastError_ = "CreateBuffer: arena tracking allocation failed";
            }
            // No copy was queued on these failure paths; the exact reservation
            // is safe to restore, even when it came from an existing free block.
            if (handle) { BufferEntry unused; buffers_.Take(handle, unused); }
            slab.ranges.Rollback(range.reservation);
            return {};
        }
        // v1 honesty (HostVisible path): the upload heap exactly like the
        // verified renderer.
        if(encoderRecoveryRequired_)return FailHandle("CreateBuffer: device recovery required");
        hr=AllocateIndependentBuffer(entry,resourceDesc,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
        if(FAILED(hr))return FailHandle("CreateBuffer resource",hr);
        if (desc.persistentMap) {
            void* mapped = nullptr;
            const D3D12_RANGE readRange{0, 0};
            if (FAILED(hr = entry.resource->Map(0, &readRange, &mapped))){
                entry.resource.Reset();ReleaseIndependentHeap(entry);
                return FailHandle("Map persistent buffer",hr);
            }
            entry.persistentMapped = static_cast<std::uint8_t*>(mapped);
            if (desc.initialData) {
                std::memcpy(entry.persistentMapped, desc.initialData, static_cast<size_t>(desc.sizeBytes));
            }
        } else if (desc.initialData) {
            void* mapped = nullptr;
            const D3D12_RANGE readRange{0, 0};
            if (FAILED(hr = entry.resource->Map(0, &readRange, &mapped))){
                entry.resource.Reset();ReleaseIndependentHeap(entry);
                return FailHandle("Map buffer",hr);
            }
            std::memcpy(mapped, desc.initialData, static_cast<size_t>(desc.sizeBytes));
            entry.resource->Unmap(0, nullptr);
        }
        entry.gpuAddress = entry.resource->GetGPUVirtualAddress();
        return PublishIndependentBuffer(std::move(entry));
    }

    bool SupportsOrderedBufferUpdatesV1() const noexcept override {return true;}
    bool QueueOrderedBufferUpdatesV1(const OrderedBufferUpdateV1* updates,std::size_t count) override {
        if(!initialized_||commandListOpen_||closedUnsubmitted_||encoderRecoveryRequired_||!updates||!count||count>65536)
            return FailText("OrderedBufferUpdates: invalid batch or encoder open");
        for(std::size_t i=0;i<count;++i){
            const auto& u=updates[i];const auto* e=buffers_.Get(u.buffer);
            if(!e||!u.data||!u.bytes||u.offset>e->sizeBytes||u.bytes>e->sizeBytes-u.offset||
                e->residency!=MemoryResidency::DeviceLocal||e->state!=BufferState::Undefined||
                !(e->usage&static_cast<std::uint16_t>(BufferUsage::CopyDestination))||
                (u.offset&3u)||(u.bytes&3u))
                return FailText("OrderedBufferUpdates: invalid destination or range");
        }
        const auto checkpoint=pendingCopies_.size();
        const auto overflowCheckpoint=pendingOverflowUploads_.size();
        const auto overflowHead=overflowCheckpoint?pendingOverflowUploads_.back().head:0;
        const auto rollback=[&](){
            pendingCopies_.resize(checkpoint);
            while(pendingOverflowUploads_.size()>overflowCheckpoint){
                auto& slab=pendingOverflowUploads_.back();
                if(slab.resource&&slab.mapped)slab.resource->Unmap(0,nullptr);
                pendingOverflowUploads_.pop_back();
            }
            if(overflowCheckpoint)pendingOverflowUploads_.back().head=overflowHead;
            // Unused staging spans retain normal retirement tags.
        };
        char inject[2]{};
        const bool fail=GetEnvironmentVariableA("BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL",inject,2)==1&&inject[0]=='1';
        for(std::size_t i=0;i<count;++i){
            const auto& u=updates[i];const auto* e=buffers_.Get(u.buffer);
            if((fail&&i==1)||!QueueStagedCopy(e->resource.Get(),(e->arenaSlab>=0?e->arenaOffset:0)+u.offset,u.data,u.bytes)){
                rollback();return FailText("OrderedBufferUpdates: staging batch failed");
            }
            pendingCopies_.back().orderedBatchStart=(i==0);
        }
        return true;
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
        if (!ValidateTextureShapeV1(desc) ||
            desc.residency != MemoryResidency::DeviceLocal)
            return FailHandle("CreateTexture: invalid dimension, mips, extent or residency");
        const bool depth = (desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)) != 0;
        const bool color = (desc.usage & static_cast<std::uint16_t>(TextureUsage::RenderTarget)) != 0;
        if (depth == color) return FailHandle("CreateTexture: exactly one of DepthStencil or RenderTarget is required");
        if (depth && desc.format != TextureFormat::Depth32_Float)
            return FailHandle("CreateTexture: only D32_FLOAT depth is supported");
        if (color && desc.format != TextureFormat::RGBA8_Unorm &&
            desc.format != TextureFormat::RGBA8_SRGB &&
            desc.format != TextureFormat::RGBA16_Float && desc.format != TextureFormat::RGBA32_Float)
            return FailHandle("CreateTexture: unsupported color render target");
        if(desc.format==TextureFormat::RGBA32_Float &&
            (desc.dimension!=TextureDimensionV1::Texture2D||desc.mipLevels!=1||
             desc.usage!=(static_cast<std::uint16_t>(TextureUsage::RenderTarget)|static_cast<std::uint16_t>(TextureUsage::Sampled))))
            return FailHandle("RGBA32_Float requires committed single-mip sampled color");
        if (desc.format == TextureFormat::RGBA16_Float || desc.format==TextureFormat::RGBA32_Float) {
            D3D12_FEATURE_DATA_FORMAT_SUPPORT support{};
            support.Format = ToDxgiFormat(desc.format);
            const HRESULT check = device_->CheckFeatureSupport(
                D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support));
            const UINT required = D3D12_FORMAT_SUPPORT1_TEXTURE2D |
                D3D12_FORMAT_SUPPORT1_RENDER_TARGET |
                (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)
                    ? D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE : 0u);
            if (FAILED(check) || (support.Support1 & required) != required)
                return FailHandle("CreateTexture: floating-point render/sample format unsupported");
        }
        const bool sampled = (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)) != 0;
        if (sampled && depth) {
            if (desc.mipLevels != 1 ||
                (desc.usage & static_cast<std::uint16_t>(TextureUsage::Storage)))
                return FailHandle("CreateTexture: sampled D32 requires one mip and no storage usage");
            if (!SupportsSampledDepth32V1())
                return FailHandle("CreateTexture: native sampled D32 format unsupported");
        }
        if (desc.dimension == TextureDimensionV1::Cube &&
            (!sampled || !color))
            return FailHandle("CreateTexture: H0.2B cube requires render target and sampled usage");

        D3D12_RESOURCE_DESC resourceDesc{};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Width = desc.width;
        resourceDesc.Height = desc.height;
        resourceDesc.DepthOrArraySize =
            desc.dimension == TextureDimensionV1::Cube ? 6 : 1;
        resourceDesc.MipLevels = desc.mipLevels;
        resourceDesc.Format = color ? ToDxgiFormat(desc.format) :
            (sampled ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_D32_FLOAT);
        resourceDesc.SampleDesc.Count = 1;
        resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resourceDesc.Flags = depth ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (desc.usage & static_cast<std::uint16_t>(TextureUsage::Storage))
            resourceDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_CLEAR_VALUE clearValue{};
        clearValue.Format = depth ? DXGI_FORMAT_D32_FLOAT : resourceDesc.Format;
        if (depth) clearValue.DepthStencil.Depth = 1.0f;
        else clearValue.Color[3] = 1.0f;
        TextureEntry entry;
        // Typeless D32 gets a D32_FLOAT DSV, but shaders sample R32_FLOAT.
        entry.format = depth && sampled ? DXGI_FORMAT_R32_FLOAT : resourceDesc.Format;
        entry.depthStencil = depth;
        entry.sampled = sampled;
        entry.copyDestination =
            (desc.usage & static_cast<std::uint16_t>(TextureUsage::CopyDestination)) != 0u;
        entry.cube = desc.dimension == TextureDimensionV1::Cube;
        entry.mipLevels = desc.mipLevels;
        entry.state = TextureState::Undefined;
        const D3D12_RESOURCE_STATES initialState = D3D12_RESOURCE_STATE_COMMON;
        HRESULT hr = device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &resourceDesc,
                                                      initialState, &clearValue, IID_PPV_ARGS(&entry.resource));
        if (FAILED(hr)) return FailHandle("Create render/depth texture", hr);
        if (depth) {
            // Every depth image owns its DSV. A global one-descriptor heap
            // would silently redirect earlier passes when a second depth
            // image was created (e.g. separate HDR and swapchain targets).
            D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
            heapDesc.NumDescriptors = 1;
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
            hr = device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&entry.dsvHeap));
            if (FAILED(hr)) return FailHandle("Create texture-owned DSV heap", hr);
            if (sampled) {
                D3D12_DEPTH_STENCIL_VIEW_DESC dsv{};
                dsv.Format=DXGI_FORMAT_D32_FLOAT;
                dsv.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2D;
                device_->CreateDepthStencilView(entry.resource.Get(),&dsv,
                    entry.dsvHeap->GetCPUDescriptorHandleForHeapStart());
            } else {
                device_->CreateDepthStencilView(entry.resource.Get(),nullptr,
                    entry.dsvHeap->GetCPUDescriptorHandleForHeapStart());
            }
            entry.state = TextureState::Undefined;
        } else {
            D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
            heapDesc.NumDescriptors = entry.cube ? 6u * desc.mipLevels : 1u;
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            hr = device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&entry.rtvHeap));
            if (FAILED(hr)) return FailHandle("Create offscreen RTV heap", hr);
            const auto start = entry.rtvHeap->GetCPUDescriptorHandleForHeapStart();
            if (entry.cube) {
                const UINT stride = device_->GetDescriptorHandleIncrementSize(
                    D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
                for (UINT face = 0; face < 6; ++face) {
                    for (UINT mip = 0; mip < desc.mipLevels; ++mip) {
                        D3D12_RENDER_TARGET_VIEW_DESC viewDesc{};
                        viewDesc.Format = resourceDesc.Format;
                        viewDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
                        viewDesc.Texture2DArray.MipSlice = mip;
                        viewDesc.Texture2DArray.FirstArraySlice = face;
                        viewDesc.Texture2DArray.ArraySize = 1;
                        auto cpu = start;
                        cpu.ptr += (face * desc.mipLevels + mip) * stride;
                        device_->CreateRenderTargetView(entry.resource.Get(), &viewDesc, cpu);
                    }
                }
            } else {
                device_->CreateRenderTargetView(entry.resource.Get(), nullptr, start);
            }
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
        if (desc.dimension != TextureDimensionV1::Texture2D || desc.mipLevels != 1)
            return FailHandle("CreatePlacedTexture: cube/mip aliasing not implemented");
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
            (color && desc.format != TextureFormat::RGBA8_Unorm &&
             desc.format != TextureFormat::RGBA16_Float) ||
            (depth && (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled))))
            return FailHandle("CreatePlacedTexture: only color 2D RGBA8/RGBA16F or D32 are supported");
        D3D12_RESOURCE_DESC resourceDesc{};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Width = desc.width;
        resourceDesc.Height = desc.height;
        resourceDesc.DepthOrArraySize = 1;
        resourceDesc.MipLevels = 1;
        resourceDesc.Format = depth ? DXGI_FORMAT_D32_FLOAT : ToDxgiFormat(desc.format);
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
        entry.sampled = (desc.usage & static_cast<std::uint16_t>(TextureUsage::Sampled)) != 0u;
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
        if (!RememberTextureState(afterHandle, after->state)) return false;
        commandList_->ResourceBarrier(1, &barrier);
        after->state = TextureState::Undefined;
        return true;
    }

    bool GetTextureMemoryRequirements(const TextureDesc& desc, TextureMemoryRequirements& out) override {
        if (!initialized_ || !ValidateTextureShapeV1(desc)) return FailText("GetTextureMemoryRequirements: invalid shape/dimension");
        const bool depth = (desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)) != 0;
        const bool color = (desc.usage & static_cast<std::uint16_t>(TextureUsage::RenderTarget)) != 0;
        if (depth == color || (depth && desc.format != TextureFormat::Depth32_Float) ||
            (color && desc.format != TextureFormat::RGBA8_Unorm &&
             desc.format != TextureFormat::RGBA16_Float))
            return FailText("GetTextureMemoryRequirements: unsupported texture description");
        D3D12_RESOURCE_DESC resourceDesc{};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Width = desc.width;
        resourceDesc.Height = desc.height;
        resourceDesc.DepthOrArraySize =
            desc.dimension == TextureDimensionV1::Cube ? 6 : 1;
        resourceDesc.MipLevels = desc.mipLevels;
        resourceDesc.Format = depth ? DXGI_FORMAT_D32_FLOAT : ToDxgiFormat(desc.format);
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
        if (!RememberTextureState(texture, before)) return false;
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
        if (!colorEntry || colorEntry->cube ||
            colorEntry->depthStencil || colorEntry->state != TextureState::ColorAttachment ||
            !depthEntry || !depthEntry->depthStencil)
            return FailText("BeginTextureRenderPass: requires a 2D color/depth target");
        const D3D12_CPU_DESCRIPTOR_HANDLE rtv = colorEntry->rtvHeap->GetCPUDescriptorHandleForHeapStart();
        if (!depthEntry->dsvHeap)
            return FailText("BeginRenderPass: depth texture has no DSV");
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = depthEntry->dsvHeap->GetCPUDescriptorHandleForHeapStart();
        commandList_->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        commandList_->ClearRenderTargetView(rtv, clearColor, 0, nullptr);
        commandList_->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        activeOffscreenTexture_ = color;
        offscreenPassActive_ = true;
        renderPassActive_ = true;
        return true;
    }

    bool BeginTextureRegionPassV1(CommandListHandle handle, TextureHandle color,
                                TextureHandle depth,std::uint32_t x,std::uint32_t y,
                                std::uint32_t w,std::uint32_t h,const float clearColor[4]) override {
        if (!ValidCommandList(handle) || renderPassActive_ || !clearColor)
            return FailText("BeginTextureRegionPassV1: invalid command list or nested pass");
        TextureEntry* colorEntry = textures_.Get(color);
        const TextureEntry* depthEntry = textures_.Get(depth);
        if (!colorEntry || colorEntry->cube ||
            colorEntry->depthStencil || colorEntry->state != TextureState::ColorAttachment ||
            !depthEntry || !depthEntry->depthStencil)
            return FailText("BeginTextureRegionPassV1: requires a 2D color/depth target");
        const auto c=colorEntry->resource->GetDesc(),z=depthEntry->resource->GetDesc();
        if(depthEntry->cube||depthEntry->state!=TextureState::DepthAttachment||
           !colorEntry->rtvHeap||!w||!h||c.Width!=z.Width||c.Height!=z.Height||
           std::uint64_t(x)+w>c.Width||std::uint64_t(y)+h>c.Height)
            return FailText("BeginTextureRegionPassV1: invalid rectangle or depth state");
        const D3D12_RECT rect{LONG(x),LONG(y),LONG(x+w),LONG(y+h)};
        const D3D12_CPU_DESCRIPTOR_HANDLE rtv = colorEntry->rtvHeap->GetCPUDescriptorHandleForHeapStart();
        if (!depthEntry->dsvHeap)
            return FailText("BeginRenderPass: depth texture has no DSV");
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = depthEntry->dsvHeap->GetCPUDescriptorHandleForHeapStart();
        commandList_->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        commandList_->ClearRenderTargetView(rtv, clearColor, 1, &rect);
        commandList_->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 1, &rect);
        const D3D12_VIEWPORT viewport{float(x),float(y),float(w),float(h),0.f,1.f};
        commandList_->RSSetViewports(1,&viewport);
        commandList_->RSSetScissorRects(1,&rect);
        activeOffscreenTexture_ = color;
        offscreenPassActive_ = true;
        renderPassActive_ = true;
        return true;
    }

    bool SupportsDepthOnlyRegionPassV1() const noexcept override {return SupportsSampledDepth32V1();}
    bool BeginDepthRegionPassV1(CommandListHandle handle,TextureHandle depth,
        std::uint32_t x,std::uint32_t y,std::uint32_t w,std::uint32_t h) override {
        if(!ValidCommandList(handle)||renderPassActive_)
            return FailText("BeginDepthRegionPassV1: invalid command list or nested pass");
        const auto* z=textures_.Get(depth);
        if(!z||z->cube||!z->depthStencil||!z->dsvHeap||z->state!=TextureState::DepthAttachment)
            return FailText("BeginDepthRegionPassV1: invalid depth attachment/state");
        const auto extent=z->resource->GetDesc();
        if(!w||!h||std::uint64_t(x)+w>extent.Width||std::uint64_t(y)+h>extent.Height)
            return FailText("BeginDepthRegionPassV1: invalid rectangle");
        const D3D12_RECT rect{LONG(x),LONG(y),LONG(x+w),LONG(y+h)};
        const auto dsv=z->dsvHeap->GetCPUDescriptorHandleForHeapStart();
        commandList_->OMSetRenderTargets(0,nullptr,FALSE,&dsv);
        commandList_->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,1.f,0,1,&rect);
        const D3D12_VIEWPORT viewport{float(x),float(y),float(w),float(h),0.f,1.f};
        commandList_->RSSetViewports(1,&viewport);
        commandList_->RSSetScissorRects(1,&rect);
        activeOffscreenTexture_={};offscreenPassActive_=true;renderPassActive_=true;
        return true;
    }
    bool BeginTextureCubeFacePass(CommandListHandle handle, TextureHandle cube,
                                  TextureHandle depth, std::uint32_t face,
                                  std::uint32_t mip, const float clearColor[4]) override {
        if (!ValidCommandList(handle) || offscreenPassActive_ || !clearColor)
            return FailText("BeginTextureCubeFacePass: invalid command/pass");
        TextureEntry* color = textures_.Get(cube);
        const TextureEntry* z = textures_.Get(depth);
        if (!color || !color->cube || !color->rtvHeap ||
            color->state != TextureState::ColorAttachment ||
            !z || !z->depthStencil || !z->dsvHeap ||
            face >= 6 || mip >= color->mipLevels)
            return FailText("BeginTextureCubeFacePass: face/mip/state/target invalid");
        const auto resource = color->resource->GetDesc();
        const auto zDesc = z->resource->GetDesc();
        const UINT width = static_cast<UINT>(std::max<UINT64>(1, resource.Width >> mip));
        const UINT height = std::max<UINT>(1, resource.Height >> mip);
        if (zDesc.Width != width || zDesc.Height != height ||
            z->state != TextureState::DepthAttachment)
            return FailText("BeginTextureCubeFacePass: depth must match mip extent/state");
        const UINT stride = device_->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        auto rtv = color->rtvHeap->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += (face * color->mipLevels + mip) * stride;
        const auto dsv = z->dsvHeap->GetCPUDescriptorHandleForHeapStart();
        commandList_->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        commandList_->ClearRenderTargetView(rtv, clearColor, 0, nullptr);
        commandList_->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        activeOffscreenTexture_ = cube;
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
        if (src->cube || srcDesc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
            srcDesc.DepthOrArraySize != 1 || srcDesc.MipLevels != 1 ||
            (srcDesc.Format != DXGI_FORMAT_R8G8B8A8_UNORM &&
             srcDesc.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB &&
             srcDesc.Format != DXGI_FORMAT_R16G16B16A16_FLOAT &&
             srcDesc.Format != DXGI_FORMAT_D32_FLOAT &&
             !(src->depthStencil && src->sampled && srcDesc.Format == DXGI_FORMAT_R32_TYPELESS)))
            return FailText("CopyTextureToBuffer: only single-mip RGBA8/RGBA16_Float/D32 supported");
        const std::uint64_t texelBytes =
            srcDesc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT ? 8u : 4u;
        const std::uint64_t tightRowBytes =
            static_cast<std::uint64_t>(srcDesc.Width) * texelBytes;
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
        if(src->depthStencil && srcDesc.Format==DXGI_FORMAT_R32_TYPELESS){
            // Sampleable D32 is backed by an R32 typeless resource.
            // Use the native subresource footprint format for its depth plane.
            D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
            device_->GetCopyableFootprints(&srcDesc,0,1,0,&footprint,nullptr,nullptr,nullptr);
            dstLocation.PlacedFootprint.Footprint.Format=footprint.Footprint.Format;
        }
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

    bool CopyBufferToTexture2DV1(CommandListHandle handle,
                                 BufferHandle upload, std::uint64_t bufferOffset,
                                 std::uint32_t rowPitchBytes,
                                 TextureHandle texture) override {
        return CopyBufferToTexture2DMipV1(
            handle,upload,bufferOffset,rowPitchBytes,texture,0u);
    }

    bool CopyBufferToTexture2DMipV1(CommandListHandle handle,
                                    BufferHandle upload, std::uint64_t bufferOffset,
                                    std::uint32_t rowPitchBytes,
                                    TextureHandle texture, std::uint32_t mip) override {
        if (!ValidCommandList(handle) || renderPassActive_ || offscreenPassActive_)
            return FailText("CopyBufferToTexture2DMipV1: active graphics pass or invalid command");
        const BufferEntry* src = buffers_.Get(upload);
        const TextureEntry* dst = textures_.Get(texture);
        if (!src || !src->resource || src->residency != MemoryResidency::HostVisible ||
            !(src->usage & static_cast<std::uint16_t>(BufferUsage::CopySource)))
            return FailText("CopyBufferToTexture2DMipV1: requires HostVisible CopySource buffer");
        if (!dst || !dst->resource || dst->cube || !dst->copyDestination ||
            dst->state != TextureState::CopyDestination || mip >= dst->mipLevels ||
            (dst->format != DXGI_FORMAT_R8G8B8A8_UNORM &&
             dst->format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB))
            return FailText("CopyBufferToTexture2DMipV1: RGBA8 Texture2D CopyDestination/mip invalid");
        const D3D12_RESOURCE_DESC desc = dst->resource->GetDesc();
        const UINT width = static_cast<UINT>((std::max)(UINT64{1}, desc.Width >> mip));
        const UINT height = (std::max)(UINT{1}, desc.Height >> mip);
        const std::uint64_t tightBytes = static_cast<std::uint64_t>(width) * 4u;
        if ((bufferOffset & 511u) || (rowPitchBytes & 255u) ||
            !rowPitchBytes || rowPitchBytes < tightBytes)
            return FailText("CopyBufferToTexture2DMipV1: invalid 512-byte offset / 256-byte row pitch");
        const std::uint64_t totalBytes = static_cast<std::uint64_t>(rowPitchBytes) * height;
        if (bufferOffset > src->sizeBytes || totalBytes > src->sizeBytes - bufferOffset)
            return FailText("CopyBufferToTexture2DMipV1: source buffer range too small");
        D3D12_TEXTURE_COPY_LOCATION sourceLocation{
            src->resource.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        sourceLocation.PlacedFootprint.Offset = bufferOffset;
        sourceLocation.PlacedFootprint.Footprint.Format = dst->format;
        sourceLocation.PlacedFootprint.Footprint.Width = width;
        sourceLocation.PlacedFootprint.Footprint.Height = height;
        sourceLocation.PlacedFootprint.Footprint.Depth = 1;
        sourceLocation.PlacedFootprint.Footprint.RowPitch = rowPitchBytes;
        D3D12_TEXTURE_COPY_LOCATION destinationLocation{
            dst->resource.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        destinationLocation.SubresourceIndex = mip;
        commandList_->CopyTextureRegion(
            &destinationLocation, 0, 0, 0, &sourceLocation, nullptr);
        return true;
    }

    bool CopyBufferToCubeFaceMipV1(CommandListHandle handle,
                                    BufferHandle upload, std::uint64_t bufferOffset,
                                    std::uint32_t rowPitchBytes, TextureHandle cube,
                                    std::uint32_t face, std::uint32_t mip) override {
        if (!ValidCommandList(handle) || renderPassActive_ || offscreenPassActive_)
            return FailText("CopyBufferToCubeFaceMipV1: active graphics pass or invalid command");
        const BufferEntry* src = buffers_.Get(upload);
        const TextureEntry* dst = textures_.Get(cube);
        if (!src || !src->resource || src->residency != MemoryResidency::HostVisible ||
            !(src->usage & static_cast<std::uint16_t>(BufferUsage::CopySource)))
            return FailText("CopyBufferToCubeFaceMipV1: requires HostVisible CopySource buffer");
        if (!dst || !dst->resource || !dst->cube || !dst->copyDestination ||
            dst->state != TextureState::CopyDestination ||
            !(dst->resource->GetDesc().Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) ||
            face >= 6 || mip >= dst->mipLevels ||
            dst->format != DXGI_FORMAT_R16G16B16A16_FLOAT)
            return FailText("CopyBufferToCubeFaceMipV1: Cube CopyDestination/face/mip/format invalid");
        const D3D12_RESOURCE_DESC desc = dst->resource->GetDesc();
        const UINT width = static_cast<UINT>((std::max)(UINT64{1}, desc.Width >> mip));
        const UINT height = (std::max)(UINT{1}, desc.Height >> mip);
        const std::uint64_t tightBytes = static_cast<std::uint64_t>(width) * 8u;
        if ((bufferOffset & 511u) || (rowPitchBytes & 255u) ||
            rowPitchBytes < tightBytes || !rowPitchBytes)
            return FailText("CopyBufferToCubeFaceMipV1: invalid 512-byte offset / 256-byte row pitch");
        const std::uint64_t totalBytes = static_cast<std::uint64_t>(rowPitchBytes) * height;
        if (bufferOffset > src->sizeBytes || totalBytes > src->sizeBytes - bufferOffset)
            return FailText("CopyBufferToCubeFaceMipV1: source buffer range too small");
        D3D12_TEXTURE_COPY_LOCATION sourceLocation{
            src->resource.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        sourceLocation.PlacedFootprint.Offset = bufferOffset;
        sourceLocation.PlacedFootprint.Footprint.Format = dst->format;
        sourceLocation.PlacedFootprint.Footprint.Width = width;
        sourceLocation.PlacedFootprint.Footprint.Height = height;
        sourceLocation.PlacedFootprint.Footprint.Depth = 1;
        sourceLocation.PlacedFootprint.Footprint.RowPitch = rowPitchBytes;
        D3D12_TEXTURE_COPY_LOCATION destinationLocation{
            dst->resource.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        // D3D12 subresource = mip + arraySlice * mipCount (single plane).
        destinationLocation.SubresourceIndex = mip + face * dst->mipLevels;
        // D3D12 upload-heap buffers remain GENERIC_READ throughout their
        // lifetime: do not issue a forbidden COPY_SOURCE state transition.
        commandList_->CopyTextureRegion(
            &destinationLocation, 0, 0, 0, &sourceLocation, nullptr);
        return true;
    }

    ShaderStartupStatsV1 ShaderStartupStats() const noexcept override {return shaderStartup_;}

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!source || !sourceSize || !entryPoint || !stageTarget)
            return FailHandle("CreateShader: missing source/entry/target");
        ComPtr<ID3DBlob> blob,errors;
        const auto enabled=[](const char* name){
            char value[2]{};
            return GetEnvironmentVariableA(name,value,2)==1&&value[0]=='1';
        };
        const auto ns=[](auto start){
            return std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now()-start).count());
        };
        const builtin_dxbc::Entry* offline=nullptr;
        if(enabled("BLACK_ENGINE_D3D12_OFFLINE_SHADERS")){
            const auto start=std::chrono::steady_clock::now();
            const char* expected=stage==ShaderStage::Vertex?"vs_5_0":stage==ShaderStage::Pixel?"ps_5_0":
                stage==ShaderStage::Compute?"cs_5_0":"";
            if(std::strcmp(stageTarget,expected)==0){
                for(const auto& item:builtin_dxbc::kEntries){
                    if(sourceSize==item.sourceSize&&std::strcmp(entryPoint,item.entry)==0&&
                       std::strcmp(stageTarget,item.target)==0&&std::memcmp(source,item.source,item.sourceSize)==0){
                        offline=&item;break;
                    }
                }
            }
            if(offline){
                static_assert(builtin_dxbc::kCompileFlags==D3DCOMPILE_ENABLE_STRICTNESS);
                const HRESULT alloc=D3DCreateBlob(offline->byteCount,&blob);
                if(SUCCEEDED(alloc)&&blob){
                    std::memcpy(blob->GetBufferPointer(),offline->bytes,offline->byteCount);
                    ++shaderStartup_.offlineShaderHits;
                }else{offline=nullptr;blob.Reset();}
            }
            shaderStartup_.offlineLookupNs+=ns(start);
            if(offline&&!enabled("BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS"))
                return shaders_.Add(ShaderEntry{std::move(blob),stage});
        }
        // Unknown/modified source uses the original compiler. Verification
        // also compares bytecode exactly, not merely displayed pixels.
        ComPtr<ID3DBlob> compiled;
        const auto compileStart=std::chrono::steady_clock::now();
        ++shaderStartup_.onlineCompileCalls;
        HRESULT hr = D3DCompile(source, static_cast<SIZE_T>(sourceSize), "BlackEngine", nullptr, nullptr,
                                entryPoint, stageTarget, D3DCOMPILE_ENABLE_STRICTNESS, 0, &compiled, &errors);
        shaderStartup_.onlineCompileNs+=ns(compileStart);
        if (FAILED(hr)) {
            const char* stageName = stage == ShaderStage::Vertex ? "vertex" :
                                    stage == ShaderStage::Pixel ? "pixel" : "compute";
            std::string message = std::string("Compile ") + stageName +
                                  " shader failed (HRESULT 0x" + Hex(hr) + ")";
            if (errors && errors->GetBufferPointer())
                message += "\n" + std::string(static_cast<const char*>(errors->GetBufferPointer()),
                                              errors->GetBufferSize());
            lastError_ = message;
            return {};
        }
        if(offline){
            if(!compiled||compiled->GetBufferSize()!=blob->GetBufferSize()||
               std::memcmp(compiled->GetBufferPointer(),blob->GetBufferPointer(),blob->GetBufferSize())!=0)
                return FailHandle("Offline DXBC verification mismatch");
            ++shaderStartup_.offlineVerified;
        }else blob=std::move(compiled);
        return shaders_.Add(ShaderEntry{std::move(blob), stage});
    }

    PipelineHandle CreatePipeline(const PipelineDesc& desc) override {
        if(desc.depthEqualV1&&(!desc.depthTest||desc.depthWrite||!desc.renderTargetCount))return FailHandle("CreatePipeline: depth equality requires read-only color pass");
        if (!initialized_) return FailHandle("Device not initialized");
        const ShaderEntry* vertex = shaders_.Get(desc.vertexShader);
        const ShaderEntry* pixel = shaders_.Get(desc.pixelShader);
        const bool depthOnly=desc.renderTargetCount==0;
        const bool depthCutout=desc.depthAlphaTestV1;
        const bool hasPixel=!depthOnly||depthCutout;
        if (!vertex || vertex->stage != ShaderStage::Vertex ||
            (hasPixel&&(!pixel||pixel->stage!=ShaderStage::Pixel)))
            return FailHandle("CreatePipeline: invalid vertex/pixel shader handles or stages");
        if(depthCutout){
            const auto* l=desc.graphicsResourceLayoutV1;
            if(!depthOnly||!desc.normalStreamV1||!desc.texcoordStreamV1||
                !l||!IsGraphicsTextureUniformLayoutV1(*l)||
                l->bindings[0].binding!=3||l->bindings[0].kind!=GraphicsResourceKindV1::SampledTexture2D||
                l->bindings[1].binding!=5||l->bindings[1].kind!=GraphicsResourceKindV1::UniformBuffer)
                return FailHandle("CreatePipeline: depth alpha-test requires D32 UV0 texture3 uniform5 layout");
        }
        if(depthOnly&&(desc.depthFormat!=TextureFormat::Depth32_Float||
            !desc.depthTest||!desc.depthWrite||desc.directionalLightingV1||
            desc.tangentStreamV1||desc.normalMatrixV1||desc.tangentFrameV1||
            desc.materialV1||desc.sampledColorTextureV1||
            (!depthCutout&&(desc.pixelShader||desc.normalStreamV1||desc.texcoordStreamV1||desc.graphicsResourceLayoutV1))||
            desc.blendModeV1!=GraphicsBlendModeV1::Opaque))
            return FailHandle("CreatePipeline: depth-only requires D32 opaque pipeline or explicit cutout ABI");
        if(desc.fillModeV1!=GraphicsFillModeV1::Solid&&desc.fillModeV1!=GraphicsFillModeV1::Wireframe)
            return FailHandle("CreatePipeline: invalid fill mode");
        if ((desc.cullModeV1 != GraphicsCullModeV1::None &&
             desc.cullModeV1 != GraphicsCullModeV1::Back) ||
            (desc.frontFaceV1 != GraphicsFrontFaceV1::Clockwise &&
             desc.frontFaceV1 != GraphicsFrontFaceV1::CounterClockwise) ||
            (desc.blendModeV1 != GraphicsBlendModeV1::Opaque &&
             desc.blendModeV1 != GraphicsBlendModeV1::Alpha) ||
            (desc.colorWriteMaskV1 != 0xFu &&
             desc.colorWriteMaskV1 != 0x7u))
            return FailHandle("CreatePipeline: invalid graphics raster/blend/color-write mode");
        if (desc.sampledColorTextureV1 && desc.graphicsResourceLayoutV1)
            return FailHandle("CreatePipeline: legacy and versioned sampled layouts cannot be combined");
        bool sampledTextureEnabled = desc.sampledColorTextureV1;
        std::uint32_t sampledTextureBinding = 0;
        GraphicsTextureAddressV1 sampledAddressU = GraphicsTextureAddressV1::Clamp;
        GraphicsTextureAddressV1 sampledAddressV = GraphicsTextureAddressV1::Clamp;
        bool sampledCubeEnabled = false;
        bool textureLightLayoutEnabled = false;
        std::uint32_t textureLightBindingCount = 0;
        std::array<GraphicsResourceBindingV1, 16> textureLightBindings{};
        if (const auto* layout = desc.graphicsResourceLayoutV1) {
            if (!ValidateGraphicsResourceLayoutV1(*layout))
                return FailHandle("CreatePipeline: invalid graphics resource layout V1");
            if (layout->bindingCount == 1 &&
                layout->bindings[0].kind == GraphicsResourceKindV1::SampledTexture2D &&
                layout->bindings[0].stage == GraphicsResourceStageV1::Fragment) {
                sampledTextureEnabled = true;
                sampledTextureBinding = layout->bindings[0].binding;
                sampledAddressU = layout->bindings[0].addressU;
                sampledAddressV = layout->bindings[0].addressV;
            } else if (layout->bindingCount == 1 &&
                layout->bindings[0].kind == GraphicsResourceKindV1::SampledTextureCube &&
                layout->bindings[0].stage == GraphicsResourceStageV1::Fragment) {
                sampledTextureEnabled = true;
                sampledCubeEnabled = true;
                sampledTextureBinding = layout->bindings[0].binding;
            } else if (IsGraphicsUniformOnlyLayoutV1(*layout) ||
                       IsGraphicsTextureUniformLayoutV1(*layout) ||
                       IsGraphicsAtmosphereSkyViewLayoutV1(*layout) ||
                       IsGraphicsAtmosphereBackgroundLayoutV1(*layout) ||
                       IsGraphicsAtmosphereAerialLayoutV1(*layout) ||
                       IsGraphicsAtmosphereAerialCachedLayoutV1(*layout) ||
                       IsGraphicsAtmosphereAerialSolarLayoutV1(*layout) ||
                       IsGraphicsAtmosphereAerialSolarGradientLayoutV1(*layout) ||
                       IsGraphicsTextureLightLayoutV1(*layout) ||
                       IsGraphicsWeatherCacheLayoutV1(*layout) ||
                       IsGraphicsEnvironmentMaterialLayoutV1(*layout) ||
                       IsGraphicsPbrMaterialLayoutV1(*layout) ||
                       IsGraphicsNormalMappedPbrLayoutV1(*layout) ||
                       IsGraphicsEmissiveNormalMappedPbrLayoutV1(*layout) ||
                       IsGraphicsSceneLitPbrLayoutV1(*layout) ||
                       IsGraphicsLocalLightLayoutV1(*layout) || IsGraphicsSolarCacheLayoutV1(*layout) || IsGraphicsSolarHistoryLayoutV1(*layout) || IsGraphicsSunShadowLayoutV1(*layout) || IsGraphicsPointShadowLayoutV1(*layout)) {
                textureLightLayoutEnabled = true;
                textureLightBindingCount = layout->bindingCount;
                std::copy_n(layout->bindings, layout->bindingCount,
                            textureLightBindings.begin());
            } else {
                return FailHandle("CreatePipeline: graphics resource layout kind/count unsupported");
            }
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
        normalParameter.Constants.Num32BitValues = desc.tangentFrameV1 ? 24u : 12u;
        normalParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        D3D12_ROOT_PARAMETER materialParameter{};
        materialParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        materialParameter.Constants.ShaderRegister = 3;
        materialParameter.Constants.RegisterSpace = 0;
        materialParameter.Constants.Num32BitValues = 8;
        materialParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        if (desc.materialV1 && (!desc.normalMatrixV1 || !desc.normalStreamV1))
            return FailHandle("CreatePipeline: material V1 requires lit normal stream and normal matrix");
        if (desc.tangentFrameV1 && !desc.tangentStreamV1)
            return FailHandle("CreatePipeline: tangent frame requires tangent stream");
        if (desc.tangentFrameV1 && (desc.normalMatrixV1 || desc.materialV1))
            return FailHandle("CreatePipeline: tangent frame replaces normalMatrixV1/materialV1");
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
        std::array<D3D12_ROOT_PARAMETER, 20> rootParameters{};
        UINT rootCount = 0;
        rootParameters[rootCount++] = rootParameter; // b0 WVP is always present.
        const UINT lightingRootIndex = desc.directionalLightingV1
            ? rootCount : UINT32_MAX;
        if (desc.directionalLightingV1)
            rootParameters[rootCount++] = lightingParameter;
        const bool hasNormalTransform =
            desc.normalMatrixV1 || desc.tangentFrameV1;
        const UINT normalMatrixRootIndex = hasNormalTransform
            ? rootCount : UINT32_MAX;
        if (hasNormalTransform)
            rootParameters[rootCount++] = normalParameter;
        const UINT materialRootIndex = desc.materialV1
            ? rootCount : UINT32_MAX;
        if (desc.materialV1)
            rootParameters[rootCount++] = materialParameter;

        // Descriptor tables follow whichever legacy constant blocks are
        // actually active. Their shader registers remain unchanged.
        const UINT sampledTextureRootIndex = sampledTextureEnabled
            ? rootCount : UINT32_MAX;
        if (sampledTextureEnabled)
            rootParameters[rootCount++] = colorParameter;

        const UINT resourceRootStart = textureLightLayoutEnabled
            ? rootCount : UINT32_MAX;
        std::array<D3D12_DESCRIPTOR_RANGE, 16> multiRanges{};
        std::array<D3D12_STATIC_SAMPLER_DESC, 7> multiSamplers{};
        std::uint32_t multiSamplerCount = 0;
        if (textureLightLayoutEnabled) {
            for (std::uint32_t i = 0; i < textureLightBindingCount; ++i) {
                const auto& binding = textureLightBindings[i];
                D3D12_DESCRIPTOR_RANGE& range = multiRanges[i];
                range.RangeType = binding.kind == GraphicsResourceKindV1::UniformBuffer
                    ? D3D12_DESCRIPTOR_RANGE_TYPE_CBV : D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
                range.NumDescriptors = 1;
                range.BaseShaderRegister = binding.binding;
                range.RegisterSpace = 0;
                // All resources use the same CBV/SRV heap and pixel
                // visibility. Ranges mirror exact snapshot descriptor order.
                range.OffsetInDescriptorsFromTableStart = i;
                if (binding.kind == GraphicsResourceKindV1::SampledTexture2D ||
                    binding.kind == GraphicsResourceKindV1::SampledTextureCube) {
                    auto& s = multiSamplers[multiSamplerCount++];
                    s.Filter = binding.maxAnisotropy>1?D3D12_FILTER_ANISOTROPIC:D3D12_FILTER_MIN_MAG_MIP_LINEAR;
                    s.AddressU = binding.addressU == GraphicsTextureAddressV1::Repeat
                        ? D3D12_TEXTURE_ADDRESS_MODE_WRAP
                        : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
                    s.AddressV = binding.addressV == GraphicsTextureAddressV1::Repeat
                        ? D3D12_TEXTURE_ADDRESS_MODE_WRAP
                        : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
                    s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
                    s.MaxAnisotropy = binding.maxAnisotropy;
                    s.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
                    s.MaxLOD = D3D12_FLOAT32_MAX;
                    s.ShaderRegister = binding.binding;
                    s.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
                }
            }
            D3D12_ROOT_PARAMETER& root = rootParameters[rootCount++];
            root.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
            root.DescriptorTable.NumDescriptorRanges = textureLightBindingCount;
            root.DescriptorTable.pDescriptorRanges = multiRanges.data();
            root.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        }
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampledAddressU == GraphicsTextureAddressV1::Repeat
            ? D3D12_TEXTURE_ADDRESS_MODE_WRAP
            : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressV = sampledAddressV == GraphicsTextureAddressV1::Repeat
            ? D3D12_TEXTURE_ADDRESS_MODE_WRAP
            : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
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
        rootDesc.NumParameters = rootCount;
        rootDesc.pParameters = rootParameters.data();
        rootDesc.NumStaticSamplers = textureLightLayoutEnabled ? multiSamplerCount :
            (sampledTextureEnabled ? 1u : 0u);
        rootDesc.pStaticSamplers = textureLightLayoutEnabled ? multiSamplers.data() :
            (sampledTextureEnabled ? &sampler : nullptr);
        rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> signature;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &errors);
        if (FAILED(hr)) return FailHandle("Serialize root signature", hr);

        PipelineEntry entry;
        entry.directionalLightingV1 = desc.directionalLightingV1;
        entry.normalStreamV1 = desc.normalStreamV1;
        entry.texcoordStreamV1 = desc.texcoordStreamV1;
        entry.tangentStreamV1 = desc.tangentStreamV1;
        entry.normalMatrixV1 = desc.normalMatrixV1;
        entry.tangentFrameV1 = desc.tangentFrameV1;
        entry.materialV1 = desc.materialV1;
        entry.lightingRootIndex = lightingRootIndex;
        entry.normalMatrixRootIndex = normalMatrixRootIndex;
        entry.materialRootIndex = materialRootIndex;
        entry.sampledTextureRootIndex = sampledTextureRootIndex;
        entry.sampledTextureBinding = sampledTextureEnabled ? sampledTextureBinding : UINT32_MAX;
        entry.sampledCube = sampledCubeEnabled;
        entry.textureLightLayoutV1 = textureLightLayoutEnabled;
        entry.resourceRootStart = resourceRootStart;
        entry.resourceBindingCount = textureLightBindingCount;
        entry.resourceBindings = textureLightBindings;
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
        D3D12_INPUT_ELEMENT_DESC texturedInputLayout[8]{};
        std::copy(std::begin(litInputLayout),std::end(litInputLayout),
                  std::begin(texturedInputLayout));
        texturedInputLayout[7] = {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 3, 0,
                                   D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
        D3D12_INPUT_ELEMENT_DESC tangentInputLayout[9]{};
        std::copy(std::begin(texturedInputLayout),std::end(texturedInputLayout),
                  std::begin(tangentInputLayout));
        tangentInputLayout[8] = {"TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 4, 0,
                                  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
        if (desc.texcoordStreamV1 && !desc.normalStreamV1)
            return FailHandle("CreatePipeline: texcoord stream requires normal stream");
        if (desc.tangentStreamV1 &&
            (!desc.normalStreamV1 || !desc.texcoordStreamV1))
            return FailHandle("CreatePipeline: tangent stream requires normal and UV0 streams");
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
        pso.InputLayout = desc.tangentStreamV1
            ? D3D12_INPUT_LAYOUT_DESC{tangentInputLayout,9}
            : (desc.texcoordStreamV1
                ? D3D12_INPUT_LAYOUT_DESC{texturedInputLayout,8}
                : (desc.normalStreamV1
                    ? D3D12_INPUT_LAYOUT_DESC{litInputLayout,7}
                    : D3D12_INPUT_LAYOUT_DESC{inputLayout,static_cast<UINT>(std::size(inputLayout))}));
        pso.pRootSignature = entry.rootSignature.Get();
        pso.VS = {vertex->blob->GetBufferPointer(), vertex->blob->GetBufferSize()};
        if(hasPixel)pso.PS = {pixel->blob->GetBufferPointer(), pixel->blob->GetBufferSize()};
        const bool wireframeDebug = desc.fillModeV1==GraphicsFillModeV1::Wireframe ||
            ::GetEnvironmentVariableA(
                "BLACK_ENGINE_WIREFRAME", nullptr, 0) != 0;
        const D3D12_CULL_MODE cullMode =
            desc.cullModeV1 == GraphicsCullModeV1::Back
                ? D3D12_CULL_MODE_BACK : D3D12_CULL_MODE_NONE;
        const BOOL frontCounterClockwise =
            desc.frontFaceV1 == GraphicsFrontFaceV1::CounterClockwise
                ? TRUE : FALSE;
        pso.RasterizerState = {wireframeDebug ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID, cullMode, frontCounterClockwise, D3D12_DEFAULT_DEPTH_BIAS,
                               D3D12_DEFAULT_DEPTH_BIAS_CLAMP, D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS, TRUE, FALSE,
                               FALSE, 0, D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF};
        pso.BlendState.AlphaToCoverageEnable = FALSE;
        pso.BlendState.IndependentBlendEnable = FALSE;
        D3D12_RENDER_TARGET_BLEND_DESC blend{};
        blend.BlendEnable =
            desc.blendModeV1 == GraphicsBlendModeV1::Alpha ? TRUE : FALSE;
        blend.LogicOpEnable = FALSE;
        blend.SrcBlend = desc.blendModeV1 == GraphicsBlendModeV1::Alpha
            ? D3D12_BLEND_SRC_ALPHA : D3D12_BLEND_ONE;
        blend.DestBlend = desc.blendModeV1 == GraphicsBlendModeV1::Alpha
            ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_ZERO;
        blend.BlendOp = D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha = D3D12_BLEND_ONE;
        blend.DestBlendAlpha = desc.blendModeV1 == GraphicsBlendModeV1::Alpha
            ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_ZERO;
        blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.LogicOp = D3D12_LOGIC_OP_NOOP;
        blend.RenderTargetWriteMask = desc.colorWriteMaskV1;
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
        pso.DepthStencilState.DepthFunc = desc.depthEqualV1 ? D3D12_COMPARISON_FUNC_EQUAL : D3D12_COMPARISON_FUNC_LESS;
        pso.DepthStencilState.StencilEnable = FALSE;
        pso.DSVFormat = ToDxgiFormat(desc.depthFormat);
        pso.NodeMask = 0;
        pso.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
        const std::wstring psoKey = ComputePsoCacheKey(pso, signature.Get());
        if (pipelineLibrary_) {
            const auto start=std::chrono::steady_clock::now();
            hr = pipelineLibrary_->LoadGraphicsPipeline(psoKey.c_str(), &pso, IID_PPV_ARGS(&entry.pipelineState));
            shaderStartup_.graphicsLibraryLookupNs+=std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now()-start).count();
            if(SUCCEEDED(hr))++shaderStartup_.graphicsLibraryHits;
        } else {
            hr = E_FAIL;
        }
        if (FAILED(hr)) {
            const auto start=std::chrono::steady_clock::now();
            ++shaderStartup_.graphicsPsoCreates;
            hr = device_->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&entry.pipelineState));
            shaderStartup_.graphicsPsoCreateNs+=std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now()-start).count();
            if (FAILED(hr)) {FailHandle("CreateGraphicsPipelineState", hr);FlushInfoQueue();return {};}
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
        for(const auto& b:entry.bindings)if(b.sampledTexture2D||b.uniformBuffer)return FailHandle("CreateComputePipeline: compute sampled/uniform binding unsupported");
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
        const auto start=std::chrono::steady_clock::now();
        ++shaderStartup_.computePsoCreates;
        hr = device_->CreateComputePipelineState(&pso, IID_PPV_ARGS(&entry.pipelineState));
        shaderStartup_.computePsoCreateNs+=std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now()-start).count();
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
            // Read-only bindings are root SRVs. Unlike writable root UAVs,
            // they cannot access a resource in UNORDERED_ACCESS state even
            // when its logical state includes read access.
            if (!writable && entry->state != BufferState::StorageRead)
                return FailText("BindStorageBuffer: D3D12 read-only binding requires StorageRead state");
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
            case BufferState::FragmentStorageRead: return D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            case BufferState::StorageRead: return D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
            case BufferState::StorageWrite: case BufferState::StorageReadWrite: return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
            case BufferState::IndirectArgument: return D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
            case BufferState::CopySource: return D3D12_RESOURCE_STATE_COPY_SOURCE;
            case BufferState::CopyDestination: case BufferState::HostRead: return D3D12_RESOURCE_STATE_COPY_DEST;
            }
            return D3D12_RESOURCE_STATE_COMMON;
        };
        // Upload heaps must remain GENERIC_READ, which includes COPY_SOURCE.
        // Track the logical copy state without issuing an illegal native barrier.
        if(entry->residency==MemoryResidency::HostVisible&&after==BufferState::CopySource){
            if(!(entry->usage&static_cast<std::uint16_t>(BufferUsage::CopySource)))
                return FailText("TransitionBuffer: upload heap lacks CopySource usage");
            if (!RememberBufferState(buffer, entry->state)) return false;
            entry->state=after;return true;
        }
        if (!RememberBufferState(buffer, entry->state)) return false;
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
        // The native slab resource is shared by many logical buffers. Native
        // offsets must include their aligned sub-allocation bases, not just
        // the caller's validated offsets within each logical buffer.
        const auto fitsArena = [bytes](const BufferEntry& entry, std::uint64_t logicalOffset) {
            if (entry.arenaSlab < 0) return true;
            return entry.arenaOffset <= kArenaSlabBytes &&
                   logicalOffset <= kArenaSlabBytes - entry.arenaOffset &&
                   bytes <= kArenaSlabBytes - entry.arenaOffset - logicalOffset;
        };
        if (!fitsArena(*src, sourceOffset) || !fitsArena(*dst, destinationOffset))
            return FailText("CopyBuffer: arena native range exceeds backing slab");
        const std::uint64_t nativeSourceOffset =
            (src->arenaSlab >= 0 ? src->arenaOffset : 0u) + sourceOffset;
        const std::uint64_t nativeDestinationOffset =
            (dst->arenaSlab >= 0 ? dst->arenaOffset : 0u) + destinationOffset;
        commandList_->CopyBufferRegion(dst->resource.Get(), nativeDestinationOffset,
                                       src->resource.Get(), nativeSourceOffset, bytes);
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
        if((graphicsTexcoordStreamV1Bound_&&!graphicsTexcoordReady_)||
           (graphicsTangentStreamV1Bound_&&!graphicsTangentReady_))return FailText("DrawIndexedIndirectCount: missing material vertex stream");
        if(graphicsMultiLayoutActive_&&!CommitGraphicsMultiResourceSnapshot())return false;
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
        if((graphicsTexcoordStreamV1Bound_&&!graphicsTexcoordReady_)||
           (graphicsTangentStreamV1Bound_&&!graphicsTangentReady_))return FailText("DrawIndexedIndirect: missing material vertex stream");
        if(graphicsMultiLayoutActive_&&!CommitGraphicsMultiResourceSnapshot())return false;
        commandList_->ExecuteIndirect(drawIndexedSignature_.Get(), count,
                                      entry->resource.Get(), argumentOffset,
                                      nullptr, 0);
        return true;
    }

    using IDevice::Destroy;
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
                slab.ranges.Free(entry.arenaOffset, entry.arenaBytes);
            } else if (entry.resource) {
                RetireResource(entry.resource);
                ReleaseIndependentHeap(entry);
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
        materialSnapshotCache_.Clear();
        char snapshotFlag[2]{};
        const auto snapshotLength=GetEnvironmentVariableA("BLACK_ENGINE_MATERIAL_SNAPSHOT_REUSE",snapshotFlag,2);
        const auto snapshotMode=MaterialSnapshotModeV1(snapshotLength==0?std::string_view{}:
            snapshotLength==1?std::string_view(snapshotFlag,1):std::string_view("invalid"));
        materialSnapshotReuse_=snapshotMode!=0;
        materialSnapshotMulti_=snapshotMode==2;
        if (!initialized_) return FailHandle("Device not initialized");
        if (encoderRecoveryRequired_) return FailHandle("BeginCommandList: backend recovery required");
        if (commandListOpen_ || closedUnsubmitted_)
            return FailHandle("BeginCommandList: encoder open or closed-unsubmitted");
        // Wait for this ring slot's previous submission before resetting its
        // allocator. The allocator ring is independent from the swapchain and
        // sized for the renderer's current three-submission frame.
        if (CompletedValue() < frameFenceValues_[allocatorFrame_]) {
            const auto waitStart = SyncProfileEnabled()
                ? std::chrono::steady_clock::now()
                : std::chrono::steady_clock::time_point{};
            const bool waited = WaitForValue(frameFenceValues_[allocatorFrame_]);
            if (SyncProfileEnabled()) {
                syncAllocatorWaitNanoseconds_ += static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now() - waitStart).count());
                ++syncAllocatorWaitCount_;
            }
            if (!waited) return {};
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
        commandListOpen_ = true;
        if (++commandGeneration_ == 0) ++commandGeneration_;
        recordedTextureStates_.clear();
        recordedBufferStates_.clear();
        RecordPendingCopies();
        graphicsLightingV1Bound_ = false;
        graphicsNormalStreamV1Bound_ = false;
        graphicsNormalMatrixV1Bound_ = false;
        graphicsMaterialV1Bound_ = false;
        graphicsLightingRootIndex_ = UINT32_MAX;
        graphicsNormalMatrixRootIndex_ = UINT32_MAX;
        graphicsMaterialRootIndex_ = UINT32_MAX;
        graphicsSampledTextureRootIndex_ = UINT32_MAX;
        graphicsSampledTextureBinding_ = UINT32_MAX;
        graphicsSampledCube_ = false;
        graphicsMultiLayoutActive_ = false;
        graphicsMultiTextures_ = {};
        graphicsMultiUniforms_ = {};
        // The ring-slot fence above proves all earlier recorded draws using
        // these descriptor pages have completed; only now may slots recycle.
        auto& sampledPages = graphicsSampledDescriptorPages_[allocatorFrame_];
        for (auto& page : sampledPages) page.used = 0;
        graphicsSampledPageCursor_[allocatorFrame_] = 0;
        graphicsActiveSampledDescriptorHeap_ = nullptr;
        renderPassActive_ = false;
        activeComputePipeline_ = {};
        return CommandListHandle(Handle{1, commandGeneration_});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        if (!ValidCommandList(handle) || !clearColor)
            return FailText("BeginRenderPass: invalid command list or clear color");
        SwapChainEntry* swap = swapChains_.Get(target);
        const TextureEntry* depthEntry = textures_.Get(depth);
        if (!swap || !depthEntry || !depthEntry->depthStencil || !depthEntry->dsvHeap)
            return FailText("BeginRenderPass: invalid swap chain or depth target");
        if (depthEntry->state != TextureState::Undefined &&
            depthEntry->state != TextureState::DepthAttachment)
            return FailText("BeginRenderPass: depth target must be in DepthAttachment state");
        if (depthEntry->state == TextureState::Undefined) {
            D3D12_RESOURCE_BARRIER depthBarrier{};
            depthBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            depthBarrier.Transition.pResource = depthEntry->resource.Get();
            depthBarrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            depthBarrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
            depthBarrier.Transition.StateAfter = D3D12_RESOURCE_STATE_DEPTH_WRITE;
            if (!RememberTextureState(depth, depthEntry->state)) return false;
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
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = depthEntry->dsvHeap->GetCPUDescriptorHandleForHeapStart();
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
        materialCurrentPipeline_=pipelineHandle;
        commandList_->SetGraphicsRootSignature(entry->rootSignature.Get());
        graphicsLightingV1Bound_ = entry->directionalLightingV1;
        graphicsNormalStreamV1Bound_ = entry->normalStreamV1;
        graphicsTexcoordStreamV1Bound_ = entry->texcoordStreamV1;
        graphicsTangentStreamV1Bound_ = entry->tangentStreamV1;
        graphicsTexcoordReady_ = false;
        graphicsTangentReady_ = false;
        graphicsNormalMatrixV1Bound_ = entry->normalMatrixV1;
        graphicsTangentFrameV1Bound_ = entry->tangentFrameV1;
        graphicsMaterialV1Bound_ = entry->materialV1;
        graphicsLightingRootIndex_ = entry->lightingRootIndex;
        graphicsNormalMatrixRootIndex_ = entry->normalMatrixRootIndex;
        graphicsMaterialRootIndex_ = entry->materialRootIndex;
        graphicsSampledTextureRootIndex_ = entry->sampledTextureRootIndex;
        graphicsSampledTextureBinding_ = entry->sampledTextureBinding;
        graphicsSampledCube_ = entry->sampledCube;
        graphicsMultiLayoutActive_ = entry->textureLightLayoutV1;
        graphicsMultiRootStart_ = entry->resourceRootStart;
        graphicsMultiBindingCount_ = entry->resourceBindingCount;
        graphicsMultiBindings_ = entry->resourceBindings;
        graphicsMultiTextures_ = {};
        graphicsMultiUniforms_ = {};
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
            !graphicsLightingV1Bound_ || graphicsLightingRootIndex_ == UINT32_MAX ||
            !data || byteSize != 64) {
            lastError_ = "SetDirectionalLightingV1: requires active lit graphics pass and 64 bytes";
            return false;
        }
        commandList_->SetGraphicsRoot32BitConstants(
            graphicsLightingRootIndex_, 16, data, 0);
        return true;
    }

    void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer, std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || !stride) { lastError_ = "BindVertexBuffer: invalid buffer or stride"; return; }
        const D3D12_VERTEX_BUFFER_VIEW view{entry->gpuAddress, static_cast<UINT>(entry->sizeBytes), stride};
        commandList_->IASetVertexBuffers(0, 1, &view);
    }

    bool SupportsVertexIndexBufferRangesV1() const noexcept override {return true;}
    bool BindVertexBufferRangeV1(CommandListHandle handle,BufferHandle buffer,std::uint64_t offset,
                                 std::uint64_t bytes,std::uint32_t stride) override {
        const auto* entry=buffers_.Get(buffer);
        if(!ValidCommandList(handle)||!entry||!stride||!bytes||bytes%stride||(offset&3u)||
           !(entry->usage&static_cast<std::uint16_t>(BufferUsage::Vertex))||
           offset>entry->sizeBytes||bytes>entry->sizeBytes-offset||bytes>UINT32_MAX)
            return FailText("BindVertexBufferRangeV1: invalid range or usage");
        const D3D12_VERTEX_BUFFER_VIEW view{entry->gpuAddress+offset,static_cast<UINT>(bytes),stride};
        commandList_->IASetVertexBuffers(0,1,&view);return true;
    }
    bool BindIndexBufferRangeV1(CommandListHandle handle,BufferHandle buffer,std::uint64_t offset,std::uint64_t bytes) override {
        const auto* entry=buffers_.Get(buffer);
        if(!ValidCommandList(handle)||!entry||!bytes||(offset&3u)||(bytes&3u)||
           !(entry->usage&static_cast<std::uint16_t>(BufferUsage::Index))||
           offset>entry->sizeBytes||bytes>entry->sizeBytes-offset||bytes>UINT32_MAX)
            return FailText("BindIndexBufferRangeV1: invalid range or usage");
        const D3D12_INDEX_BUFFER_VIEW view{entry->gpuAddress+offset,static_cast<UINT>(bytes),DXGI_FORMAT_R32_UINT};
        commandList_->IASetIndexBuffer(&view);return true;
    }
    bool SetNormalMatrixV1(CommandListHandle handle, const void* data,
                           std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsNormalMatrixV1Bound_ || graphicsTangentFrameV1Bound_ ||
            graphicsNormalMatrixRootIndex_ == UINT32_MAX ||
            !data || byteSize != 48) {
            lastError_ = "SetNormalMatrixV1: requires 48-byte normal-only pipeline";
            return false;
        }
        commandList_->SetGraphicsRoot32BitConstants(
            graphicsNormalMatrixRootIndex_, 12, data, 0);
        return true;
    }

    bool SetTangentFrameV1(CommandListHandle handle, const void* data,
                           std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsTangentFrameV1Bound_ ||
            graphicsNormalMatrixRootIndex_ == UINT32_MAX ||
            !data || byteSize != 96) {
            lastError_ = "SetTangentFrameV1: requires 96-byte tangent-frame pipeline";
            return false;
        }
        commandList_->SetGraphicsRoot32BitConstants(
            graphicsNormalMatrixRootIndex_, 24, data, 0);
        return true;
    }

    bool SetMaterialV1(CommandListHandle handle, const void* data,
                       std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsMaterialV1Bound_ || graphicsMaterialRootIndex_ == UINT32_MAX ||
            !data || byteSize != 32) {
            lastError_ = "SetMaterialV1: requires opt-in graphics pipeline and 32 bytes";
            return false;
        }
        commandList_->SetGraphicsRoot32BitConstants(
            graphicsMaterialRootIndex_, 8, data, 0);
        return true;
    }

    bool BindSampledColorTextureV1(CommandListHandle handle, TextureHandle texture) override {
        return BindGraphicsTexture2DV1(handle, 0, texture);
    }

    bool BindGraphicsTexture2DV1(CommandListHandle handle, std::uint32_t binding,
                                 TextureHandle texture) override {
        if (graphicsMultiLayoutActive_) {
            if (!ValidCommandList(handle) || !renderPassActive_)
                return FailText("BindGraphicsTexture2DV1: active multi-resource pass required");
            const TextureEntry* entry = textures_.Get(texture);
            if (!entry || !entry->sampled || !entry->resource ||
                entry->cube || entry->state != TextureState::ShaderRead)
                return FailText("BindGraphicsTexture2DV1: invalid multi-resource sampled texture");
            unsigned textureSlot = 0;
            for (std::uint32_t bindingIndex=0;
                 bindingIndex<graphicsMultiBindingCount_;++bindingIndex) {
                const auto& b=graphicsMultiBindings_[bindingIndex];
                if (b.kind == GraphicsResourceKindV1::SampledTexture2D ||
                    b.kind == GraphicsResourceKindV1::SampledTextureCube) {
                    if (b.kind == GraphicsResourceKindV1::SampledTexture2D &&
                        b.binding == binding) {
                        graphicsMultiTextures_[textureSlot] = texture;
                        return true;
                    }
                    ++textureSlot;
                }
            }
            return FailText("BindGraphicsTexture2DV1: binding not declared as sampled Texture2D");
        }
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            graphicsSampledCube_ || graphicsSampledTextureRootIndex_ == UINT32_MAX ||
            graphicsSampledTextureBinding_ != binding)
            return FailText("BindSampledColorTextureV1: sampled pipeline not bound in graphics pass");
        const TextureEntry* entry = textures_.Get(texture);
        if (!entry || !entry->sampled || !entry->resource ||
            entry->cube || entry->state != TextureState::ShaderRead)
            return FailText("BindSampledColorTextureV1: texture requires Sampled usage and ShaderRead state");
        D3D12_CPU_DESCRIPTOR_HANDLE cpu{};
        D3D12_GPU_DESCRIPTOR_HANDLE gpu{};
        ID3D12DescriptorHeap* heap = nullptr;
        if (!AllocateGraphicsSampledDescriptor(cpu, gpu, heap)) return false;
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = entry->format;
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.Texture2D.MipLevels = entry->mipLevels;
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

    bool BindGraphicsCubeV1(CommandListHandle handle, std::uint32_t binding,
                             TextureHandle texture) override {
        if (graphicsMultiLayoutActive_) {
            if (!ValidCommandList(handle) || !renderPassActive_)
                return FailText("BindGraphicsCubeV1: active multi-resource pass required");
            const TextureEntry* entry = textures_.Get(texture);
            if (!entry || !entry->cube || !entry->sampled || !entry->resource ||
                entry->depthStencil || entry->state != TextureState::ShaderRead)
                return FailText("BindGraphicsCubeV1: requires ShaderRead sampled Cube");
            std::uint32_t textureSlot = 0;
            for (std::uint32_t bindingIndex=0;
                 bindingIndex<graphicsMultiBindingCount_;++bindingIndex) {
                const auto& b=graphicsMultiBindings_[bindingIndex];
                if (b.kind == GraphicsResourceKindV1::SampledTexture2D ||
                    b.kind == GraphicsResourceKindV1::SampledTextureCube) {
                    if (b.kind == GraphicsResourceKindV1::SampledTextureCube &&
                        b.binding == binding) {
                        graphicsMultiTextures_[textureSlot] = texture;
                        return true;
                    }
                    ++textureSlot;
                }
            }
            return FailText("BindGraphicsCubeV1: Cube slot not declared");
        }
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsSampledCube_ || graphicsMultiLayoutActive_ ||
            graphicsSampledTextureRootIndex_ == UINT32_MAX ||
            graphicsSampledTextureBinding_ != binding)
            return FailText("BindGraphicsCubeV1: cube layout/binding not declared");
        const TextureEntry* entry = textures_.Get(texture);
        if (!entry || !entry->cube || !entry->sampled || !entry->resource ||
            entry->state != TextureState::ShaderRead)
            return FailText("BindGraphicsCubeV1: requires ShaderRead sampled cubemap");
        D3D12_CPU_DESCRIPTOR_HANDLE cpu{};
        D3D12_GPU_DESCRIPTOR_HANDLE gpu{};
        ID3D12DescriptorHeap* heap = nullptr;
        if (!AllocateGraphicsSampledDescriptor(cpu, gpu, heap)) return false;
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = entry->format;
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.TextureCube.MipLevels = entry->mipLevels;
        device_->CreateShaderResourceView(entry->resource.Get(), &srv, cpu);
        if (graphicsActiveSampledDescriptorHeap_ != heap) {
            ID3D12DescriptorHeap* heaps[] = {heap};
            commandList_->SetDescriptorHeaps(1, heaps);
            graphicsActiveSampledDescriptorHeap_ = heap;
        }
        commandList_->SetGraphicsRootDescriptorTable(graphicsSampledTextureRootIndex_, gpu);
        return true;
    }

    bool BindGraphicsStorageBufferV1(CommandListHandle handle,std::uint32_t binding,BufferHandle buffer) override {
        if(!ValidCommandList(handle)||!renderPassActive_||!graphicsMultiLayoutActive_)return FailText("GraphicsStorage: active pass required");
        const auto* e=buffers_.Get(buffer);
        const auto usage=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(BufferUsage::Storage);
        if(!e||!(e->usage&usage)||e->residency!=MemoryResidency::DeviceLocal||
            e->state!=BufferState::FragmentStorageRead||!e->sizeBytes||(e->sizeBytes&3u)||e->sizeBytes>64u*1024u*1024u)
            return FailText("GraphicsStorage: invalid whole-buffer fragment SRV");
        for(unsigned i=0;i<graphicsMultiBindingCount_;++i){
            const auto& b=graphicsMultiBindings_[i];
            if(b.kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer&&b.binding==binding){
                graphicsMultiUniforms_[binding]=buffer;return true;
            }
        }
        return FailText("GraphicsStorage: undeclared slot");
    }

    bool BindGraphicsUniformBufferV1(CommandListHandle handle, std::uint32_t binding,
                                    BufferHandle buffer) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsMultiLayoutActive_)
            return FailText("BindGraphicsUniformBufferV1: active multi-resource pass required");
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry || !(entry->usage & static_cast<std::uint16_t>(BufferUsage::Uniform)) ||
            entry->residency != MemoryResidency::HostVisible ||
            entry->sizeBytes < 256 || entry->sizeBytes>16384 ||
            (entry->sizeBytes & 255u) || (entry->gpuAddress & 255u))
            return FailText("BindGraphicsUniformBufferV1: requires 256-aligned HostVisible uniform size in [256,16384]");
        for (std::uint32_t bindingIndex=0;
             bindingIndex<graphicsMultiBindingCount_;++bindingIndex) {
            const auto& b=graphicsMultiBindings_[bindingIndex];
            if (b.binding == binding &&
                b.kind == GraphicsResourceKindV1::UniformBuffer) {
                graphicsMultiUniforms_[binding] = buffer;
                return true;
            }
        }
        return FailText("BindGraphicsUniformBufferV1: binding not declared as UniformBuffer");
    }

    bool SupportsMaterialVertexBufferRangesV1() const noexcept override {return true;}
    bool BindMaterialSidecarRange(CommandListHandle handle,BufferHandle buffer,
        std::uint64_t offset,std::uint64_t bytes,std::uint32_t stride,
        std::uint32_t slot,std::uint32_t expected,bool declared) {
        const auto* entry=buffers_.Get(buffer);
        if(!ValidCommandList(handle)||!renderPassActive_||!declared||stride!=expected||
           !entry||!bytes||bytes%stride||(offset&3u)||
           !(entry->usage&static_cast<std::uint16_t>(BufferUsage::Vertex))||
           offset>entry->sizeBytes||bytes>entry->sizeBytes-offset||bytes>UINT32_MAX)
            return FailText("BindMaterialSidecarRange: invalid material stream range");
        const D3D12_VERTEX_BUFFER_VIEW view{entry->gpuAddress+offset,static_cast<UINT>(bytes),stride};
        commandList_->IASetVertexBuffers(slot,1,&view);
        return true;
    }
    bool BindNormalBufferRangeV1(CommandListHandle h,BufferHandle b,std::uint64_t o,std::uint64_t n,std::uint32_t s) override {
        return BindMaterialSidecarRange(h,b,o,n,s,2u,12u,graphicsNormalStreamV1Bound_);
    }
    bool BindTexcoordBufferRangeV1(CommandListHandle h,BufferHandle b,std::uint64_t o,std::uint64_t n,std::uint32_t s) override {
        if(!BindMaterialSidecarRange(h,b,o,n,s,3u,8u,graphicsTexcoordStreamV1Bound_))return false;
        graphicsTexcoordReady_=true;return true;
    }
    bool BindTangentBufferRangeV1(CommandListHandle h,BufferHandle b,std::uint64_t o,std::uint64_t n,std::uint32_t s) override {
        if(!BindMaterialSidecarRange(h,b,o,n,s,4u,16u,graphicsTangentStreamV1Bound_))return false;
        graphicsTangentReady_=true;return true;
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

    bool BindTexcoordBufferV1(CommandListHandle handle, BufferHandle buffer,
                              std::uint32_t stride) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsTexcoordStreamV1Bound_ || stride != 8)
            return FailText("BindTexcoordBufferV1: requires UV0 pipeline and float2 stride 8");
        const BufferEntry* entry=buffers_.Get(buffer);
        if (!entry || entry->sizeBytes<8 ||
            (entry->usage & static_cast<std::uint16_t>(BufferUsage::Vertex))==0)
            return FailText("BindTexcoordBufferV1: invalid vertex UV0 buffer");
        const D3D12_VERTEX_BUFFER_VIEW view{
            entry->gpuAddress,static_cast<UINT>(entry->sizeBytes),stride};
        commandList_->IASetVertexBuffers(3,1,&view);
        graphicsTexcoordReady_ = true;
        return true;
    }

    bool BindTangentBufferV1(CommandListHandle handle, BufferHandle buffer,
                             std::uint32_t stride) override {
        if (!ValidCommandList(handle) || !renderPassActive_ ||
            !graphicsTangentStreamV1Bound_ || stride != 16)
            return FailText(
                "BindTangentBufferV1: requires tangent pipeline and float4 stride 16");
        const BufferEntry* entry=buffers_.Get(buffer);
        if (!entry || entry->sizeBytes<16 ||
            (entry->usage & static_cast<std::uint16_t>(BufferUsage::Vertex))==0)
            return FailText("BindTangentBufferV1: invalid vertex tangent buffer");
        const D3D12_VERTEX_BUFFER_VIEW view{
            entry->gpuAddress,static_cast<UINT>(entry->sizeBytes),stride};
        commandList_->IASetVertexBuffers(4,1,&view);
        graphicsTangentReady_ = true;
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

    bool DrawIndexedRangeV1(CommandListHandle handle,BufferHandle buffer,
                            std::uint32_t first,std::uint32_t count) override {
        if(!ValidCommandList(handle)||!commandListOpen_||!renderPassActive_||
           !count||first%3||count%3)return FailText("DrawIndexedRangeV1: invalid pass or triangle range");
        const auto* entry=buffers_.Get(buffer);
        if(!entry||!(entry->usage&static_cast<std::uint16_t>(BufferUsage::Index))||
           entry->sizeBytes>UINT32_MAX||std::uint64_t(first)+count>entry->sizeBytes/4)
            return FailText("DrawIndexedRangeV1: invalid index buffer/range");
        if((graphicsTexcoordStreamV1Bound_&&!graphicsTexcoordReady_)||
           (graphicsTangentStreamV1Bound_&&!graphicsTangentReady_))return FailText("DrawIndexedRangeV1: missing vertex stream");
        if(graphicsMultiLayoutActive_&&!CommitGraphicsMultiResourceSnapshot())return false;
        BindIndexBuffer(handle,buffer);
        commandList_->DrawIndexedInstanced(count,1,first,0,0);return true;
    }

    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        if (!ValidCommandList(handle)) return;
        if (graphicsTexcoordStreamV1Bound_ && !graphicsTexcoordReady_) {
            FailText("DrawIndexed: UV0 vertex stream required before draw");
            return;
        }
        if (graphicsTangentStreamV1Bound_ && !graphicsTangentReady_) {
            FailText("DrawIndexed: tangent vertex stream required before draw");
            return;
        }
        if (graphicsMultiLayoutActive_ && !CommitGraphicsMultiResourceSnapshot()) return;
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
        if (graphicsMultiLayoutActive_ && !CommitGraphicsMultiResourceSnapshot()) return;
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
        if (renderPassActive_ || offscreenPassActive_) {
            lastError_ = "EndCommandList: render pass still active"; return;
        }
        if (FAILED(commandList_->Close())) {
            lastError_ = "Close command list failed; recovery required";
            commandListOpen_ = false;
            encoderRecoveryRequired_ = true;
            return;
        }
        commandListOpen_ = false;
        closedUnsubmitted_ = true;
    }

    bool AbortCommandList(CommandListHandle handle) override {
        if (!CurrentCommandList(handle) || (!commandListOpen_ && !closedUnsubmitted_))
            return FailText("AbortCommandList: no matching unsubmitted encoder");
        if (commandListOpen_ && FAILED(commandList_->Close())) {
            commandListOpen_ = false;
            encoderRecoveryRequired_ = true;
            return FailText("AbortCommandList: native close failed; recovery required");
        }
        commandListOpen_ = false;
        closedUnsubmitted_ = false;
        try {
            // Reserve both before transferring ownership. Recorded copies
            // precede updates queued during recording; none were executed.
            recordedCopies_.reserve(recordedCopies_.size() + pendingCopies_.size());
            recordedOverflowUploads_.reserve(recordedOverflowUploads_.size() +
                                             pendingOverflowUploads_.size());
            recordedCopies_.insert(recordedCopies_.end(), pendingCopies_.begin(), pendingCopies_.end());
            pendingCopies_.swap(recordedCopies_);
            recordedCopies_.clear();
            recordedOverflowUploads_.insert(recordedOverflowUploads_.end(),
                std::make_move_iterator(pendingOverflowUploads_.begin()),
                std::make_move_iterator(pendingOverflowUploads_.end()));
            pendingOverflowUploads_.swap(recordedOverflowUploads_);
            recordedOverflowUploads_.clear();
        } catch (...) {
            encoderRecoveryRequired_ = true;
            return FailText("AbortCommandList: upload rollback failed; recovery required");
        }
        for (auto& span : stagingSpans_) span.recorded = false;
        for (auto it = recordedTextureStates_.rbegin(); it != recordedTextureStates_.rend(); ++it)
            if (auto* entry = textures_.Get(it->first)) entry->state = it->second;
        for (auto it = recordedBufferStates_.rbegin(); it != recordedBufferStates_.rend(); ++it)
            if (auto* entry = buffers_.Get(it->first)) entry->state = it->second;
        recordedTextureStates_.clear();
        recordedBufferStates_.clear();
        pendingBufferWrites_.clear();
        timestampRecorded_[timestampSlot_].fill(false);
        timestampRecording_[timestampSlot_].fill(false);
        renderPassActive_ = false;
        offscreenPassActive_ = false;
        activeOffscreenTexture_ = {};
        activeComputePipeline_ = {};
        materialSnapshotCache_.Clear();
        graphicsActiveSampledDescriptorHeap_ = nullptr;
        return true;
    }

    // --- IDevice: submission & synchronization -------------------------------
    std::uint64_t Submit(CommandListHandle handle) override {
        if (!CurrentCommandList(handle) || !closedUnsubmitted_ || commandListOpen_) {
            lastError_ = "Submit: no matching closed-unsubmitted command list";
            return 0;
        }
        closedUnsubmitted_ = false; // never resubmit even if signaling fails
        ID3D12CommandList* lists[] = {commandList_.Get()};
        const auto executeStart = SyncProfileEnabled()
            ? std::chrono::steady_clock::now()
            : std::chrono::steady_clock::time_point{};
        queue_->ExecuteCommandLists(1, lists);
        if (SyncProfileEnabled())
            syncExecuteNanoseconds_ += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - executeStart).count());
        const std::uint64_t submittedFence = fenceValue_ + 1;
        const auto signalStart = SyncProfileEnabled()
            ? std::chrono::steady_clock::now()
            : std::chrono::steady_clock::time_point{};
        if (FAILED(queue_->Signal(fence_.Get(), submittedFence))) {
            encoderRecoveryRequired_ = true;
            lastError_ = "Signal frame fence failed after execute; recovery required";
            return 0;
        }
        if (SyncProfileEnabled()) {
            syncSignalNanoseconds_ += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - signalStart).count());
            RecordSyncFenceSubmission(submittedFence);
        }
        fenceValue_ = submittedFence;
        // Only publish the serial and tag reusable/retired ranges after the
        // native queue signal succeeds. A failed signal must never become a
        // known-but-unsignaled value that a future host wait could hang on.
        for (StagingSpan& span : stagingSpans_) {
            if (span.recorded && !span.fence) span.fence = submittedFence;
            span.recorded = false;
        }
        for (auto& slab : recordedOverflowUploads_) {
            if (slab.resource && slab.mapped) slab.resource->Unmap(0, nullptr);
            slab.mapped = nullptr;
            if (slab.resource) retired_.Retire(ComPtr<ID3D12DeviceChild>(slab.resource.Get()));
        }
        recordedOverflowUploads_.clear();
        recordedCopies_.clear();
        recordedTextureStates_.clear();
        recordedBufferStates_.clear();
        // A later queued copy may still reference an otherwise retired
        // destination. Conservatively hold pending ranges/resources until
        // the next successful submission drains that queue.
        if (pendingCopies_.empty()) {
            for (ArenaSlab& slab : arenaSlabs_)
                slab.ranges.TagPending(submittedFence);
            retired_.TagPendingWith(submittedFence);
            retiredPlacedHeaps_.TagPendingWith(submittedFence);
        }
        frameFenceValues_[allocatorFrame_] = submittedFence;
        for (BufferHandle written : pendingBufferWrites_)
            if (BufferEntry* buffer = buffers_.Get(written)) buffer->lastWriteFence = submittedFence;
        pendingBufferWrites_.clear();
        const bool hasTimestamps = std::any_of(
            timestampRecorded_[allocatorFrame_].begin(),
            timestampRecorded_[allocatorFrame_].end(), [](bool recorded) { return recorded; });
        if (hasTimestamps) gpuTimestampFenceValues_[allocatorFrame_] = submittedFence;
        const auto retirementCompleted=CompletedValue();
        retired_.Sweep(retirementCompleted);
        retiredPlacedHeaps_.Sweep(retirementCompleted);
        allocatorFrame_ = (allocatorFrame_ + 1) % kCommandAllocatorCount;
        return submittedFence;
    }

    std::uint64_t Signal() override {
        if (encoderRecoveryRequired_ || !queue_ || !fence_) {
            lastError_ = "Signal: device recovery required or queue unavailable";
            return 0;
        }
        const std::uint64_t value = fenceValue_ + 1;
        const auto signalStart = SyncProfileEnabled()
            ? std::chrono::steady_clock::now()
            : std::chrono::steady_clock::time_point{};
        if (FAILED(queue_->Signal(fence_.Get(), value))) {
            encoderRecoveryRequired_ = true;
            lastError_ = "Signal failed; recovery required";
            return 0;
        }
        if (SyncProfileEnabled()) {
            syncSignalNanoseconds_ += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - signalStart).count());
            RecordSyncFenceSubmission(value);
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
        const auto waitStart = SyncProfileEnabled()
            ? std::chrono::steady_clock::now()
            : std::chrono::steady_clock::time_point{};
        const auto finishProfiledWait = [this, fenceValue, waitStart](bool result) {
            if (SyncProfileEnabled()) {
                const auto observed = std::chrono::steady_clock::now();
                syncFenceWaitNanoseconds_ += static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::nanoseconds>(
                        observed - waitStart).count());
                ++syncFenceWaitCount_;
                const auto slot = static_cast<std::size_t>(fenceValue % syncFenceSubmitTimes_.size());
                if (result && syncFenceSubmitValues_[slot] == fenceValue) {
                    const auto age = static_cast<std::uint64_t>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(
                            observed - syncFenceSubmitTimes_[slot]).count());
                    syncFenceCompletionObservedAgeNanoseconds_ += age;
                    syncFenceCompletionObservedAgeMaxNanoseconds_ =
                        (std::max)(syncFenceCompletionObservedAgeMaxNanoseconds_, age);
                    ++syncFenceCompletionObservedAgeCount_;
                }
            }
            return result;
        };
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
            encoderRecoveryRequired_ = true;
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
        const auto timedOut = [this]() {
            lastError_ = "WaitForValue: GPU fence timeout; completion not proven";
            return false;
        };
        char timeoutTest[2]{};
        if (!injectedWaitTimeoutConsumed_ &&
            GetEnvironmentVariableA("BLACK_ENGINE_TEST_GPU_WAIT_TIMEOUT_ONCE", timeoutTest, 2) == 1 &&
            timeoutTest[0] == '1') {
            injectedWaitTimeoutConsumed_ = true;
            return finishProfiledWait(timedOut());
        }
        std::uint64_t completed = fence_->GetCompletedValue();
        if (completed == UINT64_MAX) return finishProfiledWait(checkDeviceRemoved());
        if (completed >= fenceValue) return finishProfiledWait(finishCompletedWait());
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        HANDLE waitEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!waitEvent) {
            lastError_ = "WaitForValue: CreateEvent failed (error " +
                         std::to_string(GetLastError()) + ")";
            return finishProfiledWait(false);
        }
        const HRESULT eventStatus = fence_->SetEventOnCompletion(fenceValue, waitEvent);
        if (FAILED(eventStatus)) {
            CloseHandle(waitEvent);
            completed = fence_->GetCompletedValue();
            if (completed == UINT64_MAX) return finishProfiledWait(checkDeviceRemoved());
            lastError_ = "WaitForValue: SetEventOnCompletion failed (HRESULT 0x" +
                         Hex(eventStatus) + ")";
            return finishProfiledWait(false);
        }
        const auto remaining = deadline - std::chrono::steady_clock::now();
        const DWORD timeoutMs = remaining <= std::chrono::steady_clock::duration::zero()
            ? 0u
            : static_cast<DWORD>(
                  std::chrono::ceil<std::chrono::milliseconds>(remaining).count());
        const DWORD waitResult = WaitForSingleObject(waitEvent, timeoutMs);
        const DWORD waitError = waitResult == WAIT_FAILED ? GetLastError() : ERROR_SUCCESS;
        CloseHandle(waitEvent);
        completed = fence_->GetCompletedValue();
        if (completed == UINT64_MAX) return finishProfiledWait(checkDeviceRemoved());
        if (completed >= fenceValue) return finishProfiledWait(finishCompletedWait());
        if (waitResult == WAIT_TIMEOUT) return finishProfiledWait(timedOut());
        lastError_ = "WaitForValue: fence event signaled before completion or wait failed (error " +
                     std::to_string(waitError) + ")";
        return finishProfiledWait(false);
    }

    // Verification readback (v1.4): records PRESENT -> COPY_SOURCE ->
    // CopyTextureRegion -> PRESENT on the shared command list using the next
    // frame allocator's fence discipline (same wait pattern as
    // BeginCommandList), then maps the READBACK texture with row-pitch
    // handling. Called after Submit's fence completes and before Present.
    bool ReadSwapChainPixels(SwapChainHandle handle, std::uint32_t x, std::uint32_t y,
                             std::uint32_t width, std::uint32_t height,
                             std::vector<std::uint8_t>& outRgba) override {
        if (commandListOpen_ || closedUnsubmitted_ || encoderRecoveryRequired_)
            return FailText("ReadSwapChainPixels: encoder not ready");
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
        const auto executeStart = SyncProfileEnabled()
            ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        queue_->ExecuteCommandLists(1, lists);
        if (SyncProfileEnabled())
            syncExecuteNanoseconds_ += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - executeStart).count());
        const std::uint64_t readbackFence = fenceValue_ + 1;
        const auto signalStart = SyncProfileEnabled()
            ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        if (FAILED(queue_->Signal(fence_.Get(), readbackFence))) {
            encoderRecoveryRequired_ = true;
            uncertainReadback_ = std::move(readback);
            return FailText("Signal readback fence failed after execute; recovery required");
        }
        if (SyncProfileEnabled()) {
            syncSignalNanoseconds_ += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - signalStart).count());
            RecordSyncFenceSubmission(readbackFence);
        }
        fenceValue_ = readbackFence;
        frameFenceValues_[allocatorFrame_] = readbackFence;
        if (CompletedValue() < readbackFence && !WaitForValue(readbackFence)) {
            encoderRecoveryRequired_ = true;
            uncertainReadback_ = std::move(readback);
            return false;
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
        if (commandListOpen_ || closedUnsubmitted_ || encoderRecoveryRequired_)
            return FailText("Present: encoder not ready");
        SwapChainEntry* entry = swapChains_.Get(handle);
        if (!entry) return FailText("Present: invalid swap chain");
        const auto presentStart = SyncProfileEnabled() ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        const HRESULT presentResult = entry->swapChain->Present(vsync_ ? 1 : 0, 0);
        if (SyncProfileEnabled())
            syncPresentNanoseconds_ += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - presentStart).count());
        if (FAILED(presentResult)) return FailText("Present failed");
        entry->frameIndex = entry->swapChain->GetCurrentBackBufferIndex();
        WriteSyncProfileRow();
        return true;
    }

private:
    bool SyncProfileEnabled() const noexcept { return !syncProfilePath_.empty(); }
    void RecordSyncFenceSubmission(std::uint64_t value) noexcept {
        const auto slot = static_cast<std::size_t>(value % syncFenceSubmitTimes_.size());
        syncFenceSubmitValues_[slot] = value;
        syncFenceSubmitTimes_[slot] = std::chrono::steady_clock::now();
    }
    void FlushSyncProfileRows() {
        if (!SyncProfileEnabled() || syncProfileRowsBuffer_.empty()) return;
        std::FILE* file = nullptr;
        if (fopen_s(&file, syncProfilePath_.c_str(), "ab") != 0 || !file) return;
        if (!syncProfileHeaderChecked_) {
            if (std::fseek(file, 0, SEEK_END) == 0) {
                if (std::ftell(file) == 0) {
                    std::fputs(
                        "frame,allocator_wait_count,allocator_wait_ms,fence_wait_count,fence_wait_ms,execute_ms,signal_ms,present_ms,fence_completion_observed_age_count,fence_completion_observed_age_mean_ms,fence_completion_observed_age_max_ms\n",
                        file);
                }
                syncProfileHeaderChecked_ = true;
            }
        }
        const std::size_t written = std::fwrite(
            syncProfileRowsBuffer_.data(), 1, syncProfileRowsBuffer_.size(), file);
        std::fflush(file);
        std::fclose(file);
        if (written != 0) syncProfileRowsBuffer_.erase(0, written);
    }

    void WriteSyncProfileRow() {
        if (!SyncProfileEnabled()) return;
        ++syncProfileFrame_;
        constexpr double toMs = 1.0 / 1000000.0;
        const double completionMean = syncFenceCompletionObservedAgeCount_
            ? static_cast<double>(syncFenceCompletionObservedAgeNanoseconds_) /
                static_cast<double>(syncFenceCompletionObservedAgeCount_) * toMs
            : 0.0;
        char row[512]{};
        const int length = std::snprintf(
            row, sizeof(row), "%llu,%llu,%.6f,%llu,%.6f,%.6f,%.6f,%.6f,%llu,%.6f,%.6f\n",
            static_cast<unsigned long long>(syncProfileFrame_),
            static_cast<unsigned long long>(syncAllocatorWaitCount_),
            static_cast<double>(syncAllocatorWaitNanoseconds_) * toMs,
            static_cast<unsigned long long>(syncFenceWaitCount_),
            static_cast<double>(syncFenceWaitNanoseconds_) * toMs,
            static_cast<double>(syncExecuteNanoseconds_) * toMs,
            static_cast<double>(syncSignalNanoseconds_) * toMs,
            static_cast<double>(syncPresentNanoseconds_) * toMs,
            static_cast<unsigned long long>(syncFenceCompletionObservedAgeCount_),
            completionMean,
            static_cast<double>(syncFenceCompletionObservedAgeMaxNanoseconds_) * toMs);
        if (length > 0 && static_cast<std::size_t>(length) < sizeof(row))
            syncProfileRowsBuffer_.append(row, static_cast<std::size_t>(length));
        // Keep disk I/O outside the measured frame; flush in coarse batches.
        if (syncProfileRowsBuffer_.size() >= 65536) FlushSyncProfileRows();
        syncAllocatorWaitNanoseconds_ = syncAllocatorWaitCount_ = 0;
        syncFenceWaitNanoseconds_ = syncFenceWaitCount_ = 0;
        syncExecuteNanoseconds_ = syncSignalNanoseconds_ = syncPresentNanoseconds_ = 0;
        syncFenceCompletionObservedAgeNanoseconds_ = 0;
        syncFenceCompletionObservedAgeMaxNanoseconds_ = 0;
        syncFenceCompletionObservedAgeCount_ = 0;
    }
    static DXGI_FORMAT ToDxgiFormat(TextureFormat format) {
        switch (format) {
        case TextureFormat::RGBA8_Unorm: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case TextureFormat::RGBA8_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        case TextureFormat::BGRA8_Unorm: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case TextureFormat::RGBA16_Float: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case TextureFormat::RGBA32_Float: return DXGI_FORMAT_R32G32B32A32_FLOAT;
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
        ID3D12DescriptorHeap*& heap,
        UINT count = 1) {
        if (!count || count > kGraphicsSampledPageSize)
            return FailText("H0.1C.3: invalid descriptor snapshot size");
        const UINT slot = allocatorFrame_;
        auto& pages = graphicsSampledDescriptorPages_[slot];
        UINT& cursor = graphicsSampledPageCursor_[slot];
        if (cursor < pages.size() &&
            pages[cursor].used + count > kGraphicsSampledPageSize)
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
        page.used += count;
        return true;
    }

    MaterialSnapshotStatsV1 MaterialSnapshotStats() const noexcept override {return materialSnapshotStats_;}
    SubmissionStatsV1 SubmissionStats() const noexcept override {
        SubmissionStatsV1 stats;
        stats.placedBufferHeapCreates=placedBufferHeapCreates_;
        stats.placedBufferResources=placedBufferResources_;
        stats.independentCommittedBuffers=independentCommittedBuffers_;
        return stats;
    }
    bool CommitGraphicsMultiResourceSnapshot() {
        if (!graphicsMultiLayoutActive_ || graphicsMultiRootStart_ == UINT32_MAX)
            return FailText("H0.1C.3: no multi-resource graphics pipeline");

        const TextureEntry* images[7]{};
        std::array<const BufferEntry*,16> uniforms{};
        std::uint32_t imageSlot=0;
        std::uint32_t expectedImages=0;
        std::uint32_t uniformCount=0,storageCount=0;
        for (std::uint32_t bindingIndex=0;
             bindingIndex<graphicsMultiBindingCount_;++bindingIndex) {
            const auto& binding=graphicsMultiBindings_[bindingIndex];
            if (binding.kind == GraphicsResourceKindV1::SampledTexture2D ||
                binding.kind == GraphicsResourceKindV1::SampledTextureCube) {
                ++expectedImages;
                if (imageSlot>=std::size(images))
                    return FailText("H1.0G: too many typed sampled images");
                const TextureEntry* image=
                    textures_.Get(graphicsMultiTextures_[imageSlot]);
                const bool expectsCube=
                    binding.kind==GraphicsResourceKindV1::SampledTextureCube;
                if (!image || !image->sampled || !image->resource ||
                    image->state!=TextureState::ShaderRead ||
                    (image->depthStencil && expectsCube) || image->cube!=expectsCube)
                    return FailText(
                        "H0.2C.3B.2: missing valid per-draw typed sampled texture");
                images[imageSlot++]=image;
            } else if (binding.kind==GraphicsResourceKindV1::UniformBuffer) {
                ++uniformCount;
                const BufferEntry* uniform=
                    buffers_.Get(graphicsMultiUniforms_[binding.binding]);
                if (!uniform ||
                    !(uniform->usage &
                      static_cast<std::uint16_t>(BufferUsage::Uniform)) ||
                    uniform->sizeBytes<256 || uniform->sizeBytes>16384 ||
                    (uniform->sizeBytes & 255u) ||
                    uniform->residency!=MemoryResidency::HostVisible ||
                    (uniform->gpuAddress & 255u))
                    return FailText(
                        "H1.0G: missing valid aligned graphics uniform buffer");
                uniforms[binding.binding]=uniform;
            } else if(binding.kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer){
                const auto* e=buffers_.Get(graphicsMultiUniforms_[binding.binding]);
                const auto usage=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly)|static_cast<std::uint16_t>(BufferUsage::Storage);
                if(!e||!(e->usage&usage)||e->residency!=MemoryResidency::DeviceLocal||
                    e->state!=BufferState::FragmentStorageRead||!e->sizeBytes||(e->sizeBytes&3u)||e->sizeBytes>64u*1024u*1024u)
                    return FailText("GraphicsStorage: missing valid fragment SRV");
                uniforms[binding.binding]=e;++storageCount;
            } else {
                return FailText("H1.0G: unsupported multi-resource binding kind");
            }
        }
        if (imageSlot!=expectedImages || imageSlot>7u ||
            (uniformCount<1u&&storageCount!=2u) || uniformCount>3u)
            return FailText(
                "H3.2: expected zero-five sampled images and one-two uniforms");

        ++materialSnapshotStats_.requests;
        const MaterialSnapshotKeyV1 key{materialCurrentPipeline_,graphicsMultiTextures_,graphicsMultiUniforms_};
        if(const auto* cached=materialSnapshotReuse_?materialSnapshotCache_.Find(key,materialSnapshotMulti_):nullptr){
            if(graphicsActiveSampledDescriptorHeap_!=cached->heap){
                ID3D12DescriptorHeap* heaps[]={cached->heap};
                commandList_->SetDescriptorHeaps(1,heaps);
                graphicsActiveSampledDescriptorHeap_=cached->heap;
            }
            commandList_->SetGraphicsRootDescriptorTable(graphicsMultiRootStart_,cached->gpu);
            ++materialSnapshotStats_.descriptorSetOrTableBinds;
            ++materialSnapshotStats_.hits;return true;
        }
        D3D12_CPU_DESCRIPTOR_HANDLE cpu{};
        D3D12_GPU_DESCRIPTOR_HANDLE gpu{};
        ID3D12DescriptorHeap* heap=nullptr;
        if (!AllocateGraphicsSampledDescriptor(
                cpu,gpu,heap,graphicsMultiBindingCount_))
            return false;
        const UINT stride=device_->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        std::uint32_t textureSlot=0;
        for (std::uint32_t i=0;i<graphicsMultiBindingCount_;++i) {
            auto target=cpu;
            target.ptr+=static_cast<SIZE_T>(i)*stride;
            const auto& binding=graphicsMultiBindings_[i];
            if (binding.kind==GraphicsResourceKindV1::SampledTexture2D ||
                binding.kind==GraphicsResourceKindV1::SampledTextureCube) {
                D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
                srv.Format=images[textureSlot]->format;
                srv.ViewDimension=
                    binding.kind==GraphicsResourceKindV1::SampledTextureCube
                        ? D3D12_SRV_DIMENSION_TEXTURECUBE
                        : D3D12_SRV_DIMENSION_TEXTURE2D;
                srv.Shader4ComponentMapping=
                    D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
                if (binding.kind==GraphicsResourceKindV1::SampledTextureCube)
                    srv.TextureCube.MipLevels=images[textureSlot]->mipLevels;
                else
                    srv.Texture2D.MipLevels=images[textureSlot]->mipLevels;
                device_->CreateShaderResourceView(
                    images[textureSlot++]->resource.Get(),&srv,target);
            } else if(binding.kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer){
                const auto* e=uniforms[binding.binding];
                D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
                srv.Format=DXGI_FORMAT_UNKNOWN;srv.ViewDimension=D3D12_SRV_DIMENSION_BUFFER;
                srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
                srv.Buffer.FirstElement=e->arenaSlab>=0?e->arenaOffset/4:0;
                srv.Buffer.NumElements=static_cast<UINT>(e->sizeBytes/4);
                srv.Buffer.StructureByteStride=4;
                device_->CreateShaderResourceView(e->resource.Get(),&srv,target);
            } else {
                const auto* uniform=uniforms[binding.binding];
                D3D12_CONSTANT_BUFFER_VIEW_DESC cbv{};
                cbv.BufferLocation=uniform->gpuAddress;
                cbv.SizeInBytes=static_cast<UINT>(uniform->sizeBytes);
                device_->CreateConstantBufferView(&cbv,target);
            }
        }
        ++materialSnapshotStats_.builds;
        materialSnapshotStats_.descriptorsWritten+=graphicsMultiBindingCount_;
        if(materialSnapshotReuse_){
            materialSnapshotCache_.Store(key,{gpu,heap},materialSnapshotMulti_);
        }
        if (graphicsActiveSampledDescriptorHeap_!=heap) {
            ID3D12DescriptorHeap* heaps[]={heap};
            commandList_->SetDescriptorHeaps(1,heaps);
            graphicsActiveSampledDescriptorHeap_=heap;
        }
        commandList_->SetGraphicsRootDescriptorTable(graphicsMultiRootStart_,gpu);
        ++materialSnapshotStats_.descriptorSetOrTableBinds;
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

    bool CurrentCommandList(CommandListHandle handle) const noexcept {
        return initialized_ && !encoderRecoveryRequired_ &&
               handle == CommandListHandle(Handle{1, commandGeneration_});
    }

    bool ValidCommandList(CommandListHandle handle) const noexcept {
        return CurrentCommandList(handle) && commandListOpen_;
    }

    bool RememberTextureState(TextureHandle handle, TextureState state) {
        try { recordedTextureStates_.emplace_back(handle, state); return true; }
        catch (...) { return FailText("D3D12 texture state journal allocation failed"); }
    }

    bool RememberBufferState(BufferHandle handle, BufferState state) {
        try { recordedBufferStates_.emplace_back(handle, state); return true; }
        catch (...) { return FailText("D3D12 buffer state journal allocation failed"); }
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

    InvalidSlotHandle FailHandle(const char* text) {
        lastError_ = text;
        return {};
    }

    InvalidSlotHandle FailHandle(const char* what, HRESULT hr) {
        lastError_ = std::string(what) + " failed (HRESULT 0x" + Hex(hr) + ")";
        return {};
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

    bool WaitAll() {
        if (!queue_ || !fence_) return true; // no queue work exists before partial initialization
        const std::uint64_t value = fenceValue_ + 1;
        const HRESULT hr = queue_->Signal(fence_.Get(), value);
        if (FAILED(hr)) return Fail("WaitAll queue signal", hr);
        fenceValue_ = value;
        if (!WaitForValue(value)) return false;
        const auto retirementCompleted=CompletedValue();
        retired_.Sweep(retirementCompleted);
        retiredPlacedHeaps_.Sweep(retirementCompleted);
        return true;
    }

    // ID3D12Device1::CreatePipelineLibrary borrows the input memory rather
    // than copying it. Members destruct in reverse declaration order, so
    // this storage must precede every native D3D12 object that may retain it.
    // In particular, keeping it after pipelineLibrary_ made warm-cache
    // device teardown violate the documented lifetime contract (BE-001).
    static inline std::atomic<D3D12Device*> quarantinedHead_{nullptr};
    D3D12Device* quarantinedNext_ = nullptr;
    std::vector<std::uint8_t> pipelineLibraryBlob_;
    ComPtr<IDXGIFactory6> factory_;
    ComPtr<IDXGIAdapter1> adapter_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12Fence> fence_;
    std::uint64_t fenceValue_ = 0;
    std::string syncProfilePath_;
    std::string syncProfileRowsBuffer_;
    bool syncProfileHeaderChecked_ = false;
    std::uint64_t syncProfileFrame_ = 0;
    std::uint64_t syncAllocatorWaitNanoseconds_ = 0;
    std::uint64_t syncAllocatorWaitCount_ = 0;
    std::uint64_t syncFenceWaitNanoseconds_ = 0;
    std::uint64_t syncFenceWaitCount_ = 0;
    std::uint64_t syncExecuteNanoseconds_ = 0;
    std::uint64_t syncSignalNanoseconds_ = 0;
    std::uint64_t syncPresentNanoseconds_ = 0;
    std::array<std::uint64_t, 256> syncFenceSubmitValues_{};
    std::array<std::chrono::steady_clock::time_point, 256> syncFenceSubmitTimes_{};
    std::uint64_t syncFenceCompletionObservedAgeNanoseconds_ = 0;
    std::uint64_t syncFenceCompletionObservedAgeMaxNanoseconds_ = 0;
    std::uint64_t syncFenceCompletionObservedAgeCount_ = 0;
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
    bool graphicsTexcoordStreamV1Bound_ = false;
    bool graphicsTangentStreamV1Bound_ = false;
    bool graphicsTexcoordReady_ = false;
    bool graphicsTangentReady_ = false;
    bool graphicsNormalMatrixV1Bound_ = false;
    bool graphicsTangentFrameV1Bound_ = false;
    bool graphicsMaterialV1Bound_ = false;
    std::uint32_t graphicsLightingRootIndex_ = UINT32_MAX;
    std::uint32_t graphicsNormalMatrixRootIndex_ = UINT32_MAX;
    std::uint32_t graphicsMaterialRootIndex_ = UINT32_MAX;
    std::uint32_t graphicsSampledTextureRootIndex_ = UINT32_MAX;
    std::uint32_t graphicsSampledTextureBinding_ = UINT32_MAX;
    bool graphicsSampledCube_ = false;
    bool graphicsMultiLayoutActive_ = false;
    std::uint32_t graphicsMultiRootStart_ = UINT32_MAX;
    std::uint32_t graphicsMultiBindingCount_ = 0;
    std::array<GraphicsResourceBindingV1, 16> graphicsMultiBindings_{};
    // Only immutable descriptor identities from the current command list.
    MaterialSnapshotStatsV1 materialSnapshotStats_{};
    bool materialSnapshotReuse_=false,materialSnapshotMulti_=false;
    PipelineHandle materialCurrentPipeline_{};
    struct MaterialSnapshotValue {D3D12_GPU_DESCRIPTOR_HANDLE gpu{};ID3D12DescriptorHeap* heap=nullptr;};
    MaterialSnapshotCacheV1<MaterialSnapshotValue> materialSnapshotCache_;
    std::array<TextureHandle, 7> graphicsMultiTextures_{};
    std::array<BufferHandle, 16> graphicsMultiUniforms_{};
    std::array<std::vector<GraphicsSampledDescriptorPage>, kCommandAllocatorCount>
        graphicsSampledDescriptorPages_{};
    std::array<UINT, kCommandAllocatorCount> graphicsSampledPageCursor_{};
    ID3D12DescriptorHeap* graphicsActiveSampledDescriptorHeap_ = nullptr;
    bool commandListOpen_ = false;
    bool closedUnsubmitted_ = false;
    bool encoderRecoveryRequired_ = false;
    ComPtr<ID3D12Resource> uncertainReadback_;
    std::uint32_t commandGeneration_ = 0;
    std::vector<std::pair<TextureHandle, TextureState>> recordedTextureStates_;
    std::vector<std::pair<BufferHandle, BufferState>> recordedBufferStates_;
    // 4.1 batched staging ring (open tasks §4.1): one upload-heap buffer
    // sub-allocated linearly; spans are fence-tagged at Submit and reused only
    // after the fence proves the GPU consumed them. Copies ride the frame's
    // command list (same-queue ordering) — never a CPU wait per buffer.
    static constexpr std::uint64_t kStagingBytes = 64ull << 20; // 64 MiB
    static constexpr std::uint64_t kStagingInvalid = ~std::uint64_t{0};
    ComPtr<ID3D12Resource> staging_;
    std::uint8_t* stagingMapped_ = nullptr;
    std::uint64_t stagingHead_ = 0;
    struct StagingSpan { std::uint64_t begin = 0, end = 0, fence = 0; bool recorded = false; }; // fence 0 = queued, not yet submitted
    std::vector<StagingSpan> stagingSpans_;
    struct PendingCopy {
        ID3D12Resource* dst = nullptr;
        std::uint64_t dstOffset = 0;
        ID3D12Resource* srcResource = nullptr;
        std::uint64_t srcOffset = 0;
        std::uint64_t bytes = 0;
        bool orderedBatchStart=false;
    };
    std::vector<PendingCopy> pendingCopies_;
    std::vector<PendingCopy> recordedCopies_;
    static constexpr std::uint64_t kOverflowUploadSlabBytes = 16ull << 20;
    struct PendingOverflowUpload {
        ComPtr<ID3D12Resource> resource;
        std::uint8_t* mapped = nullptr;
        std::uint64_t capacity = 0;
        std::uint64_t head = 0;
    };
    std::vector<PendingOverflowUpload> pendingOverflowUploads_;
    std::vector<PendingOverflowUpload> recordedOverflowUploads_;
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
        ArenaAllocator ranges;
    };
    std::vector<ArenaSlab> arenaSlabs_;
    std::vector<PlacedBufferHeap> placedBufferHeaps_;
    std::uint64_t placedBufferHeapCreates_=0,placedBufferResources_=0,independentCommittedBuffers_=0;
    bool arenaTestModeRead_ = false, arenaTestSmall_ = false;
    bool offscreenPassActive_ = false;
    TextureHandle activeOffscreenTexture_{};
    SlotTable<BufferEntry, BufferHandle> buffers_;
    SlotTable<TextureEntry, TextureHandle> textures_;
    SlotTable<TextureHeapEntry, TextureHeapHandle> textureHeaps_;
    SlotTable<ShaderEntry, ShaderHandle> shaders_;
    SlotTable<PipelineEntry, PipelineHandle> pipelines_;
    SlotTable<ComputePipelineEntry, ComputePipelineHandle> computePipelines_;
    SlotTable<SwapChainEntry, SwapChainHandle> swapChains_;
    DeferredRetirement<ComPtr<ID3D12DeviceChild>> retired_;
    DeferredRetirement<ComPtr<ID3D12Heap>> retiredPlacedHeaps_;
    SwapChainHandle swapChainHandle_;
    bool injectedDeviceLossConsumed_ = false;
    bool injectedWaitTimeoutConsumed_ = false;
    std::string lastError_;
    std::string adapterName_ = "Unknown adapter";
    bool verifiedSoftwareAdapter_ = false;
    std::string gpuHint_; // v1.4 adapter hint (empty = backend default)
    ComPtr<ID3D12InfoQueue> infoQueue_; // debug-layer messages (optional)
    UINT64 infoQueueRead_ = 0;
    std::vector<LUID> usedLuids_; // dedup for index:N selection
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool vsync_ = true;
    bool initialized_ = false;
    ComPtr<ID3D12PipelineLibrary> pipelineLibrary_;
    std::wstring pipelineCachePath_;
    bool pipelineLibraryDirty_ = false;
    ShaderStartupStatsV1 shaderStartup_{};

    static std::uint64_t Fnv1a64(const void* data, std::size_t bytes, std::uint64_t seed = 14695981039346656037ull) noexcept {
        const auto* p = static_cast<const std::uint8_t*>(data);
        std::uint64_t h = seed;
        for (std::size_t i = 0; i < bytes; ++i) {
            h ^= p[i];
            h *= 1099511628211ull;
        }
        return h;
    }

    std::wstring ComputePsoCacheKey(const D3D12_GRAPHICS_PIPELINE_STATE_DESC& pso,
                                    ID3DBlob* signature) const {
        // Hash serialized root layout (including immutable sampler addresses)
        // and actual raster/input state. The old shader-only key collided for
        // distinct material PSOs; v2 never reuses names from the old layout.
        std::uint64_t h = Fnv1a64(signature->GetBufferPointer(), signature->GetBufferSize());
        const auto append=[&](const auto& value){h=Fnv1a64(&value,sizeof(value),h);};
        append(pso.VS.BytecodeLength);
        h=Fnv1a64(pso.VS.pShaderBytecode,pso.VS.BytecodeLength,h);
        append(pso.PS.BytecodeLength);
        h=Fnv1a64(pso.PS.pShaderBytecode,pso.PS.BytecodeLength,h);
        append(pso.NumRenderTargets);append(pso.RTVFormats);append(pso.DSVFormat);
        // Hash named fields, not structure padding or pointer identity.
        const auto& ds=pso.DepthStencilState;
        append(ds.DepthEnable);append(ds.DepthWriteMask);append(ds.DepthFunc);
        append(ds.StencilEnable);append(ds.StencilReadMask);append(ds.StencilWriteMask);
        const auto stencil=[&](const D3D12_DEPTH_STENCILOP_DESC& f){
            append(f.StencilFailOp);append(f.StencilDepthFailOp);
            append(f.StencilPassOp);append(f.StencilFunc);
        };
        stencil(ds.FrontFace);stencil(ds.BackFace);
        const auto& blend=pso.BlendState;
        append(blend.AlphaToCoverageEnable);append(blend.IndependentBlendEnable);
        for (const auto& rt:blend.RenderTarget) {
            append(rt.BlendEnable);append(rt.LogicOpEnable);
            append(rt.SrcBlend);append(rt.DestBlend);append(rt.BlendOp);
            append(rt.SrcBlendAlpha);append(rt.DestBlendAlpha);append(rt.BlendOpAlpha);
            append(rt.LogicOp);append(rt.RenderTargetWriteMask);
        }
        const auto& raster=pso.RasterizerState;
        append(raster.FillMode);append(raster.CullMode);append(raster.FrontCounterClockwise);
        append(raster.DepthBias);append(raster.DepthBiasClamp);append(raster.SlopeScaledDepthBias);
        append(raster.DepthClipEnable);append(raster.MultisampleEnable);
        append(raster.AntialiasedLineEnable);append(raster.ForcedSampleCount);append(raster.ConservativeRaster);
        append(pso.SampleMask);append(pso.SampleDesc.Count);append(pso.SampleDesc.Quality);
        append(pso.PrimitiveTopologyType);
        append(pso.IBStripCutValue);append(pso.NodeMask);append(pso.Flags);
        append(pso.InputLayout.NumElements);
        for (UINT i=0;i<pso.InputLayout.NumElements;++i) {
            const auto& e=pso.InputLayout.pInputElementDescs[i];
            h=Fnv1a64(e.SemanticName,std::strlen(e.SemanticName)+1,h);
            append(e.SemanticIndex);append(e.Format);append(e.InputSlot);
            append(e.AlignedByteOffset);append(e.InputSlotClass);append(e.InstanceDataStepRate);
        }
        wchar_t buf[32]{};
        swprintf_s(buf, L"PSO2_%016llX", static_cast<unsigned long long>(h));
        return buf;
    }

    void LoadPipelineLibraryFromDisk() {
        ComPtr<ID3D12Device1> device1;
        if (FAILED(device_.As(&device1))) return;
        const DWORD localAppDataLength = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
        if (!localAppDataLength) return;
        std::wstring localAppData(localAppDataLength, L'\0');
        const DWORD copied = GetEnvironmentVariableW(
            L"LOCALAPPDATA", localAppData.data(), localAppDataLength);
        if (!copied || copied >= localAppDataLength) return;
        localAppData.resize(copied);
        std::wstring dir = localAppData + L"\\BlackEngine";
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

    bool SavePipelineLibraryToDisk() noexcept {
        if (!pipelineLibrary_ || !pipelineLibraryDirty_ || pipelineCachePath_.empty()) return true;
        try {
            const SIZE_T bytes = pipelineLibrary_->GetSerializedSize();
            if (bytes == 0 || bytes > (32ull << 20)) return false;
            std::vector<std::uint8_t> serialized(bytes);
            if (FAILED(pipelineLibrary_->Serialize(serialized.data(), bytes))) return false;
            // Publish only a complete, flushed file. A short write or another
            // process holding the cache must not truncate the previous library.
            const auto temp = pipelineCachePath_ + L".tmp-" +
                std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
            HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr,
                                      CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) return false;
            DWORD written = 0;
            const DWORD expected = static_cast<DWORD>(bytes);
            const bool complete = WriteFile(file, serialized.data(), expected, &written, nullptr) &&
                                  written == expected && FlushFileBuffers(file);
            const bool closed = CloseHandle(file) != 0;
            if (!complete || !closed || !MoveFileExW(temp.c_str(), pipelineCachePath_.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                DeleteFileW(temp.c_str());
                return false;
            }
            pipelineLibraryDirty_ = false;
            return true;
        } catch (...) {
            // An optional disk cache must not terminate device destruction.
            return false;
        }
    }
};

} // namespace

std::unique_ptr<IDevice> CreateD3D12Device(const DeviceDesc& desc, std::string& outError) {
    if (D3D12Device::RestartRequired()) {
        outError = "D3D12 GPU completion unproven during teardown; process restart required";
        return nullptr;
    }
    auto device = std::make_unique<D3D12Device>();
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

} // namespace black::rhi
