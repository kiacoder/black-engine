#include "render_shadow_caster_identity.h"
#include "black_mesh_shadow_source_ranges.h"
#include "black_math.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace black;

namespace {
unsigned checks=0,failures=0;
void Check(bool ok,const char* context){
    ++checks;if(!ok){++failures;std::cerr<<"FAIL "<<context<<'\n';}
}
struct Batch {
    EntityHandle entity;
    bool glass;
    math::Mat4 world;
    mesh::ShadowSourceRangesV1 source;
    horizon::ShadowBoundsV1 worldBounds;
};
Batch Make(EntityHandle entity,bool glass,math::Vec3 center,math::Vec3 half){
    Batch b{entity,glass,math::Identity(),{},{}};
    b.world.at(3,0)=center.x;b.world.at(3,1)=center.y;b.world.at(3,2)=center.z;
    MeshData m;
    for(unsigned k=0;k<8;++k)
        m.vertices.push_back({{(k&1)?half.x:-half.x,(k&2)?half.y:-half.y,(k&4)?half.z:-half.z},{1,1,1}});
    m.indices={0,1,2,1,3,2,4,6,5,5,6,7,0,4,1,1,4,5,2,3,6,3,7,6,0,2,4,4,2,6,1,5,3,3,5,7};
    Check(mesh::BuildShadowSourceRangesV1(m,b.source.ranges),"build source ranges");
    Check(mesh::BuildShadowSourceHierarchyV1(b.source.ranges,b.source.nodes),"build source hierarchy");
    b.worldBounds.min={center.x-half.x,center.y-half.y,center.z-half.z};
    b.worldBounds.max={center.x+half.x,center.y+half.y,center.z+half.z};
    return b;
}
std::vector<std::uint32_t> Map(const std::vector<Batch>& batches){
    std::vector<std::uint32_t> slots(16,UINT32_MAX);
    for(std::uint32_t i=0;i<batches.size();++i)slots[batches[i].entity.index]=i;
    return slots;
}
}

int main(){
    // Reproduce the Horizon shape: glass before ordinary opaque generators,
    // a later excluded glass, and non-contiguous/recycled Scene slots.
    std::vector<Batch> full{
        Make({1,3},true,{-14,1,-14},{1.25f,.01f,1.79f}),
        Make({4,8},false,{0,0,0},{.73f,.515f,.49f}),
        Make({6,2},true,{14,1,14},{1.25f,.01f,1.79f}),
        Make({9,5},false,{4,0,0},{.73f,.515f,.49f}),
        Make({12,7},false,{-4,0,0},{.73f,.515f,.49f})
    };
    std::vector<horizon::ShadowCasterV1> casters;
    for(const auto& b:full)if(!b.glass)
        casters.push_back({render::ShadowCasterIdV1(b.entity),1,b.worldBounds});
    Check(casters.size()==3,"excluded transparent objects");
    horizon::DirectionalShadowDescV1 desc;
    desc.cameraPosition={0,0,0};desc.directionToLight={0,1,0};
    desc.receiverBounds={{-20,-4,-20},{20,4,20}};
    desc.finestTexelWorld=.025;desc.pagesPerAxis=4;desc.levels=3;
    horizon::DirectionalShadowPlanV1 plan;
    Check(horizon::BuildDirectionalShadowPlanV1(desc,casters,plan),"real compact clipmap plan");
    auto slots=Map(full);
    unsigned mismapped=0,references=0,envelopes=0;
    auto verify=[&](const horizon::DirectionalShadowPlanV1& p,bool oldOracle){
        for(std::uint32_t i=0;i<p.pages.size();++i){
            std::array<double,16> matrix{};
            Check(horizon::DirectionalShadowPageMatrixV1(p,i,matrix),"actual page matrix");
            math::Mat4 page{};for(unsigned j=0;j<16;++j)page.values[j]=float(matrix[j]);
            for(const auto compact:horizon::ShadowPageCastersV1(p,i)){
                const auto resolved=render::ResolveShadowCasterBatchV1(p,compact,slots,full.size(),
                    [&](std::uint32_t batch)noexcept{return full[batch].entity;});
                Check(resolved.has_value(),"resolve compact caster");
                if(!resolved)continue;
                const auto& b=full[*resolved];
                Check(!b.glass&&render::ShadowCasterIdV1(b.entity)==p.casters[compact].id,"matches actual opaque entity");
                ++references;
                if(oldOracle&&compact<full.size()&&full[compact].entity!=b.entity)++mismapped;
                mesh::ShadowSourceTraversalV1 stats{};
                std::uint32_t first=0,count=0;
                Check(mesh::FindShadowSourcePreparedEnvelopeV1(b.source,math::Multiply(b.world,page),first,count,stats),"real range envelope");
                Check(first==0&&count==36,"actual opaque box survives guarded shadow page");
                ++envelopes;
            }
        }
    };
    verify(plan,true);
    Check(mismapped>0&&references>0,"legacy unremapped index reproduces wrong caster");
    // Camera-only pan preserves plan identities and copies overlapping CSR lists.
    desc.cameraPosition={4,0,0};
    horizon::DirectionalShadowPlanV1 pan,fresh;std::vector<std::uint32_t> oldPages;
    Check(horizon::PanDirectionalShadowPlanV1(desc,plan,pan,oldPages),"real pan plan");
    Check(horizon::BuildDirectionalShadowPlanV1(desc,casters,fresh),"fresh moved-camera plan");
    Check(pan.casters==fresh.casters&&pan.indices==fresh.indices&&pan.offsets==fresh.offsets,"pan matches new plan");
    Check(std::any_of(oldPages.begin(),oldPages.end(),[](auto p){return p!=UINT32_MAX;})&&
          std::any_of(oldPages.begin(),oldPages.end(),[](auto p){return p==UINT32_MAX;}),"pan has reused and incoming pages");
    verify(pan,false);
    // Full geometry ordering can differ from compact order. Existing slot
    // map is rebuilt on structure revisions; identity resolution remains exact.
    std::swap(full[0],full[4]);std::swap(full[1],full[3]);slots=Map(full);
    verify(pan,false);
    auto resolveFirst=[&](){
        return render::ResolveShadowCasterBatchV1(plan,0,slots,full.size(),
            [&](std::uint32_t batch)noexcept{return full[batch].entity;});
    };
    const auto first=resolveFirst();
    Check(first.has_value(),"reordered batch map");
    if(first){
        full[*first].entity.generation++;
        Check(!resolveFirst(),"reject recycled generation");
        full[*first].entity.generation--;
        slots[4]=UINT32_MAX;
        Check(!resolveFirst(),"reject hidden/unmapped batch");
        slots=Map(full);slots[4]=std::uint32_t(full.size());
        Check(!resolveFirst(),"reject out-of-range batch");
    }
    Check(!render::DecodeShadowCasterIdV1(0)&&
          !render::DecodeShadowCasterIdV1(UINT64_C(0x100000000)),"reject invalid IDs");
    Check(render::DecodeShadowCasterIdV1(render::ShadowCasterIdV1({UINT32_MAX-1,UINT32_MAX}))==EntityHandle{UINT32_MAX-1,UINT32_MAX},"max exact identity");
    Check(!render::ResolveShadowCasterBatchV1(plan,UINT32_MAX,slots,full.size(),
        [&](std::uint32_t batch)noexcept{return full[batch].entity;}),"reject invalid compact index");
    std::cout<<"SHADOW_CASTER_IDENTITY "<<(failures?"FAIL":"PASS")<<" checks="<<checks<<" references="<<references
        <<" legacy_wrong="<<mismapped<<" envelope_draws="<<envelopes<<'\n';
    return failures?1:0;
}
