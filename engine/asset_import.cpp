#include "asset_import.h"
#include "fbx_import.h"
#include "gltf_import.h"
#include "mesh_obj_import.h"

#include <filesystem>
#include <cmath>
#include <exception>
#include <utility>
namespace black {
StaticAssetFormat StaticAssetFormatFromPath(const std::wstring& path) {
    auto ext = std::filesystem::path(path).extension().wstring();
    for (auto& ch : ext) if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
    if (ext == L".glb") return StaticAssetFormat::glb;
    if (ext == L".gltf") return StaticAssetFormat::gltf;
    if (ext == L".obj") return StaticAssetFormat::obj;
    if (ext == L".fbx") return StaticAssetFormat::fbx;
    return StaticAssetFormat::unsupported;
}
const char* StaticAssetFormatName(StaticAssetFormat format) noexcept {
    switch (format) {
    case StaticAssetFormat::glb: return "GLB";
    case StaticAssetFormat::gltf: return "glTF";
    case StaticAssetFormat::obj: return "OBJ";
    case StaticAssetFormat::fbx: return "FBX";
    default: return "unsupported";
    }
}
StaticAssetImportResult ImportStaticAsset(const std::wstring& path, MeshData& output, std::string& error) {
    StaticAssetImportResult result;
    try {
        MeshData candidate;
        bool ok = false;
        result.format = StaticAssetFormatFromPath(path);
        switch (result.format) {
        case StaticAssetFormat::glb: ok = static_cast<bool>(ImportGlbMeshV1(path, candidate, error)); break;
        case StaticAssetFormat::gltf: ok = static_cast<bool>(ImportGltfMeshV1(path, candidate, error)); break;
        case StaticAssetFormat::obj: {
            auto imported = ImportObjMesh(path, candidate, error);
            ok = static_cast<bool>(imported);
            if (ok) result.objMaterialSlots = std::move(imported.materialSlots);
            break;
        }
        case StaticAssetFormat::fbx: ok = static_cast<bool>(ImportFbxMesh(path, candidate, error)); break;
        default: error = "Unsupported static asset extension; MTL is loaded through OBJ"; return {};
        }
        if (!ok) return {};
        if (candidate.vertices.empty() || candidate.indices.empty() ||
            candidate.indices.size() % 3 || !ValidateMeshAttributeStreams(candidate)) {
            error = "Invalid imported mesh streams"; return {};
        }
        for (const auto& vertex : candidate.vertices) {
            for (float v : vertex.position) if (!std::isfinite(v)) {
                error = "Nonfinite position"; return {};
            }
            for (float v : vertex.color) if (!std::isfinite(v)) {
                error = "Nonfinite vertex color"; return {};
            }
        }
        for (auto index : candidate.indices) {
            if (index >= candidate.vertices.size()) { error = "Invalid imported index"; return {}; }
        }
        output = std::move(candidate);
        error.clear();
        result.success = true;
        return result;
    } catch (const std::exception&) {
        error = "Asset import failed while reading or allocating the asset";
        return {};
    }
}
}
