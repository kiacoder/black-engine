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

struct ObjFaceSpanV1 {
    std::uint32_t firstTriangle = 0;
    std::uint32_t triangleCount = 0;
    std::uint32_t objectIndex = 0;
    std::uint32_t groupSetIndex = 0;
};

struct ObjImportResult {
    ObjImportError error = ObjImportError::none;
    std::uint32_t line = 0;
    // Stable first-use order, indexed by MeshData::triangleMaterialIds.
    // A single resolved material is also set on MeshData::material.
    std::vector<ObjMaterialSlotV1> materialSlots;
    // Index zero in either name table is the unnamed default. Consecutive
    // triangles sharing an object and group set form one span.
    std::vector<std::string> objectNames;
    std::vector<std::vector<std::string>> groupSets;
    std::vector<ObjFaceSpanV1> faceSpans;
    explicit operator bool() const noexcept {
        return error == ObjImportError::none;
    }
};

// Strict first-party Wavefront OBJ ingestion for Black Engine static meshes.
// Supported geometry directives: v, vt, vn, f, s, o, g and usemtl. Polygon faces are
// triangulated deterministically (convex fan or simple concave ear clipping);
// malformed/self-intersecting projections are rejected. Positive and
// relative negative indices are accepted. Authored normals are preserved;
// faces without normals use area-weighted generated polygon normals.
// Default/off/0 smoothing is flat; on aliases group 1. Named groups share
// generated normals by source position across UV seams, independently of
// authored-normal faces. Separate faces may omit UVs (unused default entries
// complete the stream when other faces supply UVs); mapped materials require
// UVs on every face using them. Mixed references within one face are rejected.
// The common v x y z r g b extension is preserved as vertex
// RGB in [0,1] (uncolored vertices are white); optional polygon v w is not
// applied as a transform. Named objects/groups are returned as face spans.
// Material names map deterministically to per-triangle IDs in first-use order.
// mtllib supports local lists and quoted/escaped filenames.
// MTL subset: newmtl, Kd, Ke, Ns, Pr, Pm, d/Tr, and PNG/JPEG maps map_Kd, map_Ke,
// map_Pr, map_Pm, map_d and explicit RGB tangent-space norm/normal/map_norm/
// map_normal, with optional -clamp on/off and -bm scale on normal maps. Shared
// planar -s/-o transforms bake into OBJ UVs before origin conversion; material
// seams split vertices when transforms differ. Divergent maps and standalone
// MTL nonidentity transforms are rejected (no native per-map UV stream). The
// normal-mapped triangles get angle-weighted UV derivative tangent frames
// (not a MikkTSpace bake), with mirrored-handedness vertex splits. Invalid
// tangent charts are rejected. Diffuse alpha is multiplied by map_d when
// both are present. Paths remain within
// the OBJ directory, including symlinks. Packed pairs require equal image
// dimensions and wrap. Scalar maps accept -imfchan r/g/b/m/l and -mm base gain; map_d defaults
// to Rec.709 luminance of decoded channels and PBR maps default to red.
// OBJ UV V converts
// from bottom-left when maps are used.
// Multi-material data is returned in materialSlots; the classic mesh renderer
// can bind only one material. Unsupported texture operations and point,
// line or free-form primitive geometry are rejected; other legacy scalar
// shading directives without a native equivalent are ignored.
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
