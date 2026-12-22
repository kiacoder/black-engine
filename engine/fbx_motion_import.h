#pragma once
#include "black_math.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace black {
// CPU node pose metadata. Matrices use Black Engine row-vector convention.
// Geometry matrices include the FBX per-node geometric transform; local and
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

// Retains a bounded, read-only native FBX document and evaluates authored
// node-transform animation without loading external resources. No geometry
// skinning, morph evaluation, GPU playback or editable animation is implied.
class FbxMotionSourceV1 {
public:
    bool Load(const std::wstring& path, std::string& error);
    const std::vector<ImportedMotionNodeV1>& RestPose() const noexcept;
    const std::vector<ImportedMotionClipV1>& Clips() const noexcept;
    // seconds is time relative to the selected clip's start (inclusive).
    // Invalid requests and decode failures leave output unchanged.
    bool Sample(std::size_t clip, double seconds,
                std::vector<ImportedMotionNodeV1>& output, std::string& error) const;
private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
};
}
