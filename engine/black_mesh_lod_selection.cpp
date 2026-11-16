#include "black_mesh_lod_selection.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace black::mesh {

ProjectedErrorResult EstimateProjectedErrorPixels(const ProjectedErrorInput& input) noexcept {
    ProjectedErrorResult result{};
    if(!std::isfinite(input.worldSpaceError) || input.worldSpaceError<0.0 ||
       !std::isfinite(input.cameraDistanceToBoundsCenter) ||
       input.cameraDistanceToBoundsCenter<0.0 ||
       !std::isfinite(input.boundsRadius) || input.boundsRadius<0.0 ||
       !std::isfinite(input.verticalFovRadians) ||
       input.verticalFovRadians<=0.0 || input.verticalFovRadians>=3.14159265358979323846 ||
       input.viewportHeightPixels==0 ||
       !std::isfinite(input.nearPlane) || input.nearPlane<=0.0) {
        result.status=ProjectedErrorStatus::invalidInput;
        return result;
    }

    const double projectionScale=static_cast<double>(input.viewportHeightPixels)/
        (2.0*std::tan(input.verticalFovRadians*0.5));
    const double nearestDistance=(std::max)(
        input.cameraDistanceToBoundsCenter-input.boundsRadius,input.nearPlane);
    const double pixels=input.worldSpaceError*projectionScale/nearestDistance;
    if(!std::isfinite(projectionScale) || !std::isfinite(nearestDistance) ||
       !std::isfinite(pixels) || pixels<0.0) {
        result.status=ProjectedErrorStatus::numericOverflow;
        return result;
    }
    result.pixelError=pixels;
    return result;
}

LodDecision DecideLodTransition(double projectedErrorPixels,
                               double refineThresholdPixels,
                               double coarsenThresholdPixels,
                               RepresentationState current) noexcept {
    LodDecision result{};
    if(!std::isfinite(projectedErrorPixels) || projectedErrorPixels<0.0 ||
       !std::isfinite(refineThresholdPixels) || refineThresholdPixels<=0.0 ||
       !std::isfinite(coarsenThresholdPixels) || coarsenThresholdPixels<0.0 ||
       coarsenThresholdPixels>=refineThresholdPixels) {
        result.status=ProjectedErrorStatus::invalidInput;
        return result;
    }
    if(current==RepresentationState::parent) {
        if(projectedErrorPixels>refineThresholdPixels)
            result.transition=LodTransition::refineToChildren;
    } else if(current==RepresentationState::children) {
        if(projectedErrorPixels<coarsenThresholdPixels)
            result.transition=LodTransition::coarsenToParent;
    } else {
        result.status=ProjectedErrorStatus::invalidInput;
    }
    return result;
}

const char* ProjectedErrorStatusMessage(ProjectedErrorStatus status) noexcept {
    switch(status) {
    case ProjectedErrorStatus::none: return "No error";
    case ProjectedErrorStatus::invalidInput: return "Projected-error input or LOD thresholds are invalid";
    case ProjectedErrorStatus::numericOverflow: return "Projected-error calculation overflowed";
    }
    return "Unknown projected-error status";
}

} // namespace black::mesh
