#pragma once
// Black-Horizon showcase v1: deliberately separate from the Black-Mesh stress
// geometry, so material/lighting development has a stable visual reference.
#include "mesh.h"
#include "scene.h"
#include "black_horizon_weather_environment.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>

namespace black::showcase {
using Color=std::array<float,3>;
inline bool AddMesh(Scene& scene, std::shared_ptr<MeshData> mesh,
                    float x, float y, float z, EntityHandle* handle=nullptr) {
    MeshInstance instance{std::move(mesh)};
    instance.world.at(3,0)=x;
    instance.world.at(3,1)=y;
    instance.world.at(3,2)=z;
    auto id=scene.Add(std::move(instance));
    if(handle)*handle=id;
    return static_cast<bool>(id);
}

inline std::shared_ptr<MeshData> Sphere(float radius, Color color,
                                       float metallic,float roughness,
                                       std::uint32_t segments=32,
                                       std::uint32_t rings=20) {
    auto mesh=std::make_shared<MeshData>();
    mesh->pbrMetallic=metallic;
    mesh->pbrRoughness=roughness;
    constexpr float pi=3.14159265358979323846f;
    for(std::uint32_t y=0;y<=rings;++y) {
        const float theta=pi*static_cast<float>(y)/rings;
        const float sy=std::cos(theta), sr=std::sin(theta);
        for(std::uint32_t x=0;x<=segments;++x) {
            const float phi=2*pi*static_cast<float>(x)/segments;
            const float nx=sr*std::cos(phi), nz=sr*std::sin(phi);
            mesh->vertices.push_back({{radius*nx,radius*sy,radius*nz},
                                     {color[0],color[1],color[2]}});
            mesh->normals.push_back({nx,sy,nz});
        }
    }
    const auto stride=segments+1;
    for(std::uint32_t y=0;y<rings;++y)for(std::uint32_t x=0;x<segments;++x) {
        const auto a=y*stride+x,b=a+stride,c=a+1,d=b+1;
        // Stable outward winding (GPU face culling may vary by backend).
        mesh->indices.insert(mesh->indices.end(),{a,c,b,c,d,b});
    }
    return mesh;
}

inline std::shared_ptr<MeshData> Box(float sx,float sy,float sz,Color color,
                                    float metallic=0.0f,float roughness=0.85f) {
    auto mesh=std::make_shared<MeshData>();
    mesh->pbrMetallic=metallic;
    mesh->pbrRoughness=roughness;
    const float x=sx/2,y=sy/2,z=sz/2;
    struct Face{Color n;std::array<Color,4> p;};
    const std::array<Face,6> faces{{
        {{1,0,0}, {{{x,-y,-z},{x,-y,z},{x,y,z},{x,y,-z}}}},
        {{-1,0,0}, {{{-x,-y,z},{-x,-y,-z},{-x,y,-z},{-x,y,z}}}},
        {{0,1,0}, {{{-x,y,-z},{x,y,-z},{x,y,z},{-x,y,z}}}},
        {{0,-1,0}, {{{-x,-y,z},{x,-y,z},{x,-y,-z},{-x,-y,-z}}}},
        {{0,0,1}, {{{-x,-y,z},{-x,y,z},{x,y,z},{x,-y,z}}}},
        {{0,0,-1}, {{{x,-y,-z},{x,y,-z},{-x,y,-z},{-x,-y,-z}}}}
    }};
    for(const auto& face:faces) {
        const auto base=static_cast<std::uint32_t>(mesh->vertices.size());
        for(const auto& pos:face.p){
            mesh->vertices.push_back({{pos[0],pos[1],pos[2]},
                                     {color[0],color[1],color[2]}});
            mesh->normals.push_back(face.n);
        }
        mesh->indices.insert(mesh->indices.end(),{base,base+2,base+1,
                                                  base,base+3,base+2});
    }
    return mesh;
}

inline bool Create(Scene& scene,EntityHandle& movable) {
    // Open, restrained stage instead of the visually dominant gray wall.
    // Two low platforms establish a coherent focal area without pretending
    // that shadow mapping or a full studio environment already exists.
    if(!AddMesh(scene,Box(9.7f,.20f,3.45f,{.080f,.103f,.145f}),0,-1.12f,-.20f))
        return false;
    if(!AddMesh(scene,Box(9.25f,.26f,.48f,{.16f,.20f,.26f}),0,-.92f,-1.50f))
        return false;

    // Distinct objects and per-mesh GGX presets (not yet an editor).
    const std::array<Color,5> colors{{
        {{.83f,.16f,.11f}},{{.88f,.47f,.11f}},{{.14f,.48f,.78f}},
        {{.17f,.62f,.44f}},{{.60f,.31f,.76f}}
    }};
    constexpr float metals[5]={0.0f,0.0f,1.0f,1.0f,.40f};
    constexpr float rough[5]={.93f,.16f,.18f,.75f,.43f};
    for(int i=0;i<5;++i){
        const float x=(static_cast<float>(i)-2.0f)*1.77f;
        if(!AddMesh(scene,Box(1.16f,.27f,1.26f,{.28f,.34f,.40f},.12f,.78f),
                    x,-.86f,-.12f)) return false;
        auto sphere=Sphere(.69f,colors[i],metals[i],rough[i],48,30);
        EntityHandle entity{};
        if(!AddMesh(scene,std::move(sphere),x,-.03f,-.12f,&entity)) return false;
        if(i==2)movable=entity;
    }
    // Small lower reference swatches, intentionally subordinate to spheres.
    if(!AddMesh(scene,Box(.48f,.48f,.48f,{.73f,.79f,.83f},0.0f,.50f),
                -4.08f,-.77f,.85f)) return false;
    if(!AddMesh(scene,Box(.48f,.48f,.48f,{.71f,.60f,.36f},.80f,.26f),
                4.08f,-.77f,.85f)) return false;
    return static_cast<bool>(movable);
}
// H3.6B-011: an open geometric depth gallery for inspecting real fog
// volumes. No terrain or sky-masking workaround. The thin individual
// pedestals and columns are visible reference geometry.
inline horizon::WeatherEnvironmentV1 LocalFogWeather(bool enabled=true) {
    horizon::WeatherEnvironmentV1 weather{};
    auto add=[&](const char* id,float density,float falloff,
                 horizon::Float3 origin,horizon::Float3 lo,horizon::Float3 hi) {
        horizon::FogLayerV1 layer{};
        layer.id=id;
        layer.enabled=enabled;
        layer.modelId="fog.height.exp";
        layer.parameters={density,falloff,0.f,0.f,100.f};
        layer.placement.originMeters=origin;
        layer.placement.bounded=true;
        layer.placement.localMinMeters=lo;
        layer.placement.localMaxMeters=hi;
        weather.fogLayers.push_back(std::move(layer));
    };
    add("west_bank",.045f,.16f,{-3,0,-13},{-6,-3,-12},{6,5,12});
    add("east_bank",.035f,.09f,{3,0,-22},{-6,-3,-13},{6,6,13});
    return weather;
}

inline bool CreateLocalFogGallery(Scene& scene,EntityHandle& movable) {
    constexpr std::array<Color,4> colors{{
        {{.76f,.20f,.12f}},{{.13f,.48f,.78f}},
        {{.85f,.52f,.15f}},{{.25f,.68f,.42f}}
    }};
    constexpr float depths[]={0.f,-8.f,-17.f,-29.f,-42.f};
    for(int row=0;row<5;++row) {
        const float z=depths[row];
        for(int lane=0;lane<3;++lane) {
            const float x=(float(lane)-1.f)*4.2f;
            if(!AddMesh(scene,Box(2.4f,.32f,2.4f,{.28f,.31f,.35f}),
                        x,-.16f,z))return false;
            EntityHandle id{};
            const float height=2.0f+.45f*float((row+lane)%3);
            if(!AddMesh(scene,Box(1.25f,height,1.25f,colors[(row+lane)%4],0.f,.72f),
                        x,height*.5f,z,&id))return false;
            if(row==0 && lane==1)movable=id;
            if(!AddMesh(scene,Sphere(.43f,{.72f,.74f,.78f},0.f,.55f,24,14),
                        x,height+.43f,z))return false;
        }
    }
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=2.4f;
    light.environment.ambientRadiance={.12f,.16f,.22f};
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=true;
    atmosphere.worldGroundY=-2.0f;
    auto registry=horizon::MakeBuiltinWeatherRegistryV1();
    return movable && scene.SetLightingV1(light) &&
        scene.SetAtmosphereV1(atmosphere) && scene.SetSunAnglesV1(.55f,.72f) &&
        scene.SetWeatherV1(LocalFogWeather(),registry);
}
} // namespace black::showcase
