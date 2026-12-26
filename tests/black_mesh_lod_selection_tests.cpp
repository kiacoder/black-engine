#include "black_mesh_lod_selection.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
int failures=0;
void Check(bool ok,const char* message) {
    if(!ok) { std::cerr<<"FAIL: "<<message<<'\n'; ++failures; }
}
}

int main() {
    using namespace black::mesh;
    constexpr double pi=3.14159265358979323846;
    ProjectedErrorInput input;
    input.worldSpaceError=0.1;
    input.cameraDistanceToBoundsCenter=10.0;
    input.boundsRadius=1.0;
    input.verticalFovRadians=pi/3.0;
    input.viewportHeightPixels=1080;
    input.nearPlane=0.1;

    auto result=EstimateProjectedErrorPixels(input);
    Check(static_cast<bool>(result),"valid perspective projection input accepted");
    Check(std::abs(result.pixelError-10.392304845)<1e-6,
          "projected pixel error follows vertical-FOV projection scale");

    auto farInput=input;
    farInput.cameraDistanceToBoundsCenter=100.0;
    auto far=EstimateProjectedErrorPixels(farInput);
    Check(static_cast<bool>(far) && far.pixelError<result.pixelError,
          "moving camera farther reduces projected geometric error");

    auto highResolution=input;
    highResolution.viewportHeightPixels*=2;
    auto high=EstimateProjectedErrorPixels(highResolution);
    Check(static_cast<bool>(high) && std::abs(high.pixelError-result.pixelError*2.0)<1e-9,
          "doubling viewport height doubles projected error in pixels");

    auto wideFov=input;
    wideFov.verticalFovRadians=pi/2.0;
    auto wide=EstimateProjectedErrorPixels(wideFov);
    Check(static_cast<bool>(wide) && wide.pixelError<result.pixelError,
          "wider field of view reduces projected error");

    auto nearInput=input;
    nearInput.cameraDistanceToBoundsCenter=0.5;
    nearInput.boundsRadius=1.0;
    auto near=EstimateProjectedErrorPixels(nearInput);
    Check(static_cast<bool>(near) && std::isfinite(near.pixelError),
          "near-plane clamp prevents division by zero or negative distance");

    auto zeroError=input;
    zeroError.worldSpaceError=0.0;
    auto zero=EstimateProjectedErrorPixels(zeroError);
    Check(static_cast<bool>(zero) && zero.pixelError==0.0,
          "zero geometric error projects to zero pixels");

    auto invalid=input;
    invalid.verticalFovRadians=0.0;
    Check(EstimateProjectedErrorPixels(invalid).status==ProjectedErrorStatus::invalidInput,
          "zero field of view rejected");
    invalid=input;
    invalid.viewportHeightPixels=0;
    Check(EstimateProjectedErrorPixels(invalid).status==ProjectedErrorStatus::invalidInput,
          "zero viewport height rejected");
    invalid=input;
    invalid.worldSpaceError=-1.0;
    Check(EstimateProjectedErrorPixels(invalid).status==ProjectedErrorStatus::invalidInput,
          "negative geometric error rejected");
    invalid=input;
    invalid.nearPlane=0.0;
    Check(EstimateProjectedErrorPixels(invalid).status==ProjectedErrorStatus::invalidInput,
          "non-positive near plane rejected");
    invalid=input;
    invalid.worldSpaceError=1.0e308;
    invalid.nearPlane=1.0e-308;
    Check(EstimateProjectedErrorPixels(invalid).status==ProjectedErrorStatus::numericOverflow,
          "numeric overflow is reported rather than emitting infinity");

    auto decision=DecideLodTransition(1.2,1.0,0.8,RepresentationState::parent);
    Check(static_cast<bool>(decision) && decision.transition==LodTransition::refineToChildren,
          "parent refines when projected error exceeds upper threshold");
    decision=DecideLodTransition(0.9,1.0,0.8,RepresentationState::parent);
    Check(static_cast<bool>(decision) && decision.transition==LodTransition::keepCurrent,
          "parent remains selected inside hysteresis band");
    decision=DecideLodTransition(0.9,1.0,0.8,RepresentationState::children);
    Check(static_cast<bool>(decision) && decision.transition==LodTransition::keepCurrent,
          "children remain selected inside hysteresis band");
    decision=DecideLodTransition(0.7,1.0,0.8,RepresentationState::children);
    Check(static_cast<bool>(decision) && decision.transition==LodTransition::coarsenToParent,
          "children coarsen only below lower threshold");
    decision=DecideLodTransition(0.7,0.8,0.8,RepresentationState::children);
    Check(decision.status==ProjectedErrorStatus::invalidInput,
          "equal hysteresis thresholds rejected");
    decision=DecideLodTransition(0.7,0.8,0.9,RepresentationState::children);
    Check(decision.status==ProjectedErrorStatus::invalidInput,
          "inverted hysteresis thresholds rejected");

    // Deterministic metamorphic projection and hysteresis oracle across
    // ordinary scene scales. The three invariants do not depend on a GPU.
    std::uint32_t seed=0x9beef125u;
    auto uniform=[&]() {
        seed=1664525u*seed+1013904223u;
        return double(seed>>8u)/16777215.0;
    };
    bool projectionOracle=true,hysteresisOracle=true;
    for(unsigned i=0;i<512;++i) {
        ProjectedErrorInput candidate;
        candidate.worldSpaceError=.001+5*uniform();
        candidate.boundsRadius=10*uniform();
        candidate.nearPlane=.01+uniform();
        candidate.cameraDistanceToBoundsCenter=candidate.boundsRadius+candidate.nearPlane+1+200*uniform();
        candidate.verticalFovRadians=.3+1.6*uniform();
        candidate.viewportHeightPixels=240+static_cast<std::uint32_t>(2160*uniform());
        auto scaled=candidate;
        scaled.worldSpaceError*=4;scaled.boundsRadius*=4;
        scaled.nearPlane*=4;scaled.cameraDistanceToBoundsCenter*=4;
        auto taller=candidate;taller.viewportHeightPixels*=2;
        auto farther=candidate;farther.cameraDistanceToBoundsCenter+=10;
        auto wider=candidate;wider.verticalFovRadians+=.2;
        auto zero=candidate;zero.worldSpaceError=0;
        const auto a=EstimateProjectedErrorPixels(candidate), b=EstimateProjectedErrorPixels(scaled),
            c=EstimateProjectedErrorPixels(taller), d=EstimateProjectedErrorPixels(farther),
            e=EstimateProjectedErrorPixels(wider), z=EstimateProjectedErrorPixels(zero);
        auto nearValue=[](double x,double y){return std::abs(x-y)<=1e-10*(1+std::abs(x));};
        projectionOracle=projectionOracle&&a&&b&&c&&d&&e&&z&&a.pixelError>0&&
            nearValue(a.pixelError,b.pixelError)&&nearValue(2*a.pixelError,c.pixelError)&&
            d.pixelError<a.pixelError&&e.pixelError<a.pixelError&&z.pixelError==0;
        const double upper=.1+10*uniform(),lower=.5*upper;
        const auto atRefine=DecideLodTransition(upper,upper,lower,RepresentationState::parent);
        const auto aboveRefine=DecideLodTransition(std::nextafter(upper,std::numeric_limits<double>::infinity()),upper,lower,RepresentationState::parent);
        const auto atCoarsen=DecideLodTransition(lower,upper,lower,RepresentationState::children);
        const auto belowCoarsen=DecideLodTransition(std::nextafter(lower,0.0),upper,lower,RepresentationState::children);
        hysteresisOracle=hysteresisOracle&&atRefine&&aboveRefine&&atCoarsen&&belowCoarsen&&
            atRefine.transition==LodTransition::keepCurrent&&aboveRefine.transition==LodTransition::refineToChildren&&
            atCoarsen.transition==LodTransition::keepCurrent&&belowCoarsen.transition==LodTransition::coarsenToParent;
    }
    Check(projectionOracle,"512 ordinary LOD inputs retain projection scale, distance and FOV invariants");
    Check(hysteresisOracle,"512 threshold pairs transition strictly outside hysteresis bounds");

    std::cout<<(failures?"Black-Mesh LOD selection tests FAILED\n":
                          "Black-Mesh LOD selection tests passed\n");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
