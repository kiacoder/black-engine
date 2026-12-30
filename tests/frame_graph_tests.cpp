#include "frame_graph.h"
#include "rhi/rhi_device.h"

#include <algorithm>
#include <chrono>

#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>

namespace {

// CPU-only schedule oracle. No draw or submission is claimed; only actual
// calls issued by FrameGraphExecution to the recording interface are counted.
using namespace black::rhi;
struct ScheduleDevice final : IDevice {
    unsigned transitions=0, aliases=0, timestampBegins=0, timestampEnds=0;
    bool rejectTransition=false, rejectAlias=false, timestamps=false;
    bool rejectTimestampBegin=false, rejectTimestampEnd=false;
    std::vector<TextureState> states;
    std::vector<GpuTimestampScope> timestampScopes;
    black::rhi::Api Api() const noexcept override {return black::rhi::Api::Direct3D;}
    std::string_view BackendName() const noexcept override{return "schedule-oracle";}
    Tier CapabilityTier() const noexcept override{return Tier::Minimal;}
    std::string AdapterName() const override{return {};}
    std::string_view ShaderLanguage() const noexcept override{return {};}
    std::string LastError() const override{return {};}
    BufferHandle CreateBuffer(const BufferDesc&) override{return {};}
    bool SupportsBufferUpdates() const noexcept override{return false;}
    bool SupportsInstanceStream() const noexcept override{return false;}
    bool SupportsCompletionWait() const noexcept override{return false;}
    bool UpdateBuffer(BufferHandle,std::uint64_t,const void*,std::uint64_t) override{return false;}
    TextureHandle CreateTexture(const TextureDesc&) override{return {};}
    ShaderHandle CreateShader(ShaderStage,const void*,std::uint64_t,const char*,const char*) override{return {};}
    PipelineHandle CreatePipeline(const PipelineDesc&) override{return {};}
    void Destroy(BufferHandle) override{}
    void Destroy(TextureHandle) override{}
    void Destroy(TextureHeapHandle) override{}
    void Destroy(ShaderHandle) override{}
    void Destroy(PipelineHandle) override{}
    void Destroy(ComputePipelineHandle) override{}
    SwapChainHandle CreateSwapChain(const DeviceDesc&) override{return {};}
    bool ResizeSwapChain(std::uint32_t,std::uint32_t) override{return false;}
    CommandListHandle BeginCommandList() override{return {};}
    bool BeginRenderPass(CommandListHandle,SwapChainHandle,TextureHandle,const float[4]) override{return false;}
    void SetViewport(CommandListHandle,std::uint32_t,std::uint32_t) override{}
    void SetPipeline(CommandListHandle,PipelineHandle) override{}
    void SetPushConstants(CommandListHandle,const void*,std::uint32_t) override{}
    void BindVertexBuffer(CommandListHandle,BufferHandle,std::uint32_t) override{}
    void BindIndexBuffer(CommandListHandle,BufferHandle) override{}
    void DrawIndexed(CommandListHandle,std::uint32_t) override{}
    void BindInstanceBuffer(CommandListHandle,BufferHandle,std::uint32_t) override{}
    void DrawIndexedInstanced(CommandListHandle,std::uint32_t,std::uint32_t,std::uint32_t) override{}
    void EndRenderPass(CommandListHandle) override{}
    void EndCommandList(CommandListHandle) override{}
    std::uint64_t Submit(CommandListHandle) override{return 0;}
    std::uint64_t Signal() override{return 0;}
    std::uint64_t CompletedValue() const override{return 0;}
    bool WaitForValue(std::uint64_t) override{return false;}
    bool Present(SwapChainHandle) override{return false;}
    bool ReadSwapChainPixels(SwapChainHandle,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,
                             std::vector<std::uint8_t>&) override{return false;}
    bool TransitionTexture(CommandListHandle,TextureHandle,TextureState state) override {
        ++transitions; states.push_back(state); return !rejectTransition;
    }
    bool AliasingBarrier(CommandListHandle,TextureHandle,TextureHandle) override {
        ++aliases; return !rejectAlias;
    }
    bool SupportsGpuTimestamps() const noexcept override {return timestamps;}
    bool BeginGpuTimestamp(CommandListHandle,GpuTimestampScope scope) override {
        ++timestampBegins; timestampScopes.push_back(scope); return !rejectTimestampBegin;
    }
    bool EndGpuTimestamp(CommandListHandle,GpuTimestampScope scope) override {
        ++timestampEnds; timestampScopes.push_back(scope); return !rejectTimestampEnd;
    }
};

black::FrameGraphResourceDesc Texture(bool imported = false, bool transient = true) {
    black::FrameGraphResourceDesc desc;
    desc.texture.width = 1280;
    desc.texture.height = 720;
    desc.texture.format = black::rhi::TextureFormat::RGBA8_Unorm;
    desc.texture.usage = static_cast<std::uint16_t>(black::rhi::TextureUsage::RenderTarget) |
                         static_cast<std::uint16_t>(black::rhi::TextureUsage::Sampled);
    desc.imported = imported;
    desc.transient = transient;
    desc.hasInitialUsage = imported;
    desc.initialUsage = black::FrameGraphUsage::ShaderRead;
    return desc;
}
}

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* message) {
        if (!ok) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
    };

    black::FrameGraph graph;
    const auto sceneColor = graph.CreateResource("scene-color", Texture());
    const auto bloom = graph.CreateResource("bloom", Texture());
    const auto output = graph.CreateResource("output", Texture(false, false));
    check(sceneColor && bloom && output, "valid resources are accepted");

    const auto geometry = graph.AddPass("geometry", {
        {sceneColor, black::FrameGraphUsage::ColorAttachmentWrite}});
    const auto post = graph.AddPass("post", {
        {sceneColor, black::FrameGraphUsage::ShaderRead},
        {bloom, black::FrameGraphUsage::ColorAttachmentWrite}}, {geometry});
    const auto composite = graph.AddPass("composite", {
        {bloom, black::FrameGraphUsage::ShaderRead},
        {output, black::FrameGraphUsage::ColorAttachmentWrite}}, {post});
    check(geometry && post && composite, "passes are accepted");

    black::CompiledFrameGraph compiled;
    std::string error;
    check(graph.Compile(compiled, error), "valid graph compiles");
    check(compiled.executionOrder.size() == 3 &&
          compiled.executionOrder[0] == geometry &&
          compiled.executionOrder[1] == post &&
          compiled.executionOrder[2] == composite, "dependencies produce deterministic pass order");
    check(compiled.barriers.size() >= 5, "first-use and access transitions are planned");
    check(compiled.resources[output.index].aliasSlot == UINT32_MAX,
          "non-transient resource is never aliased");

    black::FrameGraph aliasGraph;
    const auto a = aliasGraph.CreateResource("a", Texture());
    const auto b = aliasGraph.CreateResource("b", Texture());
    aliasGraph.AddPass("write-a", {{a, black::FrameGraphUsage::ColorAttachmentWrite}});
    aliasGraph.AddPass("read-a", {{a, black::FrameGraphUsage::ShaderRead}});
    aliasGraph.AddPass("write-b", {{b, black::FrameGraphUsage::ColorAttachmentWrite}});
    aliasGraph.AddPass("read-b", {{b, black::FrameGraphUsage::ShaderRead}});
    check(aliasGraph.Compile(compiled, error), "disjoint lifetime graph compiles");
    check(compiled.resources[a.index].aliasSlot == compiled.resources[b.index].aliasSlot,
          "non-overlapping compatible transient resources alias");
    check(compiled.transientAllocationCount == 1, "aliasing reduces planned allocation count");
    bool hasAliasBarrier = false;
    for (const auto& barrier : compiled.barriers) hasAliasBarrier |= barrier.aliasing;
    check(hasAliasBarrier, "resource reuse emits an explicit aliasing plan event");
    const auto aliasIt = std::find_if(compiled.barriers.begin(), compiled.barriers.end(),
        [](const auto& barrier) { return barrier.aliasing; });
    const auto aliasTransition = std::find_if(compiled.barriers.begin(), compiled.barriers.end(),
        [&](const auto& barrier) { return !barrier.aliasing && aliasIt != compiled.barriers.end() &&
            barrier.beforePass == aliasIt->beforePass; });
    check(aliasIt != compiled.barriers.end() && aliasTransition != compiled.barriers.end() &&
          aliasIt < aliasTransition, "aliasing plan event is ordered before the new occupant transition");

    // Shape-aware alias protection: Cube layers/mips cannot alias a 2D HDR target.
    auto flatHdr = Texture();
    flatHdr.texture.width = 64;
    flatHdr.texture.height = 64;
    flatHdr.texture.format = black::rhi::TextureFormat::RGBA16_Float;
    auto cubeHdr = flatHdr;
    cubeHdr.texture.dimension = black::rhi::TextureDimensionV1::Cube;
    cubeHdr.texture.mipLevels = 2;
    black::FrameGraph distinctShapes;
    const auto flat = distinctShapes.CreateResource("flat", flatHdr);
    const auto cube = distinctShapes.CreateResource("cube", cubeHdr);
    distinctShapes.AddPass("flat-write", {{flat, black::FrameGraphUsage::ColorAttachmentWrite}});
    distinctShapes.AddPass("flat-read", {{flat, black::FrameGraphUsage::ShaderRead}});
    distinctShapes.AddPass("cube-write", {{cube, black::FrameGraphUsage::ColorAttachmentWrite}});
    distinctShapes.AddPass("cube-read", {{cube, black::FrameGraphUsage::ShaderRead}});
    check(flat && cube && distinctShapes.Compile(compiled,error) &&
          compiled.resources[flat.index].aliasSlot !=
          compiled.resources[cube.index].aliasSlot,
          "2D and Cube HDR images have incompatible alias shapes");
    auto invalidCube = cubeHdr;
    invalidCube.texture.height = 32;
    black::FrameGraph invalidCubeGraph;
    check(!invalidCubeGraph.CreateResource("bad-cube", invalidCube),
          "invalid cube dimensions fail the frame-graph resource contract");

    black::FrameGraph overlap;
    const auto x = overlap.CreateResource("x", Texture());
    const auto y = overlap.CreateResource("y", Texture());
    overlap.AddPass("write-both", {{x, black::FrameGraphUsage::ColorAttachmentWrite},
                                    {y, black::FrameGraphUsage::ColorAttachmentWrite}});
    overlap.AddPass("read-x", {{x, black::FrameGraphUsage::ShaderRead}});
    overlap.AddPass("read-y", {{y, black::FrameGraphUsage::ShaderRead}});
    check(overlap.Compile(compiled, error), "overlapping graph compiles");
    check(compiled.resources[x.index].aliasSlot != compiled.resources[y.index].aliasSlot,
          "resources live in the same pass cannot alias");

    black::FrameGraph repeatedWrite;
    const auto writeTarget = repeatedWrite.CreateResource("target", Texture());
    repeatedWrite.AddPass("clear", {{writeTarget, black::FrameGraphUsage::ColorAttachmentWrite}});
    repeatedWrite.AddPass("overwrite", {{writeTarget, black::FrameGraphUsage::ColorAttachmentWrite}});
    check(repeatedWrite.Compile(compiled, error) && compiled.barriers.size() == 2,
          "write-after-write hazard emits a transition even when usage is unchanged");

    check(!repeatedWrite.AddPass("clear", {}).operator bool(),
          "duplicate pass names are rejected");

    // Exercise both linear and indexed declaration paths, independent name
    // namespaces, handle order, copy/move cache coherence, and clear/reuse.
    black::FrameGraph indexedNames;
    for(unsigned i=0;i<96;++i) {
        const auto name="indexed-name-"+std::to_string(i);
        const auto namedResource=indexedNames.CreateResource(name,Texture());
        const auto namedPass=indexedNames.AddPass(name,{});
        check(namedResource&&namedPass&&namedResource.index==i&&namedPass.index==i,
              "indexed names preserve independent namespaces and declaration handles");
        check(!indexedNames.CreateResource(name,Texture())&&!indexedNames.AddPass(name,{}),
              "duplicates rejected before and after index construction");
    }
    check(indexedNames.ResourceCount()==96&&indexedNames.PassCount()==96&&
          indexedNames.Compile(compiled,error)&&compiled.executionOrder.size()==96&&
          compiled.passNames.front()=="indexed-name-0"&&compiled.passNames.back()=="indexed-name-95",
          "large name index preserves compiled declaration order");
    auto indexedCopy=indexedNames;
    check(indexedCopy.SameSchedule(indexedNames)&&
          !indexedCopy.CreateResource("indexed-name-0",Texture())&&
          !indexedCopy.AddPass("indexed-name-95",{}),
          "copied indexes recognize original names");
    check(indexedCopy.CreateResource("copy-only",Texture()).index==96&&
          indexedCopy.AddPass("copy-only",{}).index==96&&indexedNames.PassCount()==96,
          "copied indexes are independent");
    black::FrameGraph assignedNames;
    assignedNames=indexedNames;
    check(assignedNames.SameSchedule(indexedNames)&&
          !assignedNames.CreateResource("indexed-name-32",Texture())&&
          !assignedNames.AddPass("indexed-name-32",{}),
          "copy assignment preserves large graph name checks");
    auto movedNames=std::move(assignedNames);
    check(movedNames.SameSchedule(indexedNames)&&assignedNames.PassCount()==0&&
          assignedNames.ResourceCount()==0&&assignedNames.AddPass("indexed-name-0",{}).index==0,
          "move leaves source reusable with no stale names");
    assignedNames=std::move(movedNames);
    check(assignedNames.SameSchedule(indexedNames)&&movedNames.PassCount()==0&&
          !assignedNames.AddPass("indexed-name-1",{}),
          "move assignment replaces indices and releases source");
    assignedNames.Clear();
    check(assignedNames.PassCount()==0&&assignedNames.ResourceCount()==0&&
          assignedNames.CreateResource("indexed-name-0",Texture()).index==0&&
          assignedNames.AddPass("indexed-name-0",{}).index==0,
          "clear resets indexed names and handles");
    check(assignedNames.CreateResource("Indexed-name-0",Texture()).index==1&&
          assignedNames.AddPass("Indexed-name-0",{}).index==1,
          "name comparison stays exact and case sensitive");

    auto incompatibleDesc = Texture();
    incompatibleDesc.texture.usage = static_cast<std::uint16_t>(black::rhi::TextureUsage::RenderTarget);
    black::FrameGraph incompatible;
    const auto colorOnly = incompatible.CreateResource("color-only", incompatibleDesc);
    incompatible.AddPass("sample-color", {{colorOnly, black::FrameGraphUsage::ShaderRead}});
    check(!incompatible.Compile(compiled, error) &&
          error.find("does not support") != std::string::npos,
          "resource usage is checked against the texture descriptor");

    black::FrameGraph invalidRead;
    const auto uninitialized = invalidRead.CreateResource("uninitialized", Texture());
    invalidRead.AddPass("bad-read", {{uninitialized, black::FrameGraphUsage::ShaderRead}});
    check(!invalidRead.Compile(compiled, error) &&
          error.find("before its first write") != std::string::npos,
          "read-before-write is rejected");

    black::FrameGraph invalidUse;
    const auto resource = invalidUse.CreateResource("resource", Texture());
    invalidUse.AddPass("duplicate", {{resource, black::FrameGraphUsage::ColorAttachmentWrite},
                                      {resource, black::FrameGraphUsage::ShaderRead}});
    check(!invalidUse.Compile(compiled, error), "duplicate same-pass resource declarations are rejected");

    black::FrameGraph cycle;
    const auto p0 = cycle.AddPass("p0", {}, {{1}});
    const auto p1 = cycle.AddPass("p1", {}, {p0});
    check(p1 && !cycle.Compile(compiled, error) &&
          error.find("cycle") != std::string::npos, "explicit dependency cycles are rejected");

    black::FrameGraph reordered;
    const auto later = reordered.AddPass("declared-first", {}, {{1}});
    const auto earlier = reordered.AddPass("dependency", {});
    check(later && earlier && reordered.Compile(compiled, error) &&
          compiled.executionOrder[0] == earlier && compiled.executionOrder[1] == later,
          "explicit dependencies can reorder independent declarations");

    black::FrameGraph imported;
    const auto external = imported.CreateResource("external", Texture(true, false));
    imported.AddPass("read-external", {{external, black::FrameGraphUsage::ShaderRead}});
    check(imported.Compile(compiled, error) && compiled.barriers.empty() &&
          compiled.resources[external.index].imported,
          "imported resource starts in its declared state without an undefined transition");
    check(black::ValidateFrameGraphResourceBindings(compiled, {{}}, error),
          "an unbound imported resource may remain owned by the external API");

    black::FrameGraph transientBindingGraph;
    const auto ownedTexture = transientBindingGraph.CreateResource("owned", Texture());
    transientBindingGraph.AddPass("write-owned", {{ownedTexture, black::FrameGraphUsage::ColorAttachmentWrite}});
    black::CompiledFrameGraph bindingPlan;
    check(transientBindingGraph.Compile(bindingPlan, error), "runtime-binding fixture compiles");
    check(!black::ValidateFrameGraphResourceBindings(bindingPlan, {{}}, error) &&
          error.find("no runtime texture handle") != std::string::npos,
          "a used engine-owned resource cannot silently skip its native transition");
    check(black::ValidateFrameGraphResourceBindings(
              bindingPlan, {black::rhi::TextureHandle{black::rhi::Handle{1, 1}}}, error),
          "a concrete runtime texture handle satisfies the compiled resource binding");
    check(!black::ValidateFrameGraphResourceBindings(bindingPlan, {}, error) &&
          error.find("size does not match") != std::string::npos,
          "a truncated runtime resource table is rejected");
    auto importedDesc = Texture(true, false);
    importedDesc.initialUsage = black::FrameGraphUsage::Present;
    black::FrameGraph externalTransition;
    const auto swapImage = externalTransition.CreateResource("swap-image", importedDesc);
    externalTransition.AddPass("sample-external", {{swapImage, black::FrameGraphUsage::ShaderRead}});
    check(externalTransition.Compile(compiled, error) && compiled.barriers.size() == 1 &&
          !compiled.barriers[0].fromUndefined,
          "imported resource transitions from caller-declared state");
    auto missingInitial = Texture(true, false);
    missingInitial.hasInitialUsage = false;
    black::FrameGraph invalidImport;
    check(!invalidImport.CreateResource("missing-state", missingInitial),
          "imported resource without an initial state is rejected");
    missingInitial.hasInitialUsage = true;
    missingInitial.initialUsage = static_cast<black::FrameGraphUsage>(255);
    check(!invalidImport.CreateResource("invalid-state", missingInitial),
          "imported resource with an invalid initial state is rejected");


    // Optional passes are explicit and resource-safe. A disabled writer is
    // removed from compilation, not merely ignored at execution.
    {
        using namespace black;
        FrameGraph optional;
        const auto color=optional.CreateResource("color",Texture());
        const auto unused=optional.CreateResource("optional-output",Texture());
        const auto write=optional.AddPass("required-write",{{color,FrameGraphUsage::ColorAttachmentWrite}});
        const auto inspect=optional.AddPass("optional-inspect",{{color,FrameGraphUsage::ShaderRead}},
            {},FrameGraphPassMode::OptionalEnabled);
        const auto disabled=optional.AddPass("disabled-write",{{unused,FrameGraphUsage::ColorAttachmentWrite}},
            {},FrameGraphPassMode::OptionalDisabled);
        const auto consume=optional.AddPass("required-consume",{{color,FrameGraphUsage::ShaderRead}});
        check(optional.Compile(compiled,error) && compiled.executionOrder.size()==3 &&
              compiled.resources[unused.index].firstUse==UINT32_MAX && compiled.canSkipBody[inspect.index],
              "disabled pass loses all lifetime/barrier work; optional read is skippable");
        ScheduleDevice device;
        FrameGraphExecution run(device,CommandListHandle{Handle{1,1}},compiled,
            {TextureHandle{Handle{1,1}},TextureHandle{}});
        check(!run.Complete(error)&&error.find("required-write")!=std::string::npos,"missing pass is named");
        check(!run.SkipPass(write,error)&&error.find("required-write")!=std::string::npos,"required pass cannot skip");
        check(run.BeginPass(write,error)&&run.EndPass(write,error),"required writer executes");
        const auto prior=device.transitions;
        check(run.SkipPass(inspect,error)&&device.transitions==prior+1,
              "optional read body skips but compiled resource transition executes");
        check(run.SkipPass(disabled,error)&&device.transitions==prior+1,"disabled write emits no barrier");
        check(run.BeginPass(consume,error)&&run.EndPass(consume,error)&&run.Complete(error),"conditional graph completes");
        FrameGraphCacheV1 toggleCache;const CompiledFrameGraph* plan=nullptr;
        check(toggleCache.Resolve(optional,plan,error)&&plan->executionOrder.size()==3,"cache first optional state");
        check(!optional.SetOptionalPassEnabled(write,false),"required pass cannot be disabled");
        check(optional.SetOptionalPassEnabled(disabled,true)&&toggleCache.Resolve(optional,plan,error)&&
              plan->executionOrder.size()==4&&toggleCache.Stats().compiles==2,
              "optional toggle creates new cache plan");
        check(optional.Compile(compiled,error)&&!compiled.canSkipBody[disabled.index],
              "enabled optional writer may not skip its body");
        FrameGraph dependent;
        const auto z=dependent.CreateResource("needs-writer",Texture());
        const auto p=dependent.AddPass("disabled-producer",{{z,FrameGraphUsage::ColorAttachmentWrite}},
            {},FrameGraphPassMode::OptionalDisabled);
        dependent.AddPass("active-consumer",{{z,FrameGraphUsage::ShaderRead}});
        check(p&&!dependent.Compile(compiled,error)&&error.find("active-consumer")!=std::string::npos,
              "disabled only writer cannot initialize consumer");
        FrameGraph explicitDep;
        const auto q=explicitDep.AddPass("disabled-side-effect",{}, {},FrameGraphPassMode::OptionalDisabled);
        explicitDep.AddPass("requires-side-effect",{}, {q});
        check(!explicitDep.Compile(compiled,error)&&error.find("disabled-side-effect")!=std::string::npos,
              "explicit dependency on disabled optional pass rejected");
        check(explicitDep.SetOptionalPassEnabled(q,true)&&explicitDep.Compile(compiled,error)&&
              !compiled.canSkipBody[q.index],"explicit dependent forbids runtime optional body skip");
        std::cout<<"Optional frame graph pass toggles, skips and required dependency refusal: PASS\n";
    }

    // Coverage-guided CPU executor contract: exact state translation, error
    // propagation and timestamp recording interface. No native GPU is used.
    {
        using namespace black;
        using U = FrameGraphUsage;
        using T = TextureState;
        FrameGraph statesGraph;
        auto colorDesc=Texture(false,false);
        colorDesc.texture.usage |= static_cast<std::uint16_t>(TextureUsage::Storage) |
            static_cast<std::uint16_t>(TextureUsage::CopySource) |
            static_cast<std::uint16_t>(TextureUsage::CopyDestination);
        auto depthDesc=Texture(false,false);
        depthDesc.texture.format=TextureFormat::Depth32_Float;
        depthDesc.texture.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
        const auto color=statesGraph.CreateResource("all-states",colorDesc);
        const auto depth=statesGraph.CreateResource("depth",depthDesc);
        const std::vector<U> uses={U::ColorAttachmentWrite,U::ShaderRead,U::StorageWrite,
            U::StorageRead,U::CopyDestination,U::CopySource,U::Present};
        const std::vector<T> expected={T::ColorAttachment,T::ShaderRead,T::Storage,T::Storage,
            T::CopyDestination,T::CopySource,T::Present,T::DepthAttachment};
        for(std::size_t i=0;i<uses.size();++i)
            statesGraph.AddPass("state-"+std::to_string(i),{{color,uses[i]}});
        statesGraph.AddPass("depth-write",{{depth,U::DepthAttachmentWrite}});
        CompiledFrameGraph plan;
        if(color&&depth&&statesGraph.Compile(plan,error)&&plan.executionOrder.size()==expected.size()){
            const auto command=CommandListHandle{Handle{1,1}};
            const std::vector<TextureHandle> bindings={TextureHandle{Handle{1,1}},TextureHandle{Handle{2,1}}};
            const auto first=plan.executionOrder.front(), second=plan.executionOrder[1];
            ScheduleDevice device;
            device.timestamps=true;
            FrameGraphExecution run(device,command,plan,bindings);
            check(!run.EnablePassTiming({},GpuTimestampScope::Compute,true) &&
                  !run.EnablePassTiming(first,GpuTimestampScope::Frame,true) &&
                  !run.EnablePassTiming(first,GpuTimestampScope::Count,true),
                  "invalid timestamp configurations refused");
            check(run.EnablePassTiming(first,GpuTimestampScope::Compute,true) &&
                  !run.EnablePassTiming(first,GpuTimestampScope::IndirectDraw,true) &&
                  !run.EnablePassTiming(second,GpuTimestampScope::Compute,true),
                  "a timestamp pass and scope must each be unique");
            check(!run.BeginPass(second,error)&&error.find("expected")!=std::string::npos,
                  "out-of-order begin identifies expected pass");
            check(!run.EndPass(first,error)&&error.find("not active")!=std::string::npos,
                  "inactive pass cannot end");
            check(run.BeginPass(first,error),"first pass begins");
            check(!run.BeginPass(second,error)&&!run.EndPass(second,error)&&
                  !run.SkipPass(second,error)&&!run.Complete(error),
                  "nested begin, wrong end, nested skip and unfinished execution refused");
            check(!run.EnablePassTiming(second,GpuTimestampScope::IndirectDraw,true),
                  "timing cannot be modified during execution");
            check(run.EndPass(first,error),"first pass ends");
            for(std::size_t i=1;i<plan.executionOrder.size();++i){
                const auto pass=plan.executionOrder[i];
                check(run.BeginPass(pass,error)&&run.EndPass(pass,error),"record each state transition");
            }
            check(run.Complete(error)&&device.states==expected&&device.transitions==expected.size(),
                  "all eight usage transitions match independent exact state oracle");
            check(device.timestampBegins==1&&device.timestampEnds==1&&
                  device.timestampScopes==std::vector<GpuTimestampScope>{GpuTimestampScope::Compute,GpuTimestampScope::Compute},
                  "recording interface receives precisely one matching timestamp pair");
            check(!run.BeginPass(first,error),"completed executor cannot resume");

            ScheduleDevice noTiming;
            FrameGraphExecution cpuOnly(noTiming,command,plan,bindings);
            check(cpuOnly.EnablePassTiming(first,GpuTimestampScope::Compute,true)&&
                  cpuOnly.BeginPass(first,error)&&cpuOnly.EndPass(first,error)&&
                  noTiming.timestampBegins==0&&noTiming.timestampEnds==0,
                  "unsupported GPU timestamp uses CPU measurement without native timestamp calls");

            ScheduleDevice failed;
            failed.rejectTransition=true;
            FrameGraphExecution failedTransition(failed,command,plan,bindings);
            check(!failedTransition.BeginPass(first,error)&&error.find("transition failed")!=std::string::npos&&
                  failed.transitions==1&&!failedTransition.Complete(error),
                  "recording transition refusal does not execute pass");
            ScheduleDevice failedBegin;
            failedBegin.timestamps=true;failedBegin.rejectTimestampBegin=true;
            FrameGraphExecution beginRefusal(failedBegin,command,plan,bindings);
            check(beginRefusal.EnablePassTiming(first,GpuTimestampScope::Compute,true)&&
                  !beginRefusal.BeginPass(first,error)&&error.find("begin timestamp failed")!=std::string::npos&&
                  failedBegin.transitions==0&&!beginRefusal.Complete(error),
                  "timestamp begin refusal prevents resource recording");
            ScheduleDevice failedEnd;
            failedEnd.timestamps=true;failedEnd.rejectTimestampEnd=true;
            FrameGraphExecution endRefusal(failedEnd,command,plan,bindings);
            check(endRefusal.EnablePassTiming(first,GpuTimestampScope::Compute,true)&&
                  endRefusal.BeginPass(first,error)&&!endRefusal.EndPass(first,error)&&
                  error.find("end timestamp failed")!=std::string::npos&&!endRefusal.Complete(error),
                  "timestamp end refusal leaves pass unfinished");
            ScheduleDevice corruptDevice;
            auto badSpan=plan;badSpan.barrierSpans.clear();
            FrameGraphExecution missingSpan(corruptDevice,command,badSpan,bindings);
            check(!missingSpan.BeginPass(first,error)&&error.find("missing barrier span")!=std::string::npos,
                  "missing compiled barrier span rejected");
            badSpan=plan;badSpan.barrierSpans[first.index].offset=badSpan.barriers.size()+1;
            FrameGraphExecution outsideSpan(corruptDevice,command,badSpan,bindings);
            check(!outsideSpan.BeginPass(first,error)&&error.find("invalid barrier span")!=std::string::npos,
                  "out-of-range compiled barrier span rejected");
            badSpan=plan;badSpan.barriers[badSpan.barrierSpans[first.index].offset].beforePass=second;
            FrameGraphExecution wrongSpan(corruptDevice,command,badSpan,bindings);
            check(!wrongSpan.BeginPass(first,error)&&error.find("mismatched barrier span")!=std::string::npos&&
                  corruptDevice.transitions==0,"mismatched span never records transition");
        }else check(false,"all-state fixture compiles");
        CompiledFrameGraph aliasPlan;
        if(aliasGraph.Compile(aliasPlan,error)&&aliasPlan.executionOrder.size()==4){
            ScheduleDevice device;device.rejectAlias=true;
            FrameGraphExecution run(device,CommandListHandle{Handle{1,1}},aliasPlan,
                {TextureHandle{Handle{1,1}},TextureHandle{Handle{2,1}}});
            for(std::size_t i=0;i<2;++i){
                const auto pass=aliasPlan.executionOrder[i];
                check(run.BeginPass(pass,error)&&run.EndPass(pass,error),"alias predecessor executes");
            }
            const auto before=device.transitions;
            check(!run.BeginPass(aliasPlan.executionOrder[2],error)&&
                  error.find("alias barrier failed")!=std::string::npos&&device.aliases==1&&
                  device.transitions==before&&!run.Complete(error),
                  "alias refusal prevents new occupant transition");
        }else check(false,"alias refusal fixture compiles");
        std::cout<<"Frame graph executor coverage: eight texture states, timing and barrier refusals.\n";
    }

    // BEP002: exact topology equality and bounded cache lifecycle.
    using namespace black;
    FrameGraphCacheV1 cache;
    auto fixture=[](unsigned w,bool imported,bool alternate){
        FrameGraph g;
        auto d=Texture(imported,!imported);d.texture.width=w;
        if(imported&&alternate)d.initialUsage=FrameGraphUsage::ColorAttachmentWrite;
        const auto a=g.CreateResource("a",d);
        if(!imported)g.AddPass("write",{{a,FrameGraphUsage::ColorAttachmentWrite}});
        g.AddPass("read",{{a,FrameGraphUsage::ShaderRead}});
        return g;
    };
    const CompiledFrameGraph* cached=nullptr;
    auto g=fixture(1280,false,false);
    check(cache.Resolve(g,cached,error)&&cached&&cache.Stats().compiles==1,"BEP002 first compile");
    const auto* first=cached;
    check(cache.Resolve(fixture(1280,false,false),cached,error)&&cached==first&&cache.Stats().hits==1,
        "BEP002 identical graph reuses immutable plan");
    check(cache.Resolve(fixture(1920,false,false),cached,error)&&cache.Stats().compiles==2,"BEP002 resize misses");
    check(cache.Resolve(fixture(1280,true,false),cached,error)&&cached->barriers.empty(),"BEP002 imported state");
    check(cache.Resolve(fixture(1280,true,true),cached,error)&&cached->barriers.size()==1,"BEP002 changed state misses");
    check(!cache.Resolve(invalidRead,cached,error)&&!cached,"BEP002 invalid graph rejected");
    check(cache.Resolve(fixture(1280,false,false),cached,error)&&cache.Stats().hits==2,"BEP002 failed compile preserves cache");
    check(cache.Resolve(fixture(2560,false,false),cached,error)&&cache.Stats().evictions==1,"BEP002 bounded eviction");
    cache.Clear();check(cache.Stats().hits==0&&cache.Stats().compiles==0,"BEP002 clear");

    FrameGraph bench;
    for(int i=0;i<8;++i){
        const auto r=bench.CreateResource("r"+std::to_string(i),Texture());
        const auto p=bench.AddPass("w"+std::to_string(i),{{r,FrameGraphUsage::ColorAttachmentWrite}});
        bench.AddPass("r"+std::to_string(i),{{r,FrameGraphUsage::ShaderRead}},{p});
    }
    constexpr int repetitions=20000;
    std::uint64_t checksum=0;
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<repetitions;++i){
        if(!bench.Compile(compiled,error)){check(false,"BEP002 compile benchmark");break;}
        checksum+=compiled.barriers.size();
    }
    const double compileMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    start=std::chrono::steady_clock::now();
    for(int i=0;i<repetitions;++i){
        if(!cache.Resolve(bench,cached,error)||!cached){check(false,"BEP002 cache benchmark");break;}
        checksum+=cached->barriers.size();
    }
    const double cacheMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    check(cache.Stats().compiles==1&&cache.Stats().hits==repetitions-1&&checksum>0,"BEP002 benchmark accounting");
    std::cout<<"BEP002 iterations="<<repetitions<<" compile_ms="<<compileMs
        <<" cached_ms="<<cacheMs<<" checksum="<<checksum<<"\n";
    std::cout << (failures ? "FrameGraph tests FAILED\n" : "FrameGraph tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
