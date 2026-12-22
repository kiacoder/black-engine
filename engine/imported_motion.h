#pragma once
#include "black_math.h"
#include <cstdint>
#include <string>

namespace black {
// CPU node pose metadata. Matrices use Black Engine row-vector convention.
// Geometry matrices include format-specific geometry transforms, if any; local and
// world matrices describe the node itself. Mesh/skin geometry is not decoded.
struct ImportedMotionNodeV1 {
    std::uint32_t sourceId=0;
    std::uint32_t parentIndex=UINT32_MAX;
    std::string name;
    bool mesh=false;
    bool bone=false;
    bool camera=false;
    bool light=false;
    math::Mat4 local;
    math::Mat4 world;
    math::Mat4 geometryWorld;
};
struct ImportedMotionClipV1 {
    std::string name;
    double startSeconds=0;
    double durationSeconds=0;
};

}
