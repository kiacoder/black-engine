// Black-Lab Research Probes: randomized tests use production FrameGraph,
// Black-Mesh residency policy, and atmosphere physics. CPU-only; GPU work is
// separately exercised by black_lab_native and the RHI regression binaries.
#include "frame_graph.h"
#include "black_mesh_page_residency.h"
#include "black_horizon_atmosphere.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {
std::uint32_t rng(std::uint32_t& x) {
    x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x;
}
bool fail(const std::string& why) {
    std::cerr << "BLACK_LAB_RESEARCH_FAIL " << why << "\n"; return false;
}
black::FrameGraphResourceDesc color() {
    black::FrameGraphResourceDesc desc{};
    desc.texture.width=64; desc.texture.height=64;
    desc.texture.format=black::rhi::TextureFormat::RGBA8_Unorm;
    desc.texture.usage=static_cast<std::uint16_t>(black::rhi::TextureUsage::RenderTarget)
        | static_cast<std::uint16_t>(black::rhi::TextureUsage::Sampled);
    return desc;
}
bool framegraph(std::uint32_t seed, int iterations) {
    int tested=0;
    for (int trial=0;trial<iterations;++trial) {
        black::FrameGraph graph;
        auto a=graph.CreateResource("lane-a",color());
        auto b=graph.CreateResource("lane-b",color());
        if(!a||!b)return fail("resource fixture");
        std::array<int,2> phases{0,0};
        std::array<std::array<black::FrameGraphPass,3>,2> passes{};
        for(int i=0;i<6;++i) {
            int lane;
            if(phases[0]==3)lane=1;
            else if(phases[1]==3)lane=0;
            else lane=int(rng(seed)&1u);
            const int stage=phases[lane]++;
            const auto resource=lane==0?a:b;
            auto usage=stage==1?black::FrameGraphUsage::ShaderRead:
                                  black::FrameGraphUsage::ColorAttachmentWrite;
            std::vector<black::FrameGraphPass> deps;
            if(stage)deps.push_back(passes[lane][stage-1]);
            auto pass=graph.AddPass("lane"+std::to_string(lane)+"-stage"+std::to_string(stage),
                                   {{resource,usage}},deps);
            if(!pass)return fail("valid randomized pass rejected");
            passes[lane][stage]=pass;
        }
        black::CompiledFrameGraph compiled{};
        std::string error;
        if(!graph.Compile(compiled,error))return fail("valid DAG compilation: "+error);
        if(compiled.executionOrder.size()!=6)return fail("incomplete DAG");
        std::array<std::size_t,6> positions{};
        for(std::size_t i=0;i<compiled.executionOrder.size();++i)
            positions[compiled.executionOrder[i].index]=i;
        for(int lane=0;lane<2;++lane)
            for(int stage=1;stage<3;++stage)
                if(positions[passes[lane][stage-1].index]>=
                   positions[passes[lane][stage].index])
                    return fail("topological dependency broken");
        // Any shared transient alias slot must have disjoint live intervals.
        const auto& x=compiled.resources[a.index];
        const auto& y=compiled.resources[b.index];
        if(x.aliasSlot!=UINT32_MAX && x.aliasSlot==y.aliasSlot &&
           !(x.lastUse<y.firstUse||y.lastUse<x.firstUse))
            return fail("overlapping transient texture lifetimes aliased");
        ++tested;
    }
    // Fault oracle: invalid read before first write must never compile.
    black::FrameGraph invalid;
    const auto dead=invalid.CreateResource("never-written",color());
    invalid.AddPass("read-too-early",{{dead,black::FrameGraphUsage::ShaderRead}});
    black::CompiledFrameGraph output{};
    std::string error;
    if(invalid.Compile(output,error))return fail("read-before-write unexpectedly compiled");
    std::cout<<"{\"mode\":\"framegraph\",\"seed\":"<<seed
             <<",\"valid_dags\":"<<tested<<",\"rejected_invalid\":true}\n";
    return true;
}
bool residency(std::uint32_t seed, int iterations) {
    using namespace black::mesh;
    constexpr std::uint32_t kPages=20;
    constexpr std::uint64_t kPageBytes=4096;
    BlackMeshPageLayout layout{};
    for(std::uint32_t i=0;i<kPages;++i) {
        layout.pages.push_back({i,1,kPageBytes,i<2});
        layout.pageClusterIds.push_back(i);
        layout.clusterToPage.push_back(i);
        layout.clusterPayloadBytes.push_back(kPageBytes);
        layout.totalPayloadBytes+=kPageBytes;
        if(i<2)layout.pinnedPayloadBytes+=kPageBytes;
    }
    BlackMeshPageResidency a,b;
    if(!a.Initialize(layout,8*kPageBytes) ||
       !b.Initialize(layout,8*kPageBytes))return fail("residency fixture rejected");
    std::uint32_t commits=0, abandons=0, evictions=0;
    for(int i=0;i<iterations;++i) {
        const auto choice=rng(seed);
        const auto id=static_cast<std::uint32_t>(choice%kPages);
        const auto serial=static_cast<std::uint64_t>(i+1);
        BlackMeshPageResidencyResult ra{},rb{};
        switch((choice>>8)&3u) {
        case 0:
            ra=a.RequestPage(id,serial);rb=b.RequestPage(id,serial);break;
        case 1:
            ra=a.CommitPage(id,serial);rb=b.CommitPage(id,serial);
            if(ra)++commits;
            break;
        case 2:
            ra=a.TouchPage(id,serial);rb=b.TouchPage(id,serial);break;
        default:
            ra=a.AbandonPage(id);rb=b.AbandonPage(id);
            if(ra)++abandons;
        }
        if(ra.error!=rb.error)return fail("deterministic residency outcome diverged");
        if((i%31)==0) {
            const auto target=(2u+(rng(seed)%8u))*kPageBytes;
            if(a.SetBudget(target).error!=b.SetBudget(target).error)
                return fail("budget divergence");
        }
        if(a.ResidentBytes()>a.BudgetBytes() ||
           a.ResidentBytes()!=b.ResidentBytes() ||
           a.EvictionCount()!=b.EvictionCount() ||
           !a.IsPageResident(0)||!a.IsPageResident(1))
            return fail("page budget or pinned fallback invariant");
        for(std::uint32_t p=0;p<kPages;++p)
            if(a.PageState(p)!=b.PageState(p))
                return fail("replay residency state mismatch");
    }
    evictions=a.EvictionCount();
    if(!commits || !evictions)return fail("stress did not exercise commits and evictions");
    std::cout<<"{\"mode\":\"residency\",\"steps\":"<<iterations
             <<",\"commits\":"<<commits<<",\"abandons\":"<<abandons
             <<",\"evictions\":"<<evictions
             <<",\"resident_bytes\":"<<a.ResidentBytes()<<"}\n";
    return true;
}
bool photometry(std::uint32_t seed, int iterations) {
    using namespace black::horizon;
    (void)seed;
    AtmosphereSettingsV1 earth{};
    if(!Validate(earth))return fail("earth settings invalid");
    const std::array<float,6> altitudes{0,1000,5000,15000,30000,80000};
    Float3 previous{};
    std::uint32_t samples=0;
    for(std::size_t i=0;i<altitudes.size();++i) {
        Float3 trans{};
        if(!EvaluateAtmosphereTransmittanceToSpaceV1(
              earth,{0,earth.planetRadiusMeters+altitudes[i],0},{0,1,0},
              96,trans))return fail("zenith transmittance oracle failed");
        for(int c=0;c<3;++c) {
            if(!std::isfinite(trans[c])||trans[c]<0||trans[c]>1)
                return fail("nonphysical transmittance");
            if(i && trans[c]+0.0002f<previous[c])
                return fail("transmittance decreased with increasing altitude");
        }
        // Ozone absorbs predominantly green and can change RGB ordering with
        // altitude. Assert the physically mandated [0,1] bound here; the
        // independently verified sea-level Rayleigh ordering is tested by
        // black_horizon_atmosphere_tests, not imposed on every altitude.
        if(i==0 && !(trans[0]>trans[1]&&trans[1]>trans[2]))
            return fail("sea-level Rayleigh spectral ordering");
        previous=trans; ++samples;
    }
    // Bound-check numerically across near-horizon sun/view directions.
    for(int i=0;i<iterations;++i) {
        float angle=0.10f+float(i%8)*0.125f;
        Float3 trans{};
        if(!EvaluateAtmosphereTransmittanceToSpaceV1(
            earth,{0,earth.planetRadiusMeters+float((i%5)*2000),0},
            {std::sqrt(1-angle*angle),angle,0},64,trans))
            return fail("angled sky transmittance oracle failed");
        for(int c=0;c<3;++c)
            if(!std::isfinite(trans[c])||trans[c]<0||trans[c]>1)
                return fail("angled sky transmittance out of physical bounds");
        ++samples;
    }
    std::cout<<"{\"mode\":\"photometry\",\"atmosphere_samples\":"<<samples
             <<",\"top_zenith_rgb\":["<<previous[0]<<","<<previous[1]
             <<","<<previous[2]<<"]}\n";
    return true;
}
} // namespace
int main(int argc,char** argv) {
    if(argc!=4) {
        std::cerr<<"Usage: black_lab_research_native framegraph|residency|photometry SEED ITERATIONS\n";
        return 2;
    }
    const std::string mode=argv[1];
    std::uint32_t seed=0;int iterations=0;
    try {
        seed=static_cast<std::uint32_t>(std::stoul(argv[2]));
        iterations=std::stoi(argv[3]);
    }catch(...){return 2;}
    if(seed==0||iterations<1||iterations>10000)return 2;
    const bool ok=mode=="framegraph"?framegraph(seed,iterations):
                  mode=="residency"?residency(seed,iterations):
                  mode=="photometry"?photometry(seed,iterations):false;
    return ok?0:1;
}
