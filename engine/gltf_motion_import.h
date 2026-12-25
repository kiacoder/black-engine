#pragma once
#include "imported_motion.h"
#include "asset_import_parts.h"
#include <cstddef>
#include <memory>
#include <vector>

namespace black {
// Immutable, bounded CPU glTF/GLB transform clips. Retains source node indices;
// no mesh deformation, skinning, morph weights, or GPU playback.
class GltfMotionSourceV1 {
public:
    bool Load(const std::wstring& path, std::string& error);
    const std::vector<ImportedMotionNodeV1>& RestPose() const noexcept;
    const std::vector<ImportedMotionClipV1>& Clips() const noexcept;
    const std::vector<AssetImportWarningV1>& Warnings() const noexcept;
    // Time is relative to clip start (glTF time zero); channels clamp to their
    // endpoints. Invalid requests leave output and loaded document unchanged.
    bool Sample(std::size_t clip, double seconds,
                std::vector<ImportedMotionNodeV1>& output, std::string& error) const;
private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
};
}
