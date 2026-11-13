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
// (browser). Metal was dropped by Director directive on 2026-11-13. The
// ordering is deployment priority only — it does not rank capability.
// ---------------------------------------------------------------------------
enum class Api : std::uint8_t {
    Direct3D = 1,
    Vulkan = 2,
    OpenGL = 3,
    OpenGL_ES = 4,
    WebGPU = 5,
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

struct BufferHandle : Handle {};
struct TextureHandle : Handle {};
struct PipelineHandle : Handle {};
struct SwapChainHandle : Handle {};
struct FenceHandle : Handle {};
struct CommandListHandle : Handle {};

// ---------------------------------------------------------------------------
// Resource descriptions. Deliberately minimal (afternoon pillar): every field
// has a sensible default and backends must reject honestly what they cannot
// represent rather than silently degrade.
// ---------------------------------------------------------------------------
enum class BufferUsage : std::uint16_t {
    Vertex = 1 << 0,
    Index = 1 << 1,
    Uniform = 1 << 2,
    Storage = 1 << 3,          // compute-writable; Tier 3+
    IndirectArgs = 1 << 4,     // Tier 4+
    CopySource = 1 << 5,
    CopyDestination = 1 << 6,
};

enum class MemoryResidency : std::uint8_t {
    DeviceLocal,   // default heap — the normal case
    HostVisible,   // upload/readback semantics
    Sparse,        // Tier 5 only: virtually paged
};

struct BufferDesc {
    std::uint64_t sizeBytes = 0;
    std::uint16_t usage = 0;              // bitmask of BufferUsage
    MemoryResidency residency = MemoryResidency::DeviceLocal;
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
};

struct TextureDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    TextureFormat format = TextureFormat::Unknown;
    std::uint16_t usage = 0;              // bitmask of TextureUsage
    MemoryResidency residency = MemoryResidency::DeviceLocal;
    const wchar_t* debugName = nullptr;
};

// Pipelines are described, not assembled: one obvious way, few permutations
// (afternoon pillar). Shader bytecodes are backend-authored (see the contract
// document's shader strategy; per-backend shader ingestion is an open
// question tracked in docs/RHI_CONTRACT.md).
struct PipelineDesc {
    // Shader stages as pre-compiled backend-native blobs at first; the
    // source-level strategy is decided per backend under Article Zero.
    const void* vertexShader = nullptr;
    std::uint64_t vertexShaderSize = 0;
    const void* pixelShader = nullptr;
    std::uint64_t pixelShaderSize = 0;
    std::uint8_t renderTargetCount = 1;
    TextureFormat renderTargetFormats[4] = {};
    TextureFormat depthFormat = TextureFormat::Unknown;
    bool depthTest = true;
    bool depthWrite = true;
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
