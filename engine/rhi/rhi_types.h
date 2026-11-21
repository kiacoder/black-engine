#pragma once

// Black Engine RHI (Render Hardware Interface) — public types.
//
// This header is the frozen contract surface between the engine's renderer
// and every graphics backend (Direct3D, Vulkan, Metal, OpenGL, OpenGL ES,
// WebGPU). It deliberately contains no platform headers and no virtual
// functions; it is pure data so every backend and CPU test can include it.
//
// See docs/RHI_CONTRACT.md for the normative contract document.

#include <cstdint>
namespace black::rhi {

// ---------------------------------------------------------------------------
// API families. Priority is the Director's deployment ordering (lower is
// earlier): Direct3D first (Windows founding backend), then Vulkan (Windows,
// Linux, Android), OpenGL (older desktop), OpenGL ES (older mobile), WebGPU
// (browser), WebGL (browser, legacy). Metal was dropped by Director directive
// on 2026-11-13. The ordering is deployment priority only — it does not rank
// capability.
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

// Typed handle wrappers. Implicitly constructible from a base Handle so
// backend-internal helpers can return failures uniformly.
struct BufferHandle : Handle {
    BufferHandle() = default;
    constexpr BufferHandle(Handle h) noexcept : Handle(h) {}
};
struct ComputePipelineHandle : Handle {
    ComputePipelineHandle() = default;
    constexpr ComputePipelineHandle(Handle h) noexcept : Handle(h) {}
};
struct TextureHandle : Handle {
    TextureHandle() = default;
    constexpr TextureHandle(Handle h) noexcept : Handle(h) {}
};
struct TextureHeapHandle : Handle {
    TextureHeapHandle() = default;
    constexpr TextureHeapHandle(Handle h) noexcept : Handle(h) {}
};
struct ShaderHandle : Handle {
    ShaderHandle() = default;
    constexpr ShaderHandle(Handle h) noexcept : Handle(h) {}
};
struct PipelineHandle : Handle {
    PipelineHandle() = default;
    constexpr PipelineHandle(Handle h) noexcept : Handle(h) {}
};
struct SwapChainHandle : Handle {
    SwapChainHandle() = default;
    constexpr SwapChainHandle(Handle h) noexcept : Handle(h) {}
};
struct FenceHandle : Handle {
    FenceHandle() = default;
    constexpr FenceHandle(Handle h) noexcept : Handle(h) {}
};
struct CommandListHandle : Handle {
    CommandListHandle() = default;
    constexpr CommandListHandle(Handle h) noexcept : Handle(h) {}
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
    Count = 3,
};

constexpr std::uint32_t kGpuTimestampScopeCount =
    static_cast<std::uint32_t>(GpuTimestampScope::Count);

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

struct TextureDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    TextureFormat format = TextureFormat::Unknown;
    std::uint16_t usage = 0;              // bitmask of TextureUsage
    MemoryResidency residency = MemoryResidency::DeviceLocal;
    const wchar_t* debugName = nullptr;
};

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
struct GraphicsResourceBindingV1 {
    std::uint32_t binding = 0; // HLSL tN/sN, Vulkan set=0 binding=N
    GraphicsResourceKindV1 kind = GraphicsResourceKindV1::SampledTexture2D;
    GraphicsResourceStageV1 stage = GraphicsResourceStageV1::Fragment;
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
        if (b.binding > 15 ||
            (b.stage != GraphicsResourceStageV1::Vertex &&
             b.stage != GraphicsResourceStageV1::Fragment)) return false;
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

// Pipelines are described, not assembled: one obvious way, few permutations
// (afternoon pillar). v1 pipelines use the engine's fixed vertex layout
// ({ float3 position, float3 color }) and a single 64-byte root-constant
// block — the exact verified demo surface; generalization is a later,
// explicit contract change.
struct PipelineDesc {
    ShaderHandle vertexShader;
    ShaderHandle pixelShader;
    std::uint8_t renderTargetCount = 1;
    TextureFormat renderTargetFormats[4] = {};
    TextureFormat depthFormat = TextureFormat::Unknown;
    bool depthTest = true;
    bool depthWrite = true;
    // Opt-in BH-001B 64-byte fragment lighting parameters. Legacy pipelines unchanged.
    bool directionalLightingV1 = false;
    // BH-001C.3: separate float3 normal vertex stream (slot 2), opt-in only.
    bool normalStreamV1 = false;
    // Optional 48-byte vertex-stage inverse-transpose normal matrix.
    bool normalMatrixV1 = false;
    // BH-001C.5: opt-in 32-byte fragment material constants (GGX).
    bool materialV1 = false;
    // Horizon One H0.1: opt-in sampled RGBA8 color texture at t0/s0.
    // Legacy graphics pipelines retain their original descriptor layout.
    bool sampledColorTextureV1 = false;
    // Mutually exclusive with the legacy sampledColorTextureV1 switch.
    // CreatePipeline copies the declared binding number; input pointer need
    // only remain alive until CreatePipeline returns.
    const GraphicsResourceLayoutV1* graphicsResourceLayoutV1 = nullptr;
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
