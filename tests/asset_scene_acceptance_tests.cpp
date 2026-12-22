#include "asset_import.h"
#include "gltf_skin_import.h"
#include <cmath>
#include "scene.h"
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>

int main() {
    namespace fs=std::filesystem;
    const auto root=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_parts";
    for (const auto* name:{"panels.glb","panels.gltf","panels.obj","panels.fbx"}) {
        std::vector<black::ImportedStaticPart> parts;
        std::string error;
        if(!black::ImportStaticAssetParts((root/name).wstring(),parts,error)) {
            std::cerr << name << ": " << error << '\n'; return EXIT_FAILURE;
        }
        // Use the same Scene::Add validation as native game/renderer ingress.
        black::Scene scene;
        for(auto& part:parts) {
            auto owner=std::make_shared<const black::MeshData>(std::move(part.mesh));
            auto entity=scene.Add({owner,black::math::Identity()});
            if(!entity||scene.GetMesh(entity)!=owner||!owner->material) {
                std::cerr << name << ": native Scene rejected or lost imported part\n";
                return EXIT_FAILURE;
            }
        }
        if(scene.Size()!=3||scene.Enumerate().size()!=3) return EXIT_FAILURE;
        std::size_t triangles=0;
        for(const auto& entity:scene.Enumerate()) triangles+=entity.instance.mesh->indices.size()/3u;
        if(triangles!=4) return EXIT_FAILURE;
        std::cout << name << ": native Scene accepted all 3 material parts\n";
    }
    // A real Blender sleeve can update the native Scene through immutable
    // CPU-skinned snapshots, keeping entity identity and previous ownership.
    black::GltfSkinSourceV1 rig;
    std::string error;
    if(!rig.Load((root.parent_path()/"interchange_skin/blender_sleeve.glb").wstring(),error)||
       rig.Clips().size()!=1) {std::cerr<<error<<'\n';return EXIT_FAILURE;}
    black::Scene scene;
    std::vector<black::DeformedSkinPartV1> frame;
    if(!rig.DeformRest(frame,error)||frame.size()!=1) return EXIT_FAILURE;
    const auto rest=std::make_shared<const black::MeshData>(std::move(frame[0].worldMesh));
    const auto entity=scene.Add({rest,black::math::Identity()});
    if(!entity) return EXIT_FAILURE;
    auto revision=scene.MeshRevision();
    const auto count=rest->vertices.size();
    for(unsigned tick=0;tick<=60;++tick) {
        const double seconds=rig.Clips()[0].durationSeconds*double(tick)/60;
        if(!rig.SampleDeformed(0,seconds,frame,error)||frame.size()!=1) return EXIT_FAILURE;
        auto next=std::make_shared<const black::MeshData>(std::move(frame[0].worldMesh));
        if(!scene.Update(entity,{next,black::math::Identity()})||scene.GetMesh(entity)!=next||
           scene.Size()!=1||scene.MeshRevision()<=revision||next->vertices.size()!=count||
           next->indices!=rest->indices||!next->jointIndices.empty())
            return EXIT_FAILURE;
        revision=scene.MeshRevision();
    }
    const auto end=scene.GetMesh(entity);
    bool changed=false;
    for(std::size_t i=0;i<count;++i)
        if(std::hypot(double(rest->vertices[i].position[0])-end->vertices[i].position[0],
                      double(rest->vertices[i].position[1])-end->vertices[i].position[1],
                      double(rest->vertices[i].position[2])-end->vertices[i].position[2])>.1)
            changed=true;
    if(!changed) return EXIT_FAILURE;
    std::cout<<"Skinned Blender sleeve: 61 CPU Scene pose updates; stable entity, immutable prior mesh, changed geometry\n";
    return EXIT_SUCCESS;
}
