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
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    const bool smoke=argc>2&&std::string(argv[2])=="smoke";
    const unsigned mode=argc>3?unsigned(std::atoi(argv[3])):3;
    const unsigned w=smoke?640:1920,h=smoke?360:1080;
    const bool transform=argc>4&&std::string(argv[4])=="1";
    SetEnvironmentVariableA("BLACK_ENGINE_LOCAL_LIGHT_GPU_TRANSFORM",transform?"1":"0");
    SetEnvironmentVariableA("BLACK_ENGINE_LOCAL_LIGHTS",mode==3?"3":mode==2?"2":"1");
    for(auto name:{"BLACK_ENGINE_BLACK_HORIZON","BLACK_ENGINE_HDR_SCENE","BLACK_ENGINE_FRAME_GRAPH","BLACK_ENGINE_CPU_PROFILE","BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","BLACK_ENGINE_D3D12_OFFLINE_SHADERS","BLACK_ENGINE_LOCAL_LIGHT_ORDERED_UPLOAD"})
        _putenv_s(name,"1");
    for(auto name:{"BLACK_ENGINE_GPU_CULLING","BLACK_ENGINE_H36B_WEATHER_HDR","BLACK_ENGINE_H36B_FOG","BLACK_ENGINE_PBR_WORK_SKIP"})
        _putenv_s(name,"0");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackAdaptiveLightBenchmark");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D)){std::cerr<<r.LastError();return 1;}
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,200.f));
    r.SetView(math::LookAtRH({0,0,4},{0,0,0},{0,1,0}));
    auto mesh=Tile(false);
    auto mat=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);mat->doubleSided=false;
    mesh->material=mat;
    Scene scene;auto lighting=scene.LightingV1();lighting.sun.enabled=false;
    if(!scene.SetLightingV1(lighting))return 1;
    MeshInstance inst{mesh};inst.world=math::Identity();inst.world.at(0,0)=5.8f;inst.world.at(1,1)=3.5f;
    if(!scene.Add(inst))return 1;
    const auto dir=std::filesystem::path("Testing/AdaptiveLights");std::filesystem::create_directories(dir);
    std::mt19937 rng(320);auto rnd=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
    std::vector<horizon::LocalLightV1> sparse(257);
    for(auto& l:sparse){
        l.position={rnd(-8,8),rnd(-5,5),rnd(.3f,4.f)};
        l.radius=rnd(.4f,1.5f);l.intensityCandela=rnd(.05f,.6f);l.color={rnd(.1f,1),rnd(.1f,1),rnd(.1f,1)};
    }
    sparse[0].position={0,0,1.4f};sparse[0].radius=3;sparse[0].intensityCandela=2;
    sparse[1].position={.4f,.2f,1.6f};sparse[1].radius=3;sparse[1].intensityCandela=.5f;
    sparse[1].spot=true;sparse[1].direction={-.2f,-.1f,-1};
    std::vector<std::uint8_t> previous;
    // Same scene and same 257-light buffer size for clustered->brute->clustered.
    for(unsigned track=0;track<10;++track){
        const unsigned counts[]={1,4,8,16,32,64,257,257,257,257};
        const unsigned count=counts[track];const bool broad=track==7||track==9;
        auto lights=std::vector<horizon::LocalLightV1>(sparse.begin(),sparse.begin()+count);
        if(broad)for(auto& l:lights){l.radius=1000;l.intensityCandela=.005f;l.position[2]=1.4f;l.spot=false;}
        if(!scene.SetLocalLightsV1(lights))return 1;
        r.SetView(math::LookAtRH({.07f*track,0,4},{0,0,0},{0,1,0}));
        const bool expected=mode==2||(mode==3&&count>1&&!broad);
        r.SetVerificationReadbackEnabled(true);std::vector<std::uint8_t> pixels;
        if(!r.Render(scene)||!r.LastVerificationFramePixels(pixels)){std::cerr<<r.LastError();return 1;}
        auto d=r.Diagnostics();
        if(d.localLightClustered!=expected||d.localLightGridBuilds!=unsigned(expected)||
            d.localLightGpuTransform!=transform||d.localLightTransforms!=unsigned(transform)||
            d.localLightCount!=count||d.localLightDraws!=1||
            (mode==3&&count>1&&d.localLightBroadCount!=(broad?count:0))||
            (track>=7&&d.localLightAllocations!=0)||pixels.size()!=std::size_t(w)*h*4)return 1;
        if(track>=7&&pixels==previous){std::cerr<<"BEP018 overlap transition produced unchanged image";return 1;}previous=pixels;
        std::ofstream capture(dir/(std::to_string(track)+".rgba"),std::ios::binary);
        capture.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());capture.close();if(!capture)return 1;
        r.SetVerificationReadbackEnabled(false);
        for(unsigned f=0;f<6;++f)if(!r.Render(scene)||r.Diagnostics().localLightGridBuilds)return 1;
        std::vector<double> gpu,cpu;std::vector<std::uint64_t> serials;std::map<std::uint64_t,double> times;
        for(unsigned f=0;f<24;++f){
            auto start=Clock::now();
            if(!r.Render(scene))return 1;
            auto d=r.Diagnostics();if(d.localLightGridBuilds||d.localLightTransforms||d.localLightClustered!=expected)return 1;
            if(f<16){serials.push_back(d.lastSubmittedSerial);cpu.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());}
            for(unsigned k=0;k<d.gpuTimestampCount;++k){auto t=d.gpuTimestampResults[k];if(t.scope==rhi::GpuTimestampScope::Frame&&t.durationNanoseconds)times[t.submissionSerial]=double(t.durationNanoseconds)/1.e6;}
        }
        for(auto serial:serials){if(!times.contains(serial))return 1;gpu.push_back(times[serial]);}
        std::cout<<"BEP018 track="<<track<<" count="<<count<<" broad="<<broad<<" mode="<<mode
            <<" clustered="<<expected<<" gpu_p50="<<p50(gpu)<<" cpu_p50="<<p50(cpu)<<"\n";
    }
    return 0;
}
