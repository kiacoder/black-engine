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
