#include "frame_graph.h"
#include "rhi/rhi_device.h"

#include <algorithm>
#include <queue>
#include <utility>

namespace black {
namespace {

bool Reads(FrameGraphUsage usage) noexcept {
    return usage == FrameGraphUsage::ShaderRead ||
           usage == FrameGraphUsage::StorageRead ||
           usage == FrameGraphUsage::CopySource ||
           usage == FrameGraphUsage::Present;
}

bool Writes(FrameGraphUsage usage) noexcept {
    return usage == FrameGraphUsage::ColorAttachmentWrite ||
           usage == FrameGraphUsage::DepthAttachmentWrite ||
           usage == FrameGraphUsage::StorageWrite ||
           usage == FrameGraphUsage::CopyDestination;
}

bool SupportsUsage(const rhi::TextureDesc& desc, FrameGraphUsage usage) noexcept {
    const auto has = [&](rhi::TextureUsage flag) {
        return (desc.usage & static_cast<std::uint16_t>(flag)) != 0;
    };
    switch (usage) {
    case FrameGraphUsage::ColorAttachmentWrite: return has(rhi::TextureUsage::RenderTarget);
    case FrameGraphUsage::DepthAttachmentWrite: return has(rhi::TextureUsage::DepthStencil);
    case FrameGraphUsage::ShaderRead: return has(rhi::TextureUsage::Sampled);
    case FrameGraphUsage::StorageRead:
    case FrameGraphUsage::StorageWrite: return has(rhi::TextureUsage::Storage);
    case FrameGraphUsage::CopySource: return has(rhi::TextureUsage::CopySource);
    case FrameGraphUsage::CopyDestination: return has(rhi::TextureUsage::CopyDestination);
    case FrameGraphUsage::Present: return true; // Swap-chain presentation is executor-owned.
    }
    return false;
}

bool Compatible(const rhi::TextureDesc& a, const rhi::TextureDesc& b) noexcept {
    return a.width == b.width && a.height == b.height && a.format == b.format &&
           a.usage == b.usage && a.residency == b.residency &&
           a.dimension == b.dimension && a.mipLevels == b.mipLevels;
}

bool ValidDesc(const FrameGraphResourceDesc& desc) noexcept {
    const bool validInitialUsage = Reads(desc.initialUsage) || Writes(desc.initialUsage);
    return rhi::ValidateTextureShapeV1(desc.texture) &&
           desc.texture.format != rhi::TextureFormat::Unknown && desc.texture.usage != 0 &&
           (!desc.imported || (desc.hasInitialUsage && validInitialUsage &&
                                  SupportsUsage(desc.texture, desc.initialUsage)));
}

// Keep the common small frame graph free of per-name hash allocations. At
// the threshold, build the owning index transactionally. A failed vector
// append rolls back an already inserted name; records remain the authority.
template<class Record>
bool AppendNamed(std::vector<Record>& records,std::unique_ptr<std::unordered_set<std::string>>& names,Record record) {
    constexpr std::size_t threshold=32;
    if(records.size()>=UINT32_MAX) return false;
    if(records.size()<threshold) {
        for(const auto& existing:records) if(existing.name==record.name) return false;
        records.push_back(std::move(record));
        return true;
    }
    if(!names) {
        // A rejected declaration at the boundary need not build an index.
        for(const auto& existing:records) if(existing.name==record.name) return false;
        auto next=std::make_unique<std::unordered_set<std::string>>();
        next->reserve(records.size()+1);
        for(const auto& existing:records) next->insert(existing.name);
        if(!next->insert(record.name).second)return false;
        records.push_back(std::move(record));
        names=std::move(next);
        return true;
    }
    const auto [it,inserted]=names->insert(record.name);
    if(!inserted)return false;
    try {
        records.push_back(std::move(record));
    } catch(...) {
        names->erase(it);
        throw;
    }
    return true;
}

} // namespace

FrameGraph::FrameGraph(const FrameGraph& other)
    : resources_(other.resources_),passes_(other.passes_),
      resourceNames_(other.resourceNames_?std::make_unique<std::unordered_set<std::string>>(*other.resourceNames_):nullptr),
      passNames_(other.passNames_?std::make_unique<std::unordered_set<std::string>>(*other.passNames_):nullptr) {}

void FrameGraph::Swap(FrameGraph& other) noexcept {
    resources_.swap(other.resources_);
    passes_.swap(other.passes_);
    resourceNames_.swap(other.resourceNames_);
    passNames_.swap(other.passNames_);
}

FrameGraphResource FrameGraph::CreateResource(std::string name, const FrameGraphResourceDesc& desc) {
    if (name.empty() || !ValidDesc(desc)) return {};
    if(!AppendNamed(resources_,resourceNames_,ResourceRecord{std::move(name),desc}))return {};
    return {static_cast<std::uint32_t>(resources_.size()-1)};
}

FrameGraphPass FrameGraph::AddPass(std::string name, std::vector<FrameGraphUse> uses,
                                   std::vector<FrameGraphPass> dependsOn, FrameGraphPassMode mode) {
    if (name.empty() || (mode != FrameGraphPassMode::Required &&
        mode != FrameGraphPassMode::OptionalEnabled && mode != FrameGraphPassMode::OptionalDisabled)) return {};
    if(!AppendNamed(passes_,passNames_,PassRecord{std::move(name),std::move(uses),std::move(dependsOn),mode}))return {};
    return {static_cast<std::uint32_t>(passes_.size()-1)};
}

bool FrameGraph::SetOptionalPassEnabled(FrameGraphPass pass, bool enabled) noexcept {
    if (!pass || pass.index >= passes_.size() || passes_[pass.index].mode == FrameGraphPassMode::Required)
        return false;
    passes_[pass.index].mode = enabled ? FrameGraphPassMode::OptionalEnabled : FrameGraphPassMode::OptionalDisabled;
    return true;
}

bool FrameGraph::Compile(CompiledFrameGraph& out, std::string& error) const {
    out = {};
    error.clear();
    const std::size_t passCount = passes_.size();
    const std::size_t resourceCount = resources_.size();
    if (passCount > UINT32_MAX || resourceCount > UINT32_MAX) {
        error = "FrameGraph exceeds 32-bit handle capacity";
        return false;
    }

    const auto enabled = [&](std::uint32_t p) {
        return passes_[p].mode != FrameGraphPassMode::OptionalDisabled;
    };
    std::size_t activeCount=0;
    out.passNames.reserve(passCount);
    out.passModes.reserve(passCount);
    out.canSkipBody.resize(passCount,false);
    for (std::uint32_t p=0; p<passCount; ++p) {
        const auto& pass=passes_[p];
        out.passNames.push_back(pass.name);
        out.passModes.push_back(pass.mode);
        if (enabled(p)) ++activeCount;
        out.canSkipBody[p]=pass.mode==FrameGraphPassMode::OptionalEnabled &&
            std::none_of(pass.uses.begin(),pass.uses.end(),[](const auto& use) {
                return Writes(use.usage) || use.usage==FrameGraphUsage::Present;
            });
    }
    std::vector<std::vector<std::uint32_t>> edges(passCount);
    std::vector<std::uint32_t> indegree(passCount, 0);
    auto addEdge = [&](std::uint32_t from, std::uint32_t to) {
        auto& list = edges[from];
        if (std::find(list.begin(), list.end(), to) == list.end()) {
            list.push_back(to);
            ++indegree[to];
        }
    };

    for (std::uint32_t p = 0; p < passCount; ++p) {
        for (const auto dependency : passes_[p].dependsOn) {
            if (!dependency || dependency.index >= passCount || dependency.index == p) {
                error = "FrameGraph pass has an invalid/self dependency";
                return false;
            }
            if (!enabled(p)) continue;
            if (!enabled(dependency.index)) {
                error = "FrameGraph active pass '" + passes_[p].name +
                    "' explicitly depends on disabled pass '" + passes_[dependency.index].name + "'";
                return false;
            }
            out.canSkipBody[dependency.index]=false; // explicit dependency may imply non-resource side effects
            addEdge(dependency.index, p);
        }
    }

    struct History {
        std::uint32_t writer = UINT32_MAX;
        std::vector<std::uint32_t> readers;
        bool initialized = false;
    };
    std::vector<History> history(resourceCount);
    for (std::uint32_t r = 0; r < resourceCount; ++r)
        history[r].initialized = resources_[r].desc.imported;

    // Hazards are inferred in declaration order. A read depends on the latest
    // writer; a write depends on that writer and every reader since it.
    for (std::uint32_t p = 0; p < passCount; ++p) {
        const auto& pass = passes_[p];
        for (std::size_t i = 0; i < pass.uses.size(); ++i) {
            const auto& use = pass.uses[i];
            if (!use.resource || use.resource.index >= resourceCount) {
                error = "FrameGraph pass references an invalid resource";
                return false;
            }
            for (std::size_t j = 0; j < i; ++j) {
                if (pass.uses[j].resource == use.resource) {
                    error = "FrameGraph pass declares the same resource more than once";
                    return false;
                }
            }
            if (!Reads(use.usage) && !Writes(use.usage)) {
                error = "FrameGraph resource use has no read/write semantics";
                return false;
            }
            if (!SupportsUsage(resources_[use.resource.index].desc.texture, use.usage)) {
                error = "FrameGraph resource description does not support the declared usage";
                return false;
            }
            // Still validate the declaration of a disabled optional pass,
            // but do not infer hazards or initialize resources from its body.
            if (!enabled(p)) continue;
            History& h = history[use.resource.index];
            if (Reads(use.usage) && !h.initialized) {
                error = "FrameGraph pass '" + pass.name + "' reads transient resource '" +
                    resources_[use.resource.index].name + "' before its first write";
                return false;
            }
            if (h.writer != UINT32_MAX) addEdge(h.writer, p);
            if (Writes(use.usage)) {
                for (const auto reader : h.readers) addEdge(reader, p);
                h.readers.clear();
                h.writer = p;
                h.initialized = true;
            } else {
                h.readers.push_back(p);
            }
        }
    }

    // Stable Kahn sort: independent passes retain declaration order.
    std::priority_queue<std::uint32_t, std::vector<std::uint32_t>, std::greater<>> ready;
    for (std::uint32_t p = 0; p < passCount; ++p)
        if (enabled(p) && indegree[p] == 0) ready.push(p);
    std::vector<std::uint32_t> order;
    order.reserve(passCount);
    while (!ready.empty()) {
        const auto p = ready.top();
        ready.pop();
        order.push_back(p);
        for (const auto next : edges[p])
            if (--indegree[next] == 0) ready.push(next);
    }
    if (order.size() != activeCount) {
        error = "FrameGraph contains a dependency cycle";
        return false;
    }

    for(std::uint32_t from=0;from<passCount;++from)
        for(auto to:edges[from])out.dependencies.push_back({{from},{to}});
    std::vector<std::uint32_t> position(passCount);
    out.executionOrder.reserve(passCount);
    for (std::uint32_t i = 0; i < order.size(); ++i) {
        position[order[i]] = i;
        out.executionOrder.push_back({order[i]});
    }

    out.resources.resize(resourceCount);
    for (std::uint32_t r = 0; r < resourceCount; ++r)
        out.resources[r].imported = resources_[r].desc.imported;
    for (std::uint32_t p = 0; p < passCount; ++p) {
        if (!enabled(p)) continue;
        const auto at = position[p];
        for (const auto& use : passes_[p].uses) {
            auto& plan = out.resources[use.resource.index];
            if (plan.firstUse == UINT32_MAX || at < plan.firstUse) plan.firstUse = at;
            if (plan.lastUse == UINT32_MAX || at > plan.lastUse) plan.lastUse = at;
        }
    }

    // Greedy interval coloring. Only exactly compatible transient textures
    // alias; inclusive lifetimes that touch the same pass overlap.
    struct Slot { rhi::TextureDesc desc; std::uint32_t lastUse; std::uint32_t lastResource; };
    std::vector<std::uint32_t> candidates;
    for (std::uint32_t r = 0; r < resourceCount; ++r) {
        const auto& plan = out.resources[r];
        if (resources_[r].desc.imported || !resources_[r].desc.transient ||
            plan.firstUse == UINT32_MAX) continue;
        candidates.push_back(r);
    }
    std::stable_sort(candidates.begin(), candidates.end(), [&](auto a, auto b) {
        return out.resources[a].firstUse < out.resources[b].firstUse;
    });

    std::vector<Slot> slots;
    std::vector<FrameGraphBarrier> aliasBarriers;
    for (const auto r : candidates) {
        auto& plan = out.resources[r];
        std::uint32_t chosen = UINT32_MAX;
        for (std::uint32_t s = 0; s < slots.size(); ++s) {
            if (slots[s].lastUse < plan.firstUse &&
                Compatible(slots[s].desc, resources_[r].desc.texture)) {
                chosen = s;
                break;
            }
        }
        if (chosen == UINT32_MAX) {
            chosen = static_cast<std::uint32_t>(slots.size());
            slots.push_back({resources_[r].desc.texture, plan.lastUse, r});
        } else {
            const auto previous = slots[chosen].lastResource;
            const auto firstPass = out.executionOrder[plan.firstUse];
            aliasBarriers.push_back({{r}, firstPass, FrameGraphUsage::Present,
                                     FrameGraphUsage::Present, false, true, {previous}});
            slots[chosen].lastUse = plan.lastUse;
            slots[chosen].lastResource = r;
        }
        plan.aliasSlot = chosen;
    }
    out.transientAllocationCount = static_cast<std::uint32_t>(slots.size());

    std::vector<FrameGraphUsage> previousUsage(resourceCount, FrameGraphUsage::Present);
    std::vector<bool> seen(resourceCount, false);
    for (std::uint32_t r = 0; r < resourceCount; ++r) {
        if (!resources_[r].desc.imported) continue;
        seen[r] = true;
        previousUsage[r] = resources_[r].desc.initialUsage;
    }
    for (std::uint32_t at = 0; at < order.size(); ++at) {
        const auto p = order[at];
        for (const auto& use : passes_[p].uses) {
            const auto r = use.resource.index;
            if (!seen[r] || previousUsage[r] != use.usage ||
                (seen[r] && (Writes(previousUsage[r]) || Writes(use.usage)))) {
                out.barriers.push_back({use.resource, {p}, previousUsage[r], use.usage,
                                        !seen[r], false, {}});
            }
            seen[r] = true;
            previousUsage[r] = use.usage;
        }
    }
    out.barriers.insert(out.barriers.end(), aliasBarriers.begin(), aliasBarriers.end());
    std::stable_sort(out.barriers.begin(), out.barriers.end(), [&](const auto& a, const auto& b) {
        const auto aPosition = position[a.beforePass.index];
        const auto bPosition = position[b.beforePass.index];
        if (aPosition != bPosition) return aPosition < bPosition;
        return a.aliasing && !b.aliasing;
    });
    out.barrierSpans.resize(passCount);
    for(std::size_t i=0;i<out.barriers.size();++i){
        auto& span=out.barrierSpans[out.barriers[i].beforePass.index];
        if(!span.count)span.offset=i;
        ++span.count;
    }
    return true;
}

bool FrameGraph::SameSchedule(const FrameGraph& other) const noexcept {
    if(resources_.size()!=other.resources_.size()||passes_.size()!=other.passes_.size())return false;
    for(std::size_t i=0;i<resources_.size();++i){
        const auto& a=resources_[i];const auto& b=other.resources_[i];
        if(a.name!=b.name||!Compatible(a.desc.texture,b.desc.texture)||
            a.desc.imported!=b.desc.imported||a.desc.transient!=b.desc.transient||
            a.desc.hasInitialUsage!=b.desc.hasInitialUsage||a.desc.initialUsage!=b.desc.initialUsage)return false;
    }
    for(std::size_t i=0;i<passes_.size();++i){
        const auto& a=passes_[i];const auto& b=other.passes_[i];
        if(a.name!=b.name||a.mode!=b.mode||a.dependsOn!=b.dependsOn||a.uses.size()!=b.uses.size())return false;
        for(std::size_t j=0;j<a.uses.size();++j)
            if(a.uses[j].resource!=b.uses[j].resource||a.uses[j].usage!=b.uses[j].usage)return false;
    }
    return true;
}
bool FrameGraphCacheV1::Resolve(const FrameGraph& graph,const CompiledFrameGraph*& plan,std::string& error) {
    plan=nullptr;error.clear();
    for(const auto& e:entries_)if(e.graph.SameSchedule(graph)){
        ++stats_.hits;plan=&e.plan;return true;
    }
    ++stats_.misses;
    CompiledFrameGraph compiled;
    ++stats_.compiles;
    if(!graph.Compile(compiled,error))return false;
    Entry entry{graph,std::move(compiled)};
    entry.graph.DropDebugNames();
    constexpr std::size_t capacity=4;
    if(entries_.size()<capacity){
        entries_.push_back(std::move(entry));plan=&entries_.back().plan;
    }else{
        entries_[next_]=std::move(entry);plan=&entries_[next_].plan;
        next_=(next_+1)%capacity;++stats_.evictions;
    }
    return true;
}
void FrameGraphCacheV1::Clear() noexcept {entries_.clear();next_=0;stats_={};}

bool ValidateFrameGraphResourceBindings(
    const CompiledFrameGraph& graph,
    const std::vector<rhi::TextureHandle>& resources,
    std::string& error) {
    error.clear();
    if (resources.size() != graph.resources.size()) {
        error = "FrameGraphExecution: resource handle table size does not match compiled graph";
        return false;
    }
    for (std::size_t i = 0; i < graph.resources.size(); ++i) {
        const FrameGraphResourcePlan& plan = graph.resources[i];
        if (plan.firstUse == UINT32_MAX) continue; // unused resources need no runtime binding
        if (!resources[i] && !plan.imported) {
            error = "FrameGraphExecution: used engine-owned resource " + std::to_string(i) +
                    " has no runtime texture handle";
            return false;
        }
    }
    error.clear();
    return true;
}

FrameGraphExecution::FrameGraphExecution(
    rhi::IDevice& device, rhi::CommandListHandle command,
    const CompiledFrameGraph& graph, std::vector<rhi::TextureHandle> resources)
    : device_(&device), command_(command), graph_(&graph), resources_(std::move(resources)) {}

bool FrameGraphExecution::EnablePassTiming(FrameGraphPass pass,rhi::GpuTimestampScope scope,bool gpu) {
    if(!graph_||nextPass_||activePass_||!pass||
       std::find(graph_->executionOrder.begin(),graph_->executionOrder.end(),pass)==graph_->executionOrder.end()||
       scope==rhi::GpuTimestampScope::Frame||scope>=rhi::GpuTimestampScope::Count)return false;
    for(const auto& t:timings_)if(t.pass==pass||t.scope==scope)return false;
    timings_.push_back({pass,scope,0});timingGpu_.push_back(gpu&&device_->SupportsGpuTimestamps());return true;
}
bool FrameGraphExecution::BeginPass(FrameGraphPass pass, std::string& error) {
    return BeginPassInternal(pass,error,true);
}

bool FrameGraphExecution::BeginPassInternal(FrameGraphPass pass, std::string& error, bool recordTiming) {
    error.clear();
    if (!device_ || !graph_ || !command_ || activePass_ ||
        nextPass_ >= graph_->executionOrder.size() ||
        graph_->executionOrder[nextPass_] != pass) {
        error = "FrameGraphExecution: pass is invalid, nested, or out of compiled order";
        if (graph_ && nextPass_ < graph_->executionOrder.size()) {
            const auto expected=graph_->executionOrder[nextPass_].index;
            if (expected<graph_->passNames.size()) error += "; expected '" + graph_->passNames[expected] + "'";
        }
        return false;
    }
    if (!ValidateFrameGraphResourceBindings(*graph_, resources_, error)) return false;
    const auto textureFor = [&](FrameGraphResource resource) -> rhi::TextureHandle {
        return resource && resource.index < resources_.size() ? resources_[resource.index]
                                                               : rhi::TextureHandle{};
    };
    const auto stateFor = [](FrameGraphUsage usage) {
        switch (usage) {
        case FrameGraphUsage::ColorAttachmentWrite: return rhi::TextureState::ColorAttachment;
        case FrameGraphUsage::DepthAttachmentWrite: return rhi::TextureState::DepthAttachment;
        case FrameGraphUsage::ShaderRead: return rhi::TextureState::ShaderRead;
        case FrameGraphUsage::StorageRead:
        case FrameGraphUsage::StorageWrite: return rhi::TextureState::Storage;
        case FrameGraphUsage::CopySource: return rhi::TextureState::CopySource;
        case FrameGraphUsage::CopyDestination: return rhi::TextureState::CopyDestination;
        case FrameGraphUsage::Present: return rhi::TextureState::Present;
        }
        return rhi::TextureState::Undefined;
    };
    activeTiming_=SIZE_MAX;
    for(std::size_t i=0;recordTiming&&i<timings_.size();++i)if(timings_[i].pass==pass){
        activeTiming_=i;timingStart_=std::chrono::steady_clock::now();
        if(timingGpu_[i]&&!device_->BeginGpuTimestamp(command_,timings_[i].scope)){
            error="FrameGraphExecution: begin timestamp failed: "+device_->LastError();return false;
        }
        break;
    }
    if(pass.index>=graph_->barrierSpans.size()){
        error="FrameGraphExecution: missing barrier span";return false;
    }
    const auto span=graph_->barrierSpans[pass.index];
    if(span.offset>graph_->barriers.size()||span.count>graph_->barriers.size()-span.offset){
        error="FrameGraphExecution: invalid barrier span";return false;
    }
    for(std::size_t b=span.offset;b<span.offset+span.count;++b){
        const auto& barrier=graph_->barriers[b];
        if(barrier.beforePass!=pass){error="FrameGraphExecution: mismatched barrier span";return false;}
        const rhi::TextureHandle target = textureFor(barrier.resource);
        if (barrier.aliasing) {
            const rhi::TextureHandle previous = textureFor(barrier.previousOccupant);
            if (!target || !previous || !device_->AliasingBarrier(command_, previous, target)) {
                error = "FrameGraphExecution: native alias barrier failed: " + device_->LastError();
                return false;
            }
        } else if (target && !device_->TransitionTexture(command_, target, stateFor(barrier.after))) {
            error = "FrameGraphExecution: native resource transition failed: " + device_->LastError();
            return false;
        }
        // A null binding denotes an imported API-owned resource (e.g. the
        // swap-chain image); its transition remains owned by the backend.
    }
    activePass_ = pass;
    return true;
}

bool FrameGraphExecution::EndPass(FrameGraphPass pass, std::string& error) {
    error.clear();
    if (!activePass_ || activePass_ != pass) {
        error = "FrameGraphExecution: ending a pass that is not active";
        return false;
    }
    if(activeTiming_!=SIZE_MAX){
        auto& t=timings_[activeTiming_];
        if(timingGpu_[activeTiming_]&&!device_->EndGpuTimestamp(command_,t.scope)){
            error="FrameGraphExecution: end timestamp failed: "+device_->LastError();return false;
        }
        t.cpuNanoseconds=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now()-timingStart_).count());
        activeTiming_=SIZE_MAX;
    }
    activePass_ = {};
    ++nextPass_;
    return true;
}

bool FrameGraphExecution::SkipPass(FrameGraphPass pass, std::string& error) {
    error.clear();
    if (!graph_ || !pass || pass.index>=graph_->passModes.size() || activePass_) {
        error="FrameGraphExecution: invalid or nested skip"; return false;
    }
    if (graph_->passModes[pass.index]==FrameGraphPassMode::OptionalDisabled)
        return true; // absent from compiled scheduling and barriers
    if (pass.index>=graph_->canSkipBody.size() || !graph_->canSkipBody[pass.index]) {
        error="FrameGraphExecution: pass '"+graph_->passNames[pass.index]+
            "' must execute or be disabled before compilation"; return false;
    }
    // Preserve compiled barriers and alias lifetimes even when a read-only
    // body is omitted. Do not start a GPU/CPU timing scope for skipped work.
    return BeginPassInternal(pass,error,false) && EndPass(pass,error);
}

bool FrameGraphExecution::Complete(std::string& error) const {
    error.clear();
    if (activePass_ || !graph_ || nextPass_ != graph_->executionOrder.size()) {
        error = "FrameGraphExecution: not every compiled pass was executed";
        if (graph_) {
            const auto missing=activePass_ ? activePass_.index :
                nextPass_<graph_->executionOrder.size() ? graph_->executionOrder[nextPass_].index : UINT32_MAX;
            if (missing<graph_->passNames.size()) error += "; unfinished pass '" + graph_->passNames[missing] + "'";
        }
        return false;
    }
    return true;
}

void FrameGraph::Clear() noexcept {
    resources_.clear();
    passes_.clear();
    resourceNames_.reset();
    passNames_.reset();
}

} // namespace black
