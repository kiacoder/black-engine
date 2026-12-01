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
    const bool skip=argc>3&&std::string(argv[3])=="1";
    const unsigned w=smoke?640:1920,h=smoke?360:1080;
    SetEnvironmentVariableA("BLACK_ENGINE_PBR_WORK_SKIP",skip?"1":"0");
    SetEnvironmentVariableA("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    for(auto name:{"BLACK_ENGINE_BLACK_HORIZON","BLACK_ENGINE_HDR_SCENE","BLACK_ENGINE_FRAME_GRAPH","BLACK_ENGINE_CPU_PROFILE","BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS"})
        _putenv_s(name,"1");
    for(auto name:{"BLACK_ENGINE_GPU_CULLING","BLACK_ENGINE_H36B_WEATHER_HDR","BLACK_ENGINE_H36B_FOG"})
        _putenv_s(name,"0");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackPbrWorkBenchmark");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D)){std::cerr<<r.LastError();return 1;}
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,200.f));
    auto view=[&](int f){const float x=.02f*std::sin(float(f)*.1f);r.SetView(math::LookAtRH({x,0,2},{x,0,0},{0,1,0}));};
    const auto path=std::filesystem::path("Testing/PbrWorkBenchmark");
    std::filesystem::create_directories(path);
    std::vector<std::uint8_t> previous,opaque;
    for(int track=0;track<4;++track){
        const char* name=track==0?"opaque":track==1?"masked":track==2?"sunoff":"zeroLux";
        auto mesh=Tile(false);
        auto mat=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
        if(track==1){
            mat->alphaMode=horizon::AlphaModeV1::Mask;
            mat->baseColor.width=64;mat->baseColor.height=64;
            mat->baseColor.rgba.resize(64*64*4);
            for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){
                auto i=(x+y*64)*4;mat->baseColor.rgba[i]=188;
                mat->baseColor.rgba[i+1]=137;mat->baseColor.rgba[i+2]=89;
                mat->baseColor.rgba[i+3]=((x/8+y/8)%4==0)?255:0;
            }
        }
        mat->doubleSided=false;
        mesh->material=mat;
        Scene scene;
        auto lighting=scene.LightingV1();
        lighting.sun.directional.directionToLight={.6f,0,.8f};
        if(track==2)lighting.sun.enabled=false;
        if(track==3)lighting.sun.directional.illuminanceLux=0;
        if(!scene.SetLightingV1(lighting))return 1;
        MeshInstance inst{mesh};
        inst.world=math::Identity();inst.world.at(0,0)=3.4f;inst.world.at(1,1)=1.95f;
        if(!scene.Add(inst))return 1;
        view(0);r.SetVerificationReadbackEnabled(true);
        std::vector<std::uint8_t> pixels;
        if(!r.Render(scene)||!r.LastVerificationFramePixels(pixels)){std::cerr<<r.LastError();return 1;}
        if(pixels.size()!=std::size_t(w)*h*4||r.Diagnostics().blackHorizonLitDrawCalls!=1||r.Diagnostics().pbrWorkSkipDraws!=unsigned(skip))return 1;
        if(track==0)opaque=pixels;
        if(track==2&&pixels==opaque){std::cerr<<"BEP011 lit and unlit fixtures identical";return 1;}
        if(track==3&&pixels!=previous){std::cerr<<"BEP011 disabled and zeroLux disagree";return 1;}
        if(track&&track<3&&pixels==previous){std::cerr<<"BEP011 fixtures identical";return 1;}
        if(track==0||track==1){
            std::size_t changed=0;
            for(std::size_t i=0;i<pixels.size();i+=4)
                if(pixels[i]!=pixels[0]||pixels[i+1]!=pixels[1]||pixels[i+2]!=pixels[2])++changed;
            if(!changed){std::cerr<<"BEP011 empty fixture";return 1;}
            std::cout<<"BEP011 coverage diagnostic "<<name<<" varied_pixels="<<changed<<"\n";
        }
        previous=pixels;
        const auto stem=std::string(vk?"vulkan":"d3d12")+"_"+(smoke?"smoke":"1080p")+"_"+name+"_"+std::to_string(skip);
        std::ofstream raw(path/(stem+".rgba"),std::ios::binary);
        raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());raw.close();if(!raw)return 1;
        r.SetVerificationReadbackEnabled(false);
        for(int f=0;f<12;++f){view(f);if(!r.Render(scene))return 1;}
        std::vector<std::uint64_t> serials;
        std::map<std::uint64_t,double> timings;
        std::vector<double> cpu,gpu;
        constexpr int measured=64,drain=12;
        for(int f=0;f<measured+drain;++f){
            view(f+12);auto start=Clock::now();
            if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
            auto d=r.Diagnostics();
            if(f<measured){cpu.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());serials.push_back(d.lastSubmittedSerial);}
            for(unsigned k=0;k<d.gpuTimestampCount;++k){auto t=d.gpuTimestampResults[k];if(t.scope==rhi::GpuTimestampScope::Frame&&t.durationNanoseconds)timings[t.submissionSerial]=double(t.durationNanoseconds)/1.e6;}
        }
        for(auto serial:serials){if(!timings.contains(serial))return 1;gpu.push_back(timings[serial]);}
        std::sort(gpu.begin(),gpu.end());
        std::cout<<"BEP011 "<<name<<" skip="<<skip<<" samples="<<gpu.size()<<" gpu_p50="<<p50(gpu)
                 <<" gpu_p95="<<gpu[60]<<" cpu_p50="<<p50(cpu)<<"\n";
    }
    return 0;
}
