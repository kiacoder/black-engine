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
// A base-color PNG on UV0 may be embedded or supplied within the asset folder.
// Skinning, morphs, animation, and other texture channels are not imported. Output remains unchanged on any failure.
bool ImportFbxStaticParts(const std::wstring& path,
                          std::vector<ImportedStaticPart>& output, std::string& error);
}
