#pragma once

#include "mesh.h"

#include <cstdint>
#include <string>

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
// fan-triangulated; positive and relative negative indices are accepted.
// Material names map deterministically to per-triangle IDs in first-use order.
// mtllib resolves one local path per directive (repeat for multiple libraries).
// MTL subset: newmtl, Kd, Ke, Ns, Pr, Pm, d/Tr, and PNG map_Kd with optional
// -clamp on/off. Paths remain within the OBJ directory, including symlinks.
// OBJ UV V is converted from bottom-left when a diffuse texture is used.
// Multi-material data is returned in materialSlots; the classic mesh renderer
// can bind only one material. Other legacy material directives are ignored.
// The output is updated transactionally only after the complete file validates.
ObjImportResult ImportObjMesh(
    const std::wstring& path,
    MeshData& output,
    std::string& error);

const char* ObjImportErrorMessage(ObjImportError error) noexcept;

} // namespace black
