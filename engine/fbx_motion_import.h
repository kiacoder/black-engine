#pragma once
#include "imported_motion.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace black {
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
