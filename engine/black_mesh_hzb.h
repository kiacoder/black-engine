#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace black::mesh {

// Black Engine currently renders depth as forward-Z: near=0, far=1, clear=1,
// with LESS testing. A conservative HZB therefore reduces 2x2 texels by MAX:
// an object is occluded only when even the farthest sampled occluder remains
// strictly in front of the object's nearest depth.
enum class BlackMeshHzbError : std::uint8_t {
    none,
    invalidExtent,
    sizeMismatch,
    invalidDepth,
    allocationFailed,
};

struct BlackMeshHzbBuildResult {
    BlackMeshHzbError error = BlackMeshHzbError::none;
    explicit operator bool() const noexcept {
        return error == BlackMeshHzbError::none;
    }
};

struct BlackMeshHzbLevel {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint64_t offset = 0;
};

struct BlackMeshHzbPyramid {
    std::uint32_t sourceWidth = 0;
    std::uint32_t sourceHeight = 0;
    std::vector<BlackMeshHzbLevel> levels;
    std::vector<float> depths;

    bool Valid() const noexcept;
};

struct BlackMeshHzbRect {
    std::uint32_t minX = 0;
    std::uint32_t minY = 0;
    std::uint32_t maxX = 0; // exclusive
    std::uint32_t maxY = 0; // exclusive
    float nearestDepth = 0.0f;
    float depthBias = 1.0e-5f;
};

enum class BlackMeshHzbVisibility : std::uint8_t {
    visible,
    occluded,
};

// Transactional: output is unchanged on failure.
BlackMeshHzbBuildResult BuildBlackMeshHzbPyramid(
    std::span<const float> forwardDepth,
    std::uint32_t width,
    std::uint32_t height,
    BlackMeshHzbPyramid& output,
    std::string& error);

// Conservative/fail-open. Invalid or partially off-screen queries are visible.
// selectedLevel is optional and receives the mip chosen from projected size.
BlackMeshHzbVisibility TestBlackMeshHzbOcclusion(
    const BlackMeshHzbPyramid& pyramid,
    const BlackMeshHzbRect& rect,
    std::uint32_t* selectedLevel = nullptr) noexcept;

// Previous-frame history policy for temporal HZB use. Camera/view changes are
// represented by a monotonically managed cameraEpoch. Any epoch mismatch,
// resize, invalidation, or unavailable history fails open to visible.
class BlackMeshHzbHistory {
public:
    bool Publish(
        BlackMeshHzbPyramid pyramid,
        std::uint64_t cameraEpoch,
        std::uint64_t frameSerial) noexcept;
    void Invalidate() noexcept;

    bool CanUse(
        std::uint64_t cameraEpoch,
        std::uint32_t width,
        std::uint32_t height) const noexcept;

    BlackMeshHzbVisibility Test(
        std::uint64_t cameraEpoch,
        std::uint32_t currentWidth,
        std::uint32_t currentHeight,
        const BlackMeshHzbRect& rect,
        std::uint32_t* selectedLevel = nullptr) const noexcept;

    bool Valid() const noexcept { return valid_; }
    std::uint64_t CameraEpoch() const noexcept { return cameraEpoch_; }
    std::uint64_t FrameSerial() const noexcept { return frameSerial_; }
    const BlackMeshHzbPyramid& Pyramid() const noexcept { return pyramid_; }

private:
    BlackMeshHzbPyramid pyramid_;
    std::uint64_t cameraEpoch_ = 0;
    std::uint64_t frameSerial_ = 0;
    bool valid_ = false;
};

const char* BlackMeshHzbErrorMessage(BlackMeshHzbError error) noexcept;

} // namespace black::mesh
