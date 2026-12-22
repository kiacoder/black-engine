#pragma once
#include "mesh.h"
#include "imported_motion.h"
#include <span>
#include <string>

namespace black {
// Format-neutral palette builder: joints index the supplied pose vector,
// inverseBind is in the same palette order. Row-vector inverseBind * world.
bool BuildSkinPaletteWorldV1(std::span<const ImportedMotionNodeV1> pose,
    std::span<const std::uint32_t> joints,std::span<const math::Mat4> inverseBind,
    std::vector<math::Mat4>& palette,std::string& error);

// Portable, format-neutral LBS CPU oracle. The joint palette is expressed in
// engine row-vector convention and maps bind-mesh coordinates to world space.
// Successful output is an ordinary static mesh snapshot, with skin streams
// removed so rendering cannot skin the result twice. Input is immutable.
// Singular blended transforms with directional attributes are rejected.
bool DeformSkinMeshWorldV1(const MeshData& bindMesh,
    std::span<const math::Mat4> palette, MeshData& output,std::string& error);
}
