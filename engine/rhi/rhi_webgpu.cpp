// Black Engine RHI — WebGPU backend (backend #5, WASM-only target).
//
// Article Zero: the browser platform surface is the FIRST-PARTY C ABI
// (rhi_webgpu_abi.h) implemented by tools/browser/webgpu_shim.js on
// navigator.gpu. The emdawnwebgpu Emscripten port is forbidden by the hosting
// contract (§4.2 — it downloads Dawn-derived third-party runtime); this
// backend touches no third-party code.
//
// v1 scope (honest, Modern tier): indexed triangles + present, plus the
// tier's compute/offscreen potential — none of which the current renderer
// drives. No indirect draw (refused in the shim), no timeline fences (Tier 4
// feature): fence completion is the shim's queue.onSubmittedWorkDone counter,
// a real async emulation — stronger than WebGL's glFinish, never blocking.
// Destroyed resources are retired fence-tagged device-side and released only
// when completion provably passes their tag (same discipline as
// engine/deferred_retirement.h, implemented against the async counter).
//
// Push constants: the contract's single 64-byte block per draw is realized as
// reusable uniform pages with 256-byte-aligned dynamic offsets. Blocks
// accumulate per actual draw and each used page is written before submit.

#include "rhi_webgpu.h"

#include "rhi_webgpu_abi.h"
#include "rhi_capabilities.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace black::rhi {
namespace {

// Canonical v1 WebGPU/WGSL module. MUST stay byte-identical to the "wgsl"
// entries in Renderer::Impl::kShaderSources (engine/renderer.cpp). Both
// stages live in one module (VSMain/FSMain) — WGSL pipelines bind one module.
// The engine uploads a row-major 64-byte WVP block; uniform storage reads it
// column-major, i.e. transposed — exactly like the std140 GL rows — so
// `M * v` reproduces the engine's row-vector semantics.
constexpr char kCanonicalWgsl[] = R"(struct Transform {
    worldViewProjection : mat4x4<f32>,
}
@group(0) @binding(0) var<uniform> transform : Transform;
struct VertexOutput {
    @builtin(position) position : vec4<f32>,
    @location(0) color : vec3<f32>,
}
@vertex
fn VSMain(@location(0) position : vec3<f32>, @location(1) color : vec3<f32>) -> VertexOutput {
    var output : VertexOutput;
    output.position = transform.worldViewProjection * vec4<f32>(position, 1.0);
    output.color = color;
    return output;
}
@fragment
fn FSMain(@location(0) color : vec3<f32>) -> @location(0) vec4<f32> {
    return vec4<f32>(color, 1.0);
}
)";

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

// Sixteen aligned slots per page, not per frame. Grow by a page on demand
// and reuse those allocations across queue-ordered frames.
constexpr std::size_t kPushSlotBytes = 256;
constexpr std::size_t kDrawsPerPage = 16;
constexpr std::size_t kUniformPageBytes = kPushSlotBytes * kDrawsPerPage;

class WebGPUDevice final : public IDevice {
public:
    ~WebGPUDevice() override {
        // Shutdown policy: release everything whose fence provably completed;
        // leave the rest alive — the browser page teardown reclaims them (the
        // device must not destroy GPU objects still referenced by submitted
        // work, and a synchronous wait is impossible on the main thread).
        FlushCompletedDestroys();
        for (const int page : uniformPages_) BE_WGPU_RetireUniformPage(page);
    }

    bool Initialize(const DeviceDesc& desc) {
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        if (BE_WGPU_Ready() != 1) {
            CopyShimError();
            if (lastError_.empty()) lastError_ = "WebGPU device not ready (startup pending or failed)";
            return false;
        }
        initialized_ = true;
        return true; // uniform pages are allocated lazily on the first draw
    }

    // --- IDevice: identity ---------------------------------------------------
    black::rhi::Api Api() const noexcept override { return Api::WebGPU; }
    std::string_view BackendName() const noexcept override { return "WebGPU"; }
    Tier CapabilityTier() const noexcept override { return Tier::Modern; }
    std::string AdapterName() const override {
        // navigator.gpu keeps adapter names private (fingerprinting); the
        // honest diagnostic is the platform, not a made-up GPU string.
        return std::string("WebGPU (browser adapter name withheld by platform)");
    }
    std::string_view ShaderLanguage() const noexcept override { return "wgsl"; }
    std::string LastError() const override { return lastError_; }
    bool SupportsBufferUpdates() const noexcept override { return false; }
    bool SupportsInstanceStream() const noexcept override { return false; }
    bool SupportsCompletionWait() const noexcept override { return false; }

    // --- IDevice: swap chain -------------------------------------------------
    SwapChainHandle CreateSwapChain(const DeviceDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        if (!BE_WGPU_Configure(static_cast<int>(width_), static_cast<int>(height_))) {
            CopyShimError();
            return Handle{};
        }
        return SwapChainHandle(Handle{1, 1}); // the configured canvas IS the surface
    }

    bool ResizeSwapChain(std::uint32_t width, std::uint32_t height) override {
        if (!initialized_ || encoderOpen_ || !width || !height)
            return FailText("ResizeSwapChain: invalid extent or open encoder");
        if (!BE_WGPU_Resize(static_cast<int>(width), static_cast<int>(height))) {
            CopyShimError();
            return false;
        }
        width_ = width;
        height_ = height;
        return true;
    }

    // --- IDevice: resources --------------------------------------------------
    BufferHandle CreateBuffer(const BufferDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.sizeBytes || !desc.usage) return FailHandle("CreateBuffer: zero size or usage");
        if (desc.persistentMap)
            return FailHandle("CreateBuffer: WebGPU UpdateBuffer path is not implemented");
        if (desc.sizeBytes > (std::numeric_limits<std::uint32_t>::max)())
            return FailHandle("CreateBuffer: size exceeds wasm32 ABI");
        const int flags = static_cast<int>(desc.usage);
        const int id = BE_WGPU_CreateBuffer(static_cast<std::uint32_t>(desc.sizeBytes), flags);
        if (!id) {
            CopyShimError();
            return Handle{};
        }
        if (desc.initialData &&
            !BE_WGPU_WriteBuffer(id, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(desc.initialData)),
                                 static_cast<std::uint32_t>(desc.sizeBytes))) {
            CopyShimError();
            BE_WGPU_DestroyBuffer(id);
            return Handle{};
        }
        return buffers_.Add(BufferEntry{static_cast<std::uint32_t>(id)});
    }

    bool UpdateBuffer(BufferHandle, std::uint64_t, const void*, std::uint64_t) override {
        return FailText("UpdateBuffer: not wired on WebGPU");
    }

    TextureHandle CreateTexture(const TextureDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        // H0.2B is native D3D12/Vulkan only; do not silently convert a
        // requested cube or mip chain into a single-layer legacy texture.
        if (desc.dimension != TextureDimensionV1::Texture2D || desc.mipLevels != 1)
            return FailHandle("CreateTexture: cube/mip resources unsupported on this backend");
        if (!(desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)))
            return FailHandle("CreateTexture: only DepthStencil supported in v1");
        if (desc.format != TextureFormat::Depth32_Float)
            return FailHandle("CreateTexture: only Depth32_Float supported in v1");
        const int id = BE_WGPU_CreateDepth(static_cast<int>(desc.width), static_cast<int>(desc.height));
        if (!id) {
            CopyShimError();
            return Handle{};
        }
        return textures_.Add(TextureEntry{static_cast<std::uint32_t>(id)});
    }

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        if (!initialized_) return FailHandle("Device not initialized");
        (void)entryPoint; (void)stageTarget; (void)stage;
        if (!source || !sourceSize) return FailHandle("CreateShader: missing source");
        const char* text = static_cast<const char*>(source);
        constexpr auto length = sizeof(kCanonicalWgsl) - 1;
        if (sourceSize != length && sourceSize != length + 1)
            return FailHandle("CreateShader: source size mismatch");
        if ((sourceSize == length + 1 && text[length] != '\0') ||
            std::memcmp(text, kCanonicalWgsl, length) != 0) {
            lastError_ = "CreateShader: source is not the canonical WebGPU WGSL v1 module";
            return Handle{};
        }
        const int id = BE_WGPU_CreateShaderModule(
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(text)),
            static_cast<std::uint32_t>(length));
        if (!id) {
            CopyShimError();
            return Handle{};
        }
        // WGSL compilation is asynchronous in WebGPU: the module handle is
        // live, but errors surface via the device-error path and the harness
        // verification (contract §9 — sources are drafts until validated).
        return shaders_.Add(ShaderEntry{static_cast<std::uint32_t>(id)});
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
        // v1: one WGSL module serves both stages (enforced at CreateShader).
        const int id = BE_WGPU_CreatePipeline(static_cast<int>(vertex->shimId));
        if (!id) {
            CopyShimError();
            return Handle{};
        }
        return pipelines_.Add(PipelineEntry{static_cast<std::uint32_t>(id)});
    }

    // Fence-tagged deferred destruction: the GPU object is released only when
    // the shim's completion counter passes the tag of the frame that last
    // referenced it (no host blocking — WebGPU's async retirement).
    using IDevice::Destroy;
    void Destroy(TextureHeapHandle handle) override {
        if (handle) lastError_ = "Destroy: texture heaps unsupported by this backend";
    }
    void Destroy(ComputePipelineHandle handle) override {
        if (handle) lastError_ = "Destroy: compute pipelines unsupported by this backend";
    }
    void Destroy(BufferHandle handle) override {
        BufferEntry entry;
        if (buffers_.Take(handle, entry)) pendingDestroys_.push_back({Kind::Buffer, entry.shimId, submittedFrames_});
        FlushCompletedDestroys();
    }
    void Destroy(TextureHandle handle) override {
        TextureEntry entry;
        if (textures_.Take(handle, entry)) pendingDestroys_.push_back({Kind::Depth, entry.shimId, submittedFrames_});
        FlushCompletedDestroys();
    }
    void Destroy(ShaderHandle handle) override {
        ShaderEntry entry;
        if (shaders_.Take(handle, entry)) pendingDestroys_.push_back({Kind::Shader, entry.shimId, submittedFrames_});
        FlushCompletedDestroys();
    }
    void Destroy(PipelineHandle handle) override {
        PipelineEntry entry;
        if (pipelines_.Take(handle, entry)) pendingDestroys_.push_back({Kind::Pipeline, entry.shimId, submittedFrames_});
        FlushCompletedDestroys();
    }

    // --- IDevice: command encoding ------------------------------------------
    CommandListHandle BeginCommandList() override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (encoderOpen_) return FailHandle("BeginCommandList: encoder already open");
        encoderOpen_ = true;
        recordingFailed_ = false;
        pushConstantsValid_ = false;
        pushStaging_.clear();
        return CommandListHandle(Handle{1, 1});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        if (!ValidCommandList(handle) || target != SwapChainHandle(Handle{1, 1}) || !depth)
            return FailText("BeginRenderPass: invalid command list or targets");
        const TextureEntry* depthEntry = textures_.Get(depth);
        if (!depthEntry) return FailText("BeginRenderPass: invalid depth texture");
        const int depthId = static_cast<int>(depthEntry->shimId);
        if (!BE_WGPU_BeginFrame(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(clearColor)), depthId,
                               static_cast<int>(width_), static_cast<int>(height_))) {
            CopyShimError();
            return false;
        }
        return true;
    }

    void SetViewport(CommandListHandle handle, std::uint32_t width, std::uint32_t height) override {
        if (!ValidCommandList(handle)) return;
        // WebGPU renders to the full attachment; the harness sizes the canvas.
        (void)width; (void)height;
    }

    void SetPipeline(CommandListHandle handle, PipelineHandle pipelineHandle) override {
        if (!ValidCommandList(handle)) return;
        const PipelineEntry* entry = pipelines_.Get(pipelineHandle);
        if (!entry) { lastError_ = "SetPipeline: invalid pipeline"; return; }
        BE_WGPU_SetPipeline(static_cast<int>(entry->shimId));
    }

    void SetPushConstants(CommandListHandle handle, const void* data, std::uint32_t byteSize) override {
        if (!ValidCommandList(handle)) return;
        if (!data || byteSize != currentPushConstants_.size()) {
            lastError_ = "SetPushConstants: expected 64 bytes";
            recordingFailed_ = true;
            return;
        }
        std::memcpy(currentPushConstants_.data(), data, byteSize);
        pushConstantsValid_ = true;
    }

    void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer, std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        if (stride != sizeof(float) * 6) { lastError_ = "BindVertexBuffer: fixed 24-byte layout expected"; return; }
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindVertexBuffer: invalid handle"; return; }
        BE_WGPU_SetVertexBuffer(static_cast<int>(entry->shimId));
    }

    void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) override {
        if (!ValidCommandList(handle)) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindIndexBuffer: invalid handle"; return; }
        BE_WGPU_SetIndexBuffer(static_cast<int>(entry->shimId));
    }

    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        if (!ValidCommandList(handle) || recordingFailed_) return;
        if (!pushConstantsValid_ || indexCount == 0 ||
            indexCount > static_cast<std::uint32_t>((std::numeric_limits<int>::max)()) ||
            pushStaging_.size() > pushStaging_.max_size() - kPushSlotBytes) {
            lastError_ = "DrawIndexed: invalid constants or draw extent";
            recordingFailed_ = true;
            return;
        }
        const std::size_t offset = pushStaging_.size();
        const std::size_t pageIndex = offset / kUniformPageBytes;
        const std::size_t pageOffset = offset % kUniformPageBytes;
        if (pageIndex == uniformPages_.size()) {
            const int page = BE_WGPU_CreateBuffer(static_cast<int>(kUniformPageBytes),
                kWebGpuBufferUsageUniform | kWebGpuBufferUsageCopyDestination);
            if (!page) {
                CopyShimError();
                recordingFailed_ = true;
                return;
            }
            uniformPages_.push_back(page);
        }
        pushStaging_.resize(offset + kPushSlotBytes, 0);
        std::memcpy(pushStaging_.data() + offset, currentPushConstants_.data(),
                    currentPushConstants_.size());
        if (!BE_WGPU_DrawIndexed(static_cast<int>(indexCount), uniformPages_[pageIndex],
                                 static_cast<int>(pageOffset))) {
            CopyShimError();
            recordingFailed_ = true;
        }
    }

    void BindInstanceBuffer(CommandListHandle handle, BufferHandle, std::uint32_t) override {
        if (!ValidCommandList(handle)) return;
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
        BE_WGPU_EndFrame();
    }

    void EndCommandList(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        encoderOpen_ = false;
    }

    // --- IDevice: submission & synchronization -------------------------------
    std::uint64_t Submit(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) { lastError_ = "Submit: invalid command list"; return 0; }
        if (recordingFailed_) {
            BE_WGPU_AbortFrame();
            return 0;
        }
        for (std::size_t offset = 0, page = 0; offset < pushStaging_.size();
             offset += kUniformPageBytes, ++page) {
            const std::size_t bytes = (std::min)(kUniformPageBytes, pushStaging_.size() - offset);
            if (!BE_WGPU_WriteBuffer(uniformPages_[page],
                static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(pushStaging_.data() + offset)),
                static_cast<std::uint32_t>(bytes))) {
                CopyShimError();
                BE_WGPU_AbortFrame();
                return 0;
            }
        }
        const int ordinal = BE_WGPU_Submit();
        if (!ordinal) {
            CopyShimError();
            return 0;
        }
        ++submittedFrames_;
        FlushCompletedDestroys();
        return submittedFrames_;
    }

    std::uint64_t Signal() override { return ++submittedFrames_; }

    std::uint64_t CompletedValue() const override {
        // Real async completion: the shim's onSubmittedWorkDone counter, read
        // through a const-cast because completion advances from JS callbacks.
        return const_cast<WebGPUDevice*>(this)->ReadCompleted();
    }

    bool WaitForValue(std::uint64_t fenceValue) override {
        // Honest emulation (Modern tier does not claim timeline fences): the
        // WebGPU main thread cannot block on a promise. Report current
        // completion; callers poll — the engine's retirement sweeps already do.
        FlushCompletedDestroys();
        if (ReadCompleted() >= fenceValue) return true;
        lastError_ = "WaitForValue: synchronous host wait unavailable on the WebGPU main thread; poll CompletedValue instead";
        return false;
    }

    // --- IDevice: presentation ----------------------------------------------
    bool Present(SwapChainHandle handle) override {
        if (handle != SwapChainHandle(Handle{1, 1})) return FailText("Present: invalid swap chain");
        // The browser presents the configured canvas after the JS task ends.
        return true;
    }

    // Verification readback runs through the first-party CDP driver
    // (tools/browser/verify_webgpu.mjs) against the shim's snapshot texture;
    // the synchronous C++ surface refuses honestly (contract v1.4).
    bool ReadSwapChainPixels(SwapChainHandle handle, std::uint32_t, std::uint32_t,
                             std::uint32_t, std::uint32_t,
                             std::vector<std::uint8_t>&) override {
        if (handle != SwapChainHandle(Handle{1, 1})) return FailText("ReadSwapChainPixels: invalid swap chain");
        return FailText("ReadSwapChainPixels: WebGPU verification runs through the browser CDP driver");
    }

private:
    enum class Kind { Buffer, Depth, Shader, Pipeline };
    struct PendingDestroy { Kind kind; std::uint32_t shimId; std::uint64_t fenceTag; };

    struct BufferEntry { std::uint32_t shimId = 0; };
    struct TextureEntry { std::uint32_t shimId = 0; };
    struct ShaderEntry { std::uint32_t shimId = 0; };
    struct PipelineEntry { std::uint32_t shimId = 0; };

    bool ValidCommandList(CommandListHandle handle) const {
        return initialized_ && handle == CommandListHandle(Handle{1, 1});
    }
    bool FailText(const char* text) { lastError_ = text; return false; }
    Handle FailHandle(const char* text) { lastError_ = text; return Handle{}; }

    void CopyShimError() {
        char buffer[512]{};
        const int written = BE_WGPU_CopyLastError(buffer, sizeof(buffer));
        if (written > 0) lastError_ = std::string(buffer, static_cast<std::size_t>(written - 1));
    }

    std::uint64_t ReadCompleted() {
        const int completed = BE_WGPU_CompletedFrames();
        return submittedFrames_ < static_cast<std::uint64_t>(completed)
                   ? submittedFrames_ // defensive: never claim beyond submitted
                   : static_cast<std::uint64_t>(completed);
    }

    void FlushCompletedDestroys() {
        const std::uint64_t completed = ReadCompleted();
        std::size_t kept = 0;
        for (std::size_t i = 0; i < pendingDestroys_.size(); ++i) {
            const PendingDestroy& item = pendingDestroys_[i];
            if (item.fenceTag > completed) {
                pendingDestroys_[kept++] = item;
                continue;
            }
            switch (item.kind) {
            case Kind::Buffer: BE_WGPU_DestroyBuffer(static_cast<int>(item.shimId)); break;
            case Kind::Depth: BE_WGPU_DestroyDepth(static_cast<int>(item.shimId)); break;
            case Kind::Shader: BE_WGPU_DestroyShaderModule(static_cast<int>(item.shimId)); break;
            case Kind::Pipeline: BE_WGPU_DestroyPipeline(static_cast<int>(item.shimId)); break;
            }
        }
        pendingDestroys_.resize(kept);
    }

    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool initialized_ = false;
    bool encoderOpen_ = false;
    bool recordingFailed_ = false;
    bool pushConstantsValid_ = false;
    std::array<std::uint8_t, 64> currentPushConstants_{};
    std::vector<int> uniformPages_;
    std::uint64_t submittedFrames_ = 0;
    friend std::unique_ptr<IDevice> CreateWebGPUDevice(const DeviceDesc&, std::string&);
    std::vector<std::uint8_t> pushStaging_;
    std::vector<PendingDestroy> pendingDestroys_;
    std::string lastError_;

    SlotTable<BufferEntry> buffers_;
    SlotTable<TextureEntry> textures_;
    SlotTable<ShaderEntry> shaders_;
    SlotTable<PipelineEntry> pipelines_;
};

} // namespace

std::unique_ptr<IDevice> CreateWebGPUDevice(const DeviceDesc& desc, std::string& outError) {
    auto device = std::make_unique<WebGPUDevice>();
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

} // namespace black::rhi
