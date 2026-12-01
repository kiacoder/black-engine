// Project Horizon initial native screenshot harness (not the editor).
#include "renderer.h"
#include "scene.h"
#include "gltf_import.h"
#include "rhi_test_common.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <memory>
using namespace black;
int wmain(int argc,wchar_t**argv){
    if(argc!=5&&argc!=7)return 2;
    const auto root=std::filesystem::path(argv[1]),out=std::filesystem::path(argv[2]);
    const bool vk=std::wstring(argv[3])==L"vulkan";
    const bool fog=std::wstring(argv[4])==L"mist";
    const std::wstring camera=argc==7?argv[5]:L"wide",sun=argc==7?argv[6]:L"day";
    if((camera!=L"wide"&&camera!=L"aerial"&&camera!=L"ground")||(sun!=L"day"&&sun!=L"sunset"))return 2;
    constexpr unsigned w=1280,h=720;
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    auto hwnd=rhi_test::CreateHiddenWindow(L"Project Horizon native capture");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
    RendererOptionsV1 options{RendererProfileV1::NativeHorizonV1,true,true};
    if(!r.Initialize(hwnd,w,h,vk?rhi::Api::Vulkan:rhi::Api::Direct3D,options)){std::cerr<<r.LastError();return 1;}
    Scene scene;
    auto load=[&](const wchar_t* path,bool textured){
        auto m=std::make_shared<MeshData>();std::string error;
        const auto imported=ImportGlbMeshV1((root/path).wstring(),*m,error);
        if(!imported||!m->material||m->normals.size()!=m->vertices.size()||m->texcoords0.size()!=m->vertices.size()||
           m->tangents.size()!=m->vertices.size()){std::cerr<<"Import failed: "<<error<<"\n";return std::shared_ptr<MeshData>{};}
        if(textured&&(!m->material->baseColor.width||!m->material->normalMap.width||!m->material->metallicRoughness.width)){
            std::cerr<<"Texture ingress failed\n";return std::shared_ptr<MeshData>{};}
        // The native shadow profile uses ordinary opaque textured PBR.
        if(!m->material->baseColor.width){
            auto material=std::make_shared<horizon::MaterialAssetV1>(*m->material);
            material->baseColor={1,1,horizon::ColorEncodingV1::SRGB,{255,255,255,255}};
            m->material=material;
        }
        std::cout<<"import triangles="<<m->indices.size()/3<<" textures="<<textured<<"\n";return m;
    };
    auto terrain=load(L"textured/v03_terrain/asset.glb",true);
    auto rock=load(L"textured/v03_rock/asset.glb",true);
    if(!terrain||!rock)return 1;
    // Retile the generated maps over the terrain, keeping the source GLB unchanged.
    for(auto& uv:terrain->texcoords0){uv[0]*=5;uv[1]*=5;}
    auto add=[&](const std::shared_ptr<MeshData>& m,float x,float y,float z,float scale=1){
        MeshInstance i{m};i.world=math::Identity();i.world.at(0,0)=i.world.at(1,1)=i.world.at(2,2)=scale;
        i.world.at(3,0)=x;i.world.at(3,1)=y;i.world.at(3,2)=z;return bool(scene.Add(i));
    };
    // Fit a simple level pad over the highest terrain under the station footprint.
    float platform=0;
    for(const auto& v:terrain->vertices)if(std::abs(v.position[0])<12&&std::abs(v.position[2])<19)platform=(std::max)(platform,v.position[1]);
    // Blend to a flat foundation over the station footprint.
    for(auto& v:terrain->vertices){
        float f=std::clamp((std::max)(std::abs(v.position[0])/12.f,std::abs(v.position[2])/19.f)-1.f,0.f,1.f);
        v.position[1]=platform+(v.position[1]-platform)*f;
    }
    // Rebuild smooth area-weighted normals after the pad deformation,
    // and re-orthogonalize the tangent to the new normal.
    terrain->normals.assign(terrain->vertices.size(),{0,0,0});
    for(std::size_t t=0;t<terrain->indices.size();t+=3){
        const auto a=terrain->indices[t],b=terrain->indices[t+1],c=terrain->indices[t+2];
        const auto& x=terrain->vertices[a].position;const auto& y=terrain->vertices[b].position;const auto& z=terrain->vertices[c].position;
        const float u[3]={y[0]-x[0],y[1]-x[1],y[2]-x[2]},v[3]={z[0]-x[0],z[1]-x[1],z[2]-x[2]};
        const float cross[3]={u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
        for(auto i:{a,b,c})for(unsigned k=0;k<3;++k)terrain->normals[i][k]+=cross[k];
    }
    for(std::size_t i=0;i<terrain->normals.size();++i){
        auto& n=terrain->normals[i];const float len=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
        if(len<=0)return 1;for(auto& v:n)v/=len;
        auto& t=terrain->tangents[i];float dot=t[0]*n[0]+t[1]*n[1]+t[2]*n[2];
        for(unsigned k=0;k<3;++k)t[k]-=dot*n[k];
        const float l=std::sqrt(t[0]*t[0]+t[1]*t[1]+t[2]*t[2]);
        if(l<=0)return 1;for(unsigned k=0;k<3;++k)t[k]/=l;
    }
    auto terrainMat=std::make_shared<horizon::MaterialAssetV1>(*terrain->material);
    terrainMat->normalScale=.35f;terrain->material=terrainMat;
    if(!add(terrain,0,0,0))return 1;
    for(auto path:{L"architecture/v02_357d2cf4/shell.glb",L"architecture/v02_357d2cf4/frame.glb",L"architecture/v02_357d2cf4/panels.glb"}){
        auto m=load(path,false);if(!m||!add(m,0,platform,0))return 1;
    }
    for(unsigned i=0;i<20;++i){
        const float a=float(i)*2.399963f,x=std::cos(a)*(24+float(i%5)*3),z=std::sin(a)*(24+float(i%5)*3);
        float distance=1e20f,y=0;for(const auto& v:terrain->vertices){
            const float dx=v.position[0]-x,dz=v.position[2]-z,dd=dx*dx+dz*dz;
            if(dd<distance){distance=dd;y=v.position[1];}
        }
        if(!add(rock,x,y-.5f,z,.55f+float(i%4)*.35f))return 1;
    }
    auto atmosphere=scene.AtmosphereV1();atmosphere.enabled=true;
    auto lighting=scene.LightingV1();lighting.sun.enabled=true;lighting.sun.directional.directionToLight=sun==L"day"?horizon::Float3{.6f,.64f,.47999999f}:horizon::Float3{.8f,.25f,.5454356f};
    lighting.sun.directional.illuminanceLux=sun==L"day"?28.f:20.f;
    lighting.sun.directional.color=sun==L"day"?horizon::Float3{1,.96f,.88f}:horizon::Float3{1,.68f,.38f};
    if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(lighting))return 1;
    if(fog){
        horizon::WeatherEnvironmentV1 weather;horizon::FogLayerV1 layer;
        layer.id="valley";layer.enabled=true;layer.modelId="fog.height.exp";layer.parameters={.012f,.035f,0,0,1000};
        weather.fogLayers.push_back(layer);
        if(!scene.SetWeatherV1(weather,horizon::MakeBuiltinWeatherRegistryV1()))return 1;
    }
    r.SetProjection(math::PerspectiveFovRH(.85f,float(w)/h,.2f,100000));
    const math::Vec3 eye=camera==L"aerial"?math::Vec3{50,platform+55,50}:camera==L"ground"?math::Vec3{27,platform+5,26}:math::Vec3{40,platform+14,45};
    r.SetView(math::LookAtRH(eye,{0,platform+3,0},{0,1,0}));
    std::vector<std::uint8_t> rgba,hdr;
    if(!r.Render(scene)||!r.LastVerificationFramePixels(rgba)||!r.LastVerificationLinearHdrV1(hdr)||rgba.size()!=w*h*4||hdr.size()!=w*h*8){std::cerr<<r.LastError();return 1;}
    auto d=r.Diagnostics();if(!d.nativeHorizonProfile||!d.atmosphereEnabled||!d.blackHorizonLitDrawCalls)return 1;
    std::ofstream f(out,std::ios::binary);f.write(reinterpret_cast<const char*>(rgba.data()),rgba.size());
    std::cout<<"HORIZON "<<w<<"x"<<h<<" lit_draws="<<d.blackHorizonLitDrawCalls<<" shadow_draws="<<d.sunShadowDraws<<" pages="<<d.sunClipmapPagesDrawn<<" platform="<<platform<<" fog="<<fog<<"\n";
    return f?0:1;
}
