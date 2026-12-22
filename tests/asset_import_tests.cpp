#include "asset_import.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <limits>
#include <string>

int main() {
    namespace fs = std::filesystem;
    const auto root = fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_quad";
    int failures = 0;
    for (const auto* name : {"quad.glb","quad.gltf","quad.obj","quad.fbx"}) {
        black::MeshData mesh;
        std::string error;
        auto result = black::ImportStaticAsset((root/name).wstring(), mesh, error);
        if (!result) {
            std::cerr << name << ": " << error << '\n';
            ++failures; continue;
        }
        float low[3]{INFINITY,INFINITY,INFINITY};
        float high[3]{-INFINITY,-INFINITY,-INFINITY};
        for (const auto& v : mesh.vertices) for (int i=0;i<3;++i) {
            low[i] = std::min(low[i], v.position[i]);
            high[i] = std::max(high[i], v.position[i]);
        }
        const bool geometry = mesh.indices.size()==6 &&
            std::abs(low[0])<0.001f && std::abs(high[0]-2)<0.001f &&
            std::abs(low[1])<0.001f && std::abs(high[1])<0.001f &&
            std::abs(low[2]+1)<0.001f && std::abs(high[2])<0.001f;
        const bool streams = mesh.normals.size()==mesh.vertices.size() &&
            mesh.texcoords0.size()==mesh.vertices.size();
        bool orientation=streams;
        if (streams) for (const auto& normal:mesh.normals)
            orientation=orientation && std::abs(normal[0])<0.001f &&
                std::abs(normal[1]-1)<0.001f && std::abs(normal[2])<0.001f;
        if (!geometry || !streams || !orientation || !mesh.material) {
            std::cerr << name << ": mismatch " << mesh.vertices.size() << " vertices "
                      << mesh.indices.size()/3 << " triangles bounds "
                      << low[0] << ',' << low[1] << ',' << low[2] << " to "
                      << high[0] << ',' << high[1] << ',' << high[2]
                      << " normals=" << mesh.normals.size()
                      << " UVs=" << mesh.texcoords0.size()
                      << " material=" << bool(mesh.material) << '\n';
            ++failures;
        } else std::cout << name << ": 2x1 meters, two triangles, normals, UVs and material\n";
        // Wrong extension must not mutate a previously loaded mesh.
        const auto count=mesh.vertices.size(), indices=mesh.indices.size();
        const auto material=mesh.material;
        if (black::ImportStaticAsset((root/"quad.mtl").wstring(), mesh,error) ||
            mesh.vertices.size()!=count || mesh.indices.size()!=indices || mesh.material!=material)
            ++failures;
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
