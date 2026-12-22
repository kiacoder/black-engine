#pragma once
#include "mesh.h"
#include <span>
#include <string>

namespace black {
// Portable, format-neutral LBS CPU oracle. The joint palette is expressed in
// engine row-vector convention and maps bind-mesh coordinates to world space.
// Successful output is an ordinary static mesh snapshot, with skin streams
// removed so rendering cannot skin the result twice. Input is immutable.
// Singular blended transforms with directional attributes are rejected.
bool DeformSkinMeshWorldV1(const MeshData& bindMesh,
    std::span<const math::Mat4> palette, MeshData& output,std::string& error);
}
