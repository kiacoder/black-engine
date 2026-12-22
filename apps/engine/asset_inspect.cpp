#include "asset_import.h"
#include <filesystem>
#include <iostream>
#include <string_view>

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

int inspectParts(const std::wstring& path) {
    std::vector<black::ImportedStaticPart> parts;
    std::string diagnostic;
    if (!black::ImportStaticAssetParts(path,parts,diagnostic)) {
        std::cerr << "Import failed: " << diagnostic << '\n';
        return 1;
    }
    std::cout << "Parts: " << parts.size() << '\n';
    std::size_t vertices=0,triangles=0,materials=0;
    for (std::size_t i=0;i<parts.size();++i) {
        const auto& part=parts[i];
        vertices+=part.mesh.vertices.size();
        triangles+=part.mesh.indices.size()/3;
        materials+=part.mesh.material?1u:0u;
        std::cout << "Part " << i << ": " << part.name << ", "
                  << part.mesh.vertices.size() << " vertices, "
                  << part.mesh.indices.size()/3 << " triangles, material="
                  << (part.mesh.material?"yes":"no") << '\n';
    }
    std::cout << "Total vertices: " << vertices << "\nTotal triangles: " << triangles
              << "\nMaterial-bearing parts: " << materials << '\n';
    return 0;
}

int inspectMaterials(const std::wstring& path) {
    std::vector<black::ObjMaterialSlotV1> materials;
    std::string diagnostic;
    auto extension=std::filesystem::path(path).extension().wstring();
    for(auto& c:extension) if(c>=L'A'&&c<=L'Z') c+=L'a'-L'A';
    if(extension!=L".mtl") {
        std::cerr << "Material-library mode requires an MTL file\n"; return 1;
    }
    if(!black::ImportMtlLibrary(path,materials,diagnostic)) {
        std::cerr << "Material import failed: " << diagnostic << '\n'; return 1;
    }
    std::cout << "Materials: " << materials.size() << '\n';
    for(std::size_t i=0;i<materials.size();++i) {
        const auto& item=materials[i];
        std::cout << "Material " << i << ": " << item.name;
        if(item.asset) std::cout << ", base texture=" << item.asset->baseColor.width << 'x'
            << item.asset->baseColor.height << ", emissive texture=" << item.asset->emissive.width
            << 'x' << item.asset->emissive.height << ", metallic/roughness texture="
            << item.asset->metallicRoughness.width << 'x' << item.asset->metallicRoughness.height;
        std::cout << '\n';
    }
    return 0;
}
}
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    if (argc==3 && std::wstring_view(argv[1])==L"--parts") return inspectParts(argv[2]);
    if (argc==3 && std::wstring_view(argv[1])==L"--materials") return inspectMaterials(argv[2]);
    if (argc != 2) { std::cerr << "Usage: black_asset_inspect [--parts|--materials] <asset-file>\n"; return 2; }
    return inspect(argv[1]);
}
#else
int main(int argc, char** argv) {
    if (argc != 2 && !(argc==3 && (std::string_view(argv[1])=="--parts"||std::string_view(argv[1])=="--materials"))) {
        std::cerr << "Usage: black_asset_inspect [--parts|--materials] <asset-file>\n"; return 2;
    }
    try {
        if(argc==3 && std::string_view(argv[1])=="--materials")
            return inspectMaterials(std::filesystem::path(argv[2]).wstring());
        return argc==3?inspectParts(std::filesystem::path(argv[2]).wstring()):
                       inspect(std::filesystem::path(argv[1]).wstring());
    }
    catch (const std::exception&) { std::cerr << "Unsupported path encoding\n"; return 1; }
}
#endif
