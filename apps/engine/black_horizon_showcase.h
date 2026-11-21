#pragma once
// Black-Horizon showcase v1: deliberately separate from the Black-Mesh stress
// geometry, so material/lighting development has a stable visual reference.
#include "mesh.h"
#include "scene.h"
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
} // namespace black::showcase
