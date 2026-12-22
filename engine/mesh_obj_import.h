#pragma once

#include "mesh.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace black {

enum class ObjImportError : std::uint8_t {
    none,
    ioFailed,
    malformed,
    inconsistentAttributes,
    allocationFailed,
    invalidDependency,
    unsupportedMaterial,
};

struct ObjMaterialSlotV1 {
    std::string name;
    // Null when no MTL defines a legacy usemtl label or for the implicit default.
    std::shared_ptr<const horizon::MaterialAssetV1> asset;
};

struct ObjImportResult {
    ObjImportError error = ObjImportError::none;
    std::uint32_t line = 0;
    // Stable first-use order, indexed by MeshData::triangleMaterialIds.
    // A single resolved material is also set on MeshData::material.
    std::vector<ObjMaterialSlotV1> materialSlots;
    explicit operator bool() const noexcept {
        return error == ObjImportError::none;
    }
};

// Strict first-party Wavefront OBJ ingestion for Black Engine static meshes.
// Supported geometry directives: v, vt, vn, f and usemtl. Polygon faces are
// triangulated deterministically (convex fan or simple concave ear clipping);
// malformed/self-intersecting projections are rejected. Positive and
// relative negative indices are accepted.
// Material names map deterministically to per-triangle IDs in first-use order.
// mtllib supports local lists and quoted/escaped filenames.
// MTL subset: newmtl, Kd, Ke, Ns, Pr, Pm, d/Tr, and PNG maps map_Kd, map_Ke,
// map_Pr, map_Pm and map_d, with optional -clamp on/off. Paths remain within
// the OBJ directory, including symlinks. Packed pairs require equal image
// dimensions and wrap. Scalar images use their red channel. OBJ UV V converts
// from bottom-left when maps are used.
// Multi-material data is returned in materialSlots; the classic mesh renderer
// can bind only one material. Other legacy material directives are ignored.
// The output is updated transactionally only after the complete file validates.
ObjImportResult ImportObjMesh(
    const std::wstring& path,
    MeshData& output,
    std::string& error);

// Load all materials from a standalone MTL, in newmtl declaration order.
// No geometry or UV stream is required. External textures must resolve within
// the library directory. Unsupported texture operations fail explicitly.
// Legacy scalar shading terms without an engine equivalent are ignored.
// On failure, neither output slots nor their assets are replaced.
bool ImportMtlLibrary(const std::wstring& path,
                      std::vector<ObjMaterialSlotV1>& output,
                      std::string& error);

const char* ObjImportErrorMessage(ObjImportError error) noexcept;

} // namespace black
