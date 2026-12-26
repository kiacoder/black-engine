// BEP009: same-renderer material descriptor A/B/B/A benchmark.
#include "renderer.h"
#include "scene.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <optional>
#include "rhi/material_snapshot_cache.h"
#include <vector>
#include <string>
using namespace black;
using Clock=std::chrono::steady_clock;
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
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    if(argc==2&&std::string(argv[1])=="capability-cpu"){
        RendererOptionsV1 options{};
        options.profile=RendererProfileV1::NativeHorizonV1;
        for(auto version:{rhi::ApiVersion{9,0},rhi::ApiVersion{11,0}}){
            Renderer r;auto device=r.DeviceV1();device.SetDirect3DGeneration(version);
            if(device.Initialize(nullptr,64,64,rhi::Api::Direct3D,options)||
               device.Capabilities().devicePresent||device.LastError().find("legacy backends")==std::string::npos)return 1;
        }
        Renderer r;auto device=r.DeviceV1();
        if(device.Initialize(nullptr,64,64,rhi::Api::OpenGL,options)||device.Capabilities().devicePresent||
           device.LastError().find("legacy backends")==std::string::npos)return 1;
        std::cout<<"Explicit native profile rejects D3D9/11/OpenGL before GPU creation PASS\n";return 0;
    }
    // Exercise exact identity, generations, collisions, eviction and reset.
    rhi::MaterialSnapshotCacheV1<unsigned> cache;
    rhi::MaterialSnapshotKeyV1 k{},other{},third{};
    k.pipeline=rhi::PipelineHandle{rhi::Handle{1,1}};
    for(unsigned i=2;;++i){other.pipeline=rhi::PipelineHandle{rhi::Handle{i,1}};if(other.Bucket()==k.Bucket())break;}
    for(unsigned i=other.pipeline.index+1;;++i){third.pipeline=rhi::PipelineHandle{rhi::Handle{i,1}};if(third.Bucket()==k.Bucket())break;}
    cache.Store(k,11,true);cache.Store(other,22,true);
    if(!cache.Find(k,true)||*cache.Find(k,true)!=11||!cache.Find(other,true)||*cache.Find(other,true)!=22)return 1;
    cache.Store(third,33,true);
    if(cache.Find(k,true)||!cache.Find(third,true))return 1;
    auto stale=third;++stale.pipeline.generation;
    if(cache.Find(stale,true))return 1;
    cache.Clear();if(cache.Find(third,true))return 1;
    static_assert(rhi::kMaterialSnapshotSetsV1*rhi::kMaterialSnapshotWaysV1==256);
    static_assert(rhi::MaterialSnapshotModeV1("")==2&&rhi::MaterialSnapshotModeV1("0")==0&&
                  rhi::MaterialSnapshotModeV1("1")==1&&rhi::MaterialSnapshotModeV1("2")==2&&
                  rhi::MaterialSnapshotModeV1("invalid")==0);
    if(argc>1&&std::string(argv[1])=="cpu"){
        std::cout<<"Material snapshot key, collisions, generations, bounded cache and default mode: PASS\n";return 0;
    }
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    const bool contract=argc>2&&std::string(argv[2])=="contract";
    const bool coverage=argc>2&&std::string(argv[2])=="coverage";
    const bool cull=argc>2&&std::string(argv[2])=="cull";
    const bool smoke=cull||coverage||contract||(argc>2&&std::string(argv[2])=="smoke");
    const unsigned w=smoke?640:1920,h=smoke?360:1080,side=contract?2:(smoke?8:32);
    for(auto name:{"BLACK_ENGINE_BLACK_HORIZON","BLACK_ENGINE_HDR_SCENE","BLACK_ENGINE_FRAME_GRAPH","BLACK_ENGINE_CPU_PROFILE","BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","BLACK_ENGINE_D3D12_OFFLINE_SHADERS"})
        _putenv_s(name,"1");
    for(auto name:{"BLACK_ENGINE_GPU_CULLING","BLACK_ENGINE_H36B_WEATHER_HDR","BLACK_ENGINE_H36B_FOG"})
        _putenv_s(name,"0");
    if(coverage){_putenv_s("BLACK_ENGINE_H36B_FOG","1");SetEnvironmentVariableA("BLACK_ENGINE_H36B_FOG","1");}
    if(contract){
        SetEnvironmentVariableA("BLACK_ENGINE_LOCAL_LIGHTS","1");
        SetEnvironmentVariableA("BLACK_ENGINE_LOCAL_LIGHT_ORDERED_UPLOAD","1");
        SetEnvironmentVariableA("BLACK_ENGINE_LOCAL_LIGHT_GPU_TRANSFORM","0");
    }
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackMaterialSnapshotBenchmark");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;auto deviceView=r.DeviceV1();deviceView.SetGpuHint("nvidia");deviceView.SetVsync(false);
    auto initStart=Clock::now();
    RendererOptionsV1 options{};options.verifyLinearHdr=coverage;
    if(!deviceView.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,options)){std::cerr<<deviceView.LastError();return 1;}
    const auto caps=deviceView.Capabilities();
    if(!caps.devicePresent||!caps.Has(rhi::RuntimeFeatureV1::Compute)||!caps.Has(rhi::RuntimeFeatureV1::StorageBuffers)||
       !caps.Has(rhi::RuntimeFeatureV1::VertexIndexBufferRanges)||!r.HorizonV1().SetTime(0))return 1;
    std::cout<<"Native runtime feature bits="<<caps.features<<"\n";
    if(r.Diagnostics().materialPipelineVariants!=0){std::cerr<<"Material PSOs unexpectedly eager\n";return 1;}
    if(contract)std::cout<<"Initialization material PSOs=0 init_ms="
        <<std::chrono::duration<double,std::milli>(Clock::now()-initStart).count()<<"\n";
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,200.f));
    auto view=[&](int f){const float x=.15f*std::sin(float(f)*.1f);r.SetView(math::LookAtRH({x,0,float(side)*1.4f},{x,0,0},{0,1,0}));};
    if(cull){
        r.SetView(math::LookAtRH({0,0,3},{0,0,0},{0,1,0}));
        r.SetVerificationReadbackEnabled(true);
        Scene scene;auto mesh=Tile(false);
        if(!scene.Add(MeshInstance{mesh}))return 1;
        std::vector<std::uint8_t> reference,actual;
        if(!r.Render(scene)||!r.LastVerificationFramePixels(reference)||r.Diagnostics().blackHorizonLitDrawCalls!=1)return 1;
        std::array<EntityHandle,3> outside{};
        for(unsigned i=0;i<outside.size();++i){
            MeshInstance inst{mesh};inst.world=math::Identity();
            inst.world.at(3,0)=i==0?-100.f:i==1?100.f:0.f;
            inst.world.at(3,1)=i==2?100.f:0.f;
            outside[i]=scene.Add(inst);if(!outside[i])return 1;
        }
        if(!r.Render(scene)||!r.LastVerificationFramePixels(actual)||actual!=reference||
            r.Diagnostics().classicBoundsCulled!=3||r.Diagnostics().blackHorizonLitDrawCalls!=1){
            std::cerr<<"conservative cull exact framebuffer failed: "<<r.LastError()<<" culled "<<r.Diagnostics().classicBoundsCulled<<"\n";return 1;
        }
        auto moved=math::Identity();moved.at(3,0)=.7f;moved.at(3,2)=.1f;
        if(!scene.UpdateTransform(outside[0],moved)||!r.Render(scene)||!r.LastVerificationFramePixels(actual)||
           actual==reference||r.Diagnostics().classicBoundsCulled!=2||r.Diagnostics().blackHorizonLitDrawCalls!=2){
            std::cerr<<"transform-only visible-bound reentry failed\n";return 1;
        }
        std::cout<<"Classic opaque bounds: 3 culled / 1 visible exact RGBA; transform-only reentry 2 culled / 2 visible PASS\n";return 0;
    }
    if(coverage){
        r.SetView(math::LookAtRH({0,0,3},{0,0,0},{0,1,0}));
        r.SetVerificationReadbackEnabled(true);
        const auto make=[&](unsigned family,horizon::AlphaModeV1 mode,float opacity,std::array<float,3> tint){
            auto mesh=Tile(false);
            auto m=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
            m->alphaMode=mode;m->baseColorFactor={tint[0],tint[1],tint[2],opacity};
            if(!(family&1))m->normalMap={};
            if(!(family&2)){m->emissive={};m->emissiveFactor={0,0,0};}
            mesh->material=m;return mesh;
        };
        auto capture=[&](Scene& scene,std::vector<std::uint8_t>& raw){
            if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(raw)||raw.size()!=std::size_t(w)*h*8){
                std::cerr<<"Coverage capture failed: "<<r.LastError()<<"\n";return false;
            }
            return true;
        };
        auto alpha=[&](const std::vector<std::uint8_t>& raw,unsigned x,unsigned y){
            std::uint16_t bits=0;std::memcpy(&bits,raw.data()+(std::size_t(y)*w+x)*8+6,2);return bits;
        };
        const auto center=(std::size_t(h/2)*w+w/2)*8;
        std::vector<std::uint8_t> raw,reference;
        for(unsigned family=0;family<4;++family){
            Scene scene;
            if(!scene.Add(MeshInstance{make(family,horizon::AlphaModeV1::Blend,.5f,{1,.5f,.2f})})||
                !capture(scene,raw)||alpha(raw,w/2,h/2)!=0||alpha(raw,4,4)!=0||
                std::equal(raw.begin()+center,raw.begin()+center+6,raw.begin()+(std::size_t(4)*w+4)*8)){
                std::cerr<<"Independent alpha coverage family "<<family<<" failed\n";return 1;
            }
        }
        for(unsigned masked=0;masked<2;++masked){
            Scene scene;
            if(!scene.Add(MeshInstance{make(0,horizon::AlphaModeV1::Mask,float(masked),{1,1,1})})||
                !capture(scene,raw)||alpha(raw,w/2,h/2)!=(masked?0x3c00:0))return 1;
        }
        auto back=make(3,horizon::AlphaModeV1::Opaque,1,{.2f,.2f,1});
        auto farOwner=make(3,horizon::AlphaModeV1::Blend,.5f,{1,.1f,.1f});
        auto nearOwner=make(3,horizon::AlphaModeV1::Blend,.5f,{.1f,1,.1f});
        for(unsigned order=0;order<2;++order){
            Scene scene;
            auto add=[&](const auto& owner,float z){MeshInstance inst{owner};inst.world=math::Identity();inst.world.at(3,2)=z;return bool(scene.Add(inst));};
            if(!add(back,-.5f))return 1;
            if(order){if(!add(farOwner,0)||!add(nearOwner,.25f))return 1;}
            else if(!add(nearOwner,.25f)||!add(farOwner,0))return 1;
            if(!capture(scene,raw)||alpha(raw,w/2,h/2)!=0x3c00)return 1;
            if(!order)reference=raw;else if(raw!=reference){std::cerr<<"sorted insertion order HDR mismatch\n";return 1;}
        }
        // AABB-center order intentionally differs from actual center-fragment
        // depth. A physically nearer green triangle is sorted first; the
        // physically farther red one must still contribute because BLEND
        // cannot write depth. Compare raw linear HDR center to each solo draw.
        auto triangle=[&](bool nearer){
            auto mesh=make(2,horizon::AlphaModeV1::Blend,.5f,nearer?std::array<float,3>{.1f,1,.1f}:std::array<float,3>{1,.1f,.1f});
            mesh->vertices={{{-.5f,-.4f,nearer?-1.f:1.f},{1,1,1}},{{.5f,-.4f,nearer?.2f:-.2f},{1,1,1}},{{0,.6f,nearer?.8f:-.8f},{1,1,1}}};
            mesh->indices={0,1,2};mesh->normals.resize(3);mesh->tangents.resize(3);mesh->texcoords0.resize(3);
            return mesh;
        };
        auto green=triangle(true),red=triangle(false);
        std::array<std::array<std::uint8_t,6>,3> centerColors{};
        for(unsigned pass=0;pass<3;++pass){
            Scene scene;
            if(pass!=1&&!scene.Add(MeshInstance{green}))return 1;
            if(pass!=0&&!scene.Add(MeshInstance{red}))return 1;
            if(!capture(scene,raw)||alpha(raw,w/2,h/2)!=0)return 1;
            std::copy_n(raw.begin()+center,6,centerColors[pass].begin());
        }
        if(centerColors[2]==centerColors[0]||centerColors[2]==centerColors[1]){
            std::cerr<<"overlapping blended depth-write oracle failed\n";return 1;
        }
        std::cout<<"Four blended families preserve sky coverage; two mask cases, sorted HDR and overlapping depth writes exact PASS\n";
        return 0;
    }
    auto a=Tile(false),b=Tile(true);
    if(contract){
        auto alternate=std::make_shared<horizon::MaterialAssetV1>(*b->material);
        alternate->wrapU=horizon::TextureAddressV1::Clamp;
        alternate->normalWrapV=horizon::TextureAddressV1::Clamp;
        b->material=alternate;
    }
    // Reconstruct at the same address with equal revision counters.
    // The renderer must distinguish lifetimes, not addresses.
    std::optional<Scene> sceneStorage;
    std::vector<std::uint8_t> repeatedReference;
    std::uint64_t previousIdentity=0;
    for(int track=0;track<3;++track){
        Scene& scene=sceneStorage.emplace();
        if(scene.IdentityV1()==previousIdentity)return 1;
        previousIdentity=scene.IdentityV1();
        const char* trackName=track==0?"repeated":track==1?"alternating":"unique";
        const unsigned drawSide=contract?2:(track==2?8:side);
        for(unsigned y=0;y<drawSide;++y)for(unsigned x=0;x<drawSide;++x){
            auto owner=track&&((x+y*drawSide)%2)?b:a;
            if(track==2){
                owner=std::make_shared<MeshData>(*a);
                auto material=std::make_shared<horizon::MaterialAssetV1>(*a->material);
                material->baseColorFactor={float(1+x)/8.f,float(1+y)/8.f,.5f,1};
                owner->material=material;
            }
            MeshInstance inst{owner};
            inst.world=math::Identity();inst.world.at(3,0)=float(x)-float(drawSide-1)*.5f;
            inst.world.at(3,1)=float(y)-float(drawSide-1)*.5f;
            if(!scene.Add(inst))return 1;
        }
        if(contract){
            horizon::LocalLightV1 light;light.position={.2f,.3f,1.5f};
            light.radius=5;light.intensityCandela=2;
            if(!scene.SetLocalLightsV1(std::span(&light,1)))return 1;
        }
        std::vector<std::uint8_t> reference,output;
        for(int mode=0;mode<3;++mode){
            SetEnvironmentVariableA("BLACK_ENGINE_MATERIAL_SNAPSHOT_REUSE",contract&&mode==1?nullptr:mode==2?"2":mode?"1":"0");
            view(0);r.SetVerificationReadbackEnabled(true);
            const auto before=r.Diagnostics();
            const auto statsBefore=before.materialSnapshots;
            const auto variantsBefore=before.materialPipelineVariants;
            if(!r.Render(scene)||!r.LastVerificationFramePixels(output)){std::cerr<<r.LastError();return 1;}
            const auto diag=r.Diagnostics();
            if(output.size()!=std::size_t(w)*h*4||diag.blackHorizonLitDrawCalls!=scene.Size())return 1;
            if(contract){
                const auto requests=diag.materialSnapshots.requests-statsBefore.requests;
                const auto builds=diag.materialSnapshots.builds-statsBefore.builds;
                const auto binds=diag.materialSnapshots.descriptorSetOrTableBinds-statsBefore.descriptorSetOrTableBinds;
                const auto expected=mode?(track==0?1u:track==1?2u:unsigned(scene.Size())):unsigned(scene.Size());
                if(requests!=scene.Size()||builds!=expected||binds!=requests||
                   diag.materialPipelineVariants==0||diag.materialPipelineVariants>8||
                   (mode&&diag.materialPipelineVariants!=variantsBefore)){
                    std::cerr<<"Material contract counts failed: "<<requests<<" "<<builds<<" "<<binds<<" "<<diag.materialPipelineVariants<<"\n";return 1;
                }
                const auto images=diag.materialImagesUploaded-before.materialImagesUploaded;
                const auto batches=diag.materialUploadBatches-before.materialUploadBatches;
                if(images!=batches*4 || (mode&&batches!=0) || (!mode&&batches==0)){
                    std::cerr<<"Material upload batching contract failed: "<<images<<" images, "<<batches<<" submissions\n";return 1;
                }
                std::cout<<"Material upload images="<<images<<" batches="<<batches<<"\n";
                if(vk && (diag.materialSnapshots.samplerCreates==0 ||
                    diag.materialSnapshots.samplerCreates>20 ||
                    diag.materialSnapshots.samplerCacheHits==0 ||
                    (mode && diag.materialSnapshots.samplerCreates!=statsBefore.samplerCreates))){
                    std::cerr<<"Vulkan bounded sampler cache contract failed\n";return 1;
                }
                std::cout<<"Contract "<<trackName<<" mode="<<(mode==1?"default":mode==0?"off":"multi")
                    <<" requests="<<requests<<" builds="<<builds<<" native_binds="<<binds
                    <<" material_PSOs="<<diag.materialPipelineVariants
                    <<" sampler_creates="<<diag.materialSnapshots.samplerCreates
                    <<" sampler_hits="<<diag.materialSnapshots.samplerCacheHits<<"\n";
            }
            if(!mode)reference=output;else if(output!=reference){std::cerr<<"BEP009 exact output mismatch\n";return 1;}
        }
        if(!track)repeatedReference=reference;
        else if(reference==repeatedReference){std::cerr<<"BEP009 distinct material scene not rendered\n";return 1;}
        if(contract){
            // Exercise the real renderer's reusable local-light work and
            // cache swaps on changed view frames, then return to the exact
            // reference camera. Keep the fixture tiny and bounded.
            for(int f=1;f<=4;++f){
                view(f);if(!r.Render(scene)||r.Diagnostics().localLightCount!=1)return 1;
            }
            view(0);
            if(!r.Render(scene)||!r.LastVerificationFramePixels(output)||output!=reference){
                std::cerr<<"Contract changed-view light packing recovery mismatch\n";return 1;
            }
            std::cout<<"Contract exact RGBA "<<trackName<<" and light work-buffer replay PASS\n";continue;
        }
        r.SetVerificationReadbackEnabled(false);
        for(int run=0;run<6;++run){
            const int mode=run<3?run:5-run;
            SetEnvironmentVariableA("BLACK_ENGINE_MATERIAL_SNAPSHOT_REUSE",mode==2?"2":mode?"1":"0");
            for(int f=0;f<6;++f){view(f);if(!r.Render(scene))return 1;}
            auto before=r.Diagnostics().materialSnapshots;
            std::vector<double> cpu,main,gpu;
            std::vector<std::uint64_t> serials;
            std::map<std::uint64_t,double> timings;
            for(int f=0;f<24;++f){
                view(f+6);auto start=Clock::now();
                if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
                auto d=r.Diagnostics();
                if(f<16){
                    cpu.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
                    main.push_back(double(d.cpuMainCommandNanoseconds)/1.e6);
                    serials.push_back(d.lastSubmittedSerial);
                }
                for(unsigned k=0;k<d.gpuTimestampCount;++k){auto t=d.gpuTimestampResults[k];if(t.scope==rhi::GpuTimestampScope::Frame&&t.durationNanoseconds)timings[t.submissionSerial]=double(t.durationNanoseconds)/1.e6;}
            }
            for(auto serial:serials){if(!timings.contains(serial))return 1;gpu.push_back(timings[serial]);}
            auto after=r.Diagnostics().materialSnapshots;
            auto requests=after.requests-before.requests,builds=after.builds-before.builds,hits=after.hits-before.hits,writes=after.descriptorsWritten-before.descriptorsWritten;
            if(requests!=builds+hits||requests!=24*scene.Size()||
                (!mode&&hits)||(mode&&track==0&&builds!=24)||
                (mode==1&&track==1&&hits)||(mode==2&&track==1&&builds!=48)||
                (track==2&&hits))return 1;
            std::cout<<"BEP010 "<<trackName<<" mode="<<mode<<" draws="<<scene.Size()
                <<" cpu_p50="<<p50(cpu)<<" main_p50="<<p50(main)<<" gpu_p50="<<p50(gpu)
                <<" requests="<<requests<<" builds="<<builds<<" hits="<<hits<<" descriptors="<<writes<<"\n";
        }
        view(0);r.SetVerificationReadbackEnabled(true);
        if(!r.Render(scene)||!r.LastVerificationFramePixels(output)||output!=reference)return 1;
        std::cout<<"BEP010 exact RGBA "<<trackName<<" PASS\n";
    }
    return 0;
}
