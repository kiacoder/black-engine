// BEP009: same-renderer material descriptor A/B/B/A benchmark.
#include "renderer.h"
#include "black_mesh_shadow_source_ranges.h"
#include "black_mesh_native_cluster_raster.h"
#include "scene.h"
#include "rhi_test_common.h"
#include <algorithm>
#include <chrono>
#include <thread>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <limits>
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
static int NativeOrbitalAcceptance(bool vk){
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"NativeOrbitalAcceptance");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=161,h=91;
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,{RendererProfileV1::NativeHorizonV1,true,true})){
        std::cerr<<r.LastError();return 1;
    }
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();atmosphere.enabled=true;
    const auto earth=atmosphere.settings;
    auto& s=atmosphere.settings;
    s.rayleighScatteringPerMeter={0,0,0};s.mieScatteringPerMeter={0,0,0};s.mieExtinctionPerMeter={0,0,0};
    s.ozoneAbsorptionPerMeter={0,0,0};s.groundAlbedo={.2f,.4f,.6f};
    auto lighting=scene.LightingV1();lighting.sun.directional.directionToLight={0,1,0};
    lighting.sun.directional.color={1,1,1};lighting.sun.directional.illuminanceLux=1;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(lighting))return 1;
    r.SetProjection(math::PerspectiveFovRH(.3f,float(w)/h,1.f,100000.f));
    using horizon::Float3;
    constexpr double pi=3.14159265358979323846;
    const auto half=[](const std::vector<std::uint8_t>& v,std::size_t i){
        unsigned b=unsigned(v[i])|(unsigned(v[i+1])<<8),e=(b>>10)&31,m=b&1023;
        double value=e==31?std::numeric_limits<double>::infinity():
            e?std::ldexp(1.+double(m)/1024,int(e)-15):std::ldexp(double(m),-24);
        return b&32768?-value:value;
    };
    const auto capture=[&](float altitude,const Float3& ray,std::vector<std::uint8_t>& img,Float3& center){
        r.SetView(math::LookAtRH({0,altitude,0},{ray[0]*10000.f,altitude+ray[1]*10000.f,ray[2]*10000.f},{0,0,1}));
        if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(img)||img.size()!=w*h*8u){
            std::cerr<<"PRATM orbit render: "<<r.LastError()<<"\n";return false;
        }
        const auto d=r.Diagnostics();
        if(!d.atmosphereEnabled||std::abs(d.atmosphereSkyAltitudeMeters-altitude)>1.f){
            std::cerr<<"PRATM wrong sky altitude "<<d.atmosphereSkyAltitudeMeters<<" expected "<<altitude<<"\n";return false;}
        for(std::size_t i=0;i<img.size();i+=8)for(unsigned c=0;c<3;++c)
            if(!std::isfinite(half(img,i+c*2))||half(img,i+c*2)<0)return false;
        const auto i=(std::size_t(h/2)*w+w/2)*8;
        for(unsigned c=0;c<3;++c)center[c]=float(half(img,i+c*2));
        return true;
    };
    std::vector<std::uint8_t> img,repeat;
    Float3 center{},other{};
    const auto report=[&](const char* name,const Float3& rgb){
        std::cout<<"PRATM orbit "<<name<<" rgb="<<rgb[0]<<","<<rgb[1]<<","<<rgb[2]<<"\n";
    };
    unsigned checks=0;
    for(float altitude:{300000.f,500000.f}){
        if(!capture(altitude,{0,-1,0},img,center))return 1;
        report("transparent_nadir",center);
        for(unsigned c=0;c<3;++c)if(std::abs(center[c]-s.groundAlbedo[c]/pi)>.0005)return 1;
        auto builds=r.Diagnostics().atmosphereSkyViewBuilds;
        if(!capture(altitude,{0,-1,0},repeat,other)||repeat!=img||r.Diagnostics().atmosphereSkyViewBuilds!=builds)return 1;
        if(!capture(altitude,{1,0,0},repeat,other)||other!=Float3{0,0,0}||
            r.Diagnostics().atmosphereSkyViewBuilds!=builds)return 1;
        checks+=3;
    }
    lighting.sun.directional.illuminanceLux=.0001f;
    if(!scene.SetLightingV1(lighting)||!capture(300000.f,{0,1,0},img,center))return 1;
    const double sr=std::sin(.5*lighting.sun.angularDiameterRadians);
    const double disk=lighting.sun.directional.illuminanceLux/(pi*sr*sr);
    report("vacuum_sun_disk",center);
    for(float c:center)if(std::abs(c-disk)>.002*disk)return 1;
    lighting.sun.directional.directionToLight={0,-1,0};
    if(!scene.SetLightingV1(lighting)||!capture(300000.f,{0,-1,0},img,center)||center!=Float3{0,0,0})return 1;
    checks+=2;
    atmosphere.settings=earth;
    lighting.sun.directional.directionToLight={0,1,0};lighting.sun.directional.illuminanceLux=1;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(lighting))return 1;
    constexpr float altitude=300000.f;
    const double radius=double(earth.planetRadiusMeters)+altitude;
    for(float height:{10000.f,30000.f,60000.f}){
        const double sine=(earth.planetRadiusMeters+double(height))/radius;
        const Float3 ray{float(sine),float(-std::sqrt(1-sine*sine)),0};
        if(!capture(altitude,ray,img,center))return 1;
        report("earth_limb",center);
        Float3 t{},l{};
        if(!horizon::EvaluateAerialPerspectiveSegmentV1(earth,{0,float(radius),0},ray,2.e7f,{0,1,0},128,t,l))return 1;
        for(unsigned c=0;c<3;++c)if(center[c]<=0||center[c]<.8f*l[c]||center[c]>.5f)return 1;
        std::cout<<"PRATM single_scatter="<<l[0]<<","<<l[1]<<","<<l[2]<<"\n";
        ++checks;
    }
    if(!capture(altitude,{1,0,0},img,center)||center!=Float3{0,0,0})return 1;
    ++checks;
    std::cout<<"PRATM orbital checks="<<checks<<" PASS\n";
    return 0;
}
static int NativeJointSkyAcceptance(bool vk,bool benchmark=false){
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"NativeJointSkyAcceptance");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=161,h=91;
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,{RendererProfileV1::NativeHorizonV1,true,true}))return 1;
    if(!r.SetAtmosphericAerialPerspectiveV1(true)||!r.SetAtmosphericJointSkyV1(true))return 1;
    r.SetProjection(math::PerspectiveFovRH(.12f,float(w)/h,1.f,100000.f));
    Scene scene;auto atm=scene.AtmosphereV1();atm.enabled=true;const auto earth=atm.settings;
    auto& s=atm.settings;
    s.rayleighScatteringPerMeter={0,0,0};s.mieScatteringPerMeter={0,0,0};
    s.mieExtinctionPerMeter={0,0,0};s.mieScaleHeightMeters=1.e8f;
    s.ozoneAbsorptionPerMeter={0,0,0};s.groundAlbedo={0,0,0};
    auto light=scene.LightingV1();light.sun.directional.directionToLight={0,1,0};
    light.sun.directional.color={1,1,1};light.sun.directional.illuminanceLux=.0001f;
    if(!scene.SetAtmosphereV1(atm)||!scene.SetLightingV1(light))return 1;
    const auto registry=horizon::MakeBuiltinWeatherRegistryV1();
    horizon::WeatherEnvironmentV1 weather{};
    horizon::FogLayerV1 fog{};fog.id="sky_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.0003f,0,0,100,1100};
    const auto half=[](const std::vector<std::uint8_t>& v,std::size_t i){
        unsigned b=unsigned(v[i])|(unsigned(v[i+1])<<8),e=(b>>10)&31,m=b&1023;
        double x=e==31?std::numeric_limits<double>::infinity():
            e?std::ldexp(1.+double(m)/1024,int(e)-15):std::ldexp(double(m),-24);
        return b&32768?-x:x;
    };
    const std::size_t center=(std::size_t(h/2)*w+w/2)*8;
    const auto capture=[&](bool joint,std::vector<std::uint8_t>& image,bool expected){
        if(!r.SetAtmosphericJointSkyV1(joint)||!r.Render(scene)||!r.LastVerificationLinearHdrV1(image)||image.size()!=w*h*8){
            std::cerr<<"PRJOINTSKY "<<r.LastError()<<"\n";return false;}
        if(r.Diagnostics().atmosphereJointSkyActive!=expected)return false;
        for(std::size_t i=0;i<image.size();i+=8)for(unsigned c=0;c<3;++c)
            if(!std::isfinite(half(image,i+2*c))||half(image,i+2*c)<0)return false;
        return true;
    };
    const auto compare=[&](const std::vector<std::uint8_t>& image,const double expected[3],const char* name,double tolerance){
        double maxError=0;
        for(unsigned c=0;c<3;++c)maxError=(std::max)(maxError,std::abs(half(image,center+2*c)-expected[c]));
        std::cout<<"PRJOINTSKY "<<name<<" max_abs="<<maxError<<" center="<<half(image,center)<<","<<half(image,center+2)<<","<<half(image,center+4)<<"\n";
        return maxError<=tolerance;
    };
    r.SetView(math::LookAtRH({0,100,0},{0,10000,0},{0,0,1}));
    std::vector<std::uint8_t> plain,actual,repeat;
    if(!capture(false,plain,false)||!capture(true,actual,false)||plain!=actual)return 1;
    unsigned checks=1;
    constexpr double pi=3.14159265358979323846;
    const double sr=std::sin(.5*light.sun.angularDiameterRadians);
    const double disk=light.sun.directional.illuminanceLux/(pi*sr*sr);
    const double thickness=double(s.atmosphereRadiusMeters)-s.planetRadiusMeters-100;
    s.mieExtinctionPerMeter={.000001f,.000002f,.000003f};
    weather.fogLayers={fog};
    if(!scene.SetAtmosphereV1(atm)||!scene.SetWeatherV1(weather,registry)||!capture(true,actual,true))return 1;
    double expected[3]{};
    for(unsigned c=0;c<3;++c)expected[c]=disk*std::exp(-double(s.mieExtinctionPerMeter[c])*thickness-.3);
    if(!compare(actual,expected,"spectral_sun_disk",.002)||!capture(true,repeat,true)||repeat!=actual)return 1;
    checks+=2;
    auto box=fog;box.id="sky_box";box.parameters={.0002f,0,0,0,10000};
    box.placement.bounded=true;box.placement.originMeters={0,2100,0};
    box.placement.localMinMeters={-10,-20,-10};box.placement.localMaxMeters={10,20,10};
    weather.fogLayers={fog,box};
    if(!scene.SetWeatherV1(weather,registry)||!capture(true,actual,true))return 1;
    for(auto& x:expected)x*=std::exp(-.0002*40);
    if(!compare(actual,expected,"thin_bounded_fog",.002))return 1;
    ++checks;
    // Real surface boundary, no imaginary fog behind the solid planet.
    s.mieExtinctionPerMeter={0,0,0};s.groundAlbedo={.2f,.4f,.6f};
    light.sun.directional.illuminanceLux=1;
    fog.parameters={.0001f,0,0,0,10000};weather.fogLayers={fog};
    r.SetView(math::LookAtRH({0,7000,0},{0,0,0},{0,0,1}));
    if(!scene.SetAtmosphereV1(atm)||!scene.SetLightingV1(light)||!scene.SetWeatherV1(weather,registry)||!capture(true,actual,true))return 1;
    for(unsigned c=0;c<3;++c)expected[c]=s.groundAlbedo[c]/pi*std::exp(-.7);
    if(!compare(actual,expected,"ground_termination",.001))return 1;
    ++checks;
    // Purely absorbing cloud shell and atmosphere, with a visible Sun disk.
    s.groundAlbedo={0,0,0};light.sun.directional.illuminanceLux=.0001f;
    r.SetView(math::LookAtRH({0,100,0},{0,10000,0},{0,0,1}));
    horizon::CloudLayerV1 cloud{};cloud.id="sky_planet";cloud.enabled=true;
    cloud.densityId=std::string(horizon::kCloudPlanetaryV1);
    const float R=s.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,1.f,12000,.85f,.0005f};
    cloud.lightingId=std::string(horizon::kCloudConstantLightV1);cloud.lightingParameters={0,0,0};
    cloud.placement.originMeters={0,-R,0};
    weather.fogLayers.clear();weather.cloudLayers={cloud};
    if(!scene.SetAtmosphereV1(atm)||!scene.SetLightingV1(light)||!scene.SetWeatherV1(weather,registry)||
        !capture(true,plain,true)||!r.Diagnostics().atmosphereAerialPlanetaryActive)return 1;
    if(half(plain,center)<=0||half(plain,center)>=disk)return 1;
    s.mieExtinctionPerMeter={.000001f,.000002f,.000003f};
    if(!scene.SetAtmosphereV1(atm)||!capture(true,actual,true))return 1;
    for(unsigned c=0;c<3;++c)expected[c]=half(plain,center+2*c)*std::exp(-double(s.mieExtinctionPerMeter[c])*thickness);
    if(!compare(actual,expected,"cloud_shell_spectral",.002)||!capture(true,repeat,true)||repeat!=actual)return 1;
    checks+=2;
    // Empty support and disabled feature must preserve the ordinary LUT.
    weather.cloudLayers[0].densityParameters[3]=0;
    if(!scene.SetWeatherV1(weather,registry)||!capture(false,plain,false)||!capture(true,actual,true)||plain!=actual)return 1;
    ++checks;
    // Exterior view explicitly rejected, then recover.
    r.SetView(math::LookAtRH({0,300000,0},{0,310000,0},{0,0,1}));
    if(r.Render(scene)||r.LastError().find("interior atmosphere camera")==std::string::npos)return 1;
    r.SetView(math::LookAtRH({0,100,0},{0,10000,0},{0,0,1}));
    if(!scene.SetWeatherV1({},registry)||!capture(true,actual,false))return 1;
    ++checks;
    std::cout<<"PRJOINTSKY checks="<<checks<<" PASS\n";
    // Exact history must never survive a changed physical/view key.
    unsigned historyChecks=0;
    cloud.densityParameters[3]=.65f;
    cloud.placement.windMetersPerSecond={18,0,6};
    weather.cloudLayers={cloud};weather.fogLayers={fog};
    if(!scene.SetWeatherV1(weather,registry))return 1;
    const auto verifyHistory=[&](){
        if(!r.SetAtmosphericJointSkyHistoryV1(false)||!capture(true,plain,true)||
           !r.SetAtmosphericJointSkyHistoryV1(true)||!capture(true,actual,true)||
           r.Diagnostics().atmosphereJointSkyHistoryHit||actual!=plain||
           !capture(true,repeat,true)||!r.Diagnostics().atmosphereJointSkyHistoryHit||repeat!=plain)return false;
        historyChecks+=2;
        return true;
    };
    if(!verifyHistory())return 1;
    const auto changed=[&](){
        if(!capture(true,actual,true)||r.Diagnostics().atmosphereJointSkyHistoryHit||
           !capture(true,repeat,true)||!r.Diagnostics().atmosphereJointSkyHistoryHit||repeat!=actual)return false;
        const auto cached=repeat;
        if(!r.SetAtmosphericJointSkyHistoryV1(false)||!capture(true,plain,true)||plain!=cached||
           !r.SetAtmosphericJointSkyHistoryV1(true)||!capture(true,repeat,true)||
           r.Diagnostics().atmosphereJointSkyHistoryHit||repeat!=plain||
           !capture(true,repeat,true)||!r.Diagnostics().atmosphereJointSkyHistoryHit||repeat!=plain)return false;
        historyChecks+=4;return true;
    };
    if(!r.SetWeatherTimeSecondsV1(1.f)||!changed())return 1;
    fog.parameters[0]*=2;weather.fogLayers={fog};
    if(!scene.SetWeatherV1(weather,registry)||!changed())return 1;
    light.sun.directional.illuminanceLux*=2;
    if(!scene.SetLightingV1(light)||!changed())return 1;
    r.SetView(math::LookAtRH({0,110,0},{0,10000,0},{0,0,1}));
    if(!changed())return 1;
    r.SetProjection(math::PerspectiveFovRH(.13f,float(w)/h,1.f,100000.f));
    if(!changed())return 1;
    weather.cloudLayers.clear();
    if(!scene.SetWeatherV1(weather,registry)||!changed())return 1;
    if(!r.SetAtmosphericJointSkyHistoryV1(false))return 1;
    std::cout<<"PRJOINTSKY history exact_checks="<<historyChecks<<" PASS\n";
    if(!benchmark)return 0;
    r.SetVerificationReadbackEnabled(false);
    if(!r.Resize(1920,1080))return 1;
    r.SetProjection(math::PerspectiveFovRH(.85f,1920.f/1080.f,1.f,100000.f));
    atm.settings=earth;light.sun.directional.directionToLight={0,.8f,.6f};
    light.sun.directional.illuminanceLux=9;
    if(!scene.SetAtmosphereV1(atm)||!scene.SetLightingV1(light))return 1;
    r.SetView(math::LookAtRH({0,7000,0},{0,0,8000},{0,1,0}));
    fog.parameters={.00012f,.001f,0,0,100000};weather.fogLayers={fog};
    cloud.densityParameters[3]=.65f;
    cloud.lightingId=std::string(horizon::kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    for(unsigned track=0;track<2;++track){
        weather.cloudLayers.clear();if(track)weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return 1;
        for(unsigned run=0;run<5;++run){
            const bool history=run==4;
            const bool joint=run==1||run==2||history;
            if(!r.SetAtmosphericJointSkyV1(joint)||!r.SetAtmosphericJointSkyHistoryV1(history))return 1;
            struct Sample{std::uint64_t serial;double gpu=-1,weather=-1;};
            std::vector<Sample> samples;
            constexpr unsigned warm=4,measure=8,drain=6;
            for(unsigned i=0;i<warm+measure+drain;++i){
                if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
                const auto d=r.Diagnostics();
                if(d.atmosphereJointSkyActive!=joint||(i>=warm&&d.atmosphereJointSkyHistoryHit!=history))return 1;
                if(i>=warm&&i<warm+measure)samples.push_back({d.lastSubmittedSerial});
                for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& q:samples){
                    const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=q.serial)continue;
                    if(t.scope==rhi::GpuTimestampScope::Frame)q.gpu=t.durationNanoseconds/1.e6;
                    if(t.scope==rhi::GpuTimestampScope::Weather)q.weather=t.durationNanoseconds/1.e6;
                }
            }
            std::vector<double> gpu,weatherMs;
            for(const auto& q:samples){
                // A history hit omits the weather pass and its timestamp.
                if(q.gpu<=0||(!history&&(q.weather<=0||q.weather>q.gpu))||
                    (history&&q.weather>=0))return 1;
                gpu.push_back(q.gpu);if(!history)weatherMs.push_back(q.weather);
            }
            std::cout<<"PRJOINTSKY TIMING track="<<track<<" run="<<run<<" joint="<<joint<<" samples="<<samples.size()
                <<" history="<<history<<" frame_p50="<<p50(gpu);
            if(history)std::cout<<" weather_pass=skipped";
            else std::cout<<" weather_p50="<<p50(weatherMs)<<" weather_max="<<*std::max_element(weatherMs.begin(),weatherMs.end());
            std::cout<<"\n";
        }
    }
    return 0;
}
static int NativeJointSolarAcceptance(bool vk,bool benchmark=false,bool ringTest=false,unsigned replay=0){
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"NativeJointSolarAcceptance");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    const unsigned w=benchmark?1920:161,h=benchmark?1080:91;
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,{RendererProfileV1::NativeHorizonV1,true,replay!=2}))return 1;
    if(vk&&std::getenv("BLACK_JOINT_REPLAY_ADAPTER_LOG")){
        const auto info=r.Diagnostics();
        const int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,info.adapterName.data(),
            static_cast<int>(info.adapterName.size()),nullptr,0,nullptr,nullptr);
        if(bytes<=0)return 1;
        std::string adapter(static_cast<std::size_t>(bytes),char(0));
        if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,info.adapterName.data(),
            static_cast<int>(info.adapterName.size()),adapter.data(),bytes,nullptr,nullptr)!=bytes)return 1;
        std::cout<<"PRREPLAY_ADAPTER "<<adapter<<" backend="<<info.backendName<<"\n";
    }
    const char* presentMode=std::getenv("BLACK_JOINT_REPLAY_PRESENT_MODE");
    const std::string presentModeName=presentMode?presentMode:"normal";
    const bool toneOffscreen=presentModeName=="tone-offscreen";
    const bool splitPresent=presentModeName=="split-present";
    const bool firstPresent=presentModeName=="first-present";
    const bool periodicPresent=presentModeName=="periodic-present";
    const bool maskPresent=presentModeName=="mask-present";
    const char* maskEnv=std::getenv("BLACK_JOINT_REPLAY_PRESENT_MASK");
    const std::string presentMask=maskEnv?maskEnv:"";
    if(maskPresent?(presentMask.size()!=36||presentMask.find_first_not_of("01")!=std::string::npos):maskEnv!=nullptr)return 1;
    const bool scheduledPresent=firstPresent||periodicPresent||maskPresent;
    const bool tonePresent=presentModeName=="tone-present"||splitPresent;
    const bool offscreenReplay=presentModeName=="offscreen"||toneOffscreen;
    const bool hdrOnlyReplay=presentModeName=="hdr-only"||tonePresent||scheduledPresent;
    if(presentModeName!="normal"&&(!vk||(replay!=1&&replay!=11)||(!offscreenReplay&&!hdrOnlyReplay)))return 1;
    if(toneOffscreen||tonePresent||scheduledPresent){
        if(!r.SetReplayToneTargetV1(true,tonePresent,splitPresent))return 1;
    }else if(offscreenReplay&&!r.SetOffscreenReplayV1(true))return 1;
    if(!r.SetAtmosphericAerialPerspectiveV1(true)||!r.SetAtmosphericJointSkyV1(true))return 1;
    r.SetProjection(math::PerspectiveFovRH(.85f,float(w)/h,1.f,100000.f));
    Scene scene;auto atm=scene.AtmosphereV1();atm.enabled=true;
    auto light=scene.LightingV1();light.sun.enabled=true;light.sun.directional.directionToLight={0,.8f,.6f};
    light.sun.directional.illuminanceLux=9;
    if(!scene.SetAtmosphereV1(atm)||!scene.SetLightingV1(light))return 1;
    const auto registry=horizon::MakeBuiltinWeatherRegistryV1();
    horizon::WeatherEnvironmentV1 weather{};
    horizon::FogLayerV1 fog{};fog.id="joint_solar_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0,0,100000};weather.fogLayers={fog};
    horizon::CloudLayerV1 cloud{};cloud.id="joint_solar_cloud";cloud.enabled=true;
    cloud.densityId=std::string(horizon::kCloudPlanetaryV1);
    const float R=atm.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(horizon::kCloudBroadLightV1);cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};cloud.placement.windMetersPerSecond={18,0,6};
    const auto half=[](const std::vector<std::uint8_t>& v,std::size_t i){
        unsigned b=unsigned(v[i])|(unsigned(v[i+1])<<8),e=(b>>10)&31,m=b&1023;
        double x=e==31?std::numeric_limits<double>::infinity():e?std::ldexp(1.+double(m)/1024,int(e)-15):std::ldexp(double(m),-24);
        return b&32768?-x:x;
    };
    const auto hdrEquivalent=[&](const std::vector<std::uint8_t>& a,const std::vector<std::uint8_t>& b){
        if(a.size()!=b.size())return false;
        if(!vk)return a==b;
        double maxAbs=0;
        for(std::size_t i=0;i<a.size();i+=8)for(unsigned c=0;c<3;++c){
            const double x=half(a,i+2*c),y=half(b,i+2*c);
            if(!std::isfinite(x)||!std::isfinite(y))return false;
            maxAbs=(std::max)(maxAbs,std::abs(x-y));
        }
        return maxAbs<=.0005; // one-FP16-ULP Vulkan replay variance, not a quality approximation
    };
    const auto pose=[&](unsigned i){
        const float x=3.f*i,z=-2.f*i;
        r.SetView(math::LookAtRH({x,7000,z},{x+float(i)*10,0,z+8000},{0,1,0}));
        return r.SetWeatherTimeSecondsV1(.1f*i);
    };
    unsigned scheduledCapture=0,scheduledPresented=0;
    bool thisPresented=false;
    const auto capture=[&](bool cached,std::vector<std::uint8_t>& out){
        if(scheduledPresent){
            if(scheduledCapture>=36)return false;
            thisPresented=maskPresent?presentMask[scheduledCapture]=='1':
                firstPresent?scheduledCapture==0:scheduledCapture%4==0;
            if(!r.SetReplayToneTargetV1(true,thisPresented))return false;
            ++scheduledCapture;
            scheduledPresented+=thisPresented;
        }
        r.SetWeatherPlanetarySolarCacheV1(cached);
        if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(out)||out.size()!=std::size_t(w)*h*8){
            std::cerr<<"PRJOINTSOLAR render "<<r.LastError()<<"\n";return false;}
        if(offscreenReplay||hdrOnlyReplay){
            std::vector<std::uint8_t> swap;
            if(r.LastVerificationFramePixels(swap))return false;
        }
        const auto d=r.Diagnostics();
        if(!d.atmosphereAerialPlanetaryActive||d.weatherPlanetarySolarCacheActive!=cached){
            std::cerr<<"PRJOINTSOLAR active="<<d.weatherPlanetarySolarCacheActive<<" expected="<<cached<<"\n";return false;}
        return true;
    };
    if(replay==10){
        // Exercise both exact termination and the conservative selection boundaries.
        r.SetWeatherPlanetarySolarRingV1(true);
        unsigned total=0,exact=0,selected=0;
        for(float extinction:{.0005f,.119f,.12f}){
            cloud.densityParameters[6]=extinction;
            for(float coverage:{.25f,.649f,.65f,1.f}){
                cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
                if(!scene.SetWeatherV1(weather,registry)||!pose(0))return 1;
                std::vector<std::uint8_t> ref,out;
                r.SetWeatherJointOpaqueSolarV1(false);
                if(!capture(true,ref)||r.Diagnostics().weatherJointOpaqueSolarActive)return 1;
                r.SetWeatherJointOpaqueSolarV1(true);
                if(!capture(true,out))return 1;
                const bool active=vk&&extinction>=.12f&&coverage>=.65f;
                if(r.Diagnostics().weatherJointOpaqueSolarActive!=active)return 1;
                selected+=active;exact+=ref==out;++total;
                if(ref!=out){
                    std::cerr<<"PROPAQUE mismatch extinction="<<extinction<<" coverage="<<coverage<<" active="<<active<<"\n";return 1;
                }
            }
        }
        r.SetWeatherJointOpaqueSolarV1(false);
        std::vector<std::uint8_t> out;
        if(!capture(true,out)||r.Diagnostics().weatherJointOpaqueSolarActive)return 1;
        std::cout<<"PROPAQUE exact="<<exact<<"/"<<total<<" selected="<<selected<<" toggle PASS\n";
        return selected==(vk?2u:0u)?0:1;
    }
    if(replay==9){
        r.SetWeatherPlanetarySolarRingV1(false);
        r.SetWeatherJointSparseSolarV1(false);
        r.SetWeatherJointCoherentSolarV1(false);
        r.SetWeatherJointGradientSolarV1(true);
        r.SetWeatherPlanetaryIncrementalEmptyV1(true);
        cloud.densityParameters[3]=.25f;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return 1;
        r.SetWeatherJointEmptySolarV1(true);
        r.SetWeatherPlanetarySolarCacheV1(true);
        r.SetVerificationReadbackEnabled(false);
        unsigned warm=0;
        if(vk){
            const auto warmStart=std::chrono::steady_clock::now();
            for(;warm<96;++warm){
                if(!pose(warm)||!r.Render(scene))return 1;
                if(r.Diagnostics().weatherPlanetaryEmptyReady>=64)break;
            }
            const auto warmDiag=r.Diagnostics();
            const double warmMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-warmStart).count();
            if(warmDiag.weatherPlanetaryEmptyReady<64||warmDiag.weatherPlanetaryEmptyCellsBuilt<64||
               !warmDiag.weatherJointEmptySolarActive||!warmDiag.weatherPlanetaryGradientActive)return 1;
            std::cout<<"PRJOINTEMPTY prewarm frames="<<warm+1<<" ready="<<warmDiag.weatherPlanetaryEmptyReady
                     <<" cells="<<warmDiag.weatherPlanetaryEmptyCellsBuilt<<" builds="<<warmDiag.weatherPlanetaryEmptyBuilds
                     <<" wall_ms="<<warmMs<<" last_cell_ms="<<warmDiag.weatherPlanetaryEmptyBuildNs/1.e6<<"\n";
        }
        r.SetVerificationReadbackEnabled(true);
        unsigned exact=0,total=0,selected=0;
        for(float coverage:{.15f,.199f,.20f,.25f,.301f,.45f,1.f}){
            cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return 1;
            std::vector<std::uint8_t> refs[3],out;
            r.SetWeatherJointEmptySolarV1(false);
            r.SetWeatherJointGradientSolarV1(true);
            for(unsigned j=0;j<3;++j){
                if(!pose(j*3)||!capture(true,refs[j])||r.Diagnostics().weatherJointEmptySolarActive){std::cerr<<"PRJOINTEMPTY baseline state coverage="<<coverage<<" pose="<<j*3<<" active="<<r.Diagnostics().weatherJointEmptySolarActive<<"\\n";return 1;}
            }
            r.SetWeatherJointEmptySolarV1(true);
            for(unsigned j=0;j<3;++j){
                if(!pose(j*3)||!capture(true,out))return 1;
                const auto d=r.Diagnostics();
                const bool shouldEmpty=vk&&coverage>=.20f&&coverage<=.30f;
                const bool shouldGradient=vk&&(coverage<=.30f||coverage>=1.0f)&&!shouldEmpty;
                if(d.weatherJointEmptySolarActive!=shouldEmpty||d.weatherJointGradientSolarActive!=shouldGradient||
                   d.weatherPlanetaryGradientActive!=(vk&&(coverage<=.30f||coverage>=1.0f))||
                   (shouldEmpty&&d.weatherPlanetaryEmptyReady<64)||d.weatherJointSparseSolarActive||d.weatherJointCoherentSolarActive){
                    std::cerr<<"PRJOINTEMPTY state coverage="<<coverage<<" pose="<<j*3<<" empty="<<d.weatherJointEmptySolarActive<<" gradient="<<d.weatherJointGradientSolarActive<<" atlas="<<d.weatherPlanetaryGradientActive<<" ready="<<d.weatherPlanetaryEmptyReady<<" expected_empty="<<shouldEmpty<<" expected_gradient="<<shouldGradient<<"\\n";return 1;
                }
                const bool same=out==refs[j];
                selected+=d.weatherJointEmptySolarActive;exact+=same;++total;
                std::size_t diff=0;double maxAbs=0,sumAbs=0,sumReference=0;
                for(std::size_t k=0;k<out.size();k+=8)for(unsigned c=0;c<3;++c){
                    const double a=half(refs[j],k+2*c),b=half(out,k+2*c),e=std::abs(a-b);
                    if(!std::isfinite(a)||!std::isfinite(b)||!std::isfinite(e))return 1;
                    diff+=e!=0;maxAbs=(std::max)(maxAbs,e);sumAbs+=e;sumReference+=std::abs(a);
                }
                const double relativeL1=sumAbs/(std::max)(sumReference,1.e-9);
                if((shouldEmpty||shouldGradient||!vk)&&!hdrEquivalent(out,refs[j])){std::cerr<<"PRJOINTEMPTY quality coverage="<<coverage<<" pose="<<j*3<<" diff="<<diff<<" max="<<maxAbs<<" relativeL1="<<relativeL1<<"\\n";return 1;}
                if(vk&&!shouldEmpty&&!shouldGradient&&maxAbs>.0005){std::cerr<<"PRJOINTEMPTY fallback quality coverage="<<coverage<<" pose="<<j*3<<" diff="<<diff<<" max="<<maxAbs<<" relativeL1="<<relativeL1<<"\\n";return 1;}
                std::cout<<"PRJOINTEMPTY coverage="<<coverage<<" pose="<<j*3<<" active="<<shouldEmpty
                         <<" exact="<<same<<" diff="<<diff<<" max="<<maxAbs<<" relativeL1="<<relativeL1<<"\n";
            }
        }
        std::cout<<"PRJOINTEMPTY exact="<<exact<<"/"<<total<<" selected="<<selected<<"\n";
        if(selected!=(vk?6u:0u)||(!vk&&exact!=total))return 1;
        cloud.densityParameters[3]=.25f;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry)||!pose(0))return 1;
        std::vector<std::uint8_t> ref,out;
        r.SetWeatherJointEmptySolarV1(false);
        if(!capture(true,ref)||r.Diagnostics().weatherJointEmptySolarActive)return 1;
        r.SetWeatherJointEmptySolarV1(true);
        if(!capture(true,out)||!hdrEquivalent(out,ref)||r.Diagnostics().weatherJointEmptySolarActive!=vk)return 1;
        r.SetWeatherJointEmptySolarV1(false);
        if(!capture(true,out)||!hdrEquivalent(out,ref)||r.Diagnostics().weatherJointEmptySolarActive)return 1;
        light.sun.directional.directionToLight={0,.1f,.9949874f};
        if(!scene.SetLightingV1(light))return 1;
        r.SetWeatherJointEmptySolarV1(true);
        if(!capture(false,ref)||r.Diagnostics().weatherJointEmptySolarActive)return 1;
        r.SetWeatherPlanetarySolarCacheV1(true);
        if(!r.Render(scene)||r.Diagnostics().weatherPlanetarySolarCacheActive||r.Diagnostics().weatherJointEmptySolarActive||
           !r.LastVerificationLinearHdrV1(out)||!hdrEquivalent(out,ref))return 1;
        std::cout<<"PRJOINTEMPTY toggle and low-Sun fallback PASS\n";
        if(!benchmark||!vk)return 0;
        light.sun.directional.directionToLight={0,.8f,.6f};
        if(!scene.SetLightingV1(light))return 1;
        r.SetVerificationReadbackEnabled(false);
        for(float coverage:{.25f}){
            cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return 1;
            for(unsigned run=0;run<6;++run){
                const bool empty=run==1||run==2||run==5;
                r.SetWeatherJointGradientSolarV1(true);
                r.SetWeatherJointEmptySolarV1(empty);
                struct Sample{std::uint64_t serial;double gpu=-1,weather=-1;};
                std::vector<Sample> samples;
                for(unsigned i=0;i<22;++i){
                    if(!pose(i)||!r.Render(scene))return 1;
                    const auto d=r.Diagnostics();
                    if(!d.weatherPlanetarySolarCacheActive||d.weatherJointEmptySolarActive!=empty||
                       !d.weatherPlanetaryGradientActive||(empty&&d.weatherPlanetaryEmptyReady<64)||
                       d.atmosphereJointSkyHistoryHit)return 1;
                    if(i>=4&&i<16)samples.push_back({d.lastSubmittedSerial});
                    for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& q:samples){
                        const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=q.serial)continue;
                        if(t.scope==rhi::GpuTimestampScope::Frame)q.gpu=t.durationNanoseconds/1.e6;
                        if(t.scope==rhi::GpuTimestampScope::Weather)q.weather=t.durationNanoseconds/1.e6;
                    }
                }
                std::vector<double> frame,weatherMs;
                for(const auto& q:samples){if(q.gpu<=0||q.weather<=0||q.weather>q.gpu)return 1;frame.push_back(q.gpu);weatherMs.push_back(q.weather);}
                std::cout<<"PRJOINTEMPTY timing coverage="<<coverage<<" run="<<run<<" empty="<<empty
                         <<" samples="<<samples.size()<<" frame_p50="<<p50(frame)<<" weather_p50="<<p50(weatherMs)<<"\n";
            }
        }
        return 0;
    }
    if(replay==8){
        r.SetWeatherPlanetarySolarRingV1(true);
        r.SetWeatherJointSparseSolarV1(false);
        r.SetWeatherJointCoherentSolarV1(false);
        unsigned exact=0,total=0,selected=0,selectedExact=0;
        for(float coverage:{.15f,.25f,.65f,1.f}){
            cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return 1;
            std::vector<std::uint8_t> refs[3],out;
            r.SetWeatherJointGradientSolarV1(false);
            for(unsigned j=0;j<3;++j)
                if(!pose(j*3)||!capture(true,refs[j])||r.Diagnostics().weatherJointGradientSolarActive||
                   r.Diagnostics().weatherPlanetaryGradientActive)return 1;
            r.SetWeatherJointGradientSolarV1(true);
            for(unsigned j=0;j<3;++j){
                if(!pose(j*3)||!capture(true,out))return 1;
                const auto d=r.Diagnostics();
                const bool shouldSelect=vk&&(coverage<=.30f||coverage>=1.0f);
                if(d.weatherJointGradientSolarActive!=shouldSelect||d.weatherPlanetaryGradientActive!=shouldSelect||
                   d.weatherJointSparseSolarActive||d.weatherJointCoherentSolarActive){
                    std::cerr<<"PRGRADIENT state coverage="<<coverage<<" pose="<<j*3<<" selected="<<d.weatherJointGradientSolarActive<<" atlas="<<d.weatherPlanetaryGradientActive<<" builds="<<d.weatherPlanetaryGradientBuilds<<" expected="<<shouldSelect<<"\\n";return 1;
                }
                const bool same=out==refs[j];
                selected+=d.weatherJointGradientSolarActive;exact+=same;
                selectedExact+=d.weatherJointGradientSolarActive&&same;++total;
                std::size_t diff=0;double maxAbs=0,sumAbs=0,sumReference=0;
                for(std::size_t k=0;k<out.size();k+=8)for(unsigned c=0;c<3;++c){
                    const double a=half(refs[j],k+2*c),b=half(out,k+2*c),e=std::abs(a-b);
                    if(!std::isfinite(a)||!std::isfinite(b)||!std::isfinite(e))return 1;
                    diff+=e!=0;maxAbs=(std::max)(maxAbs,e);sumAbs+=e;sumReference+=std::abs(a);
                }
                const double relativeL1=sumAbs/(std::max)(sumReference,1.e-9);
                if(!vk&&!same)return 1;
                if(vk&&!hdrEquivalent(out,refs[j])){std::cerr<<"PRGRADIENT quality coverage="<<coverage<<" pose="<<j*3<<" diff="<<diff<<" max="<<maxAbs<<" relativeL1="<<relativeL1<<"\\n";return 1;}
                std::cout<<"PRGRADIENT coverage="<<coverage<<" pose="<<j*3<<" active="<<shouldSelect<<" exact="<<same<<" diff="<<diff<<" max="<<maxAbs<<"\n";
            }
        }
        std::cout<<"PRGRADIENT exact="<<exact<<"/"<<total<<" selected="<<selected<<" selected_exact="<<selectedExact<<"\n";
        if(selected!=(vk?9u:0u)||(!vk&&exact!=total))return 1;
        // Explicit opt-out and low-Sun procedural fallback.
        cloud.densityParameters[3]=.25f;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry)||!pose(0))return 1;
        std::vector<std::uint8_t> ref,out;
        r.SetWeatherJointGradientSolarV1(false);
        if(!capture(true,ref)||r.Diagnostics().weatherJointGradientSolarActive)return 1;
        r.SetWeatherJointGradientSolarV1(true);
        if(!capture(true,out)||out!=ref||r.Diagnostics().weatherJointGradientSolarActive!=vk)return 1;
        r.SetWeatherJointGradientSolarV1(false);
        if(!capture(true,out)||out!=ref||r.Diagnostics().weatherJointGradientSolarActive)return 1;
        light.sun.directional.directionToLight={0,.1f,.9949874f};
        if(!scene.SetLightingV1(light))return 1;
        r.SetWeatherJointGradientSolarV1(true);
        if(!capture(false,ref)||r.Diagnostics().weatherJointGradientSolarActive)return 1;
        r.SetWeatherPlanetarySolarCacheV1(true);
        if(!r.Render(scene)||r.Diagnostics().weatherPlanetarySolarCacheActive||r.Diagnostics().weatherJointGradientSolarActive||
           !r.LastVerificationLinearHdrV1(out)||out!=ref)return 1;
        std::cout<<"PRGRADIENT toggle and low-Sun fallback PASS\n";
        if(!benchmark||!vk)return 0;
        light.sun.directional.directionToLight={0,.8f,.6f};
        if(!scene.SetLightingV1(light))return 1;
        r.SetVerificationReadbackEnabled(false);
        for(float coverage:{.25f,1.f}){
            cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return 1;
            for(unsigned run=0;run<6;++run){
                const bool gradient=run==1||run==2||run==5;
                r.SetWeatherJointSparseSolarV1(false);
                r.SetWeatherJointCoherentSolarV1(false);
                r.SetWeatherJointGradientSolarV1(gradient);
                struct Sample{std::uint64_t serial;double gpu=-1,weather=-1;};
                std::vector<Sample> samples;
                for(unsigned i=0;i<22;++i){
                    if(!pose(i)||!r.Render(scene))return 1;
                    const auto d=r.Diagnostics();
                    if(!d.weatherPlanetarySolarCacheActive||!d.weatherPlanetarySolarRingActive||
                       d.weatherJointGradientSolarActive!=gradient||d.weatherPlanetaryGradientActive!=gradient||
                       d.weatherJointSparseSolarActive||d.weatherJointCoherentSolarActive||
                       d.atmosphereJointSkyHistoryHit)return 1;
                    if(i>=4&&i<16)samples.push_back({d.lastSubmittedSerial});
                    for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& q:samples){
                        const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=q.serial)continue;
                        if(t.scope==rhi::GpuTimestampScope::Frame)q.gpu=t.durationNanoseconds/1.e6;
                        if(t.scope==rhi::GpuTimestampScope::Weather)q.weather=t.durationNanoseconds/1.e6;
                    }
                }
                std::vector<double> frame,weatherMs;
                for(const auto& q:samples){if(q.gpu<=0||q.weather<=0||q.weather>q.gpu)return 1;frame.push_back(q.gpu);weatherMs.push_back(q.weather);}
                std::cout<<"PRGRADIENT timing coverage="<<coverage<<" run="<<run<<" atlas="<<gradient<<" samples="<<samples.size()<<" frame_p50="<<p50(frame)<<" weather_p50="<<p50(weatherMs)<<"\n";
            }
        }
        return 0;
    }
    if(replay==7){
        r.SetWeatherPlanetarySolarRingV1(true);
        r.SetWeatherJointSparseSolarV1(false);
        unsigned exact=0,total=0,selected=0,selectedExact=0;
        for(float coverage:{.15f,.25f,.65f,1.f}){
            cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return 1;
            std::vector<std::uint8_t> refs[3],out;
            r.SetWeatherJointCoherentSolarV1(false);
            for(unsigned j=0;j<3;++j)
                if(!pose(j*3)||!capture(true,refs[j])||r.Diagnostics().weatherJointCoherentSolarActive)return 1;
            r.SetWeatherJointCoherentSolarV1(true);
            for(unsigned j=0;j<3;++j){
                if(!pose(j*3)||!capture(true,out))return 1;
                const bool active=r.Diagnostics().weatherJointCoherentSolarActive;
                const bool shouldSelect=vk&&coverage>=1.0f;
                if(active!=shouldSelect||r.Diagnostics().weatherJointSparseSolarActive)return 1;
                const bool same=out==refs[j];
                selected+=active;exact+=same;selectedExact+=active&&same;++total;
                std::size_t diff=0;double maxAbs=0;
                for(std::size_t k=0;k<out.size();k+=8)for(unsigned c=0;c<3;++c){
                    const double e=std::abs(half(out,k+2*c)-half(refs[j],k+2*c));
                    if(!std::isfinite(e))return 1;
                    diff+=e!=0;maxAbs=(std::max)(maxAbs,e);
                }
                if((shouldSelect||!vk)&&!same)return 1;
                if(vk&&!shouldSelect&&maxAbs>0.0005)return 1; // known one-FP16-ULP Vulkan replay variance on the unchanged fallback
                std::cout<<"PRCOHERENT coverage="<<coverage<<" pose="<<j*3<<" active="<<active<<" exact="<<same<<" diff="<<diff<<" max="<<maxAbs<<"\n";
            }
        }
        std::cout<<"PRCOHERENT exact="<<exact<<"/"<<total<<" selected="<<selected<<"\n";
        if(selected!=(vk?3u:0u)||selectedExact!=selected||(!vk&&exact!=total))return 1;
        // Verify explicit opt-out and low-Sun procedural fallback.
        cloud.densityParameters[3]=.25f;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry)||!pose(0))return 1;
        std::vector<std::uint8_t> ref,out;
        r.SetWeatherJointCoherentSolarV1(false);
        if(!capture(true,ref)||r.Diagnostics().weatherJointCoherentSolarActive)return 1;
        r.SetWeatherJointCoherentSolarV1(true);
        if(!capture(true,out)||out!=ref||r.Diagnostics().weatherJointCoherentSolarActive)return 1;
        r.SetWeatherJointCoherentSolarV1(false);
        if(!capture(true,out)||out!=ref||r.Diagnostics().weatherJointCoherentSolarActive)return 1;
        light.sun.directional.directionToLight={0,.1f,.9949874f};
        if(!scene.SetLightingV1(light))return 1;
        r.SetWeatherJointCoherentSolarV1(true);
        if(!capture(false,ref)||r.Diagnostics().weatherJointCoherentSolarActive)return 1;
        r.SetWeatherPlanetarySolarCacheV1(true);
        if(!r.Render(scene)||r.Diagnostics().weatherPlanetarySolarCacheActive||r.Diagnostics().weatherJointCoherentSolarActive||
           !r.LastVerificationLinearHdrV1(out)||out!=ref)return 1;
        std::cout<<"PRCOHERENT toggle and low-Sun fallback PASS\n";
        if(!benchmark||!vk)return 0;
        light.sun.directional.directionToLight={0,.8f,.6f};
        if(!scene.SetLightingV1(light))return 1;
        r.SetVerificationReadbackEnabled(false);
        for(float coverage:{1.f}){
            cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return 1;
            for(unsigned run=0;run<6;++run){
                const bool coherent=run==1||run==2||run==5;
                r.SetWeatherJointSparseSolarV1(false);
                r.SetWeatherJointCoherentSolarV1(coherent);
                struct Sample{std::uint64_t serial;double gpu=-1,weather=-1;};
                std::vector<Sample> samples;
                for(unsigned i=0;i<22;++i){
                    if(!pose(i)||!r.Render(scene))return 1;
                    const auto d=r.Diagnostics();
                    if(!d.weatherPlanetarySolarCacheActive||!d.weatherPlanetarySolarRingActive||
                       d.weatherJointCoherentSolarActive!=coherent||d.weatherJointSparseSolarActive||
                       d.atmosphereJointSkyHistoryHit)return 1;
                    if(i>=4&&i<16)samples.push_back({d.lastSubmittedSerial});
                    for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& q:samples){
                        const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=q.serial)continue;
                        if(t.scope==rhi::GpuTimestampScope::Frame)q.gpu=t.durationNanoseconds/1.e6;
                        if(t.scope==rhi::GpuTimestampScope::Weather)q.weather=t.durationNanoseconds/1.e6;
                    }
                }
                std::vector<double> frame,weatherMs;
                for(const auto& q:samples){if(q.gpu<=0||q.weather<=0||q.weather>q.gpu)return 1;frame.push_back(q.gpu);weatherMs.push_back(q.weather);}
                std::cout<<"PRCOHERENT timing coverage="<<coverage<<" run="<<run<<" coherent="<<coherent<<" samples="<<samples.size()<<" frame_p50="<<p50(frame)<<" weather_p50="<<p50(weatherMs)<<"\n";
            }
        }
        return 0;
    }
    if(replay==6){
        r.SetWeatherPlanetarySolarRingV1(true);
        unsigned exact=0,total=0,selected=0;double worst=0;
        for(float coverage:{.15f,.25f,.251f,.65f,1.f}){
            cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return 1;
            std::vector<std::uint8_t> refs[3],out;
            r.SetWeatherJointSparseSolarV1(false);
            for(unsigned j=0;j<3;++j)
                if(!pose(j*3)||!capture(true,refs[j])||r.Diagnostics().weatherJointSparseSolarActive)return 1;
            r.SetWeatherJointSparseSolarV1(true);
            for(unsigned j=0;j<3;++j){
                if(!pose(j*3)||!capture(true,out))return 1;
                const bool active=r.Diagnostics().weatherJointSparseSolarActive;
                if(active!=(vk&&coverage<=.25f))return 1;
                selected+=active;exact+=out==refs[j];++total;
                std::size_t diff=0;double maxAbs=0;
                for(std::size_t k=0;k<out.size();k+=8)for(unsigned c=0;c<3;++c){
                    const double e=std::abs(half(out,k+2*c)-half(refs[j],k+2*c));
                    if(!std::isfinite(e))return 1;
                    diff+=e!=0;maxAbs=(std::max)(maxAbs,e);
                }
                worst=(std::max)(worst,maxAbs);
                std::cout<<"PRSPARSE coverage="<<coverage<<" pose="<<j*3<<" active="<<active<<" exact="<<(out==refs[j])<<" diff="<<diff<<" max="<<maxAbs<<"\n";
            }
        }
        std::cout<<"PRSPARSE exact="<<exact<<"/"<<total<<" selected="<<selected<<"\n";
        if(selected!=(vk?6u:0u)||(!vk&&exact!=total)||(vk&&worst>.0005))return 1;
        // Verify opt-out and low-Sun procedural fallback.
        cloud.densityParameters[3]=.25f;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry)||!pose(0))return 1;
        std::vector<std::uint8_t> ref,out;
        r.SetWeatherJointSparseSolarV1(false);
        if(!capture(true,ref)||r.Diagnostics().weatherJointSparseSolarActive)return 1;
        r.SetWeatherJointSparseSolarV1(true);
        if(!capture(true,out)||!hdrEquivalent(out,ref)||r.Diagnostics().weatherJointSparseSolarActive!=vk)return 1;
        r.SetWeatherJointSparseSolarV1(false);
        if(!capture(true,out)||!hdrEquivalent(out,ref)||r.Diagnostics().weatherJointSparseSolarActive)return 1;
        light.sun.directional.directionToLight={0,.1f,.9949874f};
        if(!scene.SetLightingV1(light))return 1;
        r.SetWeatherJointSparseSolarV1(true);
        if(!capture(false,ref)||r.Diagnostics().weatherJointSparseSolarActive)return 1;
        r.SetWeatherPlanetarySolarCacheV1(true);
        if(!r.Render(scene)||r.Diagnostics().weatherPlanetarySolarCacheActive||r.Diagnostics().weatherJointSparseSolarActive||
           !r.LastVerificationLinearHdrV1(out)||!hdrEquivalent(out,ref))return 1;
        std::cout<<"PRSPARSE toggle and low-Sun fallback PASS\n";
        if(!benchmark||!vk)return 0;
        light.sun.directional.directionToLight={0,.8f,.6f};
        if(!scene.SetLightingV1(light))return 1;
        r.SetVerificationReadbackEnabled(false);
        for(float coverage:{.15f,.25f}){
            cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return 1;
            for(unsigned run=0;run<4;++run){
                const bool sparse=run==1||run==2;
                r.SetWeatherJointSparseSolarV1(sparse);
                struct Sample{std::uint64_t serial;double gpu=-1,weather=-1;};
                std::vector<Sample> samples;
                for(unsigned i=0;i<22;++i){
                    if(!pose(i)||!r.Render(scene))return 1;
                    const auto d=r.Diagnostics();
                    if(!d.weatherPlanetarySolarCacheActive||!d.weatherPlanetarySolarRingActive||d.weatherJointSparseSolarActive!=sparse||
                       d.atmosphereJointSkyHistoryHit)return 1;
                    if(i>=4&&i<16)samples.push_back({d.lastSubmittedSerial});
                    for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& q:samples){
                        const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=q.serial)continue;
                        if(t.scope==rhi::GpuTimestampScope::Frame)q.gpu=t.durationNanoseconds/1.e6;
                        if(t.scope==rhi::GpuTimestampScope::Weather)q.weather=t.durationNanoseconds/1.e6;
                    }
                }
                std::vector<double> frame,weatherMs;
                for(const auto& q:samples){if(q.gpu<=0||q.weather<=0||q.weather>q.gpu)return 1;frame.push_back(q.gpu);weatherMs.push_back(q.weather);}
                std::cout<<"PRSPARSE timing coverage="<<coverage<<" run="<<run<<" sparse="<<sparse<<" samples="<<samples.size()<<" frame_p50="<<p50(frame)<<" weather_p50="<<p50(weatherMs)<<"\n";
            }
        }
        return 0;
    }
    if(replay==5){
        // Cross-build HDR fixture, separate API/resolution/coverage/pose files.
        // Stress the exact-zero throughput path without changing default captures.
        const bool opaqueStress=std::getenv("BLACK_JOINT_HDR_OPAQUE_STRESS")!=nullptr;
        const bool opaqueVariant=std::getenv("BLACK_JOINT_HDR_OPAQUE_VARIANT")!=nullptr;
        r.SetWeatherJointOpaqueSolarV1(opaqueVariant);
        if(opaqueStress){cloud.densityParameters[6]=.12f;std::cout<<"PRJOINTDENSITY opaque_stress=1\n";}
        const char* prefix=std::getenv("BLACK_JOINT_HDR_CAPTURE");
        if(!prefix)return 1;
        const bool compare=std::getenv("BLACK_JOINT_HDR_COMPARE")!=nullptr;
        unsigned exact=0,total=0;
        r.SetWeatherPlanetarySolarRingV1(true);
        for(float coverage:{.25f,.65f,1.f}){
            cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return 1;
            for(unsigned i:{0u,3u,7u}){
                std::vector<std::uint8_t> out;
                if(!pose(i)||!capture(true,out))return 1;
                if(r.Diagnostics().weatherJointOpaqueSolarActive!=(vk&&opaqueVariant&&opaqueStress&&coverage>=.65f))return 1;
                const auto path=std::string(prefix)+"-"+std::to_string(coverage)+"-"+std::to_string(i)+".bin";
                if(compare){
                    std::ifstream f(path,std::ios::binary|std::ios::ate);
                    if(!f||f.tellg()!=static_cast<std::streamoff>(out.size()))return 1;
                    f.seekg(0);std::vector<std::uint8_t> ref(out.size());
                    if(!f.read(reinterpret_cast<char*>(ref.data()),ref.size()))return 1;
                    exact+=ref==out;++total;
                    std::size_t diff=0;double maxAbs=0;
                    for(std::size_t k=0;k<out.size();k+=8)for(unsigned c=0;c<3;++c){
                        const double a=half(ref,k+2*c),b=half(out,k+2*c);
                        if(!std::isfinite(a)||!std::isfinite(b))return 1;
                        const double e=std::abs(a-b);diff+=e!=0;maxAbs=(std::max)(maxAbs,e);
                    }
                    std::cout<<"PRJOINTDENSITY coverage="<<coverage<<" pose="<<i<<" exact="<<(ref==out)<<" diff="<<diff<<" max="<<maxAbs<<"\n";
                }else{
                    std::ofstream f(path,std::ios::binary|std::ios::trunc);
                    if(!f.write(reinterpret_cast<const char*>(out.data()),out.size()))return 1;
                }
            }
        }
        if(compare){std::cout<<"PRJOINTDENSITY exact="<<exact<<"/"<<total<<"\n";if(exact!=total)return 1;}
        if(!benchmark)return 0;
        r.SetVerificationReadbackEnabled(false);
        for(float coverage:{.25f,.65f,1.f}){
            cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return 1;
            for(unsigned run=0;run<2;++run){
                struct Sample{std::uint64_t serial;double gpu=-1,weather=-1;};
                std::vector<Sample> samples;
                for(unsigned i=0;i<22;++i){
                    if(!pose(i)||!r.Render(scene))return 1;
                    const auto d=r.Diagnostics();
                    if(!d.weatherPlanetarySolarCacheActive||!d.weatherPlanetarySolarRingActive||d.atmosphereJointSkyHistoryHit)return 1;
                    if(d.weatherJointOpaqueSolarActive!=(vk&&opaqueVariant&&opaqueStress&&coverage>=.65f))return 1;
                    if(i>=4&&i<16)samples.push_back({d.lastSubmittedSerial});
                    for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& q:samples){
                        const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=q.serial)continue;
                        if(t.scope==rhi::GpuTimestampScope::Frame)q.gpu=t.durationNanoseconds/1.e6;
                        if(t.scope==rhi::GpuTimestampScope::Weather)q.weather=t.durationNanoseconds/1.e6;
                    }
                }
                std::vector<double> frame,weatherMs;
                for(const auto& q:samples){if(q.gpu<=0||q.weather<=0||q.weather>q.gpu)return 1;frame.push_back(q.gpu);weatherMs.push_back(q.weather);}
                std::cout<<"PRJOINTDENSITY timing coverage="<<coverage<<" run="<<run<<" samples="<<samples.size()<<" frame_p50="<<p50(frame)<<" weather_p50="<<p50(weatherMs)<<"\n";
            }
        }
        return 0;
    }
    if(replay==4){
        // Fixed camera, changing wind: exact compact geometry key, new optical
        // data every frame. Compare both paths with resource-ring enabled.
        weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry)||!pose(0))return 1;
        r.SetWeatherPlanetarySolarRingV1(true);
        r.SetWeatherPlanetarySolarOpticalVerificationV1(true);
        r.SetWeatherPlanetarySolarGeometryReuseV1(false);
        std::vector<std::uint8_t> refs[12],out;
        std::vector<std::uint32_t> optical[12],words;
        for(unsigned i=0;i<12;++i){
            if(!r.SetWeatherTimeSecondsV1(.1f*i)||!capture(true,refs[i])||
                !r.LastWeatherPlanetarySolarOpticalV1(optical[i]))return 1;
        }
        r.SetWeatherPlanetarySolarGeometryReuseV1(true);
        unsigned exact=0;double maxAbs=0;
        for(unsigned i=0;i<12;++i){
            if(!r.SetWeatherTimeSecondsV1(.1f*i)||!capture(true,out)||
                !r.LastWeatherPlanetarySolarOpticalV1(words)||words!=optical[i])return 1;
            exact+=refs[i]==out;
            for(std::size_t k=0;k<out.size();k+=8)for(unsigned c=0;c<3;++c)
                maxAbs=(std::max)(maxAbs,std::abs(half(refs[i],k+2*c)-half(out,k+2*c)));
        }
        const auto d=r.Diagnostics();
        std::cout<<"PRSOLARGEOMETRY optical_exact=12 HDR_exact="<<exact<<"/12 max_abs="<<maxAbs
            <<" builds="<<d.weatherPlanetarySolarGeometryBuilds<<" reuse="<<d.weatherPlanetarySolarGeometryReuses
            <<" bytes="<<d.weatherPlanetarySolarGeometryBytes<<"\n";
        if(d.weatherPlanetarySolarGeometryBuilds!=1||d.weatherPlanetarySolarGeometryReuses!=11||exact!=12)return 1;
        // Changed view and shell must invalidate the geometry key.
        if(!pose(7)||!capture(true,out)||r.Diagnostics().weatherPlanetarySolarGeometryBuilds!=2)return 1;
        cloud.densityParameters[2]=4600;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry)||!capture(true,out)||r.Diagnostics().weatherPlanetarySolarGeometryBuilds!=3)return 1;
        r.SetWeatherPlanetarySolarOpticalVerificationV1(false);
        r.SetVerificationReadbackEnabled(false);
        if(!pose(0))return 1;
        for(unsigned run=0;run<4;++run){
            const bool reuse=run==1||run==2;
            r.SetWeatherPlanetarySolarGeometryReuseV1(reuse);
            std::vector<double> prep;
            const auto before=r.Diagnostics();
            for(unsigned i=0;i<22;++i){
                if(!r.SetWeatherTimeSecondsV1(10.f*run+.1f*i)||!r.Render(scene))return 1;
                const auto d=r.Diagnostics();
                if(!d.weatherPlanetarySolarCacheActive||!d.weatherPlanetarySolarRingActive)return 1;
                if(i>=4&&i<16)prep.push_back(d.weatherPlanetarySolarPrepareNs/1.e6);
            }
            const auto after=r.Diagnostics();
            std::cout<<"PRSOLARGEOMETRY timing run="<<run<<" reuse="<<reuse<<" prep_p50="<<p50(prep)
                <<" builds="<<after.weatherPlanetarySolarGeometryBuilds-before.weatherPlanetarySolarGeometryBuilds
                <<" hits="<<after.weatherPlanetarySolarGeometryReuses-before.weatherPlanetarySolarGeometryReuses<<"\n";
        }
        return 0;
    }
    // Diagnostic controls: stationary replay isolates frame-order effects;
    // explicit warmup measures steady-state replay without hiding cold failures.
    const bool fixedReplay=std::getenv("BLACK_JOINT_REPLAY_FIXED_POSE")!=nullptr;
    // Legacy presence switch still requests 36 frames. Explicit count
    // is bounded and parsed strictly for reproducible cold/warm experiments.
    unsigned warmFrames=std::getenv("BLACK_JOINT_REPLAY_WARMUP")?36u:0u;
    if(const char* n=std::getenv("BLACK_JOINT_REPLAY_WARMUP_FRAMES")){
        char* end=nullptr;
        const auto value=std::strtoul(n,&end,10);
        if(!*n||*n<'0'||*n>'9'||*end||value>240)return 1;
        warmFrames=static_cast<unsigned>(value);
    }
    const bool rebuildSky=std::getenv("BLACK_JOINT_REPLAY_REBUILD_SKY")!=nullptr;
    r.SetAtmosphereSkyReplayRebuildV1(rebuildSky);
    if(replay==11){
        if(!vk||!benchmark||(scheduledPresent&&warmFrames))return 1;
        using ReadbackMode=Renderer::ReplayReadbackModeV1;
        r.SetReplayReadbackModeV1(hdrOnlyReplay?ReadbackMode::HdrOnly:ReadbackMode::Both);
        r.SetAtmosphereLutVerificationV1(true);
        r.SetWeatherJointReplayProbeV1(true);
        weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return 1;
        std::vector<std::uint8_t> refs[12],out;
        const auto replayPose=[&](unsigned i){return fixedReplay?9u:i;};
        const auto warmStart=Clock::now();
        for(unsigned j=0;j<warmFrames;++j){
            if(!pose(replayPose(j%12))||!capture(true,out))return 1;
        }
        std::cout<<"PRREPLAY fixed="<<fixedReplay<<" warmup="<<warmFrames
            <<" warm_wall_ms="<<std::chrono::duration<double,std::milli>(Clock::now()-warmStart).count()<<"\n";
        const auto decode=[&](const std::vector<std::uint8_t>& pixels,unsigned x,unsigned y,std::uint32_t& word){
            word=0;
            for(unsigned c=0;c<4;++c){
                const double byte=half(pixels,(std::size_t(y)*w+x)*8+2*c);
                if(!std::isfinite(byte)||byte<0||byte>255||std::floor(byte)!=byte)return false;
                word|=std::uint32_t(byte)<<(8*c);
            }
            return true;
        };
        unsigned uniformPass=0,comparisons=0;
        for(unsigned round=0;round<3;++round)for(unsigned i=0;i<12;++i){
            if(!pose(replayPose(i))||!capture(true,out))return 1;
            const auto d=r.Diagnostics();
            if(!d.weatherJointReplayProbeActive)return 1;
            std::uint64_t hashes[3]={14695981039346656037ull,14695981039346656037ull,14695981039346656037ull};
            for(unsigned x=0;x<496;++x){
                std::uint32_t word;
                if(!decode(out,x,0,word))return 1;
                auto& hash=hashes[x<448?0:x<480?1:2];
                for(unsigned c=0;c<4;++c){hash^=(word>>(8*c))&255;hash*=1099511628211ull;}
            }
            const bool match=hashes[0]==d.weatherUniformHash&&hashes[1]==d.atmosphereUniformHash&&hashes[2]==d.sceneLightingUniformHash;
            uniformPass+=match;
            const unsigned refIndex=fixedReplay?0:i;
            const bool first=fixedReplay?(round==0&&i==0):(round==0);
            if(first)refs[refIndex]=out;
            unsigned activeSteps=0,activeCloudSteps=0;
            for(unsigned x=0;x<w;++x){
                std::uint32_t n,c;
                if(!decode(out,x,78,n)||!decode(out,x,79,c))return 1;
                const float nf=std::bit_cast<float>(n),cf=std::bit_cast<float>(c);
                if(!std::isfinite(nf)||!std::isfinite(cf)||nf<0||cf<0||cf>nf)return 1;
                activeSteps+=nf>0;activeCloudSteps+=cf>0;
            }
            if(!activeSteps||!activeCloudSteps)return 1;
            unsigned changed[139]={}; // one word per actual-main diagnostic row
            std::uint64_t fieldHashes[139]{};
            std::fill(std::begin(fieldHashes),std::end(fieldHashes),14695981039346656037ull);
            std::uint64_t hdrHash=14695981039346656037ull;
            std::uint32_t firstA[139]={},firstB[139]={};
            unsigned firstX[139]={};
            std::size_t hdrDiff=0;
            for(unsigned j=0;j<139;++j){
                const unsigned y=j+1;
                for(unsigned x=0;x<w;++x){
                    std::uint32_t a,b;
                    if(!decode(refs[refIndex],x,y,a)||!decode(out,x,y,b))return 1;
                    for(unsigned c=0;c<4;++c){fieldHashes[j]^=(b>>(8*c))&255;fieldHashes[j]*=1099511628211ull;}
                    if(a!=b){
                        if(changed[j]==0){firstA[j]=a;firstB[j]=b;firstX[j]=x;}
                        ++changed[j];
                    }
                }
            }
            for(unsigned y=140;y<h;++y)
                for(unsigned x=0;x<w;++x)for(unsigned c=0;c<3;++c){
                    const auto k=(std::size_t(y)*w+x)*8+c*2;
                    hdrDiff+=out[k]!=refs[refIndex][k]||out[k+1]!=refs[refIndex][k+1];
                    for(unsigned j=0;j<2;++j){hdrHash^=out[k+j];hdrHash*=1099511628211ull;}
                }
            comparisons+=!first;
            std::cout<<"PRPROBE round="<<round<<" pose="<<replayPose(i)<<" slot="<<i<<" uniforms="<<match
                     <<" scheduled_present="<<(scheduledPresent?int(thisPresented):-1)
                     <<" prior_presented="<<(scheduledPresent?int(scheduledPresented)-int(thisPresented):-1)
                     <<" gpu="<<hashes[0]<<","<<hashes[1]<<","<<hashes[2]
                     <<" cpu="<<d.weatherUniformHash<<","<<d.atmosphereUniformHash<<","<<d.sceneLightingUniformHash
                     <<" changed=";
            for(auto n:changed)std::cout<<n<<",";
            std::cout<<" hdr_diff="<<hdrDiff<<" active_steps="<<activeSteps<<" active_cloud_steps="<<activeCloudSteps<<" serial="<<d.lastSubmittedSerial<<"\n";
            std::cout<<"PRPROBE_HASH frame="<<round*12+i<<" pose="<<replayPose(i)<<" hdr="<<hdrHash<<" fields=";
            for(auto hash:fieldHashes)std::cout<<hash<<",";
            std::cout<<"\n";
            // Raw representative words distinguish a one-ULP shift from
            // a missing/invalid intermediate or an unrelated value.
            if(!first)for(unsigned j:{9u,10u,11u,79u,82u,83u,84u,85u,86u,88u,89u,90u,91u,92u,93u,94u,95u,99u,100u,101u,104u,105u,106u,113u,114u,115u,116u,117u,118u,119u,120u,121u,122u,123u,124u,125u,126u,127u,128u,129u,130u,131u,132u,133u,134u,135u,136u,137u,138u})
                if(changed[j])std::cout<<"PRPROBE_WORD pose="<<replayPose(i)<<" round="<<round<<" slot="<<i
                    <<" field="<<j<<" x="<<firstX[j]<<" ref="<<firstA[j]<<" actual="<<firstB[j]<<"\n";
        }
        if(scheduledPresent){
            const unsigned expected=maskPresent?static_cast<unsigned>(std::count(presentMask.begin(),presentMask.end(),'1')):firstPresent?1u:9u;
            if(scheduledCapture!=36||scheduledPresented!=expected)return 1;
            std::cout<<"PRWSI_SCHEDULE frames="<<scheduledCapture<<" presented="<<scheduledPresented<<"\n";
        }
        std::cout<<"PRPROBE uniform_match="<<uniformPass<<"/36 comparisons="<<comparisons<<" present_mode="<<presentModeName<<"\n";
        return uniformPass==36?0:1; // only actual uniform equality is a strict gate here
    }
    if(replay&&replay<=3){
        r.SetAtmosphereLutVerificationV1(true);
        const bool cached=replay!=3;
        weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return 1;
        std::vector<std::uint8_t> refs[12],out;
        const auto replayPose=[&](unsigned i){return fixedReplay?9u:i;};
        unsigned idleMs=0;
        if(const char* n=std::getenv("BLACK_JOINT_REPLAY_IDLE_MS")){
            char* end=nullptr;const auto value=std::strtoul(n,&end,10);
            if(!*n||*n<'0'||*n>'9'||*end||value>60000)return 1;
            idleMs=static_cast<unsigned>(value);
        }
        const bool idleAfterFirst=std::getenv("BLACK_JOINT_REPLAY_IDLE_AFTER_FIRST")!=nullptr;
        const bool warmFixed=std::getenv("BLACK_JOINT_REPLAY_WARMUP_FIXED")!=nullptr;
        const bool warmNoReadback=std::getenv("BLACK_JOINT_REPLAY_WARMUP_NO_READBACK")!=nullptr;
        const bool warmWait=std::getenv("BLACK_JOINT_REPLAY_WARMUP_WAIT")!=nullptr;
        const bool warmLutOnly=std::getenv("BLACK_JOINT_REPLAY_WARMUP_LUT_ONLY")!=nullptr;
        const bool warmHdrOnly=std::getenv("BLACK_JOINT_REPLAY_WARMUP_HDR_ONLY")!=nullptr;
        const bool warmHdrHost=std::getenv("BLACK_JOINT_REPLAY_WARMUP_HDR_HOST_ONLY")!=nullptr;
        const bool warmSwapOnly=std::getenv("BLACK_JOINT_REPLAY_WARMUP_SWAPCHAIN_ONLY")!=nullptr;
        const bool warmCopyOnly=std::getenv("BLACK_JOINT_REPLAY_WARMUP_HDR_COPY_ONLY")!=nullptr;
        const bool warmMapOnly=std::getenv("BLACK_JOINT_REPLAY_WARMUP_HDR_MAP_ONLY")!=nullptr;
        const bool warmScratchOnly=std::getenv("BLACK_JOINT_REPLAY_WARMUP_HDR_SCRATCH_ONLY")!=nullptr;
        unsigned warmCopyDelay=0;
        if(const char* n=std::getenv("BLACK_JOINT_REPLAY_WARMUP_COPY_DELAY_MS")){
            char* end=nullptr;const auto v=std::strtoul(n,&end,10);
            if(!*n||*n<'0'||*n>'9'||*end||!v||v>1000||!warmCopyOnly)return 1;
            warmCopyDelay=static_cast<unsigned>(v);
        }
        const unsigned splitModes=unsigned(warmHdrHost)+unsigned(warmSwapOnly)+unsigned(warmCopyOnly)+
            unsigned(warmMapOnly)+unsigned(warmScratchOnly);
        if((offscreenReplay||hdrOnlyReplay)&&(splitModes||warmNoReadback||warmLutOnly||warmHdrOnly))return 1;
        if(splitModes>1||(splitModes&&(warmNoReadback||warmLutOnly||warmHdrOnly||rebuildSky)))return 1;
        if((warmLutOnly&&warmHdrOnly)||(warmNoReadback&&(warmLutOnly||warmHdrOnly))||
           (rebuildSky&&(warmLutOnly||warmHdrOnly)))return 1;
        unsigned warmPreDelay=0,warmPostDelay=0;
        auto parseDelay=[&](const char* key,unsigned& delay){
            if(const char* n=std::getenv(key)){
                char* end=nullptr;const auto v=std::strtoul(n,&end,10);
                if(!*n||*n<'0'||*n>'9'||*end||!v||v>1000)return false;
                delay=static_cast<unsigned>(v);
            }
            return true;
        };
        if(!parseDelay("BLACK_JOINT_REPLAY_WARMUP_PRE_PRESENT_MS",warmPreDelay)||
           !parseDelay("BLACK_JOINT_REPLAY_WARMUP_POST_PRESENT_MS",warmPostDelay)||
           ((warmPreDelay||warmPostDelay)&&(!warmNoReadback||!warmFrames))||
           (warmPreDelay&&warmPostDelay))return 1;
        if(scheduledPresent&&(warmFrames||idleMs))return 1;
        if(idleAfterFirst&&warmFrames==0)return 1;
        const auto warmStart=Clock::now();
        if(idleMs&&!idleAfterFirst)std::this_thread::sleep_for(std::chrono::milliseconds(idleMs));
        const bool skipHdr=warmNoReadback||warmLutOnly;
        r.SetReplayWarmupDiagnosticsV1(warmWait,warmLutOnly,warmPreDelay,warmPostDelay);
        if(skipHdr)r.SetVerificationReadbackEnabled(false);
        if(warmNoReadback||warmHdrOnly||splitModes)r.SetAtmosphereLutVerificationV1(false);
        using ReadbackMode=Renderer::ReplayReadbackModeV1;
        r.SetReplayReadbackModeV1(warmHdrHost?ReadbackMode::HdrOnly:
            warmSwapOnly?ReadbackMode::SwapchainOnly:
            warmCopyOnly?ReadbackMode::HdrCopyOnly:
            warmMapOnly?ReadbackMode::HdrMapOnly:
            warmScratchOnly?ReadbackMode::HdrScratchOnly:
            hdrOnlyReplay?ReadbackMode::HdrOnly:ReadbackMode::Both,warmCopyDelay);
        for(unsigned j=0;j<warmFrames;++j){
            if(!pose(warmFixed?9u:replayPose(j%12)))return 1;
            if(skipHdr){
                r.SetWeatherPlanetarySolarCacheV1(cached);
                if(!r.Render(scene)||!r.Diagnostics().atmosphereAerialPlanetaryActive||
                   r.Diagnostics().weatherPlanetarySolarCacheActive!=cached)return 1;
                if(warmNoReadback){
                    std::vector<std::uint8_t> hdr,swap,sky;
                    if(r.LastVerificationLinearHdrV1(hdr)||r.LastVerificationFramePixels(swap)||
                       r.LastAtmosphereSkyViewVerificationV1(sky))return 1;
                }
                if(warmLutOnly){std::vector<std::uint8_t> sky;
                    if(!r.LastAtmosphereSkyViewVerificationV1(sky)||sky.empty()||
                       r.LastVerificationLinearHdrV1(out))return 1;}
            }else if(splitModes){
                r.SetWeatherPlanetarySolarCacheV1(cached);
                if(!r.Render(scene)||!r.Diagnostics().atmosphereAerialPlanetaryActive||
                   r.Diagnostics().weatherPlanetarySolarCacheActive!=cached)return 1;
                std::vector<std::uint8_t> hdr,swap,sky;
                const bool gotHdr=r.LastVerificationLinearHdrV1(hdr);
                const bool gotSwap=r.LastVerificationFramePixels(swap);
                if(gotHdr!=warmHdrHost||gotSwap!=warmSwapOnly||
                   (gotHdr&&hdr.size()!=std::size_t(w)*h*8)||
                   (gotSwap&&swap.size()!=std::size_t(w)*h*4)||
                   r.LastAtmosphereSkyViewVerificationV1(sky))return 1;
            }else if(!capture(cached,out))return 1;
            if(warmHdrOnly){std::vector<std::uint8_t> sky;
                if(r.LastAtmosphereSkyViewVerificationV1(sky))return 1;}
            if(j==0&&idleMs&&idleAfterFirst)std::this_thread::sleep_for(std::chrono::milliseconds(idleMs));
        }
        r.SetReplayWarmupDiagnosticsV1(false,false);
        r.SetReplayReadbackModeV1(hdrOnlyReplay?ReadbackMode::HdrOnly:ReadbackMode::Both);
        r.SetVerificationReadbackEnabled(true);r.SetAtmosphereLutVerificationV1(true);
        std::cout<<"PRREPLAY_CONTROL present_mode="<<presentModeName<<" idle_ms="<<idleMs<<" idle_after_first="<<idleAfterFirst<<" warm_fixed="<<warmFixed
            <<" warm_no_readback="<<warmNoReadback<<" warm_wait="<<warmWait
            <<" warm_lut_only="<<warmLutOnly<<" warm_hdr_only="<<warmHdrOnly
            <<" warm_hdr_host_only="<<warmHdrHost<<" warm_swapchain_only="<<warmSwapOnly
            <<" warm_hdr_copy_only="<<warmCopyOnly<<" warm_hdr_map_only="<<warmMapOnly
            <<" warm_hdr_scratch_only="<<warmScratchOnly<<" warm_copy_delay_ms="<<warmCopyDelay
            <<" warm_pre_present_ms="<<warmPreDelay<<" warm_post_present_ms="<<warmPostDelay<<"\n";
        std::cout<<"PRREPLAY fixed="<<fixedReplay<<" warmup="<<warmFrames
            <<" warm_wall_ms="<<std::chrono::duration<double,std::milli>(Clock::now()-warmStart).count()<<"\n";
        unsigned exactRepeats=0,totalRepeats=0,skyExactRepeats=0;
        unsigned processExact=0,processTotal=0,processSkyExact=0;
        const char* replayPrefix=std::getenv("BLACK_JOINT_REPLAY_CAPTURE");
        const bool replayCompare=std::getenv("BLACK_JOINT_REPLAY_COMPARE")!=nullptr;
        const bool strictReplay=std::getenv("BLACK_JOINT_REPLAY_STRICT")!=nullptr;
        if(replayCompare&&!replayPrefix)return 1;
        if(maskPresent&&(!replayCompare||fixedReplay))return 1;
        std::array<std::vector<std::uint8_t>,12> savedHdr;
        unsigned savedAllExact=0,savedAllTotal=0;
        auto fileCompare=[&](const std::string& path,const std::vector<std::uint8_t>& pixels,bool& exact,
                             std::vector<std::uint8_t>* retain=nullptr){
            if(!replayCompare){
                std::ofstream f(path,std::ios::binary|std::ios::trunc);
                exact=true;
                return bool(f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size()));
            }
            std::ifstream f(path,std::ios::binary|std::ios::ate);
            if(!f||f.tellg()!=static_cast<std::streamoff>(pixels.size()))return false;
            std::vector<std::uint8_t> prior(pixels.size());f.seekg(0);
            if(!f.read(reinterpret_cast<char*>(prior.data()),prior.size()))return false;
            exact=prior==pixels;
            if(retain)*retain=std::move(prior);
            return true;
        };
        std::array<std::vector<std::uint8_t>,12> skyRefs;
        std::vector<std::uint8_t> skyBytes;
        std::uint32_t previousSkyBuilds=0;
        for(unsigned round=0;round<3;++round)for(unsigned i=0;i<12;++i){
            if(!pose(replayPose(i))||!capture(cached,out))return 1;
            auto d=r.Diagnostics();
            const unsigned refIndex=fixedReplay?0:i;
            const bool first=fixedReplay?(round==0&&i==0):(round==0);
            if(first)refs[refIndex]=out;
            if(!r.LastAtmosphereSkyViewVerificationV1(skyBytes))return 1;
            if(first)skyRefs[refIndex]=skyBytes;
            if(first&&replayPrefix){
                const std::string name=std::string(replayPrefix)+"-"+std::to_string(replayPose(i));
                bool hdrExact=false,skyExact=false;
                if(!fileCompare(name+"-hdr.bin",out,hdrExact,maskPresent?&savedHdr[refIndex]:nullptr)||
                   !fileCompare(name+"-sky.bin",skyBytes,skyExact))return 1;
                ++processTotal;processExact+=hdrExact;processSkyExact+=skyExact;
                std::cout<<"PRREPLAY_FILE pose="<<replayPose(i)<<" compare="<<replayCompare
                    <<" hdr_exact="<<hdrExact<<" sky_exact="<<skyExact<<"\n";
            }
            const int savedMatch=maskPresent?int(out==savedHdr[refIndex]):-1;
            if(maskPresent){++savedAllTotal;savedAllExact+=savedMatch==1;}
            if(rebuildSky&&previousSkyBuilds&&d.atmosphereSkyViewBuilds!=previousSkyBuilds+1)return 1;
            previousSkyBuilds=d.atmosphereSkyViewBuilds;
            std::size_t skyChanged=0;
            double skyMax=0;
            if(skyRefs[refIndex].size()!=skyBytes.size())return 1;
            for(std::size_t k=0;k<skyBytes.size();k+=2){
                const double a=half(skyRefs[refIndex],k),b=half(skyBytes,k);
                if(!std::isfinite(a)||!std::isfinite(b))return 1;
                skyChanged+=skyBytes[k]!=skyRefs[refIndex][k]||skyBytes[k+1]!=skyRefs[refIndex][k+1];
                skyMax=(std::max)(skyMax,std::abs(a-b));
            }
            if(!first)skyExactRepeats+=skyChanged==0;
            std::size_t diffs=0,positive=0,negative=0;
            unsigned minX=w,minY=h,maxX=0,maxY=0;double maxAbs=0;
            for(std::size_t k=0;k<out.size();k+=8)for(unsigned c=0;c<3;++c){
                double delta=half(out,k+2*c)-half(refs[refIndex],k+2*c);
                if(delta!=0){++diffs;positive+=delta>0;negative+=delta<0;
                    unsigned x=unsigned(k/8%w),y=unsigned(k/8/w);
                    minX=(std::min)(minX,x);minY=(std::min)(minY,y);
                    maxX=(std::max)(maxX,x);maxY=(std::max)(maxY,y);
                    maxAbs=(std::max)(maxAbs,std::abs(delta));}
            }
            if(!first){++totalRepeats;exactRepeats+=out==refs[refIndex];}
            std::cout<<"PRREPLAY mode="<<replay<<" round="<<round<<" pose="<<replayPose(i)<<" slot="<<i
                <<" scheduled_present="<<(scheduledPresent?int(thisPresented):-1)
                <<" prior_presented="<<(scheduledPresent?int(scheduledPresented)-int(thisPresented):-1)
                <<" saved_exact="<<savedMatch
                <<" submit_ns="<<d.cpuMainSubmitNanoseconds<<" finish_ns="<<d.cpuFrameFinishNanoseconds
                <<" post_ns="<<d.cpuPostSubmitNanoseconds<<" render_ns="<<d.cpuRenderTotalNanoseconds
                <<" diff="<<diffs<<" plus="<<positive<<" minus="<<negative<<" max="<<maxAbs
                <<" rect="<<minX<<","<<minY<<","<<maxX<<","<<maxY
                <<" alt="<<std::bit_cast<std::uint32_t>(d.atmosphereCameraAltitudeMeters)
                <<" sky_diff="<<skyChanged<<" sky_max="<<skyMax<<" sky_builds="<<d.atmosphereSkyViewBuilds<<" serial="<<d.lastSubmittedSerial
                <<" weather_hash="<<d.weatherUniformHash<<" atmosphere_hash="<<d.atmosphereUniformHash
                <<" luts="<<d.atmosphereLutHashes[0]<<","<<d.atmosphereLutHashes[1]<<","<<d.atmosphereLutHashes[2]<<"\n";
        }
        if(scheduledPresent){
            std::cout<<"PRWSI_SCHEDULE frames="<<scheduledCapture<<" presented="<<scheduledPresented<<"\n";
            const unsigned expected=maskPresent?static_cast<unsigned>(std::count(presentMask.begin(),presentMask.end(),'1')):firstPresent?1u:9u;
            if(scheduledCapture!=36||scheduledPresented!=expected)return 1;
            if(maskPresent)std::cout<<"PRWSI_ALL_SAVED exact="<<savedAllExact<<"/"<<savedAllTotal<<" mask="<<presentMask<<"\n";
        }
        std::cout<<"PRREPLAY exact="<<exactRepeats<<"/"<<totalRepeats<<" sky_exact="<<skyExactRepeats<<"/"<<totalRepeats<<" rebuild_sky="<<rebuildSky<<"\n";
        if(replayPrefix)std::cout<<"PRREPLAY_PROCESS compare="<<replayCompare<<" exact="<<processExact<<"/"<<processTotal
            <<" sky_exact="<<processSkyExact<<"/"<<processTotal<<"\n";
        if(strictReplay&&(exactRepeats!=totalRepeats||skyExactRepeats!=totalRepeats||
            (maskPresent&&savedAllExact!=savedAllTotal)||
            (replayCompare&&(processExact!=processTotal||processSkyExact!=processTotal))))return 1;
        return 0; // observation by default; explicit strict gate available
    }
    unsigned checks=0;
    std::vector<std::uint8_t> ref,out,repeat;
    // The ring fixture compares identical solar algorithms independently.
    // Keep the separate PR005-G procedural-reference CTest unchanged.
    if(!ringTest){
    for(float coverage:{.25f,.65f,1.f}){
        cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return 1;
        for(unsigned i:{0u,3u,7u}){
            if(!pose(i)||!capture(false,ref)||!capture(true,out))return 1;
            double maxAbs=0,sum=0,base=0;
            for(std::size_t k=0;k<ref.size();k+=8)for(unsigned c=0;c<3;++c){
                const double a=half(ref,k+2*c),b=half(out,k+2*c);
                if(!std::isfinite(a)||!std::isfinite(b)||a<0||b<0)return 1;
                const double e=std::abs(a-b);maxAbs=(std::max)(maxAbs,e);sum+=e;base+=a;
            }
            const double rel=sum/(std::max)(base,1e-12);
            std::cout<<"PRJOINTSOLAR quality coverage="<<coverage<<" pose="<<i<<" max_abs="<<maxAbs<<" rel_l1="<<rel<<"\n";
            if(maxAbs>.002||rel>.001)return 1;
            const auto builds=r.Diagnostics().weatherPlanetarySolarCacheBuilds;
            if(!capture(true,repeat)||!hdrEquivalent(repeat,out)||!r.Diagnostics().weatherPlanetarySolarCacheHit||
                r.Diagnostics().weatherPlanetarySolarCacheBuilds!=builds){
                std::cerr<<"PRJOINTSOLAR repeat failed coverage="<<coverage<<" pose="<<i<<" exact="<<(repeat==out)<<" hit="<<r.Diagnostics().weatherPlanetarySolarCacheHit<<" builds="<<r.Diagnostics().weatherPlanetarySolarCacheBuilds<<" expected="<<builds<<"\n";return 1;}
            if(!capture(false,repeat)||!hdrEquivalent(repeat,ref)){
                std::size_t differences=0;double maxError=0;
                if(repeat.size()==ref.size())for(std::size_t k=0;k<ref.size();k+=8)for(unsigned c=0;c<3;++c){
                    const double e=std::abs(half(ref,k+2*c)-half(repeat,k+2*c));differences+=e!=0;maxError=(std::max)(maxError,e);}
                std::cerr<<"PRJOINTSOLAR restore failed coverage="<<coverage<<" pose="<<i<<" differing_rgb="<<differences<<" max_abs="<<maxError<<"\n";return 1;}
            checks+=3;
        }
    }
    // Low sun rejects the interpolation volume and preserves procedural transport.
    light.sun.directional.directionToLight={0,.1f,.9949874f};
    if(!scene.SetLightingV1(light)||!capture(false,ref))return 1;
    r.SetWeatherPlanetarySolarCacheV1(true);
    if(!r.Render(scene)||r.Diagnostics().weatherPlanetarySolarCacheActive||
        !r.LastVerificationLinearHdrV1(out)||!hdrEquivalent(out,ref))return 1;
    ++checks;
    std::cout<<"PRJOINTSOLAR checks="<<checks<<" PASS\n";
    }
    if(ringTest){
        light.sun.directional.directionToLight={0,.8f,.6f};
        if(!scene.SetLightingV1(light))return 1;
        cloud.densityParameters[3]=.65f;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return 1;
        // Compare against the same compact solar algorithm, not its
        // procedural reference. Buffer management must be exactly equivalent.
        std::vector<std::uint8_t> refs[12];
        std::vector<std::uint32_t> opticalRefs[12],optical;
        r.SetWeatherPlanetarySolarOpticalVerificationV1(true);
        r.SetWeatherPlanetarySolarRingV1(false);
        for(unsigned i=0;i<12;++i)if(!pose(i)||!capture(true,refs[i])||!r.LastWeatherPlanetarySolarOpticalV1(opticalRefs[i]))return 1;
        r.SetWeatherPlanetarySolarRingV1(true);
        unsigned hdrExact=0;
        const auto compare=[&](const auto& a,const auto& b,unsigned i,const char* mode){
            if(a==b){++hdrExact;return true;}
            std::size_t differences=0;double maxError=0;
            if(a.size()!=b.size())return false;
            for(std::size_t k=0;k<a.size();k+=8)for(unsigned c=0;c<3;++c){
                double e=std::abs(half(a,k+2*c)-half(b,k+2*c));
                differences+=e!=0;maxError=(std::max)(maxError,e);
            }
            std::cout<<"PRSOLARRING HDR mismatch pose="<<i<<" mode="<<mode<<" differing_rgb="<<differences<<" max_abs="<<maxError<<"\n";
            return true; // diagnostic only; strict aggregate gate below
        };
        for(unsigned i=0;i<12;++i){
            if(!pose(i)||!capture(true,out)||!r.Diagnostics().weatherPlanetarySolarRingActive||
                !r.LastWeatherPlanetarySolarOpticalV1(optical)||optical!=opticalRefs[i]){
                std::cerr<<"PRSOLARRING optical mismatch pose="<<i<<" active="<<r.Diagnostics().weatherPlanetarySolarRingActive<<" "<<r.LastError()<<"\n";return 1;}
            if(!compare(refs[i],out,i,"build")||!capture(true,repeat)||!r.Diagnostics().weatherPlanetarySolarCacheHit||
                !r.LastWeatherPlanetarySolarOpticalV1(optical)||optical!=opticalRefs[i]||!compare(out,repeat,i,"hit"))return 1;
        }
        std::cout<<"PRSOLARRING optical_exact=24 HDR_exact="<<hdrExact<<"/24\n";
        if(hdrExact!=24){
            // Determine whether this discrepancy also exists without the ring.
            // This is a diagnostic, not a relaxation of the exact quality gate.
            const unsigned ringExact=hdrExact;
            hdrExact=0;
            r.SetWeatherPlanetarySolarRingV1(false);
            for(unsigned i=0;i<12;++i){
                if(!pose(i)||!capture(true,out)||!r.LastWeatherPlanetarySolarOpticalV1(optical)||
                    optical!=opticalRefs[i]||!compare(refs[i],out,i,"legacy_replay"))return 1;
            }
            std::cout<<"PRSOLARRING legacy_replay_exact="<<hdrExact<<"/12 ring_exact="<<ringExact<<"/24\n";
            return 1;
        }
        r.SetWeatherPlanetarySolarOpticalVerificationV1(false);
        auto d=r.Diagnostics();
        std::cout<<"PRSOLARRING exact_checks=24 allocations="<<d.weatherPlanetarySolarRingAllocations
            <<" reuses="<<d.weatherPlanetarySolarRingReuses<<" waits="<<d.weatherPlanetarySolarRingWaits<<"\n";
        if(d.weatherPlanetarySolarRingAllocations>15||d.weatherPlanetarySolarRingReuses<9)return 1;
        // Toggle back to the original resources and recover the reference.
        r.SetWeatherPlanetarySolarRingV1(false);
        if(!pose(0)||!capture(true,out)||out!=refs[0]||r.Diagnostics().weatherPlanetarySolarRingActive)return 1;
        if(!benchmark)return 0;
        r.SetVerificationReadbackEnabled(false);
        for(unsigned run=0;run<4;++run){
            const bool ring=run==1||run==2;
            r.SetWeatherPlanetarySolarRingV1(ring);
            struct Sample{std::uint64_t serial;double cpu,prep,gpu=-1,weather=-1;};
            std::vector<Sample> samples;
            constexpr unsigned warm=4,measure=12,drain=6;
            const auto before=r.Diagnostics();
            for(unsigned i=0;i<warm+measure+drain;++i){
                if(!pose(i))return 1;
                auto t0=Clock::now();
                if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
                const double cpu=std::chrono::duration<double,std::milli>(Clock::now()-t0).count();
                const auto diag=r.Diagnostics();
                if(!diag.weatherPlanetarySolarCacheActive||diag.weatherPlanetarySolarRingActive!=ring)return 1;
                if(i>=warm&&i<warm+measure)samples.push_back({diag.lastSubmittedSerial,cpu,diag.weatherPlanetarySolarPrepareNs/1.e6});
                for(unsigned j=0;j<diag.gpuTimestampCount;++j)for(auto& q:samples){
                    const auto& t=diag.gpuTimestampResults[j];if(t.submissionSerial!=q.serial)continue;
                    if(t.scope==rhi::GpuTimestampScope::Frame)q.gpu=t.durationNanoseconds/1.e6;
                    if(t.scope==rhi::GpuTimestampScope::Weather)q.weather=t.durationNanoseconds/1.e6;
                }
            }
            std::vector<double> cpu,prep,gpu,weatherMs;
            for(const auto& q:samples){if(q.gpu<=0||q.weather<=0||q.weather>q.gpu)return 1;cpu.push_back(q.cpu);prep.push_back(q.prep);gpu.push_back(q.gpu);weatherMs.push_back(q.weather);}
            const auto after=r.Diagnostics();
            std::cout<<"PRSOLARRING TIMING run="<<run<<" ring="<<ring<<" samples="<<samples.size()
                <<" cpu_p50="<<p50(cpu)<<" prep_p50="<<p50(prep)<<" frame_p50="<<p50(gpu)<<" weather_p50="<<p50(weatherMs)
                <<" allocations="<<after.weatherPlanetarySolarRingAllocations-before.weatherPlanetarySolarRingAllocations
                <<" reuses="<<after.weatherPlanetarySolarRingReuses-before.weatherPlanetarySolarRingReuses
                <<" bytes="<<after.weatherPlanetarySolarRingBytes<<" waits="<<after.weatherPlanetarySolarRingWaits-before.weatherPlanetarySolarRingWaits<<"\n";
        }
        return 0;
    }
    if(!benchmark)return 0;
    light.sun.directional.directionToLight={0,.8f,.6f};
    if(!scene.SetLightingV1(light))return 1;
    r.SetVerificationReadbackEnabled(false);
    for(float coverage:{.25f,.65f,1.f}){
        cloud.densityParameters[3]=coverage;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return 1;
        for(unsigned run=0;run<4;++run){
            const bool cache=run==1||run==2;
            r.SetWeatherPlanetarySolarCacheV1(cache);
            struct Sample{std::uint64_t serial;double cpu,gpu=-1,weather=-1;};
            std::vector<Sample> samples;
            constexpr unsigned warm=4,measure=12,drain=6;
            const auto before=r.Diagnostics().weatherPlanetarySolarCacheBuilds;
            for(unsigned i=0;i<warm+measure+drain;++i){
                if(!pose(i))return 1;
                auto t0=Clock::now();
                if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
                double cpu=std::chrono::duration<double,std::milli>(Clock::now()-t0).count();
                const auto d=r.Diagnostics();
                if(d.weatherPlanetarySolarCacheActive!=cache||d.atmosphereJointSkyHistoryHit)return 1;
                if(i>=warm&&i<warm+measure)samples.push_back({d.lastSubmittedSerial,cpu});
                for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& q:samples){
                    const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=q.serial)continue;
                    if(t.scope==rhi::GpuTimestampScope::Frame)q.gpu=t.durationNanoseconds/1.e6;
                    if(t.scope==rhi::GpuTimestampScope::Weather)q.weather=t.durationNanoseconds/1.e6;
                }
            }
            std::vector<double> cpu,gpu,weatherMs;
            for(const auto& q:samples){if(q.gpu<=0||q.weather<=0||q.weather>q.gpu)return 1;cpu.push_back(q.cpu);gpu.push_back(q.gpu);weatherMs.push_back(q.weather);}
            std::cout<<"PRJOINTSOLAR TIMING coverage="<<coverage<<" run="<<run<<" cached="<<cache<<" samples="<<samples.size()
                <<" cpu_p50="<<p50(cpu)<<" frame_p50="<<p50(gpu)<<" weather_p50="<<p50(weatherMs)
                <<" weather_max="<<*std::max_element(weatherMs.begin(),weatherMs.end())
                <<" builds="<<r.Diagnostics().weatherPlanetarySolarCacheBuilds-before<<"\n";
        }
    }
    return 0;
}
static int NativeAerialAcceptance(bool vk,bool benchmark=false,bool cacheTest=false){
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"NativeAerialAcceptance");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=161,h=91;
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,{RendererProfileV1::NativeHorizonV1,true,true})){
        std::cerr<<r.LastError();return 1;
    }
    Scene scene;auto atmosphere=scene.AtmosphereV1();atmosphere.enabled=true;
    const auto earth=atmosphere.settings;
    auto& s=atmosphere.settings;
    s.rayleighScatteringPerMeter={0,0,0};s.mieScatteringPerMeter={0,0,0};
    s.mieExtinctionPerMeter={.0001f,.0002f,.0003f};s.mieScaleHeightMeters=1.e8f;
    s.ozoneAbsorptionPerMeter={0,0,0};s.groundAlbedo={0,0,0};
    auto lighting=scene.LightingV1();lighting.sun.enabled=false;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(lighting))return 1;
    auto mesh=Tile(false);
    MeshInstance tile{mesh};tile.world=math::Identity();tile.world.at(3,1)=100;
    auto id=scene.Add(tile);if(!id)return 1;
    r.SetProjection(math::PerspectiveFovRH(.7f,float(w)/h,1.f,20000.f));
    const auto half=[](const std::vector<std::uint8_t>& v,std::size_t i){
        unsigned b=unsigned(v[i])|(unsigned(v[i+1])<<8),e=(b>>10)&31,m=b&1023;
        double value=e==31?std::numeric_limits<double>::infinity():
            e?std::ldexp(1.+double(m)/1024,int(e)-15):std::ldexp(double(m),-24);
        return b&32768?-value:value;
    };
    const auto render=[&](bool enabled,std::vector<std::uint8_t>& img){
        if(!r.SetAtmosphericAerialPerspectiveV1(enabled)||!r.Render(scene)||!r.LastVerificationLinearHdrV1(img)||img.size()!=w*h*8){
            std::cerr<<"PRAERIAL render "<<r.LastError()<<"\n";return false;}
        if(r.Diagnostics().atmosphereAerialPerspectiveActive!=enabled)return false;
        for(std::size_t i=0;i<img.size();i+=8)for(unsigned c=0;c<3;++c)
            if(!std::isfinite(half(img,i+c*2))||half(img,i+c*2)<0)return false;
        return true;
    };
    const std::size_t center=(std::size_t(h/2)*w+w/2)*8;
    unsigned checks=0;
    std::vector<std::uint8_t> plain,filtered,repeat;
    for(float d:{100.f,1000.f,4000.f}){
        tile.world.at(0,0)=tile.world.at(1,1)=d*.15f;
        if(!scene.UpdateTransform(id,tile.world))return 1;
        r.SetView(math::LookAtRH({0,100,d},{0,100,0},{0,1,0}));
        if(!render(false,plain)||!render(true,filtered)||plain==filtered)return 1;
        double worst=0;
        for(unsigned c=0;c<3;++c){
            double a=half(plain,center+2*c),b=half(filtered,center+2*c);
            if(a<=0)return 1;
            double expected=std::exp(-double(s.mieExtinctionPerMeter[c])*d);
            worst=(std::max)(worst,std::abs(b/a-expected));
        }
        std::cout<<"PRAERIAL absorption distance="<<d<<" max_ratio_error="<<worst<<"\n";
        if(worst>.002)return 1;
        if(!render(true,repeat)||repeat!=filtered)return 1;
        if(!render(false,repeat)||repeat!=plain)return 1;
        checks+=3;
    }
    // Null medium is exactly transparent, even with a real opaque surface.
    s.mieExtinctionPerMeter={0,0,0};
    if(!scene.SetAtmosphereV1(atmosphere)||!render(false,plain)||!render(true,filtered)||plain!=filtered)return 1;
    ++checks;
    atmosphere.settings=earth;lighting.sun.enabled=true;
    lighting.sun.directional.illuminanceLux=9;lighting.sun.directional.directionToLight={0,1,0};
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(lighting)||!render(false,plain)||!render(true,filtered))return 1;
    horizon::Float3 t{},l{};
    if(!horizon::EvaluateAerialPerspectiveSegmentV1(earth,{0,earth.planetRadiusMeters+100,0},{0,0,-1},4000,{0,1,0},128,t,l))return 1;
    for(unsigned c=0;c<3;++c){
        const double a=half(plain,center+2*c),b=half(filtered,center+2*c);
        const double lower=a*t[c]+9*l[c];
        std::cout<<"PRAERIAL scattering ch="<<c<<" actual="<<b<<" single_scatter_reference="<<lower<<"\n";
        if(b<lower-.002||b>lower+.2)return 1;
    }
    // Sky pixels must not undergo a second atmosphere integration.
    for(std::size_t i:{std::size_t(0),std::size_t(w-1)*8,std::size_t((h-1)*w)*8})
        if(!std::equal(plain.begin()+i,plain.begin()+i+8,filtered.begin()+i))return 1;
    checks+=2;
    // PR-ATM-03A: combined opaque atmosphere/fog with a spectral oracle.
    horizon::WeatherEnvironmentV1 weather{};
    horizon::FogLayerV1 fog{};fog.id="joint_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={0,0,0,100,1500};
    const auto registry=horizon::MakeBuiltinWeatherRegistryV1();
    const auto litAtmosphere=atmosphere;const auto litLighting=lighting;
    const auto litImage=filtered;
    weather.fogLayers={fog};
    if(!scene.SetWeatherV1(weather,registry)||!render(true,repeat)||repeat!=litImage||
        r.Diagnostics().atmosphereAerialFogActive){
        std::cerr<<"PRAERIALFOG zero-density reference bypass failed\n";return 1;}

    ++checks;
    // With no Sun, all medium emission vanishes. Independent Beer-Lambert
    // reference for a known finite depth and two clipped overlapping layers.
    lighting.sun.enabled=false;
    s.rayleighScatteringPerMeter={0,0,0};s.mieScatteringPerMeter={0,0,0};
    s.mieExtinctionPerMeter={.0001f,.0002f,.0003f};s.mieScaleHeightMeters=1.e8f;
    s.ozoneAbsorptionPerMeter={0,0,0};s.groundAlbedo={0,0,0};
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(lighting)||
       !scene.SetWeatherV1({},registry)||!render(false,plain))return 1;
    fog.parameters[0]=.0003f;
    auto box=fog;box.id="bounded_fog";box.parameters={.0002f,0,0,0,10000};
    box.placement.bounded=true;box.placement.originMeters={0,100,2000};
    box.placement.localMinMeters={-1000,-1000,-500};box.placement.localMaxMeters={1000,1000,500};
    weather.fogLayers={fog,box};
    if(!r.SetAtmosphericAerialTransportCacheV1(true)||!scene.SetWeatherV1(weather,registry)||
       !render(true,filtered)||!r.Diagnostics().atmosphereAerialFogActive||
       r.Diagnostics().atmosphereAerialTransportCacheActive)return 1;
    const auto attenuation=[&](const std::vector<std::uint8_t>& img,double fogTau,const char* label){
        double err=0;
        for(unsigned c=0;c<3;++c){
            double a=half(plain,center+2*c),b=half(img,center+2*c);
            if(a<=0)return false;
            double expected=std::exp(-double(s.mieExtinctionPerMeter[c])*4000-fogTau);
            err=(std::max)(err,std::abs(b/a-expected));
        }
        std::cout<<"PRAERIALFOG "<<label<<" max_ratio_error="<<err<<"\n";
        return err<=.002;
    };
    if(!attenuation(filtered,.0003*1400+.0002*1000,"two_layers")||
       !render(true,repeat)||repeat!=filtered||r.Diagnostics().atmosphereAerialTransportCacheActive)return 1;
    checks+=2;
    box.placement.originMeters[2]=-2000;
    weather.fogLayers={fog,box};
    if(!scene.SetWeatherV1(weather,registry)||!render(true,repeat)||!attenuation(repeat,.0003*1400,"behind_surface"))return 1;
    ++checks;
    // A 32-way authored split (all nonzero) retains the same extinction.
    weather.fogLayers.clear();
    for(unsigned i=0;i<32;++i){auto layer=fog;layer.id="joint_split_"+std::to_string(i);layer.parameters[0]/=32.f;weather.fogLayers.push_back(layer);}
    if(!scene.SetWeatherV1(weather,registry)||!render(true,repeat)||!attenuation(repeat,.0003*1400,"32_layers"))return 1;
    ++checks;
    // Null atmosphere -> previous fog-only composition, independent of
    // surface depth. Only HDR16F rounding tolerance is allowed.
    s.mieExtinctionPerMeter={0,0,0};
    weather.fogLayers={fog};
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetWeatherV1(weather,registry)||
        !render(false,plain)||!render(true,filtered))return 1;
    double err=0,errSum=0,base=0;
    for(std::size_t i=0;i<plain.size();i+=8)for(unsigned c=0;c<3;++c){
        double x=half(plain,i+2*c),y=half(filtered,i+2*c),e=std::abs(x-y);
        err=(std::max)(err,e);errSum+=e;base+=x;
    }
    std::cout<<"PRAERIALFOG null_atmosphere max_abs="<<err<<" rel_l1="<<errSum/(std::max)(base,1.e-12)<<"\n";
    if(err>.0005||errSum/(std::max)(base,1.e-12)>1.e-5)return 1;
    ++checks;
    // Real scattering with authored fog: joint transport must change the
    // opaque surface; sky remains the prior fog-on-atmosphere composition.
    atmosphere=litAtmosphere;lighting=litLighting;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(lighting)||
        !render(false,plain)||!render(true,filtered)||filtered==plain||filtered==litImage)return 1;
    for(std::size_t i:{std::size_t(0),std::size_t(w-1)*8,std::size_t((h-1)*w)*8})
        if(!std::equal(plain.begin()+i,plain.begin()+i+8,filtered.begin()+i))return 1;
    auto halfFog=fog;halfFog.parameters[0]*=.5f;halfFog.id="half_a";
    auto otherHalf=halfFog;otherHalf.id="half_b";weather.fogLayers={halfFog,otherHalf};
    if(!scene.SetWeatherV1(weather,registry)||!render(true,repeat)||repeat!=filtered)return 1;
    checks+=2;
    std::cout<<"PRAERIALFOG joint opaque transport PASS\n";
    // PR-ATM-03B: real opaque surface below the planetary cloud shell.
    horizon::CloudLayerV1 cloud{};cloud.id="joint_planet";cloud.enabled=true;
    cloud.densityId=std::string(horizon::kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,1.f,12000,.85f,.0005f};
    cloud.lightingId=std::string(horizon::kCloudConstantLightV1);cloud.lightingParameters={.1f,.2f,.3f};
    cloud.placement.originMeters={0,-R,0};
    weather.fogLayers={fog};weather.cloudLayers={cloud};
    r.SetView(math::LookAtRH({0,7000,4000},{0,100,0},{0,1,0}));
    // Reject a displaced cloud planet instead of silently mixing coordinate systems.
    weather.cloudLayers[0].placement.originMeters[0]=20000;
    if(!scene.SetWeatherV1(weather,registry)||r.Render(scene)||
       r.LastError().find("co-located local planet")==std::string::npos)return 1;
    weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry)||!render(false,plain)||!render(true,filtered)||
        !r.Diagnostics().atmosphereAerialPlanetaryActive||!r.Diagnostics().atmosphereAerialFogActive||
        r.Diagnostics().atmosphereAerialTransportCacheActive)return 1;
    if(std::equal(plain.begin()+center,plain.begin()+center+8,filtered.begin()+center))return 1;
    std::cout<<"PRAERIALPLANET lit joint center="<<half(filtered,center)<<","<<half(filtered,center+2)<<","<<half(filtered,center+4)<<"\n";
    if(!render(true,repeat)||repeat!=filtered)return 1;
    // Sky rays continue to use the established planetary weather shader.
    double skyMax=0;
    for(std::size_t i:{std::size_t(0),std::size_t(w-1)*8,std::size_t((h-1)*w)*8})
        for(unsigned c=0;c<3;++c)skyMax=(std::max)(skyMax,std::abs(half(plain,i+2*c)-half(filtered,i+2*c)));
    if(skyMax>.0005)return 1;
    std::cout<<"PRAERIALPLANET sky corner max_abs="<<skyMax<<"\n";
    checks+=3;
    // Empty cloud recovers the atmosphere+fog result at opaque depth.
    weather.cloudLayers.clear();
    if(!scene.SetWeatherV1(weather,registry)||!render(true,plain))return 1;
    cloud.densityParameters[3]=0;weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry)||!render(true,repeat)||
        !std::equal(plain.begin()+center,plain.begin()+center+8,repeat.begin()+center))return 1;
    ++checks;
    // Null atmospheric medium must be byte-identical to existing planetary
    // fog/cloud transport, including opaque and sky rays.
    cloud.densityParameters[3]=1;weather.cloudLayers={cloud};
    s.rayleighScatteringPerMeter={0,0,0};s.mieScatteringPerMeter={0,0,0};
    s.mieExtinctionPerMeter={0,0,0};s.ozoneAbsorptionPerMeter={0,0,0};
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetWeatherV1(weather,registry)||
        !render(false,plain)||!render(true,repeat))return 1;
    double cloudMax=0,cloudSum=0,cloudBase=0;
    for(std::size_t i=0;i<plain.size();i+=8)for(unsigned c=0;c<3;++c){
        double x=half(plain,i+2*c),y=half(repeat,i+2*c),e=std::abs(x-y);
        cloudMax=(std::max)(cloudMax,e);cloudSum+=e;cloudBase+=x;
    }
    std::cout<<"PRAERIALPLANET null_atmosphere exact="<<(plain==repeat)<<" max_abs="<<cloudMax<<" rel_l1="<<cloudSum/(std::max)(cloudBase,1.e-12)<<"\n";
    if(cloudMax>.0005||cloudSum/(std::max)(cloudBase,1.e-12)>1.e-5)return 1;
    ++checks;
    // Independent spectral Beer-Lambert test through a nonempty shell.
    // Dark cloud/fog absorb only, so the combined / weather-only ratio
    // must be exp(-atmospheric extinction * finite surface distance).
    lighting.sun.enabled=false;
    cloud.lightingParameters={0,0,0};weather.cloudLayers={cloud};
    s.mieExtinctionPerMeter={.00002f,.00004f,.00006f};s.mieScaleHeightMeters=1.e8f;
    if(!scene.SetLightingV1(lighting)||!scene.SetAtmosphereV1(atmosphere)||
        !scene.SetWeatherV1(weather,registry)||!render(false,plain)||!render(true,repeat))return 1;
    const double path=std::hypot(6900.,4000.);
    double ratioError=0;
    for(unsigned c=0;c<3;++c){
        const double a=half(plain,center+2*c),b=half(repeat,center+2*c);
        if(a<=0)return 1;
        ratioError=(std::max)(ratioError,std::abs(b/a-std::exp(-double(s.mieExtinctionPerMeter[c])*path)));
    }
    std::cout<<"PRAERIALPLANET shell_absorption max_ratio_error="<<ratioError<<"\n";
    if(ratioError>.003)return 1;
    ++checks;
    // Restore physical atmosphere and full procedural solar cloud lighting.
    atmosphere=litAtmosphere;lighting=litLighting;
    cloud.lightingId=std::string(horizon::kCloudBroadLightV1);cloud.lightingParameters={.95f,.35f,.4f};
    weather.cloudLayers={cloud};
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(lighting)||!scene.SetWeatherV1(weather,registry)||
       !render(true,filtered)||!render(true,repeat)||repeat!=filtered)return 1;
    ++checks;
    r.SetView(math::LookAtRH({0,100,4000},{0,100,0},{0,1,0}));
    if(!r.SetAtmosphericAerialTransportCacheV1(false)||!scene.SetWeatherV1({},registry)||
       !render(true,repeat)||repeat!=litImage)return 1;
    filtered=litImage;
    ++checks;
    std::cout<<"PRAERIALPLANET joint opaque transport PASS\n";
    std::cout<<"PRAERIAL checks="<<checks<<" PASS\n";
    if(cacheTest){
        const auto initialWorld=tile.world;
        const auto initialLighting=lighting;
        const auto initialAtmosphere=atmosphere;
        unsigned cw=w,ch=h;
        const auto compare=[&](const std::vector<std::uint8_t>& a,const std::vector<std::uint8_t>& b,const char* label){
            if(a.size()!=b.size()||a.size()!=std::size_t(cw)*ch*8)return false;
            double abs=0,sum=0,base=0;
            std::size_t unequal=0;
            for(std::size_t i=0;i<a.size();i+=8)for(unsigned c=0;c<3;++c){
                const double x=half(a,i+2*c),y=half(b,i+2*c);
                if(!std::isfinite(x)||!std::isfinite(y)||x<0||y<0)return false;
                double e=std::abs(x-y);abs=(std::max)(abs,e);sum+=e;base+=std::abs(x);unequal+=x!=y;
            }
            const double rel=sum/(std::max)(base,1e-12);
            std::cout<<"PRAERIALCACHE "<<label<<" exact="<<(a==b)<<" unequal="<<unequal<<" max_abs="<<abs<<" rel_l1="<<rel<<"\n";
            return abs<=.0005&&rel<=1.e-5;
        };
        const auto setTrack=[&](unsigned track){
            tile.world=initialWorld;
            if(benchmark)tile.world.at(0,0)=tile.world.at(1,1)=8000;
            lighting=initialLighting;atmosphere=initialAtmosphere;
            if(track==1)tile.world.at(3,2)=1300;
            if(track==2){lighting.sun.directional.illuminanceLux=3;lighting.sun.directional.color={.7f,.8f,1};}
            if(track==3)tile.world.at(3,0)=40000;
            if(track==4)lighting.sun.directional.directionToLight={0,.6f,.8f};
            if(track==5)atmosphere.settings.rayleighScaleHeightMeters*=1.2f;
            if(track==6)lighting.sun.enabled=false;
            if(!scene.UpdateTransform(id,tile.world)||!scene.SetLightingV1(lighting)||!scene.SetAtmosphereV1(atmosphere))return false;
            const float x=track==7||track==8?20.f:0.f;
            const float y=track==9?110.f:100.f;
            const float tx=track==7?0.f:x;
            r.SetView(math::LookAtRH({x,y,4000},{tx,y,0},{0,1,0}));
            r.SetProjection(math::PerspectiveFovRH(track==10?.75f:.7f,float(cw)/ch,1.f,20000.f));
            return true;
        };
        if(benchmark){
            if(!r.Resize(1920,1080))return 1;
            cw=1920;ch=1080;
            r.SetProjection(math::PerspectiveFovRH(.7f,1920.f/1080.f,1.f,20000.f));
        }
        const auto capture=[&](std::vector<std::uint8_t>& out){
            if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(out)){
                std::cerr<<"PRAERIALCACHE render "<<r.LastError()<<"\n";return false;}
            return true;
        };
        std::vector<std::uint8_t> refs[11],out;
        if(!r.SetAtmosphericAerialTransportCacheV1(false))return 1;
        for(unsigned i=0;i<11;++i)if(!setTrack(i)||!capture(refs[i]))return 1;
        if(!setTrack(0)||!r.SetAtmosphericAerialTransportCacheV1(true))return 1;
        auto builds=r.Diagnostics().atmosphereAerialTransportCacheBuilds;
        if(!capture(out)||r.Diagnostics().atmosphereAerialTransportCacheActive||!compare(refs[0],out,"cold_reference"))return 1;
        if(!capture(out)||!r.Diagnostics().atmosphereAerialTransportCacheActive||r.Diagnostics().atmosphereAerialTransportCacheHit||
           r.Diagnostics().atmosphereAerialTransportCacheBuilds!=++builds||!compare(refs[0],out,"build")){
            std::cerr<<"PRAERIALCACHE build active="<<r.Diagnostics().atmosphereAerialTransportCacheActive<<" builds="<<r.Diagnostics().atmosphereAerialTransportCacheBuilds<<" expected="<<builds<<" error="<<r.LastError()<<"\n";return 1;}
        for(unsigned track:{0u,1u,2u,3u,8u,0u}){
            if(!setTrack(track)||!capture(out)||!r.Diagnostics().atmosphereAerialTransportCacheHit||
                r.Diagnostics().atmosphereAerialTransportCacheBuilds!=builds||!compare(refs[track],out,"depth_or_lighting_change"))return 1;
        }
        for(unsigned track:{4u,5u,6u,7u,9u,10u,0u}){
            if(!setTrack(track)||!capture(out)||r.Diagnostics().atmosphereAerialTransportCacheActive||
                !compare(refs[track],out,"key_miss"))return 1;
            if(!capture(out)||!r.Diagnostics().atmosphereAerialTransportCacheActive||
                r.Diagnostics().atmosphereAerialTransportCacheBuilds!=++builds||!compare(refs[track],out,"rebuild"))return 1;
            if(!capture(out)||!r.Diagnostics().atmosphereAerialTransportCacheHit||!compare(refs[track],out,"hit"))return 1;
        }
        std::cout<<"PRAERIALCACHE "<<cw<<"x"<<ch<<" checks=29 builds="<<builds<<" bytes="<<r.Diagnostics().atmosphereAerialTransportCacheBytes<<" PASS\n";
        if(!benchmark){
            // Refresh is opt-in and must never chase a moving depth field.
            if(!r.SetAtmosphericAerialCacheRefreshV1(true))return 1;
            auto refreshes=r.Diagnostics().atmosphereAerialTransportCacheRefreshes;
            for(unsigned i=0;i<12;++i){
                const unsigned track=i%2?1:0;
                if(!setTrack(track)||!capture(out)||!compare(refs[track],out,"moving_depth")||
                    r.Diagnostics().atmosphereAerialTransportCacheBuilds!=builds||
                    r.Diagnostics().atmosphereAerialTransportCacheRefreshes!=refreshes)return 1;
            }
            // Stop on a permanently changed depth field. A single refresh
            // occurs at the settled key, then all frames reuse the atlas.
            if(!setTrack(1))return 1;
            for(unsigned i=0;i<12;++i){
                if(!capture(out)||!compare(refs[1],out,"settled_depth"))return 1;
                const auto d=r.Diagnostics();
                if(d.atmosphereAerialTransportCacheBuilds>builds+1||
                    d.atmosphereAerialTransportCacheRefreshes>refreshes+1)return 1;
            }
            if(r.Diagnostics().atmosphereAerialTransportCacheBuilds!=++builds||
                r.Diagnostics().atmosphereAerialTransportCacheRefreshes!=refreshes+1||
                !r.Diagnostics().atmosphereAerialTransportCacheHit)return 1;
            std::cout<<"PRAERIALCACHE settled refresh exactly once, moving refresh zero PASS\n";
            // Resize invalidates the complete atlas without using stale depths.
            if(!r.Resize(163,93)||!r.Render(scene)||r.Diagnostics().atmosphereAerialTransportCacheActive||
                !r.Render(scene)||!r.Diagnostics().atmosphereAerialTransportCacheActive||
                r.Diagnostics().atmosphereAerialTransportCacheBuilds!=builds+1)return 1;
            return 0;
        }
        r.SetVerificationReadbackEnabled(false);
        for(unsigned run=0;run<4;++run){
            const bool cached=run==1||run==2;
            if(!r.SetAtmosphericAerialTransportCacheV1(cached))return 1;
            struct Sample{std::uint64_t serial;double gpu=-1,weather=-1;};
            std::vector<Sample> samples;
            Sample cold{},build{};
            constexpr unsigned warm=5,measure=16,drain=6;
            for(unsigned i=0;i<warm+measure+drain;++i){
                if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
                auto d=r.Diagnostics();
                if(i>=warm&&d.atmosphereAerialTransportCacheHit!=cached)return 1;
                if(run==1&&i==0)cold.serial=d.lastSubmittedSerial;
                if(run==1&&i==1)build.serial=d.lastSubmittedSerial;
                if(i>=warm&&i<warm+measure)samples.push_back({d.lastSubmittedSerial});
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& t=d.gpuTimestampResults[j];
                    const auto record=[&](Sample& q){
                        if(t.submissionSerial!=q.serial)return;
                        if(t.scope==rhi::GpuTimestampScope::Frame)q.gpu=t.durationNanoseconds/1.e6;
                        if(t.scope==rhi::GpuTimestampScope::Weather)q.weather=t.durationNanoseconds/1.e6;
                    };
                    for(auto& q:samples)record(q);
                    if(run==1){record(cold);record(build);}
                }
            }
            std::vector<double> gpu,weather;
            for(const auto& q:samples){if(q.gpu<=0||q.weather<=0||q.weather>q.gpu)return 1;gpu.push_back(q.gpu);weather.push_back(q.weather);}
            if(run==1){
                if(cold.weather<=0||build.weather<=0)return 1;
                std::cout<<"PRAERIALCACHE COLD reference_ms="<<cold.weather<<" build_composite_ms="<<build.weather<<"\n";
            }
            std::cout<<"PRAERIALCACHE TIMING run="<<run<<" cached="<<cached<<" samples="<<samples.size()
                <<" frame_p50="<<p50(gpu)<<" weather_p50="<<p50(weather)
                <<" weather_max="<<*std::max_element(weather.begin(),weather.end())<<"\n";
        }
        return 0;
    }
    if(benchmark){
        // Benchmark the actual full-screen opaque depth path, native1080p,
        // no verification readback, serial-matched GPU scopes.
        r.SetVerificationReadbackEnabled(false);
        if(!r.Resize(1920,1080))return 1;
        r.SetProjection(math::PerspectiveFovRH(.7f,1920.f/1080.f,1.f,20000.f));
        tile.world.at(0,0)=tile.world.at(1,1)=8000;
        if(!scene.UpdateTransform(id,tile.world))return 1;
        // Four A/B/B/A runs counter order/thermal drift.
        for(unsigned run=0;run<4;++run){
            const bool enabled=run==1||run==2;
            if(!r.SetAtmosphericAerialPerspectiveV1(enabled))return 1;
            struct Sample{std::uint64_t serial;double cpu,gpu=-1,weather=-1;};
            std::vector<Sample> samples;
            constexpr unsigned warm=4,measure=12,drain=6;
            for(unsigned i=0;i<warm+measure+drain;++i){
                auto start=Clock::now();
                if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
                const double cpu=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                auto d=r.Diagnostics();
                if(d.atmosphereAerialPerspectiveActive!=enabled)return 1;
                if(i>=warm&&i<warm+measure)samples.push_back({d.lastSubmittedSerial,cpu});
                for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& q:samples){
                    const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=q.serial)continue;
                    if(t.scope==rhi::GpuTimestampScope::Frame)q.gpu=t.durationNanoseconds/1.e6;
                    if(t.scope==rhi::GpuTimestampScope::Weather)q.weather=t.durationNanoseconds/1.e6;
                }
            }
            std::vector<double> cpu,gpu,weather;
            for(const auto& q:samples){
                if(q.gpu<=0||q.weather<=0||q.weather>q.gpu)return 1;
                cpu.push_back(q.cpu);gpu.push_back(q.gpu);weather.push_back(q.weather);
            }
            std::sort(gpu.begin(),gpu.end());std::sort(weather.begin(),weather.end());
            std::cout<<"PRAERIAL native1080p run="<<run<<" enabled="<<enabled<<" samples="<<samples.size()
                <<" cpu_p50="<<p50(cpu)<<" frame_p50="<<p50(gpu)<<" frame_p95="<<gpu.back()
                <<" weather_p50="<<p50(weather)<<" weather_p95="<<weather.back()<<"\n";
        }
    }
    return 0;
}


static int NativeCutoutBenchmark(bool vk){
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    _putenv_s("BLACK_ENGINE_GPU_SHADOW_TIMING","1");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"NativeCutoutBenchmark");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=1920,h=1080;
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,{RendererProfileV1::NativeHorizonV1,true,true})){
        std::cerr<<r.LastError()<<"\n";return 1;}
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,100000.f));
    r.SetView(math::LookAtRH({0,0,12},{0,0,0},{0,1,0}));
    Scene scene;
    auto atm=scene.AtmosphereV1();atm.enabled=true;
    auto light=scene.LightingV1();light.sun.enabled=true;light.sun.directional.directionToLight={.6f,0,.8f};
    light.sun.directional.illuminanceLux=9;
    if(!scene.SetAtmosphereV1(atm)||!scene.SetLightingV1(light))return 1;
    auto base=Tile(false);
    auto receiver=MeshInstance{base};receiver.world=math::Identity();receiver.world.at(0,0)=20;receiver.world.at(1,1)=20;
    if(!scene.Add(receiver))return 1;
    std::array<std::shared_ptr<MeshData>,4> masks;
    for(unsigned mode=0;mode<4;++mode){
        masks[mode]=Tile(false);
        auto m=std::make_shared<horizon::MaterialAssetV1>(*masks[mode]->material);
        m->alphaMode=horizon::AlphaModeV1::Mask;m->alphaCutoff=.5f;
        m->baseColor.rgba[3]=0;m->baseColor.rgba[11]=0;
        m->wrapU=mode&1?horizon::TextureAddressV1::Repeat:horizon::TextureAddressV1::Clamp;
        m->wrapV=mode&2?horizon::TextureAddressV1::Repeat:horizon::TextureAddressV1::Clamp;
        masks[mode]->material=m;
        masks[mode]->texcoords0={{-.25f,1.25f},{1.25f,1.25f},{1.25f,-.25f},{-.25f,-.25f}};
    }
    std::vector<EntityHandle> ids;std::vector<MeshInstance> insts;
    for(unsigned i=0;i<256;++i){
        MeshInstance m{base};m.world=math::Identity();
        m.world.at(0,0)=.62f;m.world.at(1,1)=.62f;
        m.world.at(3,0)=(float(i%16)-7.5f)*.57f;
        m.world.at(3,1)=(float(i/16)-7.5f)*.57f;
        m.world.at(3,2)=1.f+float(i%3)*.15f;
        auto id=scene.Add(m);if(!id)return 1;ids.push_back(id);insts.push_back(m);
    }
    std::map<std::uint64_t,std::array<std::optional<std::uint64_t>,2>> times;
    const auto collect=[&](){
        const auto d=r.Diagnostics();if(!d.gpuTimingAvailable)return false;
        for(unsigned k=0;k<d.gpuTimestampCount;++k){
            const auto& t=d.gpuTimestampResults[k];
            if(t.scope!=rhi::GpuTimestampScope::Frame&&t.scope!=rhi::GpuTimestampScope::SunShadow)continue;
            auto& value=times[t.submissionSerial][t.scope==rhi::GpuTimestampScope::SunShadow?1:0];
            if(value.has_value())return false;
            value=t.durationNanoseconds;
        }return true;
    };
    const auto frame=[&](){if(!r.Render(scene)){std::cerr<<r.LastError()<<"\n";return false;}return collect();};
    std::vector<std::uint8_t> opaqueHdr,mixedHdr,hdr;
    for(unsigned type=0;type<2;++type){
        if(type)for(unsigned i=0;i<ids.size();++i){
            // Interleaved opaque/cutout, all four sampler variants.
            if(i%2==0){insts[i].mesh=masks[(i/2)%4];if(!scene.Update(ids[i],insts[i]))return 1;}
        }
        r.SetVerificationReadbackEnabled(true);r.InvalidateSunShadowCacheV1();
        if(!frame()||!r.LastVerificationLinearHdrV1(hdr)||hdr.size()!=std::size_t(w)*h*8)return 1;
        auto& reference=type?mixedHdr:opaqueHdr;reference=hdr;
        if(type&&reference==opaqueHdr)return 1;
        if(!frame()||!r.LastVerificationLinearHdrV1(hdr)||hdr!=reference||r.Diagnostics().sunClipmapPagesDrawn)return 1;
        for(unsigned force=0;force<2;++force){
            r.SetVerificationReadbackEnabled(false);
            std::vector<std::uint64_t> serials;std::vector<double> draws,pages,prep,cpu;
            for(unsigned f=0;f<32;++f){
                if(force)r.InvalidateSunShadowCacheV1();
                const auto start=Clock::now();if(!frame())return 1;
                auto d=r.Diagnostics();
                if((force&&(!d.sunShadowDraws||!d.sunClipmapPagesDrawn))||
                   (!force&&(d.sunShadowDraws||d.sunClipmapPagesDrawn)))return 1;
                if(f>=8){serials.push_back(d.lastSubmittedSerial);draws.push_back(d.sunShadowDraws);
                    pages.push_back(d.sunClipmapPagesDrawn);prep.push_back(double(d.sunShadowPrepareNs)/1.e6);
                    cpu.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());}
            }
            r.SetVerificationReadbackEnabled(true);
            if(!frame()||!r.LastVerificationLinearHdrV1(hdr)||hdr!=reference)return 1;
            for(unsigned drain=0;drain<8;++drain){
                bool ready=true;for(auto serial:serials){auto it=times.find(serial);
                    if(it==times.end()||!it->second[0]||!it->second[1]){ready=false;break;}}
                if(ready)break;if(!frame())return 1;
            }
            std::vector<double> shadow,full;
            for(auto serial:serials){auto it=times.find(serial);
                if(it==times.end()||!it->second[0]||!it->second[1]||!*it->second[0]||
                   *it->second[1]>*it->second[0]){std::cerr<<"S31 missing/invalid timestamp "<<serial<<"\n";return 1;}
                full.push_back(double(*it->second[0])/1.e6);shadow.push_back(double(*it->second[1])/1.e6);}
            std::sort(shadow.begin(),shadow.end());
            std::cout<<"S31 native=1920x1080 casters=257 cutout="<<(type?128:0)<<" force="<<force
                <<" samples="<<serials.size()<<" shadow_p50_ms="<<p50(shadow)<<" shadow_p95_ms="<<shadow[22]
                <<" frame_p50_ms="<<p50(full)<<" draws_p50="<<p50(draws)<<" pages_p50="<<p50(pages)
                <<" prepare_cpu_p50_ms="<<p50(prep)<<" render_cpu_p50_ms="<<p50(cpu)<<" hdr=exact\n";
        }
    }
    // Address-only material replacement must invalidate retained coverage.
    auto changed=std::make_shared<MeshData>(*insts[0].mesh);
    auto mat=std::make_shared<horizon::MaterialAssetV1>(*changed->material);
    mat->wrapU=horizon::TextureAddressV1::Repeat;mat->wrapV=horizon::TextureAddressV1::Repeat;
    changed->material=mat;insts[0].mesh=changed;
    if(!scene.Update(ids[0],insts[0])||!frame()||!r.Diagnostics().sunClipmapPagesDrawn||
       !r.LastVerificationLinearHdrV1(hdr)||hdr==mixedHdr)return 1;
    const auto edited=hdr;r.InvalidateSunShadowCacheV1();
    if(!frame()||!r.LastVerificationLinearHdrV1(hdr)||hdr!=edited)return 1;
    insts[0].mesh=masks[0];if(!scene.Update(ids[0],insts[0])||!frame()||
       !r.LastVerificationLinearHdrV1(hdr)||hdr!=mixedHdr)return 1;
    std::cout<<"S31 native_sampler_edit_invalidation=PASS\n";return 0;
}


static int NativeBlackMeshSourceAcceptance(bool vk,bool allow=true,bool fullResolution=false,bool clusterRaster=false){
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"NativeBlackMeshSourceAcceptance");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    const unsigned w=fullResolution?1920:321,h=fullResolution?1080:181;const auto api=vk?rhi::Api::Vulkan:rhi::Api::Direct3D;
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    RendererOptionsV1 options{RendererProfileV1::NativeHorizonV1,true,true};options.nativeBlackMeshSourceTriangleBudget=allow?2:0;options.nativeBlackMeshClusterRaster=clusterRaster;
    if(!r.Initialize(hwnd,w,h,api,options)){std::cerr<<r.LastError()<<"\n";return 1;}
    Scene scene;auto light=scene.LightingV1();light.sun.enabled=true;
    light.sun.directional.directionToLight={.8f,0,.6f};light.sun.directional.illuminanceLux=9;
    if(!scene.SetLightingV1(light))return 1;
    auto mesh=Tile(false);
    MeshInstance receiver{mesh};receiver.world=math::Identity();receiver.world.at(0,0)=4;receiver.world.at(1,1)=4;
    auto receiverId=scene.Add(receiver);if(!receiverId)return 1;
    MeshInstance caster{mesh};caster.world=math::Identity();caster.world.at(3,0)=3.2f;caster.world.at(3,2)=2.4f;
    auto casterId=scene.Add(caster);if(!casterId)return 1;
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,100000.f));
    r.SetView(math::LookAtRH({0,0,4},{0,0,0},{0,1,0}));
    std::vector<horizon::LocalLightV1> lights(1);lights[0].position={0,0,1};lights[0].radius=3;lights[0].intensityCandela=2;
    if(!scene.SetLocalLightsV1(lights))return 1;
    unsigned checks=0;
    auto capture=[&](std::vector<std::uint8_t>& img,unsigned expected,const char* label){
        if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(img)||img.size()!=std::size_t(w)*h*8){
            std::cerr<<"S32 "<<label<<" "<<r.LastError()<<"\n";return false;}
        const auto d=r.Diagnostics();
        if(d.nativeBlackMeshSourceFallbackEntities!=expected||d.nativeBlackMeshSourceFallbackTriangles!=2u*expected||
           d.blackMeshLodEntities!=0||d.blackMeshLodAtlasClusters!=0||d.localLightCount!=1||!d.blackHorizonLitDrawCalls||
           d.nativeBlackMeshClusterRasterEntities!=(clusterRaster?expected:0)||
           d.nativeBlackMeshClusterRasterClusters!=(clusterRaster?expected:0)||
           d.nativeBlackMeshClusterRasterVertices!=(clusterRaster?4u*expected:0)){
            std::cerr<<"S32 unexpected fallback/lighting diagnostics "<<label<<"\n";return false;}
        ++checks;std::cout<<"S32 "<<label<<" fallback="<<expected<<" pages="<<d.sunClipmapPagesDrawn<<"\n";return true;
    };
    std::vector<std::uint8_t> ref,a,b,moved,noCaster;
    if(!capture(ref,0,"ordinary")||!scene.SetBlackMeshLodEnabled(casterId,true))return 1;
    if(!allow){
        if(r.Render(scene)||r.LastError().find("requires explicit source fallback budget")==std::string::npos)return 1;
        ++checks;
        if(!scene.SetBlackMeshLodEnabled(casterId,false)||!capture(b,0,"default_recovery")||b!=ref)return 1;
        std::cout<<"S32 default_opt_in_required checks="<<checks<<" PASS\n";return 0;
    }
    if(!capture(a,1,"source_fallback")||a!=ref)return 1;
    if(!capture(b,1,"stationary")||b!=ref||r.Diagnostics().sunClipmapPagesDrawn)return 1;
    r.InvalidateSunShadowCacheV1();
    if(!capture(b,1,"cold")||b!=ref||!r.Diagnostics().sunClipmapPagesDrawn)return 1;
    if(!scene.SetBlackMeshLodEnabled(receiverId,true)||r.Render(scene)||
       r.LastError().find("source triangle budget exceeded")==std::string::npos)return 1;
    ++checks;std::cout<<"S32 budget_exceeded rejected\n";
    if(!scene.SetBlackMeshLodEnabled(receiverId,false)||!capture(b,1,"budget_recovery")||b!=ref)return 1;
    auto movedWorld=caster.world;movedWorld.at(3,1)=1.5f;
    if(!scene.UpdateTransform(casterId,movedWorld)||!capture(moved,1,"move")||moved==ref)return 1;
    r.InvalidateSunShadowCacheV1();
    if(!capture(b,1,"move_cold")||b!=moved)return 1;
    if(!scene.UpdateTransform(casterId,caster.world)||!capture(b,1,"move_restored")||b!=ref)return 1;
    if(!scene.Remove(casterId)||!capture(noCaster,0,"remove")||noCaster==ref)return 1;
    unsigned changed=0;for(std::size_t i=0;i<ref.size();i+=8)
        if(!std::equal(ref.begin()+i,ref.begin()+i+6,noCaster.begin()+i))++changed;
    if(changed<100)return 1;
    casterId=scene.Add(caster);if(!casterId||!scene.SetBlackMeshLodEnabled(casterId,true)||
       !capture(b,1,"readd")||b!=ref)return 1;
    if(!scene.SetBlackMeshLodEnabled(casterId,false)||!capture(b,0,"disable_fallback")||b!=ref)return 1;
    auto visible=caster.world;visible.at(3,0)=.6f;visible.at(3,2)=.7f;
    std::vector<std::uint8_t> visibleRef;
    if(!scene.UpdateTransform(casterId,visible)||!capture(visibleRef,0,"visible_ordinary")||visibleRef==ref||
       !scene.SetBlackMeshLodEnabled(casterId,true)||!capture(b,1,"visible_source")||b!=visibleRef)return 1;
    auto unsupported=std::make_shared<MeshData>(*mesh);
    auto mask=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
    mask->alphaMode=horizon::AlphaModeV1::Mask;mask->baseColor.rgba[3]=0;unsupported->material=mask;
    MeshInstance replacement{unsupported};replacement.world=visible;
    if(!scene.Update(casterId,replacement)||r.Render(scene)||
       r.LastError().find("source fallback requires ordinary opaque textured PBR")==std::string::npos)return 1;
    ++checks;std::cout<<"S32 unsupported_material rejected\n";
    replacement.mesh=mesh;
    if(!scene.Update(casterId,replacement)||!capture(b,1,"material_recovery")||b!=visibleRef)return 1;
    std::cout<<"S32 resolution="<<w<<"x"<<h<<" checks="<<checks<<" offscreen_shadow_changed_pixels="<<changed<<" PASS\n";
    return 0;
}



static bool NativeClusterRasterOracle(const MeshData& source){
    mesh::ClusteredMesh clusters;
    if(!mesh::BuildClusters(source,clusters)||clusters.clusters.size()<2)return false;
    MeshData packed;
    if(!mesh::PackNativeClusterRasterV1(source,clusters,packed)||packed.material!=source.material||
       packed.indices.size()!=source.indices.size())return false;
    unsigned changed=0;
    for(std::size_t i=0;i<source.indices.size();++i){
        const auto a=source.indices[i],b=packed.indices[i];
        if(std::memcmp(&source.vertices[a],&packed.vertices[b],sizeof(MeshVertex))||
           source.normals[a]!=packed.normals[b]||source.texcoords0[a]!=packed.texcoords0[b]||
           source.tangents[a]!=packed.tangents[b])return false;
        changed+=a!=b;
    }
    if(!changed)return false;
    const auto reference=packed.indices;
    auto invalid=clusters;invalid.sourceTriangleIds[1]=invalid.sourceTriangleIds[0];
    if(mesh::PackNativeClusterRasterV1(source,invalid,packed)||packed.indices!=reference)return false;
    invalid=clusters;invalid.normals[0][0]+=.25f;
    if(mesh::PackNativeClusterRasterV1(source,invalid,packed)||packed.indices!=reference)return false;
    invalid=clusters;invalid.texcoords0[0][0]+=.25f;
    if(mesh::PackNativeClusterRasterV1(source,invalid,packed)||packed.indices!=reference)return false;
    invalid=clusters;invalid.tangents[0][3]*=-1;
    if(mesh::PackNativeClusterRasterV1(source,invalid,packed)||packed.indices!=reference)return false;
    invalid=clusters;invalid.indices[0]=UINT16_MAX;
    if(mesh::PackNativeClusterRasterV1(source,invalid,packed)||packed.indices!=reference)return false;
    auto multi=source;multi.triangleMaterialIds.assign(source.indices.size()/3,1);multi.triangleMaterialIds[1]=2;
    if(!mesh::BuildClusters(multi,invalid)||mesh::PackNativeClusterRasterV1(multi,invalid,packed)||packed.indices!=reference)return false;
    std::cout<<"S38 cluster_oracle corners="<<source.indices.size()<<" remapped="<<changed
             <<" clusters="<<clusters.clusters.size()<<" negative_cases=6 PASS\n";return true;
}

static int NativeShadowRangesAcceptance(bool vk,bool native1080=false,bool hierarchy=false,bool adaptive=false,bool clusterRaster=false){
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"NativeShadowRangesAcceptance");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    const unsigned w=native1080?1920:321,h=native1080?1080:181;
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    RendererOptionsV1 options{RendererProfileV1::NativeHorizonV1,true,true};
    options.nativeBlackMeshSourceTriangleBudget=512;options.nativeBlackMeshShadowSourceRanges=true;options.nativeBlackMeshShadowSourceHierarchy=hierarchy;options.nativeBlackMeshShadowSourceAdaptive=adaptive;options.nativeBlackMeshClusterRaster=clusterRaster;
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,options)){std::cerr<<r.LastError()<<"\n";return 1;}
    Scene scene;
    auto light=scene.LightingV1();light.sun.enabled=true;light.sun.directional.directionToLight={.6f,0,.8f};light.sun.directional.illuminanceLux=9;
    if(!scene.SetLightingV1(light))return 1;
    auto tile=Tile(false);
    auto mesh=std::make_shared<MeshData>();
    mesh->material=tile->material;
    // Eight spatially separated contiguous 64-triangle ranges in source order.
    for(unsigned group=0;group<8;++group)for(unsigned quad=0;quad<32;++quad){
        const auto base=static_cast<std::uint32_t>(mesh->vertices.size());
        const float cx=(float(group%4)-1.5f)*5.0f+(float(quad%8)-3.5f)*.25f;
        const float cy=(float(group/4)-.5f)*5.0f+(float(quad/8)-1.5f)*.25f;
        for(auto v:tile->vertices){v.position[0]=cx+v.position[0]*.23f;v.position[1]=cy+v.position[1]*.23f;mesh->vertices.push_back(v);}
        for(auto i:tile->indices)mesh->indices.push_back(base+i);
        mesh->normals.insert(mesh->normals.end(),tile->normals.begin(),tile->normals.end());
        mesh->tangents.insert(mesh->tangents.end(),tile->tangents.begin(),tile->tangents.end());
        mesh->texcoords0.insert(mesh->texcoords0.end(),tile->texcoords0.begin(),tile->texcoords0.end());
    }
    if(clusterRaster&&!NativeClusterRasterOracle(*mesh))return 1;
    MeshInstance plane{tile};plane.world=math::Identity();plane.world.at(0,0)=24;plane.world.at(1,1)=24;
    if(!scene.Add(plane))return 1;
    MeshInstance caster{mesh};caster.world=math::Identity();caster.world.at(3,2)=1.5f;
    auto id=scene.Add(caster);if(!id)return 1;
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,100000.f));
    std::vector<std::uint8_t> ref,actual;
    unsigned checks=0;std::uint64_t submitted=0,omitted=0,tests=0,rejected=0;
    const auto capture=[&](std::vector<std::uint8_t>& image){
        if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(image)||image.size()!=std::size_t(w)*h*8){
            std::cerr<<r.LastError()<<"\n";return false;}return true;};
    for(unsigned track=0;track<4;++track){
        auto world=caster.world;
        if(track==2){world.at(3,0)=.7f;world.at(0,0)=-1;world.at(1,0)=.2f;}
        if(track==3){world.at(3,1)=.65f;light.sun.directional.directionToLight={.8f,0,.6f};}
        if(!scene.UpdateTransform(id,world)||!scene.SetLightingV1(light))return 1;
        const float x=track==1?4.f:0.f;
        r.SetView(math::LookAtRH({x,0,12},{x,0,0},{0,1,0}));
        if(!scene.SetBlackMeshLodEnabled(id,false))return 1;r.InvalidateSunShadowCacheV1();
        if(!capture(ref)||r.Diagnostics().nativeShadowSourceRangeTests||r.Diagnostics().nativeBlackMeshClusterRasterEntities)return 1;
        if(!scene.SetBlackMeshLodEnabled(id,true))return 1;r.InvalidateSunShadowCacheV1();
        if(!capture(actual)||actual!=ref){std::cerr<<"S33 range HDR mismatch track="<<track<<"\n";return 1;}
        auto d=r.Diagnostics();
        if(d.nativeBlackMeshClusterRasterEntities!=(clusterRaster?1u:0u)||
           (clusterRaster&&(d.nativeBlackMeshClusterRasterClusters<2||!d.nativeBlackMeshClusterRasterVertices))||
           !d.nativeShadowSourceRangeTests||!d.nativeShadowSourceRangesRejected||!d.nativeShadowSourceTrianglesSubmitted||
           !d.nativeShadowSourceTrianglesOmitted||
           d.nativeShadowSourceTrianglesSubmitted+d.nativeShadowSourceTrianglesOmitted!=d.nativeShadowSourceRangeTests*64||
           d.nativeShadowSourceTrianglesOmitted!=d.nativeShadowSourceRangesRejected*64)return 1;
        ++checks;submitted+=d.nativeShadowSourceTrianglesSubmitted;omitted+=d.nativeShadowSourceTrianglesOmitted;
        tests+=d.nativeShadowSourceRangeTests;rejected+=d.nativeShadowSourceRangesRejected;
        std::cout<<"S33 track="<<track<<" ranges="<<d.nativeShadowSourceRangeTests<<" rejected="<<d.nativeShadowSourceRangesRejected
                 <<" submitted="<<d.nativeShadowSourceTrianglesSubmitted<<" omitted="<<d.nativeShadowSourceTrianglesOmitted<<" hdr=exact\n";
        if(!capture(actual)||actual!=ref||r.Diagnostics().sunClipmapPagesDrawn||r.Diagnostics().nativeShadowSourceRangeTests)return 1;
        ++checks;
    }
    std::cout<<"S33 resolution="<<w<<"x"<<h<<" checks="<<checks<<" tests="<<tests<<" rejected="<<rejected
             <<" submitted="<<submitted<<" omitted="<<omitted<<" PASS\n";return 0;
}



static bool ShadowSourceHierarchyOracle(bool adaptive=false){
    std::mt19937 rng(7355);
    std::uniform_real_distribution<float> c(-10.f,10.f),e(.001f,.5f),a(-2.f,2.f);
    std::vector<mesh::ShadowSourceRangeV1> ranges(257);
    for(unsigned i=0;i<ranges.size();++i){
        auto& r=ranges[i];r.firstIndex=i*192;r.indexCount=i==256?9:192;
        for(unsigned j=0;j<3;++j){float v=c(rng),d=e(rng);r.lo[j]=v-d;r.hi[j]=v+d;}
    }
    std::vector<mesh::ShadowSourceNodeV1> nodes;
    if(!mesh::BuildShadowSourceHierarchyV1(ranges,nodes)||nodes.empty()||nodes[0].leafCount!=ranges.size()||nodes[0].escape!=nodes.size())return false;
    auto invalid=ranges;invalid[4].firstIndex+=3;
    const auto count=nodes.size();if(mesh::BuildShadowSourceHierarchyV1(invalid,nodes)||nodes.size()!=count)return false;
    mesh::ShadowSourceRangesV1 source{ranges,nodes};
    std::uint64_t checks=0,bulkRejected=0,bulkAccepted=0,flatLeaves=0;
    for(unsigned track=0;track<1000;++track){
        auto m=math::Identity();
        for(unsigned j=0;j<4;++j)for(unsigned k=0;k<2;++k)m.at(j,k)=a(rng);
        if(track%5==0){m=math::Identity();m.at(0,0)=m.at(1,1)=.01f;}
        if(track%7==0){m=math::Identity();m.at(3,0)=100;}
        if(track%11==0)m.at(0,3)=.001f;
        unsigned index=0;
        mesh::ShadowSourceTraversalV1 stats{};
        const auto visit=[&](const auto& interval,unsigned leaves,bool outside){
            if(index+leaves>ranges.size()||interval.firstIndex!=ranges[index].firstIndex)return false;
            unsigned indices=0;
            for(unsigned i=0;i<leaves;++i){
                const auto& r=ranges[index+i];indices+=r.indexCount;
                if(mesh::ShadowSourceRangeOutsideV1(r,m)!=outside)return false;
                ++checks;
            }
            index+=leaves;return indices==interval.indexCount;
        };
        const bool ok=adaptive?mesh::VisitShadowSourceAdaptiveV1(source,m,stats,visit):mesh::VisitShadowSourceHierarchyV1(nodes,m,stats,visit);
        if(!ok||index!=ranges.size()||(adaptive&&stats.boundsTests>ranges.size()+(ranges.size()+15)/16))return false;
        flatLeaves+=stats.adaptiveFlatLeaves;
        bulkRejected+=stats.bulkRejected;bulkAccepted+=stats.bulkAccepted;
    }
    if(!bulkRejected||!bulkAccepted)return false;
    if(adaptive&&!flatLeaves)return false;
    std::cout<<"S36 adaptive="<<adaptive<<" oracle="<<checks<<" nodes="<<nodes.size()<<" bulk_rejected="<<bulkRejected<<" bulk_accepted="<<bulkAccepted<<" flat_leaves="<<flatLeaves<<" PASS\n";
    return true;
}


static bool ShadowSourceBatchOracle(){
    std::mt19937 rng(7357);std::uint64_t merged=0,bridged=0,checks=0;
    for(unsigned test=0;test<1000;++test){
        const unsigned n=1+rng()%257;
        const unsigned total=(n-1)*64+1+rng()%64;
        std::vector<bool> retain(n),baseline(total),actual(total);
        for(unsigned i=0;i<n;++i)retain[i]=(rng()%5)<3;
        unsigned draws[2]{};
        for(unsigned enabled=0;enabled<2;++enabled){
            mesh::ShadowSourceDrawBatchV1 b(total*3,enabled!=0);
            auto& target=enabled?actual:baseline;unsigned previousEnd=0;
            const auto emit=[&](unsigned first,unsigned count){
                if(first%3||count%3||!count||first<previousEnd||first+count>total*3)return false;
                for(unsigned t=first/3;t<(first+count)/3;++t){if(target[t])return false;target[t]=true;}
                previousEnd=first+count;++draws[enabled];return true;
            };
            for(unsigned i=0;i<n;++i)if(retain[i])
                if(!b.Add(i*192,(std::min)(64u,total-i*64)*3,emit))return false;
            if(!b.Flush(emit)||b.bridgedIndices/3>total/16||(!enabled&&b.bridgedIndices))return false;
            if(enabled){
                unsigned extra=0;
                for(unsigned t=0;t<total;++t){
                    if(baseline[t]&&!actual[t])return false;
                    extra+=actual[t]&&!baseline[t];++checks;
                }
                if(extra!=b.bridgedIndices/3||draws[1]>draws[0]||draws[0]-draws[1]!=b.bridgedGaps)return false;
                merged+=b.bridgedGaps;bridged+=extra;
            }
        }
    }
    if(!merged)return false;
    std::cout<<"S37 batch_oracle=1000 triangles_checked="<<checks<<" draws_saved="<<merged<<" bridged="<<bridged<<" PASS\n";return true;
}

static int NativeShadowRangesTiming(bool vk,bool hierarchy=false,bool adaptive=false,bool batch=false,bool batchFixture=false){
    if(batchFixture&&!ShadowSourceBatchOracle())return 1;
    if(hierarchy&&!ShadowSourceHierarchyOracle(adaptive))return 1;
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    _putenv_s("BLACK_ENGINE_GPU_SHADOW_TIMING","1");
    _putenv_s("BLACK_ENGINE_CPU_PROFILE","1");
    // Independent corner oracle, using deterministic binary32 inputs.
    std::mt19937 rng(7334);
    std::uniform_real_distribution<float> center(-40.f,40.f),extent(.001f,8.f),coef(-3.f,3.f);
    unsigned rejected=0,retained=0;
    for(unsigned i=0;i<20000;++i){
        mesh::ShadowSourceRangeV1 range{};
        for(unsigned j=0;j<3;++j){float c=center(rng),e=extent(rng);range.lo[j]=c-e;range.hi[j]=c+e;}
        auto m=math::Identity();
        for(unsigned j=0;j<4;++j)for(unsigned k=0;k<2;++k)m.at(j,k)=coef(rng);
        const bool outside=mesh::ShadowSourceRangeOutsideV1(range,m);
        if(outside){
            bool excluded=false;
            for(unsigned axis=0;axis<2;++axis){
                bool positive=true,negative=true;
                for(unsigned corner=0;corner<8;++corner){
                    long double v=m.at(3,axis);
                    for(unsigned j=0;j<3;++j)v+=static_cast<long double>(corner&(1u<<j)?range.hi[j]:range.lo[j])*m.at(j,axis);
                    positive&=v>1.0L;negative&=v< -1.0L;
                }
                excluded|=positive||negative;
            }
            if(!excluded)return 1;
            ++rejected;
        }else ++retained;
    }
    mesh::ShadowSourceRangeV1 edge{};edge.lo={1.001f,0,0};edge.hi={1.002f,.1f,.1f};
    auto identity=math::Identity();
    if(mesh::ShadowSourceRangeOutsideV1(edge,identity))return 1;
    edge.lo[0]=2;edge.hi[0]=3;
    if(!mesh::ShadowSourceRangeOutsideV1(edge,identity))return 1;
    identity.at(0,3)=1;
    if(mesh::ShadowSourceRangeOutsideV1(edge,identity))return 1;
    std::cout<<"S34 CPU oracle=20000 rejected="<<rejected<<" retained="<<retained<<" boundary_cases=3 PASS\n";
    HWND hwnd=rhi_test::CreateHiddenWindow(L"NativeShadowRangesTiming");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    constexpr unsigned w=1920,h=1080,groups=256,triangles=groups*64;
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    RendererOptionsV1 options{RendererProfileV1::NativeHorizonV1,true,true};
    options.nativeBlackMeshSourceTriangleBudget=triangles;options.nativeBlackMeshShadowSourceRanges=true;
    options.nativeBlackMeshShadowSourceHierarchy=hierarchy;options.nativeBlackMeshShadowSourceAdaptive=adaptive;options.nativeBlackMeshShadowSourceBatchGaps=batch;
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,options)){std::cerr<<r.LastError()<<"\n";return 1;}
    Scene scene;
    auto light=scene.LightingV1();light.sun.enabled=true;light.sun.directional.directionToLight={.6f,0,.8f};light.sun.directional.illuminanceLux=9;
    if(!scene.SetLightingV1(light))return 1;
    auto tile=Tile(false);
    MeshInstance plane{tile};plane.world=math::Identity();plane.world.at(0,0)=38;plane.world.at(1,1)=38;
    if(!scene.Add(plane))return 1;
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,100000.f));
    r.SetView(math::LookAtRH({0,0,20},{0,0,0},{0,1,0}));
    std::map<std::uint64_t,std::array<std::optional<std::uint64_t>,2>> times;
    auto frame=[&](){
        if(!r.Render(scene)){std::cerr<<r.LastError()<<"\n";return false;}
        auto d=r.Diagnostics();if(!d.gpuTimingAvailable)return false;
        for(unsigned k=0;k<d.gpuTimestampCount;++k){
            const auto& t=d.gpuTimestampResults[k];
            if(t.scope!=rhi::GpuTimestampScope::Frame&&t.scope!=rhi::GpuTimestampScope::SunShadow)continue;
            auto& dest=times[t.submissionSerial][t.scope==rhi::GpuTimestampScope::SunShadow?1:0];
            if(dest.has_value())return false;
            dest=t.durationNanoseconds;
        }return true;
    };
    for(unsigned workload=0;workload<(batchFixture?3u:2u);++workload){
        auto mesh=std::make_shared<MeshData>();mesh->material=tile->material;
        for(unsigned g=0;g<groups;++g)for(unsigned q=0;q<32;++q){
            const auto base=static_cast<std::uint32_t>(mesh->vertices.size());
            // Same total geometry. Overlap puts every range across the
            // receiver domain rather than artificially making tiny bounds.
            const unsigned spatial=workload==2?(g/2)+(g%2)*128:g;
            const float cx=workload==1?(float(q%8)-3.5f)*4.f:(float(spatial%16)-7.5f)*1.8f+(float(q%8)-3.5f)*.18f;
            const float cy=workload==1?(float(q/8)-1.5f)*8.f:(float(spatial/16)-7.5f)*1.8f+(float(q/8)-1.5f)*.18f;
            for(auto v:tile->vertices){v.position[0]=cx+v.position[0]*.16f;v.position[1]=cy+v.position[1]*.16f;
                v.position[2]=workload==1?float(g)*.0004f:0.f;mesh->vertices.push_back(v);}
            for(auto i:tile->indices)mesh->indices.push_back(base+i);
            mesh->normals.insert(mesh->normals.end(),tile->normals.begin(),tile->normals.end());
            mesh->tangents.insert(mesh->tangents.end(),tile->tangents.begin(),tile->tangents.end());
            mesh->texcoords0.insert(mesh->texcoords0.end(),tile->texcoords0.begin(),tile->texcoords0.end());
        }
        MeshInstance caster{mesh};caster.world=math::Identity();caster.world.at(3,2)=1.5f;
        auto id=scene.Add(caster);if(!id)return 1;
        std::vector<std::uint8_t> ref,hdr;
        for(unsigned track=0;track<4;++track){
            const bool ranges=track==1||track==2;
            if(!scene.SetBlackMeshLodEnabled(id,ranges))return 1;
            r.SetVerificationReadbackEnabled(true);r.InvalidateSunShadowCacheV1();
            if(!frame()||!r.LastVerificationLinearHdrV1(hdr)||hdr.size()!=std::size_t(w)*h*8)return 1;
            if(track==0)ref=hdr;else if(hdr!=ref){std::cerr<<"S34 HDR mismatch workload="<<workload<<" track="<<track<<"\n";return 1;}
            r.SetVerificationReadbackEnabled(false);
            std::vector<std::uint64_t> serials;
            std::vector<double> cpu,prep,draws,pages,submitted,omitted,bounds,bulkReject,bulkAccept,flatLeaves,bridged,gaps;
            for(unsigned f=0;f<20;++f){
                r.InvalidateSunShadowCacheV1();
                auto start=Clock::now();if(!frame())return 1;auto d=r.Diagnostics();
                if(!d.sunClipmapPagesDrawn||!d.sunShadowDraws)return 1;
                if(ranges){
                    if(!d.nativeShadowSourceRangeTests||d.nativeShadowSourceTrianglesSubmitted+d.nativeShadowSourceTrianglesOmitted!=d.nativeShadowSourceRangeTests*64||
                       d.nativeShadowSourceBridgedTriangles>d.nativeShadowSourceRangeTests*4||(!batch&&d.nativeShadowSourceBridgedTriangles))return 1;
                    if(batch&&workload==2&&!d.nativeShadowSourceBridgedGaps)return 1;
                }else if(d.nativeShadowSourceRangeTests)return 1;
                if(f>=8){serials.push_back(d.lastSubmittedSerial);draws.push_back(d.sunShadowDraws);pages.push_back(d.sunClipmapPagesDrawn);
                    prep.push_back(double(d.sunShadowPrepareNs)/1.e6);
                    cpu.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
                    submitted.push_back(double(d.nativeShadowSourceTrianglesSubmitted));omitted.push_back(double(d.nativeShadowSourceTrianglesOmitted));
                    bounds.push_back(double(d.nativeShadowSourceBoundsTests));bulkReject.push_back(double(d.nativeShadowSourceBulkRejected));bulkAccept.push_back(double(d.nativeShadowSourceBulkAccepted));flatLeaves.push_back(double(d.nativeShadowSourceAdaptiveFlatLeaves));
                    bridged.push_back(double(d.nativeShadowSourceBridgedTriangles));gaps.push_back(double(d.nativeShadowSourceBridgedGaps));}
            }
            r.SetVerificationReadbackEnabled(true);r.InvalidateSunShadowCacheV1();
            if(!frame()||!r.LastVerificationLinearHdrV1(hdr)||hdr!=ref)return 1;
            for(unsigned drain=0;drain<8;++drain){
                bool ready=true;for(auto serial:serials){auto it=times.find(serial);if(it==times.end()||!it->second[0]||!it->second[1]){ready=false;break;}}
                if(ready)break;if(!frame())return 1;
            }
            std::vector<double> shadow,full;
            for(auto serial:serials){auto it=times.find(serial);
                if(it==times.end()||!it->second[0]||!it->second[1]||!*it->second[0]||*it->second[1]>*it->second[0])return 1;
                full.push_back(double(*it->second[0])/1.e6);shadow.push_back(double(*it->second[1])/1.e6);}
            std::sort(shadow.begin(),shadow.end());
            std::cout<<"S37 batch="<<batch<<" hierarchy="<<hierarchy<<" adaptive="<<adaptive<<" workload="<<workload<<" track="<<track<<" ranges="<<ranges<<" triangles="<<triangles
                <<" samples="<<serials.size()<<" shadow_p50="<<p50(shadow)<<" shadow_p95="<<shadow.back()
                <<" frame_p50="<<p50(full)<<" cpu_p50="<<p50(cpu)<<" prep_p50="<<p50(prep)
                <<" draws="<<p50(draws)<<" pages="<<p50(pages)<<" submitted="<<p50(submitted)<<" omitted="<<p50(omitted)<<" bounds="<<p50(bounds)<<" bulk_reject="<<p50(bulkReject)<<" bulk_accept="<<p50(bulkAccept)<<" adaptive_flat="<<p50(flatLeaves)<<" bridged="<<p50(bridged)<<" gaps="<<p50(gaps)<<" hdr=exact\n";
        }
        if(!scene.Remove(id))return 1;
    }
    std::cout<<"S37 GPU samples="<<(batchFixture?144:96)<<" PASS\n";return 0;
}

static int NativeFogMaterialAcceptance(bool vk){
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"NativeFogMaterialAcceptance");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=161,h=91;
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,{RendererProfileV1::NativeHorizonV1,true,true})){
        std::cerr<<r.LastError()<<"\n";return 1;}
    Scene scene;
    auto atm=scene.AtmosphereV1();atm.enabled=true;
    auto light=scene.LightingV1();light.sun.enabled=false;
    if(!scene.SetAtmosphereV1(atm)||!scene.SetLightingV1(light))return 1;
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,100000.f));
    r.SetView(math::LookAtRH({0,0,4},{0,0,0},{0,1,0}));
    const auto registry=horizon::MakeBuiltinWeatherRegistryV1();
    auto back=Tile(false);MeshInstance backInstance{back};backInstance.world=math::Identity();
    backInstance.world.at(0,0)=4;backInstance.world.at(1,1)=4;
    if(!scene.Add(backInstance))return 1;
    auto makeFront=[](horizon::AlphaModeV1 mode,unsigned alpha){
        auto mesh=Tile(false);auto m=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
        m->alphaMode=mode;m->baseColorFactor={.3f,.7f,1,1};m->emissiveFactor={.9f,.4f,.1f};
        for(std::size_t i=3;i<m->baseColor.rgba.size();i+=4)m->baseColor.rgba[i]=static_cast<std::uint8_t>(alpha);
        mesh->material=m;
        MeshInstance v{mesh};v.world=math::Identity();v.world.at(3,2)=1;return v;
    };
    auto opaque=makeFront(horizon::AlphaModeV1::Opaque,255);
    auto solidMask=makeFront(horizon::AlphaModeV1::Mask,255);
    auto emptyMask=makeFront(horizon::AlphaModeV1::Mask,0);
    auto blend=makeFront(horizon::AlphaModeV1::Blend,128);
    horizon::FogLayerV1 fog{};fog.id="material_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.03f,.1f,0,0,100};horizon::WeatherEnvironmentV1 weather{};weather.fogLayers={fog};
    std::vector<std::uint8_t> a,b,c,dry,wet,blended;
    unsigned checks=0;
    const auto capture=[&](std::vector<std::uint8_t>& out,const char* label){
        if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(out)||out.size()!=w*h*8u){
            std::cerr<<"PRFOGMATERIAL "<<label<<" "<<r.LastError()<<"\n";return false;}
        std::cout<<"PRFOGMATERIAL "<<label<<" captured\n";++checks;return true;
    };
    if(!capture(dry,"background_dry")||!scene.SetWeatherV1(weather,registry)||!capture(wet,"background_fog")||wet==dry)return 1;
    auto id=scene.Add(opaque);if(!id||!capture(a,"opaque_fog")||a==wet)return 1;
    if(!scene.Update(id,solidMask)||!capture(b,"solid_mask_fog")||a!=b){std::cerr<<"PRFOGMATERIAL solid mask mismatch\n";return 1;}
    if(!scene.Update(id,emptyMask)||!capture(b,"discard_mask_fog")||b!=wet){std::cerr<<"PRFOGMATERIAL discarded mask mismatch\n";return 1;}
    if(!scene.Update(id,blend)||r.Render(scene)||r.LastError().find("Blended surfaces with participating media") == std::string::npos)return 1;
    ++checks;std::cout<<"PRFOGMATERIAL blend_fog rejected\n";
    if(!scene.SetWeatherV1({},registry)||!capture(blended,"blend_dry")||blended==dry)return 1;
    auto zero=fog;zero.parameters[0]=0;weather.fogLayers={zero};
    if(!scene.SetWeatherV1(weather,registry)||!capture(b,"blend_zero_density")||b!=blended)return 1;
    weather.fogLayers={fog};
    if(!scene.SetWeatherV1(weather,registry)||r.Render(scene)||r.LastError().find("Blended surfaces with participating media")==std::string::npos)return 1;
    ++checks;std::cout<<"PRFOGMATERIAL blend_fog_reentry rejected\n";
    if(!scene.Update(id,solidMask)||!capture(b,"mask_recovery")||b!=a)return 1;
    // S29: constant-coverage mask uses the exact opaque depth path.
    light.sun.enabled=true;light.sun.directional.illuminanceLux=9;
    light.sun.directional.directionToLight={.6f,0,.8f};
    std::vector<std::uint8_t> shadowOpaque,shadowEmpty;
    if(!scene.SetLightingV1(light)||!scene.Update(id,opaque)||!capture(shadowOpaque,"shadow_opaque")||
       r.Diagnostics().sunShadowDraws==0)return 1;
    if(!scene.Update(id,solidMask)||!capture(b,"shadow_full_mask")||b!=shadowOpaque||
       r.Diagnostics().sunClipmapPagesDrawn==0)return 1;
    if(!capture(c,"shadow_full_mask_cached")||c!=b||r.Diagnostics().sunClipmapPagesDrawn!=0)return 1;
    if(!scene.Update(id,emptyMask)||!capture(shadowEmpty,"shadow_empty_mask")||
       shadowEmpty==shadowOpaque||r.Diagnostics().sunClipmapPagesDrawn==0)return 1;
    r.InvalidateSunShadowCacheV1();
    if(!capture(c,"shadow_empty_cold")||c!=shadowEmpty)return 1;
    if(!scene.Update(id,solidMask)||!capture(b,"shadow_mask_restored")||b!=shadowOpaque)return 1;
    auto moved=solidMask;moved.world.at(3,0)=.4f;
    if(!scene.UpdateTransform(id,moved.world)||!capture(b,"shadow_mask_moved")||b==shadowOpaque)return 1;
    r.InvalidateSunShadowCacheV1();
    if(!capture(c,"shadow_moved_cold")||c!=b)return 1;
    if(!scene.UpdateTransform(id,solidMask.world)||!capture(b,"shadow_mask_move_restored")||b!=shadowOpaque)return 1;
    auto mixed=makeFront(horizon::AlphaModeV1::Mask,255);
    auto mixedMesh=std::make_shared<MeshData>(*mixed.mesh);
    auto mixedMaterial=std::make_shared<horizon::MaterialAssetV1>(*mixedMesh->material);
    mixedMaterial->baseColor.rgba[3]=0;mixedMesh->material=mixedMaterial;mixed.mesh=mixedMesh;
    std::vector<std::uint8_t> cutout;
    if(!scene.Update(id,mixed)||!capture(cutout,"shadow_mixed_mask")||cutout==shadowOpaque||cutout==shadowEmpty||
       r.Diagnostics().sunClipmapPagesDrawn==0)return 1;
    if(!capture(b,"shadow_mixed_cached")||b!=cutout||r.Diagnostics().sunClipmapPagesDrawn!=0)return 1;
    r.InvalidateSunShadowCacheV1();
    if(!capture(b,"shadow_mixed_cold")||b!=cutout)return 1;
    if(!scene.Update(id,solidMask)||!capture(b,"shadow_mixed_recovery")||b!=shadowOpaque)return 1;
    if(!scene.Remove(id)||!capture(c,"shadow_removed")||c!=shadowEmpty)return 1;
    id=scene.Add(solidMask);if(!id||!capture(b,"shadow_readded")||b!=shadowOpaque)return 1;
    light.sun.enabled=false;
    if(!scene.SetLightingV1(light)||!capture(c,"shadow_recovery")||c!=a)return 1;
    if(!scene.Remove(id)||!capture(b,"remove_recovery")||b!=wet)return 1;
    std::cout<<"PRFOGMATERIAL checks="<<checks<<"\n";return 0;
}

static int NativeHorizonAcceptance(bool vk){
    // Deliberately contradict the legacy feature flags. Explicit profile
    // must select the intended renderer without process-wide configuration.
    for(const char* key:{"BLACK_ENGINE_HDR_SCENE","BLACK_ENGINE_H36B_FOG","BLACK_ENGINE_BLACK_HORIZON","BLACK_ENGINE_FRAME_GRAPH","BLACK_ENGINE_LOCAL_LIGHTS","BLACK_ENGINE_SUN_SHADOWS"})
        _putenv_s(key,"0");
    _putenv_s("BLACK_ENGINE_H36B_FAST_PLANETARY","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_HALF_RES","1");
    _putenv_s("BLACK_ENGINE_HEIGHT_FOG","1");
    _putenv_s("BLACK_ENGINE_VOLUMETRIC_CLOUDS","1");
    _putenv_s("BLACK_ENGINE_AERIAL_WORLD_SCALE","invalid_native_preview_override");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"NativeHorizonAcceptance");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    RendererOptionsV1 options{RendererProfileV1::NativeHorizonV1,true,true};
    if(!r.Initialize(hwnd,321,181,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,options)){std::cerr<<r.LastError();return 1;}
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return 1;
    auto lighting=scene.LightingV1();lighting.sun.directional.illuminanceLux=9;
    if(!scene.SetLightingV1(lighting))return 1;
    MeshInstance receiver{Tile(false)};receiver.world=math::Identity();
    receiver.world.at(0,0)=4;receiver.world.at(1,1)=4;
    auto id=scene.Add(receiver);if(!id)return 1;
    MeshInstance caster{Tile(false)};caster.world=math::Identity();
    caster.world.at(3,0)=.6f;caster.world.at(3,2)=.7f;
    auto casterId=scene.Add(caster);if(!casterId)return 1;
    std::vector<horizon::LocalLightV1> lights(8);
    for(unsigned i=0;i<lights.size();++i){auto& l=lights[i];l.position={float(i)*.3f-1,0,1};l.radius=1.5f;l.intensityCandela=2;}
    if(!scene.SetLocalLightsV1(lights))return 1;
    r.SetProjection(math::PerspectiveFovRH(.78f,321.f/181,.1f,100000.f));
    r.SetView(math::LookAtRH({0,1,4},{0,1,0},{0,1,0}));
    const auto registry=horizon::MakeBuiltinWeatherRegistryV1();
    horizon::WeatherEnvironmentV1 weather{};
    horizon::FogLayerV1 fog{};fog.id="acceptance_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.03f,.2f,0,0,100000};weather.fogLayers={fog};
    horizon::CloudLayerV1 cloud{};cloud.id="acceptance_cloud";cloud.enabled=true;
    cloud.densityId=std::string(horizon::kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(horizon::kCloudBroadLightV1);cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};cloud.placement.windMetersPerSecond={18,0,6};
    weather.cloudLayers={cloud};
    const auto render=[&](std::vector<std::uint8_t>& img){
        if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(img)){std::cerr<<r.LastError()<<"\n";return false;}
        const auto d=r.Diagnostics();
        std::cout<<"PR005A atmosphere="<<d.atmosphereEnabled<<" clustered="<<d.localLightClustered<<" lights="<<d.localLightCount
                 <<" shadow_pages="<<d.sunClipmapPagesDrawn<<" reused="<<d.sunClipmapPagesReused
                 <<" shadow_draws="<<d.sunShadowDraws<<" cloud_specialized="<<d.weatherPlanetarySpecializationActive<<"\n";
        return d.nativeHorizonProfile&&d.atmosphereEnabled&&d.localLightClustered&&d.localLightDraws>0&&d.sunClipmapPersistentEnabled&&img.size()==321u*181u*8;
    };
    std::vector<std::uint8_t> baseline,combined,repeat,removed,restored;
    if(!render(baseline))return 1;
    // Legacy background-only weather cannot affect a native scene.
    _putenv_s("BLACK_ENGINE_HEIGHT_FOG","0");_putenv_s("BLACK_ENGINE_VOLUMETRIC_CLOUDS","0");
    if(!render(repeat)||repeat!=baseline)return 1;
    _putenv_s("BLACK_ENGINE_HEIGHT_FOG","1");_putenv_s("BLACK_ENGINE_VOLUMETRIC_CLOUDS","1");
    if(!scene.SetWeatherV1(weather,registry)||!render(combined))return 1;
    if(combined==baseline||!r.Diagnostics().weatherPlanetarySpecializationActive)return 1;
    if(!render(repeat)||repeat!=combined||r.Diagnostics().sunClipmapPagesDrawn!=0)return 1;
    if(!scene.Remove(casterId)||!render(removed)||removed==combined)return 1;
    casterId=scene.Add(caster);if(!casterId||!render(restored)||restored!=combined)return 1;
    // PR-FOG-01: optically equivalent split density, independent bounds,
    // zero density and explicit empty weather. Keep native HDR readback.
    const auto half=[](const std::vector<std::uint8_t>& v,std::size_t i){
        unsigned b=unsigned(v[i])|(unsigned(v[i+1])<<8),e=(b>>10)&31,m=b&1023;
        double value=e==31?std::numeric_limits<double>::infinity():
            e?std::ldexp(1.+double(m)/1024,int(e)-15):std::ldexp(double(m),-24);
        return b&32768?-value:value;
    };
    const auto same=[&](const std::vector<std::uint8_t>& a,const std::vector<std::uint8_t>& b,const char* label){
        if(a.size()!=b.size())return false;
        double maxAbs=0,sum=0,scale=0;
        for(std::size_t i=0;i<a.size();i+=8)for(unsigned c=0;c<3;++c){
            double x=half(a,i+c*2),y=half(b,i+c*2);
            if(!std::isfinite(x)||!std::isfinite(y))return false;
            const double err=std::abs(x-y);maxAbs=(std::max)(maxAbs,err);sum+=err;scale+=std::abs(x);
        }
        const double rel=sum/(std::max)(scale,1.e-12);
        std::cout<<"PRFOG "<<label<<" exact="<<(a==b)<<" max="<<maxAbs<<" rel_l1="<<rel<<"\n";
        return maxAbs<=.0005&&rel<=1.e-5;
    };
    auto split=fog;split.id="split_fog";split.parameters[0]=fog.parameters[0]*.5f;
    auto second=split;second.id="split_fog_2";
    weather.fogLayers={split,second};
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||!same(combined,repeat,"split_density"))return 1;
    auto bounded=fog;bounded.id="bounded_fog";bounded.parameters[0]=.04f;
    bounded.placement.bounded=true;bounded.placement.originMeters={0,0,2};
    bounded.placement.localMinMeters={-1,0,-.5f};bounded.placement.localMaxMeters={1,2,.5f};
    weather.fogLayers={fog,bounded};
    std::vector<std::uint8_t> boundedImage;
    if(!scene.SetWeatherV1(weather,registry)||!render(boundedImage)||boundedImage==combined)return 1;
    bounded.placement.originMeters={100000,0,2};weather.fogLayers={fog,bounded};
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||!same(combined,repeat,"out_of_view_bounds"))return 1;
    bounded.placement.originMeters={0,0,2};bounded.parameters[0]=0;weather.fogLayers={fog,bounded};
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||!same(combined,repeat,"zero_density_bounds"))return 1;
    // Saturate supported layer capacity and check metadata is never overwritten.
    weather.fogLayers={fog};
    for(unsigned i=1;i<30;++i){auto zero=bounded;zero.id="zero_"+std::to_string(i);weather.fogLayers.push_back(zero);}
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||!same(combined,repeat,"30_layers")||
        r.Diagnostics().weatherActiveFogLayers!=30)return 1;
    // Every record participates, not just the first. Binary-exact split
    // across 16 layers avoids introducing a different authored total.
    weather.fogLayers.clear();
    for(unsigned i=0;i<16;++i){auto part=fog;part.id="part_"+std::to_string(i);part.parameters[0]=fog.parameters[0]/16.f;weather.fogLayers.push_back(part);}
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||!same(combined,repeat,"16_nonzero_layers"))return 1;
    while(weather.fogLayers.size()<30){auto zero=bounded;zero.id="extra_zero_"+std::to_string(weather.fogLayers.size());weather.fogLayers.push_back(zero);}
    auto extra=bounded;extra.id="overflow";weather.fogLayers.push_back(extra);
    if(!scene.SetWeatherV1(weather,registry)||r.Render(scene)||r.LastError().find("30 active height layers")==std::string::npos)return 1;
    weather.fogLayers={fog};
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||!same(combined,repeat,"overflow_recovery"))return 1;
    // Direct overlap in the cloud shell: identical fog extinction split
    // across two layers, then a bounded volume intersecting cloud samples.
    r.SetView(math::LookAtRH({0,7000,4},{0,3000,-4000},{0,1,0}));
    auto high=fog;high.parameters={.0001f,.0001f,2500,0,100000};
    weather.fogLayers={high};
    std::vector<std::uint8_t> highRef;
    if(!scene.SetWeatherV1(weather,registry)||!render(highRef))return 1;
    split=high;split.id="high_split_1";split.parameters[0]*=.5f;second=split;second.id="high_split_2";
    weather.fogLayers={split,second};
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||!same(highRef,repeat,"inside_cloud_split"))return 1;
    bounded.parameters={.0002f,0,0,0,100000};bounded.placement.originMeters={0,3000,-4000};
    bounded.placement.localMinMeters={-2000,-500,-2000};bounded.placement.localMaxMeters={2000,500,2000};
    weather.fogLayers={high,bounded};
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||repeat==highRef)return 1;
    bounded.placement.originMeters[0]=100000;weather.fogLayers={high,bounded};
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||!same(highRef,repeat,"cloud_overlap_bounds_miss"))return 1;
    r.SetView(math::LookAtRH({0,1,4},{0,1,0},{0,1,0}));
    weather.fogLayers={fog};
    weather.cloudLayers.clear();
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||repeat==combined||repeat==baseline)return 1;
    if(!scene.SetWeatherV1({},registry)||!render(repeat)||repeat!=baseline)return 1;
    auto none=fog;none.enabled=false;weather.fogLayers={none};
    if(!scene.SetWeatherV1(weather,registry)||!render(repeat)||repeat!=baseline)return 1;
    if(r.Diagnostics().weatherActiveFogLayers!=0)return 1;
    std::cout<<"PRFOG empty weather equals explicitly disabled weather PASS\n";
    // PR-SHADOW-01: compare every automatically invalidated render against
    // a forced cold page rebuild in the *same* renderer and exact state.
    unsigned shadowComparisons=0;
    const auto compareCold=[&](const char* label){
        std::vector<std::uint8_t> cached,cold,steady;
        if(!render(cached))return false;
        const auto before=r.Diagnostics();
        r.InvalidateSunShadowCacheV1();
        if(!render(cold)||cold!=cached)return false;
        const auto forced=r.Diagnostics();
        if(forced.sunClipmapPagesDrawn==0||forced.sunClipmapPagesReused!=0)return false;
        if(!render(steady)||steady!=cold||r.Diagnostics().sunClipmapPagesDrawn!=0)return false;
        ++shadowComparisons;
        std::cout<<"PRSHADOW "<<label<<" exact=1 auto_drawn="<<before.sunClipmapPagesDrawn
                 <<" cold_drawn="<<forced.sunClipmapPagesDrawn<<" steady_drawn=0\n";
        return true;
    };
    if(!compareCold("stationary"))return 1;
    auto moved=caster.world;moved.at(3,0)-=1.25f;
    if(!scene.UpdateTransform(casterId,moved)||!compareCold("caster_move"))return 1;
    if(!scene.UpdateTransform(casterId,caster.world)||!compareCold("caster_restore"))return 1;
    auto resizedMesh=std::make_shared<MeshData>(*caster.mesh);
    for(auto& v:resizedMesh->vertices)v.position[0]*=1.6f;
    if(!scene.Update(casterId,MeshInstance{resizedMesh,caster.world})||!compareCold("mesh_replace"))return 1;
    if(!scene.Update(casterId,caster)||!compareCold("mesh_restore"))return 1;
    if(!scene.SetSunAnglesV1(.72f,.48f)||!compareCold("sun_change"))return 1;
    if(!scene.SetSunAnglesV1(.35f,.67f)||!compareCold("sun_restore"))return 1;
    if(!scene.Remove(casterId)||!compareCold("caster_remove"))return 1;
    casterId=scene.Add(caster);if(!casterId||!compareCold("caster_readd"))return 1;
    lights[0].intensityCandela*=2.f;
    if(!scene.SetLocalLightsV1(lights)||!render(repeat)||r.Diagnostics().sunClipmapPagesDrawn!=0||!compareCold("local_light_edit"))return 1;
    // Moving to a new view can reuse pages but must equal a cold rebuild.
    r.SetView(math::LookAtRH({.7f,1,4},{.7f,1,0},{0,1,0}));
    if(!compareCold("camera_pan"))return 1;
    r.SetView(math::LookAtRH({0,1,4},{0,1,0},{0,1,0}));
    if(!compareCold("camera_return"))return 1;
    std::cout<<"PRSHADOW comparisons="<<shadowComparisons<<" PASS\n";
    // Scene atmosphere is optional: empty weather must not force the sky
    // LUT or an implicit fog layer. Re-enable and compare the same scene.
    std::vector<std::uint8_t> beforeAtmosphere,withoutAtmosphere,afterAtmosphere;
    if(!render(beforeAtmosphere))return 1;
    atmosphere.enabled=false;
    if(!scene.SetAtmosphereV1(atmosphere)||!r.Render(scene)||
        !r.LastVerificationLinearHdrV1(withoutAtmosphere)||r.Diagnostics().atmosphereEnabled||
        r.Diagnostics().weatherActiveFogLayers!=0||withoutAtmosphere==beforeAtmosphere)return 1;
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!render(afterAtmosphere)||afterAtmosphere!=beforeAtmosphere)return 1;
    std::cout<<"PRATM native legacy-preview isolation and atmosphere off/on exact PASS\n";
    // PR-LIGHT-01: same-renderer brute-force, forced cluster and adaptive
    // comparisons with physical sky and persistent shadow receiver shaders.
    std::mt19937 rng(1907);
    const auto random=[&](float lo,float hi){return std::uniform_real_distribution<float>(lo,hi)(rng);};
    std::vector<horizon::LocalLightV1> many(257);
    for(unsigned i=0;i<many.size();++i){
        auto& l=many[i];l.position={random(-6,6),random(-4,4),random(.3f,3.f)};
        l.radius=random(.5f,2.f);l.intensityCandela=random(.01f,.2f);
        l.color={random(.2f,1),random(.2f,1),random(.2f,1)};
        if(i%3==0){l.spot=true;l.direction={.2f,-.15f,-1};l.innerCos=.92f;l.outerCos=.65f;}
    }
    many[0].position={.2f,.4f,1.4f};many[0].radius=4;many[0].intensityCandela=2;
    if(!scene.SetLocalLightsV1(many))return 1;
    const auto sparse=many;
    unsigned lightComparisons=0;
    for(unsigned track=0;track<4;++track){
        if(track==1){many[0].position[0]+=.5f;if(!scene.SetLocalLightsV1(many))return 1;
            r.SetView(math::LookAtRH({.3f,1,4},{.3f,1,0},{0,1,0}));}
        if(track==2){for(auto& l:many){l.radius=250000.f;l.spot=false;}
            if(!scene.SetLocalLightsV1(many))return 1;}
        if(track==3){many=sparse;if(!scene.SetLocalLightsV1(many))return 1;
            r.SetView(math::LookAtRH({0,1,4},{0,1,0},{0,1,0}));}
        std::vector<std::uint8_t> reference;
        for(auto policy:{LocalLightPolicyV1::BruteForce,LocalLightPolicyV1::Clustered,LocalLightPolicyV1::Adaptive}){
            if(!r.SetLocalLightPolicyV1(policy)||!r.Render(scene))return 1;
            std::vector<std::uint8_t> pixels;
            if(!r.LastVerificationLinearHdrV1(pixels))return 1;
            auto d=r.Diagnostics();
            const bool expected=policy==LocalLightPolicyV1::Clustered||(policy==LocalLightPolicyV1::Adaptive&&track!=2);
            if(d.localLightClustered!=expected||d.localLightCount!=257||!d.localLightDraws)return 1;
            if(policy==LocalLightPolicyV1::BruteForce)reference=pixels;
            else {if(pixels!=reference)return 1;++lightComparisons;}
            if(!r.Render(scene)||!r.LastVerificationLinearHdrV1(pixels)||pixels!=reference||
                r.Diagnostics().localLightGridBuilds!=0||r.Diagnostics().sunClipmapPagesDrawn!=0)return 1;
            std::cout<<"PRLIGHT track="<<track<<" policy="<<unsigned(policy)<<" clustered="<<expected<<" exact=1 steady_grid_builds=0\n";
        }
    }
    if(r.SetLocalLightPolicyV1(static_cast<LocalLightPolicyV1>(99))||!r.Render(scene)||
       !r.Diagnostics().localLightClustered||r.Diagnostics().localLightGridBuilds!=0)return 1;
    std::cout<<"PRLIGHT comparisons="<<lightComparisons<<" PASS\n";
    std::cout<<"PR005A all five systems integrated, weather off/on, caster destruction/readd, stationary cache PASS\n";
    return 0;
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    const bool vk=argc>1&&std::string(argv[1])=="vulkan";
    if(argc>2&&std::string(argv[2])=="nativeprofile")return NativeHorizonAcceptance(vk);
    if(argc>2&&std::string(argv[2])=="nativefogmaterial")return NativeFogMaterialAcceptance(vk);
    if(argc>2&&std::string(argv[2])=="nativecutoutbench")return NativeCutoutBenchmark(vk);
    if(argc>2&&std::string(argv[2])=="nativemeshsource")return NativeBlackMeshSourceAcceptance(vk);
    if(argc>2&&std::string(argv[2])=="nativemeshsourcezero")return NativeBlackMeshSourceAcceptance(vk,false);
    if(argc>2&&std::string(argv[2])=="nativemeshsource1080")return NativeBlackMeshSourceAcceptance(vk,true,true);
    if(argc>2&&std::string(argv[2])=="nativeshadowranges")return NativeShadowRangesAcceptance(vk);
    if(argc>2&&std::string(argv[2])=="nativeshadowranges1080")return NativeShadowRangesAcceptance(vk,true);
    if(argc>2&&std::string(argv[2])=="nativeshadowrangestiming")return NativeShadowRangesTiming(vk);
    if(argc>2&&std::string(argv[2])=="nativeshadowhierarchytiming")return NativeShadowRangesTiming(vk,true);
    if(argc>2&&std::string(argv[2])=="nativeshadowhierarchy")return NativeShadowRangesAcceptance(vk,false,true);
    if(argc>2&&std::string(argv[2])=="nativeshadowadaptive")return NativeShadowRangesAcceptance(vk,false,true,true);
    if(argc>2&&std::string(argv[2])=="nativeshadowadaptivetiming")return NativeShadowRangesTiming(vk,true,true);
    if(argc>2&&std::string(argv[2])=="nativeshadowbatchcontrol")return NativeShadowRangesTiming(vk,true,true,false,true);
    if(argc>2&&std::string(argv[2])=="nativeshadowbatchtiming")return NativeShadowRangesTiming(vk,true,true,true,true);
    if(argc>2&&std::string(argv[2])=="nativeclusterraster")return NativeShadowRangesAcceptance(vk,false,true,true,true);
    if(argc>2&&std::string(argv[2])=="nativeclusterraster1080")return NativeShadowRangesAcceptance(vk,true,true,true,true);
    if(argc>2&&std::string(argv[2])=="nativeclusterlifecycle")return NativeBlackMeshSourceAcceptance(vk,true,false,true);
    if(argc>2&&std::string(argv[2])=="nativeorbit")return NativeOrbitalAcceptance(vk);
    if(argc>2&&std::string(argv[2])=="nativejointopaque")return NativeJointSolarAcceptance(vk,false,false,10);
    if(argc>2&&std::string(argv[2])=="nativejointempty")return NativeJointSolarAcceptance(vk,false,false,9);
    if(argc>2&&std::string(argv[2])=="nativejointempty1080p")return NativeJointSolarAcceptance(vk,true,false,9);
    if(argc>2&&std::string(argv[2])=="nativejointgradient")return NativeJointSolarAcceptance(vk,false,false,8);
    if(argc>2&&std::string(argv[2])=="nativejointgradient1080p")return NativeJointSolarAcceptance(vk,true,false,8);
    if(argc>2&&std::string(argv[2])=="nativejointcoherent")return NativeJointSolarAcceptance(vk,false,false,7);
    if(argc>2&&std::string(argv[2])=="nativejointcoherent1080p")return NativeJointSolarAcceptance(vk,true,false,7);
    if(argc>2&&std::string(argv[2])=="nativejointsparse")return NativeJointSolarAcceptance(vk,false,false,6);
    if(argc>2&&std::string(argv[2])=="nativejointsparse1080p")return NativeJointSolarAcceptance(vk,true,false,6);
    if(argc>2&&std::string(argv[2])=="nativejointdensity")return NativeJointSolarAcceptance(vk,false,false,5);
    if(argc>2&&std::string(argv[2])=="nativejointdensity1080p")return NativeJointSolarAcceptance(vk,true,false,5);
    if(argc>2&&std::string(argv[2])=="nativejointgeometry")return NativeJointSolarAcceptance(vk,false,false,4);
    if(argc>2&&std::string(argv[2])=="nativejointgeometry1080p")return NativeJointSolarAcceptance(vk,true,false,4);
    if(argc>2&&std::string(argv[2])=="nativejointreplayprobe")return NativeJointSolarAcceptance(vk,true,false,11);
    if(argc>2&&std::string(argv[2])=="nativejointreplay")return NativeJointSolarAcceptance(vk,true,false,1);
    if(argc>2&&std::string(argv[2])=="nativejointreplaybackground")return NativeJointSolarAcceptance(vk,true,false,2);
    if(argc>2&&std::string(argv[2])=="nativejointreplayprocedural")return NativeJointSolarAcceptance(vk,true,false,3);
    if(argc>2&&std::string(argv[2])=="nativejointring")return NativeJointSolarAcceptance(vk,false,true);
    if(argc>2&&std::string(argv[2])=="nativejointring1080p")return NativeJointSolarAcceptance(vk,true,true);
    if(argc>2&&std::string(argv[2])=="nativejointsolar")return NativeJointSolarAcceptance(vk);
    if(argc>2&&std::string(argv[2])=="nativejointsolar1080p")return NativeJointSolarAcceptance(vk,true);
    if(argc>2&&std::string(argv[2])=="nativejointsky")return NativeJointSkyAcceptance(vk);
    if(argc>2&&std::string(argv[2])=="nativejointsky1080p")return NativeJointSkyAcceptance(vk,true);
    if(argc>2&&std::string(argv[2])=="nativeaerial")return NativeAerialAcceptance(vk);
    if(argc>2&&std::string(argv[2])=="nativeaerial1080p")return NativeAerialAcceptance(vk,true);
    if(argc>2&&std::string(argv[2])=="nativeaerialcache")return NativeAerialAcceptance(vk,false,true);
    if(argc>2&&std::string(argv[2])=="nativeaerialcache1080p")return NativeAerialAcceptance(vk,true,true);
    const bool smoke=argc>2&&std::string(argv[2])=="smoke";
    const unsigned mode=argc>3?unsigned(std::atoi(argv[3])):2;
    // Deliberately odd width exercises row-pitch stripping.
    const unsigned w=smoke?641:1920,h=smoke?361:1080;
    SetEnvironmentVariableA("BLACK_ENGINE_LOCAL_LIGHTS",mode==2?"2":mode==1?"1":"0");
    for(auto name:{"BLACK_ENGINE_BLACK_HORIZON","BLACK_ENGINE_HDR_SCENE","BLACK_ENGINE_FRAME_GRAPH","BLACK_ENGINE_CPU_PROFILE","BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","BLACK_ENGINE_D3D12_OFFLINE_SHADERS","BLACK_ENGINE_LOCAL_LIGHT_ORDERED_UPLOAD","BLACK_ENGINE_LOCAL_LIGHT_GPU_TRANSFORM","BLACK_ENGINE_VERIFY_LINEAR_HDR"})
        _putenv_s(name,"1");
    for(auto name:{"BLACK_ENGINE_GPU_CULLING","BLACK_ENGINE_H36B_WEATHER_HDR","BLACK_ENGINE_H36B_FOG","BLACK_ENGINE_PBR_WORK_SKIP"})
        _putenv_s(name,"0");
    HWND hwnd=rhi_test::CreateHiddenWindow(L"BlackMixedLocalLightBenchmark");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D)){std::cerr<<r.LastError();return 1;}
    r.SetProjection(math::PerspectiveFovRH(.78f,float(w)/h,.1f,200.f));
    r.SetView(math::LookAtRH({0,0,4},{0,0,0},{0,1,0}));
    Scene scene;auto lighting=scene.LightingV1();lighting.sun.enabled=false;
    if(!scene.SetLightingV1(lighting))return 1;
    // Four distinct material families in the same frame, including
    // double-sided eager PSOs and single-sided lazy raster PSOs.
    for(unsigned family=0;family<4;++family){
        auto mesh=Tile(false);
        auto m=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
        if(!(family&1)){m->normalMap={};mesh->tangents.clear();}
        if(!(family&2))m->emissive={};
        m->doubleSided=family%2==0;
        if(family==2){m->alphaMode=horizon::AlphaModeV1::Mask;m->baseColor.rgba[3]=0;}
        if(family==3){m->alphaMode=horizon::AlphaModeV1::Blend;m->baseColorFactor[3]=.75f;}
        mesh->material=m;
        MeshInstance inst{mesh};inst.world=math::Identity();
        inst.world.at(0,0)=2.65f;inst.world.at(1,1)=1.5f;
        inst.world.at(3,0)=family%2?1.4f:-1.4f;
        inst.world.at(3,1)=family<2?.82f:-.82f;
        if(!scene.Add(inst))return 1;
    }
    std::vector<horizon::LocalLightV1> lights(257);
    std::mt19937 rng(320);auto rnd=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
    for(auto& l:lights){l.position={rnd(-8,8),rnd(-5,5),rnd(.3f,4.f)};l.radius=rnd(.4f,1.5f);
        l.intensityCandela=rnd(.05f,.6f);l.color={rnd(.1f,1),rnd(.1f,1),rnd(.1f,1)};}
    lights[0].position={0,0,1.4f};lights[0].radius=5;lights[0].intensityCandela=12;
    lights[1].position={.4f,.2f,1.6f};lights[1].radius=3;lights[1].intensityCandela=1;
    lights[1].spot=true;lights[1].direction={-.2f,-.1f,-1};
    auto dir=std::filesystem::path("Testing/MixedLocalLights");std::filesystem::create_directories(dir);
    std::vector<std::uint8_t> empty,previous;
    for(unsigned track=0;track<4;++track){
        if(!mode&&track>0&&track<3)continue;
        if(track==1&&!scene.SetLocalLightsV1(lights))return 1;
        if(track==2){lights[0].position[0]+=.5f;if(!scene.SetLocalLightsV1(lights))return 1;
            r.SetView(math::LookAtRH({.2f,0,4},{0,0,0},{0,1,0}));}
        if(track==3){if(!scene.SetLocalLightsV1({}))return 1;r.SetView(math::LookAtRH({0,0,4},{0,0,0},{0,1,0}));}
        r.SetVerificationReadbackEnabled(true);std::vector<std::uint8_t> rgba,hdr;
        if(!r.Render(scene)||!r.LastVerificationFramePixels(rgba)||!r.LastVerificationLinearHdrV1(hdr)){std::cerr<<r.LastError();return 1;}
        auto d=r.Diagnostics();const bool lit=track==1||track==2;
        if(d.blackHorizonLitDrawCalls!=4||d.localLightDraws!=(lit?4u:0u)||
            rgba.size()!=std::size_t(w)*h*4||hdr.size()!=std::size_t(w)*h*8){std::cerr<<"BEP021 bad counters "<<d.blackHorizonLitDrawCalls<<" "<<d.localLightDraws;return 1;}
        if(track==0)empty=hdr;
        if(track==1){
            unsigned changed[4]{};
            for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
                const auto i=(std::size_t(y)*w+x)*8;
                if(!std::equal(hdr.begin()+i,hdr.begin()+i+6,empty.begin()+i))++changed[(y>=h/2?2:0)+(x>=w/2?1:0)];
            }
            for(auto n:changed)if(n<100){std::cerr<<"BEP021 quadrant unchanged";return 1;}
            std::cout<<"BEP021 lit quadrant changed pixels "<<changed[0]<<" "<<changed[1]<<" "<<changed[2]<<" "<<changed[3]<<"\n";
        }
        if(track==2&&hdr==previous)return 1;
        if(track==3&&hdr!=empty){std::cerr<<"BEP021 clear mismatch";return 1;}
        previous=hdr;
        for(const auto& pair:{std::pair{"rgba",&rgba},std::pair{"rgba16f",&hdr}}){
            std::ofstream f(dir/(std::to_string(track)+"."+pair.first),std::ios::binary);
            f.write(reinterpret_cast<const char*>(pair.second->data()),pair.second->size());f.close();if(!f)return 1;
        }
        if(lit){
            r.SetVerificationReadbackEnabled(false);
            for(unsigned f=0;f<6;++f)if(!r.Render(scene))return 1;
            std::vector<std::uint64_t> serials;std::map<std::uint64_t,double> times;
            for(unsigned f=0;f<24;++f){
                if(!r.Render(scene))return 1;auto diag=r.Diagnostics();
                if(diag.localLightTransforms||diag.localLightGridBuilds)return 1;
                if(f<16)serials.push_back(diag.lastSubmittedSerial);
                for(unsigned k=0;k<diag.gpuTimestampCount;++k){auto t=diag.gpuTimestampResults[k];if(t.scope==rhi::GpuTimestampScope::Frame&&t.durationNanoseconds)times[t.submissionSerial]=double(t.durationNanoseconds)/1.e6;}
            }
            std::vector<double> gpu;for(auto serial:serials){if(!times.contains(serial))return 1;gpu.push_back(times[serial]);}
            std::cout<<"BEP021 mixed track="<<track<<" mode="<<mode<<" gpu_p50="<<p50(gpu)<<"\n";
        }
    }
    return 0;
}
