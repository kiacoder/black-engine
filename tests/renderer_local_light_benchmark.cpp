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
    const unsigned mode=argc>3?unsigned(std::atoi(argv[3])):2;
    const unsigned w=smoke?640:1920,h=smoke?360:1080;
    const bool ordered=argc>4&&std::string(argv[4])=="1";
    const bool gpuTransform=argc>5&&std::string(argv[5])=="1";
    SetEnvironmentVariableA("BLACK_ENGINE_LOCAL_LIGHT_GPU_TRANSFORM",gpuTransform?"1":"0");
    SetEnvironmentVariableA("BLACK_ENGINE_LOCAL_LIGHT_ORDERED_UPLOAD",ordered?"1":"0");
    SetEnvironmentVariableA("BLACK_ENGINE_LOCAL_LIGHTS",mode==2?"2":mode==1?"1":"0");
    SetEnvironmentVariableA("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    for(auto name:{"BLACK_ENGINE_BLACK_HORIZON","BLACK_ENGINE_HDR_SCENE","BLACK_ENGINE_FRAME_GRAPH","BLACK_ENGINE_CPU_PROFILE","BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS"})
        _putenv_s(name,"1");
    for(auto name:{"BLACK_ENGINE_GPU_CULLING","BLACK_ENGINE_H36B_WEATHER_HDR","BLACK_ENGINE_H36B_FOG","BLACK_ENGINE_PBR_WORK_SKIP"})
        _putenv_s(name,"0");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackLocalLightPbrBenchmark");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D)){std::cerr<<r.LastError();return 1;}
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,200.f));
    const auto dir=std::filesystem::path("Testing/LocalLightPbr");
    std::filesystem::create_directories(dir);
    std::mt19937 rng(320);
    auto rnd=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
    std::vector<horizon::LocalLightV1> lights(257);
    for(auto& l:lights){
        l.position={rnd(-8,8),rnd(-5,5),rnd(.3f,4.f)};
        l.radius=rnd(.4f,1.5f);l.intensityCandela=rnd(.05f,.6f);l.color={rnd(.1f,1),rnd(.1f,1),rnd(.1f,1)};
    }
    lights[0].position={0,0,1.4f};lights[0].radius=3;lights[0].intensityCandela=2;
    lights[1].position={.4f,.2f,1.6f};lights[1].radius=3;lights[1].intensityCandela=.5f;
    lights[1].spot=true;lights[1].direction={-.2f,-.1f,-1};
    std::vector<std::uint8_t> dark,previous;
    for(unsigned track=0;track<5;++track){
        const char* name=track==0?"empty":track==1?"lit":track==2?"moved":track==3?"masked":"cleared";
        if(!mode&&track!=0&&track!=4)continue;
        auto mesh=Tile(false);
        auto mat=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
        mat->doubleSided=false;
        if(track==3){
            mat->alphaMode=horizon::AlphaModeV1::Mask;
            mat->baseColor.width=64;mat->baseColor.height=64;mat->baseColor.rgba.resize(64*64*4);
            for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){
                const auto i=(y*64+x)*4;mat->baseColor.rgba[i]=188;mat->baseColor.rgba[i+1]=137;
                mat->baseColor.rgba[i+2]=89;mat->baseColor.rgba[i+3]=((x/8+y/8)%2)?255:0;
            }
        }
        mesh->material=mat;
        Scene scene;
        auto lighting=scene.LightingV1();lighting.sun.enabled=false;
        if(!scene.SetLightingV1(lighting))return 1;
        MeshInstance inst{mesh};
        inst.world=math::Identity();inst.world.at(0,0)=5.8f;inst.world.at(1,1)=3.5f;
        if(!scene.Add(inst))return 1;
        if(track==2)for(auto& l:lights)l.position[0]+=.4f;
        if(track>0&&track<4&&!scene.SetLocalLightsV1(lights))return 1;
        const auto view=[&](float x){r.SetView(math::LookAtRH({x,0,4},{0,0,0},{0,1,0}));};
        view(track==2?.3f:0);
        r.SetVerificationReadbackEnabled(true);
        std::vector<std::uint8_t> pixels;
        if(!r.Render(scene)||!r.LastVerificationFramePixels(pixels)){std::cerr<<r.LastError();return 1;}
        auto d=r.Diagnostics();
        const unsigned n=track>0&&track<4?unsigned(lights.size()):0;
        if(pixels.size()!=std::size_t(w)*h*4||d.blackHorizonLitDrawCalls!=1||d.localLightCount!=n||
           d.localLightDraws!=unsigned(n!=0)||d.localLightGridBuilds!=unsigned(n&&mode==2))return 1;
        if(!track)dark=pixels;
        if(track==1&&pixels==dark){std::cerr<<"BEP016 lights did not change pixels\n";return 1;}
        if(track==2&&pixels==previous)return 1;
        if(track==4&&pixels!=dark){std::cerr<<"BEP016 stale light after clear\n";return 1;}
        previous=pixels;
        std::ofstream raw(dir/(std::string(name)+"_"+std::to_string(mode)+".rgba"),std::ios::binary);
        raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());raw.close();if(!raw)return 1;
        r.SetVerificationReadbackEnabled(false);
        if(n){
            // Static frames must reuse the light buffers and masks.
            for(int f=0;f<6;++f)if(!r.Render(scene)||r.Diagnostics().localLightGridBuilds)return 1;
            std::vector<std::uint64_t> serials;
            std::map<std::uint64_t,double> times;
            std::vector<double> cpu;
            for(unsigned f=0;f<24;++f){
                auto start=Clock::now();if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
                auto d=r.Diagnostics();if(d.localLightGridBuilds)return 1;
                if(f<16){serials.push_back(d.lastSubmittedSerial);cpu.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());}
                for(unsigned k=0;k<d.gpuTimestampCount;++k){auto t=d.gpuTimestampResults[k];if(t.scope==rhi::GpuTimestampScope::Frame&&t.durationNanoseconds)times[t.submissionSerial]=double(t.durationNanoseconds)/1.e6;}
            }
            std::vector<double> gpu;for(auto serial:serials){if(!times.contains(serial))return 1;gpu.push_back(times[serial]);}
            std::cout<<"BEP016 "<<name<<" mode="<<mode<<" gpu_p50="<<p50(gpu)<<" cpu_p50="<<p50(cpu)<<" static\n";
            if(track==1&&mode==2){
                for(unsigned workload=0;workload<3;++workload){
                    auto animated=lights;
                    view(0);
                    if(!scene.SetLocalLightsV1(lights)||!r.Render(scene))return 1;
                    auto step=[&](unsigned f){
                        if(workload)view(.12f*std::sin(float(f+1)*.13f));
                        if(workload!=2)animated[0].position[0]=lights[0].position[0]+.3f*std::sin(float(f+1)*.21f);
                        return scene.SetLocalLightsV1(animated);
                    };
                    for(unsigned f=0;f<6;++f)if(!step(f)||!r.Render(scene))return 1;
                    std::vector<double> cpu,prepare,gpu;
                    std::vector<std::uint64_t> serials;
                    std::map<std::uint64_t,double> times;
                    std::uint64_t uploaded=0,allocations=0,ranges=0;
                    for(unsigned f=0;f<40;++f){
                        if(!step(f+6))return 1;
                        auto begin=Clock::now();if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
                        auto d=r.Diagnostics();
                        if(d.localLightOrdered!=ordered||d.localLightGridBuilds!=1||d.localLightGpuTransform!=gpuTransform||d.localLightTransforms!=unsigned(gpuTransform)||
                            d.localLightAllocations!=(ordered?0u:2u)||!d.localLightUploadBytes||
                            (ordered&&!workload&&d.localLightUploadBytes!=64)||
                            (gpuTransform&&workload&&d.localLightUploadBytes!=(workload==1?148u:84u))){std::cerr<<"BEP019 invalid update counters "<<workload<<" "<<d.localLightUploadBytes<<" "<<d.localLightTransforms<<"\n";return 1;}
                        if(f<32){
                            cpu.push_back(std::chrono::duration<double,std::milli>(Clock::now()-begin).count());
                            prepare.push_back(double(d.localLightPrepareNs)/1.e6);
                            serials.push_back(d.lastSubmittedSerial);
                            uploaded+=d.localLightUploadBytes;allocations+=d.localLightAllocations;ranges+=d.localLightUploadRanges;
                        }
                        for(unsigned k=0;k<d.gpuTimestampCount;++k){auto t=d.gpuTimestampResults[k];if(t.scope==rhi::GpuTimestampScope::Frame&&t.durationNanoseconds)times[t.submissionSerial]=double(t.durationNanoseconds)/1.e6;}
                    }
                    for(auto serial:serials){if(!times.contains(serial))return 1;gpu.push_back(times[serial]);}
                    std::cout<<"BEP019 "<<(workload==2?"camera-only":workload?"camera+light":"one-light")<<" ordered="<<ordered<<" gpu_transform="<<gpuTransform
                        <<" cpu_p50="<<p50(cpu)<<" prepare_p50="<<p50(prepare)<<" gpu_p50="<<p50(gpu)
                        <<" upload_bytes="<<uploaded<<" allocations="<<allocations<<" ranges="<<ranges<<" frames=32\n";
                    r.SetVerificationReadbackEnabled(true);
                    if(!r.Render(scene)||!r.LastVerificationFramePixels(pixels)||pixels==previous||
                        r.Diagnostics().localLightGridBuilds||r.Diagnostics().localLightUploadBytes||r.Diagnostics().localLightTransforms)return 1;
                    std::ofstream capture(dir/(std::string(workload==2?"camera_only":workload?"dynamic_camera":"dynamic_light")+".rgba"),std::ios::binary);
                    capture.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());capture.close();
                    if(!capture)return 1;
                    r.SetVerificationReadbackEnabled(false);
                }
                // Force growth across the 32-light mask-word boundary, then shrink.
                auto expanded=lights;
                expanded.resize(289,lights[0]);
                if(!scene.SetLocalLightsV1(expanded)||!r.Render(scene)||r.Diagnostics().localLightCount!=289||
                    r.Diagnostics().localLightAllocations!=(gpuTransform?3u:2u))return 1;
                if(!scene.SetLocalLightsV1(lights)||!r.Render(scene)||r.Diagnostics().localLightAllocations!=(gpuTransform?3u:2u))return 1;
                // Restore canonical state before the original edit checks.
                view(0);
                if(!r.Render(scene))return 1;
            }
            // Edit lights within the SAME scene, then move camera. Every
            // edit must rebuild only the local light resources.
            auto updated=lights;updated[0].position[0]+=.25f;
            if(!scene.SetLocalLightsV1(updated))return 1;
            r.SetVerificationReadbackEnabled(true);
            if(!r.Render(scene)||!r.LastVerificationFramePixels(pixels)||pixels==previous||
                r.Diagnostics().localLightGridBuilds!=unsigned(mode==2))return 1;
            std::ofstream moved(dir/(std::string(name)+"_edit_"+std::to_string(mode)+".rgba"),std::ios::binary);
            moved.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());moved.close();
            if(!moved)return 1;
            view(.15f);
            if(!r.Render(scene)||r.Diagnostics().localLightGridBuilds!=unsigned(mode==2))return 1;
            if(!scene.SetLocalLightsV1({})||!r.Render(scene)||r.Diagnostics().localLightCount)return 1;
        }
    }
    return 0;
}
