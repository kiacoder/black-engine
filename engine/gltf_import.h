#pragma once

#include "mesh.h"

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
    explicit operator bool() const noexcept {
        return error == GlbImportError::none;
    }
};

// H1.0E.1 strict first-party GLB 2.0 static-mesh + PBR ingress.
//
// Current accepted subset:
// - binary GLB 2.0 with one JSON chunk and one optional BIN chunk;
// - exactly one mesh with exactly one TRIANGLES primitive;
// - POSITION float VEC3, optional NORMAL float VEC3, optional TANGENT float
//   VEC4, optional TEXCOORD_0 float VEC2, and indexed SCALAR
//   UNSIGNED_BYTE/SHORT/INT geometry;
// - one optional metallic-roughness material with baseColorFactor,
//   metallicFactor, roughnessFactor, baseColorTexture, packed
//   metallicRoughnessTexture, tangent-space normalTexture, core emissiveFactor
//   and embedded emissiveTexture on TEXCOORD_0;
// - independent sampler wrapS/wrapT Repeat or ClampToEdge per texture;
// - embedded PNG image.bufferView decode: base color is authored sRGB while
//   metallic/roughness and normal maps are linear data while base color and
//   emissive textures are sRGB. glTF G=roughness, B=metallic, signed finite
//   normalTexture.scale and core linear emissiveFactor are preserved.
//   Encoded payloads are retained transactionally in GlbImportResult.
//
// Deliberately unsupported for this slice: external/data URIs, JPEG decode,
// sparse accessors, normalized/integer vertex attributes, mesh/node
// transforms, multiple primitives/material tables, mirrored repeat,
// Draco/meshopt and texture-transform extensions. Unsupported inputs fail closed.
//
// MeshData and output are updated only after the entire asset validates.
GlbImportResult ImportGlbMeshV1(
    const std::wstring& path,
    MeshData& output,
    std::string& error);

// JSON glTF 2.0 with the same static mesh/PBR subset. One relative local or
// base64 buffer; local PNG, PNG data URI and PNG bufferView textures. External
// paths may not leave the source directory. No network access.
GlbImportResult ImportGltfMeshV1(
    const std::wstring& path, MeshData& output, std::string& error);

const char* GlbImportErrorMessage(GlbImportError error) noexcept;

} // namespace black
