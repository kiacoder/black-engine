#pragma once

#include "asset_import_parts.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace black {

enum class GlbImportError : std::uint8_t {
    none,
    ioFailed,
    malformedContainer,
    malformedJson,
    unsupportedFeature,
    invalidReference,
    inconsistentAttributes,
    allocationFailed,
};

struct GlbEmbeddedImageV1 {
    // H1.0C retains the original encoded embedded payload for diagnostics and
    // deterministic ownership while supported PNG data is also decoded into
    // immutable MaterialImageRgba8V1 assets.
    std::string mimeType;
    std::vector<std::uint8_t> bytes;
    explicit operator bool() const noexcept { return !bytes.empty(); }
};

struct GlbImportResult {
    GlbImportError error = GlbImportError::none;
    std::size_t byteOffset = 0;
    GlbEmbeddedImageV1 baseColorImage;
    GlbEmbeddedImageV1 metallicRoughnessImage;
    GlbEmbeddedImageV1 normalImage;
    GlbEmbeddedImageV1 emissiveImage;
    std::vector<AssetImportWarningV1> warnings;
    explicit operator bool() const noexcept {
        return error == GlbImportError::none;
    }
};

// H1.0E.1 strict first-party GLB 2.0 static-mesh + PBR ingress.
//
// Current accepted subset:
// - binary GLB 2.0 with one well-formed UTF-8 JSON chunk and an optional first embedded BIN;
//   additional buffers may use bounded local files or base64 data URIs;
// - exactly one mesh with exactly one TRIANGLES primitive;
// - POSITION float VEC3, optional NORMAL float VEC3, optional TANGENT float
//   VEC4, optional TEXCOORD_0 float or normalized unsigned VEC2, and indexed SCALAR
//   UNSIGNED_BYTE/SHORT/INT geometry; optional sparse overlays (including
//   implicit zero bases) for those supported accessor streams;
// - COLOR_0: FLOAT or normalized U8/U16 VEC3 or VEC4 with alpha 1;
//   RGB is retained in MeshVertex, mutually exclusive with custom _BLACK_AO;
// - one optional metallic-roughness material with baseColorFactor,
//   metallicFactor, roughnessFactor, baseColorTexture, packed
//   metallicRoughnessTexture, tangent-space normalTexture, core emissiveFactor
//   and emissiveTexture on one effective UV chart. KHR_texture_transform
//   and core textureInfo can select TEXCOORD_0/1. The extension supports
//   shared scale/rotation/offset with TEXCOORD_0/1 override and
//   validated core fallback. Baked UVs retain the chosen chart; divergent
//   per-map transforms and unrelated additional UV sets are rejected;
// - independent sampler wrapS/wrapT Repeat or ClampToEdge per texture;
// - PNG/JPEG image.bufferView, relative local URI, or data URI decode: base color is authored sRGB while
//   metallic/roughness and normal maps are linear data while base color and
//   emissive textures are sRGB. glTF G=roughness, B=metallic, signed finite
//   normalTexture.scale and core linear emissiveFactor are preserved.
//   Encoded payloads are retained transactionally in GlbImportResult.
//
// Deliberately unsupported for this slice:
// Single-mesh API does not expose editable mesh/node hierarchies or multiple
// primitive/material tables; the static-parts API below covers scene parts.
// Mirrored repeat, Draco/meshopt, per-map UV charts and unimplemented
// extensions fail closed. KHR_mesh_quantization supported integer
// attribute forms are decoded by the common primitive path.
//
// MeshData and output are updated only after the entire asset validates.
GlbImportResult ImportGlbMeshV1(
    const std::wstring& path,
    MeshData& output,
    std::string& error);

// JSON glTF 2.0 with the same static mesh/PBR subset. Relative local or
// base64 buffers; local, data URI and bufferView PNG/JPEG textures. External
// paths may not leave the source directory. No network access.
GlbImportResult ImportGltfMeshV1(
    const std::wstring& path, MeshData& output, std::string& error);

// For transform animation use GltfMotionSourceV1 in gltf_motion_import.h.
// Static scene ingress: selected scene (or first scene), with world transforms
// baked into one MeshData per node/primitive. Sequential indices are generated
// for non-indexed triangle primitives. The PBR subset still applies. A failed
// scene never changes output.
bool ImportGltfStaticParts(const std::wstring& path,
    std::vector<ImportedStaticPart>& output,std::string& error,
    std::vector<AssetImportWarningV1>* warnings=nullptr);

const char* GlbImportErrorMessage(GlbImportError error) noexcept;

} // namespace black
