#pragma once

// Black Engine frame graph: declarative resource-use schedule.
// Compilation is CPU-only. Native barriers and transient heap binding are
// deliberately separate backend work; this module never pretends to execute them.

#include "rhi/rhi_types.h"

namespace black::rhi { class IDevice; }

#include <cstdint>
#include <string>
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

struct CompiledFrameGraph {
    std::vector<FrameGraphPass> executionOrder;
    std::vector<FrameGraphBarrier> barriers;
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
    bool BeginPass(FrameGraphPass pass, std::string& error);
    bool EndPass(FrameGraphPass pass, std::string& error);
    bool Complete(std::string& error) const;

private:
    rhi::IDevice* device_ = nullptr;
    rhi::CommandListHandle command_{};
    const CompiledFrameGraph* graph_ = nullptr;
    std::vector<rhi::TextureHandle> resources_;
    std::size_t nextPass_ = 0;
    FrameGraphPass activePass_{};
};

class FrameGraph {
public:
    FrameGraphResource CreateResource(std::string name, const FrameGraphResourceDesc& desc);
    FrameGraphPass AddPass(std::string name, std::vector<FrameGraphUse> uses,
                           std::vector<FrameGraphPass> dependsOn = {});
    bool Compile(CompiledFrameGraph& out, std::string& error) const;
    void Clear() noexcept;
    std::size_t ResourceCount() const noexcept { return resources_.size(); }
    std::size_t PassCount() const noexcept { return passes_.size(); }

private:
    struct ResourceRecord { std::string name; FrameGraphResourceDesc desc; };
    struct PassRecord {
        std::string name;
        std::vector<FrameGraphUse> uses;
        std::vector<FrameGraphPass> dependsOn;
    };
    std::vector<ResourceRecord> resources_;
    std::vector<PassRecord> passes_;
};

} // namespace black
