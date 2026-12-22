#pragma once
#include "asset_import_parts.h"
#include <string>
namespace black {
struct FbxImportResult {
    bool success = false;
    explicit operator bool() const noexcept { return success; }
};
// Bounded single-mesh FBX static ingress; ASCII/binary parser is pinned ufbx.
// World transforms are baked into right-handed Y-up meter coordinates.
// Use ImportFbxStaticParts for multi-mesh or multi-material files.
FbxImportResult ImportFbxMesh(const std::wstring& path, MeshData& output, std::string& error);
// Imports static mesh instances and splits used material slots into separate parts.
// Single-layer vertex RGB and authored UV0 tangent bases are retained.
// Base-color/emissive/normal UV0 PNG/JPEG textures may be embedded or local.
// Skinning, morphs, animation, extra UV sets, and other texture channels
// are unsupported. Output remains unchanged on any failure.
bool ImportFbxStaticParts(const std::wstring& path,
                          std::vector<ImportedStaticPart>& output, std::string& error);
}
