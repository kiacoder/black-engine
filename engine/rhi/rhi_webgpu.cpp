// Black Engine RHI — WebGPU backend (backend #5, WASM-only target).
//
// Article Zero: the browser platform surface is the FIRST-PARTY C ABI
// (rhi_webgpu_abi.h) implemented by tools/browser/webgpu_shim.js on
// navigator.gpu. The emdawnwebgpu Emscripten port is forbidden by the hosting
// contract (§4.2 — it downloads Dawn-derived third-party runtime); this
// backend touches no third-party code.
//
// Modern preview: indexed triangles, present, explicit storage compute and
// scoped GPU-generated argument commands. The renderer does not yet drive the
// indirect path; no full native parity or timeline fence is claimed.
// Fence completion is the shim's queue.onSubmittedWorkDone counter,
// a real async emulation — stronger than WebGL's glFinish, never blocking.
// Resource retirement is queue-tail asynchronous in the shim, including live
// objects at teardown; handles abandoned during recording wait for submit/abort.
//
// Push constants: the contract's single 64-byte block per draw is realized as
// reusable uniform pages with 256-byte-aligned dynamic offsets. Blocks
// accumulate per actual draw and each used page is written before submit.

#include "rhi_webgpu.h"
#include "rhi_slot_table.h"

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

// Preview graphics accepts separate WGSL modules and entry points while
// retaining its fixed position/color and dynamic WVP layout.
constexpr std::size_t kMaxEntryBytes=127;
// Generation-checked slot storage (index 0 = null handle) — same pattern as
// the shipped backends (contract §3.1 tracks graduating this shared type).
using detail::SlotTable;
using detail::InvalidSlotHandle;

// Sixteen aligned slots per page, not per frame. Grow by a page on demand
// and reuse those allocations across queue-ordered frames.
constexpr std::size_t kPushSlotBytes = 256;
constexpr std::size_t kDrawsPerPage = 16;
constexpr std::size_t kUniformPageBytes = kPushSlotBytes * kDrawsPerPage;

class WebGPUDevice final : public IDevice {
public:
    ~WebGPUDevice() override {
        if (!initialized_) return;
        // An unsubmitted frame may still reference retired handles. Discard
        // only this object's recording, then retire everything at queue tail.
        if (commandPending_) AbortOwnedRecording();
        CancelBufferReadbackV1();
        FlushRecordedDestroys();
        buffers_.ForEachLive([](const auto& entry){Retire(Kind::Buffer,entry.shimId);});
        textures_.ForEachLive([](const auto& entry){Retire(entry.sampled?Kind::SampledTexture:Kind::Depth,entry.shimId);});
        shaders_.ForEachLive([](const auto& entry){Retire(Kind::Shader,entry.shimId);});
        pipelines_.ForEachLive([](const auto& entry){Retire(Kind::Pipeline,entry.shimId);});
        computePipelines_.ForEachLive([](const auto& entry){Retire(Kind::Pipeline,entry.shimId);});
        for (const int page : uniformPages_) Retire(Kind::Buffer,static_cast<std::uint32_t>(page));
        if (ownsSurface_) BE_WGPU_ReleaseSurface();
        if (probeSurface_) BE_WGPU_ReleaseInstanceProbeSurface();
    }

    bool Initialize(const DeviceDesc& desc) {
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        if (BE_WGPU_Ready() != 1) {
            CopyShimError();
            if (lastError_.empty()) lastError_ = "WebGPU device not ready (startup pending or failed)";
            return false;
        }
        const int baseline = BE_WGPU_SubmittedFrames();
        if (baseline < 0) return FailText("WebGPU Invalid queue ordinal baseline");
        submittedFrames_ = static_cast<std::uint64_t>(baseline);
        initialized_ = true;
        return true; // uniform pages are allocated lazily on the first draw
    }

    bool InitializeProbe(const DeviceDesc& desc) {
        if(desc.surfaceWidth!=64||desc.surfaceHeight!=64||!Initialize(desc)||
           !BE_WGPU_CreateInstanceProbeSurface(64,64))
            return FailText("WebGPU instance probe surface unavailable");
        probeSurface_=true;return true;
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
    bool SupportsStorageComputeV1() const noexcept override { return true; }
    bool SupportsStorageComputeIndirectV1() const noexcept override { return true; }
    bool SupportsComputeUniformTransferV1() const noexcept override { return true; }
    bool SupportsSampledComputeTextureUploadV1() const noexcept override { return true; }
    bool SupportsSampledColorPreviewV1() const noexcept override { return true; }
    bool SupportsBufferUpdates() const noexcept override { return true; }
    bool SupportsInstanceStream() const noexcept override { return true; }
    bool SupportsCompletionWait() const noexcept override { return false; }
    bool SupportsQueueOrderedInstanceUpdateV1() const noexcept override { return true; }

    // --- IDevice: swap chain -------------------------------------------------
    SwapChainHandle CreateSwapChain(const DeviceDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (probeSurface_) {
            if(desc.surfaceWidth!=width_||desc.surfaceHeight!=height_)
                return FailHandle("CreateSwapChain: verification extent mismatch");
            return SwapChainHandle(Handle{1,1});
        }
        if (ownsSurface_) return FailHandle("CreateSwapChain: preview surface already owned");
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        if (!BE_WGPU_Configure(static_cast<int>(width_), static_cast<int>(height_))) {
            CopyShimError();
            return {};
        }
        ownsSurface_ = true;
        return SwapChainHandle(Handle{1, 1}); // the configured canvas IS the surface
    }

    bool ResizeSwapChain(std::uint32_t width, std::uint32_t height) override {
        if (!initialized_ || probeSurface_ || commandPending_ || !width || !height)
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
        if (!desc.sizeBytes || !desc.usage || (desc.usage&~255u)) return FailHandle("CreateBuffer: zero size or unsupported usage");
        if (desc.residency != MemoryResidency::DeviceLocal &&
            desc.residency != MemoryResidency::HostVisible)
            return FailHandle("CreateBuffer: WebGPU sparse/readback residency unsupported");
        constexpr auto storage=static_cast<std::uint16_t>(BufferUsage::Storage)|
            static_cast<std::uint16_t>(BufferUsage::StorageReadOnly);
        if ((desc.usage&(storage|static_cast<std::uint16_t>(BufferUsage::IndirectArgs))) &&
            (desc.residency!=MemoryResidency::DeviceLocal || desc.sizeBytes%4))
            return FailHandle("CreateBuffer: storage requires aligned DeviceLocal bytes");
        if (desc.persistentMap && desc.residency != MemoryResidency::HostVisible)
            return FailHandle("CreateBuffer: updateable buffers require HostVisible residency");
        if (desc.persistentMap) {
            constexpr auto consumers = static_cast<std::uint16_t>(BufferUsage::Vertex) |
                static_cast<std::uint16_t>(BufferUsage::Index) |
                static_cast<std::uint16_t>(BufferUsage::Uniform);
            constexpr auto allowed = consumers | static_cast<std::uint16_t>(BufferUsage::CopySource) |
                static_cast<std::uint16_t>(BufferUsage::CopyDestination);
            if (!(desc.usage & consumers) || (desc.usage & ~allowed))
                return FailHandle("CreateBuffer: updateable WebGPU buffers require CPU-owned preview usage");
        }
        if (desc.sizeBytes > (std::numeric_limits<std::uint32_t>::max)())
            return FailHandle("CreateBuffer: size exceeds wasm32 ABI");
        const int flags = static_cast<int>(desc.usage);
        const auto size = static_cast<std::uint32_t>(desc.sizeBytes);
        const int id = desc.persistentMap ? BE_WGPU_CreateUpdateableBuffer(size,flags)
                                          : BE_WGPU_CreateBuffer(size,flags);
        if (!id) {
            CopyShimError();
            return {};
        }
        if (desc.initialData) {
            const auto ptr = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(desc.initialData));
            const bool uploaded = desc.persistentMap ? BE_WGPU_UpdateBufferRange(id,0,ptr,size)
                                                     : BE_WGPU_WriteBuffer(id,ptr,size);
            if (!uploaded) {
                CopyShimError();
                Retire(Kind::Buffer,static_cast<std::uint32_t>(id));
                return {};
            }
        }
        try {
            return buffers_.Add(BufferEntry{static_cast<std::uint32_t>(id),size,desc.persistentMap,desc.usage,desc.residency});
        } catch (const std::exception&) {
            Retire(Kind::Buffer,static_cast<std::uint32_t>(id));
            return FailHandle("CreateBuffer: unable to retain WebGPU buffer handle");
        }
    }

    bool UpdateBuffer(BufferHandle handle, std::uint64_t offset, const void* data,
                      std::uint64_t bytes) override {
        if (commandPending_)
            return FailText("UpdateBuffer: complete or abort the pending recording first");
        return WriteUpdateableBuffer(handle,offset,data,bytes);
    }

    bool QueueOrderedInstanceUpdateV1(CommandListHandle command,BufferHandle handle,
                                     std::uint64_t offset,const void* data,std::uint64_t bytes) override {
        const auto* entry=buffers_.Get(handle);
        if(!ValidCommandList(command)||!encoderOpen_||recordingFailed_||
           !entry||!entry->updateable||
           !(entry->usage&static_cast<std::uint16_t>(BufferUsage::Vertex))||
           offset%64||bytes%64||entry->recordedUseEpoch==recordingEpoch_)
            return FailText("QueueOrderedInstanceUpdate: requires unused updateable matrix stream in open recording");
        // Queue writes cannot overwrite earlier submitted reads. Refuse after
        // any binding in this encoder, because writes precede its submission.
        return WriteUpdateableBuffer(handle,offset,data,bytes);
    }

    bool WriteUpdateableBuffer(BufferHandle handle,std::uint64_t offset,const void* data,std::uint64_t bytes) {
        const auto* entry = buffers_.Get(handle);
        if (!entry || !entry->updateable)
            return FailText("UpdateBuffer: invalid or non-updateable WebGPU buffer");
        if (!data || !bytes || offset > entry->logicalBytes ||
            bytes > entry->logicalBytes - offset)
            return FailText("UpdateBuffer: invalid byte range");
        // Writes enter this device's queue after prior submitted draws and
        // before any future recording. Browser proof remains asynchronous.
        if (!BE_WGPU_UpdateBufferRange(static_cast<int>(entry->shimId),
            static_cast<std::uint32_t>(offset),
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(data)),
            static_cast<std::uint32_t>(bytes))) {
            CopyShimError();
            return false;
        }
        return true;
    }

    TextureHandle CreateTexture(const TextureDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if(!ValidateTextureShapeV1(desc)||desc.dimension!=TextureDimensionV1::Texture2D||
           desc.residency!=MemoryResidency::DeviceLocal||desc.width>16384||desc.height>16384)
            return FailHandle("CreateTexture: invalid preview texture shape/residency");
        constexpr auto depthUsage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
        constexpr auto colorUsage=static_cast<std::uint16_t>(TextureUsage::Sampled)|static_cast<std::uint16_t>(TextureUsage::CopyDestination);
        const bool sampled=(desc.format==TextureFormat::RGBA8_Unorm||desc.format==TextureFormat::RGBA8_SRGB)&&desc.usage==colorUsage;
        const bool depth=desc.format==TextureFormat::Depth32_Float&&desc.usage==depthUsage&&desc.mipLevels==1;
        if(!sampled&&!depth)return FailHandle("CreateTexture: only D32 depth or sampled RGBA8 upload supported");
        const int id=sampled?BE_WGPU_CreateSampledTexture2D(desc.width,desc.height,desc.mipLevels,
            desc.format==TextureFormat::RGBA8_SRGB):BE_WGPU_CreateDepth(static_cast<int>(desc.width),static_cast<int>(desc.height));
        if(!id){CopyShimError();return {};}
        try{return textures_.Add(TextureEntry{static_cast<std::uint32_t>(id),desc.width,desc.height,desc.mipLevels,sampled});}
        catch(const std::exception&){Retire(sampled?Kind::SampledTexture:Kind::Depth,static_cast<std::uint32_t>(id));
            return FailHandle("CreateTexture: slot allocation failed");}
    }

    bool TransitionTexture(CommandListHandle cmd,TextureHandle texture,TextureState state) override {
        auto* t=textures_.Get(texture);
        if(!ValidCommandList(cmd)||!encoderOpen_||renderRecording_||!t||!t->sampled||
           (state!=TextureState::CopyDestination&&state!=TextureState::ShaderRead))
            return FailText("TransitionTexture: unsupported preview texture state");
        t->state=state;t->stateEpoch=recordingEpoch_;return true;
    }
    bool CopyBufferToTexture2DMipV1(CommandListHandle cmd,BufferHandle upload,std::uint64_t offset,
                                      std::uint32_t pitch,TextureHandle texture,std::uint32_t mip) override {
        auto* b=buffers_.Get(upload);auto* t=textures_.Get(texture);
        if(!ValidCommandList(cmd)||!encoderOpen_||renderRecording_||recordingFailed_||!b||!t||!t->sampled||
           t->state!=TextureState::CopyDestination||t->stateEpoch!=recordingEpoch_||mip>=t->mips||
           b->residency!=MemoryResidency::HostVisible||b->copyState!=BufferState::CopySource||b->copyEpoch!=recordingEpoch_||
           !(b->usage&static_cast<std::uint16_t>(BufferUsage::CopySource))||offset%512||pitch%256)
            return FailText("CopyBufferToTexture2DMip: invalid resource, state or alignment");
        const std::uint64_t width=(std::max)(1u,t->width>>mip),height=(std::max)(1u,t->height>>mip);
        if(pitch<width*4||offset>b->logicalBytes||height*pitch>b->logicalBytes-offset)
            return FailText("CopyBufferToTexture2DMip: source span too small");
        computeRecording_=true;
        if(!BE_WGPU_CopyBufferToSampledTexture2D(static_cast<int>(b->shimId),static_cast<std::uint32_t>(offset),pitch,
                 static_cast<int>(t->shimId),mip)){CopyShimError();recordingFailed_=true;return false;}
        b->recordedUseEpoch=recordingEpoch_;return true;
    }

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        if (!initialized_) return FailHandle("Device not initialized");
        (void)stageTarget;
        if (stage!=ShaderStage::Vertex&&stage!=ShaderStage::Pixel&&stage!=ShaderStage::Compute)
            return FailHandle("CreateShader: invalid WGSL stage");
        if (!source || !sourceSize || sourceSize>(std::numeric_limits<std::uint32_t>::max)())
            return FailHandle("CreateShader: invalid source span");
        if(!entryPoint)return FailHandle("CreateShader: missing WGSL entry point");
        ShaderEntry entry{};entry.stage=stage;
        const auto first=[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';};
        for(;entry.entryBytes<entry.entry.size();++entry.entryBytes) {
            const char c=entryPoint[entry.entryBytes];
            if(c=='\0')break;
            if(!first(c)&&!(entry.entryBytes&&c>='0'&&c<='9'))
                return FailHandle("CreateShader: unsupported WGSL entry name");
            entry.entry[entry.entryBytes]=c;
        }
        if(!entry.entryBytes||(entry.entryBytes==entry.entry.size()&&entryPoint[entry.entryBytes]!='\0'))
            return FailHandle("CreateShader: WGSL entry name outside preview limit");
        const char* text=static_cast<const char*>(source);
        auto length=static_cast<std::uint32_t>(sourceSize);
        if(text[length-1]=='\0')--length; // tolerate a single trailing C NUL
        if(!length||std::memchr(text,'\0',length))
            return FailHandle("CreateShader: WGSL must be nonempty NUL-free UTF-8");
        const int id = BE_WGPU_CreateShaderModule(
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(text)),length);
        if (!id) {
            CopyShimError();
            return {};
        }
        // WGSL compilation is asynchronous in WebGPU: the module handle is
        // live, but errors surface via the device-error path and the harness
        // verification (contract §9 — sources are drafts until validated).
        entry.shimId=static_cast<std::uint32_t>(id);
        try { return shaders_.Add(std::move(entry)); }
        catch(const std::exception&) {
            Retire(Kind::Shader,static_cast<std::uint32_t>(id));
            return FailHandle("CreateShader: slot allocation failed");
        }
    }

    PipelineHandle CreatePipeline(const PipelineDesc& desc) override {
        return CreatePreviewPipeline(desc,false);
    }
    PipelineHandle CreateInstancePipelineV1(const PipelineDesc& desc) override {
        return CreatePreviewPipeline(desc,true);
    }
    PipelineHandle CreatePreviewPipeline(const PipelineDesc& desc,bool instanced) {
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
        const ShaderEntry* vertex = shaders_.Get(desc.vertexShader);
        const ShaderEntry* pixel = shaders_.Get(desc.pixelShader);
        if (!vertex || !pixel || vertex->stage!=ShaderStage::Vertex||pixel->stage!=ShaderStage::Pixel)
            return FailHandle("CreatePipeline: invalid or mismatched shader stage handles");
        const bool textured=desc.sampledColorTextureV1&&desc.texcoordStreamV1&&!instanced;
        if((desc.sampledColorTextureV1||desc.texcoordStreamV1)&&!textured)
            return FailHandle("CreatePipeline: textured preview needs UV0 and ordinary pipeline");
        // The richer source path does not imply support for arbitrary
        // layouts, depth-only passes or production material permutations.
        if(desc.renderTargetCount!=1||!desc.depthTest||!desc.depthWrite||
           (desc.renderTargetFormats[0]!=TextureFormat::Unknown&&desc.renderTargetFormats[0]!=TextureFormat::RGBA8_Unorm)||
           (desc.depthFormat!=TextureFormat::Unknown&&desc.depthFormat!=TextureFormat::Depth32_Float)||
           desc.directionalLightingV1||desc.normalStreamV1||desc.tangentStreamV1||
           desc.normalMatrixV1||desc.tangentFrameV1||desc.materialV1||
           desc.depthAlphaTestV1||desc.cullModeV1!=GraphicsCullModeV1::None||
           desc.blendModeV1!=GraphicsBlendModeV1::Opaque)
            return FailHandle("CreatePipeline: unsupported WebGPU preview layout or raster state");
        const auto create=textured?BE_WGPU_CreateTexturedPipelineStages:instanced?BE_WGPU_CreateInstancePipelineStages:BE_WGPU_CreatePipelineStages;
        const int id=create(static_cast<int>(vertex->shimId),static_cast<int>(pixel->shimId),
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(vertex->entry.data())),vertex->entryBytes,
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(pixel->entry.data())),pixel->entryBytes);
        if (!id) {
            CopyShimError();
            return {};
        }
        try { return pipelines_.Add(PipelineEntry{static_cast<std::uint32_t>(id),instanced,textured}); }
        catch(const std::exception&) {
            Retire(Kind::Pipeline,static_cast<std::uint32_t>(id));
            return FailHandle("CreatePipeline: slot allocation failed");
        }
    }

    // Release through an actual asynchronous queue-tail observation. An
    // object removed while recording must remain alive until that encoder is
    // submitted or aborted, including after EndCommandList.
    using IDevice::Destroy;
    void Destroy(TextureHeapHandle handle) override {
        if (handle) lastError_ = "Destroy: texture heaps unsupported by this backend";
    }
    void Destroy(ComputePipelineHandle handle) override { DestroyEntry<ComputeEntry>(computePipelines_,handle,Kind::Pipeline); }
    void Destroy(BufferHandle handle) override { DestroyEntry<BufferEntry>(buffers_,handle,Kind::Buffer); }
    void Destroy(TextureHandle handle) override { const auto* t=textures_.Get(handle);if(t)DestroyEntry<TextureEntry>(textures_,handle,t->sampled?Kind::SampledTexture:Kind::Depth); }
    void Destroy(ShaderHandle handle) override { DestroyEntry<ShaderEntry>(shaders_,handle,Kind::Shader); }
    void Destroy(PipelineHandle handle) override { DestroyEntry<PipelineEntry>(pipelines_,handle,Kind::Pipeline); }

    // Standalone storage compute, deliberately separate from render passes.
    // The full native compute/indirect capability remains false.
    ComputePipelineHandle CreateComputePipeline(const ComputePipelineDesc& desc) override {
        const auto* shader=shaders_.Get(desc.computeShader);
        if(!shader||shader->stage!=ShaderStage::Compute||!desc.storageBindings||
           !desc.storageBindingCount||desc.storageBindingCount>8)
            return FailHandle("CreateComputePipeline: invalid storage-only layout");
        ComputeEntry entry{};entry.count=desc.storageBindingCount;
        std::array<std::uint32_t,16> layout{};
        for(std::uint32_t i=0;i<entry.count;++i){
            const auto& b=desc.storageBindings[i];
            if((b.sampledTexture2D&&b.uniformBuffer)||((b.sampledTexture2D||b.uniformBuffer)&&b.access!=StorageBufferAccess::ReadOnly)||b.binding>=8||
               static_cast<unsigned>(b.access)>static_cast<unsigned>(StorageBufferAccess::ReadWrite))
                return FailHandle("CreateComputePipeline: unsupported binding");
            for(std::uint32_t j=0;j<i;++j)if(entry.layout[j].binding==b.binding)
                return FailHandle("CreateComputePipeline: duplicate binding");
            entry.layout[i]=b;layout[i*2]=b.binding;
            layout[i*2+1]=b.sampledTexture2D?3u:b.uniformBuffer?2u:b.access==StorageBufferAccess::ReadOnly?0u:1u;
        }
        const int id=BE_WGPU_CreateStorageComputePipeline(static_cast<int>(shader->shimId),
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(shader->entry.data())),shader->entryBytes,
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(layout.data())),entry.count);
        if(!id){CopyShimError();return {};}
        entry.shimId=static_cast<std::uint32_t>(id);
        try{return computePipelines_.Add(std::move(entry));}
        catch(const std::exception&){Retire(Kind::Pipeline,entry.shimId);return FailHandle("Compute pipeline slot allocation failed");}
    }
    bool BindComputePipeline(CommandListHandle cmd,ComputePipelineHandle pipeline) override {
        if(!ValidCommandList(cmd)||!encoderOpen_||renderRecording_||!computePipelines_.Get(pipeline))
            return FailText("BindComputePipeline: invalid standalone recording or pipeline");
        computePipeline_=pipeline;computeBindings_={};computeDispatched_=false;return true;
    }
    bool BindStorageBuffer(CommandListHandle cmd,std::uint32_t binding,BufferHandle buffer,
                           std::uint64_t offset,std::uint64_t bytes) override {
        const auto* pipeline=computePipelines_.Get(computePipeline_);
        const auto* b=buffers_.Get(buffer);
        if(!ValidCommandList(cmd)||!encoderOpen_||renderRecording_||computeDispatched_||!pipeline||!b||
           b->updateable||!bytes||offset%256||bytes%4||offset>b->logicalBytes||bytes>b->logicalBytes-offset)
            return FailText("BindStorageBuffer: invalid handle, alignment, range or frozen bindings");
        for(std::uint32_t i=0;i<pipeline->count;++i)if(pipeline->layout[i].binding==binding){
            if(pipeline->layout[i].uniformBuffer||pipeline->layout[i].sampledTexture2D)return FailText("BindStorageBuffer: binding is not storage");
            const bool read=pipeline->layout[i].access==StorageBufferAccess::ReadOnly;
            const auto allowed=static_cast<std::uint16_t>(BufferUsage::Storage) |
                (read?static_cast<std::uint16_t>(BufferUsage::StorageReadOnly):0u);
            if(!(b->usage&allowed))return FailText("BindStorageBuffer: incompatible usage");
            computeBindings_[i]={buffer,static_cast<std::uint32_t>(offset),static_cast<std::uint32_t>(bytes)};
            return true;
        }
        return FailText("BindStorageBuffer: unknown binding");
    }
    bool BindComputeUniformBuffer(CommandListHandle cmd,std::uint32_t binding,BufferHandle buffer) override {
        const auto* pipeline=computePipelines_.Get(computePipeline_);const auto* b=buffers_.Get(buffer);
        if(!ValidCommandList(cmd)||!encoderOpen_||renderRecording_||computeDispatched_||!pipeline||!b||
           !(b->usage&static_cast<std::uint16_t>(BufferUsage::Uniform))||!b->logicalBytes||b->logicalBytes%4)
            return FailText("BindComputeUniformBuffer: invalid whole uniform buffer");
        for(std::uint32_t i=0;i<pipeline->count;++i)if(pipeline->layout[i].binding==binding&&pipeline->layout[i].uniformBuffer){
            computeBindings_[i]={buffer,0,b->logicalBytes};return true;
        }
        return FailText("BindComputeUniformBuffer: unknown uniform binding");
    }
    bool BindComputeSampledTexture2D(CommandListHandle cmd,std::uint32_t binding,TextureHandle texture) override {
        const auto* p=computePipelines_.Get(computePipeline_);const auto* t=textures_.Get(texture);
        if(!ValidCommandList(cmd)||!encoderOpen_||renderRecording_||computeDispatched_||!p||!t||!t->sampled||
           t->stateEpoch!=recordingEpoch_||t->state!=TextureState::ShaderRead)
            return FailText("BindComputeSampledTexture2D: invalid texture or state");
        for(std::uint32_t i=0;i<p->count;++i)if(p->layout[i].binding==binding&&p->layout[i].sampledTexture2D){
            computeBindings_[i]={{},0,0,texture};return true;
        }
        return FailText("BindComputeSampledTexture2D: unknown sampled binding");
    }
    bool Dispatch(CommandListHandle cmd,std::uint32_t x,std::uint32_t y,std::uint32_t z) override {
        if(!x||!y||!z)return FailText("Dispatch: empty dimensions");
        return DispatchStorage(cmd,x,y,z,{},0);
    }
    bool TransitionBuffer(CommandListHandle cmd,BufferHandle buffer,BufferState state) override {
        auto* b=buffers_.Get(buffer);
        if(!ValidCommandList(cmd)||!encoderOpen_||renderRecording_||!b)
            return FailText("TransitionBuffer: invalid compute/transfer recording or resource");
        if(state==BufferState::CopySource||state==BufferState::CopyDestination){
            const auto usage=state==BufferState::CopySource?BufferUsage::CopySource:BufferUsage::CopyDestination;
            if(!(b->usage&static_cast<std::uint16_t>(usage))||(state==BufferState::CopyDestination&&b->updateable))
                return FailText("TransitionBuffer: copy usage or CPU-shadow ownership mismatch");
            b->indirectEpoch=0;b->copyEpoch=recordingEpoch_;b->copyState=state;return true;
        }
        if(b->updateable)return FailText("TransitionBuffer: unsupported CPU-owned state");
        if(state==BufferState::IndirectArgument){
            if(!(b->usage&static_cast<std::uint16_t>(BufferUsage::IndirectArgs)))
                return FailText("TransitionBuffer: indirect usage required");
            b->copyEpoch=0;b->indirectEpoch=recordingEpoch_;return true;
        }
        const bool read=state==BufferState::StorageRead;
        if(!read&&state!=BufferState::StorageWrite&&state!=BufferState::StorageReadWrite)
            return FailText("TransitionBuffer: unsupported preview state");
        if(!(b->usage&(static_cast<std::uint16_t>(BufferUsage::Storage)|
            (read?static_cast<std::uint16_t>(BufferUsage::StorageReadOnly):0u))))
            return FailText("TransitionBuffer: incompatible storage usage");
        b->indirectEpoch=0;b->copyEpoch=0;return true;
    }
    bool DispatchIndirect(CommandListHandle cmd,BufferHandle args,std::uint64_t offset) override {
        const auto* b=buffers_.Get(args);
        if(!b||b->indirectEpoch!=recordingEpoch_||!(b->usage&static_cast<std::uint16_t>(BufferUsage::IndirectArgs))||
           offset%4||offset>b->logicalBytes||sizeof(DispatchIndirectArgs)>b->logicalBytes-offset)
            return FailText("DispatchIndirect: invalid argument state, usage or span");
        return DispatchStorage(cmd,0,0,0,args,static_cast<std::uint32_t>(offset));
    }
    bool DispatchStorage(CommandListHandle cmd,std::uint32_t x,std::uint32_t y,std::uint32_t z,BufferHandle args,std::uint32_t argsOffset) {
        const auto* p=computePipelines_.Get(computePipeline_);
        if(!ValidCommandList(cmd)||!encoderOpen_||recordingFailed_||renderRecording_||!p)
            return FailText("Dispatch: invalid standalone compute recording");
        std::array<std::uint32_t,24> bindings{};
        for(std::uint32_t i=0;i<p->count;++i){
            const auto& b=computeBindings_[i];
            if(p->layout[i].sampledTexture2D){
                const auto* t=textures_.Get(b.texture);
                if(!t||!t->sampled||t->state!=TextureState::ShaderRead||t->stateEpoch!=recordingEpoch_)
                    return FailText("Dispatch: missing or stale sampled texture state");
                bindings[i*3]=t->shimId;continue;
            }
            auto* e=buffers_.Get(b.buffer);
            if(!e)return FailText("Dispatch: missing or stale storage buffer");
            for(std::uint32_t j=0;j<i;++j)if(b.buffer==computeBindings_[j].buffer&&
                (p->layout[i].access!=StorageBufferAccess::ReadOnly||p->layout[j].access!=StorageBufferAccess::ReadOnly))
                return FailText("Dispatch: writable storage alias unsupported");
            if(args&&args==b.buffer&&p->layout[i].access!=StorageBufferAccess::ReadOnly)
                return FailText("DispatchIndirect: writable argument alias");
            bindings[i*3]=e->shimId;bindings[i*3+1]=b.offset;bindings[i*3+2]=b.bytes;
        }
        computeRecording_=true;
        const auto ptr=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(bindings.data()));
        const auto* argument=buffers_.Get(args);
        const bool dispatched=argument?BE_WGPU_DispatchStorageComputeIndirect(static_cast<int>(p->shimId),ptr,p->count,
            static_cast<int>(argument->shimId),argsOffset):BE_WGPU_DispatchStorageCompute(static_cast<int>(p->shimId),ptr,p->count,x,y,z);
        if(!dispatched){
            CopyShimError();recordingFailed_=true;return false;
        }
        for(std::uint32_t i=0;i<p->count;++i){
            if(p->layout[i].sampledTexture2D)continue;
            auto* b=buffers_.Get(computeBindings_[i].buffer);
            b->recordedUseEpoch=recordingEpoch_;
            if(p->layout[i].access!=StorageBufferAccess::ReadOnly){b->indirectEpoch=0;b->copyEpoch=0;}
        }
        computeDispatched_=true;return true;
    }

    bool CopyBuffer(CommandListHandle cmd,BufferHandle source,std::uint64_t sourceOffset,
                    BufferHandle destination,std::uint64_t destinationOffset,std::uint64_t bytes) override {
        auto* src=buffers_.Get(source);auto* dst=buffers_.Get(destination);
        if(!ValidCommandList(cmd)||!encoderOpen_||renderRecording_||recordingFailed_||!src||!dst||source==destination||
           src->copyEpoch!=recordingEpoch_||dst->copyEpoch!=recordingEpoch_||
           src->copyState!=BufferState::CopySource||dst->copyState!=BufferState::CopyDestination||dst->updateable||
           !bytes||sourceOffset%4||destinationOffset%4||bytes%4||sourceOffset>src->logicalBytes||
           bytes>src->logicalBytes-sourceOffset||destinationOffset>dst->logicalBytes||bytes>dst->logicalBytes-destinationOffset)
            return FailText("CopyBuffer: invalid copy state, ownership or aligned range");
        computeRecording_=true;
        if(!BE_WGPU_CopyBufferRange(static_cast<int>(src->shimId),static_cast<std::uint32_t>(sourceOffset),
            static_cast<int>(dst->shimId),static_cast<std::uint32_t>(destinationOffset),static_cast<std::uint32_t>(bytes))){
            CopyShimError();recordingFailed_=true;return false;
        }
        src->recordedUseEpoch=recordingEpoch_;dst->recordedUseEpoch=recordingEpoch_;return true;
    }
    bool BeginBufferReadbackV1(BufferHandle source,std::uint64_t offset,std::uint64_t bytes) override {
        const auto* src=buffers_.Get(source);
        if(!initialized_||recordingOwner_||readbackId_||!src||!(src->usage&static_cast<std::uint16_t>(BufferUsage::CopySource))||
           !bytes||offset%4||bytes%4||bytes>16u*1024u*1024u||offset>src->logicalBytes||bytes>src->logicalBytes-offset)
            return FailText("BeginBufferReadback: invalid range, copy usage or active request");
        const int request=BE_WGPU_BeginBufferReadback(static_cast<int>(src->shimId),static_cast<std::uint32_t>(offset),static_cast<std::uint32_t>(bytes));
        if(request<=0){CopyShimError();return false;}
        readbackId_=request;readbackBytes_=static_cast<std::uint32_t>(bytes);
        const int ordinal=BE_WGPU_SubmittedFrames();if(ordinal>0)submittedFrames_=static_cast<std::uint64_t>(ordinal);
        return true;
    }
    int PollBufferReadbackV1(void* dst,std::uint64_t bytes) override {
        if(!readbackId_||!dst||bytes!=readbackBytes_)return -2;
        const int result=BE_WGPU_PollBufferReadback(readbackId_,
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(dst)),readbackBytes_);
        if(result==1||result==-1){readbackId_=0;readbackBytes_=0;}
        if(result<0)CopyShimError();
        return result;
    }
    void CancelBufferReadbackV1() override {
        if(readbackId_)BE_WGPU_CancelBufferReadback(readbackId_);
        readbackId_=0;readbackBytes_=0;
    }

    // --- IDevice: command encoding ------------------------------------------
    CommandListHandle BeginCommandList() override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (commandPending_ || recordingOwner_) return FailHandle("BeginCommandList: shared encoder already owned");
        if(recordingEpoch_==(std::numeric_limits<std::uint64_t>::max)())
            return FailHandle("BeginCommandList: recording epoch exhausted");
        ++recordingEpoch_;
        recordingOwner_=this;
        encoderOpen_ = true;
        commandPending_ = true;
        recordingFailed_ = false;
        pushConstantsValid_ = false;
        selectedPipeline_={};instanceBuffer_={};indexBuffer_={};vertexBuffer_={};uvBuffer_={};sampledColor_={};
        computePipeline_={};computeBindings_={};computeDispatched_=false;computeRecording_=false;renderRecording_=false;renderPassActive_=false;
        pushStaging_.clear();
        return CommandListHandle(Handle{1, 1});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        if (!ValidCommandList(handle) || !encoderOpen_ || renderRecording_ ||
            (!ownsSurface_&&!probeSurface_) || target != SwapChainHandle(Handle{1, 1}) || !depth)
            return FailText("BeginRenderPass: invalid command list or targets");
        const TextureEntry* depthEntry = textures_.Get(depth);
        if (!depthEntry||depthEntry->sampled) return FailText("BeginRenderPass: invalid depth texture");
        const int depthId = static_cast<int>(depthEntry->shimId);
        const auto begin=probeSurface_?BE_WGPU_BeginInstanceProbeFrame:BE_WGPU_BeginFrame;
        if (!begin(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(clearColor)), depthId,
                               static_cast<int>(width_), static_cast<int>(height_))) {
            CopyShimError();recordingFailed_=true;
            return false;
        }
        renderRecording_=true;renderPassActive_=true;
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
        if (!entry) { lastError_ = "SetPipeline: invalid pipeline"; recordingFailed_=true; return; }
        selectedPipeline_=pipelineHandle;uvBuffer_={};sampledColor_={};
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
        if (stride != sizeof(float) * 6) { lastError_ = "BindVertexBuffer: fixed 24-byte layout expected"; recordingFailed_=true; return; }
        BufferEntry* entry = buffers_.Get(buffer);
        if (!entry||!(entry->usage&static_cast<std::uint16_t>(BufferUsage::Vertex))) {
            lastError_ = "BindVertexBuffer: invalid handle or usage"; recordingFailed_=true; return;
        }
        entry->recordedUseEpoch=recordingEpoch_;
        vertexBuffer_=buffer;
        BE_WGPU_SetVertexBuffer(static_cast<int>(entry->shimId));
    }

    void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) override {
        if (!ValidCommandList(handle)) return;
        BufferEntry* entry = buffers_.Get(buffer);
        if (!entry||!(entry->usage&static_cast<std::uint16_t>(BufferUsage::Index))) {
            lastError_ = "BindIndexBuffer: invalid handle or usage"; recordingFailed_=true; return;
        }
        entry->recordedUseEpoch=recordingEpoch_;
        indexBuffer_=buffer;
        BE_WGPU_SetIndexBuffer(static_cast<int>(entry->shimId));
    }

    bool BindTexcoordBufferV1(CommandListHandle cmd,BufferHandle buffer,std::uint32_t stride) override {
        const auto* pipeline=pipelines_.Get(selectedPipeline_);auto* b=buffers_.Get(buffer);
        if(!ValidCommandList(cmd)||!encoderOpen_||!renderPassActive_||!pipeline||!pipeline->textured||
           !b||stride!=8||b->logicalBytes<8||!(b->usage&static_cast<std::uint16_t>(BufferUsage::Vertex)))
            return FailText("BindTexcoordBuffer: invalid textured UV0 stream");
        b->recordedUseEpoch=recordingEpoch_;uvBuffer_=buffer;return true;
    }
    bool BindSampledColorTextureV1(CommandListHandle cmd,TextureHandle texture) override {
        const auto* pipeline=pipelines_.Get(selectedPipeline_);const auto* t=textures_.Get(texture);
        if(!ValidCommandList(cmd)||!encoderOpen_||!renderPassActive_||!pipeline||!pipeline->textured||
           !t||!t->sampled||t->stateEpoch!=recordingEpoch_||t->state!=TextureState::ShaderRead)
            return FailText("BindSampledColorTexture: invalid texture, pipeline or ShaderRead declaration");
        sampledColor_=texture;return true;
    }
    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        RecordDraw(handle,indexCount,1,0,false);
    }

    void RecordDraw(CommandListHandle handle,std::uint32_t indexCount,std::uint32_t instanceCount,
                    std::uint32_t firstInstance,bool instanced) {
        if (!ValidCommandList(handle) || !encoderOpen_ || !renderPassActive_ || recordingFailed_) return;
        const auto* pipeline=pipelines_.Get(selectedPipeline_);
        const auto* index=buffers_.Get(indexBuffer_);
        const auto* vertex=buffers_.Get(vertexBuffer_);
        const auto* instances=buffers_.Get(instanceBuffer_);
        const auto* uv=buffers_.Get(uvBuffer_);const auto* color=textures_.Get(sampledColor_);
        if(!pipeline||pipeline->instanced!=instanced||!index||!vertex||
           static_cast<std::uint64_t>(indexCount)*4>index->logicalBytes||
           (pipeline->textured&&(!uv||!color||instanceCount!=1||firstInstance||
             color->stateEpoch!=recordingEpoch_||color->state!=TextureState::ShaderRead||
             uv->logicalBytes/8<vertex->logicalBytes/24))||
           (instanced&&(!instances||!instanceCount||firstInstance>=instances->logicalBytes/64||
             instanceCount>instances->logicalBytes/64-firstInstance))) {
            lastError_="DrawIndexed: invalid WebGPU pipeline, handle or instance/index range";
            recordingFailed_=true;return;
        }
        if (!pushConstantsValid_ || indexCount == 0 || !instanceCount ||
            instanceCount>static_cast<std::uint32_t>((std::numeric_limits<int>::max)()) ||
            indexCount > static_cast<std::uint32_t>((std::numeric_limits<int>::max)()) ||
            pushStaging_.size() > pushStaging_.max_size() - kPushSlotBytes) {
            lastError_ = "DrawIndexed: invalid constants or draw extent";
            recordingFailed_ = true;
            return;
        }
        int page=0,offset=0;
        if(!StageDrawConstants(page,offset))return;
        const bool ok=pipeline->textured?BE_WGPU_DrawIndexedTextured(static_cast<int>(indexCount),
            static_cast<int>(uv->shimId),static_cast<int>(color->shimId),page,offset):
            (instanced||instanceCount>1)?BE_WGPU_DrawIndexedInstanced(static_cast<int>(indexCount),
            static_cast<int>(instanceCount),static_cast<int>(firstInstance),
            instances?static_cast<int>(instances->shimId):0,page,offset)
            :BE_WGPU_DrawIndexed(static_cast<int>(indexCount),page,offset);
        if(!ok){CopyShimError();recordingFailed_=true;}
    }

    bool DrawIndexedIndirect(CommandListHandle cmd,BufferHandle args,std::uint64_t offset,
                             std::uint32_t count,std::uint32_t stride) override {
        const auto* p=pipelines_.Get(selectedPipeline_);const auto* b=buffers_.Get(args);
        if(!ValidCommandList(cmd)||!encoderOpen_||!renderPassActive_||recordingFailed_||!p||p->instanced||p->textured||
           !buffers_.Get(indexBuffer_)||!buffers_.Get(vertexBuffer_)||!b||
           !(b->usage&static_cast<std::uint16_t>(BufferUsage::IndirectArgs))||b->indirectEpoch!=recordingEpoch_||
           !count||count>1024||stride!=sizeof(DrawIndexedIndirectArgs)||offset%4||
           offset>b->logicalBytes||static_cast<std::uint64_t>(count)*stride>b->logicalBytes-offset)
            return FailText("DrawIndexedIndirect: invalid preview pass, argument state or span");
        int page=0,uniformOffset=0;if(!StageDrawConstants(page,uniformOffset))return false;
        if(!BE_WGPU_DrawIndexedIndirect(static_cast<int>(b->shimId),static_cast<std::uint32_t>(offset),count,page,uniformOffset)){
            CopyShimError();recordingFailed_=true;return false;
        }
        return true;
    }
    bool StageDrawConstants(int& page,int& pageOffsetOut) {
        if(!pushConstantsValid_||pushStaging_.size()>pushStaging_.max_size()-kPushSlotBytes){
            recordingFailed_=true;return FailText("Draw: invalid push constants");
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
                return false;
            }
            try { uniformPages_.push_back(page); }
            catch(const std::exception&) {
                Retire(Kind::Buffer,static_cast<std::uint32_t>(page));
                lastError_="DrawIndexed: uniform page allocation failed";recordingFailed_=true;return false;
            }
        }
        try { pushStaging_.resize(offset + kPushSlotBytes, 0); }
        catch(const std::exception&) {
            lastError_="DrawIndexed: uniform staging allocation failed";recordingFailed_=true;return false;
        }
        std::memcpy(pushStaging_.data() + offset, currentPushConstants_.data(),
                    currentPushConstants_.size());
        page=uniformPages_[pageIndex];pageOffsetOut=static_cast<int>(pageOffset);return true;
    }

    void BindInstanceBuffer(CommandListHandle handle, BufferHandle buffer, std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        if(!buffer){instanceBuffer_={};return;}
        auto* entry=buffers_.Get(buffer);
        if(!entry||stride!=64||entry->logicalBytes<64||
           !(entry->usage&static_cast<std::uint16_t>(BufferUsage::Vertex))) {
            instanceBuffer_={};recordingFailed_=true;
            lastError_="BindInstanceBuffer: invalid WebGPU 64-byte matrix stream";return;
        }
        entry->recordedUseEpoch=recordingEpoch_;
        instanceBuffer_=buffer;
    }

    void DrawIndexedInstanced(CommandListHandle handle, std::uint32_t indexCount,
                              std::uint32_t instanceCount,
                              std::uint32_t firstInstance = 0) override {
        if (!ValidCommandList(handle) || !instanceCount || recordingFailed_) return;
        const auto* pipeline=pipelines_.Get(selectedPipeline_);
        if(pipeline&&pipeline->instanced) {
            RecordDraw(handle,indexCount,instanceCount,firstInstance,true);
            return;
        }
        // Preserve the old repeat-draw fallback for an ordinary pipeline,
        // but never silently ignore a real stream or nonzero firstInstance.
        if(firstInstance||instanceBuffer_||!pipeline) {
            recordingFailed_=true;lastError_="DrawIndexedInstanced: explicit WebGPU instance pipeline required";return;
        }
        RecordDraw(handle,indexCount,instanceCount,0,false);
    }

    void EndRenderPass(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        BE_WGPU_EndFrame();renderPassActive_=false;
    }

    void EndCommandList(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        encoderOpen_ = false;
    }

    bool AbortCommandList(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return FailText("AbortCommandList: invalid recording");
        AbortOwnedRecording();
        return true;
    }

    // --- IDevice: submission & synchronization -------------------------------
    std::uint64_t Submit(CommandListHandle handle) override {
        if (!ValidCommandList(handle) || encoderOpen_) { lastError_ = "Submit: invalid or open command list"; return 0; }
        if (recordingFailed_) {
            AbortOwnedRecording();
            return 0;
        }
        for (std::size_t offset = 0, page = 0; offset < pushStaging_.size();
             offset += kUniformPageBytes, ++page) {
            const std::size_t bytes = (std::min)(kUniformPageBytes, pushStaging_.size() - offset);
            if (!BE_WGPU_WriteBuffer(uniformPages_[page],
                static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(pushStaging_.data() + offset)),
                static_cast<std::uint32_t>(bytes))) {
                CopyShimError();
                AbortOwnedRecording();
                return 0;
            }
        }
        const int ordinal = renderRecording_ ? BE_WGPU_Submit() : computeRecording_ ? BE_WGPU_SubmitStorageCompute() : 0;
        if (ordinal <= 0) {
            CopyShimError();
            AbortOwnedRecording();
            return 0;
        }
        submittedFrames_ = static_cast<std::uint64_t>(ordinal);
        commandPending_ = false;recordingOwner_=nullptr;
        FlushRecordedDestroys();
        return submittedFrames_;
    }

    std::uint64_t Signal() override {
        if (!initialized_ || commandPending_) {
            FailText("Signal: device not ready or command recording open");
            return 0;
        }
        const int ordinal = BE_WGPU_Signal();
        if (ordinal <= 0) {
            CopyShimError();
            return 0;
        }
        submittedFrames_ = static_cast<std::uint64_t>(ordinal);
        return submittedFrames_;
    }

    std::uint64_t CompletedValue() const override {
        // Real async completion: the shim's onSubmittedWorkDone counter, read
        // through a const-cast because completion advances from JS callbacks.
        return const_cast<WebGPUDevice*>(this)->ReadCompleted();
    }

    bool WaitForValue(std::uint64_t fenceValue) override {
        // Honest emulation (Modern tier does not claim timeline fences): the
        // WebGPU main thread cannot block on a promise. Report current
        // completion; callers poll — the engine's retirement sweeps already do.
        if (fenceValue && fenceValue <= submittedFrames_ && ReadCompleted() >= fenceValue) return true;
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
    enum class Kind { Buffer, Depth, Shader, Pipeline, SampledTexture };
    struct PendingDestroy { Kind kind; std::uint32_t shimId; };

    struct BufferEntry {
        std::uint32_t shimId=0,logicalBytes=0;
        bool updateable=false;
        std::uint16_t usage=0;
        MemoryResidency residency=MemoryResidency::DeviceLocal;
        std::uint64_t recordedUseEpoch=0,indirectEpoch=0,copyEpoch=0;
        BufferState copyState=BufferState::Undefined;
    };
    struct TextureEntry {std::uint32_t shimId=0,width=0,height=0,mips=1;bool sampled=false;
        TextureState state=TextureState::Undefined;std::uint64_t stateEpoch=0;};
    struct ShaderEntry {
        std::uint32_t shimId=0,entryBytes=0;
        ShaderStage stage=ShaderStage::Vertex;
        std::array<char,kMaxEntryBytes> entry{};
    };
    struct PipelineEntry { std::uint32_t shimId=0; bool instanced=false,textured=false; };
    struct ComputeEntry {std::uint32_t shimId=0,count=0;std::array<ComputeStorageBindingDesc,8> layout{};};
    struct ComputeBinding {BufferHandle buffer{};std::uint32_t offset=0,bytes=0;TextureHandle texture{};};
    SlotTable<ComputeEntry,ComputePipelineHandle> computePipelines_;
    ComputePipelineHandle computePipeline_{};
    std::array<ComputeBinding,8> computeBindings_{};
    bool computeDispatched_=false,computeRecording_=false,renderRecording_=false,renderPassActive_=false;
    int readbackId_=0;std::uint32_t readbackBytes_=0;

    bool ValidCommandList(CommandListHandle handle) const {
        return initialized_ && commandPending_ && recordingOwner_==this && handle == CommandListHandle(Handle{1, 1});
    }
    bool FailText(const char* text) { lastError_ = text; return false; }
    InvalidSlotHandle FailHandle(const char* text) { lastError_ = text; return {}; }

    void CopyShimError() {
        char buffer[512]{};
        const int written = BE_WGPU_CopyLastError(buffer, sizeof(buffer));
        if (written > 0) lastError_ = std::string(buffer, static_cast<std::size_t>(written - 1));
    }

    std::uint64_t ReadCompleted() {
        const int completed = BE_WGPU_CompletedFrames();
        if (completed <= 0) return 0;
        return submittedFrames_ < static_cast<std::uint64_t>(completed)
                   ? submittedFrames_ // defensive: never claim beyond submitted
                   : static_cast<std::uint64_t>(completed);
    }

    static void Retire(Kind kind,std::uint32_t id) noexcept {
        if(id)BE_WGPU_RetireResource(static_cast<int>(kind),static_cast<int>(id));
    }
    void FlushRecordedDestroys() noexcept {
        for(const auto& item:pendingDestroys_)Retire(item.kind,item.shimId);
        pendingDestroys_.clear();
    }
    void AbortOwnedRecording() noexcept {
        BE_WGPU_AbortFrame();
        commandPending_=false;encoderOpen_=false;recordingFailed_=false;
        if(recordingOwner_==this)recordingOwner_=nullptr;
        pushStaging_.clear();
        FlushRecordedDestroys();
    }
    template<class Entry,class Table,class H>
    void DestroyEntry(Table& table,H handle,Kind kind) {
        if(!table.Get(handle))return;
        try {
            // Reserve before Take so allocation failure cannot lose ownership
            // of a handle referenced by an unsubmitted encoder.
            if(commandPending_&&pendingDestroys_.size()==pendingDestroys_.capacity()) {
                const auto capacity=pendingDestroys_.capacity(),limit=pendingDestroys_.max_size();
                if(capacity==limit){FailText("Destroy: retirement capacity exhausted");return;}
                pendingDestroys_.reserve(capacity>limit/2?limit:capacity?capacity*2:1);
            }
            Entry entry;
            if(!table.Take(handle,entry))return;
            if(commandPending_)pendingDestroys_.push_back({kind,entry.shimId});
            else Retire(kind,entry.shimId);
        } catch(const std::exception&) {
            FailText("Destroy: unable to retain resource retirement");
        }
    }

    // Browser main-thread shim has one encoder shared by its logical devices.
    inline static WebGPUDevice* recordingOwner_=nullptr;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool initialized_ = false;
    bool encoderOpen_ = false;
    bool commandPending_ = false;
    bool ownsSurface_ = false;
    bool probeSurface_ = false;
    PipelineHandle selectedPipeline_{};
    BufferHandle vertexBuffer_{},indexBuffer_{},instanceBuffer_{},uvBuffer_{};
    TextureHandle sampledColor_{};
    bool recordingFailed_ = false;
    bool pushConstantsValid_ = false;
    std::array<std::uint8_t, 64> currentPushConstants_{};
    std::vector<int> uniformPages_;
    std::uint64_t submittedFrames_ = 0,recordingEpoch_=0;
    friend std::unique_ptr<IDevice> CreateWebGPUDevice(const DeviceDesc&, std::string&);
    std::vector<std::uint8_t> pushStaging_;
    std::vector<PendingDestroy> pendingDestroys_;
    std::string lastError_;

    SlotTable<BufferEntry, BufferHandle> buffers_;
    SlotTable<TextureEntry, TextureHandle> textures_;
    SlotTable<ShaderEntry, ShaderHandle> shaders_;
    SlotTable<PipelineEntry, PipelineHandle> pipelines_;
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

std::unique_ptr<IDevice> CreateWebGPUInstanceProbeDevice(const DeviceDesc& desc,std::string& outError) {
    auto device=std::make_unique<WebGPUDevice>();
    if(!device->InitializeProbe(desc)) {
        outError=device->LastError();
        return nullptr;
    }
    outError.clear();return device;
}

} // namespace black::rhi
