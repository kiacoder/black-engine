#pragma once

// Black Engine RHI (Render Hardware Interface) — public types.
//
// This header is the frozen contract surface between the engine's renderer
// and every graphics backend (Direct3D, Vulkan, Metal, OpenGL, OpenGL ES,
// WebGPU). It deliberately contains no platform headers and no virtual
// functions; it is pure data so every backend and CPU test can include it.
//
// See docs/RHI_CONTRACT.md for the normative contract document.

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>
#include <cstdint>
namespace black::rhi {

// ---------------------------------------------------------------------------
// API families. Priority is the Director's deployment ordering (lower is
// earlier): Direct3D first (Windows founding backend), then Vulkan (Windows
// native preview; Linux graphics unqualified; Android planned), OpenGL
// (older desktop), OpenGL ES (planned native mobile), WebGPU and WebGL
// (browser previews). Metal was dropped by Director directive on 2026-11-13.
// No native Android or iOS build is implemented or qualified. The ordering
// expresses deployment priority only; API contract tiers are not platform
// qualification claims.
// ---------------------------------------------------------------------------
enum class Api : std::uint8_t {
    Direct3D = 1,
    Vulkan = 2,
    OpenGL = 3,
    OpenGL_ES = 4,
    WebGPU = 5,
    WebGL = 6,
};

struct ApiVersion {
    std::uint8_t major;
    std::uint8_t minor;
};

constexpr ApiVersion kApiVersionMax{255, 255}; // "newest available at runtime"

// ---------------------------------------------------------------------------
// Capability tiers. A backend does not implement features; it implements a
// tier, and the tier's feature set is fixed by rhi_capabilities.cpp. This is
// the "Refuse, don't fake" rule applied to backends: a Tier-1 backend never
// pretends to run Black-Mesh; callers ask the registry and route honestly.
//
//   Tier 1 Minimal      — indexed triangles, present. (D3D9-era, GLES 2.0)
//   Tier 2 Classic      — + instancing, multiple render targets. (D3D10, GL 2.1)
//   Tier 3 Modern       — + compute shaders, offscreen render chains. (D3D11, GL 3.3, WebGPU)
//   Tier 4 Advanced     — + indirect draw, async compute, timeline fences. (D3D11.1+ base paths, GL 4.6, GLES 3.2, Metal)
//   Tier 5 Crown        — + bindless resources, virtual/sparse memory — the
//                         prerequisites for Black-Mesh and full Black-Horizon.
//                         (D3D12, Vulkan 1.2+)
// ---------------------------------------------------------------------------
enum class Tier : std::uint8_t {
    Minimal = 1,
    Classic = 2,
    Modern = 3,
    Advanced = 4,
    Crown = 5,
};

enum class Feature : std::uint8_t {
    IndexedTriangles = 0,
    Instancing,
    MultipleRenderTargets,
    ComputeShaders,
    OffscreenRenderChains,
    IndirectDraw,
    AsyncCompute,
    TimelineFences,
    BindlessResources,
    VirtualMemory,
    Count,
};

constexpr std::uint8_t kFeatureCount = static_cast<std::uint8_t>(Feature::Count);

using FeatureSet = std::uint16_t; // bitmask over Feature

constexpr bool HasFeature(FeatureSet set, Feature feature) noexcept {
    return (set & (1u << static_cast<std::uint8_t>(feature))) != 0;
}

constexpr FeatureSet WithFeature(FeatureSet set, Feature feature) noexcept {
    return static_cast<FeatureSet>(set | (1u << static_cast<std::uint8_t>(feature)));
}

// Tier -> feature set. Normative mapping lives in rhi_capabilities.cpp and is
// covered by CPU tests; this declaration is for callers.
FeatureSet FeaturesForTier(Tier tier) noexcept;

// ---------------------------------------------------------------------------
// One concrete backend realization: a family at a specific version range.
// Example: {Direct3D, "12", priority 1, Crown} — verified reality, not
// aspiration, is tracked separately by the Verification Agent.
// ---------------------------------------------------------------------------
struct BackendSpec {
    Api api;
    ApiVersion minVersion; // inclusive
    ApiVersion maxVersion; // inclusive; kApiVersionMax = "and newer"
    Tier tier;             // capability tier for this version range
};

// ---------------------------------------------------------------------------
// Resource handles. Generation-checked like black::Scene handles: a stale
// handle can never address the wrong resource. Zero means "invalid".
// ---------------------------------------------------------------------------
struct Handle {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;
    constexpr explicit operator bool() const noexcept { return index != 0; }
    friend constexpr bool operator==(Handle, Handle) = default;
};

// Typed handle wrappers. Recovering a typed handle from an untyped Handle
// requires an explicit conversion. Backend tables return the correct type.
struct BufferHandle : Handle {
    BufferHandle() = default;
    explicit constexpr BufferHandle(Handle h) noexcept : Handle(h) {}
};
struct ComputePipelineHandle : Handle {
    ComputePipelineHandle() = default;
    explicit constexpr ComputePipelineHandle(Handle h) noexcept : Handle(h) {}
};
struct TextureHandle : Handle {
    TextureHandle() = default;
    explicit constexpr TextureHandle(Handle h) noexcept : Handle(h) {}
};
struct TextureHeapHandle : Handle {
    TextureHeapHandle() = default;
    explicit constexpr TextureHeapHandle(Handle h) noexcept : Handle(h) {}
};
struct ShaderHandle : Handle {
    ShaderHandle() = default;
    explicit constexpr ShaderHandle(Handle h) noexcept : Handle(h) {}
};
struct PipelineHandle : Handle {
    PipelineHandle() = default;
    explicit constexpr PipelineHandle(Handle h) noexcept : Handle(h) {}
};
struct SwapChainHandle : Handle {
    SwapChainHandle() = default;
    explicit constexpr SwapChainHandle(Handle h) noexcept : Handle(h) {}
};
struct FenceHandle : Handle {
    FenceHandle() = default;
    explicit constexpr FenceHandle(Handle h) noexcept : Handle(h) {}
};
struct CommandListHandle : Handle {
    CommandListHandle() = default;
    explicit constexpr CommandListHandle(Handle h) noexcept : Handle(h) {}
};

// ---------------------------------------------------------------------------
// Resource descriptions. Deliberately minimal (afternoon pillar): every field
// has a sensible default and backends must reject honestly what they cannot
// represent rather than silently degrade.
// ---------------------------------------------------------------------------
enum class BufferUsage : std::uint16_t {
    Vertex = 1 << 0,
    Index = 1 << 1,
    Uniform = 1 << 2,
    Storage = 1 << 3,          // compute-writable UAV/storage; Tier 3+
    IndirectArgs = 1 << 4,     // Tier 4+
    CopySource = 1 << 5,
    CopyDestination = 1 << 6,
    StorageReadOnly = 1 << 7,  // compute-readable SRV/storage, never shader-writable; Tier 3+
};

enum class MemoryResidency : std::uint8_t {
    DeviceLocal,   // default heap — the normal case
    HostVisible,   // CPU upload/update; not a GPU readback destination
    Sparse,        // Tier 5 only: virtually paged
    Readback,      // GPU copy destination, host-readable only after its write fence completes
};

struct BufferDesc {
    std::uint64_t sizeBytes = 0;
    std::uint16_t usage = 0;              // bitmask of BufferUsage
    MemoryResidency residency = MemoryResidency::DeviceLocal;
    // Optional initial contents, copied through the backend's upload staging
    // path at creation time. DeviceLocal buffers may use this path. Size must
    // not exceed sizeBytes. Null = unset/zero-initialized according to backend.
    const void* initialData = nullptr;
    // Requests an updateable HostVisible buffer for IDevice::UpdateBuffer.
    // Some backends retain a CPU mapping (D3D12/Vulkan); others implement the
    // same byte-range operation with dynamic map/unmap or API upload calls.
    // This does not imply synchronization with in-flight GPU reads. The caller
    // must wait for the owning frame slot before reusing/updating its storage.
    // Creation rejects persistentMap with DeviceLocal, Sparse, or Readback residency.
    bool persistentMap = false;
    const wchar_t* debugName = nullptr;
};

enum class TextureFormat : std::uint8_t {
    Unknown = 0,
    RGBA8_Unorm,
    BGRA8_Unorm,
    RGBA16_Float,
    R32_Float,
    Depth32_Float,
    // H1.0B.2: hardware sRGB decode for sampled base-color textures.
    // Appended to preserve earlier enum values.
    RGBA8_SRGB,
    RGBA32_Float, // native committed sampled render target, no placed/copy support
    // Formats are enumerated per need; a backend must validate every format
    // it is asked to create and report unsupported ones as errors.
};

enum class TextureUsage : std::uint16_t {
    RenderTarget = 1 << 0,
    DepthStencil = 1 << 1,
    Sampled = 1 << 2,
    Storage = 1 << 3,          // Tier 3+
    Sparse = 1 << 4,           // Tier 5 only (Black-Mesh page tables)
    CopySource = 1 << 5,
    CopyDestination = 1 << 6,
};

struct TextureMemoryRequirements {
    std::uint64_t sizeBytes = 0;
    std::uint64_t alignmentBytes = 0;
    std::uint32_t memoryTypeBits = 0; // Vulkan memory-type mask; zero when not applicable.
    bool dedicatedAllocationRequired = false;
};

// Optional timestamp pairs scoped to one command-list submission. Frame
// encloses the complete command list; Compute and IndirectDraw may be nested.
enum class GpuTimestampScope : std::uint8_t {
    Frame = 0,
    Compute = 1,
    IndirectDraw = 2,
    Weather = 3,
    SunShadow = 4, // caster raster/clear/transitions, excludes receiver sampling
    PointShadow = 5, // local caster raster/clear/transitions, excludes receiver sampling
    GlobalIllumination = 6, // live GI record, including visibility, validation and publication
    SceneRaster = 7, TemporalResolve = 8, Composite = 9,
    AtmosphereTransmittance = 10, AtmosphereMultiple = 11, AtmosphereSky = 12,
    PlanetaryTransport = 13, AerialCache = 14, GeometryBuffer = 15, Readback = 16,
    BvgQueueReset = 17, BvgQueueClassify = 18, BvgQueuePrefix = 19,
    BvgQueueScatter = 20, BvgQueueTrace = 21,
    Count = 22,
};

constexpr std::uint32_t kGpuTimestampScopeCount =
    static_cast<std::uint32_t>(GpuTimestampScope::Count);

// BEP-00 device-lifetime CPU creation timings, not GPU execution.
struct MaterialSnapshotStatsV1 {
    std::uint64_t requests=0,builds=0,hits=0,descriptorsWritten=0;
    std::uint64_t descriptorSetOrTableBinds=0; // actual native multi-resource binding calls
    std::uint64_t samplerCreates=0,samplerCacheHits=0; // Vulkan device-lifetime sampler acquisitions
};
// Actual instantiated backend feature paths, independent of the family/version
// tier registry. False means not exposed by this device implementation.
enum class RuntimeFeatureV1 : std::uint8_t {
    BufferUpdates, InstanceStream, CompletionWait, GpuTimestamps,
    OrderedBufferUpdates, SampledDepth32, TextureMrt2, TextureMrt3,
    TextureMrt4, DepthOnlyRegionPass, Compute, ComputeSampledTexture,
    StorageBuffers, IndirectDraw, IndirectDrawCount, IndirectDispatch,
    VertexIndexBufferRanges, Count
};
struct RuntimeCapabilitiesV1 {
    bool devicePresent=false;
    Api api{};
    Tier tier=Tier::Minimal;
    std::uint64_t features=0;
    constexpr bool Has(RuntimeFeatureV1 feature) const noexcept {
        const auto i=static_cast<unsigned>(feature);
        return devicePresent&&i<static_cast<unsigned>(RuntimeFeatureV1::Count)&&
            (features&(std::uint64_t(1)<<i))!=0;
    }
};
inline constexpr std::string_view RuntimeFeatureNameV1(RuntimeFeatureV1 feature) noexcept {
    constexpr std::array<std::string_view,static_cast<std::size_t>(RuntimeFeatureV1::Count)> names{
        "buffer updates","instance stream","completion wait","GPU timestamps",
        "ordered buffer updates","sampled D32","texture MRT2","texture MRT3",
        "texture MRT4","depth-only region pass","compute","compute sampled texture",
        "storage buffers","indirect draw","indirect draw count","indirect dispatch",
        "vertex/index buffer ranges"};
    const auto i=static_cast<std::size_t>(feature);
    return i<names.size()?names[i]:"unknown runtime feature";
}
struct SubmissionStatsV1 {
    bool timelineActive=false;
    std::uint64_t timelineSignals=0,standaloneFenceCreates=0,indexedRetirements=0;
    std::uint64_t overflowSlabCreates=0,overflowCopies=0,stagingWraps=0;
    std::uint64_t placedBufferHeapCreates=0,placedBufferResources=0,independentCommittedBuffers=0;
};
struct ShaderStartupStatsV1 {
    std::uint64_t offlineShaderHits=0,onlineCompileCalls=0,offlineVerified=0;
    std::uint64_t offlineLookupNs=0,onlineCompileNs=0;
    std::uint64_t graphicsLibraryHits=0,graphicsPsoCreates=0,computePsoCreates=0;
    std::uint64_t graphicsLibraryLookupNs=0,graphicsPsoCreateNs=0,computePsoCreateNs=0;
};
struct GpuTimestampResult {
    std::uint64_t submissionSerial = 0;
    std::uint64_t durationNanoseconds = 0;
    GpuTimestampScope scope = GpuTimestampScope::Frame;
};

// Native backing allocation shared by mutually-exclusive transient textures.
// memoryTypeBits is the intersection of all member image requirements;
// zero means backend-neutral (e.g. D3D12). Dedicated-only images are not aliasable.
struct TextureHeapDesc {
    std::uint64_t sizeBytes = 0;
    std::uint64_t alignmentBytes = 0;
    std::uint32_t memoryTypeBits = 0;
};

enum class TextureState : std::uint8_t {
    Undefined,
    ColorAttachment,
    DepthAttachment,
    ShaderRead,
    Storage,
    CopySource,
    CopyDestination,
    Present,
};

enum class TextureDimensionV1 : std::uint8_t { Texture2D = 0, Cube = 1 };

struct TextureDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    TextureFormat format = TextureFormat::Unknown;
    std::uint16_t usage = 0;              // bitmask of TextureUsage
    MemoryResidency residency = MemoryResidency::DeviceLocal;
    const wchar_t* debugName = nullptr;
    // H0.2B: defaults preserve old 2D single-mip resource behavior.
    // Cube images have six array layers in order +X,-X,+Y,-Y,+Z,-Z.
    TextureDimensionV1 dimension = TextureDimensionV1::Texture2D;
    std::uint8_t mipLevels = 1;
};

inline constexpr bool ValidateTextureShapeV1(const TextureDesc& d) noexcept {
    if (!d.width || !d.height || !d.mipLevels) return false;
    if (d.dimension == TextureDimensionV1::Texture2D) {
        std::uint32_t maxMips = 1;
        std::uint32_t size = (std::max)(d.width,d.height);
        while (size > 1) { size >>= 1; ++maxMips; }
        return d.mipLevels <= maxMips;
    }
    if (d.dimension != TextureDimensionV1::Cube ||
        d.width != d.height || d.mipLevels > 8 ||
        d.format != TextureFormat::RGBA16_Float) return false;
    std::uint32_t maxMips = 1, size = d.width;
    while (size > 1) { size >>= 1; ++maxMips; }
    return d.mipLevels <= maxMips;
}

// Shader ingestion is per-backend (contract §9): the engine supplies source
// in its canonical shading language; the backend ingests with its own
// strategy (Direct3D: the OS D3D compiler — zero bytes shipped by us).
enum class ShaderStage : std::uint8_t {
    Vertex,
    Pixel,
    Compute,
};

// Compute pipelines declare an explicit storage-buffer layout. Binding numbers
// are Vulkan set-0 binding indices; D3D12 maps read/write entries to SRV/UAV
// root descriptors in declaration order.
enum class StorageBufferAccess : std::uint8_t { ReadOnly, WriteOnly, ReadWrite };
struct ComputeStorageBindingDesc {
    std::uint32_t binding = 0;
    StorageBufferAccess access = StorageBufferAccess::ReadOnly;
    // Opt-in samplerless read-only 2D image; unsupported backends reject.
    bool sampledTexture2D = false;
    bool uniformBuffer = false;
};
struct ComputePipelineDesc {
    ShaderHandle computeShader;
    const ComputeStorageBindingDesc* storageBindings = nullptr;
    std::uint32_t storageBindingCount = 0;
};

// Whole-buffer states used by TransitionBuffer. D3D12 maps these to native
// resource states; Vulkan maps them to access masks and pipeline stages.
enum class BufferState : std::uint8_t {
    Undefined, VertexRead, IndexRead, UniformRead, StorageRead, StorageWrite,
    StorageReadWrite, IndirectArgument, CopySource, CopyDestination, HostRead,
    FragmentStorageRead,
};

// Binary-compatible with D3D12_DRAW_INDEXED_ARGUMENTS and
// VkDrawIndexedIndirectCommand. Keep this record exactly 20 bytes.
struct DispatchIndirectArgs {
    std::uint32_t groupCountX = 0;
    std::uint32_t groupCountY = 0;
    std::uint32_t groupCountZ = 0;
};
static_assert(sizeof(DispatchIndirectArgs) == 12);

struct DrawIndexedIndirectArgs {
    std::uint32_t indexCountPerInstance = 0;
    std::uint32_t instanceCount = 0;
    std::uint32_t firstIndex = 0;
    std::int32_t vertexOffset = 0;
    std::uint32_t firstInstance = 0;
};
static_assert(sizeof(DrawIndexedIndirectArgs) == 20);

// Horizon One H0.1C.2: backend-neutral, versioned graphics resource layout.
// The layout is borrowed during CreatePipeline, then copied to native state.
// Keep types for future texture, buffer, and compare-sampler consumers; native
// H0.1C.2 first supports exactly one fragment sampled Texture2D binding.
enum class GraphicsResourceKindV1 : std::uint8_t {
    SampledTexture2D = 1,
    SampledTextureCube = 2,
    UniformBuffer = 3,
    ReadOnlyStorageBuffer = 4,
    ComparisonTexture2D = 5,
};
enum class GraphicsResourceStageV1 : std::uint8_t { Vertex = 1, Fragment = 2 };
// H1.0B.5: sampler address semantics travel with the logical texture
// binding. Appended default fields preserve every existing three-field
// aggregate initializer as Clamp/Clamp.
enum class GraphicsTextureAddressV1 : std::uint8_t {
    Clamp = 0,
    Repeat = 1,
};
// H1.0F.2: explicit raster/blend state. Defaults deliberately match the
// pre-F engine contract so existing pipelines remain byte-for-byte behaviorally
// unchanged until a caller opts in.
enum class GraphicsFillModeV1 : std::uint8_t { Solid = 0, Wireframe = 1 };
enum class GraphicsCullModeV1 : std::uint8_t { None = 0, Back = 1 };
enum class GraphicsFrontFaceV1 : std::uint8_t {
    Clockwise = 0,
    CounterClockwise = 1,
};
enum class GraphicsBlendModeV1 : std::uint8_t { Opaque = 0, Alpha = 1 };
struct GraphicsResourceBindingV1 {
    std::uint32_t binding = 0; // HLSL tN/sN, Vulkan set=0 binding=N
    GraphicsResourceKindV1 kind = GraphicsResourceKindV1::SampledTexture2D;
    GraphicsResourceStageV1 stage = GraphicsResourceStageV1::Fragment;
    GraphicsTextureAddressV1 addressU = GraphicsTextureAddressV1::Clamp;
    GraphicsTextureAddressV1 addressV = GraphicsTextureAddressV1::Clamp;
    // Explicit sampled-2D anisotropy; 1 preserves linear filtering.
    std::uint32_t maxAnisotropy = 1;
};
struct GraphicsResourceLayoutV1 {
    std::uint32_t version = 1;
    const GraphicsResourceBindingV1* bindings = nullptr;
    std::uint32_t bindingCount = 0;
};
inline constexpr bool ValidateGraphicsResourceLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    if (layout.version != 1 || !layout.bindings ||
        layout.bindingCount == 0 || layout.bindingCount > 16) return false;
    for (std::uint32_t i = 0; i < layout.bindingCount; ++i) {
        const auto& b = layout.bindings[i];
        const auto validAddress = [](GraphicsTextureAddressV1 address) constexpr {
            return address == GraphicsTextureAddressV1::Clamp ||
                   address == GraphicsTextureAddressV1::Repeat;
        };
        if (b.binding > 15 ||
            (b.stage != GraphicsResourceStageV1::Vertex &&
             b.stage != GraphicsResourceStageV1::Fragment) ||
            !validAddress(b.addressU) || !validAddress(b.addressV)) return false;
        // H1.0B.5 deliberately scopes configurable addressing to sampled 2D
        // images. Cubes and non-texture resources retain Clamp defaults.
        if (b.kind != GraphicsResourceKindV1::SampledTexture2D &&
            (b.addressU != GraphicsTextureAddressV1::Clamp ||
             b.addressV != GraphicsTextureAddressV1::Clamp)) return false;
        if (b.maxAnisotropy!=1 && b.maxAnisotropy!=2 && b.maxAnisotropy!=4 && b.maxAnisotropy!=8 && b.maxAnisotropy!=16) return false;
        if (b.maxAnisotropy!=1 && b.kind!=GraphicsResourceKindV1::SampledTexture2D) return false;
        switch (b.kind) {
        case GraphicsResourceKindV1::SampledTexture2D:
        case GraphicsResourceKindV1::SampledTextureCube:
        case GraphicsResourceKindV1::UniformBuffer:
        case GraphicsResourceKindV1::ReadOnlyStorageBuffer:
        case GraphicsResourceKindV1::ComparisonTexture2D:
            break;
        default: return false;
        }
        for (std::uint32_t j = 0; j < i; ++j)
            if (layout.bindings[j].binding == b.binding) return false;
    }
    return true;
}


// H3.2 / BH-040: bounded parameter-only graphics pass used by LUT
// generation. One fragment UniformBuffer, no sampled resources.
inline constexpr bool IsGraphicsUniformOnlyLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    return ValidateGraphicsResourceLayoutV1(layout) &&
           layout.bindingCount==1u &&
           layout.bindings[0].kind==GraphicsResourceKindV1::UniformBuffer &&
           layout.bindings[0].stage==GraphicsResourceStageV1::Fragment;
}

// H3.3 / BH-040: one sampled 2D LUT plus one fragment UBO.
// Used by the approximate multiple-scattering pass to consume H3.2
// transmittance without widening the graphics layout into a generic model.
inline constexpr bool IsGraphicsTextureUniformLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    if (!ValidateGraphicsResourceLayoutV1(layout) ||
        layout.bindingCount!=2u)
        return false;
    std::uint32_t textures=0u,uniforms=0u;
    for (std::uint32_t i=0;i<layout.bindingCount;++i) {
        const auto& b=layout.bindings[i];
        if (b.stage!=GraphicsResourceStageV1::Fragment) return false;
        if (b.kind==GraphicsResourceKindV1::SampledTexture2D) ++textures;
        else if (b.kind==GraphicsResourceKindV1::UniformBuffer) ++uniforms;
        else return false;
    }
    return textures==1u && uniforms==1u;
}

// Scene geometry material: exact texture3/4, uniform5, optional normal6.
inline constexpr bool IsGraphicsSceneGeometryMaterialLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||(l.bindingCount!=3&&l.bindingCount!=4))return false;
    unsigned mask=0;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.binding<3||b.binding>6||b.stage!=GraphicsResourceStageV1::Fragment||
            b.kind!=(b.binding==5?GraphicsResourceKindV1::UniformBuffer:GraphicsResourceKindV1::SampledTexture2D))return false;
        mask|=1u<<b.binding;
    }
    return mask==(l.bindingCount==3?56u:120u);
}
// PBR prototype: the existing material or resolve ABI plus camera/light UBO7.
inline constexpr bool IsGraphicsSceneFusedMaterialLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||(l.bindingCount!=4&&l.bindingCount!=5))return false;
    GraphicsResourceBindingV1 base[4]{};unsigned n=0;bool emission=false;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.binding==8){
            if(b.kind!=GraphicsResourceKindV1::SampledTexture2D||b.stage!=GraphicsResourceStageV1::Fragment)return false;
            emission=true;
        }else{if(n==4)return false;base[n++]=b;}
    }
    return emission&&IsGraphicsSceneGeometryMaterialLayoutV1({1,base,n});
}
inline constexpr bool IsGraphicsScenePbrLayoutV1(const GraphicsResourceLayoutV1& l,bool resolve) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount<4||l.bindingCount>5)return false;
    GraphicsResourceBindingV1 base[4]{};unsigned n=0;bool camera=false;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.binding==7){
            if(b.kind!=GraphicsResourceKindV1::UniformBuffer||b.stage!=GraphicsResourceStageV1::Fragment)return false;
            camera=true;
        }else{if(n==4)return false;base[n++]=b;}
    }
    if(!camera)return false;
    if(!resolve)return IsGraphicsSceneGeometryMaterialLayoutV1({1,base,n});
    if(n!=3)return false;
    unsigned mask=0;for(unsigned i=0;i<n;++i){
        const auto& b=base[i];
        if(b.binding>=3||b.kind!=GraphicsResourceKindV1::SampledTexture2D||b.stage!=GraphicsResourceStageV1::Fragment||
            b.addressU!=GraphicsTextureAddressV1::Clamp||b.addressV!=GraphicsTextureAddressV1::Clamp||b.maxAnisotropy!=1)return false;
        mask|=1u<<b.binding;
    }
    return mask==7u;
}
// BDL1 resolve: three sampled G-buffer planes, camera UBO, two read-only SSBOs.
inline constexpr bool IsGraphicsSceneClusteredResolveLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount!=6)return false;
    GraphicsResourceBindingV1 base[4]{};unsigned n=0,mask=0;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.binding==8||b.binding==9){
            if(b.kind!=GraphicsResourceKindV1::ReadOnlyStorageBuffer||
               b.stage!=GraphicsResourceStageV1::Fragment)return false;
            mask|=1u<<(b.binding-8);
        }else{if(n==4)return false;base[n++]=b;}
    }
    return mask==3u&&IsGraphicsScenePbrLayoutV1({1,base,n},true);
}
inline constexpr bool IsGraphicsSceneShadowResolveLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount!=7)return false;
    GraphicsResourceBindingV1 base[6]{};unsigned n=0;bool mask=false;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.binding==10){
            if(b.kind!=GraphicsResourceKindV1::SampledTexture2D||b.stage!=GraphicsResourceStageV1::Fragment||
               b.addressU!=GraphicsTextureAddressV1::Clamp||b.addressV!=GraphicsTextureAddressV1::Clamp||b.maxAnisotropy!=1)return false;
            mask=true;
        }else{if(n==6)return false;base[n++]=b;}
    }
    return mask&&IsGraphicsSceneClusteredResolveLayoutV1({1,base,n});
}
inline constexpr bool IsGraphicsSceneLocalShadowResolveLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount!=8)return false;
    GraphicsResourceBindingV1 base[7]{};unsigned n=0;bool point=false;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.binding==11){
            if(b.kind!=GraphicsResourceKindV1::SampledTexture2D||b.stage!=GraphicsResourceStageV1::Fragment||
               b.addressU!=GraphicsTextureAddressV1::Clamp||b.addressV!=GraphicsTextureAddressV1::Clamp||b.maxAnisotropy!=1)return false;
            point=true;
        }else{if(n==7)return false;base[n++]=b;}
    }
    return point&&IsGraphicsSceneShadowResolveLayoutV1({1,base,n});
}
inline constexpr bool IsGraphicsSceneEmissiveResolveLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount!=9)return false;
    GraphicsResourceBindingV1 base[8]{};unsigned n=0;bool emission=false;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.binding==12){
            if(b.kind!=GraphicsResourceKindV1::SampledTexture2D||b.stage!=GraphicsResourceStageV1::Fragment||
               b.addressU!=GraphicsTextureAddressV1::Clamp||b.addressV!=GraphicsTextureAddressV1::Clamp||b.maxAnisotropy!=1)return false;
            emission=true;
        }else{if(n==8)return false;base[n++]=b;}
    }
    return emission&&IsGraphicsSceneLocalShadowResolveLayoutV1({1,base,n});
}
inline constexpr bool IsGraphicsScenePlanarGlassLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount!=6)return false;
    unsigned mask=0;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.stage!=GraphicsResourceStageV1::Fragment)return false;
        if(b.binding==7&&b.kind==GraphicsResourceKindV1::UniformBuffer)mask|=32;
        else if(b.binding<5&&b.kind==GraphicsResourceKindV1::SampledTexture2D&&
            b.addressU==GraphicsTextureAddressV1::Clamp&&b.addressV==GraphicsTextureAddressV1::Clamp&&b.maxAnisotropy==1)mask|=1u<<b.binding;
        else return false;
    }
    return mask==63;
}
inline constexpr bool IsGraphicsSceneLitPlanarLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount<9||l.bindingCount>10)return false;
    GraphicsResourceBindingV1 base[5]{};unsigned n=0,mask=0;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.stage!=GraphicsResourceStageV1::Fragment)return false;
        if(b.binding==8||b.binding==10||b.binding==11){
            if(b.kind!=GraphicsResourceKindV1::SampledTexture2D||b.maxAnisotropy!=1)return false;
            if(b.binding!=8&&(b.addressU!=GraphicsTextureAddressV1::Clamp||b.addressV!=GraphicsTextureAddressV1::Clamp))return false;
            mask|=1u<<(b.binding==8?0:b.binding==10?1:2);
        }else if(b.binding==13){
            if(b.kind!=GraphicsResourceKindV1::ReadOnlyStorageBuffer)return false;
            mask|=8;
        }else if(b.binding==14){
            if(b.kind!=GraphicsResourceKindV1::UniformBuffer)return false;
            mask|=16;
        }else{if(n==5)return false;base[n++]=b;}
    }
    return mask==31&&IsGraphicsScenePbrLayoutV1({1,base,n},false);
}
inline constexpr bool IsGraphicsSceneGiResolveLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount!=10)return false;
    GraphicsResourceBindingV1 base[9]{};unsigned n=0;bool field=false;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.binding==13){
            if(b.kind!=GraphicsResourceKindV1::ReadOnlyStorageBuffer||b.stage!=GraphicsResourceStageV1::Fragment)return false;
            field=true;
        }else{if(n==9)return false;base[n++]=b;}
    }
    return field&&IsGraphicsSceneEmissiveResolveLayoutV1({1,base,n});
}
inline constexpr bool IsGraphicsSceneGiLocalMetricLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount!=11)return false;
    GraphicsResourceBindingV1 base[10]{};unsigned n=0;bool plane=false;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.binding==14){
            if(b.kind!=GraphicsResourceKindV1::SampledTexture2D||b.stage!=GraphicsResourceStageV1::Fragment||
               b.addressU!=GraphicsTextureAddressV1::Clamp||b.addressV!=GraphicsTextureAddressV1::Clamp||b.maxAnisotropy!=1)return false;
            plane=true;
        }else{if(n==10)return false;base[n++]=b;}
    }
    return plane&&IsGraphicsSceneGiResolveLayoutV1({1,base,n});
}
inline constexpr bool IsGraphicsBvgLiveQueueLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount!=12)return false;
    GraphicsResourceBindingV1 base[11]{};unsigned n=0;bool cache=false;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.binding==15){
            if(b.kind!=GraphicsResourceKindV1::ReadOnlyStorageBuffer||b.stage!=GraphicsResourceStageV1::Fragment)return false;
            cache=true;
        }else{if(n==11)return false;base[n++]=b;}
    }
    return cache&&IsGraphicsSceneGiLocalMetricLayoutV1({1,base,n});
}
inline constexpr bool IsGraphicsSceneGlassResolveLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount!=5)return false;
    unsigned mask=0;
    for(unsigned i=0;i<l.bindingCount;++i){
        const auto& b=l.bindings[i];
        if(b.stage!=GraphicsResourceStageV1::Fragment)return false;
        if(b.binding==7&&b.kind==GraphicsResourceKindV1::UniformBuffer)mask|=16;
        else if(b.binding<4&&b.kind==GraphicsResourceKindV1::SampledTexture2D&&
            b.addressU==GraphicsTextureAddressV1::Clamp&&b.addressV==GraphicsTextureAddressV1::Clamp&&b.maxAnisotropy==1)mask|=1u<<b.binding;
        else return false;
    }
    return mask==31;
}
// Geometry resolve V1: ordered albedo, normal/roughness, and D32 depth.
inline constexpr bool IsGraphicsGeometryResolveLayoutV1(const GraphicsResourceLayoutV1& l) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(l)||l.bindingCount!=3)return false;
    unsigned mask=0;
    for(unsigned i=0;i<3;++i){
        const auto& b=l.bindings[i];
        if(b.binding>=3||b.stage!=GraphicsResourceStageV1::Fragment||
            b.kind!=GraphicsResourceKindV1::SampledTexture2D||
            b.addressU!=GraphicsTextureAddressV1::Clamp||b.addressV!=GraphicsTextureAddressV1::Clamp||b.maxAnisotropy!=1)return false;
        mask|=1u<<b.binding;
    }
    return mask==7u;
}
// Temporal reconstruction: four sampled images plus a fragment camera UBO.
inline constexpr bool IsGraphicsTemporalResolveLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout)||layout.bindingCount!=5)return false;
    unsigned mask=0;
    for(unsigned i=0;i<5;++i){
        const auto& b=layout.bindings[i];
        if(b.binding>4||b.stage!=GraphicsResourceStageV1::Fragment||
            b.kind!=(b.binding==4?GraphicsResourceKindV1::UniformBuffer:GraphicsResourceKindV1::SampledTexture2D)||
            b.addressU!=GraphicsTextureAddressV1::Clamp||b.addressV!=GraphicsTextureAddressV1::Clamp||b.maxAnisotropy!=1)return false;
        mask|=1u<<b.binding;
    }
    return mask==31u;
}

// H3.4 / BH-040 sky-view LUT: exact bounded atmosphere dependency graph.
// b9 = Scene Sun, b10 = atmosphere/view, t11 = transmittance,
// t12 = multiple-scattering. No other resource family is accepted.
inline constexpr bool IsGraphicsAtmosphereSkyViewLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    if (!ValidateGraphicsResourceLayoutV1(layout) ||
        layout.bindingCount!=4u)
        return false;
    bool sceneSun=false,atmosphere=false,transmittance=false,multiple=false;
    for (std::uint32_t i=0;i<layout.bindingCount;++i) {
        const auto& b=layout.bindings[i];
        if (b.stage!=GraphicsResourceStageV1::Fragment) return false;
        if (b.binding==9u &&
            b.kind==GraphicsResourceKindV1::UniformBuffer) sceneSun=true;
        else if (b.binding==10u &&
            b.kind==GraphicsResourceKindV1::UniformBuffer) atmosphere=true;
        else if (b.binding==11u &&
            b.kind==GraphicsResourceKindV1::SampledTexture2D) transmittance=true;
        else if (b.binding==12u &&
            b.kind==GraphicsResourceKindV1::SampledTexture2D) multiple=true;
        else return false;
    }
    return sceneSun&&atmosphere&&transmittance&&multiple;
}

// H3.4B real atmosphere background: Scene Sun + atmosphere/view plus the
// transmittance and sky-view LUTs. The sky LUT remains unit-Sun transfer;
// this composite applies authored color/lux and the physical disk.
// PR-ATM-02: finite scene-depth atmosphere transport. Explicit seven
// fragment bindings; no arbitrary-layout admission.
inline constexpr bool IsGraphicsAtmosphereAerialLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout)||layout.bindingCount!=7)return false;
    unsigned mask=0;
    for(unsigned i=0;i<7;++i){
        const auto& b=layout.bindings[i];
        if(b.stage!=GraphicsResourceStageV1::Fragment)return false;
        if(b.kind==GraphicsResourceKindV1::UniformBuffer&&(b.binding==5||b.binding==9||b.binding==10))
            mask|=1u<<b.binding;
        else if(b.kind==GraphicsResourceKindV1::SampledTexture2D&&(b.binding==3||b.binding==7||b.binding==11||b.binding==12))
            mask|=1u<<b.binding;
        else return false;
    }
    return mask==((1u<<3)|(1u<<5)|(1u<<7)|(1u<<9)|(1u<<10)|(1u<<11)|(1u<<12));
}
inline constexpr bool IsGraphicsAtmosphereAerialCachedLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout)||layout.bindingCount!=8)return false;
    GraphicsResourceBindingV1 base[7]{};unsigned n=0;bool cache=false;
    for(unsigned i=0;i<8;++i){
        const auto& b=layout.bindings[i];
        if(b.binding==8&&b.kind==GraphicsResourceKindV1::SampledTexture2D&&b.stage==GraphicsResourceStageV1::Fragment)cache=true;
        else {if(n>=7)return false;base[n++]=b;}
    }
    return cache&&n==7&&IsGraphicsAtmosphereAerialLayoutV1({1,base,n});
}
inline constexpr bool IsGraphicsAtmosphereAerialSolarLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout)||layout.bindingCount!=9)return false;
    GraphicsResourceBindingV1 base[7]{};unsigned n=0,mask=0;
    for(unsigned i=0;i<9;++i){
        const auto& b=layout.bindings[i];
        if((b.binding==14||b.binding==15)&&b.kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer&&b.stage==GraphicsResourceStageV1::Fragment)
            mask|=1u<<b.binding;
        else {if(n>=7)return false;base[n++]=b;}
    }
    return mask==((1u<<14)|(1u<<15))&&n==7&&IsGraphicsAtmosphereAerialLayoutV1({1,base,n});
}
inline constexpr bool IsGraphicsAtmosphereAerialSolarGradientLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout)||layout.bindingCount!=10)return false;
    GraphicsResourceBindingV1 base[9]{};unsigned n=0;bool atlas=false;
    for(unsigned i=0;i<10;++i){
        const auto& b=layout.bindings[i];
        if(b.binding==8&&b.kind==GraphicsResourceKindV1::SampledTexture2D&&b.stage==GraphicsResourceStageV1::Fragment)atlas=true;
        else {if(n>=9)return false;base[n++]=b;}
    }
    return atlas&&n==9&&IsGraphicsAtmosphereAerialSolarLayoutV1({1,base,n});
}
inline constexpr bool IsGraphicsAtmosphereBackgroundLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    if (!ValidateGraphicsResourceLayoutV1(layout) ||
        layout.bindingCount!=4u)
        return false;
    bool sceneSun=false,atmosphere=false,transmittance=false,skyView=false;
    for (std::uint32_t i=0;i<layout.bindingCount;++i) {
        const auto& b=layout.bindings[i];
        if (b.stage!=GraphicsResourceStageV1::Fragment) return false;
        if (b.binding==9u &&
            b.kind==GraphicsResourceKindV1::UniformBuffer) sceneSun=true;
        else if (b.binding==10u &&
            b.kind==GraphicsResourceKindV1::UniformBuffer) atmosphere=true;
        else if (b.binding==11u &&
            b.kind==GraphicsResourceKindV1::SampledTexture2D) transmittance=true;
        else if (b.binding==13u &&
            b.kind==GraphicsResourceKindV1::SampledTexture2D) skyView=true;
        else return false;
    }
    return sceneSun&&atmosphere&&transmittance&&skyView;
}

// H0.1C.3 narrow first multi-resource consumer: exactly two fragment
// sampled 2D images and one fragment uniform buffer, in any declaration
// order, with three unique logical binding numbers.
inline constexpr bool IsGraphicsTextureLightLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    if (!ValidateGraphicsResourceLayoutV1(layout) ||
        layout.bindingCount != 3) return false;
    std::uint32_t images = 0, uniforms = 0;
    for (std::uint32_t i = 0; i < layout.bindingCount; ++i) {
        if (layout.bindings[i].stage != GraphicsResourceStageV1::Fragment)
            return false;
        if (layout.bindings[i].kind == GraphicsResourceKindV1::SampledTexture2D)
            ++images;
        else if (layout.bindings[i].kind == GraphicsResourceKindV1::UniformBuffer)
            ++uniforms;
        else return false;
    }
    return images == 2 && uniforms == 1;
}

// VQ007: exact weather layout: HDR t3, UBO b5, depth t7, density atlas t8.
inline constexpr bool IsGraphicsWeatherCacheLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout)||layout.bindingCount!=4)return false;
    unsigned mask=0;
    for(unsigned i=0;i<4;++i){
        const auto& b=layout.bindings[i];
        if(b.stage!=GraphicsResourceStageV1::Fragment)return false;
        if(b.binding==5&&b.kind==GraphicsResourceKindV1::UniformBuffer)mask|=1;
        else if(b.kind==GraphicsResourceKindV1::SampledTexture2D){
            if(b.binding==3)mask|=2;
            else if(b.binding==7)mask|=4;
            else if(b.binding==8)mask|=8;
            else return false;
        }else return false;
    }
    return mask==15;
}
// H0.2C.3B.2: an explicitly bounded environment/material consumer.
// One fragment Texture2D, one fragment HDR TextureCube and one UBO.
// The binding numbers are versioned and may appear in any declaration order.
inline constexpr bool IsGraphicsEnvironmentMaterialLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    if (!ValidateGraphicsResourceLayoutV1(layout) || layout.bindingCount != 3)
        return false;
    std::uint32_t images = 0, cubes = 0, uniforms = 0;
    for (std::uint32_t i = 0; i < layout.bindingCount; ++i) {
        const auto& b = layout.bindings[i];
        if (b.stage != GraphicsResourceStageV1::Fragment) return false;
        switch (b.kind) {
        case GraphicsResourceKindV1::SampledTexture2D: ++images; break;
        case GraphicsResourceKindV1::SampledTextureCube: ++cubes; break;
        case GraphicsResourceKindV1::UniformBuffer: ++uniforms; break;
        default: return false;
        }
    }
    return images == 1 && cubes == 1 && uniforms == 1;
}

// H1.0C.3: PBR material layout with independent base-color and packed
// metallic/roughness Texture2D resources, one environment Cube and one UBO.
// This is deliberately bounded rather than turning v1 into an arbitrary
// bindless descriptor model.
inline constexpr bool IsGraphicsPbrMaterialLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    if (!ValidateGraphicsResourceLayoutV1(layout) || layout.bindingCount != 4)
        return false;
    std::uint32_t images = 0, cubes = 0, uniforms = 0;
    for (std::uint32_t i = 0; i < layout.bindingCount; ++i) {
        const auto& b = layout.bindings[i];
        if (b.stage != GraphicsResourceStageV1::Fragment) return false;
        switch (b.kind) {
        case GraphicsResourceKindV1::SampledTexture2D: ++images; break;
        case GraphicsResourceKindV1::SampledTextureCube: ++cubes; break;
        case GraphicsResourceKindV1::UniformBuffer: ++uniforms; break;
        default: return false;
        }
    }
    return images == 2 && cubes == 1 && uniforms == 1;
}

// H1.0D.2: bounded normal-mapped PBR layout. The third Texture2D is a
// linear tangent-space normal map; old C.3 pipelines keep their 4-resource ABI.
inline constexpr bool IsGraphicsNormalMappedPbrLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    if (!ValidateGraphicsResourceLayoutV1(layout) || layout.bindingCount != 5)
        return false;
    std::uint32_t images = 0, cubes = 0, uniforms = 0;
    for (std::uint32_t i = 0; i < layout.bindingCount; ++i) {
        const auto& b = layout.bindings[i];
        if (b.stage != GraphicsResourceStageV1::Fragment) return false;
        switch (b.kind) {
        case GraphicsResourceKindV1::SampledTexture2D: ++images; break;
        case GraphicsResourceKindV1::SampledTextureCube: ++cubes; break;
        case GraphicsResourceKindV1::UniformBuffer: ++uniforms; break;
        default: return false;
        }
    }
    return images == 3 && cubes == 1 && uniforms == 1;
}

// H1.0E.2b: bounded normal+emissive PBR layout. Four independent 2D
// material textures, one environment Cube and one 256-byte UBO. This is the
// largest v1 material descriptor snapshot and remains deliberately non-bindless.
inline constexpr bool IsGraphicsEmissiveNormalMappedPbrLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    if (!ValidateGraphicsResourceLayoutV1(layout) || layout.bindingCount != 6)
        return false;
    std::uint32_t images = 0, cubes = 0, uniforms = 0;
    for (std::uint32_t i = 0; i < layout.bindingCount; ++i) {
        const auto& b = layout.bindings[i];
        if (b.stage != GraphicsResourceStageV1::Fragment) return false;
        switch (b.kind) {
        case GraphicsResourceKindV1::SampledTexture2D: ++images; break;
        case GraphicsResourceKindV1::SampledTextureCube: ++cubes; break;
        case GraphicsResourceKindV1::UniformBuffer: ++uniforms; break;
        default: return false;
        }
    }
    return images == 4 && cubes == 1 && uniforms == 1;
}


// H1.0G: classic Horizon material layouts gain one shared per-frame Scene
// Lighting UBO in addition to the immutable per-material UBO. The material
// texture count stays deliberately bounded at two through four 2D images plus
// one environment cube; bindings 5 and 9 are the two uniform slots.
inline constexpr bool IsGraphicsSceneLitPbrLayoutV1(
    const GraphicsResourceLayoutV1& layout) noexcept {
    if (!ValidateGraphicsResourceLayoutV1(layout) ||
        layout.bindingCount < 5 || layout.bindingCount > 7)
        return false;
    std::uint32_t images=0,cubes=0,uniforms=0;
    bool materialUniform=false,sceneUniform=false;
    for (std::uint32_t i=0;i<layout.bindingCount;++i) {
        const auto& b=layout.bindings[i];
        if (b.stage!=GraphicsResourceStageV1::Fragment) return false;
        switch(b.kind) {
        case GraphicsResourceKindV1::SampledTexture2D:
            ++images; break;
        case GraphicsResourceKindV1::SampledTextureCube:
            ++cubes; break;
        case GraphicsResourceKindV1::UniformBuffer:
            ++uniforms;
            materialUniform=materialUniform || b.binding==5u;
            sceneUniform=sceneUniform || b.binding==9u;
            break;
        default:
            return false;
        }
    }
    return images>=2u && images<=4u && cubes==1u && uniforms==2u &&
           materialUniform && sceneUniform;
}

// Pipelines are described, not assembled: one obvious way, few permutations
// (afternoon pillar). v1 pipelines use the engine's fixed vertex layout
// ({ float3 position, float3 color }) and a single 64-byte root-constant
// block — the exact verified demo surface; generalization is a later,
// explicit contract change.
// BEP015: two whole-buffer fragment SRVs, either a diagnostic-only
// layout or the existing scene-lit PBR layout plus bindings 10 and 11.
inline constexpr bool IsGraphicsLocalLightLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout))return false;
    std::uint32_t mask=0,n=0;
    GraphicsResourceBindingV1 legacy[7]{};
    for(unsigned i=0;i<layout.bindingCount;++i){
        const auto& b=layout.bindings[i];
        if(b.kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer){
            if(b.stage!=GraphicsResourceStageV1::Fragment||(b.binding!=10&&b.binding!=11))return false;
            mask|=1u<<(b.binding-10);
        }else{
            if(n>=7)return false;
            legacy[n++]=b;
        }
    }
    return mask==3&&(n==0||IsGraphicsSceneLitPbrLayoutV1({1,legacy,n}));
}
// BC017-B: exact weather layout extended with two fragment storage buffers.
inline constexpr bool IsGraphicsSolarCacheLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout)||layout.bindingCount!=6)return false;
    unsigned mask=0;GraphicsResourceBindingV1 legacy[4]{};unsigned n=0;
    for(unsigned i=0;i<layout.bindingCount;++i){
        const auto& b=layout.bindings[i];
        if(b.kind==GraphicsResourceKindV1::ReadOnlyStorageBuffer){
            if(b.stage!=GraphicsResourceStageV1::Fragment||(b.binding!=10&&b.binding!=11))return false;
            mask|=1u<<(b.binding-10);
        }else{if(n>=4)return false;legacy[n++]=b;}
    }
    return mask==3&&n==4&&IsGraphicsWeatherCacheLayoutV1({1,legacy,n});
}
inline constexpr bool IsGraphicsSolarHistoryLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout)||layout.bindingCount!=7)return false;
    GraphicsResourceBindingV1 base[6]{};unsigned n=0;bool history=false;
    for(unsigned i=0;i<layout.bindingCount;++i){
        const auto& b=layout.bindings[i];
        if(b.binding==12){if(b.kind!=GraphicsResourceKindV1::ReadOnlyStorageBuffer||b.stage!=GraphicsResourceStageV1::Fragment)return false;history=true;}
        else {if(n>=6)return false;base[n++]=b;}
    }
    return history&&n==6&&IsGraphicsSolarCacheLayoutV1({1,base,n});
}
// Exact extension of scene-lit local PBR: one sampled shadow and UBO.
inline constexpr bool IsGraphicsSunShadowLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout))return false;
    GraphicsResourceBindingV1 legacy[9]{};
    unsigned n=0,mask=0;
    for(unsigned i=0;i<layout.bindingCount;++i){
        const auto& b=layout.bindings[i];
        if(b.binding==12||b.binding==13){
            if(b.stage!=GraphicsResourceStageV1::Fragment||
               b.kind!=(b.binding==12?GraphicsResourceKindV1::SampledTexture2D:GraphicsResourceKindV1::UniformBuffer))return false;
            mask|=1u<<(b.binding-12);
        }else{if(n>=9)return false;legacy[n++]=b;}
    }
    return mask==3&&n>=7&&IsGraphicsLocalLightLayoutV1({1,legacy,n});
}
// LS006: exact existing sun-shadow layout plus a point depth atlas and table.
inline constexpr bool IsGraphicsPointShadowLayoutV1(const GraphicsResourceLayoutV1& layout) noexcept {
    if(!ValidateGraphicsResourceLayoutV1(layout)||layout.bindingCount<11||layout.bindingCount>13)return false;
    GraphicsResourceBindingV1 base[11]{};unsigned n=0,mask=0;
    for(unsigned i=0;i<layout.bindingCount;++i){
        const auto& b=layout.bindings[i];
        if(b.binding==14||b.binding==15){
            if(b.stage!=GraphicsResourceStageV1::Fragment||b.kind!=(b.binding==14?GraphicsResourceKindV1::SampledTexture2D:GraphicsResourceKindV1::ReadOnlyStorageBuffer)||
                b.addressU!=GraphicsTextureAddressV1::Clamp||b.addressV!=GraphicsTextureAddressV1::Clamp||b.maxAnisotropy!=1)return false;
            mask|=1u<<(b.binding-14);
        }else{if(n>=11)return false;base[n++]=b;}
    }
    return mask==3&&IsGraphicsSunShadowLayoutV1({1,base,n});
}
struct PipelineDesc {
    ShaderHandle vertexShader;
    ShaderHandle pixelShader;
    // Native depth-only region pipelines use zero color targets, no pixel
    // shader, D32 depth test/write, and the ordinary vertex transform ABI.
    std::uint8_t renderTargetCount = 1;
    TextureFormat renderTargetFormats[4] = {};
    TextureFormat depthFormat = TextureFormat::Unknown;
    bool depthTest = true;
    bool depthWrite = true;
    // Opt-in BH-001B 64-byte fragment lighting parameters. Legacy pipelines unchanged.
    bool directionalLightingV1 = false;
    // BH-001C.3: separate float3 normal vertex stream (slot 2), opt-in only.
    bool normalStreamV1 = false;
    // H1.0B.1: optional separate float2 UV0 per-vertex stream, slot 3.
    // Does not change the stable 24-byte position/color MeshVertex ABI.
    bool texcoordStreamV1 = false;
    // H1.0D.2: optional authored float4 tangent (xyz + handedness w), slot 4.
    // Tangent pipelines require both normal and UV0 streams.
    bool tangentStreamV1 = false;
    // Optional 48-byte vertex-stage inverse-transpose normal matrix.
    bool normalMatrixV1 = false;
    // H1.0D.2: expands the opted-in b2 / Vulkan offset-128 normal block
    // from 48 to 96 bytes: inverse-transpose normal rows followed by the
    // forward world-linear tangent rows. Requires normalMatrixV1 and
    // tangentStreamV1; legacy normal-only pipelines remain 48 bytes.
    bool tangentFrameV1 = false;
    // BH-001C.5: opt-in 32-byte fragment material constants (GGX).
    bool materialV1 = false;
    // Horizon One H0.1: opt-in sampled RGBA8 color texture at t0/s0.
    // Legacy graphics pipelines retain their original descriptor layout.
    bool sampledColorTextureV1 = false;
    // Mutually exclusive with the legacy sampledColorTextureV1 switch.
    // CreatePipeline copies the declared binding number; input pointer need
    // only remain alive until CreatePipeline returns.
    const GraphicsResourceLayoutV1* graphicsResourceLayoutV1 = nullptr;
    // H1.0F: versioned opt-in raster state. Front winding is explicit so
    // imported formats such as glTF can use their required CCW convention.
    // Alpha blend is straight source-alpha over destination; callers decide depthWrite.
    GraphicsCullModeV1 cullModeV1 = GraphicsCullModeV1::None;
    GraphicsFrontFaceV1 frontFaceV1 = GraphicsFrontFaceV1::Clockwise;
    GraphicsBlendModeV1 blendModeV1 = GraphicsBlendModeV1::Opaque;
    // H3.6B-007 opt-in native color-attachment write mask.
    // 0xF writes RGBA (legacy behavior); 0x7 writes RGB and preserves the
    // existing alpha/opaque-coverage bit. Other masks fail closed on native.
    std::uint8_t colorWriteMaskV1 = 0xFu;
    // Explicit depth-only cutout ABI: UV0/normal streams, texture3 and UBO5.
    bool depthAlphaTestV1 = false;
    // Opt-in read-only equality test for a matching depth prepass.
    bool depthEqualV1 = false;
    // Explicit, capability-checked polygon rasterization. Native opt-in only;
    // default solid preserves all prior pipeline state.
    GraphicsFillModeV1 fillModeV1 = GraphicsFillModeV1::Solid;
};

// ---------------------------------------------------------------------------
// Synchronization. The engine's correctness-first posture (fence-tagged
// deferred retirement, see engine/deferred_retirement.h) requires every
// backend to expose: a monotonically increasing fence value the scheduler can
// signal, poll, and host-wait on. Binary-only-fence backends (Tier <= 2)
// emulate this with an internal event queue and report the emulation
// honestly in their diagnostics.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Errors. Backends never assert on validation failures; they return errors.
// A creation function that cannot honor its description returns a null handle
// and the device records a diagnostic string retrievable via LastError().
// Errors are data (for BlackEngine_Diagnose and the future MCP server), not
// message boxes.
// ---------------------------------------------------------------------------

} // namespace black::rhi
