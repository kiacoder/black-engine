// BEP009: same-renderer material descriptor A/B/B/A benchmark.
#include "renderer.h"
#include "scene.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <random>
#include <filesystem>
#include <fstream>
#include <optional>
#include "rhi/material_snapshot_cache.h"
#include <vector>
#include <string>
using namespace black;
using Clock=std::chrono::steady_clock;
// Current live native/legacy clipmap is 3x3 pages per level, four levels.
// Physical atlas capacity remains 64; logical coverage is exactly 36.
constexpr unsigned kExpectedClipmapLogicalPages=3u*3u*4u;
double p50(std::vector<double> v){std::sort(v.begin(),v.end());return v[v.size()/2];}
std::shared_ptr<MeshData> Tile(bool alternate){
    auto m=std::make_shared<MeshData>();
    m->vertices={{{-.48f,-.48f,0},{1,1,1}},{{.48f,-.48f,0},{1,1,1}},{{.48f,.48f,0},{1,1,1}},{{-.48f,.48f,0},{1,1,1}}};
    m->indices={0,1,2,0,2,3};
    m->normals.assign(4,{0,0,1});m->tangents.assign(4,{1,0,0,1});
    m->texcoords0={{0,1},{1,1},{1,0},{0,0}};
    auto a=std::make_shared<horizon::MaterialAssetV1>();
    a->baseColor={2,2,horizon::ColorEncodingV1::SRGB,{188,137,89,255,92,172,210,255,210,124,70,255,111,190,90,255}};
    a->metallicRoughness={1,1,horizon::ColorEncodingV1::Linear,{255,120,170,255}};
    a->normalMap={1,1,horizon::ColorEncodingV1::Linear,{144,110,250,255}};
    a->metallicFactor=.6f;a->roughnessFactor=.8f;
    a->emissiveFactor={.2f,.1f,.3f};
    a->emissive={1,1,horizon::ColorEncodingV1::SRGB,{90,120,200,255}};
    a->doubleSided=true;
    if(alternate){a->baseColorFactor={.3f,.7f,1,1};a->alphaMode=horizon::AlphaModeV1::Mask;}
    m->material=a;return m;
}
// BEP036: live clipmap transitions with nonempty incoming pages and
// off-camera blockers that visibly shadow receivers in those pages.
int VerifyPopulatedPan(Renderer& r,unsigned w,unsigned h,unsigned mode,
                       bool cache,bool fast,bool pan,bool ring,unsigned dense,bool persistentTest,bool adaptiveTest,bool depthOnly){
    Scene scene;
    auto lighting=scene.LightingV1();
    lighting.sun.directional.directionToLight={.8f,0,.6f};
    lighting.sun.directional.illuminanceLux=5.4f;
    if(!scene.SetLightingV1(lighting))return 1;
    auto mesh=Tile(false);
    std::vector<EntityHandle> blockers;
    const auto add=[&](float x,float y,float z,float sx,float sy){
        MeshInstance inst{mesh};inst.world=math::Identity();
        inst.world.at(0,0)=sx;inst.world.at(1,1)=sy;
        inst.world.at(3,0)=x;inst.world.at(3,1)=y;inst.world.at(3,2)=z;
        return scene.Add(inst);
    };
    for(float y:{-3.2f,3.2f}){
        if(!add(0,y,0,3.f,2.f))return 1;
        // Off-camera: light travels from this blocker to the receiver.
        auto id=add(3.2f,y,2.4f,.9f,.9f);
        if(!id)return 1;blockers.push_back(id);
    }
    for(unsigned i=0;i<dense;++i){
        const float y=(i%2?1.f:-1.f)*(3.f+float((i/2)%16)*.1f);
        if(!add(7.f+float((i/32)%8)*.1f,y,6.f,.35f,.35f))return 1;
    }
    const auto setCamera=[&](bool upper){
        const float y=upper?2.5f:-2.5f;
        r.SetView(math::LookAtRH({0,y,4},{0,y,0},{0,1,0}));
    };
    auto dir=std::filesystem::path("Testing/PopulatedPan");
    std::filesystem::create_directories(dir);
    unsigned crossings=0,aliasedFrames=0,demandFrames=0,restored=0,historyHits=0,zeroDraws=0;std::vector<double> prep,cpu,draws,pages,physical,undemanded;
    std::vector<std::uint8_t> first[2],hdr,lastSparse;
    unsigned atlasMin=64,atlasMax=0,atlasResizes=0;
    char timingEnv[8]{};
    const bool gpuShadowTiming=GetEnvironmentVariableA("BLACK_ENGINE_GPU_SHADOW_TIMING",timingEnv,sizeof(timingEnv))==1&&timingEnv[0]=='1';
    std::map<std::uint64_t,std::array<std::optional<std::uint64_t>,2>> gpuResults;
    std::vector<std::uint64_t> measuredSerials;
    const auto collect=[&](const auto& d){
        if(!gpuShadowTiming)return true;
        if(!d.gpuTimingAvailable)return false;
        for(unsigned k=0;k<d.gpuTimestampCount;++k){
            const auto& t=d.gpuTimestampResults[k];
            if(t.scope!=rhi::GpuTimestampScope::Frame&&t.scope!=rhi::GpuTimestampScope::SunShadow)continue;
            auto& value=gpuResults[t.submissionSerial][t.scope==rhi::GpuTimestampScope::SunShadow?1:0];
            if(value.has_value())return false;
            value=t.durationNanoseconds;
        }
        return true;
    };
    for(unsigned track=0;track<(persistentTest?14u:10u);++track){
        const bool upper=track%2!=0;
        setCamera(upper);
        if(track==8&&!scene.Remove(blockers[0]))return 1;
        if(track==9&&!scene.Remove(blockers[1]))return 1;
        if(track==10||track==12){lighting.sun.directional.directionToLight=track==10?horizon::Float3{.6f,0,.8f}:horizon::Float3{.8f,0,.6f};if(!scene.SetLightingV1(lighting))return 1;}
        if(track==13){Scene replacement=scene;scene=std::move(replacement);}
        r.SetVerificationReadbackEnabled(true);
        if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(hdr)||hdr.size()!=std::size_t(w)*h*8){
            std::cerr<<"BEP036 capture "<<track<<" "<<r.LastError()<<"\n";return 1;
        }
        auto d=r.Diagnostics();if(!collect(d))return 1;
        std::cout<<"BEP036 track="<<track<<" mode="<<mode<<" cache="<<cache<<" pan="<<pan
                 <<" pages="<<d.sunClipmapPagesDrawn<<" reused="<<d.sunClipmapPagesReused
                 <<" draws="<<d.sunShadowDraws<<" hit="<<d.sunClipmapPanHit
                 <<" overlap="<<d.sunClipmapOverlapTests<<" aliases="<<d.sunClipmapEmptyAliases
                 <<" physical="<<d.sunClipmapPhysicalPages<<" undemanded="<<d.sunClipmapUndemanded<<" dormant="<<d.sunClipmapDormant<<" restored="<<d.sunClipmapRestored<<"\n";
        std::cout<<"BEP037C track="<<track<<" history_hits="<<d.sunClipmapHistoryHits
                 <<" retained="<<d.sunClipmapHistoryRetained<<" evictions="<<d.sunClipmapHistoryEvictions<<"\n";
        historyHits+=d.sunClipmapHistoryHits;
        atlasMin=(std::min)(atlasMin,d.sunClipmapAtlasCapacity);atlasMax=(std::max)(atlasMax,d.sunClipmapAtlasCapacity);
        atlasResizes+=d.sunClipmapAtlasResizes;
        if(d.sunClipmapAtlasCapacity<d.sunClipmapPhysicalPages+d.sunClipmapDormant+d.sunClipmapHistoryRetained||
           d.sunShadowDepthOnlyEnabled!=depthOnly||d.sunClipmapAtlasPayloadBytes!=std::uint64_t(d.sunClipmapAtlasCapacity)*132*132*(depthOnly?4:8)||
           (d.sunClipmapAtlasAllocations&&d.sunClipmapPagesReused))return 1;
        if(d.sunClipmapAdaptiveAtlasEnabled&&track<8&&d.sunClipmapAtlasCapacity!=32)return 1;
        if(track==13)lastSparse=hdr;
        std::cout<<"BEP037D track="<<track<<" capacity="<<d.sunClipmapAtlasCapacity<<" bytes="<<d.sunClipmapAtlasPayloadBytes
                 <<" allocations="<<d.sunClipmapAtlasAllocations<<" resizes="<<d.sunClipmapAtlasResizes<<"\n";
        if(d.sunClipmapPhysicalPages+d.sunClipmapDormant+d.sunClipmapHistoryRetained>64||
           d.sunClipmapHistoryHits>d.sunClipmapPagesReused||
           ((!d.sunClipmapPersistentEnabled||track==8||track==9||track==10||track==12||track==13)&&d.sunClipmapHistoryHits))return 1;
        aliasedFrames+=d.sunClipmapEmptyAliases!=0;demandFrames+=d.sunClipmapUndemanded!=0;restored+=d.sunClipmapRestored;
        if(d.sunClipmapPagesDrawn+d.sunClipmapPagesReused+d.sunClipmapEmptyAliases+d.sunClipmapUndemanded!=kExpectedClipmapLogicalPages||
           d.sunClipmapPhysicalPages+d.sunClipmapEmptyAliases+d.sunClipmapUndemanded!=kExpectedClipmapLogicalPages||
           d.sunClipmapDormant>d.sunClipmapUndemanded||d.sunClipmapRestored>d.sunClipmapPagesReused||
           (!cache&&(d.sunClipmapDormant||d.sunClipmapRestored))||(!d.sunClipmapPersistentEnabled&&!d.sunShadowDraws)||
           d.sunShadowUniformRingEnabled!=ring||d.sunClipmapFastPlanEnabled!=fast)return 1;
        if(track>0&&track<8&&cache){
            if((!d.sunClipmapPersistentEnabled&&!d.sunClipmapPagesDrawn)||!d.sunClipmapPagesReused||d.sunClipmapPanHit!=pan||
               d.sunShadowBoundsVertices)return 1;
            ++crossings;
        }
        if(track<2)first[upper]=hdr;
        else if(track<8&&hdr!=first[upper])return 1;
        if(track==8||track==9){
            unsigned changed=0;
            for(std::size_t i=0;i<hdr.size();i+=8)
                if(!std::equal(hdr.begin()+i,hdr.begin()+i+6,first[upper].begin()+i))++changed;
            std::cout<<"BEP036 offscreen_blocker_removed_pixels="<<changed<<"\n";
            if(changed<100)return 1;
        }
        std::ofstream f(dir/(std::to_string(track)+".rgba16f"),std::ios::binary);
        f.write(reinterpret_cast<const char*>(hdr.data()),hdr.size());f.close();if(!f)return 1;
        if(track==3){
            r.SetVerificationReadbackEnabled(false);
            for(unsigned i=0;i<32;++i){
                setCamera(i%2!=0);
                const auto start=Clock::now();
                if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
                auto m=r.Diagnostics();if(!collect(m))return 1;restored+=m.sunClipmapRestored;historyHits+=m.sunClipmapHistoryHits;
                if(i>=8&&!m.sunShadowDraws&&!m.sunClipmapPagesDrawn)++zeroDraws;
                if(m.sunClipmapAtlasAllocations||m.sunClipmapAtlasResizes||
                   m.sunClipmapPhysicalPages+m.sunClipmapDormant+m.sunClipmapHistoryRetained>m.sunClipmapAtlasCapacity)return 1;
                if((!m.sunClipmapPersistentEnabled&&!m.sunShadowDraws)||(cache&&(!m.sunClipmapPagesReused||m.sunClipmapPanHit!=pan))||
                   (ring&&m.sunShadowUniformAllocations))return 1;
                if(i>=8){if(gpuShadowTiming)measuredSerials.push_back(m.lastSubmittedSerial);cpu.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
                    prep.push_back(double(m.sunShadowPrepareNs)/1.e6);draws.push_back(m.sunShadowDraws);
                    pages.push_back(m.sunClipmapPagesDrawn);physical.push_back(m.sunClipmapPhysicalPages);undemanded.push_back(m.sunClipmapUndemanded);}
            }
            // Replay without scene mutation after asynchronous submissions.
            r.SetVerificationReadbackEnabled(true);
            if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(hdr)||hdr!=first[1]||!collect(r.Diagnostics()))return 1;
            if(gpuShadowTiming){
                // Drain delayed results without measuring these extra frames.
                for(unsigned drain=0;drain<8;++drain){
                    bool ready=true;
                    for(auto serial:measuredSerials){
                        auto it=gpuResults.find(serial);
                        if(it==gpuResults.end()||!it->second[0]||!it->second[1]){ready=false;break;}
                    }
                    if(ready)break;
                    if(!r.Render(scene)||!collect(r.Diagnostics()))return 1;
                }
                std::vector<double> frameMs,shadowMs;
                for(auto serial:measuredSerials){
                    const auto it=gpuResults.find(serial);
                    if(it==gpuResults.end()||!it->second[0]||!it->second[1]||!*it->second[0]||
                        *it->second[1]>*it->second[0]){
                        std::cerr<<"BEP039 missing/invalid timestamp pair serial="<<serial<<"\n";return 1;
                    }
                    frameMs.push_back(double(*it->second[0])/1.e6);
                    shadowMs.push_back(double(*it->second[1])/1.e6);
                }
                if(frameMs.size()!=24)return 1;
                auto sorted=shadowMs;std::sort(sorted.begin(),sorted.end());
                std::cout<<"BEP039 gpu_samples="<<frameMs.size()<<" shadow_gpu_p50_ms="<<p50(shadowMs)
                    <<" shadow_gpu_p95_ms="<<sorted[22]<<" frame_gpu_p50_ms="<<p50(frameMs)
                    <<" mode="<<mode<<" cache="<<cache<<" depth_only="<<depthOnly
                    <<" persistent="<<r.Diagnostics().sunClipmapPersistentEnabled<<"\n";
            }
        }
    }
    if(cache&&crossings!=7)return 1;
    if(r.Diagnostics().sunClipmapEmptyAliasEnabled&&!aliasedFrames)return 1;
    if(r.Diagnostics().sunClipmapHierarchyDemandEnabled&&(!demandFrames||(cache&&!restored)))return 1;
    if(r.Diagnostics().sunClipmapPersistentEnabled&&(!historyHits||zeroDraws!=24))return 1;
    std::cout<<"BEP037C history_hits_total="<<historyHits<<" zero_redraw_frames="<<zeroDraws<<" /24\n";
    std::cout<<"BEP036 summary mode="<<mode<<" cache="<<cache<<" pan="<<pan
             <<" cpu_p50="<<p50(cpu)<<" prep_p50="<<p50(prep)<<" draws_p50="<<p50(draws)
             <<" pages_p50="<<p50(pages)<<" physical_p50="<<p50(physical)<<" aliased_frames="<<aliasedFrames<<" demand_omitted_p50="<<p50(undemanded)<<" restored_total="<<restored<<"\n";
    if(persistentTest){
        // Force more than 64 distinct populated world pages into the fixed
        // atlas, then revisit the first viewpoint after eviction pressure.
        Scene pressure;
        auto light=pressure.LightingV1();
        light.sun.directional.directionToLight={0,0,1};
        light.sun.directional.illuminanceLux=5.4f;
        if(!pressure.SetLightingV1(light))return 1;
        MeshInstance plane{mesh};plane.world=math::Identity();
        plane.world.at(0,0)=20.8f;plane.world.at(1,1)=20.8f;
        if(!pressure.Add(plane))return 1;
        for(int y=-2;y<=2;++y)for(int x=-2;x<=2;++x){
            MeshInstance block{mesh};block.world=math::Identity();
            block.world.at(0,0)=.6f+.12f*(x+2);block.world.at(1,1)=.5f+.16f*(y+2);
            block.world.at(3,0)=2.5f*x;block.world.at(3,1)=2.5f*y;block.world.at(3,2)=1.f;
            if(!pressure.Add(block))return 1;
        }
        unsigned evictions=0,pressureHits=0,pressureGrowth=0;
        std::vector<std::uint8_t> initial;
        if(adaptiveTest){
            // Enter a broad scene from outside its dense receiver region.
            // Start with small demand, then force growth without a scene edit.
            r.SetView(math::LookAtRH({0,40,4},{0,40,0},{0,1,0}));
            r.SetVerificationReadbackEnabled(false);
            if(!r.Render(pressure))return 1;
            const auto d=r.Diagnostics();
            std::cout<<"BEP037D far capacity="<<d.sunClipmapAtlasCapacity<<" bytes="<<d.sunClipmapAtlasPayloadBytes
                     <<" resizes="<<d.sunClipmapAtlasResizes<<"\n";
            atlasMin=(std::min)(atlasMin,d.sunClipmapAtlasCapacity);atlasMax=(std::max)(atlasMax,d.sunClipmapAtlasCapacity);
            atlasResizes+=d.sunClipmapAtlasResizes;
        }
        for(unsigned step=0;step<=25;++step){
            const unsigned i=step==25?0:step;
            const float x=2.5f*float(int(i%5)-2),y=2.5f*float(int(i/5)-2);
            r.SetView(math::LookAtRH({x,y,4},{x,y,0},{0,1,0}));
            const bool capture=step==0||step==12||step==24||step==25;
            r.SetVerificationReadbackEnabled(capture);
            if(!r.Render(pressure)){std::cerr<<"BEP037C pressure "<<step<<" "<<r.LastError()<<"\n";return 1;}
            const auto d=r.Diagnostics();evictions+=d.sunClipmapHistoryEvictions;pressureHits+=d.sunClipmapHistoryHits;
            if(d.sunClipmapPhysicalPages+d.sunClipmapDormant+d.sunClipmapHistoryRetained>d.sunClipmapAtlasCapacity||
               d.sunClipmapHistoryHits>d.sunClipmapPagesReused||
               (!adaptiveTest&&!step&&d.sunClipmapHistoryHits)||
               (d.sunClipmapAtlasAllocations&&d.sunClipmapPagesReused))return 1;
            if(d.sunClipmapAtlasResizes){++pressureGrowth;atlasResizes+=d.sunClipmapAtlasResizes;}
            atlasMin=(std::min)(atlasMin,d.sunClipmapAtlasCapacity);atlasMax=(std::max)(atlasMax,d.sunClipmapAtlasCapacity);
            if(adaptiveTest)std::cout<<"BEP037D pressure="<<step<<" capacity="<<d.sunClipmapAtlasCapacity<<" bytes="<<d.sunClipmapAtlasPayloadBytes
                <<" resizes="<<d.sunClipmapAtlasResizes<<" reused="<<d.sunClipmapPagesReused<<"\n";
            if(capture){
                if(!r.LastVerificationLinearHdrV1(hdr)||hdr.size()!=std::size_t(w)*h*8)return 1;
                if(!step)initial=hdr;
                if(step==25&&hdr!=initial)return 1;
                std::ofstream f(dir/("pressure"+std::to_string(step)+".rgba16f"),std::ios::binary);
                f.write(reinterpret_cast<const char*>(hdr.data()),hdr.size());f.close();if(!f)return 1;
            }
        }
        std::cout<<"BEP037C pressure_evictions="<<evictions<<" pressure_hits="<<pressureHits<<"\n";
        if(r.Diagnostics().sunClipmapPersistentEnabled&&(!evictions||!pressureHits))return 1;
        if(adaptiveTest){
            // Return to the small scene with the previous camera. Verify
            // texture shrink and exact reconstruction, even with prior GPU work.
            r.SetVerificationReadbackEnabled(false);
            if(!r.Render(pressure))return 1;
            setCamera(true);r.SetVerificationReadbackEnabled(true);
            if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(hdr)||hdr!=lastSparse)return 1;
            const auto d=r.Diagnostics();
            atlasResizes+=d.sunClipmapAtlasResizes;
            std::cout<<"BEP037D shrink capacity="<<d.sunClipmapAtlasCapacity<<" bytes="<<d.sunClipmapAtlasPayloadBytes
                     <<" resizes="<<d.sunClipmapAtlasResizes<<" pressure_growth="<<pressureGrowth
                     <<" total_resizes="<<atlasResizes<<" min_capacity="<<atlasMin<<" max_capacity="<<atlasMax<<"\n";
            if(d.sunClipmapAdaptiveAtlasEnabled&&(atlasMin>32||atlasMax!=64||!pressureGrowth||
                d.sunClipmapAtlasCapacity!=32||!d.sunClipmapAtlasResizes||d.sunClipmapPagesReused))return 1;
            if(!d.sunClipmapAdaptiveAtlasEnabled&&(atlasMin!=64||atlasMax!=64||atlasResizes))return 1;
            std::ofstream f(dir/"shrink.rgba16f",std::ios::binary);
            f.write(reinterpret_cast<const char*>(hdr.data()),hdr.size());f.close();if(!f)return 1;
        }
    }
    return 0;
}
// Issue #7: a shallow convex curved receiver has a strict analytic
// no-self-occlusion condition for the selected grazing directional light.
// z=.03*x*x+.02*y*y, |x|<=2; dz/dx<=.12, sun dz/dx=.2/.98>.12.
// Compare shadow off/hard/filter with and without a nearby raised caster.
int VerifyCurvedReceiver(Renderer& r,unsigned w,unsigned h,unsigned mode,bool clipmap){
    char familyEnv[4]{};
    const auto familyChars=GetEnvironmentVariableA("BLACK_ENGINE_CURVED_MATERIAL_FAMILY",familyEnv,sizeof(familyEnv));
    const unsigned family=familyChars==0?0u:familyChars==1&&familyEnv[0]>='0'&&familyEnv[0]<='3'?unsigned(familyEnv[0]-'0'):4u;
    if(family>3)return 1;
    Scene scene;
    auto lighting=scene.LightingV1();
    const float inv=1.f/std::sqrt(.98f*.98f+.2f*.2f);
    lighting.sun.directional.directionToLight={.98f*inv,0,.2f*inv};
    lighting.sun.directional.illuminanceLux=5.4f;
    if(!scene.SetLightingV1(lighting))return 1;
    auto surface=std::make_shared<MeshData>();
    auto mat=std::make_shared<horizon::MaterialAssetV1>(*Tile(false)->material);
    if(!(family&1u))mat->normalMap={};
    else mat->normalMap={1,1,horizon::ColorEncodingV1::Linear,{128,128,255,255}};
    if(!(family&2u)){mat->emissive={};mat->emissiveFactor={0,0,0};}
    else mat->emissiveFactor={.03f,.03f,.03f};
    mat->baseColor={1,1,horizon::ColorEncodingV1::SRGB,{180,175,160,255}};
    mat->metallicFactor=0;mat->roughnessFactor=.9f;
    surface->material=mat;
    constexpr unsigned cols=32,rows=24;
    for(unsigned y=0;y<=rows;++y)for(unsigned x=0;x<=cols;++x){
        const float wx=-2.f+4.f*float(x)/cols,wy=-1.5f+3.f*float(y)/rows;
        const float z=.03f*wx*wx+.02f*wy*wy;
        surface->vertices.push_back({{wx,wy,z},{1,1,1}});
        const float nx=-.06f*wx,ny=-.04f*wy,norm=1/std::sqrt(1+nx*nx+ny*ny);
        surface->normals.push_back({nx*norm,ny*norm,norm});
        if(family&1u){const float tangentNorm=1/std::sqrt(1+nx*nx);surface->tangents.push_back({tangentNorm,0,-nx*tangentNorm,1});}
        surface->texcoords0.push_back({float(x)/cols,float(y)/rows});
    }
    for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<cols;++x){
        const auto a=y*(cols+1)+x,b=a+1,c=a+cols+1,d=c+1;
        surface->indices.insert(surface->indices.end(),{a,b,d,a,d,c});
    }
    if(!scene.Add({surface}))return 1;
    auto blocker=Tile(false);blocker->material=mat;
    if(!(family&1u))blocker->tangents.clear();
    MeshInstance raised{blocker};
    raised.world=math::Identity();raised.world.at(0,0)=.7f;raised.world.at(1,1)=.7f;raised.world.at(3,2)=.045f;
    const auto dir=std::filesystem::path("Testing/CurvedSunShadows");
    std::filesystem::create_directories(dir);
    EntityHandle handle{};
    for(unsigned track=0;track<8;++track){
        const unsigned view=track%4;
        if(track==4){handle=scene.Add(raised);if(!handle)return 1;}
        const math::Vec3 eyes[]={{0,0,4},{.6f,.2f,4},{2.5f,.2f,2},{-.55f,-.2f,4}};
        const auto eye=eyes[view];r.SetView(math::LookAtRH(eye,{0,0,0},{0,1,0}));
        r.SetVerificationReadbackEnabled(true);
        std::vector<std::uint8_t> hdr;
        if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(hdr)||hdr.size()!=std::size_t(w)*h*8){
            std::cerr<<"curved shadow render "<<track<<" "<<r.LastError()<<'\n';return 1;
        }
        const auto d=r.Diagnostics();
        if(d.sunShadowMode!=mode||d.sunClipmapEnabled!=clipmap||(mode&&d.sunShadowDraws==0)||
           d.horizonMaterialFamilyDrawsV1[family]==0||
           d.horizonMaterialFamilyDrawsV1[family]!=d.blackHorizonLitDrawCalls){
            std::cerr<<"curved shadow counter mismatch "<<track<<'\n';return 1;
        }
        std::ofstream out(dir/(std::to_string(track)+".rgba16f"),std::ios::binary);
        out.write(reinterpret_cast<const char*>(hdr.data()),hdr.size());out.close();if(!out)return 1;
        std::cout<<"CURVED_SHADOW track="<<track<<" mode="<<mode<<" clipmap="<<clipmap
            <<" draws="<<d.sunShadowDraws<<" pages="<<d.sunClipmapPagesDrawn<<" bytes="<<hdr.size()<<" raster_subpixel_bits="<<d.sunShadowRasterSubpixelBitsV1<<" material_family="<<family<<" material_draws="<<d.horizonMaterialFamilyDrawsV1[family]<<'\n';
    }
    return 0;
}

int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    const bool smoke=argc>2&&std::string(argv[2])=="smoke";
    const unsigned mode=argc>3?unsigned(std::atoi(argv[3])):2;
    const unsigned w=smoke?641:1920,h=smoke?361:1080;
    const bool curvedTest=argc>4&&std::string(argv[4])=="curved";
    const bool cacheTest=argc>4&&!curvedTest;
    char clipEnv[8]{};
    const bool clipmap=mode&&GetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_CLIPMAP",clipEnv,sizeof(clipEnv))==1&&clipEnv[0]=='1';
    const bool cache=cacheTest&&std::string(argv[4])=="1";
    const bool fast=clipmap&&cache&&argc>5&&std::string(argv[5])=="1";
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_CLIPMAP_FAST_PLAN",fast?"1":"0");
    const bool panTest=fast&&argc>7;
    const bool pan=panTest&&std::string(argv[7])=="1";
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_CLIPMAP_PAN_PLAN",pan?"1":"0");
    const bool depthOnly=clipmap&&argc>14&&std::string(argv[14])=="1";
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_DEPTH_ONLY",depthOnly?"1":"0");
    const bool adaptiveTest=argc>13;
    const bool adaptive=clipmap&&adaptiveTest&&std::string(argv[13])=="1";
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_ADAPTIVE_ATLAS",adaptive?"1":"0");
    const bool persistentTest=argc>12;
    const bool persistent=clipmap&&persistentTest&&std::string(argv[12])=="1";
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_PERSISTENT",persistent?"1":"0");
    const bool demand=clipmap&&argc>11&&std::string(argv[11])=="1";
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_HIERARCHY_DEMAND",demand?"1":"0");
    const bool alias=clipmap&&argc>10&&std::string(argv[10])=="1";
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_EMPTY_ALIAS",alias?"1":"0");
    const bool ring=clipmap&&argc>8&&std::string(argv[8])=="1";
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_UNIFORM_RING",ring?"1":"0");
    const unsigned dense=argc>6?unsigned(std::atoi(argv[6])):256;
    if(dense<256||dense>4096)return 1;
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_CACHE",cache&&!clipmap?"1":"0");
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOW_CLIPMAP_CACHE",cache&&clipmap?"1":"0");
    SetEnvironmentVariableA("BLACK_ENGINE_SUN_SHADOWS",mode==2?"2":mode==1?"1":"0");
    for(auto name:{"BLACK_ENGINE_BLACK_HORIZON","BLACK_ENGINE_HDR_SCENE","BLACK_ENGINE_FRAME_GRAPH","BLACK_ENGINE_CPU_PROFILE","BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","BLACK_ENGINE_D3D12_OFFLINE_SHADERS","BLACK_ENGINE_VERIFY_LINEAR_HDR"})
        _putenv_s(name,"1");
    for(auto name:{"BLACK_ENGINE_GPU_CULLING","BLACK_ENGINE_H36B_WEATHER_HDR","BLACK_ENGINE_H36B_FOG","BLACK_ENGINE_PBR_WORK_SKIP"})
        _putenv_s(name,"0");
    _putenv_s("BLACK_ENGINE_LOCAL_LIGHTS","2");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackLiveSunShadows");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D)){std::cerr<<r.LastError();return 1;}
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,200.f));
    r.SetView(math::LookAtRH({0,0,4},{0,0,0},{0,1,0}));
    if(curvedTest)return VerifyCurvedReceiver(r,w,h,mode,clipmap);
    if(argc>9&&std::string(argv[9])=="populated"){
        if(!clipmap||!mode)return 1;
        return VerifyPopulatedPan(r,w,h,mode,cache,fast,pan,ring,dense,persistentTest,adaptiveTest,depthOnly);
    }
    Scene scene;
    auto lighting=scene.LightingV1();
    lighting.sun.directional.directionToLight={.6f,0,.8f};lighting.sun.directional.illuminanceLux=3.6f;
    if(!scene.SetLightingV1(lighting))return 1;
    for(unsigned family=0;family<4;++family){
        auto mesh=Tile(false);
        auto m=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
        if(!(family&1)){m->normalMap={};mesh->tangents.clear();}
        if(!(family&2))m->emissive={};
        m->doubleSided=true;mesh->material=m;
        MeshInstance inst{mesh};inst.world=math::Identity();
        inst.world.at(0,0)=2.9f;inst.world.at(1,1)=1.64f;
        inst.world.at(3,0)=family%2?1.4f:-1.4f;inst.world.at(3,1)=family<2?.8f:-.8f;
        if(!scene.Add(inst))return 1;
    }
    auto blocker=Tile(false);
    MeshInstance caster{blocker};caster.world=math::Identity();
    caster.world.at(0,0)=2.4f;caster.world.at(1,1)=2.7f;
    caster.world.at(3,0)=4.5f;caster.world.at(3,2)=6.f;
    auto handle=scene.Add(caster);if(!handle)return 1;
    horizon::LocalLightV1 l;l.position={0,0,1.5f};l.radius=5;l.intensityCandela=2;
    if(!scene.SetLocalLightsV1(std::span(&l,1)))return 1;
    auto dir=std::filesystem::path("Testing/LiveSunShadows");std::filesystem::create_directories(dir);
    std::vector<EntityHandle> denseHandles;
    for(unsigned track=0;track<(cacheTest?(clipmap?19u:16u):6u);++track){
        if(track==1){
            caster.world.at(3,0)+=.8f;
            if(!scene.UpdateTransform(handle,caster.world))return 1;
        }
        if(track==2)r.SetView(math::LookAtRH({.2f,.1f,4},{0,0,0},{0,1,0}));
        if(track==3){lighting.sun.enabled=false;if(!scene.SetLightingV1(lighting))return 1;}
        if(track==4){lighting.sun.enabled=true;if(!scene.SetLightingV1(lighting)||!scene.Remove(handle))return 1;}
        if(track==5){lighting.sun.enabled=false;if(!scene.SetLightingV1(lighting))return 1;r.SetView(math::LookAtRH({0,0,4},{0,0,0},{0,1,0}));}
        if(track==6){lighting.sun.enabled=true;if(!scene.SetLightingV1(lighting))return 1;}
        if(track==7)r.SetView(math::LookAtRH({-.2f,.13f,4},{0,0,0},{0,1,0}));
        if(track==8){lighting.sun.directional.illuminanceLux=5.4f;if(!scene.SetLightingV1(lighting))return 1;}
        if(track==9){l.intensityCandela=3;if(!scene.SetLocalLightsV1(std::span(&l,1)))return 1;}
        if(track==10){lighting.sun.directional.directionToLight={.8f,0,.6f};if(!scene.SetLightingV1(lighting))return 1;}
        if(track==11){
            // 256 distinct entities with the same immutable geometry,
            // behind the camera but in the sun's direction.
            caster.world.at(3,0)=8.f;caster.world.at(3,2)=6.f;
            for(unsigned j=0;j<dense;++j){
                caster.world.at(3,1)=float(j%16)*.025f-.2f;
                caster.world.at(3,0)=8.f+float((j/16)%16)*.025f-.2f;
                auto id=scene.Add(caster);if(!id)return 1;denseHandles.push_back(id);
            }
        }
        if(track==12){
            auto edited=Tile(false);edited->vertices[0].position[0]-=.1f;
            caster.mesh=edited;
            if(!scene.Update(denseHandles.back(),caster))return 1;
        }
        if(track==13){Scene replacement=scene;scene=std::move(replacement);}
        if(track==14){if(!scene.Remove(denseHandles.back()))return 1;denseHandles.pop_back();}
        if(track==15)r.SetView(math::LookAtRH({.1f,-.1f,4},{0,0,0},{0,1,0}));
        if(track==16)r.SetView(math::LookAtRH({.1f,2.5f,4},{0,0,0},{0,1,0}));
        if(track==18)r.SetView(math::LookAtRH({.1f,-.1f,4},{0,0,0},{0,1,0}));
        r.SetVerificationReadbackEnabled(true);
        std::vector<std::uint8_t> hdr;
        if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(hdr)){std::cerr<<"render "<<track<<" "<<r.LastError();return 1;}
        auto d=r.Diagnostics();
        const bool hit=mode&&cache&&!clipmap&&(track==2||track==7||track==8||track==9||track==15);
        const unsigned count=track<4?5u:track<11?4u:track<14?dense+4:dense+3;
        const unsigned draws=mode&&!hit&&track!=3&&track!=5?count:0u;
        const bool clipCache=clipmap&&cache;
        const bool fullRebuild=track==0||track==3||track==4||track==5||track==6||track==10||track==13;
        const bool fullReuse=track==8||track==9||track==17;
        const bool partial=track==16||track==18;
        if(d.sunShadowUniformRingEnabled!=ring||
           d.sunShadowMode!=mode||d.sunClipmapEnabled!=clipmap||
           d.sunClipmapCacheEnabled!=clipCache||
           d.sunClipmapFastPlanEnabled!=fast||
           d.sunClipmapPanPlanEnabled!=pan||
           (!pan&&d.sunClipmapPanHit)||
           (pan&&partial&&!d.sunClipmapPanHit)||
           (pan&&(fullRebuild||track==1||track==11||track==12||track==14)&&d.sunClipmapPanHit)||
           (d.sunClipmapPanHit&&(d.sunShadowBoundsVertices||d.sunClipmapPlanHit||
                d.sunClipmapAssignmentsReused!=d.sunClipmapPagesReused))||
           d.sunClipmapPlanBuilds!=unsigned(clipmap&&!d.sunClipmapPlanHit)||
           (!fast&&d.sunClipmapPlanHit)||
           (fast&&(fullRebuild||partial||track==1||track==11||track==12||track==14)&&d.sunClipmapPlanHit)||
           (fast&&fullReuse&&!d.sunClipmapPlanHit)||
           (d.sunClipmapPlanHit&&(d.sunClipmapPagesDrawn||d.sunShadowBoundsVertices))||
           d.sunClipmapPagesDrawn+d.sunClipmapPagesReused!=(clipmap?kExpectedClipmapLogicalPages:0u)||
           (!clipCache&&d.sunClipmapPagesReused)||
           (clipCache&&fullRebuild&&d.sunClipmapPagesDrawn!=kExpectedClipmapLogicalPages)||
           (clipCache&&fullReuse&&(d.sunClipmapPagesDrawn||d.sunShadowDraws||d.sunShadowBoundsVertices))||
           (clipCache&&partial&&(!d.sunClipmapPagesDrawn||!d.sunClipmapPagesReused||d.sunShadowBoundsVertices))||
           (!clipCache&&(clipmap?(draws?d.sunShadowDraws<draws:d.sunShadowDraws!=0):d.sunShadowDraws!=draws))||
           d.sunShadowCacheEnabled!=bool(mode&&cache&&!clipmap)||d.sunShadowCacheHit!=hit||
           d.sunShadowMapBuilds!=unsigned(clipmap?d.sunClipmapPagesDrawn!=0:mode&&!hit)||
           (hit&&d.sunShadowBoundsVertices)||
           hdr.size()!=std::size_t(w)*h*8){
            std::cerr<<"bad shadow counters track="<<track<<" mode="<<d.sunShadowMode<<" draws="<<d.sunShadowDraws
                <<" hit="<<d.sunShadowCacheHit<<" builds="<<d.sunShadowMapBuilds<<" vertices="<<d.sunShadowBoundsVertices<<" pages="<<d.sunClipmapPagesDrawn<<" reused="<<d.sunClipmapPagesReused<<" plan_hit="<<d.sunClipmapPlanHit<<" plan_builds="<<d.sunClipmapPlanBuilds<<" pan="<<d.sunClipmapPanHit<<" assignment_reused="<<d.sunClipmapAssignmentsReused<<" overlap_tests="<<d.sunClipmapOverlapTests<<"\n";return 1;
        }
        std::ofstream f(dir/(std::to_string(track)+".rgba16f"),std::ios::binary);
        f.write(reinterpret_cast<const char*>(hdr.data()),hdr.size());f.close();if(!f)return 1;
        std::cout<<"BEP025 track="<<track<<" mode="<<mode<<" caster_draws="<<d.sunShadowDraws<<" hit="<<d.sunShadowCacheHit<<" bounds_vertices="<<d.sunShadowBoundsVertices<<" clipmap_pages="<<d.sunClipmapPagesDrawn<<" reused="<<d.sunClipmapPagesReused<<" plan_hit="<<d.sunClipmapPlanHit<<" plan_builds="<<d.sunClipmapPlanBuilds<<" pan="<<d.sunClipmapPanHit<<" assignment_reused="<<d.sunClipmapAssignmentsReused<<" overlap_tests="<<d.sunClipmapOverlapTests<<"\n";
        if(track==0||(cacheTest&&track==11)||(panTest&&track==16)){
            r.SetVerificationReadbackEnabled(false);
            for(unsigned i=0;i<6;++i)if(!r.Render(scene))return 1;
            std::vector<std::uint64_t> serials;std::map<std::uint64_t,double> times;std::vector<double> cpu,prep,drawCounts,pageCounts,overlapCounts;unsigned planHits=0,panHits=0,uniformAllocations=0,uniformUpdates=0;
            for(unsigned i=0;i<24;++i){
                if(track==11)r.SetView(math::LookAtRH({.2f*std::sin(float(i)*.3f),.1f,4},{0,0,0},{0,1,0}));
                if(track==16)r.SetView(math::LookAtRH({.1f,i%2?2.5f:-.1f,4},{0,0,0},{0,1,0}));
                auto begin=Clock::now();
                if(!r.Render(scene))return 1;auto d=r.Diagnostics();
                if(mode&&!clipmap&&(d.sunShadowCacheHit!=cache||d.sunShadowDraws!=(cache?0u:count)||
                    d.sunShadowMapBuilds!=unsigned(!cache)||(cache&&d.sunShadowBoundsVertices)))return 1;
                if(clipmap&&(d.sunClipmapPagesDrawn+d.sunClipmapPagesReused!=kExpectedClipmapLogicalPages||
                    (cache&&d.sunShadowBoundsVertices)||(!cache&&d.sunClipmapPagesDrawn!=kExpectedClipmapLogicalPages)||
                    (cache&&track==0&&(d.sunClipmapPagesDrawn||d.sunShadowDraws))))return 1;
                if(d.sunClipmapPlanBuilds!=unsigned(clipmap&&!d.sunClipmapPlanHit)||
                    (!fast&&d.sunClipmapPlanHit)||(fast&&track==0&&!d.sunClipmapPlanHit))return 1;
                if(track==16&&(d.sunClipmapPanHit!=pan||d.sunClipmapPlanHit||d.sunClipmapPagesDrawn!=20||
                    d.sunClipmapPagesReused!=44||(pan&&d.sunClipmapAssignmentsReused!=44)))return 1;
                if(i>=3&&ring&&d.sunShadowUniformAllocations)return 1;
                if(i<16){uniformAllocations+=d.sunShadowUniformAllocations;uniformUpdates+=d.sunShadowUniformUpdates;
                    serials.push_back(d.lastSubmittedSerial);
                    cpu.push_back(std::chrono::duration<double,std::milli>(Clock::now()-begin).count());
                    prep.push_back(double(d.sunShadowPrepareNs)/1.e6);drawCounts.push_back(d.sunShadowDraws);pageCounts.push_back(d.sunClipmapPagesDrawn);planHits+=d.sunClipmapPlanHit;panHits+=d.sunClipmapPanHit;overlapCounts.push_back(double(d.sunClipmapOverlapTests));}

                for(unsigned k=0;k<d.gpuTimestampCount;++k){auto t=d.gpuTimestampResults[k];if(t.scope==rhi::GpuTimestampScope::Frame&&t.durationNanoseconds)times[t.submissionSerial]=double(t.durationNanoseconds)/1.e6;}
            }
            std::vector<double> gpu;for(auto serial:serials){if(!times.contains(serial))return 1;gpu.push_back(times[serial]);}
            if(fast&&track==11&&planHits<12)return 1;
            if(ring&&track!=0&&uniformUpdates<13)return 1;
            std::cout<<"BEP035 ring="<<ring<<" mode="<<mode<<" track="<<track<<" uniform_allocations="<<uniformAllocations<<" uniform_updates="<<uniformUpdates<<"\n";
            std::cout<<"BEP033 gpu_frame_p50="<<p50(gpu)<<" mode="<<mode<<" track="<<track<<" cache="<<cache<<" cpu_p50="<<p50(cpu)<<" shadow_prepare_p50="<<p50(prep)<<" draws_p50="<<p50(drawCounts)<<" pages_p50="<<p50(pageCounts)<<" fast="<<fast<<" dense="<<dense<<" plan_hits="<<planHits<<"/16 pan="<<pan<<" pan_hits="<<panHits<<"/16 overlap_p50="<<p50(overlapCounts)<<"\n";
            if(track==11||track==16){
                r.SetVerificationReadbackEnabled(true);
                if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(hdr))return 1;
                std::ofstream last(dir/(track==16?"pan.rgba16f":"animated.rgba16f"),std::ios::binary);
                last.write(reinterpret_cast<const char*>(hdr.data()),hdr.size());last.close();if(!last)return 1;
            }
        }
    }
    return 0;
}
