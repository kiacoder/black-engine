#pragma once
#include "asset_import_parts.h"
#include "mesh_obj_import.h"
#include <string>

namespace black {
enum class StaticAssetFormat { unsupported, glb, gltf, obj, fbx };
// Route discovery, not a capability claim from file extension alone.
enum class AssetInterchangeRouteV1 { Unsupported, NativeStaticOrRig, NativeMaterialLibrary,
    OpenUsdSdkBridge, BlenderTrustedLocalBridge, AlembicOptionalSDK, NativeCookedCharacter, NativeGeometryCache };
struct AssetRouteInfoV1 {
    AssetInterchangeRouteV1 route=AssetInterchangeRouteV1::Unsupported;
    const char* family="Unsupported";
    const char* entryPoint="No supported route";
};
AssetRouteInfoV1 DiscoverAssetRouteV1(const std::wstring& path);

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
    std::vector<std::string> objObjectNames;
    std::vector<std::vector<std::string>> objGroupSets;
    std::vector<ObjFaceSpanV1> objFaceSpans;
    std::vector<AssetImportWarningV1> warnings;
    explicit operator bool() const noexcept { return success; }
};
StaticAssetImportResult ImportStaticAsset(const std::wstring& path, MeshData& output, std::string& error);
// Multi-part static ingress. Every successfully imported part is one
// independently renderable indexed mesh with its own immutable material.
// Output is transactional across the whole file, not just individual parts.
bool ImportStaticAssetParts(const std::wstring& path, std::vector<ImportedStaticPart>& output, std::string& error,
                            std::vector<AssetImportWarningV1>* warnings=nullptr);
}
