// Black Engine RHI — Vulkan backend (backend #2).
//
// Platform boundary note (Article Zero): the Vulkan loader (vulkan-1.dll) and
// the Khronos header describing its ABI are platform components — the same
// category as windows.h and d3dcompiler_47.dll. Nothing third-party is
// shipped by the engine, and no third-party code runs inside it.
//
// Shader strategy (contract §9): GLSL sources are compiled to SPIR-V at BUILD
// time (glslc from the build toolchain — same constitutional category as the
// C++ compiler). CreateShader matches the incoming canonical source by exact
// content and serves the build-time-compiled module; anything else is
// rejected honestly. General source->SPIR-V translation remains open research.
//
// v1 scope (honest): Vulkan 1.3 dynamic rendering (no legacy render passes),
// FIFO/MAILBOX present, upload-heap-style HOST_VISIBLE buffers, one swap
// chain, two frames in flight, one command encoder.

#include "rhi_vulkan.h"

#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <windows.h>
// The loader ABI header (platform component, like windows.h). vulkan_core.h
// only — vulkan.h chains Android/Bionic headers that are not MSVC-compatible.
#include <vulkan/vulkan_core.h>

// Win32 surface extension ABI subset, declared first-party: the Khronos core
// header intentionally omits platform extension declarations (they live in
// vulkan_win32.h, which chains more platform surface machinery than we need).
// These values are part of the frozen Vulkan ABI.
struct VkWin32SurfaceCreateInfoKHR {
    VkStructureType sType;
    const void* pNext;
    VkFlags flags;
    HINSTANCE hinstance;
    HWND hwnd;
};
using PFN_vkCreateWin32SurfaceKHR = VkResult(VKAPI_PTR*)(VkInstance instance,
                                                         const VkWin32SurfaceCreateInfoKHR* pCreateInfo,
                                                         const VkAllocationCallbacks* pAllocator,
                                                         VkSurfaceKHR* pSurface);
static constexpr VkStructureType kVkStructureTypeWin32SurfaceCreateInfoKHR =
    static_cast<VkStructureType>(1000009000);

#include "deferred_retirement.h"
#include "rhi_capabilities.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <vector>

namespace black::rhi {
namespace {

// Canonical v1 shader sources. MUST stay byte-identical to the "glsl" entries
// in Renderer::Impl::kShaderSources (engine/renderer.cpp) — CreateShader
// matches by exact content against these and serves the build-time SPIR-V.
constexpr char kCanonicalVertex[] = R"(#version 450
layout(push_constant) uniform Push { mat4 worldViewProjection; } pushConstants;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 0) out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : pushConstants.worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";
constexpr char kCanonicalPixel[] = R"(#version 450
layout(location = 0) in vec3 fragColor;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)";

// Build-time-compiled SPIR-V (engine/shaders/*.vert|frag -> glslc -mfmt=c).
static const std::uint32_t kDemoVertSpirv[] =
#include "generated/demo_vert.h"
;
static const std::uint32_t kDemoFragSpirv[] =
#include "generated/demo_frag.h"
;

constexpr std::uint32_t kFramesInFlight = 2;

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

// Everything destroyable hangs off one retirement object so the fence-tagged
// policy (same semantics as the D3D12 backend) can free any of them.
struct GpuObject {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkShaderModule shaderModule = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
};

struct BufferEntry {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    std::uint64_t sizeBytes = 0;
};
struct TextureEntry {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    bool laidOut = false;
};
struct ShaderEntry {
    VkShaderModule module = VK_NULL_HANDLE;
};
struct PipelineEntry {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
};
struct SwapChainEntry {
    VkSwapchainKHR swapChain = VK_NULL_HANDLE;
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<VkBool32> firstUse;
    std::uint32_t imageCount = 0;
};

class VulkanDevice final : public IDevice {
public:
    ~VulkanDevice() override {
        if (device_) {
            vkDeviceWaitIdle_(device_);
            SavePipelineCacheToDisk();
            SweepRetired(UINT64_MAX);
            for (auto& object : liveObjects_) ReleaseObject(object);
        }
        if (pipelineCache_ && vkDestroyPipelineCache_) {
            vkDestroyPipelineCache_(device_, pipelineCache_, nullptr);
            pipelineCache_ = VK_NULL_HANDLE;
        }
        // 4.1: device-owned slabs and the staging ring outlive per-buffer
        // tracking; free them explicitly here (device still valid above).
        for (ArenaSlab& slab : arenaSlabs_) {
            if (slab.buffer) vkDestroyBuffer_(device_, slab.buffer, nullptr);
            if (slab.memory) vkFreeMemory_(device_, slab.memory, nullptr);
        }
        if (stagingMapped_ && stagingMemory_) vkUnmapMemory_(device_, stagingMemory_);
        if (stagingBuffer_) vkDestroyBuffer_(device_, stagingBuffer_, nullptr);
        if (stagingMemory_) vkFreeMemory_(device_, stagingMemory_, nullptr);
        for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
            if (renderDone_[i]) vkDestroySemaphore_(device_, renderDone_[i], nullptr);
            if (imageAvailable_[i]) vkDestroySemaphore_(device_, imageAvailable_[i], nullptr);
            if (inFlight_[i]) vkDestroyFence_(device_, inFlight_[i], nullptr);
        }
        if (commandPool_) vkDestroyCommandPool_(device_, commandPool_, nullptr);
        if (surface_) vkDestroySurfaceKHR_(instance_, surface_, nullptr);
        if (instance_) vkDestroyInstance_(instance_, nullptr);
        if (vulkanLibrary_) FreeLibrary(vulkanLibrary_);
    }

    bool Initialize(const DeviceDesc& desc) {
        gpuHint_ = desc.gpuHint ? desc.gpuHint : "";
        if (!LoadLibraryProcs()) return false;
        if (!CreateInstance()) return false;
        if (!PickPhysicalDevice()) return false;
        if (!CreateLogicalDevice()) return false;
        LoadPipelineCacheFromDisk();
        if (!CreateFrameResources()) return false;
        if (!CreateStagingRing()) return false;
        initialized_ = true;
        return true;
    }

    // --- IDevice: identity ---------------------------------------------------
    black::rhi::Api Api() const noexcept override { return Api::Vulkan; }
    std::string_view BackendName() const noexcept override { return "Vulkan"; }
    Tier CapabilityTier() const noexcept override { return Tier::Crown; }
    std::string AdapterName() const override { return adapterName_; }
    std::string_view ShaderLanguage() const noexcept override { return "glsl"; }
    std::string LastError() const override { return lastError_; }

    // --- IDevice: swap chain -------------------------------------------------
    SwapChainHandle CreateSwapChain(const DeviceDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.nativeWindow) return FailHandle("CreateSwapChain requires a native window");
        hwnd_ = static_cast<HWND>(desc.nativeWindow);
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        vsync_ = desc.vsync;
        if (!CreateSurface()) return Handle{};
        if (!CreateSwapChainObjects(width_, height_)) return Handle{};
        swapChainHandle_ = SwapChainHandle(Handle{1, 1});
        return swapChainHandle_;
    }

    bool ResizeSwapChain(std::uint32_t width, std::uint32_t height) override {
        if (!width || !height) return true;
        if (!DestroySwapChainObjects()) return false;
        width_ = width;
        height_ = height;
        if (!CreateSwapChainObjects(width_, height_)) return false;
        return true;
    }

    // --- 4.1 staging ring + arena helpers (open tasks §4.1) ------------------
    bool CreateStagingRing() {
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = kStagingBytes;
        info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer_(device_, &info, nullptr, &stagingBuffer_) != VK_SUCCESS) {
            lastError_ = "vkCreateBuffer (staging ring) failed";
            return false;
        }
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements_(device_, stagingBuffer_, &requirements);
        if (!AllocateMemory(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            stagingMemory_)) {
            lastError_ = "CreateBuffer: no host-visible memory type for staging ring";
            return false;
        }
        if (vkBindBufferMemory_(device_, stagingBuffer_, stagingMemory_, 0) != VK_SUCCESS) {
            lastError_ = "vkBindBufferMemory (staging ring) failed";
            return false;
        }
        if (vkMapMemory_(device_, stagingMemory_, 0, kStagingBytes, 0, &stagingMapped_) != VK_SUCCESS) {
            lastError_ = "vkMapMemory (staging ring) failed";
            return false;
        }
        return true;
    }

    // Returns a staging offset for `bytes`, or kTagInvalid on honest
    // exhaustion: a queued (tag 0) span blocks the wrap — refusing beats
    // faking progress. Completed spans are consumed by the same conservative
    // CompletedValue() rule the backend's retirement already uses.
    std::uint64_t AllocStaging(std::uint64_t bytes) {
        const std::uint64_t completed = CompletedValue();
        while (!stagingSpans_.empty() && stagingSpans_.front().tag &&
               stagingSpans_.front().tag <= completed) {
            stagingSpans_.erase(stagingSpans_.begin());
        }
        if (stagingHead_ + bytes > kStagingBytes) {
            for (const StagingSpan& span : stagingSpans_) {
                if (span.tag == 0) return kTagInvalid;
                if (span.tag > completed) return kTagInvalid;
            }
            stagingSpans_.clear();
            stagingHead_ = 0;
        }
        const std::uint64_t offset = stagingHead_;
        stagingHead_ += (bytes + 15ull) & ~15ull;
        stagingSpans_.push_back({offset, stagingHead_, 0});
        return offset;
    }

    // Sub-allocated range from a device-local slab; grows the arena by one
    // slab when all current slabs are full. Freed ranges are reusable only
    // once their proving tag has completed.
    struct ArenaRange { int slab = -1; std::uint64_t offset = 0; };
    ArenaRange AllocArena(std::uint64_t aligned) {
        const std::uint64_t completed = CompletedValue();
        for (size_t s = 0; s < arenaSlabs_.size(); ++s) {
            ArenaSlab& slab = arenaSlabs_[s];
            for (size_t i = 0; i < slab.freeBlocks.size(); ++i) {
                if (slab.freeBlocks[i].bytes >= aligned && slab.freeBlocks[i].tag &&
                    slab.freeBlocks[i].tag <= completed) {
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
        // Grow: one device-local slab (heap allocation amortized over 64 MiB).
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = kArenaSlabBytes;
        info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                     VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkBuffer buffer = VK_NULL_HANDLE;
        if (vkCreateBuffer_(device_, &info, nullptr, &buffer) != VK_SUCCESS) return {};
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements_(device_, buffer, &requirements);
        VkDeviceMemory memory = VK_NULL_HANDLE;
        if (!AllocateMemory(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, memory)) {
            vkDestroyBuffer_(device_, buffer, nullptr);
            return {};
        }
        if (vkBindBufferMemory_(device_, buffer, memory, 0) != VK_SUCCESS) {
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, buffer, nullptr);
            return {};
        }
        ArenaSlab slab;
        slab.buffer = buffer;
        slab.memory = memory;
        const std::uint64_t offset = slab.head; // 0
        slab.head += aligned;
        arenaSlabs_.push_back(std::move(slab));
        return {static_cast<int>(arenaSlabs_.size()) - 1, offset};
    }

    // Records every queued copy into the freshly begun command buffer, grouped
    // per touched slab: copies, then one TRANSFER->VERTEX_INPUT buffer barrier
    // per slab. Copies precede every draw by command-buffer order. Recorded
    // copies are kept until Submit succeeds — a skipped frame re-queues them.
    void RecordPendingCopies() {
        if (pendingCopies_.empty()) return;
        recordedCopies_ = pendingCopies_;
        pendingCopies_.clear();
        std::vector<VkBuffer> touched;
        for (const PendingCopy& copy : recordedCopies_) {
            if (std::find(touched.begin(), touched.end(), copy.dst) == touched.end())
                touched.push_back(copy.dst);
        }
        for (const PendingCopy& copy : recordedCopies_) {
            VkBufferCopy region{copy.src, copy.dstOffset, copy.bytes};
            vkCmdCopyBuffer_(commandBuffers_[encoderSlot_], stagingBuffer_, copy.dst, 1, &region);
        }
        VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.size = VK_WHOLE_SIZE;
        for (VkBuffer slab : touched) {
            barrier.buffer = slab;
            vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_],
                                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                                  VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0,
                                  0, nullptr, 1, &barrier, 0, nullptr);
        }
    }

    // --- IDevice: resources --------------------------------------------------
    BufferHandle CreateBuffer(const BufferDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.sizeBytes) return FailHandle("CreateBuffer: zero size");
        if (!desc.usage) return FailHandle("CreateBuffer: no usage");
        if (desc.residency == MemoryResidency::Sparse)
            return FailHandle("CreateBuffer: sparse residency is not wired in v1");

        if (desc.residency == MemoryResidency::DeviceLocal) {
            // 4.1 Vulkan parity (open tasks §4.1): a sub-allocated range of a
            // device-local slab; initial contents ride the staging ring into
            // the next command buffer before any draw. Same discipline as the
            // D3D12 backend (contract v1.7).
            const std::uint64_t aligned =
                (desc.sizeBytes + kArenaAllocAlign - 1) & ~(kArenaAllocAlign - 1);
            const ArenaRange range = AllocArena(aligned);
            if (range.slab < 0)
                return FailHandle("CreateBuffer: device-local arena slab creation failed");
            ArenaSlab& slab = arenaSlabs_[static_cast<size_t>(range.slab)];
            BufferEntry entry;
            entry.buffer = slab.buffer;
            entry.memory = slab.memory;
            entry.sizeBytes = desc.sizeBytes;
            entry.slab = range.slab;
            entry.slabOffset = range.offset;
            entry.slabBytes = aligned;
            if (desc.initialData) {
                const std::uint64_t src = AllocStaging(desc.sizeBytes);
                if (src == kTagInvalid)
                    return FailHandle("CreateBuffer: staging ring exhausted (pending copies not "
                                      "yet submitted or mid-encode overflow)");
                std::memcpy(static_cast<std::uint8_t*>(stagingMapped_) + src, desc.initialData,
                            static_cast<size_t>(desc.sizeBytes));
                pendingCopies_.push_back({slab.buffer, range.offset, src, desc.sizeBytes});
            }
            return buffers_.Add(std::move(entry));
        }

        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = desc.sizeBytes;
        info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                     VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkBuffer buffer = VK_NULL_HANDLE;
        if (vkCreateBuffer_(device_, &info, nullptr, &buffer) != VK_SUCCESS)
            return FailHandle("vkCreateBuffer failed");

        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements_(device_, buffer, &requirements);
        VkDeviceMemory memory = VK_NULL_HANDLE;
        if (!AllocateMemory(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, memory)) {
            vkDestroyBuffer_(device_, buffer, nullptr);
            return FailHandle("CreateBuffer: no host-visible memory type");
        }
        if (vkBindBufferMemory_(device_, buffer, memory, 0) != VK_SUCCESS) {
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, buffer, nullptr);
            return FailHandle("vkBindBufferMemory failed");
        }
        if (desc.persistentMap) {
            void* mapped = nullptr;
            if (vkMapMemory_(device_, memory, 0, desc.sizeBytes, 0, &mapped) != VK_SUCCESS) {
                vkFreeMemory_(device_, memory, nullptr);
                vkDestroyBuffer_(device_, buffer, nullptr);
                return FailHandle("vkMapMemory (persistent) failed");
            }
            if (desc.initialData) {
                std::memcpy(mapped, desc.initialData, static_cast<size_t>(desc.sizeBytes));
            }
            GpuObject object;
            object.buffer = buffer;
            object.memory = memory;
            BufferEntry entry{buffer, memory, desc.sizeBytes};
            entry.persistentMapped = static_cast<std::uint8_t*>(mapped);
            const BufferHandle handle = buffers_.Add(std::move(entry));
            Track(std::move(object));
            return handle;
        }
        if (desc.initialData) {
            void* mapped = nullptr;
            if (vkMapMemory_(device_, memory, 0, desc.sizeBytes, 0, &mapped) != VK_SUCCESS) {
                vkFreeMemory_(device_, memory, nullptr);
                vkDestroyBuffer_(device_, buffer, nullptr);
                return FailHandle("vkMapMemory failed");
            }
            std::memcpy(mapped, desc.initialData, static_cast<size_t>(desc.sizeBytes));
            vkUnmapMemory_(device_, memory);
        }
        GpuObject object;
        object.buffer = buffer;
        object.memory = memory;
        const BufferHandle handle = buffers_.Add(BufferEntry{buffer, memory, desc.sizeBytes});
        Track(std::move(object));
        return handle;
    }

    bool UpdateBuffer(BufferHandle handle, std::uint64_t offsetBytes,
                      const void* data, std::uint64_t sizeBytes) override {
        if (!initialized_) return FailText("Device not initialized");
        BufferEntry* entry = buffers_.Get(handle);
        if (!entry || !entry->persistentMapped)
            return FailText("UpdateBuffer: buffer is not persistently mapped");
        if (!data || offsetBytes + sizeBytes > entry->sizeBytes)
            return FailText("UpdateBuffer: invalid range");
        std::memcpy(entry->persistentMapped + offsetBytes, data, static_cast<size_t>(sizeBytes));
        return true;
    }

    TextureHandle CreateTexture(const TextureDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!(desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)))
            return FailHandle("CreateTexture: only DepthStencil textures are supported in v1");
        if (desc.format != TextureFormat::Depth32_Float)
            return FailHandle("CreateTexture: only D32_FLOAT is supported in v1");
        if (desc.residency != MemoryResidency::DeviceLocal)
            return FailHandle("CreateTexture: depth target must be DeviceLocal");
        if (!desc.width || !desc.height) return FailHandle("CreateTexture: zero extent");

        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = VK_FORMAT_D32_SFLOAT;
        info.extent = {desc.width, desc.height, 1};
        info.mipLevels = 1;
        info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImage image = VK_NULL_HANDLE;
        if (vkCreateImage_(device_, &info, nullptr, &image) != VK_SUCCESS)
            return FailHandle("vkCreateImage failed");

        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements_(device_, image, &requirements);
        VkDeviceMemory memory = VK_NULL_HANDLE;
        if (!AllocateMemory(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, memory)) {
            vkDestroyImage_(device_, image, nullptr);
            return FailHandle("CreateTexture: no device-local memory type");
        }
        if (vkBindImageMemory_(device_, image, memory, 0) != VK_SUCCESS) {
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyImage_(device_, image, nullptr);
            return FailHandle("vkBindImageMemory failed");
        }
        VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        viewInfo.image = image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = VK_FORMAT_D32_SFLOAT;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.layerCount = 1;
        VkImageView view = VK_NULL_HANDLE;
        if (vkCreateImageView_(device_, &viewInfo, nullptr, &view) != VK_SUCCESS) {
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyImage_(device_, image, nullptr);
            return FailHandle("vkCreateImageView failed");
        }
        GpuObject object;
        object.image = image;
        object.memory = memory;
        object.view = view;
        const TextureHandle handle = textures_.Add(TextureEntry{image, memory, view});
        Track(std::move(object));
        return handle;
    }

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        if (!initialized_) return FailHandle("Device not initialized");
        (void)stage;
        (void)entryPoint; // SPIR-V entry point is fixed at build time ("main").
        (void)stageTarget;
        if (!source || !sourceSize) return FailHandle("CreateShader: missing source");
        const char* text = static_cast<const char*>(source);
        const std::uint64_t length = std::strlen(text);
        // Callers pass either the exact source length or length+1 (explicit NUL).
        if (length != sourceSize && length + 1 != sourceSize)
            return FailHandle("CreateShader: source size does not match the NUL-terminated source");

        // Build-time DDC: serve the SPIR-V module compiled from the canonical
        // source; anything else is rejected honestly (contract §9).
        const std::uint32_t* spirv = nullptr;
        std::uint64_t spirvWords = 0;
        if (length == std::strlen(kCanonicalVertex) &&
            std::memcmp(text, kCanonicalVertex, length) == 0) {
            spirv = kDemoVertSpirv;
            spirvWords = sizeof(kDemoVertSpirv) / sizeof(std::uint32_t);
        } else if (length == std::strlen(kCanonicalPixel) &&
                   std::memcmp(text, kCanonicalPixel, length) == 0) {
            spirv = kDemoFragSpirv;
            spirvWords = sizeof(kDemoFragSpirv) / sizeof(std::uint32_t);
        } else {
            lastError_ = "CreateShader: source is not in the build-time-compiled Vulkan "
                         "shader set (v1 ingests only the canonical demo pair)";
            return Handle{};
        }
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = spirvWords * sizeof(std::uint32_t);
        info.pCode = spirv;
        VkShaderModule module = VK_NULL_HANDLE;
        if (vkCreateShaderModule_(device_, &info, nullptr, &module) != VK_SUCCESS)
            return FailHandle("vkCreateShaderModule failed");
        GpuObject object;
        object.shaderModule = module;
        const ShaderHandle handle = shaders_.Add(ShaderEntry{module});
        Track(std::move(object));
        return handle;
    }

    PipelineHandle CreatePipeline(const PipelineDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        const ShaderEntry* vertex = shaders_.Get(desc.vertexShader);
        const ShaderEntry* pixel = shaders_.Get(desc.pixelShader);
        if (!vertex || !pixel) return FailHandle("CreatePipeline: invalid shader handles");
        if (desc.renderTargetCount != 1) return FailHandle("CreatePipeline: v1 supports one render target");
        if (desc.depthFormat != TextureFormat::Depth32_Float)
            return FailHandle("CreatePipeline: v1 requires a D32_FLOAT depth attachment");

        VkPushConstantRange pushRange{VK_SHADER_STAGE_VERTEX_BIT, 0, 64};
        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pushRange;
        VkPipelineLayout layout = VK_NULL_HANDLE;
        if (vkCreatePipelineLayout_(device_, &layoutInfo, nullptr, &layout) != VK_SUCCESS)
            return FailHandle("vkCreatePipelineLayout failed");

        VkPipelineShaderStageCreateInfo stages[2] = {};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vertex->module;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = pixel->module;
        stages[1].pName = "main";

        VkVertexInputBindingDescription bindings[2] = {
            {0, sizeof(float) * 6, VK_VERTEX_INPUT_RATE_VERTEX},
            {1, sizeof(float) * 16, VK_VERTEX_INPUT_RATE_INSTANCE},
        };
        VkVertexInputAttributeDescription attributes[6] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, sizeof(float) * 3},
            {2, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
            {3, 1, VK_FORMAT_R32G32B32A32_SFLOAT, sizeof(float) * 4},
            {4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, sizeof(float) * 8},
            {5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, sizeof(float) * 12},
        };
        VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vertexInput.vertexBindingDescriptionCount = 2;
        vertexInput.pVertexBindingDescriptions = bindings;
        vertexInput.vertexAttributeDescriptionCount = 6;
        vertexInput.pVertexAttributeDescriptions = attributes;

        VkPipelineInputAssemblyStateCreateInfo inputAssembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo viewportState{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewportState.viewportCount = 1; // dynamic
        viewportState.scissorCount = 1;  // dynamic

        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE; // matches the verified D3D12 backend
        raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
        raster.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = desc.depthTest ? VK_TRUE : VK_FALSE;
        depth.depthWriteEnable = desc.depthWrite ? VK_TRUE : VK_FALSE;
        depth.depthCompareOp = VK_COMPARE_OP_LESS;
        depth.minDepthBounds = 0.0f;
        depth.maxDepthBounds = 1.0f;

        VkPipelineColorBlendAttachmentState attachmentBlend{};
        attachmentBlend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                         VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo colorBlend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        colorBlend.attachmentCount = 1;
        colorBlend.pAttachments = &attachmentBlend;

        VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamicState{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamicState.dynamicStateCount = 2;
        dynamicState.pDynamicStates = dynamicStates;

        VkPipelineRenderingCreateInfo renderingInfo{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        renderingInfo.colorAttachmentCount = 1;
        const VkFormat colorFormat = VK_FORMAT_R8G8B8A8_UNORM; // matches swap chain (v1 requirement)
        renderingInfo.pColorAttachmentFormats = &colorFormat;
        renderingInfo.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
        renderingInfo.stencilAttachmentFormat = VK_FORMAT_UNDEFINED;

        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.pNext = &renderingInfo;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &vertexInput;
        info.pInputAssemblyState = &inputAssembly;
        info.pViewportState = &viewportState;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &multisample;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &colorBlend;
        info.pDynamicState = &dynamicState;
        info.layout = layout;
        VkPipeline pipeline = VK_NULL_HANDLE;
        if (vkCreateGraphicsPipelines_(device_, pipelineCache_, 1, &info, nullptr, &pipeline) != VK_SUCCESS) {
            vkDestroyPipelineLayout_(device_, layout, nullptr);
            return FailHandle("vkCreateGraphicsPipelines failed");
        }
        pipelineCacheDirty_ = true;
        GpuObject object;
        object.pipeline = pipeline;
        object.layout = layout;
        const PipelineHandle handle = pipelines_.Add(PipelineEntry{pipeline, layout});
        Track(std::move(object));
        return handle;
    }

    void Destroy(BufferHandle handle) override {
        BufferEntry entry;
        if (!buffers_.Take(handle, entry)) return;
        if (entry.persistentMapped && entry.memory) {
            vkUnmapMemory_(device_, entry.memory);
            entry.persistentMapped = nullptr;
        }
        if (entry.slab >= 0) {
            // Shared slab: free the range (tagged at the next Submit); never
            // retire the slab buffer/memory other buffers are using.
            ArenaSlab& slab = arenaSlabs_[static_cast<size_t>(entry.slab)];
            slab.freeBlocks.push_back({entry.slabOffset, entry.slabBytes, 0});
        } else {
            Retire(entry);
        }
    }

    void Destroy(TextureHandle handle) override {
        TextureEntry entry;
        if (textures_.Take(handle, entry)) Retire(entry);
    }

    void Destroy(ShaderHandle handle) override {
        ShaderEntry entry;
        if (shaders_.Take(handle, entry)) Retire(entry);
    }

    void Destroy(PipelineHandle handle) override {
        PipelineEntry entry;
        if (pipelines_.Take(handle, entry)) Retire(entry);
    }

    // --- IDevice: command encoding ------------------------------------------
    CommandListHandle BeginCommandList() override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (encoderOpen_) return FailHandle("BeginCommandList: encoder already open");
        const std::uint32_t slot = currentFrame_;
        if (vkWaitForFences_(device_, 1, &inFlight_[slot], VK_TRUE, UINT64_MAX) != VK_SUCCESS)
            return FailHandle("vkWaitForFences failed");
        vkResetFences_(device_, 1, &inFlight_[slot]);
        // Everything retired with a tag up to this slot's last submitted frame
        // is provably complete now — same policy as the D3D12 backend.
        SweepRetired(lastSubmitted_[slot]);
        if (vkResetCommandBuffer_(commandBuffers_[slot], 0) != VK_SUCCESS)
            return FailHandle("vkResetCommandBuffer failed");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        if (vkBeginCommandBuffer_(commandBuffers_[slot], &begin) != VK_SUCCESS)
            return FailHandle("vkBeginCommandBuffer failed");
        encoderOpen_ = true;
        encoderSlot_ = slot;
        // 4.1: batched staging copies ride this frame's command buffer, ahead
        // of any draw.
        RecordPendingCopies();
        return CommandListHandle(Handle{1, 1});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        if (!ValidCommandList(handle)) return FailText("BeginRenderPass: invalid command list");
        if (target != swapChainHandle_ || !swapChainPopulated_)
            return FailText("BeginRenderPass: invalid swap chain");
        TextureEntry* depthEntry = textures_.Get(depth);
        if (!depthEntry) return FailText("BeginRenderPass: invalid depth target");
        SwapChainEntry& swap = swapChainObjects_;

        std::uint32_t imageIndex = 0;
        const VkResult acquired = vkAcquireNextImageKHR_(device_, swap.swapChain, UINT64_MAX,
                                                         imageAvailable_[encoderSlot_],
                                                         VK_NULL_HANDLE, &imageIndex);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR || acquired == VK_SUBOPTIMAL_KHR) {
            // Transient swap-chain state (window moved/resized by the OS):
            // recreate and report an honestly empty frame for this cycle.
            if (!DestroySwapChainObjects() || !CreateSwapChainObjects(width_, height_)) return false;
            skipFrame_ = true;
            return true;
        }
        if (acquired != VK_SUCCESS) return FailText("vkAcquireNextImageKHR failed");
        acquiredImage_ = imageIndex;

        VkImageMemoryBarrier toColor{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toColor.srcAccessMask = 0;
        toColor.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        toColor.oldLayout = swap.firstUse[imageIndex] ? VK_IMAGE_LAYOUT_UNDEFINED
                                                      : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toColor.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        toColor.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toColor.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toColor.image = swap.images[imageIndex];
        toColor.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageMemoryBarrier toDepth{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toDepth.srcAccessMask = 0;
        toDepth.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        toDepth.oldLayout = depthEntry->laidOut ? VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL
                                                : VK_IMAGE_LAYOUT_UNDEFINED;
        toDepth.newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        toDepth.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDepth.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDepth.image = depthEntry->image;
        toDepth.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        VkImageMemoryBarrier barriers[2] = {toColor, toDepth};
        std::uint32_t barrierCount = depthEntry->laidOut ? 1 : 2;
        vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_], VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr,
                              barrierCount, barriers);
        swap.firstUse[imageIndex] = false;
        depthEntry->laidOut = true;

        VkRenderingAttachmentInfo colorAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colorAttachment.imageView = swap.views[imageIndex];
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAttachment.clearValue.color = {clearColor[0], clearColor[1], clearColor[2], clearColor[3]};
        VkRenderingAttachmentInfo depthAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        depthAttachment.imageView = depthEntry->view;
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAttachment.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo renderingInfo{VK_STRUCTURE_TYPE_RENDERING_INFO};
        renderingInfo.renderArea = {{0, 0}, {width_, height_}};
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &colorAttachment;
        renderingInfo.pDepthAttachment = &depthAttachment;
        vkCmdBeginRendering_(commandBuffers_[encoderSlot_], &renderingInfo);
        renderingActive_ = true;
        return true;
    }

    void SetViewport(CommandListHandle handle, std::uint32_t width, std::uint32_t height) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        const VkViewport viewport{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height),
                                  0.0f, 1.0f};
        const VkRect2D scissor{{0, 0}, {width, height}};
        vkCmdSetViewport_(commandBuffers_[encoderSlot_], 0, 1, &viewport);
        vkCmdSetScissor_(commandBuffers_[encoderSlot_], 0, 1, &scissor);
    }

    void SetPipeline(CommandListHandle handle, PipelineHandle pipelineHandle) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        const PipelineEntry* entry = pipelines_.Get(pipelineHandle);
        if (!entry) { lastError_ = "SetPipeline: invalid pipeline handle"; return; }
        vkCmdBindPipeline_(commandBuffers_[encoderSlot_], VK_PIPELINE_BIND_POINT_GRAPHICS, entry->pipeline);
        boundPipeline_ = pipelineHandle;
    }

    void SetPushConstants(CommandListHandle handle, const void* data, std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        if (!data || byteSize != 64) { lastError_ = "SetPushConstants: expected 64 bytes (16 floats)"; return; }
        const PipelineEntry* bound = pipelines_.Get(boundPipeline_);
        if (!bound) { lastError_ = "SetPushConstants: no pipeline bound"; return; }
        vkCmdPushConstants_(commandBuffers_[encoderSlot_], bound->layout, VK_SHADER_STAGE_VERTEX_BIT,
                            0, byteSize, data);
    }

    void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer, std::uint32_t stride) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        (void)stride; // stride is fixed by the pipeline vertex-input state in v1
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindVertexBuffer: invalid buffer handle"; return; }
        // 4.1: slab-backed buffers bind at their sub-allocation offset.
        const VkDeviceSize offset = entry->slab >= 0
                                        ? static_cast<VkDeviceSize>(entry->slabOffset)
                                        : static_cast<VkDeviceSize>(0);
        vkCmdBindVertexBuffers_(commandBuffers_[encoderSlot_], 0, 1, &entry->buffer, &offset);
    }

    void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindIndexBuffer: invalid buffer handle"; return; }
        const VkDeviceSize offset = entry->slab >= 0
                                        ? static_cast<VkDeviceSize>(entry->slabOffset)
                                        : static_cast<VkDeviceSize>(0);
        vkCmdBindIndexBuffer_(commandBuffers_[encoderSlot_], entry->buffer, offset, VK_INDEX_TYPE_UINT32);
    }

    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        vkCmdDrawIndexed_(commandBuffers_[encoderSlot_], indexCount, 1, 0, 0, 0);
    }

    void BindInstanceBuffer(CommandListHandle handle, BufferHandle buffer,
                            std::uint32_t stride) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        (void)stride;
        if (!buffer) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindInstanceBuffer: invalid buffer handle"; return; }
        const VkDeviceSize offset = entry->slab >= 0
                                        ? static_cast<VkDeviceSize>(entry->slabOffset)
                                        : static_cast<VkDeviceSize>(0);
        vkCmdBindVertexBuffers_(commandBuffers_[encoderSlot_], 1, 1, &entry->buffer, &offset);
    }

    void DrawIndexedInstanced(CommandListHandle handle, std::uint32_t indexCount,
                              std::uint32_t instanceCount,
                              std::uint32_t firstInstance = 0) override {
        if (!ValidCommandList(handle) || skipFrame_ || !instanceCount) return;
        vkCmdDrawIndexed_(commandBuffers_[encoderSlot_], indexCount, instanceCount, 0, 0, firstInstance);
    }

    void EndRenderPass(CommandListHandle handle) override {
        if (!ValidCommandList(handle) || skipFrame_) return;
        if (!renderingActive_) { lastError_ = "EndRenderPass: no active render pass"; return; }
        vkCmdEndRendering_(commandBuffers_[encoderSlot_]);
        if (!swapChainPopulated_) { lastError_ = "EndRenderPass: no swap chain"; return; }
        SwapChainEntry& swap = swapChainObjects_;
        VkImageMemoryBarrier toPresent{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toPresent.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        toPresent.dstAccessMask = 0;
        toPresent.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.image = swap.images[acquiredImage_];
        toPresent.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier_(commandBuffers_[encoderSlot_], VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                              &toPresent);
        renderingActive_ = false;
    }

    void EndCommandList(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        if (vkEndCommandBuffer_(commandBuffers_[encoderSlot_]) != VK_SUCCESS)
            lastError_ = "vkEndCommandBuffer failed";
        else encoderOpen_ = false;
    }

    // --- IDevice: submission & synchronization -------------------------------
    std::uint64_t Submit(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) { lastError_ = "Submit: invalid command list"; return 0; }
        const std::uint64_t fenceValue = ++submittedFrames_;
        if (skipFrame_) {
            // Honestly empty frame (swap chain recreated this cycle): nothing
            // was submitted, so the copies recorded into the reset command
            // buffer were lost — re-queue them for the next real frame.
            for (const PendingCopy& copy : recordedCopies_) pendingCopies_.push_back(copy);
            recordedCopies_.clear();
            // Retirements tagged for this frame are complete the moment the
            // next real frame is.
            lastSubmitted_[encoderSlot_] = 0;
            skipFrame_ = false;
            return fenceValue;
        }
        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        info.waitSemaphoreCount = 1;
        info.pWaitSemaphores = &imageAvailable_[encoderSlot_];
        info.pWaitDstStageMask = &waitStage;
        info.commandBufferCount = 1;
        info.pCommandBuffers = &commandBuffers_[encoderSlot_];
        info.signalSemaphoreCount = 1;
        info.pSignalSemaphores = &renderDone_[encoderSlot_];
        if (vkQueueSubmit_(queue_, 1, &info, inFlight_[encoderSlot_]) != VK_SUCCESS) {
            lastError_ = "vkQueueSubmit failed";
            return 0;
        }

        lastSubmitted_[encoderSlot_] = fenceValue;
        // 4.1: staging spans recorded into this buffer and arena ranges freed
        // since the last submit become reusable once this frame completes
        // (consumed via the conservative CompletedValue() rule).
        for (StagingSpan& span : stagingSpans_)
            if (!span.tag) span.tag = fenceValue;
        for (ArenaSlab& slab : arenaSlabs_)
            for (ArenaSlab::Block& block : slab.freeBlocks)
                if (!block.tag) block.tag = fenceValue;
        recordedCopies_.clear();
        return fenceValue;
    }

    std::uint64_t Signal() override {
        // v1: Vulkan retirement is driven by per-frame fences; a standalone
        // host-side signal has no direct equivalent. The submission counter
        // advances so callers observe monotonic progress.
        return ++submittedFrames_;
    }

    std::uint64_t CompletedValue() const override {
        // Conservative: everything before the oldest in-flight frame.
        std::uint64_t oldest = UINT64_MAX;
        for (std::uint32_t i = 0; i < kFramesInFlight; ++i) oldest = std::min(oldest, lastSubmitted_[i]);
        return oldest == UINT64_MAX ? submittedFrames_ : oldest;
    }

    bool WaitForValue(std::uint64_t fenceValue) override {
        // Wait the fence that actually carries this value — the earlier
        // wait-any-older behavior returned on an already-signaled older fence
        // while the requested frame was still rendering (found by the pixel
        // verification: the readback raced the live frame and read clear-only
        // content).
        for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
            if (lastSubmitted_[i] == fenceValue) {
                if (vkWaitForFences_(device_, 1, &inFlight_[i], VK_TRUE, UINT64_MAX) != VK_SUCCESS)
                    return FailText("vkWaitForFences failed");
                return true;
            }
        }
        return true; // not in the in-flight ring anymore: already completed
    }

    // Verification readback (v1.4): the swap chain image sits in
    // PRESENT_SRC_KHR after the frame fence completes and Present has not yet
    // run, so a one-shot TRANSFER pass can legally flip it
    // PRESENT_SRC -> TRANSFER_SRC -> copy -> TRANSFER_SRC -> PRESENT_SRC.
    // Called between Submit(+fence wait) and Present by the test suites.
    bool ReadSwapChainPixels(SwapChainHandle handle, std::uint32_t x, std::uint32_t y,
                             std::uint32_t width, std::uint32_t height,
                             std::vector<std::uint8_t>& outRgba) override {
        if (!initialized_ || handle != swapChainHandle_)
            return FailText("ReadSwapChainPixels: invalid swap chain");
        if (!width || !height) return FailText("ReadSwapChainPixels: empty region");
        if (vkCmdCopyImageToBuffer_ == nullptr)
            return FailText("ReadSwapChainPixels: vkCmdCopyImageToBuffer unavailable");

        const VkDeviceSize stagingSize = static_cast<VkDeviceSize>(width) * height * 4;
        VkBufferCreateInfo bufferInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bufferInfo.size = stagingSize;
        bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkBuffer staging = VK_NULL_HANDLE;
        if (vkCreateBuffer_(device_, &bufferInfo, nullptr, &staging) != VK_SUCCESS)
            return FailText("ReadSwapChainPixels: vkCreateBuffer failed");
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements_(device_, staging, &requirements);
        VkDeviceMemory memory = VK_NULL_HANDLE;
        if (!AllocateMemory(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, memory)) {
            vkDestroyBuffer_(device_, staging, nullptr);
            return FailText("ReadSwapChainPixels: no host-visible memory type");
        }
        if (vkBindBufferMemory_(device_, staging, memory, 0) != VK_SUCCESS) {
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            return FailText("ReadSwapChainPixels: vkBindBufferMemory failed");
        }

        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        VkFence fence = VK_NULL_HANDLE;
        if (vkCreateFence_(device_, &fenceInfo, nullptr, &fence) != VK_SUCCESS) {
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            return FailText("ReadSwapChainPixels: vkCreateFence failed");
        }

        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = commandPool_;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = 1;
        VkCommandBuffer readback = VK_NULL_HANDLE;
        if (vkAllocateCommandBuffers_(device_, &allocate, &readback) != VK_SUCCESS) {
            vkDestroyFence_(device_, fence, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            return FailText("ReadSwapChainPixels: vkAllocateCommandBuffers failed");
        }

        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer_(readback, &begin) != VK_SUCCESS) {
            vkFreeCommandBuffers_(device_, commandPool_, 1, &readback);
            vkDestroyFence_(device_, fence, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            return FailText("ReadSwapChainPixels: vkBeginCommandBuffer failed");
        }

        SwapChainEntry& swap = swapChainObjects_;
        VkImageMemoryBarrier toTransfer{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toTransfer.srcAccessMask = 0;
        toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        toTransfer.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.image = swap.images[acquiredImage_];
        toTransfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier_(readback, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                              &toTransfer);

        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0; // tightly packed rows
        region.bufferImageHeight = 0;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {static_cast<int32_t>(x), static_cast<int32_t>(y), 0};
        region.imageExtent = {width, height, 1};
        vkCmdCopyImageToBuffer_(readback, swap.images[acquiredImage_],
                                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging, 1, &region);

        VkImageMemoryBarrier backToPresent = toTransfer;
        backToPresent.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        backToPresent.dstAccessMask = 0;
        backToPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        backToPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        vkCmdPipelineBarrier_(readback, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                              &backToPresent);
        if (vkEndCommandBuffer_(readback) != VK_SUCCESS) {
            vkFreeCommandBuffers_(device_, commandPool_, 1, &readback);
            vkDestroyFence_(device_, fence, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            return FailText("ReadSwapChainPixels: vkEndCommandBuffer failed");
        }

        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &readback;
        if (vkQueueSubmit_(queue_, 1, &submit, fence) != VK_SUCCESS) {
            vkFreeCommandBuffers_(device_, commandPool_, 1, &readback);
            vkDestroyFence_(device_, fence, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            return FailText("ReadSwapChainPixels: vkQueueSubmit failed");
        }
        if (vkWaitForFences_(device_, 1, &fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS) {
            vkFreeCommandBuffers_(device_, commandPool_, 1, &readback);
            vkDestroyFence_(device_, fence, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            return FailText("ReadSwapChainPixels: vkWaitForFences failed");
        }

        void* mapped = nullptr;
        if (vkMapMemory_(device_, memory, 0, stagingSize, 0, &mapped) != VK_SUCCESS) {
            vkFreeCommandBuffers_(device_, commandPool_, 1, &readback);
            vkDestroyFence_(device_, fence, nullptr);
            vkFreeMemory_(device_, memory, nullptr);
            vkDestroyBuffer_(device_, staging, nullptr);
            return FailText("ReadSwapChainPixels: vkMapMemory failed");
        }
        outRgba.assign(static_cast<std::uint8_t*>(mapped),
                       static_cast<std::uint8_t*>(mapped) + stagingSize);
        vkUnmapMemory_(device_, memory);

        vkFreeCommandBuffers_(device_, commandPool_, 1, &readback);
        vkDestroyFence_(device_, fence, nullptr);
        vkFreeMemory_(device_, memory, nullptr);
        vkDestroyBuffer_(device_, staging, nullptr);
        return true;
    }

    // --- IDevice: presentation ----------------------------------------------
    bool Present(SwapChainHandle handle) override {
        if (!ValidSwap(handle)) return FailText("Present: invalid swap chain");
        if (skipFrame_) {
            skipFrame_ = false; // empty frame: nothing presented
            AdvanceFrame();
            return true;
        }
        if (!swapChainPopulated_) return FailText("Present: no swap chain");
        SwapChainEntry& swap = swapChainObjects_;
        VkPresentInfoKHR info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        info.waitSemaphoreCount = 1;
        info.pWaitSemaphores = &renderDone_[encoderSlot_];
        info.swapchainCount = 1;
        info.pSwapchains = &swap.swapChain;
        info.pImageIndices = &acquiredImage_;
        const VkResult presented = vkQueuePresentKHR_(queue_, &info);
        if (presented == VK_ERROR_OUT_OF_DATE_KHR) {
            if (!DestroySwapChainObjects() || !CreateSwapChainObjects(width_, height_))
                return false;
            AdvanceFrame();
            return true;
        }
        if (presented != VK_SUCCESS && presented != VK_SUBOPTIMAL_KHR)
            return FailText("vkQueuePresentKHR failed");
        AdvanceFrame();
        return true;
    }

private:
    struct BufferEntry {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        std::uint64_t sizeBytes = 0;
        std::uint8_t* persistentMapped = nullptr;
        // 4.1: device-local sub-allocated slab range (slab < 0 = dedicated,
        // e.g. legacy HostVisible buffers). Destroy frees the range and never
        // retires the shared slab buffer/memory.
        int slab = -1;
        std::uint64_t slabOffset = 0;
        std::uint64_t slabBytes = 0;
    };
    struct TextureEntry {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        bool laidOut = false;
    };
    struct ShaderEntry {
        VkShaderModule module = VK_NULL_HANDLE;
    };
    struct PipelineEntry {
        VkPipeline pipeline = VK_NULL_HANDLE;
        VkPipelineLayout layout = VK_NULL_HANDLE;
    };
    struct SwapChainEntry {
        VkSwapchainKHR swapChain = VK_NULL_HANDLE;
        std::vector<VkImage> images;
        std::vector<VkImageView> views;
        std::vector<VkBool32> firstUse;
        std::uint32_t imageCount = 0;
    };

    static constexpr std::uint32_t kMaxLiveObjects = 4096;

    bool LoadLibraryProcs() {
        vulkanLibrary_ = LoadLibraryW(L"vulkan-1.dll");
        if (!vulkanLibrary_) return FailText("vulkan-1.dll (Vulkan loader) not found");
        const auto getInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
            reinterpret_cast<void*>(GetProcAddress(vulkanLibrary_, "vkGetInstanceProcAddr")));
        if (!getInstanceProcAddr) return FailText("vkGetInstanceProcAddr missing from loader");
        gipa_ = getInstanceProcAddr;
        vkCreateInstance_ = reinterpret_cast<PFN_vkCreateInstance>(gipa_(nullptr, "vkCreateInstance"));
        vkEnumerateInstanceExtensionProperties_ =
            reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
                gipa_(nullptr, "vkEnumerateInstanceExtensionProperties"));
        if (!vkCreateInstance_ || !vkEnumerateInstanceExtensionProperties_)
            return FailText("Vulkan loader missing core entry points");
        return true;
    }

    template <typename T>
    T InstanceProc(const char* name) {
        return reinterpret_cast<T>(gipa_(instance_, name));
    }

    template <typename T>
    T DeviceProc(const char* name) {
        return reinterpret_cast<T>(gdpa_(device_, name));
    }

    bool CreateInstance() {
        const char* extensions[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "Black Engine";
        app.applicationVersion = 1;
        app.pEngineName = "Black Engine";
        app.engineVersion = 1;
        app.apiVersion = VK_API_VERSION_1_3;
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        info.pApplicationInfo = &app;
        info.enabledExtensionCount = 2;
        info.ppEnabledExtensionNames = extensions;
        if (vkCreateInstance_(&info, nullptr, &instance_) != VK_SUCCESS)
            return FailText("vkCreateInstance failed");
        vkDestroyInstance_ = InstanceProc<PFN_vkDestroyInstance>("vkDestroyInstance");
        vkEnumeratePhysicalDevices_ =
            InstanceProc<PFN_vkEnumeratePhysicalDevices>("vkEnumeratePhysicalDevices");
        vkGetPhysicalDeviceProperties_ =
            InstanceProc<PFN_vkGetPhysicalDeviceProperties>("vkGetPhysicalDeviceProperties");
        vkGetPhysicalDeviceQueueFamilyProperties_ =
            InstanceProc<PFN_vkGetPhysicalDeviceQueueFamilyProperties>("vkGetPhysicalDeviceQueueFamilyProperties");
        vkGetPhysicalDeviceMemoryProperties_ =
            InstanceProc<PFN_vkGetPhysicalDeviceMemoryProperties>("vkGetPhysicalDeviceMemoryProperties");
        vkGetPhysicalDeviceSurfaceSupportKHR_ =
            InstanceProc<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>("vkGetPhysicalDeviceSurfaceSupportKHR");
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR_ =
            InstanceProc<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>("vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
        vkGetPhysicalDeviceSurfaceFormatsKHR_ =
            InstanceProc<PFN_vkGetPhysicalDeviceSurfaceFormatsKHR>("vkGetPhysicalDeviceSurfaceFormatsKHR");
        vkGetPhysicalDeviceSurfacePresentModesKHR_ =
            InstanceProc<PFN_vkGetPhysicalDeviceSurfacePresentModesKHR>("vkGetPhysicalDeviceSurfacePresentModesKHR");
        vkCreateDevice_ = InstanceProc<PFN_vkCreateDevice>("vkCreateDevice");
        vkDestroyDevice_ = InstanceProc<PFN_vkDestroyDevice>("vkDestroyDevice");
        vkGetDeviceProcAddr_ = InstanceProc<PFN_vkGetDeviceProcAddr>("vkGetDeviceProcAddr");
        vkDestroySurfaceKHR_ = InstanceProc<PFN_vkDestroySurfaceKHR>("vkDestroySurfaceKHR");
        vkCreateWin32SurfaceKHR_ = InstanceProc<PFN_vkCreateWin32SurfaceKHR>("vkCreateWin32SurfaceKHR");
        if (!vkDestroyInstance_ || !vkEnumeratePhysicalDevices_ || !vkCreateDevice_ || !vkGetDeviceProcAddr_)
            return FailText("Vulkan loader missing instance entry points");
        return true;
    }

    bool PickPhysicalDevice() {
        std::uint32_t count = 0;
        if (vkEnumeratePhysicalDevices_(instance_, &count, nullptr) != VK_SUCCESS || !count)
            return FailText("No Vulkan physical devices");
        std::vector<VkPhysicalDevice> devices(count);
        if (vkEnumeratePhysicalDevices_(instance_, &count, devices.data()) != VK_SUCCESS)
            return FailText("vkEnumeratePhysicalDevices failed");
        // v1.4 gpuHint: "igpu"/"intel"/"nvidia"/"amd"/"index:N" pre-filters the
        // candidate list (potato-tier verification must run the iGPU on
        // purpose — a silent fallback to the discrete GPU would lie).
        if (!gpuHint_.empty()) {
            std::vector<VkPhysicalDevice> filtered;
            if (gpuHint_.rfind("index:", 0) == 0) {
                const int ordinal = std::atoi(gpuHint_.c_str() + 6);
                if (ordinal >= 0 && static_cast<std::size_t>(ordinal) < devices.size())
                    filtered.push_back(devices[static_cast<std::size_t>(ordinal)]);
            } else {
                const bool wantIntel = gpuHint_ == "intel" || gpuHint_ == "igpu";
                const bool wantIntegrated = gpuHint_ == "igpu";
                const bool wantNvidia = gpuHint_ == "nvidia";
                const bool wantAmd = gpuHint_ == "amd";
                for (VkPhysicalDevice candidate : devices) {
                    VkPhysicalDeviceProperties properties{};
                    vkGetPhysicalDeviceProperties_(candidate, &properties);
                    const bool vendorMatch = (wantIntel && properties.vendorID == 0x8086) ||
                                             (wantNvidia && properties.vendorID == 0x10DE) ||
                                             (wantAmd && properties.vendorID == 0x1002);
                    const bool typeMatch = wantIntegrated &&
                        properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
                    if (vendorMatch || typeMatch) filtered.push_back(candidate);
                }
            }
            if (filtered.empty())
                return FailText("PickPhysicalDevice: no Vulkan device matches gpuHint "" + gpuHint_ + """);
            devices = filtered;
        }
        for (VkPhysicalDevice candidate : devices) {
            VkPhysicalDeviceProperties properties{};
            vkGetPhysicalDeviceProperties_(candidate, &properties);
            std::uint32_t familyCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties_(candidate, &familyCount, nullptr);
            std::vector<VkQueueFamilyProperties> families(familyCount);
            vkGetPhysicalDeviceQueueFamilyProperties_(candidate, &familyCount, families.data());
            for (std::uint32_t family = 0; family < familyCount; ++family) {
                const VkQueueFlags flags = families[family].queueFlags;
                if ((flags & VK_QUEUE_GRAPHICS_BIT) && (flags & VK_QUEUE_COMPUTE_BIT)) {
                    physicalDevice_ = candidate;
                    queueFamily_ = family;
                    if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) break;
                }
            }
            if (physicalDevice_ && properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                adapterName_ = properties.deviceName;
                break;
            }
            if (!physicalDevice_) adapterName_ = properties.deviceName;
        }
        if (!physicalDevice_) return FailText("No Vulkan device with a graphics+compute queue");
        vkGetPhysicalDeviceMemoryProperties_(physicalDevice_, &memoryProperties_);
        return true;
    }

    bool CreateLogicalDevice() {
        const float priority = 1.0f;
        VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queueInfo.queueFamilyIndex = queueFamily_;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;
        VkPhysicalDeviceVulkan13Features features13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        features13.dynamicRendering = VK_TRUE;
        VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        info.pNext = &features13;
        info.queueCreateInfoCount = 1;
        info.pQueueCreateInfos = &queueInfo;
        const char* extensions[] = {"VK_KHR_swapchain"};
        info.enabledExtensionCount = 1;
        info.ppEnabledExtensionNames = extensions;
        if (vkCreateDevice_(physicalDevice_, &info, nullptr, &device_) != VK_SUCCESS)
            return FailText("vkCreateDevice failed");
        gdpa_ = vkGetDeviceProcAddr_;

        vkGetDeviceQueue_ = DeviceProc<PFN_vkGetDeviceQueue>("vkGetDeviceQueue");
        vkGetDeviceQueue_(device_, queueFamily_, 0, &queue_);
        vkDestroySemaphore_ = DeviceProc<PFN_vkDestroySemaphore>("vkDestroySemaphore");
        vkDestroyFence_ = DeviceProc<PFN_vkDestroyFence>("vkDestroyFence");
        vkCreateCommandPool_ = DeviceProc<PFN_vkCreateCommandPool>("vkCreateCommandPool");
        vkDestroyCommandPool_ = DeviceProc<PFN_vkDestroyCommandPool>("vkDestroyCommandPool");
        vkAllocateCommandBuffers_ = DeviceProc<PFN_vkAllocateCommandBuffers>("vkAllocateCommandBuffers");
        vkFreeCommandBuffers_ = DeviceProc<PFN_vkFreeCommandBuffers>("vkFreeCommandBuffers");
        vkCreateBuffer_ = DeviceProc<PFN_vkCreateBuffer>("vkCreateBuffer");
        vkCmdCopyImageToBuffer_ = DeviceProc<PFN_vkCmdCopyImageToBuffer>("vkCmdCopyImageToBuffer");
        vkDestroyBuffer_ = DeviceProc<PFN_vkDestroyBuffer>("vkDestroyBuffer");
        vkGetBufferMemoryRequirements_ =
            DeviceProc<PFN_vkGetBufferMemoryRequirements>("vkGetBufferMemoryRequirements");
        vkAllocateMemory_ = DeviceProc<PFN_vkAllocateMemory>("vkAllocateMemory");
        vkFreeMemory_ = DeviceProc<PFN_vkFreeMemory>("vkFreeMemory");
        vkBindBufferMemory_ = DeviceProc<PFN_vkBindBufferMemory>("vkBindBufferMemory");
        vkMapMemory_ = DeviceProc<PFN_vkMapMemory>("vkMapMemory");
        vkUnmapMemory_ = DeviceProc<PFN_vkUnmapMemory>("vkUnmapMemory");
        vkCreateImage_ = DeviceProc<PFN_vkCreateImage>("vkCreateImage");
        vkDestroyImage_ = DeviceProc<PFN_vkDestroyImage>("vkDestroyImage");
        vkGetImageMemoryRequirements_ =
            DeviceProc<PFN_vkGetImageMemoryRequirements>("vkGetImageMemoryRequirements");
        vkBindImageMemory_ = DeviceProc<PFN_vkBindImageMemory>("vkBindImageMemory");
        vkCreateImageView_ = DeviceProc<PFN_vkCreateImageView>("vkCreateImageView");
        vkDestroyImageView_ = DeviceProc<PFN_vkDestroyImageView>("vkDestroyImageView");
        vkCreateShaderModule_ = DeviceProc<PFN_vkCreateShaderModule>("vkCreateShaderModule");
        vkDestroyShaderModule_ = DeviceProc<PFN_vkDestroyShaderModule>("vkDestroyShaderModule");
        vkCreateGraphicsPipelines_ = DeviceProc<PFN_vkCreateGraphicsPipelines>("vkCreateGraphicsPipelines");
        vkCreatePipelineCache_ = DeviceProc<PFN_vkCreatePipelineCache>("vkCreatePipelineCache");
        vkDestroyPipelineCache_ = DeviceProc<PFN_vkDestroyPipelineCache>("vkDestroyPipelineCache");
        vkGetPipelineCacheData_ = DeviceProc<PFN_vkGetPipelineCacheData>("vkGetPipelineCacheData");
        vkDestroyPipeline_ = DeviceProc<PFN_vkDestroyPipeline>("vkDestroyPipeline");
        vkCreatePipelineLayout_ = DeviceProc<PFN_vkCreatePipelineLayout>("vkCreatePipelineLayout");
        vkDestroyPipelineLayout_ = DeviceProc<PFN_vkDestroyPipelineLayout>("vkDestroyPipelineLayout");
        vkCreateSwapchainKHR_ = DeviceProc<PFN_vkCreateSwapchainKHR>("vkCreateSwapchainKHR");
        vkDestroySwapchainKHR_ = DeviceProc<PFN_vkDestroySwapchainKHR>("vkDestroySwapchainKHR");
        vkGetSwapchainImagesKHR_ = DeviceProc<PFN_vkGetSwapchainImagesKHR>("vkGetSwapchainImagesKHR");
        vkAcquireNextImageKHR_ = DeviceProc<PFN_vkAcquireNextImageKHR>("vkAcquireNextImageKHR");
        vkQueuePresentKHR_ = DeviceProc<PFN_vkQueuePresentKHR>("vkQueuePresentKHR");
        vkQueueSubmit_ = DeviceProc<PFN_vkQueueSubmit>("vkQueueSubmit");
        vkCreateSemaphore_ = DeviceProc<PFN_vkCreateSemaphore>("vkCreateSemaphore");
        vkCreateFence_ = DeviceProc<PFN_vkCreateFence>("vkCreateFence");
        vkWaitForFences_ = DeviceProc<PFN_vkWaitForFences>("vkWaitForFences");
        vkResetFences_ = DeviceProc<PFN_vkResetFences>("vkResetFences");
        vkResetCommandBuffer_ = DeviceProc<PFN_vkResetCommandBuffer>("vkResetCommandBuffer");
        vkBeginCommandBuffer_ = DeviceProc<PFN_vkBeginCommandBuffer>("vkBeginCommandBuffer");
        vkEndCommandBuffer_ = DeviceProc<PFN_vkEndCommandBuffer>("vkEndCommandBuffer");
        vkCmdBeginRendering_ = DeviceProc<PFN_vkCmdBeginRendering>("vkCmdBeginRendering");
        vkCmdEndRendering_ = DeviceProc<PFN_vkCmdEndRendering>("vkCmdEndRendering");
        vkCmdSetViewport_ = DeviceProc<PFN_vkCmdSetViewport>("vkCmdSetViewport");
        vkCmdSetScissor_ = DeviceProc<PFN_vkCmdSetScissor>("vkCmdSetScissor");
        vkCmdBindPipeline_ = DeviceProc<PFN_vkCmdBindPipeline>("vkCmdBindPipeline");
        vkCmdPushConstants_ = DeviceProc<PFN_vkCmdPushConstants>("vkCmdPushConstants");
        vkCmdBindVertexBuffers_ = DeviceProc<PFN_vkCmdBindVertexBuffers>("vkCmdBindVertexBuffers");
        vkCmdBindIndexBuffer_ = DeviceProc<PFN_vkCmdBindIndexBuffer>("vkCmdBindIndexBuffer");
        vkCmdCopyBuffer_ = DeviceProc<PFN_vkCmdCopyBuffer>("vkCmdCopyBuffer");
        vkCmdDrawIndexed_ = DeviceProc<PFN_vkCmdDrawIndexed>("vkCmdDrawIndexed");
        vkCmdPipelineBarrier_ = DeviceProc<PFN_vkCmdPipelineBarrier>("vkCmdPipelineBarrier");
        vkDeviceWaitIdle_ = DeviceProc<PFN_vkDeviceWaitIdle>("vkDeviceWaitIdle");
        if (!vkQueueSubmit_ || !vkQueuePresentKHR_ || !vkAcquireNextImageKHR_ || !vkCmdBeginRendering_)
            return FailText("Vulkan loader missing device entry points");
        return true;
    }

    bool CreateFrameResources() {
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = queueFamily_;
        if (vkCreateCommandPool_(device_, &poolInfo, nullptr, &commandPool_) != VK_SUCCESS)
            return FailText("vkCreateCommandPool failed");
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = commandPool_;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = kFramesInFlight;
        if (vkAllocateCommandBuffers_(device_, &allocate, commandBuffers_.data()) != VK_SUCCESS)
            return FailText("vkAllocateCommandBuffers failed");
        for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
            VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            if (vkCreateSemaphore_(device_, &semaphoreInfo, nullptr, &imageAvailable_[i]) != VK_SUCCESS ||
                vkCreateSemaphore_(device_, &semaphoreInfo, nullptr, &renderDone_[i]) != VK_SUCCESS)
                return FailText("vkCreateSemaphore failed");
            VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            if (vkCreateFence_(device_, &fenceInfo, nullptr, &inFlight_[i]) != VK_SUCCESS)
                return FailText("vkCreateFence failed");
        }
        return true;
    }

    bool CreateSurface() {
        VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        info.hinstance = GetModuleHandleW(nullptr);
        info.hwnd = hwnd_;
        if (vkCreateWin32SurfaceKHR_(instance_, &info, nullptr, &surface_) != VK_SUCCESS)
            return FailText("vkCreateWin32SurfaceKHR failed");
        VkBool32 supported = VK_FALSE;
        if (vkGetPhysicalDeviceSurfaceSupportKHR_(physicalDevice_, queueFamily_, surface_,
                                                  &supported) != VK_SUCCESS ||
            !supported)
            return FailText("Queue family does not support presentation");
        return true;
    }

    bool CreateSwapChainObjects(std::uint32_t width, std::uint32_t height) {
        SwapChainEntry entry;
        VkSurfaceCapabilitiesKHR capabilities{};
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR_(physicalDevice_, surface_, &capabilities) != VK_SUCCESS)
            return FailText("vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed");
        std::uint32_t formatCount = 0;
        if (vkGetPhysicalDeviceSurfaceFormatsKHR_(physicalDevice_, surface_, &formatCount, nullptr) != VK_SUCCESS ||
            !formatCount)
            return FailText("No swap chain surface formats");
        std::vector<VkSurfaceFormatKHR> formats(formatCount);
        if (vkGetPhysicalDeviceSurfaceFormatsKHR_(physicalDevice_, surface_, &formatCount, formats.data()) != VK_SUCCESS)
            return FailText("vkGetPhysicalDeviceSurfaceFormatsKHR failed");
        bool hasRgba8 = false;
        for (const auto& format : formats) {
            if (format.format == VK_FORMAT_R8G8B8A8_UNORM &&
                format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                hasRgba8 = true;
                break;
            }
        }
        if (!hasRgba8) return FailText("Surface does not offer R8G8B8A8_UNORM (v1 requirement)");
        std::uint32_t presentModeCount = 0;
        if (vkGetPhysicalDeviceSurfacePresentModesKHR_(physicalDevice_, surface_, &presentModeCount, nullptr) != VK_SUCCESS)
            return FailText("No present modes");
        std::vector<VkPresentModeKHR> presentModes(presentModeCount);
        if (vkGetPhysicalDeviceSurfacePresentModesKHR_(physicalDevice_, surface_, &presentModeCount, presentModes.data()) != VK_SUCCESS)
            return FailText("vkGetPhysicalDeviceSurfacePresentModesKHR failed");
        VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR; // always supported
        if (!vsync_) {
            for (VkPresentModeKHR mode : presentModes) {
                if (mode == VK_PRESENT_MODE_MAILBOX_KHR) { presentMode = VK_PRESENT_MODE_MAILBOX_KHR; break; }
            }
        }

        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface_;
        info.minImageCount = std::max<std::uint32_t>(2, capabilities.minImageCount);
        info.imageFormat = VK_FORMAT_R8G8B8A8_UNORM;
        info.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        info.imageExtent = {width, height};
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.preTransform = capabilities.currentTransform;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        info.presentMode = presentMode;
        info.clipped = VK_TRUE;
        if (vkCreateSwapchainKHR_(device_, &info, nullptr, &entry.swapChain) != VK_SUCCESS)
            return FailText("vkCreateSwapchainKHR failed");
        std::uint32_t imageCount = 0;
        if (vkGetSwapchainImagesKHR_(device_, entry.swapChain, &imageCount, nullptr) != VK_SUCCESS || !imageCount)
            return FailText("vkGetSwapchainImagesKHR failed");
        entry.images.resize(imageCount);
        if (vkGetSwapchainImagesKHR_(device_, entry.swapChain, &imageCount, entry.images.data()) != VK_SUCCESS)
            return FailText("vkGetSwapchainImagesKHR failed");
        entry.imageCount = imageCount;
        entry.views.resize(imageCount);
        entry.firstUse.assign(imageCount, VK_TRUE);
        for (std::uint32_t i = 0; i < imageCount; ++i) {
            VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            viewInfo.image = entry.images[i];
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
            viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            if (vkCreateImageView_(device_, &viewInfo, nullptr, &entry.views[i]) != VK_SUCCESS)
                return FailText("vkCreateImageView failed");
        }
        swapChainObjects_ = std::move(entry);
        swapChainPopulated_ = true;
        return true;
    }

    bool DestroySwapChainObjects() {
        if (!swapChainPopulated_) return true;
        if (vkDeviceWaitIdle_(device_) != VK_SUCCESS) return FailText("vkDeviceWaitIdle failed");
        for (VkImageView view : swapChainObjects_.views) vkDestroyImageView_(device_, view, nullptr);
        vkDestroySwapchainKHR_(device_, swapChainObjects_.swapChain, nullptr);
        swapChainObjects_ = SwapChainEntry{};
        swapChainPopulated_ = false;
        return true;
    }

    bool AllocateMemory(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags properties,
                        VkDeviceMemory& memory) {
        for (std::uint32_t i = 0; i < memoryProperties_.memoryTypeCount; ++i) {
            const bool typeAllowed = (requirements.memoryTypeBits & (1u << i)) != 0;
            const bool typeHasProperties =
                (memoryProperties_.memoryTypes[i].propertyFlags & properties) == properties;
            if (typeAllowed && typeHasProperties) {
                VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                info.allocationSize = requirements.size;
                info.memoryTypeIndex = i;
                if (vkAllocateMemory_(device_, &info, nullptr, &memory) == VK_SUCCESS) return true;
            }
        }
        return false;
    }

    GpuObject Track(GpuObject&& object) {
        if (liveObjects_.size() < kMaxLiveObjects) liveObjects_.push_back(object);
        return object;
    }

    void ReleaseObject(const GpuObject& object) {
        if (object.pipeline) vkDestroyPipeline_(device_, object.pipeline, nullptr);
        if (object.layout) vkDestroyPipelineLayout_(device_, object.layout, nullptr);
        if (object.shaderModule) vkDestroyShaderModule_(device_, object.shaderModule, nullptr);
        if (object.view) vkDestroyImageView_(device_, object.view, nullptr);
        if (object.image) vkDestroyImage_(device_, object.image, nullptr);
        if (object.buffer) vkDestroyBuffer_(device_, object.buffer, nullptr);
        if (object.memory) vkFreeMemory_(device_, object.memory, nullptr);
    }

    void Retire(const GpuObject& object) {
        GpuObject copy = object;
        copy.buffer = object.buffer;
        copy.image = object.image;
        copy.memory = object.memory;
        copy.view = object.view;
        copy.shaderModule = object.shaderModule;
        copy.pipeline = object.pipeline;
        copy.layout = object.layout;
        retired_.Retire(copy);
        // Drop it from the live table so shutdown does not double-destroy.
        for (auto& live : liveObjects_) {
            if (live.buffer == copy.buffer && live.memory == copy.memory &&
                live.view == copy.view && live.shaderModule == copy.shaderModule &&
                live.pipeline == copy.pipeline && live.layout == copy.layout) {
                live = GpuObject{};
                break;
            }
        }
    }

    void Retire(const BufferEntry& entry) {
        GpuObject object;
        object.buffer = entry.buffer;
        object.memory = entry.memory;
        RetireObject(object);
    }
    void Retire(const TextureEntry& entry) {
        GpuObject object;
        object.image = entry.image;
        object.memory = entry.memory;
        object.view = entry.view;
        RetireObject(object);
    }
    void Retire(const ShaderEntry& entry) {
        GpuObject object;
        object.shaderModule = entry.module;
        RetireObject(object);
    }
    void Retire(const PipelineEntry& entry) {
        GpuObject object;
        object.pipeline = entry.pipeline;
        object.layout = entry.layout;
        RetireObject(object);
    }
    void RetireObject(const GpuObject& object) {
        retired_.Retire(object);
        // Drop it from the live table so shutdown does not double-destroy.
        for (auto& live : liveObjects_) {
            if (live.buffer == object.buffer && live.memory == object.memory &&
                live.view == object.view && live.shaderModule == object.shaderModule &&
                live.pipeline == object.pipeline && live.layout == object.layout) {
                live = GpuObject{};
                break;
            }
        }
    }

    void SweepRetired(std::uint64_t completedTag) {
        retired_.Sweep(completedTag, [this](const GpuObject& object) { ReleaseObject(object); });
    }

    bool ValidCommandList(CommandListHandle handle) const {
        return initialized_ && handle == CommandListHandle(Handle{1, 1});
    }

    bool ValidSwap(SwapChainHandle handle) const {
        return initialized_ && handle == swapChainHandle_;
    }

    bool FailText(const char* text) {
        lastError_ = text;
        return false;
    }

    Handle FailHandle(const char* text) {
        lastError_ = text;
        return Handle{};
    }

    void AdvanceFrame() { currentFrame_ = (currentFrame_ + 1) % kFramesInFlight; }

    HMODULE vulkanLibrary_ = nullptr;
    PFN_vkGetInstanceProcAddr gipa_ = nullptr;
    PFN_vkGetDeviceProcAddr gdpa_ = nullptr;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    std::uint32_t queueFamily_ = 0;
    VkPhysicalDeviceMemoryProperties memoryProperties_{};
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    HWND hwnd_ = nullptr;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::string gpuHint_; // v1.4 adapter hint (empty = backend default)
    bool vsync_ = true;
    std::string adapterName_ = "Unknown adapter";
    std::string lastError_;
    bool initialized_ = false;

    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    std::array<VkCommandBuffer, kFramesInFlight> commandBuffers_{};
    std::array<VkSemaphore, kFramesInFlight> imageAvailable_{};
    std::array<VkSemaphore, kFramesInFlight> renderDone_{};
    std::array<VkFence, kFramesInFlight> inFlight_{};
    std::array<std::uint64_t, kFramesInFlight> lastSubmitted_{};
    std::uint64_t submittedFrames_ = 0;
    std::uint32_t currentFrame_ = 0;
    std::uint32_t encoderSlot_ = 0;
    std::uint32_t acquiredImage_ = 0;
    bool encoderOpen_ = false;
    bool renderingActive_ = false;
    bool skipFrame_ = false;

    SlotTable<BufferEntry> buffers_;
    // 4.1 Vulkan parity (open tasks §4.1, contract v1.7): device-local
    // sub-allocated slab + staging ring, mirroring the D3D12 design. Reuse
    // tags ride submittedFrames_ / the conservative CompletedValue() rule —
    // the same discipline SweepRetired already trusts for destruction.
    static constexpr std::uint64_t kArenaSlabBytes = 64ull << 20; // 64 MiB
    static constexpr std::uint64_t kArenaAllocAlign = 256;
    static constexpr std::uint64_t kStagingBytes = 64ull << 20;   // 64 MiB
    static constexpr std::uint64_t kTagInvalid = ~std::uint64_t{0};
    struct ArenaSlab {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        std::uint64_t head = 0;
        struct Block { std::uint64_t offset = 0, bytes = 0, tag = 0; }; // tag 0 = freed, not yet submitted
        std::vector<Block> freeBlocks;
    };
    std::vector<ArenaSlab> arenaSlabs_;
    VkBuffer stagingBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory_ = VK_NULL_HANDLE;
    void* stagingMapped_ = nullptr;
    std::uint64_t stagingHead_ = 0;
    struct StagingSpan { std::uint64_t begin = 0, end = 0, tag = 0; }; // tag 0 = queued, not yet submitted
    std::vector<StagingSpan> stagingSpans_;
    struct PendingCopy { VkBuffer dst = VK_NULL_HANDLE; std::uint64_t dstOffset = 0, src = 0, bytes = 0; };
    std::vector<PendingCopy> pendingCopies_;    // queued, not yet recorded
    std::vector<PendingCopy> recordedCopies_;   // recorded into the open command buffer
    PFN_vkCmdCopyBuffer vkCmdCopyBuffer_ = nullptr;
    SlotTable<TextureEntry> textures_;
    SlotTable<ShaderEntry> shaders_;
    SlotTable<PipelineEntry> pipelines_;
    SwapChainEntry swapChainObjects_;
    bool swapChainPopulated_ = false;
    SwapChainHandle swapChainHandle_;
    PipelineHandle boundPipeline_;
    std::vector<GpuObject> liveObjects_;
    DeferredRetirement<GpuObject> retired_;

    // Function pointers (loaded via vkGetInstanceProcAddr/vkGetDeviceProcAddr):
    PFN_vkGetDeviceQueue vkGetDeviceQueue_ = nullptr;
    PFN_vkCreateInstance vkCreateInstance_ = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties vkEnumerateInstanceExtensionProperties_ = nullptr;
    PFN_vkDestroyInstance vkDestroyInstance_ = nullptr;
    PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices_ = nullptr;
    PFN_vkGetPhysicalDeviceProperties vkGetPhysicalDeviceProperties_ = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties_ = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR vkGetPhysicalDeviceSurfaceSupportKHR_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR vkGetPhysicalDeviceSurfaceCapabilitiesKHR_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR vkGetPhysicalDeviceSurfaceFormatsKHR_ = nullptr;
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR vkGetPhysicalDeviceSurfacePresentModesKHR_ = nullptr;
    PFN_vkCreateDevice vkCreateDevice_ = nullptr;
    PFN_vkDestroyDevice vkDestroyDevice_ = nullptr;
    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr_ = nullptr;
    PFN_vkDestroySurfaceKHR vkDestroySurfaceKHR_ = nullptr;
    PFN_vkCreateWin32SurfaceKHR vkCreateWin32SurfaceKHR_ = nullptr;
    PFN_vkDestroySemaphore vkDestroySemaphore_ = nullptr;
    PFN_vkDestroyFence vkDestroyFence_ = nullptr;
    PFN_vkCreateCommandPool vkCreateCommandPool_ = nullptr;
    PFN_vkDestroyCommandPool vkDestroyCommandPool_ = nullptr;
    PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers_ = nullptr;
    PFN_vkCreateBuffer vkCreateBuffer_ = nullptr;
    PFN_vkDestroyBuffer vkDestroyBuffer_ = nullptr;
    PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements_ = nullptr;
    PFN_vkAllocateMemory vkAllocateMemory_ = nullptr;
    PFN_vkFreeMemory vkFreeMemory_ = nullptr;
    PFN_vkBindBufferMemory vkBindBufferMemory_ = nullptr;
    PFN_vkMapMemory vkMapMemory_ = nullptr;
    PFN_vkUnmapMemory vkUnmapMemory_ = nullptr;
    PFN_vkCreateImage vkCreateImage_ = nullptr;
    PFN_vkDestroyImage vkDestroyImage_ = nullptr;
    PFN_vkGetImageMemoryRequirements vkGetImageMemoryRequirements_ = nullptr;
    PFN_vkBindImageMemory vkBindImageMemory_ = nullptr;
    PFN_vkCreateImageView vkCreateImageView_ = nullptr;
    PFN_vkDestroyImageView vkDestroyImageView_ = nullptr;
    PFN_vkCreateShaderModule vkCreateShaderModule_ = nullptr;
    PFN_vkDestroyShaderModule vkDestroyShaderModule_ = nullptr;
    PFN_vkCreateGraphicsPipelines vkCreateGraphicsPipelines_ = nullptr;
    PFN_vkCreatePipelineCache vkCreatePipelineCache_ = nullptr;
    PFN_vkDestroyPipelineCache vkDestroyPipelineCache_ = nullptr;
    PFN_vkGetPipelineCacheData vkGetPipelineCacheData_ = nullptr;
    VkPipelineCache pipelineCache_ = VK_NULL_HANDLE;
    std::wstring pipelineCachePath_;
    bool pipelineCacheDirty_ = false;

    void LoadPipelineCacheFromDisk() {
        if (!vkCreatePipelineCache_) return;
        wchar_t localAppData[MAX_PATH]{};
        if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH)) return;
        std::wstring dir = std::wstring(localAppData) + L"\\BlackEngine";
        CreateDirectoryW(dir.c_str(), nullptr);
        dir += L"\\pso_cache";
        CreateDirectoryW(dir.c_str(), nullptr);
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties_(physicalDevice_, &props);
        wchar_t fileName[128]{};
        swprintf_s(fileName, L"\\vulkan_%04x_%04x.bin", props.vendorID, props.deviceID);
        pipelineCachePath_ = dir + fileName;

        std::vector<std::uint8_t> initialData;
        HANDLE file = CreateFileW(pipelineCachePath_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER size{};
            if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < (32ll << 20)) {
                initialData.resize(static_cast<std::size_t>(size.QuadPart));
                DWORD read = 0;
                if (!ReadFile(file, initialData.data(), static_cast<DWORD>(size.QuadPart), &read, nullptr) ||
                    read != static_cast<DWORD>(size.QuadPart)) {
                    initialData.clear();
                }
            }
            CloseHandle(file);
        }
        VkPipelineCacheCreateInfo cacheInfo{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        if (!initialData.empty()) {
            cacheInfo.initialDataSize = initialData.size();
            cacheInfo.pInitialData = initialData.data();
        }
        if (vkCreatePipelineCache_(device_, &cacheInfo, nullptr, &pipelineCache_) != VK_SUCCESS &&
            !initialData.empty()) {
            // Incompatible or corrupt disk cache: fall back cleanly to an empty cache.
            VkPipelineCacheCreateInfo emptyInfo{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
            vkCreatePipelineCache_(device_, &emptyInfo, nullptr, &pipelineCache_);
        }
    }

    void SavePipelineCacheToDisk() {
        if (!pipelineCache_ || !vkGetPipelineCacheData_ || !pipelineCacheDirty_ || pipelineCachePath_.empty()) return;
        std::size_t bytes = 0;
        if (vkGetPipelineCacheData_(device_, pipelineCache_, &bytes, nullptr) != VK_SUCCESS ||
            bytes == 0 || bytes > (32ull << 20)) return;
        std::vector<std::uint8_t> data(bytes);
        if (vkGetPipelineCacheData_(device_, pipelineCache_, &bytes, data.data()) != VK_SUCCESS) return;
        HANDLE file = CreateFileW(pipelineCachePath_.c_str(), GENERIC_WRITE, 0, nullptr,
                                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(file, data.data(), static_cast<DWORD>(bytes), &written, nullptr);
            CloseHandle(file);
        }
        pipelineCacheDirty_ = false;
    }
    PFN_vkDestroyPipeline vkDestroyPipeline_ = nullptr;
    PFN_vkCreatePipelineLayout vkCreatePipelineLayout_ = nullptr;
    PFN_vkDestroyPipelineLayout vkDestroyPipelineLayout_ = nullptr;
    PFN_vkCreateSwapchainKHR vkCreateSwapchainKHR_ = nullptr;
    PFN_vkDestroySwapchainKHR vkDestroySwapchainKHR_ = nullptr;
    PFN_vkGetSwapchainImagesKHR vkGetSwapchainImagesKHR_ = nullptr;
    PFN_vkAcquireNextImageKHR vkAcquireNextImageKHR_ = nullptr;
    PFN_vkQueuePresentKHR vkQueuePresentKHR_ = nullptr;
    PFN_vkQueueSubmit vkQueueSubmit_ = nullptr;
    PFN_vkCreateSemaphore vkCreateSemaphore_ = nullptr;
    PFN_vkCreateFence vkCreateFence_ = nullptr;
    PFN_vkWaitForFences vkWaitForFences_ = nullptr;
    PFN_vkResetFences vkResetFences_ = nullptr;
    PFN_vkResetCommandBuffer vkResetCommandBuffer_ = nullptr;
    PFN_vkBeginCommandBuffer vkBeginCommandBuffer_ = nullptr;
    PFN_vkEndCommandBuffer vkEndCommandBuffer_ = nullptr;
    PFN_vkCmdBeginRendering vkCmdBeginRendering_ = nullptr;
    PFN_vkCmdEndRendering vkCmdEndRendering_ = nullptr;
    PFN_vkCmdSetViewport vkCmdSetViewport_ = nullptr;
    PFN_vkCmdSetScissor vkCmdSetScissor_ = nullptr;
    PFN_vkCmdBindPipeline vkCmdBindPipeline_ = nullptr;
    PFN_vkCmdPushConstants vkCmdPushConstants_ = nullptr;
    PFN_vkCmdBindVertexBuffers vkCmdBindVertexBuffers_ = nullptr;
    PFN_vkCmdBindIndexBuffer vkCmdBindIndexBuffer_ = nullptr;
    PFN_vkCmdDrawIndexed vkCmdDrawIndexed_ = nullptr;
    PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier_ = nullptr;
    PFN_vkCmdCopyImageToBuffer vkCmdCopyImageToBuffer_ = nullptr;
    PFN_vkFreeCommandBuffers vkFreeCommandBuffers_ = nullptr;
    PFN_vkDeviceWaitIdle vkDeviceWaitIdle_ = nullptr;
};

} // namespace

std::unique_ptr<IDevice> CreateVulkanDevice(const DeviceDesc& desc, std::string& outError) {
    auto device = std::make_unique<VulkanDevice>();
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

} // namespace black::rhi
