#pragma once
#include "mesh.h"
#include "mesh_obj_import.h"
#include <string>

namespace black {
enum class StaticAssetFormat { unsupported, glb, gltf, obj, fbx };
StaticAssetFormat StaticAssetFormatFromPath(const std::wstring& path);
const char* StaticAssetFormatName(StaticAssetFormat format) noexcept;

// Dispatches the supported static-mesh subsets. MTL is an OBJ dependency,
// not geometry by itself. A failed operation never replaces the output mesh.
struct StaticAssetImportResult {
    StaticAssetFormat format = StaticAssetFormat::unsupported;
    bool success = false;
    // OBJ material IDs index these slots. The renderer currently consumes one
    // mesh material, so callers must retain the table for later material splits.
    std::vector<ObjMaterialSlotV1> objMaterialSlots;
    explicit operator bool() const noexcept { return success; }
};
StaticAssetImportResult ImportStaticAsset(const std::wstring& path, MeshData& output, std::string& error);
}
