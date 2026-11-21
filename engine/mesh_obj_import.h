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
};

struct ObjImportResult {
    ObjImportError error = ObjImportError::none;
    std::uint32_t line = 0;
    explicit operator bool() const noexcept {
        return error == ObjImportError::none;
    }
};

// Strict first-party Wavefront OBJ ingestion for Black Engine static meshes.
// Supported geometry directives: v, vt, vn, f and usemtl. Polygon faces are
// fan-triangulated; positive and relative negative indices are accepted.
// Material names map deterministically to per-triangle IDs in first-use order.
// Unknown non-geometry directives (o/g/s/mtllib/etc.) are ignored.
// The output is updated transactionally only after the complete file validates.
ObjImportResult ImportObjMesh(
    const std::wstring& path,
    MeshData& output,
    std::string& error);

const char* ObjImportErrorMessage(ObjImportError error) noexcept;

} // namespace black
