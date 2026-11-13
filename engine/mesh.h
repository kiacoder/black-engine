#pragma once

#include "black_math.h"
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
struct MeshData {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint32_t> indices;
};

// Instances retain shared CPU mesh data; GPU resources are owned separately by the renderer.
struct MeshInstance {
    std::shared_ptr<const MeshData> mesh;
    math::Mat4 world = math::Identity();
};

} // namespace black
