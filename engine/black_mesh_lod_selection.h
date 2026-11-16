#pragma once

#include <cstdint>

namespace black::mesh {

struct ProjectedErrorInput {
    // Must be a conservative world-space geometric error. QEM cost is NOT valid here.
    double worldSpaceError = 0.0;
    // Distance from camera to the center of the representation's conservative bounds.
    double cameraDistanceToBoundsCenter = 0.0;
    double boundsRadius = 0.0;
    double verticalFovRadians = 0.0;
    std::uint32_t viewportHeightPixels = 0;
    double nearPlane = 0.0;
};

enum class ProjectedErrorStatus : std::uint8_t {
    none,
    invalidInput,
    numericOverflow,
};

struct ProjectedErrorResult {
    ProjectedErrorStatus status = ProjectedErrorStatus::none;
    double pixelError = 0.0;
    explicit operator bool() const noexcept { return status == ProjectedErrorStatus::none; }
};

// Perspective projected-error estimate. worldSpaceError and camera distances
// must use the same world units. This function does not create or validate the
// geometric error bound; it only projects a caller-supplied conservative bound.
ProjectedErrorResult EstimateProjectedErrorPixels(const ProjectedErrorInput& input) noexcept;

enum class RepresentationState : std::uint8_t { parent, children };
enum class LodTransition : std::uint8_t { keepCurrent, refineToChildren, coarsenToParent };

struct LodDecision {
    ProjectedErrorStatus status = ProjectedErrorStatus::none;
    LodTransition transition = LodTransition::keepCurrent;
    explicit operator bool() const noexcept { return status == ProjectedErrorStatus::none; }
};

// Hysteresis uses separate thresholds: refine only above refineThreshold;
// coarsen only below coarsenThreshold. coarsenThreshold must be lower.
LodDecision DecideLodTransition(
    double projectedErrorPixels,
    double refineThresholdPixels,
    double coarsenThresholdPixels,
    RepresentationState current) noexcept;

const char* ProjectedErrorStatusMessage(ProjectedErrorStatus status) noexcept;

} // namespace black::mesh
