#pragma once
#include "scene.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <new>
#include <optional>
#include <type_traits>

namespace black::app {
struct MaterialEdit {
    std::array<float,3> color{};
    float metallic=0,roughness=.5f;
    friend bool operator==(const MaterialEdit&,const MaterialEdit&)=default;
};
struct EntityEditSnapshot {
    EntityHandle handle{};
    math::Mat4 world{};
    std::shared_ptr<const MeshData> mesh;
    MaterialEdit material{};
};
struct EntityEdit {
    std::array<float,3> translation{};
    MaterialEdit material{};
};
enum class EditorResult { Applied, Unchanged, Stale, Invalid, Budget };

inline std::optional<EntityEditSnapshot> ReadEntity(const Scene& scene,EntityHandle handle) {
    EntityEditSnapshot result;
    result.handle=handle;
    result.mesh=scene.GetMesh(handle);
    if(!result.mesh||!scene.GetTransform(handle,result.world))return std::nullopt;
    if(const auto& m=result.mesh->material) {
        result.material={{m->baseColorFactor[0],m->baseColorFactor[1],m->baseColorFactor[2]},
                         m->metallicFactor,m->roughnessFactor};
    } else {
        const auto& c=result.mesh->vertices.front().color;
        result.material={{c[0],c[1],c[2]},result.mesh->pbrMetallic,result.mesh->pbrRoughness};
    }
    return result;
}
inline EntityEdit ReadEdit(const EntityEditSnapshot& snapshot) {
    return {{snapshot.world.at(3,0),snapshot.world.at(3,1),snapshot.world.at(3,2)},snapshot.material};
}
inline bool SameOwner(const std::shared_ptr<const MeshData>& a,const std::shared_ptr<const MeshData>& b) {
    return a==b&&!a.owner_before(b)&&!b.owner_before(a);
}
inline bool MaterialCloneWithinBudget(const MeshData& mesh) {
    // A material edit cannot duplicate an arbitrarily large mesh/texture
    // bundle on the UI thread. Transform-only updates never clone assets.
    constexpr std::size_t max=16u*1024u*1024u;
    std::size_t total=0;
    auto add=[&](const auto& values){
        using Vector=std::decay_t<decltype(values)>;
        constexpr auto bytes=sizeof(typename Vector::value_type);
        if(values.size()>(max-total)/bytes)return false;
        total+=values.size()*bytes;return true;
    };
    if(!add(mesh.vertices)||!add(mesh.indices)||!add(mesh.normals)||!add(mesh.tangents)||
       !add(mesh.texcoords0)||!add(mesh.jointIndices)||!add(mesh.jointWeights)||!add(mesh.jointIndices1)||
       !add(mesh.jointWeights1)||!add(mesh.triangleMaterialIds))return false;
    if(const auto& m=mesh.material)
        return add(m->baseColor.rgba)&&add(m->metallicRoughness.rgba)&&add(m->normalMap.rgba)&&add(m->emissive.rgba);
    return true;
}
inline EditorResult ApplyEntityEdit(Scene& scene,const EntityEditSnapshot& before,const EntityEdit& edit) {
    const auto current=ReadEntity(scene,before.handle);
    if(!current||!SameOwner(current->mesh,before.mesh)||current->world.values!=before.world.values)return EditorResult::Stale;
    const auto previous=ReadEdit(before);
    for(float v:edit.translation)if(!std::isfinite(v)||std::abs(v)>1000000.f)return EditorResult::Invalid;
    const bool materialChanged=edit.material!=previous.material;
    const bool transformChanged=edit.translation!=previous.translation;
    if(!materialChanged&&!transformChanged)return EditorResult::Unchanged;
    auto world=before.world;
    for(int i=0;i<3;++i)world.at(3,i)=edit.translation[static_cast<std::size_t>(i)];
    if(!materialChanged)return scene.UpdateTransform(before.handle,world)?EditorResult::Applied:EditorResult::Invalid;
    auto valid=[](float v,float low){return std::isfinite(v)&&v>=low&&v<=1.f;};
    for(float c:edit.material.color)if(!valid(c,0))return EditorResult::Invalid;
    if(!valid(edit.material.metallic,0)||!valid(edit.material.roughness,before.mesh->material?0.f:.045f))return EditorResult::Invalid;
    if(!MaterialCloneWithinBudget(*before.mesh))return EditorResult::Budget;
    try {
        auto mesh=std::make_shared<MeshData>(*before.mesh);
        if(mesh->material){
            auto material=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
            for(unsigned i=0;i<3;++i)material->baseColorFactor[i]=edit.material.color[i];
            material->metallicFactor=edit.material.metallic;
            material->roughnessFactor=edit.material.roughness;
            mesh->material=std::move(material);
        } else {
            // Legacy vertex-color material; only an explicit changed RGB edit
            // replaces the vertex palette, preserving it for factor-only edits.
            if(edit.material.color!=previous.material.color)
                for(auto& v:mesh->vertices)std::copy(edit.material.color.begin(),edit.material.color.end(),v.color);
        }
        mesh->pbrMetallic=edit.material.metallic;
        mesh->pbrRoughness=(std::max)(.045f,edit.material.roughness);
        return scene.Update(before.handle,MeshInstance{mesh,world})?EditorResult::Applied:EditorResult::Invalid;
    } catch(const std::bad_alloc&){return EditorResult::Budget;}
}
struct SkyEdit {
    bool atmosphereEnabled=false;
    float groundY=0;
    float miePhase=.8f;
    friend bool operator==(const SkyEdit&,const SkyEdit&)=default;
};
inline SkyEdit ReadSky(const Scene& scene) {
    const auto& a=scene.AtmosphereV1();
    return {a.enabled,a.worldGroundY,a.settings.miePhaseG};
}
inline EditorResult ApplySkyEdit(Scene& scene,const SkyEdit& before,const SkyEdit& next) {
    if(ReadSky(scene)!=before)return EditorResult::Stale;
    if(before==next)return EditorResult::Unchanged;
    if(!std::isfinite(next.groundY)||std::abs(next.groundY)>1000000.f||
       !std::isfinite(next.miePhase)||next.miePhase<-.99f||next.miePhase>.99f)return EditorResult::Invalid;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=next.atmosphereEnabled;
    atmosphere.worldGroundY=next.groundY;
    atmosphere.settings.miePhaseG=next.miePhase;
    return scene.SetAtmosphereV1(atmosphere)?EditorResult::Applied:EditorResult::Invalid;
}
} // namespace black::app
