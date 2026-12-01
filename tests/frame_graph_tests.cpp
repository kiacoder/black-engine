#include "frame_graph.h"

#include <algorithm>
#include <chrono>

#include <cstdlib>
#include <iostream>
#include <string>

namespace {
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
