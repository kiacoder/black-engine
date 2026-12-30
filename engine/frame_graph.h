#pragma once

// Black Engine frame graph: declarative resource-use schedule.
// Compilation is CPU-only. Native barriers and transient heap binding are
// deliberately separate backend work; this module never pretends to execute them.

#include "rhi/rhi_types.h"

namespace black::rhi { class IDevice; }

#include <cstdint>
#include <chrono>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace black {

struct FrameGraphResource {
    std::uint32_t index = UINT32_MAX;
    constexpr explicit operator bool() const noexcept { return index != UINT32_MAX; }
    friend constexpr bool operator==(FrameGraphResource, FrameGraphResource) = default;
};

struct FrameGraphPass {
    std::uint32_t index = UINT32_MAX;
    constexpr explicit operator bool() const noexcept { return index != UINT32_MAX; }
    friend constexpr bool operator==(FrameGraphPass, FrameGraphPass) = default;
};

enum class FrameGraphUsage : std::uint8_t {
    ColorAttachmentWrite,
    DepthAttachmentWrite,
    ShaderRead,
    StorageRead,
    StorageWrite,
    CopySource,
    CopyDestination,
    Present,
};

struct FrameGraphResourceDesc {
    rhi::TextureDesc texture{};
    bool imported = false;
    bool transient = true;
    bool hasInitialUsage = false;
    FrameGraphUsage initialUsage = FrameGraphUsage::Present;
};

// Required passes cannot be omitted. Optional writes must be disabled before
// compilation, allowing resource dependencies/lifetimes to be replanned.
enum class FrameGraphPassMode : std::uint8_t { Required, OptionalEnabled, OptionalDisabled };

struct FrameGraphUse {
    FrameGraphResource resource{};
    FrameGraphUsage usage = FrameGraphUsage::ShaderRead;
};

struct FrameGraphBarrier {
    FrameGraphResource resource{};
    FrameGraphPass beforePass{};
    FrameGraphUsage before = FrameGraphUsage::Present;
    FrameGraphUsage after = FrameGraphUsage::ShaderRead;
    bool fromUndefined = false;
    bool aliasing = false;
    FrameGraphResource previousOccupant{};
};

struct FrameGraphResourcePlan {
    std::uint32_t firstUse = UINT32_MAX;
    std::uint32_t lastUse = UINT32_MAX;
    std::uint32_t aliasSlot = UINT32_MAX;
    bool imported = false;
};

struct FrameGraphDependency { FrameGraphPass producer{},consumer{}; };
struct FrameGraphBarrierSpan { std::size_t offset=0,count=0; };
struct FrameGraphPassTimingV1 {
    FrameGraphPass pass{};
    rhi::GpuTimestampScope scope=rhi::GpuTimestampScope::Count;
    std::uint64_t cpuNanoseconds=0;
};
struct CompiledFrameGraph {
    std::vector<FrameGraphPass> executionOrder;
    std::vector<std::string> passNames; // stable declaration handle index
    std::vector<FrameGraphPassMode> passModes;
    std::vector<bool> canSkipBody; // optional read-only, no explicit dependents
    std::vector<FrameGraphBarrier> barriers;
    std::vector<FrameGraphDependency> dependencies;
    std::vector<FrameGraphBarrierSpan> barrierSpans; // indexed by pass handle
    std::vector<FrameGraphResourcePlan> resources;
    std::uint32_t transientAllocationCount = 0;
};

// Validates the runtime handle table against the compiled resource plan.
// A null handle is permitted only for imported resources owned by an external
// API (for example, a swap-chain image); every used engine-owned resource must
// have a concrete texture handle before execution begins.
bool ValidateFrameGraphResourceBindings(
    const CompiledFrameGraph& graph,
    const std::vector<rhi::TextureHandle>& resources,
    std::string& error);

// Runtime schedule executor. The renderer supplies pass bodies, while this
// object owns topological order, resource transitions, and alias handoffs.
class FrameGraphExecution {
public:
    FrameGraphExecution(rhi::IDevice& device, rhi::CommandListHandle command,
                        const CompiledFrameGraph& graph,
                        std::vector<rhi::TextureHandle> resources);
    // Configure before execution; each GPU scope may appear once per list.
    bool EnablePassTiming(FrameGraphPass pass,rhi::GpuTimestampScope scope,bool gpu);
    const std::vector<FrameGraphPassTimingV1>& Timings() const noexcept {return timings_;}
    bool BeginPass(FrameGraphPass pass, std::string& error);
    bool EndPass(FrameGraphPass pass, std::string& error);
    // Disabled optional pass is absent from the compiled plan. An enabled,
    // explicitly skippable read-only pass retains barriers but runs no body.
    bool SkipPass(FrameGraphPass pass, std::string& error);
    bool Complete(std::string& error) const;

private:
    bool BeginPassInternal(FrameGraphPass pass, std::string& error, bool recordTiming);
    rhi::IDevice* device_ = nullptr;
    rhi::CommandListHandle command_{};
    const CompiledFrameGraph* graph_ = nullptr;
    std::vector<rhi::TextureHandle> resources_;
    std::size_t nextPass_ = 0;
    FrameGraphPass activePass_{};
    std::vector<FrameGraphPassTimingV1> timings_;
    std::vector<bool> timingGpu_;
    std::chrono::steady_clock::time_point timingStart_{};
    std::size_t activeTiming_=SIZE_MAX;
};

class FrameGraph {
public:
    FrameGraph() = default;
    FrameGraph(const FrameGraph& other);
    FrameGraph(FrameGraph&& other) noexcept { Swap(other); }
    FrameGraph& operator=(FrameGraph other) noexcept { Swap(other); return *this; }
    FrameGraphResource CreateResource(std::string name, const FrameGraphResourceDesc& desc);
    FrameGraphPass AddPass(std::string name, std::vector<FrameGraphUse> uses,
                           std::vector<FrameGraphPass> dependsOn = {},
                           FrameGraphPassMode mode = FrameGraphPassMode::Required);
    bool SetOptionalPassEnabled(FrameGraphPass pass, bool enabled) noexcept;
    bool Compile(CompiledFrameGraph& out, std::string& error) const;
    bool SameSchedule(const FrameGraph& other) const noexcept;
    void DropDebugNames() noexcept {for(auto& r:resources_)r.desc.texture.debugName=nullptr;}
    void Clear() noexcept;
    std::size_t ResourceCount() const noexcept { return resources_.size(); }
    std::size_t PassCount() const noexcept { return passes_.size(); }

private:
    struct ResourceRecord { std::string name; FrameGraphResourceDesc desc; };
    struct PassRecord {
        std::string name;
        std::vector<FrameGraphUse> uses;
        std::vector<FrameGraphPass> dependsOn;
        FrameGraphPassMode mode = FrameGraphPassMode::Required;
    };
    void Swap(FrameGraph& other) noexcept;
    std::vector<ResourceRecord> resources_;
    std::vector<PassRecord> passes_;
    // Large schedules use exact owning name indexes; small schedules retain
    // the allocation-free linear check. Handles remain declaration ordered.
    std::unique_ptr<std::unordered_set<std::string>> resourceNames_;
    std::unique_ptr<std::unordered_set<std::string>> passNames_;
};

// BEP-002: CPU-only bounded schedule cache. No GPU handles.
// Returned pointer remains valid until next Resolve or Clear.
struct FrameGraphCacheStatsV1 {
    std::uint64_t hits=0,misses=0,compiles=0,evictions=0;
};
class FrameGraphCacheV1 {
public:
    bool Resolve(const FrameGraph& graph,const CompiledFrameGraph*& plan,std::string& error);
    void Clear() noexcept;
    const FrameGraphCacheStatsV1& Stats() const noexcept {return stats_;}
private:
    struct Entry {FrameGraph graph;CompiledFrameGraph plan;};
    std::vector<Entry> entries_;
    std::size_t next_=0;
    FrameGraphCacheStatsV1 stats_{};
};

} // namespace black
