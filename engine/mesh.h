#pragma once

#include "black_math.h"
#include "material_asset.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace black {

struct MeshVertex {
    float position[3];
    float color[3];
};

// CPU mesh data. Contract (deliberate, enforced by Scene::ValidateMeshData and
// the renderer's upload path): indexed triangle lists only — indices must be
// present, divisible by three, and in bounds; non-indexed meshes are rejected
// before they can reach the GPU. Supporting non-indexed rendering is a future
// decision and must be made explicitly in both the scene and renderer paths.
using MeshNormal = std::array<float, 3>;
using MeshTangent = std::array<float, 4>; // xyz direction + handedness in w.
using MeshTexcoord = std::array<float, 2>;
using MeshJointIndices = std::array<std::uint16_t, 4>;
using MeshJointWeights = std::array<float, 4>;

struct MeshData {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint32_t> indices;

    // Optional production attributes are sidecar streams so the renderer's
    // established 24-byte position+color MeshVertex ABI remains stable.
    // A present vertex stream must have exactly vertices.size() entries.
    // Material IDs are per triangle and must match indices.size()/3.
    std::vector<MeshNormal> normals;
    std::vector<MeshTangent> tangents;
    std::vector<MeshTexcoord> texcoords0;
    // Optional linear-blend-skinning input, four to eight influences.
    // The primary pair is vertex-aligned and required for the optional second
    // pair. All present weights sum jointly to one per vertex. A second pair
    // with zero weight is valid; indices remain palette-checked at deformation.
    std::vector<MeshJointIndices> jointIndices;
    std::vector<MeshJointWeights> jointWeights;
    std::vector<std::uint32_t> triangleMaterialIds;

    // BH-001D.2: one optional PBR material per mesh owner for the classic
    // showcase path. Later material tables can supersede these defaults.
    float pbrMetallic = 0.0f;
    float pbrRoughness = 0.78f;
    // H1.0B.3: stable optional authored material input associated with
    // this immutable mesh owner. No GPU upload or shader use is implied yet.
    std::shared_ptr<const horizon::MaterialAssetV1> material;

    // Secondary four-slot stream appended to retain existing field order.
    std::vector<MeshJointIndices> jointIndices1;
    std::vector<MeshJointWeights> jointWeights1;
    // USD classicLinear normals blend individual inverse-transpose matrices.
    bool jointInverseTransposeNormals=false;
    // Native rigid dual-quaternion palette, not the LBS normal policy.
    bool dualQuaternionSkinning=false;
};

inline bool ValidateMeshAttributeStreams(const MeshData& mesh) noexcept {
    if (!std::isfinite(mesh.pbrMetallic) || mesh.pbrMetallic < 0.0f || mesh.pbrMetallic > 1.0f ||
        !std::isfinite(mesh.pbrRoughness) || mesh.pbrRoughness < 0.045f || mesh.pbrRoughness > 1.0f)
        return false;
    if (mesh.material && !horizon::ValidateMaterialAssetV1(*mesh.material))
        return false;
    const auto vertexCount = mesh.vertices.size();
    const auto validVertexStream = [vertexCount](std::size_t size) {
        return size == 0 || size == vertexCount;
    };
    if (!validVertexStream(mesh.normals.size()) ||
        !validVertexStream(mesh.tangents.size()) ||
        !validVertexStream(mesh.texcoords0.size()) ||
        !validVertexStream(mesh.jointIndices.size()) ||
        !validVertexStream(mesh.jointWeights.size()) ||
        !validVertexStream(mesh.jointIndices1.size()) ||
        !validVertexStream(mesh.jointWeights1.size()))
        return false;
    // H1.0D.1 bounded normal-map path currently requires authored tangent
    // basis input. glTF recommends MikkTSpace generation when TANGENT is
    // absent; generation is a later gate rather than silently guessing here.
    if (mesh.material && mesh.material->normalMap.width &&
        (mesh.normals.size()!=vertexCount ||
         mesh.tangents.size()!=vertexCount ||
         mesh.texcoords0.size()!=vertexCount))
        return false;
    if (mesh.jointInverseTransposeNormals && (mesh.jointIndices.empty() || mesh.normals.empty())) return false;
    if (mesh.dualQuaternionSkinning && (mesh.jointIndices.empty() || mesh.jointInverseTransposeNormals)) return false;
    if (mesh.jointIndices.empty() != mesh.jointWeights.empty() ||
        mesh.jointIndices1.empty() != mesh.jointWeights1.empty() ||
        (!mesh.jointIndices1.empty() && mesh.jointIndices.empty())) return false;
    if (!mesh.triangleMaterialIds.empty()) {
        if (mesh.indices.size() % 3 != 0 ||
            mesh.triangleMaterialIds.size() != mesh.indices.size() / 3)
            return false;
    }
    for (const auto& normal : mesh.normals)
        for (float value : normal)
            if (!std::isfinite(value)) return false;
    for (const auto& tangent : mesh.tangents)
        for (float value : tangent)
            if (!std::isfinite(value)) return false;
    for (const auto& uv : mesh.texcoords0)
        for (float value : uv)
            if (!std::isfinite(value)) return false;
    for (std::size_t i = 0; i < mesh.jointWeights.size(); ++i) {
        double sum = 0.0;
        const auto add = [&](const MeshJointWeights& weights) {
            for (float value : weights) {
                if (!std::isfinite(value) || value < 0.0f || value > 1.0f) return false;
                sum += value;
            }
            return true;
        };
        if (!add(mesh.jointWeights[i]) ||
            (!mesh.jointWeights1.empty() && !add(mesh.jointWeights1[i])) ||
            !std::isfinite(sum) || std::abs(sum - 1.0) > 1.0e-4) return false;
    }
    return true;
}

// Instances retain shared CPU mesh data; GPU resources are owned separately by the renderer.
struct MeshInstance {
    std::shared_ptr<const MeshData> mesh;
    math::Mat4 world = math::Identity();
};

} // namespace black
