#include "asset_import.h"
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
    return EXIT_SUCCESS;
}
