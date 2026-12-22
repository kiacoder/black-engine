#include "asset_import.h"
#include <filesystem>
#include <iostream>

namespace {
int inspect(const std::wstring& path) {
    black::MeshData mesh;
    std::string diagnostic;
    const auto result = black::ImportStaticAsset(path, mesh, diagnostic);
    if (!result) {
        std::cerr << "Import failed: " << diagnostic << '\n';
        return 1;
    }
    std::cout << "Format: " << black::StaticAssetFormatName(result.format)
              << "\nVertices: " << mesh.vertices.size()
              << "\nTriangles: " << mesh.indices.size()/3
              << "\nNormals: " << mesh.normals.size()
              << "\nUVs: " << mesh.texcoords0.size()
              << "\nMaterial IDs: " << mesh.triangleMaterialIds.size()
              << "\nOBJ material slots: " << result.objMaterialSlots.size()
              << "\nSingle mesh material: " << (mesh.material ? "yes" : "no") << '\n';
    return 0;
}
}
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    if (argc != 2) { std::cerr << "Usage: black_asset_inspect <mesh-file>\n"; return 2; }
    return inspect(argv[1]);
}
#else
int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "Usage: black_asset_inspect <mesh-file>\n"; return 2; }
    try { return inspect(std::filesystem::path(argv[1]).wstring()); }
    catch (const std::exception&) { std::cerr << "Unsupported path encoding\n"; return 1; }
}
#endif
