#pragma once
#include "mesh.h"
#include <string>
namespace black {
struct FbxImportResult {
    bool success = false;
    explicit operator bool() const noexcept { return success; }
};
// Bounded single-mesh FBX static ingress; ASCII/binary parser is pinned ufbx.
// World transforms are baked into right-handed Y-up meter coordinates.
// Skinning, morphs, animation, textured and multi-material meshes are not imported.
FbxImportResult ImportFbxMesh(const std::wstring& path, MeshData& output, std::string& error);
}
