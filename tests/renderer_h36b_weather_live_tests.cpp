// H3.6B-006 slice 2: actual opt-in Renderer FrameGraph HDR weather.
// Hidden-window GPU test; verifies visible foreground and sky color,
// camera changes, weather revision, three-frame UBO reuse and resizing.
#include "renderer.h"
#include "camera.h"
#include "scene.h"
#include "mesh.h"
#include "black_horizon_weather_environment.h"
#include "black_horizon_atmosphere.h"
#include "black_horizon_weather.h"
#include "black_horizon_weather_composition.h"
#include "rhi_test_common.h"
#include "../apps/engine/black_horizon_showcase.h"
#include <algorithm>
#include <chrono>
#include <thread>
#include <filesystem>
#include <fstream>

#include <windows.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <limits>
#include <string>
#include <vector>

// H3.6B-009 isolated live lighting proof. CPU phase and source calculation
// are deliberately independent of the renderer's uniform packing.
static bool VerifySceneFogLighting(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    Scene scene;
    auto providers=MakeBuiltinWeatherRegistryV1();
    WeatherEnvironmentV1 weather{};
    FogLayerV1 layer{};
    layer.id="scene_lighting_test";
    layer.enabled=true;
    layer.modelId="fog.height.exp";
    layer.parameters={0.05f,0.0f,0.0f,0.0f,100.0f};
    weather.fogLayers.push_back(layer);
    if(!scene.SetWeatherV1(weather,providers)) return false;
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr std::uint32_t w=640,h=480;
    if(!renderer.Initialize(hwnd,w,h,api)) {
        std::cerr<<"Scene fog lighting init: "<<renderer.LastError()<<"\n";
        return false;
    }
    Camera camera;
    camera.position={0,10,3};
    renderer.SetView(camera.View());
    renderer.SetProjection(math::PerspectiveFovRH(1.0471975512f,float(w)/h,.1f,100.f));
    const float tangent=std::tan(1.0471975512f*.5f);
    const float x=(2.f*(float(w/2)+.5f)/w-1.f)*tangent*float(w)/h;
    const float y=(1.f-2.f*(float(h/2)+.5f)/h)*tangent;
    const float length=std::sqrt(1.f+x*x+y*y);
    const Float3 ray{x/length,y/length,-1.f/length};
    std::array<int,6> reds{};
    bool ok=true;
    for(unsigned c=0;c<6;++c) {
        auto lighting=scene.LightingV1();
        lighting.environment.ambientRadiance={.015f,.025f,.035f};
        lighting.sun.enabled=c!=2;
        lighting.sun.directional.illuminanceLux=c==3?0.f:1.4f;
        lighting.sun.directional.color={1.f,.65f,.35f};
        lighting.sun.directional.directionToLight=c==1?Float3{0,0,1}:Float3{0,0,-1};
        if(c>=4)
            lighting.sun.directional.directionToLight={0,c==4?.6f:-.6f,-.8f};
        auto atmosphere=scene.AtmosphereV1();
        atmosphere.enabled=c>=4;
        atmosphere.worldGroundY=0.f;
        if(!scene.SetLightingV1(lighting)||!scene.SetAtmosphereV1(atmosphere))
            return false;
        for(int i=0;i<4;++i) {
            if(!renderer.Render(scene)) {
                std::cerr<<"Scene fog lighting render: "<<renderer.LastError()<<"\n";
                return false;
            }
        }
        std::vector<std::uint8_t> pixels;
        if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()<std::uint64_t(w)*h*4)
            return false;
        Float3 sky{.025f,.035f,.055f},solarT{1,1,1};
        if(atmosphere.enabled) {
            const Float3 pos{0,atmosphere.settings.planetRadiusMeters+10.f,0};
            if(!EvaluateAtmosphereTransmittanceToSpaceV1(
                   atmosphere.settings,pos,lighting.sun.directional.directionToLight,
                   kAtmosphereTransmittanceSamplesV1,solarT) ||
               !EvaluateAtmosphereBackgroundRadianceLutApproxV1(
                   atmosphere.settings,lighting.sun,pos,ray,sky))
                return false;
        }
        const auto& sun=lighting.sun.directional;
        const double mu=double(ray[0])*sun.directionToLight[0]+
                        double(ray[1])*sun.directionToLight[1]+
                        double(ray[2])*sun.directionToLight[2];
        const double g=.35;
        const double phase=(1-g*g)/(4.0*3.14159265358979323846*
            std::pow(1+g*g-2*g*mu,1.5));
        const double t=std::exp(-5.0);
        const auto offset=(std::uint64_t(h/2)*w+w/2)*4;
        std::cout<<"H3.6B-009 LIGHT case="<<c<<" actual=";
        for(int ch=0;ch<3;++ch) {
            const double source=lighting.environment.ambientRadiance[ch]+
                (lighting.sun.enabled?double(sun.illuminanceLux)*sun.color[ch]*solarT[ch]*phase:0.0);
            const double hdr=t*sky[ch]+(1-t)*source;
            const int expected=int(std::lround(255.0*4*hdr/(1+4*hdr)));
            const int actual=pixels[offset+ch];
            if(ch==0)reds[c]=actual;
            std::cout<<actual<<"/"<<expected<<" ";
            if(std::abs(actual-expected)>(atmosphere.enabled?5:2))ok=false;
        }
        std::cout<<"\n";
    }
    // Stronger forward scatter, disabled sun == zero intensity, planet
    // occludes direct illumination at night (ambient remains authored).
    return ok && reds[0]>reds[1]+20 && reds[2]==reds[3] &&
           reds[4]>reds[5]+15;
}

// H3.6B-010 live GPU oracle: same CPU registry used for authored weather,
// but independent double-precision ray clipping and optical composition.
static bool VerifyFogVolumes(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    const auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr std::uint32_t w=640,h=480;
    if(!renderer.Initialize(hwnd,w,h,api)) {
        std::cerr<<renderer.LastError()<<"\n";return false;
    }
    Camera camera;
    camera.position={0,0,3};
    constexpr float fov=1.0471975512f;
    const auto applyCamera=[&]{
        renderer.SetView(camera.View());
        renderer.SetProjection(math::PerspectiveFovRH(fov,float(w)/h,.1f,100.f));
    };
    applyCamera();
    auto layer=[](const char* id,float density,bool bounded,Float3 origin,
                  Float3 lo,Float3 hi) {
        FogLayerV1 f{};
        f.id=id;f.enabled=true;f.modelId="fog.height.exp";
        f.parameters={density,.045f,0.f,1.f,60.f};
        f.placement.originMeters=origin;
        f.placement.bounded=bounded;
        f.placement.localMinMeters=lo;
        f.placement.localMaxMeters=hi;
        return f;
    };
    auto a=layer("a",.035f,true,{0,0,-7},{-3,-2,-5},{3,4,5});
    auto b=layer("b",.025f,true,{1,0,-10},{-3,-3,-5},{3,3,5});
    auto global=layer("global",.004f,false,{0,0,0},{},{});
    auto miss=layer("miss",.05f,true,{80,0,-10},{-1,-2,-3},{1,2,3});
    FogLayerV1 noop{};noop.id="no_op";noop.enabled=true;
    bool ok=true;
    const auto draw=[&](const WeatherEnvironmentV1& weather,std::vector<std::uint8_t>& pixels){
        if(!scene.SetWeatherV1(weather,registry))return false;
        for(int i=0;i<4;++i)if(!renderer.Render(scene)){
            std::cerr<<"Volume render: "<<renderer.LastError()<<"\n";return false;
        }
        return renderer.LastVerificationFramePixels(pixels)&&pixels.size()>=std::uint64_t(w)*h*4;
    };
    std::vector<std::uint8_t> overlapPixels;
    for(unsigned c=0;c<10;++c) {
        WeatherEnvironmentV1 weather{};
        switch(c){
        case 0:weather.fogLayers={noop};break;
        case 1:weather.fogLayers={a};break;
        case 2:weather.fogLayers={b};break;
        case 3:weather.fogLayers={a,b};break;
        case 4:weather.fogLayers={b,a};break;
        case 5:weather.fogLayers={miss};break;
        case 6:weather.fogLayers={a,b,global};break;
        case 7:weather.fogLayers={a,b};camera.position={0,0,-7};applyCamera();break;
        case 8:
            camera.position={0,0,3};applyCamera();
            for(unsigned i=0;i<32;++i){
                auto f=global;f.id="layer_"+std::to_string(i);
                f.parameters[0]=.0005f;weather.fogLayers.push_back(f);
            }
            break;
        case 9:
            a.enabled=false;weather.fogLayers={a};break;
        }
        std::vector<std::uint8_t> pixels;
        if(!draw(weather,pixels))return false;
        for(std::uint32_t py:{h/4,h/2,3*h/4})
            for(std::uint32_t px:{w/4,w/2,3*w/4}) {
                const float t=std::tan(fov*.5f);
                const float x=(2.f*(float(px)+.5f)/w-1.f)*t*float(w)/h;
                const float y=(1.f-2.f*(float(py)+.5f)/h)*t;
                const float len=std::sqrt(1.f+x*x+y*y);
                WeatherHdrInputV1 in{};
                in.ray.cameraWorldMeters={camera.position.x,camera.position.y,camera.position.z};
                in.ray.unitDirection={x/len,y/len,-1.f/len};
                in.depth.backgroundDistanceMeters=60.f;
                in.preWeatherHdr={.025f,.035f,.055f};
                in.fogSourceRadiance={.13f,.20f,.31f};
                WeatherOpticalResultV1 expected{};
                if(!EvaluateWeatherHdrReferenceV1(weather,registry,in,expected))return false;
                const auto offset=(std::uint64_t(py)*w+px)*4;
                for(int ch=0;ch<3;++ch){
                    const double hdr=expected.compositedHdr[ch];
                    const int value=int(std::lround(255.*4*hdr/(1+4*hdr)));
                    if(std::abs(int(pixels[offset+ch])-value)>2){
                        std::cerr<<"Volume mismatch case="<<c<<" pixel="<<px<<","<<py
                                 <<" ch="<<ch<<" actual="<<int(pixels[offset+ch])
                                 <<" expected="<<value<<"\n";
                        ok=false;
                    }
                }
                if(px==w/2&&py==h/2)
                    std::cout<<"H3.6B-010 VOLUME case="<<c<<" T="<<expected.transmittance
                             <<" RGB="<<int(pixels[offset])<<","<<int(pixels[offset+1])
                             <<","<<int(pixels[offset+2])<<"\n";
            }
        if(c==3)overlapPixels=pixels;
        if(c==4 && overlapPixels!=pixels){std::cerr<<"Overlap order changed frame\n";ok=false;}
    }
    // Actual opaque triangle at z=0. A volume behind it must not change
    // the foreground; the same box must still affect adjacent sky pixels.
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{0,.9f,0},{1,.25f,.0625f}},{{.9f,-.8f,0},{1,.25f,.0625f}},
                    {{-.9f,-.8f,0},{1,.25f,.0625f}}};
    mesh->indices={0,1,2};
    if(!scene.Add(MeshInstance{mesh}))return false;
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={noop};
    std::vector<std::uint8_t> clean,occluded;
    if(!draw(weather,clean))return false;
    a.enabled=true;
    a.placement.localMinMeters={-20,-20,-5};
    a.placement.localMaxMeters={20,20,5};
    weather.fogLayers={a};
    if(!draw(weather,occluded))return false;
    const auto center=(std::uint64_t(h/2)*w+w/2)*4;
    const auto corner=(std::uint64_t(h/4)*w+w/4)*4;
    for(int ch=0;ch<3;++ch)
        if(std::abs(int(clean[center+ch])-int(occluded[center+ch]))>1)ok=false;
    if(int(occluded[corner])<=int(clean[corner])+5)ok=false;
    std::cout<<"H3.6B-010 OCCLUSION centerR="<<int(clean[center])<<"/"
             <<int(occluded[center])<<" skyR="<<int(clean[corner])<<"/"
             <<int(occluded[corner])<<"\n";
    return ok;
}

// H3.6B-011: deterministic actual renderer captures, same authored gallery
// as interactive launch. Save unmodified RGB bytes as binary PPM.
static bool CaptureFogGallery(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    Scene scene;
    EntityHandle movable{};
    if(!showcase::CreateLocalFogGallery(scene,movable))return false;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr std::uint32_t w=960,h=540;
    if(!renderer.Initialize(hwnd,w,h,api)) {
        std::cerr<<"Gallery init: "<<renderer.LastError()<<"\n";return false;
    }
    const auto dir=std::filesystem::path("Testing")/"WeatherCaptures";
    std::error_code ec;
    std::filesystem::create_directories(dir,ec);
    if(ec)return false;
    Camera camera;
    std::vector<std::uint8_t> baseline,active;
    for(unsigned i=0;i<5;++i) {
        camera.position=i<3?math::Vec3{0,3,12}:
            (i==3?math::Vec3{-2,1.5f,-9}:math::Vec3{0,9,12});
        camera.pitch=i==4?-.19f:-.08f;
        auto weather=showcase::LocalFogWeather(i!=0);
        if(i==2)std::reverse(weather.fogLayers.begin(),weather.fogLayers.end());
        if(!scene.SetWeatherV1(weather,registry))return false;
        renderer.SetView(camera.View());
        renderer.SetProjection(math::PerspectiveFovRH(
            1.0471975512f,float(w)/h,.1f,200.f));
        for(int frame=0;frame<4;++frame)
            if(!renderer.Render(scene)){
                std::cerr<<"Gallery render: "<<renderer.LastError()<<"\n";
                return false;
            }
        std::vector<std::uint8_t> bytes;
        if(!renderer.LastVerificationFramePixels(bytes) ||
           bytes.size()!=std::uint64_t(w)*h*4)return false;
        if(i==0) {
            baseline=bytes;
            // The gallery has no terrain. Bottom corners are actual
            // atmosphere boundary rays, not the reference mesh.
            const auto corner=(std::uint64_t(h-8)*w+8)*4;
            std::cout<<"VISUAL GROUND gallery lower corner RGB="
                     <<int(bytes[corner])<<","<<int(bytes[corner+1])<<","
                     <<int(bytes[corner+2])<<"\n";
            if(bytes[corner]<8 || bytes[corner+1]<8 || bytes[corner+2]<8)
                return false;
        }
        if(i==1)active=bytes;
        if(i==2 && active!=bytes){
            std::cerr<<"Gallery overlap order changed pixels\n";return false;
        }
        if(i==1) {
            std::size_t changed=0;
            for(std::size_t n=0;n<bytes.size();n+=4)
                if(std::abs(int(bytes[n])-int(baseline[n]))+
                   std::abs(int(bytes[n+1])-int(baseline[n+1]))+
                   std::abs(int(bytes[n+2])-int(baseline[n+2]))>6)++changed;
            std::cout<<"H3.6B-011 pixels changed="<<changed<<"/"<<w*h<<"\n";
            if(changed<w*h/100)return false;
        }
        const char* names[]={"baseline","overlap","reversed","inside","above"};
        const auto path=dir/(std::string(vk?"vulkan_":"d3d12_")+names[i]+".ppm");
        std::ofstream file(path,std::ios::binary);
        file<<"P6\n"<<w<<" "<<h<<"\n255\n";
        for(std::size_t n=0;n<bytes.size();n+=4)
            file.write(reinterpret_cast<const char*>(bytes.data()+n),3);
        file.close();
        if(!file)return false;
        std::cout<<"H3.6B-011 capture "<<path.string()<<"\n";
    }
    return true;
}

// Render cloud edits on one live HDR renderer against the analytic oracle,
// with no weather, camera, or renderer reset between separate API calls.
static bool VerifyCloudEdits(HWND hwnd,black::rhi::Api api,bool warp) {
    using namespace black;
    using namespace black::horizon;
    const auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 original{};
    original.id="cloud_edit_oracle";
    original.enabled=true;
    original.densityId=std::string(kCloudEllipsoidV1);
    original.densityParameters={5,3,7,.8f,.18f};
    original.lightingId=std::string(kCloudConstantLightV1);
    original.lightingParameters={.6f,.7f,.8f};
    original.placement.originMeters={0,0,-12};
    original.placement.windMetersPerSecond={2,0,0};
    auto disabled=original;
    disabled.enabled=false;
    FogLayerV1 noFog{};noFog.id="no_fog";
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={noFog};weather.cloudLayers={disabled};
    if(!scene.SetWeatherV1(weather,registry))return false;
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    if(warp){
        renderer.SetGpuHint("warp");
        _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    }
    // Hosted software adapters execute the native HDR weather pass on the CPU.
    // Preserve aspect ratio, nine analytic rays and all edit cases while
    // reducing shaded pixels 25-fold; do not relax the fence deadline.
    const std::uint32_t w=warp?64u:320u,h=warp?48u:240u;
    if(!renderer.Initialize(hwnd,w,h,api)){
        std::cerr<<"Cloud edit init: "<<renderer.LastError()<<"\n";return false;
    }
    if(warp&&!renderer.IsVerifiedSoftwareAdapterV1())return false;
    Camera camera;camera.position={0,0,3};
    constexpr float fov=1.0471975512f;
    renderer.SetView(camera.View());
    renderer.SetProjection(math::PerspectiveFovRH(fov,float(w)/h,.1f,100.f));
    if(!renderer.SetWeatherTimeSecondsV1(0.f))return false;
    int center=0;
    const auto verify=[&](const char* label,const CloudLayerV1& expectedCloud){
        for(int i=0;i<4;++i)if(!renderer.Render(scene)){
            std::cerr<<label<<" Cloud edit render frame="<<i<<": "<<renderer.LastError()<<"\n";return false;
        }
        if(api==rhi::Api::Direct3D&&!renderer.Diagnostics().weatherSimpleSpecializationActive){
            std::cerr<<label<<" expected exact simple weather specialization\n";return false;
        }
        std::vector<std::uint8_t> pixels;
        if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=std::uint64_t(w)*h*4)return false;
        for(std::uint32_t py:{h/4,h/2,3*h/4})
            for(std::uint32_t px:{w/4,w/2,3*w/4}){
                const float t=std::tan(fov*.5f);
                const float x=(2.f*(float(px)+.5f)/w-1.f)*t*float(w)/h;
                const float y=(1.f-2.f*(float(py)+.5f)/h)*t;
                const float len=std::sqrt(1.f+x*x+y*y);
                WeatherHdrInputV1 in{};
                in.ray.cameraWorldMeters={0,0,3};
                in.ray.unitDirection={x/len,y/len,-1.f/len};
                in.depth.backgroundDistanceMeters=100000.f;
                in.preWeatherHdr={.025f,.035f,.055f};
                WeatherOpticalResultV1 expected{};
                if(!EvaluateCloudHdrReferenceV1(expectedCloud,registry,in,0,expected))return false;
                const auto at=(std::uint64_t(py)*w+px)*4;
                for(int ch=0;ch<3;++ch){
                    const double hdr=expected.compositedHdr[ch];
                    const int value=int(std::lround(255.*4*hdr/(1+4*hdr)));
                    if(std::abs(int(pixels[at+ch])-value)>2){
                        std::cerr<<label<<" Cloud edit mismatch "<<px<<","<<py<<" ch="<<ch
                                 <<" actual="<<int(pixels[at+ch])<<" expected="<<value<<"\n";
                        return false;
                    }
                }
                if(px==w/2&&py==h/2)center=pixels[at];
            }
        std::cout<<"Cloud edit "<<label<<" centerR="<<center<<"\n";
        return true;
    };
    if(!verify("disabled",disabled))return false;
    const int sky=center;
    if(!scene.SetCloudLayerV1(0,original,registry)||!verify("enabled",original)||center<=sky+20)return false;
    const int baseline=center;
    auto moved=original;
    moved.placement.originMeters[0]=80.f;
    if(!scene.SetCloudPlacementV1(0,moved.placement,registry)||!verify("origin",moved)||std::abs(center-sky)>2)return false;
    auto advected=original;
    advected.placement.timeOffsetSeconds=4.f;
    if(!scene.SetCloudPlacementV1(0,advected.placement,registry)||!verify("wind_time",advected)||std::abs(center-sky)>2)return false;
    auto bounded=original;
    bounded.placement.bounded=true;
    bounded.placement.localMinMeters={-5,-3,-7};
    bounded.placement.localMaxMeters={5,3,0};
    if(!scene.SetCloudPlacementV1(0,bounded.placement,registry)||!verify("bounded",bounded))return false;
    if(!scene.SetCloudPlacementV1(0,original.placement,registry)||!verify("placement_restored",original)||std::abs(center-baseline)>2)return false;
    auto empty=original;
    empty.densityParameters[4]=0.f;
    if(!scene.SetCloudDensityParametersV1(0,empty.densityParameters,registry)||!verify("density",empty)||std::abs(center-sky)>2)return false;
    if(!scene.SetCloudDensityParametersV1(0,original.densityParameters,registry)||!verify("density_restored",original)||std::abs(center-baseline)>2)return false;
    auto dim=original;
    dim.lightingParameters={.1f,.2f,.3f};
    if(!scene.SetCloudLightingParametersV1(0,dim.lightingParameters,registry)||!verify("lighting",dim)||center>=baseline-10)return false;
    if(!scene.SetCloudLightingParametersV1(0,original.lightingParameters,registry)||!verify("lighting_restored",original)||std::abs(center-baseline)>2)return false;
    const auto revision=scene.WeatherRevision();
    if(scene.SetCloudDensityParametersV1(0,{},registry)||
       scene.SetCloudPlacementV1(1,original.placement,registry)||
       !scene.SetCloudPlacementV1(0,original.placement,registry)||
       scene.WeatherRevision()!=revision||!verify("rollback_noop",original)||std::abs(center-baseline)>2)return false;
    if(!scene.SetCloudLayerV1(0,disabled,registry)||!verify("disabled_again",disabled)||std::abs(center-sky)>2)return false;
    // Same live renderer: ensure the specialized shader still clips against
    // real opaque depth, not just the analytic sky fixture.
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{0,.9f,0},{1,.25f,.0625f}},{{.9f,-.8f,0},{1,.25f,.0625f}},
                    {{-.9f,-.8f,0},{1,.25f,.0625f}}};
    mesh->indices={0,1,2};
    if(!scene.Add(MeshInstance{mesh}))return false;
    const auto drawPixels=[&](std::vector<std::uint8_t>& pixels){
        for(int i=0;i<4;++i)if(!renderer.Render(scene)){
            std::cerr<<"Cloud edit depth render: "<<renderer.LastError()<<"\n";return false;
        }
        return renderer.LastVerificationFramePixels(pixels)&&pixels.size()==std::uint64_t(w)*h*4;
    };
    std::vector<std::uint8_t> clean,occluded;
    if(!drawPixels(clean))return false;
    auto wide=original;wide.densityParameters={12,9,7,.8f,.18f};
    if(!scene.SetCloudLayerV1(0,wide,registry)||!drawPixels(occluded))return false;
    const auto foreground=(std::uint64_t(h/2)*w+w/2)*4;
    const auto background=(std::uint64_t(h/4)*w+w/4)*4;
    for(int ch=0;ch<3;++ch)
        if(std::abs(int(clean[foreground+ch])-int(occluded[foreground+ch]))>1)return false;
    if(int(occluded[background])<=int(clean[background])+5)return false;
    std::cout<<"Cloud edit occlusion centerR="<<int(clean[foreground])<<"/"
             <<int(occluded[foreground])<<" skyR="<<int(clean[background])<<"/"
             <<int(occluded[background])<<"\n";
    return true;
}

// H3.6B-012: actual cloud ray marching compared to exact analytic
// ellipsoid integration, with animated authoring, bounds and scene depth.
static bool VerifyCloudVolume(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    const auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 cloud{};
    cloud.id="cloud_oracle";
    cloud.enabled=true;
    cloud.densityId=std::string(kCloudEllipsoidV1);
    cloud.densityParameters={5,3,7,.8f,.18f};
    cloud.lightingId=std::string(kCloudConstantLightV1);
    cloud.lightingParameters={.6f,.7f,.8f};
    cloud.placement.originMeters={0,0,-12};
    cloud.placement.windMetersPerSecond={2,0,0};
    FogLayerV1 noFog{};noFog.id="no_fog";
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={noFog};
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr std::uint32_t w=640,h=480;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    Camera camera;
    camera.position={0,0,3};
    constexpr float fov=1.0471975512f;
    auto draw=[&](std::vector<std::uint8_t>& pixels) {
        weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return false;
        renderer.SetView(camera.View());
        renderer.SetProjection(math::PerspectiveFovRH(fov,float(w)/h,.1f,100.f));
        for(int frame=0;frame<4;++frame)
            if(!renderer.Render(scene)){
                std::cerr<<"Cloud render: "<<renderer.LastError()<<"\n";return false;
            }
        return renderer.LastVerificationFramePixels(pixels)&&pixels.size()==std::uint64_t(w)*h*4;
    };
    bool ok=true;
    std::array<int,8> red{};
    const auto dir=std::filesystem::path("Testing")/"CloudCaptures";
    std::error_code ec;
    std::filesystem::create_directories(dir,ec);
    if(ec)return false;
    for(unsigned c=0;c<8;++c) {
        cloud.enabled=c!=0;
        cloud.placement.timeOffsetSeconds=c==2?4.f:0.f;
        cloud.placement.bounded=c==3;
        cloud.placement.localMinMeters={-5,-3,-7};
        cloud.placement.localMaxMeters={5,3,0};
        cloud.lightingId=c==5?"cloud.lighting.none":std::string(kCloudConstantLightV1);
        cloud.lightingParameters=c==5?std::vector<float>{}:std::vector<float>{.6f,.7f,.8f};
        cloud.densityParameters[4]=c==6?0.f:.18f;
        camera.position=c==4?math::Vec3{0,0,-12}:math::Vec3{0,0,3};
        if(c==7)camera.position={0,6,3};
        std::vector<std::uint8_t> pixels;
        if(!draw(pixels))return false;
        for(std::uint32_t py:{h/4,h/2,3*h/4})
            for(std::uint32_t px:{w/4,w/2,3*w/4}) {
                const float t=std::tan(fov*.5f);
                const float x=(2.f*(float(px)+.5f)/w-1.f)*t*float(w)/h;
                const float y=(1.f-2.f*(float(py)+.5f)/h)*t;
                const float len=std::sqrt(1.f+x*x+y*y);
                WeatherHdrInputV1 in{};
                in.ray.cameraWorldMeters={camera.position.x,camera.position.y,camera.position.z};
                in.ray.unitDirection={x/len,y/len,-1.f/len};
                in.depth.backgroundDistanceMeters=100000.f;
                in.preWeatherHdr={.025f,.035f,.055f};
                WeatherOpticalResultV1 expected{};
                if(!EvaluateCloudHdrReferenceV1(cloud,registry,in,0,expected))return false;
                const auto offset=(std::uint64_t(py)*w+px)*4;
                for(int ch=0;ch<3;++ch) {
                    const double hdr=expected.compositedHdr[ch];
                    const int value=int(std::lround(255.*4*hdr/(1+4*hdr)));
                    if(std::abs(int(pixels[offset+ch])-value)>2) {
                        std::cerr<<"Cloud mismatch case="<<c<<" pixel="<<px<<","<<py
                                 <<" ch="<<ch<<" actual="<<int(pixels[offset+ch])
                                 <<" expected="<<value<<"\n";ok=false;
                    }
                }
                if(px==w/2&&py==h/2){
                    red[c]=pixels[offset];
                    std::cout<<"H3.6B-012 CLOUD case="<<c<<" T="<<expected.transmittance
                        <<" RGB="<<int(pixels[offset])<<","<<int(pixels[offset+1])
                        <<","<<int(pixels[offset+2])<<"\n";
                }
            }
        if(c==1||c==2||c==4){
            const auto path=dir/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(c)+".ppm");
            std::ofstream file(path,std::ios::binary);
            file<<"P6\n"<<w<<" "<<h<<"\n255\n";
            for(std::size_t n=0;n<pixels.size();n+=4)
                file.write(reinterpret_cast<const char*>(pixels.data()+n),3);
            file.close();if(!file)return false;
        }
    }
    if(red[1]<=red[0]+20||red[2]!=red[0]||red[6]!=red[0]||red[5]>=red[0])ok=false;
    // A real opaque triangle in front of the cloud must remain unchanged.
    camera.position={0,0,3};
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{0,.9f,0},{1,.25f,.0625f}},{{.9f,-.8f,0},{1,.25f,.0625f}},
                    {{-.9f,-.8f,0},{1,.25f,.0625f}}};
    mesh->indices={0,1,2};
    if(!scene.Add(MeshInstance{mesh}))return false;
    std::vector<std::uint8_t> clean,occluded;
    cloud.enabled=false;
    if(!draw(clean))return false;
    cloud.enabled=true;
    cloud.densityParameters={12,9,7,.8f,.18f};
    if(!draw(occluded))return false;
    const auto center=(std::uint64_t(h/2)*w+w/2)*4;
    const auto corner=(std::uint64_t(h/4)*w+w/4)*4;
    for(int ch=0;ch<3;++ch)
        if(std::abs(int(clean[center+ch])-int(occluded[center+ch]))>1)ok=false;
    if(int(occluded[corner])<=int(clean[corner])+5)ok=false;
    std::cout<<"H3.6B-012 OCCLUSION centerR="<<int(clean[center])<<"/"
        <<int(occluded[center])<<" skyR="<<int(clean[corner])<<"/"
        <<int(occluded[corner])<<"\n";
    return ok;
}

// H3.6B-013: real GPU view/solar integration vs a double-precision
// 512 x 256 CPU quadrature. Keep the same density across lighting cases.
static bool VerifySunCloud(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    const auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 cloud{};
    cloud.id="sun_cloud_oracle";
    cloud.enabled=true;
    cloud.densityId=std::string(kCloudEllipsoidV1);
    cloud.densityParameters={5,3,7,.8f,.45f};
    cloud.lightingId=std::string(kCloudSunLightV1);
    cloud.lightingParameters={.9f,0.f};
    cloud.placement.originMeters={0,0,-12};
    FogLayerV1 noFog{};noFog.id="no_fog";
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={noFog};
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr std::uint32_t w=320,h=240;
    if(!renderer.Initialize(hwnd,w,h,api)){
        std::cerr<<renderer.LastError()<<"\n";return false;
    }
    constexpr float fov=1.0471975512f;
    Camera camera;
    bool ok=true;
    std::array<int,10> red{};
    const auto dir=std::filesystem::path("Testing")/"SunCloudCaptures";
    std::error_code ec;
    std::filesystem::create_directories(dir,ec);
    if(ec)return false;
    for(unsigned c=0;c<10;++c) {
        auto lighting=scene.LightingV1();
        lighting.environment.ambientRadiance={.025f,.035f,.05f};
        lighting.sun.enabled=c!=4;
        lighting.sun.directional.illuminanceLux=6.f;
        lighting.sun.directional.color={1,.8f,.6f};
        lighting.sun.directional.directionToLight=c==0?Float3{0,0,1}:
            (c==2?Float3{0,1,0}:Float3{0,0,-1});
        cloud.lightingParameters={c==5?0.f:.9f,c==3?.65f:0.f};
        cloud.placement.bounded=c==6;
        cloud.placement.localMinMeters={-5,-3,-7};
        cloud.placement.localMaxMeters={5,3,0};
        camera.position=c==7?math::Vec3{0,0,-12}:math::Vec3{0,0,3};
        cloud.placement.originMeters={0,0,-12};
        auto atmosphere=scene.AtmosphereV1();
        atmosphere.enabled=c>=8;
        atmosphere.worldGroundY=-10.f;
        if(atmosphere.enabled)
            lighting.sun.directional.directionToLight={0,c==8?.6f:-.6f,-.8f};
        weather.cloudLayers={cloud};
        if(!scene.SetLightingV1(lighting)||!scene.SetAtmosphereV1(atmosphere)||
           !scene.SetWeatherV1(weather,registry))return false;
        renderer.SetView(camera.View());
        renderer.SetProjection(math::PerspectiveFovRH(fov,float(w)/h,.1f,100.f));
        for(int frame=0;frame<4;++frame)
            if(!renderer.Render(scene)){
                std::cerr<<"Sun cloud render: "<<renderer.LastError()<<"\n";return false;
            }
        std::vector<std::uint8_t> pixels;
        if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=std::uint64_t(w)*h*4)
            return false;
        auto opticalLighting=lighting;
        if(atmosphere.enabled) {
            const Float3 pos{0,atmosphere.settings.planetRadiusMeters+10.f,0};
            Float3 t{};
            if(!EvaluateAtmosphereTransmittanceToSpaceV1(
                atmosphere.settings,pos,lighting.sun.directional.directionToLight,
                kAtmosphereTransmittanceSamplesV1,t))return false;
            for(int ch=0;ch<3;++ch)opticalLighting.sun.directional.color[ch]*=t[ch];
        }
        for(std::uint32_t py:{h/2-20,h/2,h/2+20})
            for(std::uint32_t px:{w/2-30,w/2,w/2+30}) {
                const float tangent=std::tan(fov*.5f);
                const float x=(2.f*(float(px)+.5f)/w-1.f)*tangent*float(w)/h;
                const float y=(1.f-2.f*(float(py)+.5f)/h)*tangent;
                const float len=std::sqrt(1.f+x*x+y*y);
                WeatherHdrInputV1 in{};
                in.ray.cameraWorldMeters={camera.position.x,camera.position.y,camera.position.z};
                in.ray.unitDirection={x/len,y/len,-1.f/len};
                in.depth.backgroundDistanceMeters=100000.f;
                in.preWeatherHdr={.025f,.035f,.055f};
                if(atmosphere.enabled) {
                    const Float3 pos{0,atmosphere.settings.planetRadiusMeters+10.f,0};
                    if(!EvaluateAtmosphereBackgroundRadianceLutApproxV1(
                        atmosphere.settings,lighting.sun,pos,in.ray.unitDirection,in.preWeatherHdr))
                        return false;
                }
                WeatherOpticalResultV1 expected{};
                if(!EvaluateSunCloudHdrReferenceV1(cloud,registry,in,0,opticalLighting,expected))
                    return false;
                const auto offset=(std::uint64_t(py)*w+px)*4;
                for(int ch=0;ch<3;++ch){
                    const double hdr=expected.compositedHdr[ch];
                    const int value=int(std::lround(255.*4*hdr/(1+4*hdr)));
                    if(std::abs(int(pixels[offset+ch])-value)>(atmosphere.enabled?5:2)){
                        std::cerr<<"Sun cloud mismatch case="<<c<<" pixel="<<px<<","<<py
                            <<" ch="<<ch<<" actual="<<int(pixels[offset+ch])
                            <<" expected="<<value<<"\n";ok=false;
                    }
                }
                if(px==w/2&&py==h/2){
                    red[c]=pixels[offset];
                    std::cout<<"H3.6B-013 SUN case="<<c<<" T="<<expected.transmittance
                        <<" RGB="<<int(pixels[offset])<<","<<int(pixels[offset+1])
                        <<","<<int(pixels[offset+2])<<"\n";
                }
            }
        if(c<4||c==8||c==9) {
            const auto path=dir/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(c)+".ppm");
            std::ofstream file(path,std::ios::binary);
            file<<"P6\n"<<w<<" "<<h<<"\n255\n";
            for(std::size_t n=0;n<pixels.size();n+=4)
                file.write(reinterpret_cast<const char*>(pixels.data()+n),3);
            file.close();if(!file)return false;
        }
    }
    // g=0 removes angular variation, so this brightness difference
    // is specifically caused by solar extinction inside the cloud.
    return ok&&red[0]>red[1]+15&&red[3]>red[1]+15&&red[4]>red[5]&&red[8]>red[9]+10;
}

// H3.6B-014: explicit renderer clock, CPU/GPU parity and reproducible
// procedural density/solar integration. The authored Scene stays fixed.
static bool VerifyLobedCloud(HWND hwnd,black::rhi::Api api,bool vk,bool detailed=false,bool cellular=false,bool cumulus=false,bool fastSolar=false) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 cloud{};
    cloud.id="lobed_animation";
    cloud.enabled=true;
    cloud.densityId=std::string(kCloudLobedV1);
    cloud.densityParameters={7,4,5,.9f,.38f,1.f};
    if(detailed) {
        cloud.densityId=std::string(kCloudDetailedV1);
        cloud.densityParameters.push_back(1.f);
    }
    cloud.lightingId=std::string(kCloudSunLightV1);
    cloud.lightingParameters={.95f,.35f};
    if(cellular||cumulus) {
        cloud.densityId=std::string(cumulus?kCloudCumulusV1:kCloudCellularV1);
        cloud.densityParameters={7,4,5,.9f,.38f,1.f,1.f,1.f};
        cloud.lightingId=std::string(kCloudBroadLightV1);
        cloud.lightingParameters.push_back(.4f);
    }
    cloud.placement.originMeters={-2,0,-15};
    cloud.placement.windMetersPerSecond={2,0,0};
    cloud.placement.timeOffsetSeconds=.5f;
    WeatherEnvironmentV1 weather{};
    weather.cloudLayers={cloud};
    auto lighting=scene.LightingV1();
    lighting.environment.ambientRadiance={.06f,.08f,.12f};
    lighting.sun.directional.directionToLight={-.6f,.8f,0};
    lighting.sun.directional.illuminanceLux=9;
    if(!scene.SetWeatherV1(weather,registry)||!scene.SetLightingV1(lighting))return false;
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr std::uint32_t w=480,h=320;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    Camera camera;
    camera.position={0,0,3};
    constexpr float fov=1.0471975512f;
    renderer.SetView(camera.View());
    renderer.SetProjection(math::PerspectiveFovRH(fov,float(w)/h,.1f,100.f));
    const auto dir=std::filesystem::path("Testing")/(std::getenv("BLACK_ENGINE_H36B_DENSITY_CACHE") && std::string(std::getenv("BLACK_ENGINE_H36B_DENSITY_CACHE"))=="1"?"CachedCumulusCloudCaptures":fastSolar?"FastCumulusCloudCaptures":cumulus?"CumulusCloudCaptures":cellular?"CellularCloudCaptures":detailed?"DetailedCloudCaptures":"LobedCloudCaptures");
    std::error_code ec;std::filesystem::create_directories(dir,ec);
    if(ec)return false;
    std::vector<std::uint8_t> first,second;
    bool ok=true;
    const auto revision=scene.WeatherRevision();
    constexpr float times[]={0,1.5f,3,0,0};
    for(unsigned c=0;c<5;++c) {
        if(!renderer.SetWeatherTimeSecondsV1(times[c]))return false;
        if(c==4 && renderer.SetWeatherTimeSecondsV1(std::numeric_limits<float>::quiet_NaN()))
            return false;
        for(int frame=0;frame<4;++frame)
            if(!renderer.Render(scene)){
                std::cerr<<"Lobed cloud render: "<<renderer.LastError()<<"\n";return false;
            }
        std::vector<std::uint8_t> pixels;
        if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=std::uint64_t(w)*h*4)
            return false;
        if(c==0)first=pixels;
        if(c==1)second=pixels;
        if(c>=3 && first!=pixels){std::cerr<<"Time replay differs\n";ok=false;}
        if(scene.WeatherRevision()!=revision)return false;
        if(c<3) {
            for(std::uint32_t py:{h/2-30,h/2,h/2+30})
                for(std::uint32_t px:{w/2-70,w/2,w/2+70}){
                    const float t=std::tan(fov*.5f);
                    const float x=(2.f*(float(px)+.5f)/w-1.f)*t*float(w)/h;
                    const float y=(1.f-2.f*(float(py)+.5f)/h)*t;
                    const float len=std::sqrt(1.f+x*x+y*y);
                    WeatherHdrInputV1 in{};
                    in.ray.cameraWorldMeters={0,0,3};
                    in.ray.unitDirection={x/len,y/len,-1.f/len};
                    in.depth.backgroundDistanceMeters=100000.f;
                    in.preWeatherHdr={.025f,.035f,.055f};
                    WeatherOpticalResultV1 expected{};
                    if(!EvaluateSunCloudHdrReferenceV1(cloud,registry,in,times[c],lighting,expected))
                        return false;
                    const auto offset=(std::uint64_t(py)*w+px)*4;
                    for(int ch=0;ch<3;++ch){
                        const double hdr=expected.compositedHdr[ch];
                        const int value=int(std::lround(255.*4*hdr/(1+4*hdr)));
                        if(std::abs(int(pixels[offset+ch])-value)>2){
                            std::cerr<<"Lobed mismatch time="<<times[c]<<" pixel="<<px<<","<<py
                                <<" ch="<<ch<<" actual="<<int(pixels[offset+ch])
                                <<" expected="<<value<<"\n";ok=false;
                        }
                    }
                    if(px==w/2&&py==h/2)
                        std::cout<<"H3.6B-014 LOBED t="<<times[c]<<" T="<<expected.transmittance
                            <<" RGB="<<int(pixels[offset])<<","<<int(pixels[offset+1])
                            <<","<<int(pixels[offset+2])<<"\n";
                }
            const auto path=dir/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(c)+".ppm");
            std::ofstream file(path,std::ios::binary);
            file<<"P6\n"<<w<<" "<<h<<"\n255\n";
            for(std::size_t n=0;n<pixels.size();n+=4)
                file.write(reinterpret_cast<const char*>(pixels.data()+n),3);
            file.close();if(!file)return false;
        }
    }
    std::size_t changed=0;
    for(std::size_t i=0;i<first.size();i+=4)
        if(std::abs(int(first[i])-int(second[i]))>4)++changed;
    std::cout<<"H3.6B-014 motion changed pixels="<<changed<<" / "<<w*h
             <<" exact replay and invalid-time preservation="<<ok<<"\n";
    return ok&&changed>w*h/100;
}

// Visual quality pass 002: actual sky-colored exponential fog, plus
// independently integrated fog/cloud overlap with distinct source colors.
static bool VerifySkyFog(HWND hwnd,black::rhi::Api api,bool vk,bool detailed=false,bool cellular=false) {
    using namespace black;
    using namespace black::horizon;
    Scene scene;
    auto registry=MakeBuiltinWeatherRegistryV1();
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    auto lighting=scene.LightingV1();
    lighting.sun.directional.directionToLight={0,.6f,-.8f};
    lighting.sun.directional.illuminanceLux=9.f;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(lighting))return false;
    FogLayerV1 fog{};
    fog.id="horizon_height_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.012f,.10f,0.f,0.f,4000.f};
    CloudLayerV1 cloud{};
    cloud.id="overlap_cloud";cloud.enabled=true;
    cloud.densityId=std::string(kCloudEllipsoidV1);
    cloud.densityParameters={5,5,7,.8f,.18f};
    cloud.lightingId=std::string(kCloudConstantLightV1);
    cloud.lightingParameters={.6f,.7f,.8f};
    cloud.placement.originMeters={0,3,-12};
    WeatherEnvironmentV1 weather{};
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr std::uint32_t w=640,h=480;
    if(!renderer.Initialize(hwnd,w,h,api)){std::cerr<<renderer.LastError()<<"\n";return false;}
    Camera camera;camera.position={0,3,3};
    constexpr float fov=1.0471975512f;
    renderer.SetView(camera.View());
    renderer.SetProjection(math::PerspectiveFovRH(fov,float(w)/h,.1f,100.f));
    Float3 source{};
    if(!EvaluateAtmosphereBackgroundRadianceLutApproxV1(atmosphere.settings,lighting.sun,
        {0,atmosphere.settings.planetRadiusMeters+100,0},{1,0,0},source))return false;
    const auto dir=std::filesystem::path("Testing")/(cellular?"CellularSkyCaptures":detailed?"DetailedSkyCaptures":"SkyFogCaptures");
    std::error_code ec;std::filesystem::create_directories(dir,ec);if(ec)return false;
    std::array<std::vector<std::uint8_t>,4> frames;
    bool ok=true;
    for(unsigned c=0;c<4;++c){
        fog.enabled=(c&1)!=0;cloud.enabled=(c&2)!=0;
        weather.fogLayers={fog};weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return false;
        for(int f=0;f<4;++f)if(!renderer.Render(scene)){
            std::cerr<<"Sky fog render: "<<renderer.LastError()<<"\n";return false;
        }
        auto& pixels=frames[c];
        if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=std::uint64_t(w)*h*4)return false;
        for(std::uint32_t py:{h/4,h/2,3*h/4}) {
            const auto px=w/2;
            const float t=std::tan(fov*.5f);
            const float x=(2.f*(float(px)+.5f)/w-1.f)*t*float(w)/h;
            const float y=(1.f-2.f*(float(py)+.5f)/h)*t;
            const float len=std::sqrt(1.f+x*x+y*y);
            const Float3 ray{x/len,y/len,-1.f/len};
            Float3 background{};
            if(!EvaluateAtmosphereBackgroundRadianceLutApproxV1(
                atmosphere.settings,lighting.sun,
                {0,atmosphere.settings.planetRadiusMeters+3,0},ray,background))return false;
            // Independent uniform 0.05m quadrature over the entire finite
            // fog path. The cloud lies within that path in this fixture.
            double T=1,sc[3]{};
            if(c)for(int i=0;i<80000;++i){
                const double s=(i+.5)*.05;
                const double tf=fog.enabled?.012*std::exp(-.10*(std::max)(0.,3.+ray[1]*s))*.05:0.;
                const double qx=ray[0]*s/5.,qy=ray[1]*s/5.,qz=(15.+ray[2]*s)/7.;
                const double e=(std::max)(0.,1-qx*qx-qy*qy-qz*qz);
                const double tc=cloud.enabled?.8*.18*e*e*.05:0.;
                const double tau=tf+tc;
                if(tau<=0)continue;
                const double weight=T*(-std::expm1(-tau));
                for(int ch=0;ch<3;++ch)sc[ch]+=weight*(tf*source[ch]+tc*cloud.lightingParameters[ch])/tau;
                T*=std::exp(-tau);
                if(T<1.e-12)break;
            }
            const auto offset=(std::uint64_t(py)*w+px)*4;
            std::cout<<"SKY FOG case="<<c<<" y="<<py<<" RGB=";
            for(int ch=0;ch<3;++ch){
                const double hdr=T*background[ch]+sc[ch];
                const int expected=int(std::lround(255.*4*hdr/(1+4*hdr)));
                const int actual=pixels[offset+ch];
                std::cout<<actual<<"/"<<expected<<" ";
                if(std::abs(actual-expected)>5)ok=false;
            }
            std::cout<<"\n";
        }
        const auto path=dir/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(c)+".ppm");
        std::ofstream file(path,std::ios::binary);
        file<<"P6\n"<<w<<" "<<h<<"\n255\n";
        for(std::size_t n=0;n<pixels.size();n+=4)
            file.write(reinterpret_cast<const char*>(pixels.data()+n),3);
        file.close();if(!file)return false;
    }
    const auto bottom=(std::uint64_t(3*h/4)*w+w/2)*4;
    if(int(frames[1][bottom+2])<=int(frames[0][bottom+2])+10)ok=false;
    if(frames[2]==frames[3])ok=false;
    // Verify the exact user-facing showcase with both providers enabled.
    EntityHandle movable{};
    if(!showcase::Create(scene,movable))return false;
    lighting=scene.LightingV1();
    lighting.sun.directional.illuminanceLux=9.f;
    lighting.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(lighting)||!scene.SetAtmosphereV1(atmosphere)||
       !scene.SetSunAnglesV1(.35f,.67f))return false;
    cloud.densityId=std::string(kCloudLobedV1);
    cloud.densityParameters={12,5,8,.9f,.22f,1.f};
    cloud.lightingId=std::string(kCloudSunLightV1);
    cloud.lightingParameters={.95f,.45f};
    cloud.placement.originMeters={-3,9,-28};
    camera.position={0,3,12};camera.pitch=.08f;
    renderer.SetView(camera.View());
    for(int c=0;c<2;++c){
        fog.enabled=cellular||detailed||c!=0;
        if(cellular) {
            cloud.densityId=std::string(c?kCloudCellularV1:kCloudDetailedV1);
            cloud.densityParameters={12,5,8,.9f,.22f,1.f,1.f};
            cloud.lightingId=std::string(c?kCloudBroadLightV1:kCloudSunLightV1);
            cloud.lightingParameters={.95f,.45f};
            if(c){cloud.densityParameters.push_back(1.f);cloud.lightingParameters.push_back(.4f);}
        } else if(detailed && c==1) {
            cloud.densityId=std::string(kCloudDetailedV1);
            cloud.densityParameters.push_back(1.f);
        }
        weather.fogLayers={fog};weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return false;
        for(int f=0;f<4;++f)if(!renderer.Render(scene)){
            std::cerr<<"Sky fog showcase: "<<renderer.LastError()<<"\n";return false;
        }
        std::vector<std::uint8_t> pixels;
        if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=std::uint64_t(w)*h*4)return false;
        const auto path=dir/(std::string(vk?"vulkan_":"d3d12_")+(c?"showcase_fog.ppm":"showcase_before.ppm"));
        std::ofstream file(path,std::ios::binary);
        file<<"P6\n"<<w<<" "<<h<<"\n255\n";
        for(std::size_t n=0;n<pixels.size();n+=4)file.write(reinterpret_cast<const char*>(pixels.data()+n),3);
        file.close();if(!file)return false;
    }
    return ok;
}

// VQ005: same camera, light, fog and volume dimensions for morphology A/B.
// Capture actual GPU frames, then measure warmed full-frame timestamp samples
// with verification readback disabled. Never substitute CPU time for GPU time.
static bool CaptureCumulusBenchmark(HWND hwnd,black::rhi::Api api,bool vk,bool optimize=false,bool cache=false) {
    using namespace black;
    using namespace black::horizon;
    Scene scene;
    EntityHandle movable{};
    if(!showcase::Create(scene,movable))return false;
    auto registry=MakeBuiltinWeatherRegistryV1();
    auto atmosphere=scene.AtmosphereV1();atmosphere.enabled=true;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.22f,.25f,.30f};
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(light)||
       !scene.SetSunAnglesV1(.35f,.67f))return false;
    FogLayerV1 fog{};
    fog.id="horizon_height_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.012f,.10f,0.f,0.f,4000.f};
    CloudLayerV1 cloud{};
    cloud.id="cumulus_visual";cloud.enabled=true;
    cloud.densityParameters={12,8,8,.95f,.24f,1.f,.7f,1.f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.99f,.15f,.5f};
    cloud.placement.originMeters={-3,12,-28};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr std::uint32_t w=960,h=540;
    if(!renderer.Initialize(hwnd,w,h,api)){
        std::cerr<<renderer.LastError()<<"\n";return false;
    }
    Camera camera;camera.position={0,3,12};camera.pitch=.08f;
    renderer.SetView(camera.View());
    renderer.SetProjection(math::PerspectiveFovRH(1.0471975512f,float(w)/h,.1f,200.f));
    const auto dir=std::filesystem::path("Testing")/(cache?"DensityCacheCaptures":optimize?"SolarQualityCaptures":"CumulusShowcase");
    std::error_code ec;std::filesystem::create_directories(dir,ec);if(ec)return false;
    const std::string tag=vk?"vulkan":"d3d12";
    const auto setShape=[&](bool cumulus){
        renderer.SetWeatherFastSolarV1(cache||(optimize&&cumulus));
        renderer.SetWeatherDensityCacheV1(cache&&cumulus);
        cloud.densityId=std::string((optimize||cumulus)?kCloudCumulusV1:kCloudCellularV1);
        weather.cloudLayers={cloud};return scene.SetWeatherV1(weather,registry);
    };
    std::vector<std::uint8_t> prior;
    for(int c=0;c<2;++c){
        if(!setShape(c!=0))return false;
        for(int i=0;i<4;++i)if(!renderer.Render(scene)){
            std::cerr<<renderer.LastError()<<"\n";return false;
        }
        std::vector<std::uint8_t> bytes;
        if(!renderer.LastVerificationFramePixels(bytes)||bytes.size()!=std::uint64_t(w)*h*4)
            return false;
        if(c==0)prior=bytes;
        else {
            std::size_t changed=0;
            for(std::size_t i=0;i<bytes.size();i+=4)
                if(std::abs(int(bytes[i])-int(prior[i]))>3||
                   std::abs(int(bytes[i+1])-int(prior[i+1]))>3||
                   std::abs(int(bytes[i+2])-int(prior[i+2]))>3)++changed;
            if(optimize) {
                std::uint64_t sum=0;int maxDelta=0;
                for(std::size_t i=0;i<bytes.size();i+=4)for(int ch=0;ch<3;++ch){
                    const int delta=std::abs(int(bytes[i+ch])-int(prior[i+ch]));
                    sum+=delta;maxDelta=(std::max)(maxDelta,delta);
                }
                const double mae=double(sum)/(w*h*3);
                std::cout<<"VQ006 QUALITY max="<<maxDelta<<" MAE="<<mae
                         <<" pixels_gt3="<<changed<<"\n";
                if(maxDelta>5||mae>.25||changed>w*h/100)return false;
            } else {
                std::cout<<"VQ005 morphology changed pixels="<<changed<<"\n";
                if(changed<500)return false;
            }
        }
        std::ofstream file(dir/(tag+(optimize?(c?"_fast.ppm":"_reference.ppm"):(c?"_cumulus.ppm":"_cellular.ppm"))),std::ios::binary);
        file<<"P6\n"<<w<<" "<<h<<"\n255\n";
        for(std::size_t i=0;i<bytes.size();i+=4)
            file.write(reinterpret_cast<const char*>(bytes.data()+i),3);
        file.close();if(!file)return false;
    }
    renderer.SetVerificationReadbackEnabled(false);
    const auto adapter=renderer.Diagnostics().adapterName;
    std::cout<<"VQ006 adapter="<<std::string(adapter.begin(),adapter.end())<<"\n";
    for(const auto size: {std::array<std::uint32_t,2>{1920,1080},
                          std::array<std::uint32_t,2>{3200,1859}}){
        if(!renderer.Resize(size[0],size[1])){
            std::cerr<<"Benchmark resize: "<<renderer.LastError()<<"\n";return false;
        }
        renderer.SetProjection(math::PerspectiveFovRH(
            1.0471975512f,float(size[0])/size[1],.1f,200.f));
        for(int run=0;run<(optimize?4:2);++run){
            const int c=run==2?1:run==3?0:run; // A B B A
            if(!setShape(c!=0))return false;
            for(int i=0;i<8;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples,weatherSamples;
            const auto firstSerial=renderer.Diagnostics().lastSubmittedSerial;
            std::uint64_t lastFrame=firstSerial,lastWeather=firstSerial;
            for(int i=0;i<28;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(std::uint32_t j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(!r.durationNanoseconds)continue;
                    if(r.scope==rhi::GpuTimestampScope::Frame&&r.submissionSerial>lastFrame){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);
                        lastFrame=r.submissionSerial;
                    }
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>lastWeather){
                        weatherSamples.push_back(double(r.durationNanoseconds)/1.e6);
                        lastWeather=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::sort(weatherSamples.begin(),weatherSamples.end());
            std::cout<<"VQ006 TIMING "<<tag<<" "<<size[0]<<"x"<<size[1]
                     <<" "<<(cache?(c?"cached12":"procedural12"):optimize?(c?"fast12":"reference24"):(c?"cumulus":"cellular"))
                     <<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())
                std::cout<<" median_ms="<<samples[samples.size()/2]
                         <<" min_ms="<<samples.front()<<" max_ms="<<samples.back();
            else std::cout<<" GPU timestamps unavailable";
            std::cout<<" weather_samples="<<weatherSamples.size();
            if(!weatherSamples.empty())
                std::cout<<" weather_median_ms="<<weatherSamples[weatherSamples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&
               (samples.size()<8||weatherSamples.size()<8))return false;
        }
    }
    return true;
}

// VQ008: cache reuse, invalidation and native replacement.
static bool VerifyDensityCacheLifecycle(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 cloud{};
    cloud.id="cache_lifecycle";cloud.enabled=true;
    cloud.densityId=std::string(kCloudCumulusV1);
    cloud.densityParameters={7,4,5,.9f,.38f,1.f,1.f,1.f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={-2,0,-15};
    cloud.placement.windMetersPerSecond={2,0,0};
    const auto original=cloud;
    WeatherEnvironmentV1 weather{};
    auto light=scene.LightingV1();
    light.environment.ambientRadiance={.06f,.08f,.12f};
    light.sun.directional.directionToLight={-.6f,.8f,0};
    light.sun.directional.illuminanceLux=9.f;
    if(!scene.SetLightingV1(light))return false;
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    if(!renderer.Initialize(hwnd,480,320,api))return false;
    renderer.SetWeatherDensityCacheV1(true);
    renderer.SetWeatherFastSolarV1(true);
    Camera camera;camera.position={0,0,3};
    renderer.SetView(camera.View());
    renderer.SetProjection(math::PerspectiveFovRH(1.0471975512f,1.5f,.1f,100.f));
    const auto author=[&](){weather.cloudLayers={cloud};return scene.SetWeatherV1(weather,registry);};
    const auto render=[&](const char* label,std::uint64_t count,bool active,int frames=4){
        for(int i=0;i<frames;++i)if(!renderer.Render(scene)){
            std::cerr<<label<<": "<<renderer.LastError()<<"\n";return false;
        }
        const auto d=renderer.Diagnostics();
        std::cout<<"VQ008 "<<label<<" builds="<<d.weatherCacheBuildCount
                 <<" active="<<d.weatherCacheActive
                 <<" bake_ms="<<double(d.weatherCacheLastBakeNs)/1.e6
                 <<" upload_submit_ms="<<double(d.weatherCacheLastUploadSubmitNs)/1.e6<<"\n";
        return d.weatherCacheBuildCount==count&&d.weatherCacheActive==active;
    };
    std::vector<std::uint8_t> first,edited,rewind;
    if(!author()||!render("cold",1,true)||!renderer.LastVerificationFramePixels(first)
       ||first.size()!=480u*320u*4u)return false;
    if(!renderer.SetWeatherTimeSecondsV1(1.5f)||!render("time",1,true))return false;
    cloud.densityParameters[0]=8.f;cloud.densityParameters[3]=.8f;
    cloud.placement.originMeters[0]=-1.f;
    cloud.lightingParameters[0]=.8f;
    if(!author()||!render("nonkey",1,true))return false;
    if(!renderer.Resize(600,400)||!render("resize",1,true))return false;
    if(!renderer.Resize(480,320))return false;
    cloud=original;
    if(!renderer.SetWeatherTimeSecondsV1(0)||!author())return false;
    renderer.SetWeatherDensityCacheV1(false);
    if(!render("disabled",1,false))return false;
    renderer.SetWeatherDensityCacheV1(true);
    if(!render("reenabled",1,true)||!renderer.LastVerificationFramePixels(rewind)||rewind!=first)return false;
    renderer.SetVerificationReadbackEnabled(false);
    cloud.densityParameters[5]=.5f;
    if(!author()||!render("blend",2,true,1))return false;
    cloud.densityParameters[6]=.25f;
    if(!author()||!render("detail",3,true,1))return false;
    cloud.densityParameters[7]=.2f;
    if(!author()||!render("cellular",4,true,1))return false;
    renderer.SetVerificationReadbackEnabled(true);
    if(!render("edited",4,true)||!renderer.LastVerificationFramePixels(edited)||edited==first)return false;
    cloud=original;
    if(!author()||!render("restored",5,true)||!renderer.LastVerificationFramePixels(rewind)||rewind!=first)return false;
    return true;
}

// VQ009: latest-key publication, procedural fallback and deterministic parity.
static bool VerifyAsyncDensityCache(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 cloud{};
    cloud.id="async_cache";cloud.enabled=true;
    cloud.densityId=std::string(kCloudCumulusV1);
    cloud.densityParameters={7,4,5,.9f,.38f,1.f,1.f,1.f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={-2,0,-15};
    WeatherEnvironmentV1 weather{};
    auto light=scene.LightingV1();
    light.environment.ambientRadiance={.06f,.08f,.12f};
    light.sun.directional.directionToLight={-.6f,.8f,0};
    light.sun.directional.illuminanceLux=9.f;
    if(!scene.SetLightingV1(light))return false;
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(false);
    if(!renderer.Initialize(hwnd,480,320,api))return false;
    renderer.SetWeatherDensityCacheV1(true);
    renderer.SetWeatherAsyncDensityCacheV1(true);
    renderer.SetWeatherFastSolarV1(true);
    Camera camera;camera.position={0,0,3};
    renderer.SetView(camera.View());
    renderer.SetProjection(math::PerspectiveFovRH(1.0471975512f,1.5f,.1f,100.f));
    const auto author=[&](){weather.cloudLayers={cloud};return scene.SetWeatherV1(weather,registry);};
    const auto render=[&](){
        if(renderer.Render(scene))return true;
        std::cerr<<renderer.LastError()<<"\n";return false;
    };
    if(!author()||!render())return false;
    auto d=renderer.Diagnostics();
    if(d.weatherCacheActive||!d.weatherCacheBakePending||d.weatherCacheBuildCount!=0)return false;
    // The first requested key is superseded before it can be published.
    cloud.densityParameters[5]=.5f;cloud.densityParameters[6]=.25f;
    if(!author()||!render())return false;
    d=renderer.Diagnostics();
    if(d.weatherCacheActive||d.weatherCacheBuildCount!=0)return false;
    const auto awaitCache=[&](std::uint64_t count){
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
        do {
            if(!render())return false;
            const auto state=renderer.Diagnostics();
            if(state.weatherCacheActive)
                return state.weatherCacheBuildCount==count&&!state.weatherCacheBakePending;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        } while(std::chrono::steady_clock::now()<deadline);
        return false;
    };
    if(!awaitCache(1))return false;
    d=renderer.Diagnostics();
    if(d.weatherCacheBakeDiscardCount!=1)return false;
    std::cout<<"VQ009 superseded=1 builds=1 bake_ms="
             <<double(d.weatherCacheLastBakeNs)/1.e6<<" upload_submit_ms="
             <<double(d.weatherCacheLastUploadSubmitNs)/1.e6<<"\n";
    // A new key must disable the existing atlas for the very first frame.
    cloud.densityParameters[7]=.2f;
    if(!author()||!render())return false;
    d=renderer.Diagnostics();
    if(d.weatherCacheActive||!d.weatherCacheBakePending||d.weatherCacheBuildCount!=1)return false;
    if(!awaitCache(2))return false;
    renderer.SetVerificationReadbackEnabled(true);
    std::vector<std::uint8_t> asyncPixels,syncPixels;
    for(int i=0;i<4;++i)if(!render())return false;
    if(!renderer.LastVerificationFramePixels(asyncPixels)||asyncPixels.size()!=480u*320u*4u)return false;
    // Force a synchronous rebuild of another key, then the target key.
    renderer.SetWeatherAsyncDensityCacheV1(false);
    cloud.densityParameters[7]=.8f;
    if(!author()||!render())return false;
    cloud.densityParameters[7]=.2f;
    if(!author())return false;
    for(int i=0;i<4;++i)if(!render())return false;
    if(!renderer.LastVerificationFramePixels(syncPixels)||asyncPixels!=syncPixels)return false;
    d=renderer.Diagnostics();
    if(d.weatherCacheBuildCount!=4||!d.weatherCacheActive)return false;
    std::cout<<"VQ009 async/sync exact image parity PASS\n";
    // Destroy with a job outstanding; worker owns no renderer/device pointers.
    renderer.SetWeatherAsyncDensityCacheV1(true);
    cloud.densityParameters[7]=.4f;
    if(!author()||!render())return false;
    return renderer.Diagnostics().weatherCacheBakePending&&!renderer.Diagnostics().weatherCacheActive;
}

// VQ010: measure cache-miss latency after shader warmup, then inspect
// same-camera native procedural/cached images at cloud entry and interior.
static bool VerifyCacheLatencyAndInterior(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    using Clock=std::chrono::steady_clock;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 cloud{};
    cloud.id="cache_latency";cloud.enabled=true;
    cloud.densityId=std::string(kCloudCumulusV1);
    cloud.densityParameters={7,4,5,.9f,.38f,1.f,1.f,1.f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={-2,0,-15};
    WeatherEnvironmentV1 weather{};
    auto light=scene.LightingV1();
    light.environment.ambientRadiance={.06f,.08f,.12f};
    light.sun.directional.directionToLight={-.6f,.8f,0};
    light.sun.directional.illuminanceLux=9.f;
    if(!scene.SetLightingV1(light))return false;
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(false);
    constexpr unsigned w=480,h=320;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherDensityCacheV1(true);
    renderer.SetWeatherFastSolarV1(true);
    Camera camera;camera.position={0,0,3};
    renderer.SetView(camera.View());
    renderer.SetProjection(math::PerspectiveFovRH(1.0471975512f,float(w)/h,.1f,100.f));
    const auto author=[&](){weather.cloudLayers={cloud};return scene.SetWeatherV1(weather,registry);};
    const auto render=[&](){
        if(renderer.Render(scene))return true;
        std::cerr<<renderer.LastError()<<"\n";return false;
    };
    const auto warm=[&](){for(int i=0;i<4;++i)if(!render())return false;return true;};
    if(!author()||!warm())return false;
    const auto adapter=renderer.Diagnostics().adapterName;
    std::cout<<"VQ010 adapter="<<std::string(adapter.begin(),adapter.end())<<"\n";
    std::vector<double> syncResolve,asyncResolve,syncFrame,asyncFrame;
    for(int run=0;run<4;++run){
        // A B B A ordering, each run starts from the same warmed baseline.
        const bool async=run==1||run==2;
        renderer.SetWeatherAsyncDensityCacheV1(false);
        cloud.densityParameters[6]=1.f;
        if(!author()||!warm())return false;
        renderer.SetWeatherAsyncDensityCacheV1(async);
        cloud.densityParameters[6]=.25f;
        if(!author())return false;
        const auto begin=Clock::now();
        if(!render())return false;
        const double frameMs=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
        auto d=renderer.Diagnostics();
        const double resolveMs=double(d.weatherCacheResolveNs)/1.e6;
        std::cout<<"VQ010 MISS "<<(async?"async":"sync")<<" run="<<run
                 <<" resolve_ms="<<resolveMs<<" render_ms="<<frameMs
                 <<" active="<<d.weatherCacheActive<<" pending="<<d.weatherCacheBakePending<<"\n";
        if(async) {
            if(d.weatherCacheActive||!d.weatherCacheBakePending)return false;
            asyncResolve.push_back(resolveMs);asyncFrame.push_back(frameMs);
            const auto deadline=Clock::now()+std::chrono::seconds(15);
            do{
                if(!render())return false;
                d=renderer.Diagnostics();
                if(d.weatherCacheActive)break;
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }while(Clock::now()<deadline);
            if(!d.weatherCacheActive||d.weatherCacheBakePending)return false;
            std::cout<<"VQ010 PUBLISH resolve_ms="<<double(d.weatherCacheResolveNs)/1.e6
                     <<" elapsed_ms="<<std::chrono::duration<double,std::milli>(Clock::now()-begin).count()<<"\n";
        }else{
            if(!d.weatherCacheActive||d.weatherCacheBakePending)return false;
            syncResolve.push_back(resolveMs);syncFrame.push_back(frameMs);
        }
    }
    const auto mean=[](const std::vector<double>& v){return (v[0]+v[1])*.5;};
    std::cout<<"VQ010 mean resolve sync/async="<<mean(syncResolve)<<"/"<<mean(asyncResolve)
             <<" render sync/async="<<mean(syncFrame)<<"/"<<mean(asyncFrame)<<"\n";
    renderer.SetWeatherAsyncDensityCacheV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    cloud.densityParameters[6]=1.f;
    cloud.densityParameters[4]=.95f;
    if(!author())return false;
    // Outside, near entry, and inside normalized cloud volume.
    // Record every case even when a quality threshold is breached.
    bool qualityPassed=true;
    for(float z:{3.f,-9.9f,-15.f}){
        camera.position={-2,0,z};renderer.SetView(camera.View());
        std::vector<std::uint8_t> reference,cached;
        renderer.SetWeatherDensityCacheV1(false);
        if(!warm()||!renderer.LastVerificationFramePixels(reference))return false;
        renderer.SetWeatherDensityCacheV1(true);
        if(!warm()||!renderer.LastVerificationFramePixels(cached))return false;
        if(reference.size()!=w*h*4u||cached.size()!=reference.size())return false;
        std::uint64_t sum=0;int maxDelta=0;std::size_t changed=0;
        for(std::size_t i=0;i<cached.size();i+=4){
            int pixelMax=0;
            for(int ch=0;ch<3;++ch){
                const int delta=std::abs(int(reference[i+ch])-int(cached[i+ch]));
                sum+=delta;pixelMax=(std::max)(pixelMax,delta);
            }
            maxDelta=(std::max)(maxDelta,pixelMax);
            if(pixelMax>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"VQ010 QUALITY z="<<z<<" max="<<maxDelta<<" mae="<<mae
                 <<" pixels_gt3="<<changed<<"\n";
        if(maxDelta>16||mae>1.0||changed>w*h/20)qualityPassed=false;
    }
    return qualityPassed;
}

// VQ013: dense cloud, with/without joint fog, fixed reference vs bounded early out.
static bool VerifyAdaptiveMarch(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 cloud{};
    cloud.id="adaptive_cloud";cloud.enabled=true;
    cloud.densityId=std::string(kCloudCumulusV1);
    cloud.densityParameters={70,40,50,.9f,.95f,1.f,1.f,1.f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,0,-150};
    FogLayerV1 fog{};
    fog.id="adaptive_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.012f,.10f,0.f,0.f,4000.f};
    WeatherEnvironmentV1 weather{};
    weather.cloudLayers={cloud};
    auto light=scene.LightingV1();
    light.environment.ambientRadiance={.06f,.08f,.12f};
    light.sun.directional.directionToLight={-.6f,.8f,0};
    light.sun.directional.illuminanceLux=9.f;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    atmosphere.worldGroundY=-100.f;
    if(!scene.SetLightingV1(light)||!scene.SetAtmosphereV1(atmosphere))return false;
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=480,h=320;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherDensityCacheV1(true);
    renderer.SetWeatherAsyncDensityCacheV1(false);
    renderer.SetWeatherFastSolarV1(true);
    Camera camera;
    renderer.SetProjection(math::PerspectiveFovRH(1.0471975512f,float(w)/h,.1f,400.f));
    const auto render=[&](){
        if(renderer.Render(scene))return true;
        std::cerr<<renderer.LastError()<<"\n";return false;
    };
    const auto warm=[&](){for(int i=0;i<4;++i)if(!render())return false;return true;};
    bool passed=true;
    for(bool joint:{false,true}){
        weather.fogLayers.clear();
        if(joint)weather.fogLayers={fog};
        if(!scene.SetWeatherV1(weather,registry))return false;
        for(float z:{3.f,-99.f,-150.f}){
            camera.position={0,0,z};renderer.SetView(camera.View());
            std::vector<std::uint8_t> reference,optimized;
            renderer.SetWeatherAdaptiveMarchV1(false);
            if(!warm()||!renderer.LastVerificationFramePixels(reference))return false;
            renderer.SetWeatherAdaptiveMarchV1(true);
            if(!warm()||!renderer.LastVerificationFramePixels(optimized))return false;
            if(reference.size()!=w*h*4u||optimized.size()!=reference.size())return false;
            std::uint64_t sum=0;int maxDelta=0;
            for(std::size_t i=0;i<reference.size();i+=4)for(int ch=0;ch<3;++ch){
                int delta=std::abs(int(reference[i+ch])-int(optimized[i+ch]));
                sum+=delta;maxDelta=(std::max)(maxDelta,delta);
            }
            const double mae=double(sum)/(w*h*3u);
            std::cout<<"VQ013 QUALITY joint="<<joint<<" z="<<z<<" max="<<maxDelta<<" mae="<<mae<<"\n";
            if(maxDelta>2||mae>.1)passed=false;
        }
    }
    // Same dense joint scene, interior camera, warmed GPU timestamps.
    renderer.SetVerificationReadbackEnabled(false);
    if(!renderer.Resize(1920,1080))return false;
    renderer.SetProjection(math::PerspectiveFovRH(1.0471975512f,1920.f/1080.f,.1f,400.f));
    for(int run=0;run<4;++run){
        const bool adaptive=run==1||run==2;
        renderer.SetWeatherAdaptiveMarchV1(adaptive);
        for(int i=0;i<8;++i)if(!render())return false;
        std::vector<double> samples;
        std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
        for(int i=0;i<28;++i){
            if(!render())return false;
            const auto d=renderer.Diagnostics();
            for(unsigned j=0;j<d.gpuTimestampCount;++j){
                const auto& r=d.gpuTimestampResults[j];
                if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                    samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                }
            }
        }
        std::sort(samples.begin(),samples.end());
        std::cout<<"VQ013 TIMING adaptive="<<adaptive<<" run="<<run<<" samples="<<samples.size();
        if(!samples.empty())std::cout<<" weather_median_ms="<<samples[samples.size()/2];
        std::cout<<"\n";
        if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<8)return false;
    }
    return passed;
}

static bool VerifyEmptySkip(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 cloud{};
    cloud.id="adaptive_cloud";cloud.enabled=true;
    cloud.densityId=std::string(kCloudCumulusV1);
    cloud.densityParameters={70,40,50,.9f,.95f,1.f,1.f,1.f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,0,-150};
    FogLayerV1 fog{};
    fog.id="adaptive_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.012f,.10f,0.f,0.f,4000.f};
    WeatherEnvironmentV1 weather{};
    weather.cloudLayers={cloud};
    auto light=scene.LightingV1();
    light.environment.ambientRadiance={.06f,.08f,.12f};
    light.sun.directional.directionToLight={-.6f,.8f,0};
    light.sun.directional.illuminanceLux=9.f;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    atmosphere.worldGroundY=-100.f;
    if(!scene.SetLightingV1(light)||!scene.SetAtmosphereV1(atmosphere))return false;
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=480,h=320;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherDensityCacheV1(true);
    renderer.SetWeatherAsyncDensityCacheV1(false);
    renderer.SetWeatherFastSolarV1(true);
    Camera camera;
    renderer.SetProjection(math::PerspectiveFovRH(1.0471975512f,float(w)/h,.1f,400.f));
    const auto render=[&](){
        if(renderer.Render(scene))return true;
        std::cerr<<renderer.LastError()<<"\n";return false;
    };
    const auto warm=[&](){for(int i=0;i<4;++i)if(!render())return false;return true;};
    bool passed=true;
    for(bool joint:{false,true}){
        weather.fogLayers.clear();
        if(joint)weather.fogLayers={fog};
        if(!scene.SetWeatherV1(weather,registry))return false;
        for(float z:{3.f,-99.f,-150.f}){
            camera.position={0,0,z};renderer.SetView(camera.View());
            std::vector<std::uint8_t> reference,optimized;
            renderer.SetWeatherEmptySpaceSkipV1(false);
            if(!warm()||!renderer.LastVerificationFramePixels(reference))return false;
            renderer.SetWeatherEmptySpaceSkipV1(true);
            if(!warm()||!renderer.LastVerificationFramePixels(optimized))return false;
            if(reference.size()!=w*h*4u||optimized.size()!=reference.size())return false;
            std::uint64_t sum=0;int maxDelta=0;
            for(std::size_t i=0;i<reference.size();i+=4)for(int ch=0;ch<3;++ch){
                int delta=std::abs(int(reference[i+ch])-int(optimized[i+ch]));
                sum+=delta;maxDelta=(std::max)(maxDelta,delta);
            }
            const double mae=double(sum)/(w*h*3u);
            std::cout<<"VQ014 QUALITY joint="<<joint<<" z="<<z<<" max="<<maxDelta<<" mae="<<mae<<"\n";
            if(maxDelta>1||mae>.01)passed=false;
        }
    }
    // Same dense joint scene, interior camera, warmed GPU timestamps.
    renderer.SetVerificationReadbackEnabled(false);
    if(!renderer.Resize(1920,1080))return false;
    renderer.SetProjection(math::PerspectiveFovRH(1.0471975512f,1920.f/1080.f,.1f,400.f));
    camera.position={0,0,3};renderer.SetView(camera.View());
    for(int run=0;run<4;++run){
        const bool adaptive=run==1||run==2;
        renderer.SetWeatherEmptySpaceSkipV1(adaptive);
        for(int i=0;i<8;++i)if(!render())return false;
        std::vector<double> samples;
        std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
        for(int i=0;i<28;++i){
            if(!render())return false;
            const auto d=renderer.Diagnostics();
            for(unsigned j=0;j<d.gpuTimestampCount;++j){
                const auto& r=d.gpuTimestampResults[j];
                if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                    samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                }
            }
        }
        std::sort(samples.begin(),samples.end());
        std::cout<<"VQ014 TIMING adaptive="<<adaptive<<" run="<<run<<" samples="<<samples.size();
        if(!samples.empty())std::cout<<" weather_median_ms="<<samples[samples.size()/2];
        std::cout<<"\n";
        if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<8)return false;
    }
    return passed;
}

// VQ015: actual native shell pass against double precision CPU geometry/density.
static bool VerifyPlanetaryCloud(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 cloud{};
    cloud.id="planetary_oracle";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    PlanetaryCloudSettingsV1 settings{};
    settings.extinctionPerMeter=.0005;
    const float R=float(settings.planetRadiusMeters);
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudConstantLightV1);
    cloud.lightingParameters={.6f,.7f,.8f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={100,0,0};
    WeatherEnvironmentV1 weather{};
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=240;
    constexpr float fov=1.0471975512f;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetProjection(math::PerspectiveFovRH(fov,float(w)/h,.1f,100000.f));
    Camera camera;
    bool passed=true;
    for(float altitude:{100.f,3000.f,7000.f}){
        for(float time:{0.f,20.f}){
            camera.position={0,altitude,0};renderer.SetView(camera.View());
            renderer.SetWeatherTimeSecondsV1(time);
            weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int frame=0;frame<4;++frame)if(!renderer.Render(scene)){
                std::cerr<<"Planetary render: "<<renderer.LastError()<<"\n";return false;
            }
            std::vector<std::uint8_t> pixels;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            int maxDelta=0;unsigned nontrivial=0;
            for(unsigned py:{h/4,h/2,3*h/4})for(unsigned px:{w/4,w/2,3*w/4}){
                const double x=(2.*(px+.5)/w-1)*std::tan(fov*.5)*double(w)/h;
                const double y=(1-2.*(py+.5)/h)*std::tan(fov*.5);
                const double len=std::hypot(x,y,1.);
                const std::array<double,3> dir{x/len,y/len,-1/len},p{0,double(R)+altitude,0};
                PlanetaryCloudIntervalsV1 segments{};
                if(!IntersectPlanetaryCloudV1(settings,p,dir,1.e6,segments))return false;
                double tau=0;
                for(unsigned k=0;k<segments.count;++k){
                    const auto seg=segments.segments[k];
                    const double ds=(seg.endMeters-seg.beginMeters)/64;
                    for(unsigned i=0;i<64;++i){
                        const double t=seg.beginMeters+(i+.5)*ds;
                        double rho=0;
                        if(!SamplePlanetaryCloudV1(settings,{p[0]+dir[0]*t,p[1]+dir[1]*t,p[2]+dir[2]*t},
                             {100.*time,0,0},rho))return false;
                        tau+=rho*settings.extinctionPerMeter*ds;
                    }
                }
                const double T=std::exp(-tau);
                if(T<.99)++nontrivial;
                const double bg[]={.025,.035,.055};
                const auto off=(py*w+px)*4u;
                for(int ch=0;ch<3;++ch){
                    const double hdr=T*bg[ch]+(1-T)*cloud.lightingParameters[ch];
                    const int expected=int(std::lround(255*4*hdr/(1+4*hdr)));
                    maxDelta=(std::max)(maxDelta,std::abs(int(pixels[off+ch])-expected));
                }
            }
            std::cout<<"VQ015 altitude="<<altitude<<" time="<<time<<" max="<<maxDelta<<" cloudy_probes="<<nontrivial<<"\n";
            if(maxDelta>3||nontrivial==0)passed=false;
        }
    }
    return passed;
}

static bool VerifyPlanetaryLighting(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    CloudLayerV1 cloud{};
    cloud.id="planetary_oracle";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    PlanetaryCloudSettingsV1 settings{};
    settings.extinctionPerMeter=.0005;
    const float R=float(settings.planetRadiusMeters);
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={100,0,0};
    WeatherEnvironmentV1 weather{};
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=160,h=120;
    constexpr float fov=1.0471975512f;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetProjection(math::PerspectiveFovRH(fov,float(w)/h,.1f,100000.f));
    Camera camera;
    bool passed=true;
    for(float altitude:{100.f,3000.f,7000.f}){
        for(float time:{0.f,20.f}){
            auto light=scene.LightingV1();
            light.environment.ambientRadiance={.06f,.08f,.12f};
            light.sun.enabled=true;light.sun.directional.color={1,1,1};
            light.sun.directional.illuminanceLux=9;
            light.sun.directional.directionToLight={.6f,time==0?.8f:-.8f,0};
            if(!scene.SetLightingV1(light))return false;
            camera.position={0,altitude,0};renderer.SetView(camera.View());
            renderer.SetWeatherTimeSecondsV1(time);
            weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int frame=0;frame<4;++frame)if(!renderer.Render(scene)){
                std::cerr<<"Planetary render: "<<renderer.LastError()<<"\n";return false;
            }
            std::vector<std::uint8_t> pixels;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            int maxDelta=0;unsigned nontrivial=0;
            for(unsigned py:{h/4,h/2,3*h/4})for(unsigned px:{w/4,w/2,3*w/4}){
                const double x=(2.*(px+.5)/w-1)*std::tan(fov*.5)*double(w)/h;
                const double y=(1-2.*(py+.5)/h)*std::tan(fov*.5);
                const double len=std::hypot(x,y,1.);
                const std::array<double,3> dir{x/len,y/len,-1/len},p{0,double(R)+altitude,0};
                PlanetaryCloudIntervalsV1 segments{};
                if(!IntersectPlanetaryCloudV1(settings,p,dir,1.e6,segments))return false;
                double tau=0;std::array<double,3> scatter{};
                for(unsigned k=0;k<segments.count;++k){
                    const auto seg=segments.segments[k];
                    const double ds=(seg.endMeters-seg.beginMeters)/64;
                    for(unsigned i=0;i<64;++i){
                        const double t=seg.beginMeters+(i+.5)*ds;
                        double rho=0;
                        if(!SamplePlanetaryCloudV1(settings,{p[0]+dir[0]*t,p[1]+dir[1]*t,p[2]+dir[2]*t},
                             {100.*time,0,0},rho))return false;
                        const double tc=rho*settings.extinctionPerMeter*ds;
                        if(tc>0){
                            const std::array<double,3> pos{p[0]+dir[0]*t,p[1]+dir[1]*t,p[2]+dir[2]*t};
                            const double sy=time==0?.8:-.8;
                            const std::array<double,3> sun{.6,sy,0};
                            const double dot=pos[0]*sun[0]+pos[1]*sun[1];
                            const double radial=std::hypot(pos[0],pos[1],pos[2]);
                            const double groundC=(radial-R)*(radial+R);
                            double solar=1;
                            if(dot<0&&dot*dot>groundC)solar=0;
                            else{
                                PlanetaryCloudIntervalsV1 solarIntervals{};
                                if(!IntersectPlanetaryCloudV1(settings,pos,sun,1.e9,solarIntervals))return false;
                                double solarTau=0;
                                for(unsigned j=0;j<solarIntervals.count;++j){
                                    const auto s=solarIntervals.segments[j];
                                    const double step=(s.endMeters-s.beginMeters)/12;
                                    for(unsigned n=0;n<12;++n){
                                        const double u=s.beginMeters+(n+.5)*step;
                                        double sr=0;
                                        if(!SamplePlanetaryCloudV1(settings,{pos[0]+sun[0]*u,pos[1]+sun[1]*u,pos[2]+sun[2]*u},
                                             {100.*time,0,0},sr))return false;
                                        solarTau+=sr*settings.extinctionPerMeter*step;
                                    }
                                }
                                solar=std::exp(-solarTau);
                            }
                            CloudLightingQueryV1 query{};
                            query.density=float(rho);
                            query.sunDirectionToLight={.6f,float(sy),0};
                            query.viewRayDirection={float(dir[0]),float(dir[1]),float(dir[2])};
                            query.sunTransmittance=float(solar);
                            query.skyRadiance={.06f,.08f,.12f};
                            query.sunRadiance={9.f,9.f,9.f};
                            Float3 source{};
                            if(!registry.FindLighting(cloud.lightingId)->Evaluate(query,cloud.lightingParameters,source))return false;
                            const double weight=std::exp(-tau)*(-std::expm1(-tc));
                            for(int ch=0;ch<3;++ch)scatter[ch]+=weight*source[ch];
                        }
                        tau+=tc;
                    }
                }
                const double T=std::exp(-tau);
                if(T<.99)++nontrivial;
                const double bg[]={.025,.035,.055};
                const auto off=(py*w+px)*4u;
                for(int ch=0;ch<3;++ch){
                    const double hdr=T*bg[ch]+scatter[ch];
                    const int expected=int(std::lround(255*4*hdr/(1+4*hdr)));
                    maxDelta=(std::max)(maxDelta,std::abs(int(pixels[off+ch])-expected));
                }
            }
            std::cout<<"VQ015 LIGHT altitude="<<altitude<<" time="<<time<<" max="<<maxDelta<<" cloudy_probes="<<nontrivial<<"\n";
            if(maxDelta>3||nontrivial==0)passed=false;
        }
    }
    return passed;
}

// VQ015 integrated atmosphere, sky-lit height fog and self-shadowed planetary cloud.
static bool VerifyPlanetaryShowcase(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"PlanetaryShowcaseCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(float altitude:{100.f,3000.f,7000.f}){
        Camera camera;camera.position={0,altitude,12};
        camera.pitch=altitude>4500?-.25f:.16f;
        renderer.SetView(camera.View());
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            cloud.enabled=enabled;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(int(altitude))+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch)delta=(std::max)(delta,std::abs(int(cloudy[i+ch])-int(baseline[i+ch])));
            if(delta>3)++changed;
        }
        std::cout<<"VQ015 SHOWCASE altitude="<<altitude<<" changed="<<changed<<"/"<<w*h<<"\n";
        if(changed<w*h/100)passed=false;
    }
    return passed;
}

static bool VerifyFastPlanetary(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"PlanetaryFastCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(float altitude:{100.f,3000.f,7000.f}){
        Camera camera;camera.position={0,altitude,12};
        camera.pitch=altitude>4500?-.25f:.16f;
        renderer.SetView(camera.View());
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            renderer.SetWeatherFastPlanetaryV1(enabled);
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(int(altitude))+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"VQ016 QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(maxDelta>48||mae>4.0||changed>w*h/4)passed=false;
        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<4;++run){
            const bool fast=run==1||run==2;
            renderer.SetWeatherFastPlanetaryV1(fast);
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<12;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"VQ016 TIMING altitude="<<altitude<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

static bool VerifyAnalyticPlanetary(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(true);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=640,h=360;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherFastPlanetaryV1(true);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"PlanetaryAnalyticCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(float altitude:{100.f,3000.f,7000.f}){
        Camera camera;camera.position={0,altitude,12};
        camera.pitch=altitude>4500?-.25f:.16f;
        renderer.SetView(camera.View());
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            renderer.SetWeatherAnalyticPlanetarySolarV1(enabled);
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(int(altitude))+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"VQ017 QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(maxDelta>12||mae>.8||changed>w*h/50)passed=false;
        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<4;++run){
            const bool fast=run==1||run==2;
            renderer.SetWeatherAnalyticPlanetarySolarV1(fast);
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<12;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"VQ017 TIMING altitude="<<altitude<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

static bool VerifyExactPlanetary(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"PlanetaryExactCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(int scenario=0;scenario<6;++scenario){
        const float altitude=scenario<3?std::array<float,3>{100.f,3000.f,7000.f}[scenario]:3000.f;
        cloud.densityParameters[3]=scenario==3?.25f:scenario==4?1.f:.65f;
        light.sun.enabled=scenario!=5;
        if(!scene.SetLightingV1(light))return false;
        std::cout<<"VQ019 scenario="<<scenario<<" coverage="<<cloud.densityParameters[3]<<" sun="<<light.sun.enabled<<"\n";
        Camera camera;camera.position={0,altitude,12};
        camera.pitch=altitude>4500?-.25f:.16f;
        renderer.SetView(camera.View());
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            renderer.SetWeatherExactPlanetaryV1(enabled);
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(int(altitude))+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"VQ019 QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(maxDelta!=0)passed=false; // require identical displayed RGB
        if(baseline!=cloudy)passed=false; // including alpha

        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<4;++run){
            const bool fast=run==1||run==2;
            renderer.SetWeatherExactPlanetaryV1(fast);
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<12;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"VQ019 TIMING altitude="<<altitude<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

static bool VerifyLatticePlanetary(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"PlanetaryLatticeCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(int scenario=0;scenario<6;++scenario){
        const float altitude=scenario<3?std::array<float,3>{100.f,3000.f,7000.f}[scenario]:3000.f;
        cloud.densityParameters[3]=scenario==3?.25f:scenario==4?1.f:.65f;
        light.sun.enabled=scenario!=5;
        if(!scene.SetLightingV1(light))return false;
        std::cout<<"VQ020 scenario="<<scenario<<" coverage="<<cloud.densityParameters[3]<<" sun="<<light.sun.enabled<<"\n";
        Camera camera;camera.position={0,altitude,12};
        camera.pitch=altitude>4500?-.25f:.16f;
        renderer.SetView(camera.View());
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            renderer.SetWeatherPlanetaryLatticeCacheV1(enabled);
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(int(altitude))+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"VQ020 QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(maxDelta!=0)passed=false; // require identical displayed RGB
        if(baseline!=cloudy)passed=false; // including alpha

        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<4;++run){
            const bool fast=run==1||run==2;
            renderer.SetWeatherPlanetaryLatticeCacheV1(fast);
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<12;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"VQ020 TIMING altitude="<<altitude<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

static bool VerifyCornerHashPlanetary(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"PlanetaryCornerHashCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(int scenario=0;scenario<6;++scenario){
        const float altitude=scenario<3?std::array<float,3>{100.f,3000.f,7000.f}[scenario]:3000.f;
        cloud.densityParameters[3]=scenario==3?.25f:scenario==4?1.f:.65f;
        light.sun.enabled=scenario!=5;
        if(!scene.SetLightingV1(light))return false;
        std::cout<<"VQ022 scenario="<<scenario<<" coverage="<<cloud.densityParameters[3]<<" sun="<<light.sun.enabled<<"\n";
        Camera camera;camera.position={0,altitude,12};
        camera.pitch=altitude>4500?-.25f:.16f;
        renderer.SetView(camera.View());
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            renderer.SetWeatherPlanetaryCornerHashV1(enabled);
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(int(altitude))+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"VQ022 QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(maxDelta!=0)passed=false; // require identical displayed RGB
        if(baseline!=cloudy)passed=false; // including alpha

        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<4;++run){
            const bool fast=run==1||run==2;
            renderer.SetWeatherPlanetaryCornerHashV1(fast);
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<12;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"VQ022 TIMING altitude="<<altitude<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

static bool VerifySpecializedPlanetary(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"PlanetarySpecializedCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(int scenario=0;scenario<6;++scenario){
        const float altitude=scenario<3?std::array<float,3>{100.f,3000.f,7000.f}[scenario]:3000.f;
        cloud.densityParameters[3]=scenario==3?.25f:scenario==4?1.f:.65f;
        light.sun.enabled=scenario!=5;
        if(!scene.SetLightingV1(light))return false;
        std::cout<<"VQ024 scenario="<<scenario<<" coverage="<<cloud.densityParameters[3]<<" sun="<<light.sun.enabled<<"\n";
        Camera camera;camera.position={0,altitude,12};
        camera.pitch=altitude>4500?-.25f:.16f;
        renderer.SetView(camera.View());
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            if(!renderer.SetWeatherPlanetarySpecializationV1(enabled))return false;
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(int(altitude))+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"VQ024 QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(maxDelta!=0)passed=false; // require identical displayed RGB
        if(baseline!=cloudy)passed=false; // including alpha

        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<4;++run){
            const bool fast=run==1||run==2;
            if(!renderer.SetWeatherPlanetarySpecializationV1(fast))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<12;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"VQ024 TIMING altitude="<<altitude<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

static bool VerifyAboveCloudWork(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
    _putenv_s("BLACK_ENGINE_H36B_DEFER_UNIVERSAL","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"AboveCloudWorkCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(int scenario=0;scenario<6;++scenario){
        const float altitude=scenario==5?12000.f:7000.f;
        cloud.densityParameters[3]=scenario==3?.25f:scenario==4?1.f:.65f;
        light.sun.enabled=true;
        if(!scene.SetLightingV1(light))return false;
        std::cout<<"VQ026 scenario="<<scenario<<" coverage="<<cloud.densityParameters[3]<<" sun="<<light.sun.enabled<<"\n";
        Camera camera;camera.position={float(scenario)*120.f,altitude,12};
        camera.pitch=std::array<float,6>{.08f,-.025f,-.65f,-.25f,-.65f,-1.1f}[scenario];
        renderer.SetView(camera.View()); if(!renderer.SetWeatherTimeSecondsV1(float(scenario)*2.f))return false;
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            renderer.SetWeatherPlanetaryZeroWorkV1(enabled);
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(scenario)+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"VQ026 QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(maxDelta!=0)passed=false; // require identical displayed RGB
        if(baseline!=cloudy)passed=false; // including alpha

        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<4;++run){
            const bool fast=run==1||run==2;
            renderer.SetWeatherPlanetaryZeroWorkV1(fast);
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<10;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"VQ026 TIMING altitude="<<altitude<<" scenario="<<scenario<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

static bool VerifyMotionSolarHistory(HWND hwnd,black::rhi::Api api,bool vk,const std::string& resolution,bool diagnosis=false) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
    _putenv_s("BLACK_ENGINE_H36B_DEFER_UNIVERSAL","1");
    Renderer renderer;renderer.SetGpuHint("nvidia");
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    unsigned w=resolution=="1080p"?1920:resolution=="720p"?1280:320;
    unsigned h=resolution=="1080p"?1080:resolution=="720p"?720:180;
    _putenv_s("BLACK_ENGINE_VERIFY_LINEAR_HDR","1");
    _putenv_s("BLACK_ENGINE_VERIFY_WEATHER_HDR","1");
    _putenv_s("BLACK_ENGINE_DISABLE_GPU_TIMESTAMPS","0");
    if(!renderer.Initialize(hwnd,w,h,api)){std::cerr<<renderer.LastError()<<"\n";return false;}
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));




    renderer.SetWeatherPlanetarySolarCacheV1(true);
    const auto half=[](const std::vector<std::uint8_t>& v,std::size_t i){
        unsigned b=unsigned(v[i])|(unsigned(v[i+1])<<8),e=(b>>10)&31,m=b&1023;
        double value=e==31?(m?std::numeric_limits<double>::quiet_NaN():std::numeric_limits<double>::infinity()):
            e?std::ldexp(1.+double(m)/1024,int(e)-15):std::ldexp(double(m),-24);
        return b&32768?-value:value;
    };
    unsigned exact=0,comparisons=0;
    for(unsigned track=0;!diagnosis&&track<3;++track){
        cloud.densityParameters[3]=std::array<float,3>{.25f,.45f,.65f}[track];
        weather.cloudLayers={cloud};if(!scene.SetWeatherV1(weather,registry))return false;
        const auto frame=[&](unsigned i){
            Camera camera;camera.position={float(i)*3.f,7000.f,12.f-float(i)*2.f};
            camera.pitch=-.65f+.002f*std::sin(float(i)*.2f);camera.yaw=.002f*float(i);
            renderer.SetView(camera.View());return renderer.SetWeatherTimeSecondsV1(float(i)*.1f);
        };
        std::array<std::vector<std::uint8_t>,3> reference;
        for(unsigned mode=0;mode<2;++mode){
            renderer.SetWeatherPlanetaryMotionHistoryV1(mode!=0);
            auto before=renderer.Diagnostics();
            for(unsigned i=0;i<18;++i){
                const bool capture=i==0||i==7||i==16;
                renderer.SetVerificationReadbackEnabled(capture);
                if(!frame(i)||!renderer.Render(scene)){
                    std::cerr<<"BC019D render: "<<renderer.LastError()<<"\n";return false;
                }
                const auto d=renderer.Diagnostics();
                if(d.weatherPlanetaryMotionHistoryActive!=(mode!=0&&track<2))return false;
                if(!capture)continue;
                std::vector<std::uint8_t> img;
                if(!renderer.LastVerificationLinearHdrV1(img)||img.size()!=std::size_t(w)*h*8)return false;
                const unsigned slot=i==0?0:i==7?1:2;
                if(!mode){reference[slot]=std::move(img);continue;}
                const auto& ref=reference[slot];
                double sum=0,scale=0,maxAbs=0;
                for(std::size_t px=0;px<img.size();px+=8)for(unsigned c=0;c<3;++c){
                    const double a=half(ref,px+2*c),b=half(img,px+2*c);
                    if(!std::isfinite(a)||!std::isfinite(b))return false;
                    const double e=std::abs(a-b);sum+=e;scale+=std::abs(a);maxAbs=(std::max)(maxAbs,e);
                }
                ++comparisons;exact+=img==ref;
                std::cout<<"BC019D QUALITY "<<resolution<<" track="<<track<<" frame="<<i<<" exact="<<(img==ref)
                    <<" hdr_max="<<maxAbs<<" relative_l1="<<sum/(std::max)(scale,1.e-12)<<"\n";
                if(maxAbs>.0005||sum/(std::max)(scale,1.e-12)>1.e-5)return false;
            }
            const auto after=renderer.Diagnostics();
            const auto builds=after.weatherPlanetaryMotionHistoryBuilds-before.weatherPlanetaryMotionHistoryBuilds;
            const auto reuses=after.weatherPlanetaryMotionHistoryReuses-before.weatherPlanetaryMotionHistoryReuses;
            if(builds!=(mode&&track<2?2u:0u)||reuses!=(mode&&track<2?16u:0u)){
                std::cerr<<"BC019D bad history counts "<<builds<<" "<<reuses<<"\n";return false;
            }
            std::cout<<"BC019D HISTORY track="<<track<<" mode="<<mode<<" builds="<<builds<<" reuse="<<reuses<<"\n";
        }
        renderer.SetVerificationReadbackEnabled(false);
        for(unsigned mode=0;mode<2;++mode){
            renderer.SetWeatherPlanetaryMotionHistoryV1(mode!=0);
            struct Sample{std::uint64_t serial;double cpu,gpu=-1,weather=-1;bool refresh=false;};
            std::vector<Sample> samples;
            auto lastBuild=renderer.Diagnostics().weatherPlanetaryMotionHistoryBuilds;
            for(unsigned i=0;i<42;++i){
                if(!frame(i+30))return false;
                const auto start=std::chrono::steady_clock::now();
                if(!renderer.Render(scene))return false;
                const double cpu=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                const auto d=renderer.Diagnostics();
                const bool refresh=d.weatherPlanetaryMotionHistoryBuilds!=lastBuild;
                lastBuild=d.weatherPlanetaryMotionHistoryBuilds;
                if(i>=4&&i<36)samples.push_back({d.lastSubmittedSerial,cpu,-1,-1,refresh});
                for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& s:samples){
                    const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=s.serial)continue;
                    if(t.scope==rhi::GpuTimestampScope::Frame)s.gpu=double(t.durationNanoseconds)/1.e6;
                    if(t.scope==rhi::GpuTimestampScope::Weather)s.weather=double(t.durationNanoseconds)/1.e6;
                }
            }
            std::vector<double> cpu,gpu,wt,refreshWt,residentWt;
            for(const auto& s:samples){if(s.gpu<=0||s.weather<=0||s.weather>s.gpu)return false;cpu.push_back(s.cpu);gpu.push_back(s.gpu);wt.push_back(s.weather);(s.refresh?refreshWt:residentWt).push_back(s.weather);}
            const auto median=[](std::vector<double> v){std::sort(v.begin(),v.end());return v[v.size()/2];};
            const auto p95=[](std::vector<double> v){std::sort(v.begin(),v.end());return v[(v.size()*95+99)/100-1];};
            if(refreshWt.size()!=(mode&&track<2?2u:0u))return false;
            std::cout<<"BC019E TIMING "<<resolution<<" track="<<track<<" mode="<<mode<<" samples="<<samples.size()
                <<" cpu_p50="<<median(cpu)<<" frame_p50="<<median(gpu)<<" weather_p50="<<median(wt)<<" weather_p95="<<p95(wt)
                <<" frame_p95="<<p95(gpu)<<" cpu_p95="<<p95(cpu)
                <<" refresh_count="<<refreshWt.size()<<" refresh_max="<<(refreshWt.empty()?0: *std::max_element(refreshWt.begin(),refreshWt.end()))
                <<" resident_p50="<<median(residentWt)<<"\n";
        }
    }
    // Real moving opaque geometry crossing the view rays. Inspect the
    // instrumented weather HDR alpha while requiring RGB parity against
    // the original shader and a nonzero population of occluded/disoccluded pixels.
    cloud.densityParameters[3]=.25f;weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry))return false;
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{-1500.f,0,-1500.f},{.8f,.2f,.1f}},{{1500.f,0,-1500.f},{.8f,.2f,.1f}},
                    {{1500.f,0,1500.f},{.8f,.2f,.1f}},{{-1500.f,0,1500.f},{.8f,.2f,.1f}}};
    mesh->indices={0,2,1,0,3,2,0,1,2,0,2,3};
    const auto handle=scene.Add(MeshInstance{mesh});if(!handle)return false;
    std::array<std::vector<std::uint8_t>,6> refs;
    std::vector<std::uint8_t> oldMask;std::uint64_t opaqueTotal=0,disoccluded=0,skyHits=0,skyIntervals=0;
    renderer.SetVerificationReadbackEnabled(true);
    for(unsigned mode=0;mode<2;++mode){
        renderer.SetWeatherPlanetaryMotionHistoryV1(mode!=0);
        renderer.SetWeatherPlanetaryMotionHistoryDebugV1(mode!=0);
        for(unsigned i=0;i<6;++i){
            Camera c;c.position={float(i)*5,7000.f,12.f};c.pitch=-.65f;c.yaw=.002f*i;renderer.SetView(c.View());
            auto transform=math::Identity();transform.at(3,0)=float(i)*900.f-2000.f;transform.at(3,1)=2800.f;transform.at(3,2)=-5500.f;
            if(!scene.UpdateTransform(handle,transform)||!renderer.SetWeatherTimeSecondsV1(.1f*i)||!renderer.Render(scene))return false;
            std::vector<std::uint8_t> img;if(!renderer.LastVerificationLinearHdrV1(img)||img.size()!=std::size_t(w)*h*8)return false;
            if(!mode){refs[i]=std::move(img);continue;}
            if(!renderer.Diagnostics().weatherPlanetaryMotionHistoryActive)return false;
            std::vector<std::uint8_t> mask(std::size_t(w)*h);
            unsigned opaque=0,hits=0,intervals=0,uncovered=0;double maxAbs=0,sum=0,scale=0;
            std::array<unsigned,9> reasons{};
            for(std::size_t px=0;px<img.size();px+=8){
                const double alpha=half(img,px+6);if(!std::isfinite(alpha)||alpha<0||alpha>282||std::floor(alpha)!=alpha)return false;
                const unsigned reason=unsigned(alpha)/32,code=unsigned(alpha)%32,n=(code%16)/4,accepted=code%4;
                if(reason>=reasons.size())return false;++reasons[reason];
                if(n>2||accepted>n||(code>=16&&accepted!=0))return false;
                mask[px/8]=code>=16;opaque+=mask[px/8];hits+=accepted;if(code<16)intervals+=n;
                if(!oldMask.empty()&&oldMask[px/8]&&!mask[px/8])++uncovered;
                for(unsigned c=0;c<3;++c){
                    const double a=half(refs[i],px+2*c),b=half(img,px+2*c);
                    if(!std::isfinite(a)||!std::isfinite(b))return false;
                    const double e=std::abs(a-b);maxAbs=(std::max)(maxAbs,e);sum+=e;scale+=std::abs(a);
                }
            }
            if(maxAbs>.0005||sum/(std::max)(scale,1.e-12)>1.e-5)return false;
            opaqueTotal+=opaque;disoccluded+=uncovered;skyHits+=hits;skyIntervals+=intervals;oldMask=std::move(mask);
            std::cout<<"BC019E OCCLUSION frame="<<i<<" opaque="<<opaque<<" disoccluded="<<uncovered
                <<" accepted_intervals="<<hits<<" sky_intervals="<<intervals<<" hdr_max="<<maxAbs<<" reasons=";
            for(auto count:reasons)std::cout<<count<<",";
            std::cout<<"\n";
        }
    }
    renderer.SetWeatherPlanetaryMotionHistoryDebugV1(false);
    if(!scene.Remove(handle)||!opaqueTotal||!disoccluded||!skyHits||!skyIntervals)return false;
    std::cout<<"BC019E OCCLUSION SUMMARY opaque="<<opaqueTotal<<" disoccluded="<<disoccluded
        <<" accepted_intervals="<<skyHits<<" sky_intervals="<<skyIntervals<<"\n";
    // Teleport and coverage changes must rebuild; near ground bypass.
    cloud.densityParameters[3]=.25f;weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry))return false;
    renderer.SetWeatherPlanetaryMotionHistoryV1(true);
    Camera camera;camera.position={0,7000.f,12.f};camera.pitch=-.65f;renderer.SetView(camera.View());
    if(!renderer.Render(scene))return false;
    const auto prior=renderer.Diagnostics().weatherPlanetaryMotionHistoryBuilds;
    camera.position.x=2000;renderer.SetView(camera.View());
    if(!renderer.Render(scene)||renderer.Diagnostics().weatherPlanetaryMotionHistoryBuilds!=prior+1)return false;
    camera.position.y=100;renderer.SetView(camera.View());
    if(!renderer.Render(scene)||renderer.Diagnostics().weatherPlanetaryMotionHistoryActive)return false;
    std::cout<<"BC019D SUMMARY exact="<<exact<<" comparisons="<<comparisons<<" teleport_and_altitude PASS\n";
    return true;
}

static bool VerifyExactSolarHistory(HWND hwnd,black::rhi::Api api,bool vk,const std::string& resolution) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
    _putenv_s("BLACK_ENGINE_H36B_DEFER_UNIVERSAL","1");
    Renderer renderer;renderer.SetGpuHint("nvidia");
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    unsigned w=resolution=="1080p"?1920:resolution=="720p"?1280:320;
    unsigned h=resolution=="1080p"?1080:resolution=="720p"?720:180;
    _putenv_s("BLACK_ENGINE_VERIFY_LINEAR_HDR","1");
    _putenv_s("BLACK_ENGINE_VERIFY_WEATHER_HDR","1");
    _putenv_s("BLACK_ENGINE_DISABLE_GPU_TIMESTAMPS","0");
    if(!renderer.Initialize(hwnd,w,h,api)){std::cerr<<renderer.LastError()<<"\n";return false;}
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));



    weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry))return false;
    renderer.SetWeatherPlanetarySolarCacheV1(true);
    Camera camera;camera.position={0,7000.f,12.f};camera.pitch=-.65f;
    const auto setView=[&](){renderer.SetView(camera.View());renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));};
    setView();
    std::uint64_t comparisons=0;
    const auto draw=[&](bool hit,std::vector<std::uint8_t>& pixels){
        if(!renderer.Render(scene)||!renderer.LastVerificationLinearHdrV1(pixels)){
            std::cerr<<renderer.LastError()<<"\n";return false;
        }
        const auto d=renderer.Diagnostics();
        if(d.weatherPlanetaryExactHistoryHit!=hit||!d.weatherPlanetarySolarCacheActive||
            pixels.size()!=std::size_t(w)*h*8){
            std::cerr<<"BC019A wrong history state expected="<<hit<<" actual="<<d.weatherPlanetaryExactHistoryHit
                <<" solar="<<d.weatherPlanetarySolarCacheActive<<"\n";return false;
        }
        return true;
    };
    renderer.SetWeatherPlanetaryExactHistoryV1(true);
    const auto cycle=[&](const char* label){
        std::vector<std::uint8_t> cold,hit,reference;
        if(!draw(false,cold)||!draw(true,hit)||cold!=hit)return false;
        renderer.SetWeatherPlanetaryExactHistoryV1(false);
        if(!draw(false,reference)||reference!=hit)return false;
        renderer.SetWeatherPlanetaryExactHistoryV1(true);
        if(!draw(false,cold)||!draw(true,hit)||hit!=reference)return false;
        comparisons+=3;
        std::cout<<"BC019A INVALIDATION "<<label<<" exact=1\n";return true;
    };
    if(!cycle("initial"))return false;
    camera.yaw=.07f;setView();if(!cycle("rotation"))return false;
    camera.position.x+=60.f;setView();if(!cycle("translation"))return false;
    if(!renderer.SetWeatherTimeSecondsV1(3.f)||!cycle("wind"))return false;
    cloud.densityParameters[3]=.45f;weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry)||!cycle("coverage"))return false;
    if(!scene.SetSunAnglesV1(.5f,.55f)||!cycle("sun"))return false;
    if(resolution=="smoke"){
        ++w;++h;if(!renderer.Resize(w,h))return false;setView();if(!cycle("resize"))return false;
    }
    auto mesh=std::make_shared<MeshData>();mesh->vertices.resize(3);
    mesh->vertices[0].position[0]=-1;mesh->vertices[1].position[0]=1;mesh->vertices[2].position[1]=1;
    mesh->indices={0,1,2};const auto handle=scene.Add(MeshInstance{mesh});
    std::vector<std::uint8_t> pixels;
    if(!handle||!draw(false,pixels)||!draw(false,pixels)||!scene.Remove(handle)||!cycle("geometry removed"))return false;
    // Stationary timing, paired by serial, readback disabled. Weather scope
    // is intentionally absent for exact history hits.
    renderer.SetVerificationReadbackEnabled(false);
    for(bool cached:{false,true}){
        renderer.SetWeatherPlanetaryExactHistoryV1(cached);
        struct Sample{std::uint64_t serial;double cpu,gpu=-1,weather=-1;};
        std::vector<Sample> samples;
        const auto before=renderer.Diagnostics();
        for(unsigned i=0;i<18;++i){
            const auto start=std::chrono::steady_clock::now();
            if(!renderer.Render(scene))return false;
            const double cpu=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            const auto d=renderer.Diagnostics();
            if(i>=4&&d.weatherPlanetaryExactHistoryHit!=cached)return false;
            if(i>=4&&i<12)samples.push_back({d.lastSubmittedSerial,cpu});
            for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& s:samples){
                const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=s.serial)continue;
                if(t.scope==rhi::GpuTimestampScope::Frame)s.gpu=double(t.durationNanoseconds)/1.e6;
                if(t.scope==rhi::GpuTimestampScope::Weather)s.weather=double(t.durationNanoseconds)/1.e6;
            }
        }
        std::vector<double> cpu,gpu,wt;
        for(const auto& s:samples){
            if(s.gpu<=0||(cached?s.weather!=-1:s.weather<=0))return false;
            cpu.push_back(s.cpu);gpu.push_back(s.gpu);if(!cached)wt.push_back(s.weather);
        }
        const auto median=[](std::vector<double> v){std::sort(v.begin(),v.end());return v[v.size()/2];};
        const auto after=renderer.Diagnostics();
        if(after.weatherPlanetarySolarCacheBuilds!=before.weatherPlanetarySolarCacheBuilds)return false;
        std::cout<<"BC019A TIMING "<<resolution<<" cached="<<cached<<" samples="<<samples.size()
            <<" cpu_p50="<<median(cpu)<<" frame_p50="<<median(gpu)<<" weather_p50="<<(cached?0:median(wt))<<"\n";
    }
    std::cout<<"BC019A SUMMARY exact_comparisons="<<comparisons<<"\n";return true;
}

static bool VerifyIncrementalEmpty(HWND hwnd,black::rhi::Api api,bool vk,const std::string& resolution) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
    _putenv_s("BLACK_ENGINE_H36B_DEFER_UNIVERSAL","1");
    Renderer renderer;renderer.SetGpuHint("nvidia");
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    const unsigned w=resolution=="1080p"?1920:resolution=="720p"?1280:320;
    const unsigned h=resolution=="1080p"?1080:resolution=="720p"?720:180;
    _putenv_s("BLACK_ENGINE_VERIFY_LINEAR_HDR","1");
    _putenv_s("BLACK_ENGINE_VERIFY_WEATHER_HDR","1");
    _putenv_s("BLACK_ENGINE_DISABLE_GPU_TIMESTAMPS","0");
    if(!renderer.Initialize(hwnd,w,h,api)){std::cerr<<renderer.LastError()<<"\n";return false;}
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));


    cloud.densityParameters[3]=.25f;weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry))return false;
    renderer.SetVerificationReadbackEnabled(true);
    renderer.SetWeatherPlanetarySolarCacheV1(true);
    renderer.SetWeatherPlanetaryIncrementalEmptyV1(true);
    auto view=[&](float x){
        Camera camera;camera.position={x,7000.f,12.f};camera.pitch=-.65f;
        renderer.SetView(camera.View());return renderer.SetWeatherTimeSecondsV1(2.f);
    };
    std::uint64_t totalNew=0,maxNs=0,comparisons=0;
    // Cold, overlapping shift, distant teleport and return. The final
    // return must recover the original 64 cells without rebuilding.
    const float positions[]={0.f,12000.f,48000.f,0.f};
    for(unsigned window=0;window<4;++window){
        if(!view(positions[window]))return false;
        renderer.SetWeatherPlanetaryEmptyV1(false);
        std::vector<std::uint8_t> reference,actual;
        if(!renderer.Render(scene)||!renderer.LastVerificationLinearHdrV1(reference))return false;
        renderer.SetWeatherPlanetaryEmptyV1(true);
        const auto before=renderer.Diagnostics();
        unsigned frames=0,firstReady=0;
        do{
            if(!renderer.Render(scene)||!renderer.LastVerificationLinearHdrV1(actual)){
                std::cerr<<renderer.LastError()<<"\n";return false;
            }
            const auto d=renderer.Diagnostics();
            if(!d.weatherPlanetaryEmptyActive||d.weatherPlanetaryEmptyLastCells>1||
                actual!=reference||(frames&& !d.weatherPlanetarySolarCacheHit)){
                std::cerr<<"BC018E invalid frame window="<<window<<" frame="<<frames<<" ready="<<d.weatherPlanetaryEmptyReady<<" hit="<<d.weatherPlanetarySolarCacheHit<<"\n";return false;
            }
            if(!frames)firstReady=d.weatherPlanetaryEmptyReady;
            maxNs=(std::max)(maxNs,d.weatherPlanetaryEmptyBuildNs);
            totalNew+=d.weatherPlanetaryEmptyLastCells;++comparisons;++frames;
            if(d.weatherPlanetaryEmptyReady==64)break;
            if(frames>=64)return false;
        }while(true);
        const auto after=renderer.Diagnostics();
        const auto built=after.weatherPlanetaryEmptyCellsBuilt-before.weatherPlanetaryEmptyCellsBuilt;
        const auto reused=after.weatherPlanetaryEmptyCellsReused-before.weatherPlanetaryEmptyCellsReused;
        if(window==0&&(built!=64||firstReady!=1))return false;
        if(window==1&&!(reused>0&&built<64))return false;
        if(window==3&&(built!=0||firstReady!=64))return false;
        if(after.weatherPlanetarySolarCacheBuilds!=before.weatherPlanetarySolarCacheBuilds+1)return false;
        std::cout<<"BC018E WINDOW index="<<window<<" x="<<positions[window]<<" first_ready="<<firstReady
            <<" frames="<<frames<<" new_cells="<<built<<" reused="<<reused<<" exact=1\n";
    }
    // Moderate coverage explicitly bypasses the incremental path.
    cloud.densityParameters[3]=.45f;weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry)||!renderer.Render(scene)||renderer.Diagnostics().weatherPlanetaryEmptyActive)return false;
    std::cout<<"BC018E SUMMARY comparisons="<<comparisons<<" new_cells="<<totalNew<<" max_cpu_build_ms="<<double(maxNs)/1.e6<<"\n";
    return true;
}

static bool BenchmarkLiveSolarCache(HWND hwnd,black::rhi::Api api,bool vk,const std::string& resolution,bool coherent=false,bool shared=false,bool terminate=false,bool empty=false,bool batched=false) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
    _putenv_s("BLACK_ENGINE_H36B_DEFER_UNIVERSAL","1");
    Renderer renderer;renderer.SetGpuHint("nvidia");
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    const unsigned w=resolution=="1080p"?1920:resolution=="720p"?1280:320;
    const unsigned h=resolution=="1080p"?1080:resolution=="720p"?720:180;
    _putenv_s("BLACK_ENGINE_VERIFY_LINEAR_HDR","1");
    _putenv_s("BLACK_ENGINE_VERIFY_WEATHER_HDR","1");
    _putenv_s("BLACK_ENGINE_DISABLE_GPU_TIMESTAMPS","0");
    if(!renderer.Initialize(hwnd,w,h,api)){std::cerr<<renderer.LastError()<<"\n";return false;}
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));

    // Decode binary16 explicitly, including subnormals; compare linear RGB.
    const auto half=[](const std::vector<std::uint8_t>& v,std::size_t i){
        unsigned b=unsigned(v[i])|(unsigned(v[i+1])<<8),e=(b>>10)&31,m=b&1023;
        double value=e==31?(m?std::numeric_limits<double>::quiet_NaN():std::numeric_limits<double>::infinity()):
            e?std::ldexp(1.+double(m)/1024,int(e)-15):std::ldexp(double(m),-24);
        return b&32768?-value:value;
    };
    const auto percentile=[](std::vector<double> v,double p){std::sort(v.begin(),v.end());return v[std::size_t(std::ceil(p*v.size()))-1];};
    const auto dir=std::filesystem::path("Testing")/(batched?"SolarBatched":empty?"SolarEmpty":terminate?"SolarTerminate":shared?"SolarShared":coherent?"SolarCoherent":"SolarCacheDynamic");
    std::error_code ec;std::filesystem::create_directories(dir,ec);if(ec)return false;
    bool passed=true;
    for(unsigned track=0;track<(batched?5u:empty?6u:terminate?7u:(shared||(coherent&&resolution=="smoke"))?5u:3u);++track){
        const float altitude=std::array<float,7>{100.f,3000.f,7000.f,7000.f,7000.f,3000.f,7000.f}[track];
        cloud.densityParameters[3]=empty&&track==5?.45f:track==3?.25f:track>=4?1.f:.65f;
        cloud.densityParameters[6]=!empty&&track>=5?.008f:.0005f;
        weather.cloudLayers={cloud};if(!scene.SetWeatherV1(weather,registry))return false;
        const auto setFrame=[&](unsigned frame){
            Camera camera;camera.position={float(frame)*23.f,altitude,12.f-float(frame)*17.f};
            camera.pitch=(track>=2&&track!=5?-.65f:.16f)+.025f*std::sin(float(frame)*.2f);
            camera.yaw=.04f*std::sin(float(frame)*.15f);
            renderer.SetView(camera.View());return renderer.SetWeatherTimeSecondsV1(float(frame)*.1f);
        };
        for(unsigned frame:{0u,7u}){
            std::vector<std::uint8_t> images[3],display[3];
            for(unsigned path=0;path<(shared?3u:2u);++path){
                renderer.SetWeatherPlanetarySolarCacheV1(coherent||path!=0);
            renderer.SetWeatherPlanetaryCoherentV1(coherent&&!shared&&!terminate&&!empty&&!batched&&path!=0);
            renderer.SetWeatherPlanetaryEmptyV1(empty&&path!=0);
            renderer.SetWeatherPlanetaryBatchedV1(batched&&path!=0);
            renderer.SetWeatherPlanetaryTerminateV1(terminate&&path!=0);
            renderer.SetWeatherPlanetarySharedV1(shared&&path!=0);
            renderer.SetWeatherPlanetaryGradientAtlasV1(shared&&path==2);
                renderer.SetVerificationReadbackEnabled(true);
                if(!setFrame(frame)||!renderer.Render(scene)||!renderer.LastVerificationLinearHdrV1(images[path])||
                    !renderer.LastVerificationFramePixels(display[path])){std::cerr<<renderer.LastError()<<"\n";return false;}
                if(images[path].size()!=std::size_t(w)*h*8||display[path].size()!=std::size_t(w)*h*4||
                    renderer.Diagnostics().weatherPlanetarySolarCacheActive!=(coherent||path!=0)||
                    (shared&&renderer.Diagnostics().weatherPlanetaryGradientActive!=(path==2))||
                    (empty&&renderer.Diagnostics().weatherPlanetaryEmptyActive!=(path!=0&&(track==3||track==5))))return false;
                const auto name=std::string(vk?"vk_":"dx_")+resolution+"_"+std::to_string(track)+"_"+std::to_string(frame)+"_"+std::to_string(path)+".rgba16f";
                std::ofstream f(dir/name,std::ios::binary);f.write(reinterpret_cast<const char*>(images[path].data()),images[path].size());if(!f)return false;
            }
            for(unsigned compare=1;compare<(shared?3u:2u);++compare){
            double sum=0,maxAbs=0,squared=0,referenceSum=0;unsigned changed=0,displayMax=0;
            for(std::size_t i=0;i<images[0].size();i+=8)for(unsigned c=0;c<3;++c){
                const double a=half(images[0],i+c*2),b=half(images[compare],i+c*2);
                if(!std::isfinite(a)||!std::isfinite(b))return false;
                const double e=std::abs(a-b);sum+=e;squared+=e*e;referenceSum+=std::abs(a);maxAbs=(std::max)(maxAbs,e);
                changed+=e!=0;displayMax=(std::max)(displayMax,unsigned(std::abs(int(display[0][i/2+c])-int(display[compare][i/2+c]))));
            }
            const double channels=double(w)*h*3;
            std::cout<<(batched?"BC020A QUALITY ":empty?"BC018D QUALITY ":terminate?"BC018C QUALITY ":shared?"BC018B QUALITY ":coherent?"BC018 QUALITY ":"BC017C QUALITY ")<<resolution<<" track="<<track<<" frame="<<frame<<" variant="<<compare<<" channels="<<channels
                <<" hdr_mae="<<sum/channels<<" hdr_rmse="<<std::sqrt(squared/channels)<<" hdr_max="<<maxAbs
                <<" relative_l1="<<sum/(std::max)(referenceSum,1.e-12)<<" changed="<<changed<<" display_max="<<displayMax<<"\n";
            if(coherent){
                // Keep this stricter than the BC017 approximation gate.
                if(displayMax>1||maxAbs>.0005||sum/(std::max)(referenceSum,1.e-12)>.00001)passed=false;
            }else if(displayMax>8||sum/(std::max)(referenceSum,1.e-12)>.01)passed=false;
            // The altered shader can have different floating-point scheduling.
            // Retain the stricter BC018 numerical gate against BC017, and require
            // byte identity when only the atlas enable flag changes.
            if(shared&&images[0]!=images[compare])std::cout<<"BC018B baseline byte difference variant="<<compare<<"\n";
            if(shared&&compare==2&&images[1]!=images[2]){
                std::cerr<<"BC018B atlas changes shader output\n";passed=false;
            }
            }
        }
        renderer.SetVerificationReadbackEnabled(false);
        for(unsigned path=0;path<(shared?3u:2u);++path){
            renderer.SetWeatherPlanetarySolarCacheV1(coherent||path!=0);
            renderer.SetWeatherPlanetaryCoherentV1(coherent&&!shared&&!terminate&&!empty&&!batched&&path!=0);
            renderer.SetWeatherPlanetaryEmptyV1(empty&&path!=0);
            renderer.SetWeatherPlanetaryBatchedV1(batched&&path!=0);
            renderer.SetWeatherPlanetaryTerminateV1(terminate&&path!=0);
            renderer.SetWeatherPlanetarySharedV1(shared&&path!=0);
            renderer.SetWeatherPlanetaryGradientAtlasV1(shared&&path==2);
            struct Sample{std::uint64_t serial;double cpu,weather=-1,gpu=-1;};
            std::vector<Sample> samples;
            constexpr unsigned warm=3,measured=8,drain=6;
            const unsigned firstBuilds=renderer.Diagnostics().weatherPlanetarySolarCacheBuilds;
            const auto firstAtlasBuilds=renderer.Diagnostics().weatherPlanetaryGradientBuilds;
            const auto firstEmptyBuilds=renderer.Diagnostics().weatherPlanetaryEmptyBuilds;
            for(unsigned frame=0;frame<warm+measured+drain;++frame){
                if(!setFrame(frame+20))return false;
                const auto start=std::chrono::steady_clock::now();
                if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<"\n";return false;}
                const double cpu=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                const auto d=renderer.Diagnostics();
                if(d.weatherPlanetarySolarCacheActive!=(coherent||path!=0)||((coherent||path)&&d.weatherPlanetarySolarCacheHit)||(shared&&d.weatherPlanetaryGradientActive!=(path==2))||
                    (empty&&d.weatherPlanetaryEmptyActive!=(path!=0&&(track==3||track==5))))return false;
                if(frame>=warm&&frame<warm+measured)samples.push_back({d.lastSubmittedSerial,cpu});
                for(unsigned j=0;j<d.gpuTimestampCount;++j)for(auto& s:samples){
                    const auto& t=d.gpuTimestampResults[j];if(t.submissionSerial!=s.serial)continue;
                    if(t.scope==rhi::GpuTimestampScope::Frame)s.gpu=double(t.durationNanoseconds)/1.e6;
                    if(t.scope==rhi::GpuTimestampScope::Weather)s.weather=double(t.durationNanoseconds)/1.e6;
                }
            }
            std::vector<double> cpu,gpu,wt;
            for(const auto& s:samples){if(s.gpu<=0||s.weather<=0||s.weather>s.gpu)return false;cpu.push_back(s.cpu);gpu.push_back(s.gpu);wt.push_back(s.weather);}
            const unsigned builds=renderer.Diagnostics().weatherPlanetarySolarCacheBuilds-firstBuilds;
            if(builds!=((coherent||path)?warm+measured+drain:0))return false;
            std::cout<<(batched?"BC020A TIMING ":empty?"BC018D TIMING ":terminate?"BC018C TIMING ":shared?"BC018B TIMING ":coherent?"BC018 TIMING ":"BC017C TIMING ")<<resolution<<" track="<<track<<" cache="<<path<<" samples="<<samples.size()
                <<" builds="<<builds<<" empty_builds="<<renderer.Diagnostics().weatherPlanetaryEmptyBuilds-firstEmptyBuilds
                <<" empty_last_build_ms="<<renderer.Diagnostics().weatherPlanetaryEmptyBuildNs/1.e6<<" atlas_builds="<<renderer.Diagnostics().weatherPlanetaryGradientBuilds-firstAtlasBuilds<<" cpu_p50="<<percentile(cpu,.5)<<" cpu_p95="<<percentile(cpu,.95)
                <<" frame_p50="<<percentile(gpu,.5)<<" frame_p95="<<percentile(gpu,.95)
                <<" weather_p50="<<percentile(wt,.5)<<" weather_p95="<<percentile(wt,.95)<<"\n";
        }
    }
    if(empty&&resolution=="smoke"){
        cloud.densityParameters[3]=.25f;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return false;
        renderer.SetVerificationReadbackEnabled(true);
        renderer.SetWeatherPlanetarySolarCacheV1(true);
        const auto start=renderer.Diagnostics().weatherPlanetaryEmptyBuilds;
        for(float x:{48000.f,-48000.f,0.f}){
            Camera camera;camera.position={x,7000.f,12.f};camera.pitch=-.65f;
            renderer.SetView(camera.View());if(!renderer.SetWeatherTimeSecondsV1(2.f))return false;
            std::vector<std::uint8_t> captures[2];
            for(unsigned path=0;path<2;++path){
                renderer.SetWeatherPlanetaryEmptyV1(path!=0);
                if(!renderer.Render(scene)||!renderer.LastVerificationLinearHdrV1(captures[path])){
                    std::cerr<<renderer.LastError()<<"\n";return false;
                }
                if(renderer.Diagnostics().weatherPlanetaryEmptyActive!=(path!=0))return false;
            }
            if(captures[0]!=captures[1]){std::cerr<<"BC018D recenter byte mismatch\n";return false;}
            std::cout<<"BC018D RECENTER x="<<x<<" exact=1 builds="<<renderer.Diagnostics().weatherPlanetaryEmptyBuilds<<"\n";
        }
        if(renderer.Diagnostics().weatherPlanetaryEmptyBuilds-start!=3)return false;
    }
    if(shared&&resolution=="smoke"){
        // Large translations force atlas recenter and exact procedural
        // fallback beyond the local atlas. Include a return to old space.
        cloud.densityParameters[3]=.65f;weather.cloudLayers={cloud};
        if(!scene.SetWeatherV1(weather,registry))return false;
        renderer.SetVerificationReadbackEnabled(true);
        renderer.SetWeatherPlanetarySolarCacheV1(true);
        renderer.SetWeatherPlanetarySharedV1(true);
        const auto startBuilds=renderer.Diagnostics().weatherPlanetaryGradientBuilds;
        for(float x:{24000.f,-24000.f,0.f}){
            Camera camera;camera.position={x,7000.f,12.f};camera.pitch=-.65f;
            renderer.SetView(camera.View());if(!renderer.SetWeatherTimeSecondsV1(2.f))return false;
            std::vector<std::uint8_t> captures[2];
            const auto prior=renderer.Diagnostics().weatherPlanetaryGradientBuilds;
            for(unsigned path=0;path<2;++path){
                renderer.SetWeatherPlanetaryGradientAtlasV1(path!=0);
                if(!renderer.Render(scene)||!renderer.LastVerificationLinearHdrV1(captures[path])){
                    std::cerr<<renderer.LastError()<<"\n";return false;
                }
                const auto diag=renderer.Diagnostics();
                if(!diag.weatherPlanetarySolarCacheActive||diag.weatherPlanetaryGradientActive!=(path!=0))return false;
            }
            if(captures[0]!=captures[1]||renderer.Diagnostics().weatherPlanetaryGradientBuilds<=prior){
                std::cerr<<"BC018B recenter failed x="<<x<<"\n";return false;
            }
            std::cout<<"BC018B RECENTER x="<<x<<" exact=1 builds="<<renderer.Diagnostics().weatherPlanetaryGradientBuilds<<"\n";
        }
        if(renderer.Diagnostics().weatherPlanetaryGradientBuilds-startBuilds!=3)return false;
    }
    return passed;
}

static bool VerifyLiveSolarCache(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
    _putenv_s("BLACK_ENGINE_H36B_DEFER_UNIVERSAL","1");
    Renderer renderer;renderer.SetGpuHint("nvidia");
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"SolarCacheCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(int scenario=0;scenario<6;++scenario){
        const float altitude=std::array<float,6>{100,3000,7000,7000,7000,7000}[scenario];
        if(!scene.SetSunAnglesV1(.35f,scenario==5?.02f:.67f))return false;
        light=scene.LightingV1();light.sun.directional.illuminanceLux=9.f;light.environment.ambientRadiance={.10f,.13f,.18f};
        cloud.densityParameters[3]=scenario==3?.25f:scenario==4?1.f:.65f;
        light.sun.enabled=true;
        if(!scene.SetLightingV1(light))return false;
        std::cout<<"BC017B scenario="<<scenario<<" coverage="<<cloud.densityParameters[3]<<" sun="<<light.sun.enabled<<"\n";
        Camera camera;camera.position={float(scenario)*120.f,altitude,12};
        camera.pitch=std::array<float,6>{.16f,.16f,-.65f,-.25f,-.65f,-.65f}[scenario];
        renderer.SetView(camera.View()); if(!renderer.SetWeatherTimeSecondsV1(float(scenario)*2.f))return false;
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            renderer.SetWeatherPlanetarySolarCacheV1(enabled);
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            const auto diag=renderer.Diagnostics();
            std::cout<<"BC017B state scenario="<<scenario<<" enabled="<<enabled<<" active="<<diag.weatherPlanetarySolarCacheActive
                <<" hit="<<diag.weatherPlanetarySolarCacheHit<<" builds="<<diag.weatherPlanetarySolarCacheBuilds<<"\n";
            if(diag.weatherPlanetarySolarCacheActive!=(enabled&&scenario!=5)||
                (enabled&&scenario!=5&&!diag.weatherPlanetarySolarCacheHit))return false;
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(scenario)+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"BC017B QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(scenario==5){if(baseline!=cloudy)passed=false;}
        else if(maxDelta>8||mae>.5)passed=false; // research threshold, not final visual certification

        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<2;++run){
            const bool fast=run==1;
            renderer.SetWeatherPlanetarySolarCacheV1(fast);
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<10;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"BC017B TIMING altitude="<<altitude<<" scenario="<<scenario<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        if(scenario==2){
            auto prior=renderer.Diagnostics().weatherPlanetarySolarCacheBuilds;
            if(!renderer.SetWeatherTimeSecondsV1(float(scenario)*2.f+.1f)||!renderer.Render(scene))return false;
            const auto changed=renderer.Diagnostics();
            if(!changed.weatherPlanetarySolarCacheActive||changed.weatherPlanetarySolarCacheHit||
                changed.weatherPlanetarySolarCacheBuilds!=prior+1)return false;
            if(!renderer.Render(scene)||!renderer.Diagnostics().weatherPlanetarySolarCacheHit)return false;
            std::cout<<"BC017B wind update and reuse PASS\n";
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

static bool VerifyPlanetarySolarReuse(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
    _putenv_s("BLACK_ENGINE_H36B_DEFER_UNIVERSAL","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_GRADIENT_ATLAS","0");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_ZERO_WORK","0");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SOLAR_REUSE","0");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"PlanetarySolarReuseCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(int scenario=0;scenario<9;++scenario){
        const float altitude=scenario==5?12000.f:scenario==6?3000.f:scenario==7?100.f:7000.f;
        cloud.densityParameters[3]=scenario==3?.25f:scenario==4?1.f:.65f;
        if(!scene.SetSunAnglesV1(.35f,scenario>=6?.02f:.67f))return false;
        light=scene.LightingV1();
        light.sun.enabled=true;
        if(!scene.SetLightingV1(light))return false;
        std::cout<<"BC004 scenario="<<scenario<<" coverage="<<cloud.densityParameters[3]<<" sun="<<light.sun.enabled<<"\n";
        Camera camera;camera.position={float(scenario)*120.f,altitude,12};
        camera.pitch=std::array<float,9>{.08f,-.025f,-.65f,-.25f,-.65f,-1.1f,.16f,.16f,-.65f}[scenario];
        renderer.SetView(camera.View()); if(!renderer.SetWeatherTimeSecondsV1(float(scenario)*2.f))return false;
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            renderer.SetWeatherPlanetarySolarReuseV1(enabled);
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(scenario)+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"BC004 QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(maxDelta!=0)passed=false; // require identical displayed RGB
        if(baseline!=cloudy)passed=false; // including alpha

        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<4;++run){
            const bool fast=run==1||run==2;
            renderer.SetWeatherPlanetarySolarReuseV1(fast);
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<10;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"BC004 TIMING altitude="<<altitude<<" scenario="<<scenario<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

static bool VerifyPlanetaryGradientAtlas(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
    _putenv_s("BLACK_ENGINE_H36B_DEFER_UNIVERSAL","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherFastPlanetaryV1(false);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"PlanetaryGradientCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(int scenario=0;scenario<6;++scenario){
        const float altitude=scenario==5?12000.f:7000.f;
        cloud.densityParameters[3]=scenario==3?.25f:scenario==4?1.f:.65f;
        light.sun.enabled=true;
        if(!scene.SetLightingV1(light))return false;
        std::cout<<"BC003 scenario="<<scenario<<" coverage="<<cloud.densityParameters[3]<<" sun="<<light.sun.enabled<<"\n";
        Camera camera;camera.position={float(scenario)*20000.f,altitude,12};
        camera.pitch=std::array<float,6>{.08f,-.025f,-.65f,-.25f,-.65f,-1.1f}[scenario];
        renderer.SetView(camera.View()); if(!renderer.SetWeatherTimeSecondsV1(float(scenario)*2.f))return false;
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            renderer.SetWeatherPlanetaryGradientAtlasV1(enabled);
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            const auto diag=renderer.Diagnostics();
            if(diag.weatherPlanetaryGradientActive!=enabled)return false;
            std::cout<<"BC003 active="<<enabled<<" builds="<<diag.weatherPlanetaryGradientBuilds<<" build_ms="<<double(diag.weatherPlanetaryGradientBuildNs)/1.e6<<"\n";
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(scenario)+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"BC003 QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(maxDelta!=0)passed=false; // require identical displayed RGB
        if(baseline!=cloudy)passed=false; // including alpha

        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<4;++run){
            const bool fast=run==1||run==2;
            renderer.SetWeatherPlanetaryGradientAtlasV1(fast);
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<10;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"BC003 TIMING altitude="<<altitude<<" scenario="<<scenario<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

static bool VerifyHalfResPlanetary(HWND hwnd,black::rhi::Api api,bool vk) {
    using namespace black;
    using namespace black::horizon;
    auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_showcase";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};
    fog.id="planetary_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};
    weather.fogLayers={fog};
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_HALF_RES","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetWeatherFastPlanetaryV1(true);
    renderer.SetVerificationReadbackEnabled(true);
    constexpr unsigned w=641,h=361;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    renderer.SetWeatherFastPlanetaryV1(true);
    renderer.SetWeatherAnalyticPlanetarySolarV1(true);
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto path=std::filesystem::path("Testing")/"PlanetaryHalfResCaptures";
    std::error_code ec;
    std::filesystem::create_directories(path,ec);
    if(ec)return false;
    bool passed=true;
    for(float altitude:{100.f,3000.f,7000.f}){
        Camera camera;camera.position={0,altitude,12};
        camera.pitch=altitude>4500?-.25f:.16f;
        renderer.SetView(camera.View());
        std::vector<std::uint8_t> baseline,cloudy;
        for(bool enabled:{false,true}){
            if(!renderer.SetWeatherPlanetaryHalfResV1(enabled))return false;
            cloud.enabled=true;weather.cloudLayers={cloud};
            if(!scene.SetWeatherV1(weather,registry))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene)){
                std::cerr<<"Planetary showcase: "<<renderer.LastError()<<"\n";return false;
            }
            auto& pixels=enabled?cloudy:baseline;
            if(!renderer.LastVerificationFramePixels(pixels)||pixels.size()!=w*h*4u)return false;
            if(enabled){
                const auto filename=path/(std::string(vk?"vulkan_":"d3d12_")+std::to_string(int(altitude))+".ppm");
                std::ofstream file(filename,std::ios::binary);
                file<<"P6\n"<<w<<" "<<h<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    file.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                file.close();if(!file)return false;
            }
        }
        unsigned changed=0;int maxDelta=0;std::uint64_t sum=0;
        for(std::size_t i=0;i<cloudy.size();i+=4){
            int delta=0;
            for(int ch=0;ch<3;++ch){const int d=std::abs(int(cloudy[i+ch])-int(baseline[i+ch]));sum+=d;delta=(std::max)(delta,d);}
            maxDelta=(std::max)(maxDelta,delta);
            if(delta>3)++changed;
        }
        const double mae=double(sum)/(w*h*3u);
        std::cout<<"VQ018 QUALITY altitude="<<altitude<<" max="<<maxDelta<<" mae="<<mae<<" pixels_gt3="<<changed<<"\n";
        // Initial fast preset target, not a production quality guarantee.
        if(maxDelta>24||mae>1.0||changed>w*h/20)passed=false;
        renderer.SetVerificationReadbackEnabled(false);
        for(int run=0;run<4;++run){
            const bool fast=run==1||run==2;
            if(!renderer.SetWeatherPlanetaryHalfResV1(fast))return false;
            for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
            std::vector<double> samples;
            std::uint64_t serial=renderer.Diagnostics().lastSubmittedSerial;
            for(int i=0;i<12;++i){
                if(!renderer.Render(scene))return false;
                const auto d=renderer.Diagnostics();
                for(unsigned j=0;j<d.gpuTimestampCount;++j){
                    const auto& r=d.gpuTimestampResults[j];
                    if(r.scope==rhi::GpuTimestampScope::Weather&&r.submissionSerial>serial&&r.durationNanoseconds){
                        samples.push_back(double(r.durationNanoseconds)/1.e6);serial=r.submissionSerial;
                    }
                }
            }
            std::sort(samples.begin(),samples.end());
            std::cout<<"VQ018 TIMING altitude="<<altitude<<" fast="<<fast<<" run="<<run<<" samples="<<samples.size();
            if(!samples.empty())std::cout<<" median_ms="<<samples[samples.size()/2];
            std::cout<<"\n";
            if(renderer.Diagnostics().gpuTimingAvailable&&samples.size()<5)return false;
        }
        renderer.SetVerificationReadbackEnabled(true);
    }
    return passed;
}

// VQ021 exact reuse of already composited full-resolution sky HDR.
static bool VerifyPlanetaryFrameCache(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    const auto registry=MakeBuiltinWeatherRegistryV1();
    Scene scene;
    auto atmosphere=scene.AtmosphereV1();atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    CloudLayerV1 cloud{};
    cloud.id="planetary_frame_cache";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    cloud.densityParameters={atmosphere.settings.planetRadiusMeters,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-cloud.densityParameters[0],0};
    cloud.placement.windMetersPerSecond={18,0,6};
    WeatherEnvironmentV1 weather{};weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry))return false;
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    Renderer renderer;renderer.SetVsync(false);renderer.SetVerificationReadbackEnabled(true);
    unsigned w=320,h=180;
    if(!renderer.Initialize(hwnd,w,h,api))return false;
    Camera camera;camera.position={0,3000,12};camera.pitch=.16f;
    const auto setView=[&](){renderer.SetView(camera.View());renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));};
    setView();
    auto draw=[&](bool expected,std::vector<std::uint8_t>& pixels){
        if(!renderer.Render(scene)){
            std::cerr<<"VQ021 render "<<renderer.LastError()<<"\n";return false;
        }
        if(renderer.Diagnostics().weatherPlanetaryFrameCacheHit!=expected){
            std::cerr<<"VQ021 unexpected cache state expected="<<expected<<"\n";return false;
        }
        return renderer.LastVerificationFramePixels(pixels)&&pixels.size()==std::uint64_t(w)*h*4;
    };
    auto cycle=[&](const char* label){
        std::vector<std::uint8_t> cold,hit,reference;
        renderer.SetWeatherPlanetaryFrameCacheV1(true);
        if(!draw(false,cold)||!draw(true,hit)||cold!=hit)return false;
        renderer.SetWeatherPlanetaryFrameCacheV1(false);
        if(!draw(false,reference)||reference!=hit)return false;
        // Repopulate to test the next change without an explicit flush.
        renderer.SetWeatherPlanetaryFrameCacheV1(true);
        if(!draw(false,cold)||!draw(true,hit)||hit!=reference)return false;
        std::cout<<"VQ021 "<<label<<" exact RGBA and cache transition PASS\n";
        return true;
    };
    if(!cycle("initial"))return false;
    if(!renderer.SetWeatherTimeSecondsV1(20)||!cycle("wind time"))return false;
    camera.yaw=.1f;setView();if(!cycle("camera"))return false;
    cloud.densityParameters[3]=.25f;weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry)||!cycle("coverage"))return false;
    if(!scene.SetSunAnglesV1(.5f,.4f)||!cycle("sun"))return false;
    w=321;h=181;if(!renderer.Resize(w,h))return false;setView();if(!cycle("resize"))return false;
    // Animated geometry must not use a cached sky-only composite.
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices.resize(3);
    mesh->vertices[0].position[0]=-1;mesh->vertices[1].position[0]=1;mesh->vertices[2].position[1]=1;
    mesh->indices={0,1,2};
    const auto handle=scene.Add(MeshInstance{mesh});
    if(!handle)return false;
    std::vector<std::uint8_t> pixels;
    if(!draw(false,pixels)||!draw(false,pixels)||!scene.Remove(handle)||!cycle("geometry removed"))return false;
    renderer.SetVerificationReadbackEnabled(false);
    for(bool cached:{false,true}){
        renderer.SetWeatherPlanetaryFrameCacheV1(cached);
        for(int i=0;i<4;++i)if(!renderer.Render(scene))return false;
        const auto start=std::chrono::steady_clock::now();
        for(int i=0;i<16;++i)if(!renderer.Render(scene))return false;
        std::cout<<"VQ021 cached="<<cached<<" cpu_submit_mean_ms="<<
            std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/16<<"\n";
    }
    return true;
}

// VQ023: deterministic moving-camera reference benchmark. No quality shortcuts.
// CSV associates delayed GPU queries with the actual measured submission serial.
static bool BenchmarkPlanetaryReference(HWND hwnd,black::rhi::Api api,bool vk,const std::string& resolution) {
    using namespace black;
    using namespace black::horizon;
    unsigned w=320,h=180;
    const bool clean=resolution.starts_with("clean");
    if(resolution=="1080p"||resolution=="clean1080p"){w=1920;h=1080;}
    else if(resolution=="clean720p"){w=1280;h=720;}
    else if(resolution=="native"){w=3200;h=1859;}
    else if(resolution!="smoke"&&resolution!="cleansmoke"){
        std::cerr<<"Use smoke, 1080p, native, cleansmoke, clean720p or clean1080p\n";return false;}
    for(const char* flag:{"BLACK_ENGINE_H36B_FAST_PLANETARY","BLACK_ENGINE_H36B_ANALYTIC_PLANETARY_SOLAR",
        "BLACK_ENGINE_H36B_PLANETARY_HALF_RES","BLACK_ENGINE_H36B_EXACT_PLANETARY",
        "BLACK_ENGINE_H36B_PLANETARY_LATTICE_CACHE","BLACK_ENGINE_H36B_PLANETARY_CORNER_HASH",
        "BLACK_ENGINE_H36B_PLANETARY_FRAME_CACHE","BLACK_ENGINE_H36B_ADAPTIVE_MARCH",
        "BLACK_ENGINE_H36B_EMPTY_SKIP","BLACK_ENGINE_H36B_ASYNC_DENSITY_CACHE",
        "BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","BLACK_ENGINE_H36B_DEFER_UNIVERSAL",
        "BLACK_ENGINE_H36B_PLANETARY_ZERO_WORK","BLACK_ENGINE_H36B_PLANETARY_GRADIENT_ATLAS",
        "BLACK_ENGINE_H36B_PLANETARY_SOLAR_REUSE","BLACK_ENGINE_DISABLE_GPU_TIMESTAMPS"})
        _putenv_s(flag,"0");
    if(clean){
        _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
        _putenv_s("BLACK_ENGINE_H36B_DEFER_UNIVERSAL","1");
    }
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_CPU_PROFILE","1");
    Scene scene;
    const auto registry=MakeBuiltinWeatherRegistryV1();
    auto atmosphere=scene.AtmosphereV1();atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=9.f;
    light.environment.ambientRadiance={.10f,.13f,.18f};
    if(!scene.SetLightingV1(light))return false;
    CloudLayerV1 cloud{};
    cloud.id="reference_planetary";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    cloud.placement.windMetersPerSecond={18,0,6};
    FogLayerV1 fog{};fog.id="reference_fog";fog.enabled=true;fog.modelId="fog.height.exp";
    fog.parameters={.00012f,.001f,0.f,0.f,100000.f};
    WeatherEnvironmentV1 weather{};weather.cloudLayers={cloud};weather.fogLayers={fog};
    if(!scene.SetWeatherV1(weather,registry))return false;
    Renderer renderer;renderer.SetGpuHint("nvidia");renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(false);
    const auto initStart=std::chrono::steady_clock::now();
    if(!renderer.Initialize(hwnd,w,h,api)){std::cerr<<renderer.LastError()<<"\n";return false;}
    const double initMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-initStart).count();
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,float(w)/h,.1f,100000.f));
    const auto initial=renderer.Diagnostics();
    std::string adapter;
    for(wchar_t ch:initial.adapterName)adapter+=ch>=32&&ch<127&&ch!=','?char(ch):'?';
    const auto dir=std::filesystem::path("Testing")/"PlanetaryReferenceBenchmark";
    std::error_code ec;std::filesystem::create_directories(dir,ec);if(ec)return false;
    const auto filename=dir/(std::string(vk?"vulkan_":"d3d12_")+resolution+".csv");
    std::ofstream csv(filename);
    if(!csv)return false;
    csv<<"backend,adapter,width,height,track,frame,submission,cpu_render_ms,gpu_frame_ms,gpu_weather_ms,transient_bytes,init_ms\n";
    std::cout<<"VQ023 "<<(vk?"vulkan":"d3d12")<<" adapter="<<adapter<<" "<<w<<"x"<<h<<" init_ms="<<initMs<<" reference=64x12\n";
    struct Sample {std::uint64_t serial=0;unsigned frame=0;double cpu=0,gpu=-1,weather=-1;std::uint64_t transient=0;};
    const auto percentile=[](std::vector<double> values,double p){
        std::sort(values.begin(),values.end());
        return values.empty()?-1.0:values[std::size_t(std::ceil(p*values.size()))-1];
    };
    for(int track=0;track<3;++track){
        const float altitude=std::array<float,3>{100.f,3000.f,7000.f}[track];
        std::vector<Sample> samples;
        constexpr unsigned warmup=4,measured=16,drain=8;
        const auto begin=std::chrono::steady_clock::now();
        for(unsigned frame=0;frame<warmup+measured+drain;++frame){
            Camera camera;camera.position={float(frame)*23.f,altitude,12.f-float(frame)*17.f};
            camera.yaw=.04f*std::sin(float(frame)*.15f);
            camera.pitch=(track==2?-.25f:.16f)+.025f*std::sin(float(frame)*.2f);
            renderer.SetView(camera.View());
            if(!renderer.SetWeatherTimeSecondsV1(float(frame)*.1f))return false;
            const auto start=std::chrono::steady_clock::now();
            if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<"\n";return false;}
            const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            const auto d=renderer.Diagnostics();
            if(d.weatherPlanetarySpecializationActive!=clean||d.weatherPlanetaryExperimentalActive)return false;
            if(frame>=warmup&&frame<warmup+measured)
                samples.push_back({d.lastSubmittedSerial,frame-warmup,elapsed,-1,-1,d.transientTextureBytes});
            for(unsigned i=0;i<d.gpuTimestampCount;++i){
                const auto& r=d.gpuTimestampResults[i];
                for(auto& s:samples)if(s.serial==r.submissionSerial&&r.durationNanoseconds){
                    if(r.scope==rhi::GpuTimestampScope::Frame)s.gpu=double(r.durationNanoseconds)/1.e6;
                    if(r.scope==rhi::GpuTimestampScope::Weather)s.weather=double(r.durationNanoseconds)/1.e6;
                }
            }
            // Soft inter-frame bound, not an interrupt for a stalled GPU.
            if(std::chrono::steady_clock::now()-begin>std::chrono::seconds(20)){
                std::cerr<<"VQ023 track exceeded 20s soft budget; stopping after completed frame\n";return false;
            }
        }
        std::vector<double> cpu,gpu,weatherMs;
        for(const auto& s:samples){
            cpu.push_back(s.cpu);if(s.gpu>=0)gpu.push_back(s.gpu);if(s.weather>=0)weatherMs.push_back(s.weather);
            csv<<(vk?"vulkan":"d3d12")<<','<<adapter<<','<<w<<','<<h<<','<<track<<','<<s.frame<<','<<s.serial<<','
               <<s.cpu<<','<<s.gpu<<','<<s.weather<<','<<s.transient<<','<<initMs<<'\n';
        }
        csv.flush();if(!csv)return false;
        std::cout<<"VQ023 track="<<track<<" altitude="<<altitude<<" samples="<<samples.size()<<" gpu_samples="<<gpu.size()
            <<" weather_samples="<<weatherMs.size()<<" cpu_p50="<<percentile(cpu,.5)<<" cpu_p95="<<percentile(cpu,.95)
            <<" cpu_p99="<<percentile(cpu,.99)<<" gpu_p50="<<percentile(gpu,.5)<<" gpu_p95="<<percentile(gpu,.95)
            <<" gpu_p99="<<percentile(gpu,.99)<<" weather_p50="<<percentile(weatherMs,.5)
            <<" weather_p95="<<percentile(weatherMs,.95)<<" weather_p99="<<percentile(weatherMs,.99)<<"\n";
        if(samples.size()!=measured||gpu.size()!=measured||weatherMs.size()!=measured)return false;
    }
    return true;
}

static bool VerifyDeferredWeatherPipeline(HWND hwnd,black::rhi::Api api) {
    using namespace black;
    using namespace black::horizon;
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG","1");
    _putenv_s("BLACK_ENGINE_H36B_PLANETARY_SPECIALIZATION","1");
    _putenv_s("BLACK_ENGINE_H36B_DEFER_UNIVERSAL","1");
    Scene scene;
    const auto registry=MakeBuiltinWeatherRegistryV1();
    auto atmosphere=scene.AtmosphereV1();atmosphere.enabled=true;
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetSunAnglesV1(.35f,.67f))return false;
    CloudLayerV1 cloud{};cloud.id="deferred_planet";cloud.enabled=true;
    cloud.densityId=std::string(kCloudPlanetaryV1);
    const float R=atmosphere.settings.planetRadiusMeters;
    cloud.densityParameters={R,1500,4500,.65f,12000,.85f,.0005f};
    cloud.lightingId=std::string(kCloudBroadLightV1);
    cloud.lightingParameters={.95f,.35f,.4f};
    cloud.placement.originMeters={0,-R,0};
    WeatherEnvironmentV1 weather{};weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry))return false;
    Renderer renderer;renderer.SetVsync(false);renderer.SetVerificationReadbackEnabled(true);
    const auto start=std::chrono::steady_clock::now();
    if(!renderer.Initialize(hwnd,320,180,api)){std::cerr<<renderer.LastError()<<"\n";return false;}
    const double initMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    auto d=renderer.Diagnostics();
    std::cout<<"VQ025 init_ms="<<initMs<<" universal_builds="<<d.weatherUniversalPipelineBuilds
        <<" specialized_builds="<<d.weatherPlanetaryPipelineBuilds
        <<" specialized_build_ms="<<double(d.weatherPlanetaryPipelineBuildNs)/1.e6<<"\n";
    if(d.weatherUniversalPipelineBuilds!=0||d.weatherPlanetaryPipelineBuilds!=1)return false;
    Camera camera;camera.position={0,3000,12};camera.pitch=.16f;
    renderer.SetView(camera.View());
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,320.f/180.f,.1f,100000.f));
    auto draw=[&](bool specialized,unsigned builds,std::vector<std::uint8_t>& pixels){
        if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<"\n";return false;}
        const auto d=renderer.Diagnostics();
        std::cout<<"VQ025 selected="<<d.weatherPlanetarySpecializationActive<<" universal_builds="<<d.weatherUniversalPipelineBuilds
            <<" universal_build_ms="<<double(d.weatherUniversalPipelineBuildNs)/1.e6<<"\n";
        return d.weatherPlanetarySpecializationActive==specialized&&d.weatherUniversalPipelineBuilds==builds&&
            d.weatherPlanetaryPipelineBuilds==1&&renderer.LastVerificationFramePixels(pixels);
    };
    std::vector<std::uint8_t> a,b,c;
    if(!draw(true,0,a)||!draw(true,0,b)||a!=b)return false;
    if(renderer.Diagnostics().weatherPlanetaryExperimentalBuilds!=0||
        renderer.Diagnostics().weatherPlanetaryExperimentalActive)return false;
    renderer.SetWeatherPlanetaryZeroWorkV1(true);
    if(!draw(true,0,b)||a!=b||!renderer.Diagnostics().weatherPlanetaryExperimentalActive||
        renderer.Diagnostics().weatherPlanetaryExperimentalBuilds!=1)return false;
    renderer.SetWeatherPlanetaryZeroWorkV1(false);
    if(!draw(true,0,b)||a!=b||renderer.Diagnostics().weatherPlanetaryExperimentalActive)return false;
    renderer.SetWeatherPlanetarySolarReuseV1(true);
    if(!draw(true,0,b)||a!=b||!renderer.Diagnostics().weatherPlanetaryExperimentalActive||
        renderer.Diagnostics().weatherPlanetaryExperimentalBuilds!=1)return false;
    renderer.SetWeatherPlanetarySolarReuseV1(false);
    if(!draw(true,0,b)||a!=b||renderer.Diagnostics().weatherPlanetaryExperimentalActive)return false;
    std::cout<<"BC008 clean/experimental switch exact, experimental_builds=1\n";
    if(!renderer.SetWeatherPlanetarySpecializationV1(false)||!draw(false,1,b)||a!=b)return false;
    if(!renderer.SetWeatherPlanetarySpecializationV1(true)||!draw(true,1,c)||a!=c)return false;
    // Switching to a nonplanetary weather state must pick the universal shader.
    cloud.enabled=false;weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry)||!draw(false,1,b))return false;
    cloud.enabled=true;weather.cloudLayers={cloud};
    if(!scene.SetWeatherV1(weather,registry)||!draw(true,1,c)||a!=c)return false;
    renderer.SetWeatherFastPlanetaryV1(true);
    if(!draw(false,1,b))return false;
    renderer.SetWeatherFastPlanetaryV1(false);
    if(!draw(true,1,c)||a!=c)return false;
    if(!renderer.Resize(321,181))return false;
    renderer.SetProjection(math::PerspectiveFovRH(.872664626f,321.f/181.f,.1f,100000.f));
    if(!draw(true,1,a)||!renderer.SetWeatherPlanetarySpecializationV1(false)||!draw(false,1,b)||a!=b)return false;
    return true;
}

int main(int argc,char** argv) {
    std::cout<<std::unitbuf;
    const bool vk=argc>1 && std::string(argv[1])=="vulkan";
    const bool lightingMode=argc>2 && std::string(argv[2])=="lighting";
    const bool volumeMode=argc>2 && std::string(argv[2])=="volumes";
    const bool galleryMode=argc>2 && std::string(argv[2])=="gallery";
    const bool cloudMode=argc>2 && std::string(argv[2])=="cloud";
    const bool sunCloudMode=argc>2 && std::string(argv[2])=="suncloud";
    const bool lobedMode=argc>2 && std::string(argv[2])=="lobed";
    const bool cacheCumulusMode=argc>2 && std::string(argv[2])=="cachecumulus";
    _putenv_s("BLACK_ENGINE_H36B_DENSITY_CACHE",cacheCumulusMode?"1":"0");
    const bool fastCumulusMode=argc>2 && (std::string(argv[2])=="fastcumulus"||cacheCumulusMode);
    const bool cumulusMode=argc>2 && (std::string(argv[2])=="cumulus"||fastCumulusMode);
    _putenv_s("BLACK_ENGINE_H36B_FAST_SOLAR",fastCumulusMode?"1":"0");
    const bool cacheBench=argc>2 && std::string(argv[2])=="cachebench";
    const bool solarBench=argc>2 && (std::string(argv[2])=="solarbench"||cacheBench);
    const bool cumulusBench=argc>2 && (std::string(argv[2])=="cumulusbench"||solarBench);
    const bool cellularMode=argc>2 && std::string(argv[2])=="cellular";
    const bool cellularSkyMode=argc>2 && std::string(argv[2])=="cellularsky";
    const bool detailedMode=argc>2 && std::string(argv[2])=="detailed";
    const bool detailedSkyMode=argc>2 && std::string(argv[2])=="detailedsky";
    const bool skyFogMode=argc>2 && (std::string(argv[2])=="skyfog"||detailedSkyMode||cellularSkyMode||cumulusBench);
    _putenv_s("BLACK_ENGINE_H36B_SKY_FOG",skyFogMode?"1":"0");
    _putenv_s("BLACK_ENGINE_H36B_SCENE_LIGHTING",(lightingMode||galleryMode)?"1":"0");
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON",(galleryMode||skyFogMode)?"1":"0");
    _putenv_s("BLACK_ENGINE_FRAME_GRAPH","1");
    _putenv_s("BLACK_ENGINE_HDR_SCENE","1");
    _putenv_s("BLACK_ENGINE_H36B_FOG","1");
    _putenv_s("BLACK_ENGINE_HEIGHT_FOG","0");
    _putenv_s("BLACK_ENGINE_VOLUMETRIC_CLOUDS","0");
    _putenv_s("BLACK_ENGINE_HDR_EXPOSURE","4");
    _putenv_s("BLACK_ENGINE_GPU_CULLING","0");
    _putenv_s("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","1");
    HWND hwnd=rhi_test::CreateHiddenWindow(vk
        ? L"BlackEngineH36BWeatherLiveVulkan"
        : L"BlackEngineH36BWeatherLiveD3D12");
    if(!hwnd){std::cerr<<"Unable to create GPU test window\n";return 1;}
    if(argc>2 && std::string(argv[2])=="planetrefbench") {
        const bool pass=BenchmarkPlanetaryReference(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,argc>3?argv[3]:"smoke");
        DestroyWindow(hwnd);
        std::cout<<"VQ023 benchmark "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetframecache") {
        const bool pass=VerifyPlanetaryFrameCache(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"VQ021 planetary frame cache "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetsolarreuse") {
        const bool pass=VerifyPlanetarySolarReuse(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"BC004 solar reuse "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetgradient") {
        const bool pass=VerifyPlanetaryGradientAtlas(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"BC003 gradient atlas "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="solarmotiondiagnosis") {
        const bool pass=VerifyMotionSolarHistory(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,"smoke",true);
        DestroyWindow(hwnd);return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="solarmotionhistory") {
        const bool pass=VerifyMotionSolarHistory(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,argc>3?argv[3]:"smoke");
        DestroyWindow(hwnd);std::cout<<"BC019D motion history "<<(pass?"PASS":"FAIL")<<"\n";return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="solarexacthistory") {
        const bool pass=VerifyExactSolarHistory(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,argc>3?argv[3]:"smoke");
        DestroyWindow(hwnd);std::cout<<"BC019A exact history "<<(pass?"PASS":"FAIL")<<"\n";return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="solaremptyincremental") {
        const bool pass=VerifyIncrementalEmpty(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,argc>3?argv[3]:"smoke");
        DestroyWindow(hwnd);std::cout<<"BC018E incremental "<<(pass?"PASS":"FAIL")<<"\n";return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="solarempty") {
        const bool pass=BenchmarkLiveSolarCache(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,argc>3?argv[3]:"smoke",true,false,false,true);
        DestroyWindow(hwnd);std::cout<<"BC018D empty "<<(pass?"PASS":"FAIL")<<"\n";return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="solarbatched") {
        const bool pass=BenchmarkLiveSolarCache(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,argc>3?argv[3]:"smoke",true,false,false,false,true);
        DestroyWindow(hwnd);std::cout<<"BC020A batched "<<(pass?"PASS":"FAIL")<<"\n";return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="solarterminate") {
        const bool pass=BenchmarkLiveSolarCache(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,argc>3?argv[3]:"smoke",true,false,true);
        DestroyWindow(hwnd);std::cout<<"BC018C terminate "<<(pass?"PASS":"FAIL")<<"\n";return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="solarshared") {
        const bool pass=BenchmarkLiveSolarCache(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,argc>3?argv[3]:"smoke",true,true);
        DestroyWindow(hwnd);std::cout<<"BC018B shared "<<(pass?"PASS":"FAIL")<<"\n";return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="solarcoherent") {
        const bool pass=BenchmarkLiveSolarCache(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,argc>3?argv[3]:"smoke",true);
        DestroyWindow(hwnd);std::cout<<"BC018 coherent "<<(pass?"PASS":"FAIL")<<"\n";return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="solarcachedynamic") {
        const bool pass=BenchmarkLiveSolarCache(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,argc>3?argv[3]:"smoke");
        DestroyWindow(hwnd);std::cout<<"BC017C dynamic "<<(pass?"PASS":"FAIL")<<"\n";return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="solarcachegpu") {
        const bool pass=VerifyLiveSolarCache(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);std::cout<<"BC017B live "<<(pass?"PASS":"FAIL")<<"\n";return pass?0:1;
    }
    if(argc>2 && std::string(argv[2])=="planetabove") {
        const bool pass=VerifyAboveCloudWork(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"VQ026 above-cloud "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetdeferred") {
        const bool pass=VerifyDeferredWeatherPipeline(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"VQ025 deferred "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetspecialized") {
        const bool pass=VerifySpecializedPlanetary(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"VQ024 specialization "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetcornerhash") {
        const bool pass=VerifyCornerHashPlanetary(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"VQ022 corner hash "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetlattice") {
        const bool pass=VerifyLatticePlanetary(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"VQ020 lattice cache "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetexact") {
        const bool pass=VerifyExactPlanetary(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"VQ019 exact planetary "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planethalf") {
        const bool pass=VerifyHalfResPlanetary(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"VQ018 half-res planetary "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetanalytic") {
        const bool pass=VerifyAnalyticPlanetary(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"VQ017 analytic planetary "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetfast") {
        const bool pass=VerifyFastPlanetary(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"VQ016 fast planetary "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetshow") {
        const bool pass=VerifyPlanetaryShowcase(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"VQ015 planetary showcase "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetlight") {
        const bool pass=VerifyPlanetaryLighting(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"VQ015 planetary lighting "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="planetary") {
        const bool pass=VerifyPlanetaryCloud(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"VQ015 planetary "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="emptyskip") {
        const bool pass=VerifyEmptySkip(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"VQ014 empty skip "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="adaptivemarch") {
        const bool pass=VerifyAdaptiveMarch(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"VQ013 adaptive march "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="cachelatency") {
        const bool pass=VerifyCacheLatencyAndInterior(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"VQ010 cache latency/interior "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="asynccache") {
        const bool pass=VerifyAsyncDensityCache(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"VQ009 async cache "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="cachelifecycle") {
        const bool pass=VerifyDensityCacheLifecycle(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"VQ008 cache lifecycle "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(cumulusBench) {
        const bool pass=CaptureCumulusBenchmark(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,solarBench,cacheBench);
        DestroyWindow(hwnd);
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(skyFogMode) {
        const bool pass=VerifySkyFog(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,detailedSkyMode,cellularSkyMode);
        DestroyWindow(hwnd);
        std::cout<<"Sky fog integration "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(lobedMode||detailedMode||cellularMode||cumulusMode) {
        const bool pass=VerifyLobedCloud(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk,detailedMode,cellularMode,cumulusMode,fastCumulusMode);
        DestroyWindow(hwnd);
        std::cout<<"H3.6B-014 lobed cloud "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(sunCloudMode) {
        const bool pass=VerifySunCloud(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"H3.6B-013 sun cloud "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(argc>2 && std::string(argv[2])=="cloudedit") {
        const bool warp=argc>3&&std::string(argv[3])=="warp";
        const bool pass=(!warp||!vk)&&VerifyCloudEdits(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,warp);
        DestroyWindow(hwnd);
        std::cout<<"Rendered cloud edits "<<(warp?"(verified WARP software adapter) ":"")<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(cloudMode) {
        const bool pass=VerifyCloudVolume(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        std::cout<<"H3.6B-012 cloud volume "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(galleryMode) {
        const bool pass=CaptureFogGallery(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D,vk);
        DestroyWindow(hwnd);
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(volumeMode) {
        const bool pass=VerifyFogVolumes(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"H3.6B-010 live fog volumes "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    if(lightingMode) {
        const bool pass=VerifySceneFogLighting(hwnd,vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D);
        DestroyWindow(hwnd);
        std::cout<<"H3.6B-009 live scene lighting "<<(pass?"PASS":"FAIL")<<"\n";
        return pass?EXIT_SUCCESS:EXIT_FAILURE;
    }
    bool result=true;
    {
        black::Scene scene;
        auto mesh=std::make_shared<black::MeshData>();
        mesh->vertices={
            {{0.0f,0.9f,0.0f},{1.0f,0.25f,0.0625f}},
            {{0.9f,-0.8f,0.0f},{1.0f,0.25f,0.0625f}},
            {{-0.9f,-0.8f,0.0f},{1.0f,0.25f,0.0625f}}
        };
        mesh->indices={0,1,2};
        if(!scene.Add(black::MeshInstance{mesh})) {
            std::cerr<<"Scene creation failed\n";
            result=false;
        }

        auto registry=black::horizon::MakeBuiltinWeatherRegistryV1();
        black::horizon::WeatherEnvironmentV1 environment{};
        black::horizon::FogLayerV1 fog{};
        fog.id="gpu_live_dense";
        fog.enabled=true;
        fog.modelId="fog.height.exp";
        fog.parameters={0.05f,0.0f,0.0f,0.0f,100.0f};
        environment.fogLayers.push_back(fog);
        if(!scene.SetWeatherV1(environment,registry)) {
            std::cerr<<"Scene weather authoring failed\n";
            result=false;
        }

        black::Renderer renderer;
        renderer.SetVsync(false);
        renderer.SetVerificationReadbackEnabled(true);
        const auto api=vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D;
        std::uint32_t width=640,height=480;
        if(!renderer.Initialize(hwnd,width,height,api)) {
            std::cerr<<"Weather live renderer init failed: "<<renderer.LastError()<<"\n";
            result=false;
        } else {
            black::Camera camera;
            camera.position={0,0,3};
            const auto applyCamera=[&] {
                renderer.SetView(camera.View());
                renderer.SetProjection(black::math::PerspectiveFovRH(
                    1.0471975512f,float(width)/height,0.1f,100.0f));
            };
            applyCamera();
            const auto verify=[&](const char* label) -> std::array<int,3> {
                for(int f=0;f<4;++f)
                    if(!renderer.Render(scene)) {
                        std::cerr<<label<<" render failed: "<<renderer.LastError()<<"\n";
                        result=false;
                        return {};
                    }
                std::vector<std::uint8_t> bytes;
                if(!renderer.LastVerificationFramePixels(bytes) ||
                   bytes.size()<std::uint64_t(width)*height*4) {
                    std::cerr<<label<<" readback missing\n";
                    result=false;
                    return {};
                }
                const auto get=[&](std::uint32_t x,std::uint32_t y) {
                    const std::uint64_t at=(std::uint64_t(y)*width+x)*4;
                    return std::array<int,3>{bytes[at],bytes[at+1],bytes[at+2]};
                };
                const auto center=get(width/2,height/2);
                const auto sky=get(5,5);
                // With 0.05/m extinction and a 100m sky integration horizon,
                // background converges to constant-source fog RGB (.13,.20,.31).
                // Exposure=4, x/(1+x) maps to approximate LDR (87,113,141).
                for(int ch=0;ch<3;++ch) {
                    const std::array<int,3> fogSky{87,113,141};
                    if(std::abs(sky[ch]-fogSky[ch])>18)
                        result=false;
                }
                if(center[0]<=sky[0]+55 || center[0]>=240)
                    result=false;
                std::cout<<"H3.6B-006 LIVE "<<label
                         <<" center="<<center[0]<<","<<center[1]<<","<<center[2]
                         <<" sky="<<sky[0]<<","<<sky[1]<<","<<sky[2]
                         <<" extent="<<width<<"x"<<height
                         <<" result="<<(result?"PASS":"FAIL")<<"\n";
                return center;
            };
            auto nearColor=verify("camera_z3");
            camera.position.z=6.0f;
            applyCamera();
            auto farColor=verify("camera_z6");
            if(farColor[0]>=nearColor[0]-3) {
                std::cerr<<"Moving camera did not increase foreground fog\n";
                result=false;
            }
            if(!renderer.Resize(480,320)) {
                std::cerr<<"Weather live resize failed: "<<renderer.LastError()<<"\n";
                result=false;
            } else {
                width=480;height=320;
                applyCamera();
                verify("after_resize");
            }
            // Clearing authored layers must be accepted and revert to
            // explicitly documented development fallback fog parameters.
            if(!scene.SetWeatherV1({},registry) || !renderer.Render(scene)) {
                std::cerr<<"Weather-only Scene revision not recognized\n";
                result=false;
            } else {
                std::vector<std::uint8_t> resetPixels;
                if(!renderer.LastVerificationFramePixels(resetPixels) ||
                   resetPixels.size()<std::uint64_t(width)*height*4) {
                    std::cerr<<"Weather revision pixel readback missing\n";
                    result=false;
                } else {
                    const int resetSkyRed=resetPixels[(5u*width+5u)*4u];
                    // The empty-Scene development fallback is 0.006/m,
                    // visibly less dense than the authored 0.05/m layer.
                    if(resetSkyRed<45 || resetSkyRed>75) {
                        std::cerr<<"Weather revision not reflected in pixels: "
                                 <<resetSkyRed<<"\n";
                        result=false;
                    }
                    std::cout<<"H3.6B-006 WEATHER REVISION fallback_sky_R="
                             <<resetSkyRed<<"\n";
                }
            }
            // H3.6B-008: test live height integration with an empty HDR scene.
            // Clear RGB is known, so CPU predictions are independent of sky LUTs.
            black::Scene heightScene;
            auto heightWeather=environment;
            heightWeather.fogLayers[0].parameters={0.025f,0.08f,2.0f,3.0f,80.0f};
            heightWeather.fogLayers[0].placement.originMeters={0,5,0};
            if(!heightScene.SetWeatherV1(heightWeather,registry)) {
                std::cerr<<"H3.6B-008 height Scene rejected\n";
                result=false;
            } else {
                const black::horizon::ExponentialHeightFogV1 model{
                    0.025f,0.08f,2.0f,3.0f,80.0f};
                for(float altitude : {0.0f,7.0f,35.0f}) {
                    camera.position.y=altitude;
                    applyCamera();
                    bool rendered=true;
                    for(int frame=0;frame<4;++frame)
                        if(!renderer.Render(heightScene)) {
                            std::cerr<<"H3.6B-008 height Render: "<<renderer.LastError()<<"\n";
                            rendered=false;result=false;break;
                        }
                    std::vector<std::uint8_t> pixels;
                    if(!rendered || !renderer.LastVerificationFramePixels(pixels) ||
                       pixels.size()<std::uint64_t(width)*height*4) {
                        result=false;break;
                    }
                    for(std::uint32_t py : {height/4,height/2,3*height/4}) {
                        const auto px=width/2;
                        const float tanHalf=std::tan(1.0471975512f*0.5f);
                        const float rx=(2.0f*(float(px)+0.5f)/float(width)-1.0f)*
                            tanHalf*float(width)/float(height);
                        const float ry=(1.0f-2.0f*(float(py)+0.5f)/float(height))*tanHalf;
                        const float rayY=ry/std::sqrt(1.0f+rx*rx+ry*ry);
                        float T=0.0f;
                        if(!black::horizon::EvaluateExponentialHeightFogAnalyticV1(
                            model,altitude-5.0f,rayY,80.0f,T)) {
                            result=false;break;
                        }
                        const float background[3]={.025f,.035f,.055f};
                        const float source[3]={.13f,.20f,.31f};
                        const auto offset=(std::uint64_t(py)*width+px)*4;
                        for(int ch=0;ch<3;++ch) {
                            const float hdr=background[ch]*T+source[ch]*(1.0f-T);
                            const int expected=int(std::lround(255.0f*hdr*4.0f/(1.0f+hdr*4.0f)));
                            if(std::abs(int(pixels[offset+ch])-expected)>3) {
                                std::cerr<<"Height fog mismatch: altitude="<<altitude
                                         <<" y="<<py<<" channel="<<ch<<" expected="<<expected
                                         <<" actual="<<int(pixels[offset+ch])<<"\n";
                                result=false;
                            }
                        }
                        std::cout<<"H3.6B-008 HEIGHT altitude="<<altitude<<" pixelY="<<py
                                 <<" T="<<T<<" RGB="<<int(pixels[offset])<<","
                                 <<int(pixels[offset+1])<<","<<int(pixels[offset+2])<<"\n";
                    }
                }
                camera.position.y=0.0f;
                applyCamera();
            }
            // H3.6B-007: the actual atmosphere background shader must leave
            // HDR alpha at 0 while writing RGB, otherwise depth=1 would be
            // mistaken for opaque far geometry. Check against a CPU
            // atmosphere+fog oracle at the screen center.
            black::Scene skyScene;
            auto atmosphere=skyScene.AtmosphereV1();
            atmosphere.enabled=true;
            atmosphere.worldGroundY=-100.0f;
            auto skyWeather=environment;
            skyWeather.fogLayers[0].parameters={
                0.015f,0.0f,0.0f,0.0f,180.0f};
            const bool authored=
                skyScene.SetAtmosphereV1(atmosphere) &&
                skyScene.SetSunAnglesV1(1.57079632679f,0.52359877559f) &&
                skyScene.SetWeatherV1(skyWeather,registry);
            if(!authored) {
                std::cerr<<"H3.6B-007 test sky Scene authoring failed\n";
                result=false;
            } else {
                bool rendered=true;
                for(int frame=0;frame<4;++frame)
                    if(!renderer.Render(skyScene)) {
                        std::cerr<<"H3.6B-007 atmosphere weather frame failed: "
                                 <<renderer.LastError()<<"\n";
                        rendered=false;
                        result=false;
                        break;
                    }
                std::vector<std::uint8_t> pixels;
                if(rendered && renderer.LastVerificationFramePixels(pixels) &&
                   pixels.size()>=std::uint64_t(width)*height*4) {
                    const auto offset=std::uint64_t(height/2)*width*4u+
                                      std::uint64_t(width/2)*4u;
                    const std::array<int,3> actual={
                        pixels[offset],pixels[offset+1],pixels[offset+2]};
                    black::horizon::Float3 radiance{};
                    const auto sun=skyScene.LightingV1().sun;
                    const black::horizon::Float3 planetCamera={
                        0,atmosphere.settings.planetRadiusMeters+100.0f,0};
                    const bool oracle=black::horizon::
                        EvaluateAtmosphereBackgroundRadianceLutApproxV1(
                            atmosphere.settings,sun,planetCamera,
                            {0,0,-1},radiance);
                    if(!oracle) {
                        std::cerr<<"H3.6B-007 sky CPU oracle failed\n";
                        result=false;
                    } else {
                        const float transmission=std::exp(-0.015f*180.0f);
                        const std::array<float,3> source={.13f,.20f,.31f};
                        for(int ch=0;ch<3;++ch) {
                            const float hdr=transmission*
                                (std::max)(0.0f,radiance[ch])+
                                (1.0f-transmission)*source[ch];
                            const float mapped=hdr*4.0f/(1.0f+hdr*4.0f);
                            const int expected=static_cast<int>(
                                std::lround(mapped*255.0f));
                            if(std::abs(actual[ch]-expected)>12) {
                                std::cerr<<"H3.6B-007 sky alpha coverage "
                                         <<"channel="<<ch<<" actual="<<actual[ch]
                                         <<" expected="<<expected<<"\n";
                                result=false;
                            }
                        }
                        std::cout<<"H3.6B-007 native atmosphere sky "
                                 <<"center RGB="<<actual[0]<<","
                                 <<actual[1]<<","<<actual[2]
                                 <<" result="<<(result?"PASS":"FAIL")<<"\n";
                    }
                } else if(rendered) {
                    std::cerr<<"H3.6B-007 sky HDR readback failed\n";
                    result=false;
                }
            }
        }
    }
    DestroyWindow(hwnd);
    std::cout<<"H3.6B-006 live Renderer "<<(vk?"Vulkan":"D3D12")<<" "
             <<(result?"PASS":"FAIL")<<"\n";
    return result?EXIT_SUCCESS:EXIT_FAILURE;
}
