#include "fbx_import.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

int main() {
    namespace fs = std::filesystem;
    black::MeshData mesh;
    std::string error;
    auto fixture=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_quad/quad.fbx";
    if(!black::ImportFbxMesh(fixture.wstring(),mesh,error)) {
        std::cerr << error << '\n'; return EXIT_FAILURE;
    }
    if(mesh.indices.size()!=6 || mesh.vertices.empty() || mesh.normals.size()!=mesh.vertices.size() ||
       mesh.texcoords0.size()!=mesh.vertices.size() || !mesh.material) return EXIT_FAILURE;
    // A non-FBX file must not mutate the previously imported CPU mesh.
    const auto saved=mesh.material;
    const auto n=mesh.indices.size();
    if(black::ImportFbxMesh((fixture.parent_path()/"quad.obj").wstring(),mesh,error) ||
       mesh.material!=saved || mesh.indices.size()!=n) return EXIT_FAILURE;
    black::MeshData ascii;
    if(!black::ImportFbxMesh((fixture.parent_path()/"triangle_ascii.fbx").wstring(),ascii,error)) {
        std::cerr << error << '\n'; return EXIT_FAILURE;
    }
    if(ascii.vertices.size()!=3 || ascii.indices.size()!=3 || ascii.normals.size()!=3 ||
       !ascii.texcoords0.empty()) return EXIT_FAILURE;
    std::cout << "FBX ASCII and generated normals: PASS\n";
    std::cout << "FBX Blender export and transactional mismatch: PASS\n";
    return EXIT_SUCCESS;
}
