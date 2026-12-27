#pragma once
// Black-Horizon H3.6A: backend-independent exponential fog and cloud contracts.
// The HDR background preview is separate from all-material volumetric fog.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace black::horizon {
struct ExponentialHeightFogV1 {
    float densityPerMeter = 0.00022f;
    float heightFalloffPerMeter = 0.00065f;
    float referenceHeightMeters = 0.0f;
    float startDistanceMeters = 0.0f;
    float maxDistanceMeters = 18000.0f;
};

struct VolumetricCloudLayerV1 {
    float baseHeightMeters = 1700.0f;
    float topHeightMeters = 3900.0f;
    float coverage = 0.60f;
    std::uint32_t viewSamples = 6u;
};

inline bool Validate(const ExponentialHeightFogV1& s) noexcept {
    return std::isfinite(s.densityPerMeter) &&
           s.densityPerMeter>=0.0f && s.densityPerMeter<=0.05f &&
           std::isfinite(s.heightFalloffPerMeter) &&
           s.heightFalloffPerMeter>=0.0f &&
           s.heightFalloffPerMeter<=1.0f &&
           std::isfinite(s.referenceHeightMeters) &&
           std::isfinite(s.startDistanceMeters) &&
           s.startDistanceMeters>=0.0f &&
           std::isfinite(s.maxDistanceMeters) &&
           s.maxDistanceMeters>s.startDistanceMeters &&
           s.maxDistanceMeters<=100000.0f;
}
inline bool Validate(const VolumetricCloudLayerV1& s) noexcept {
    return std::isfinite(s.baseHeightMeters) &&
           s.baseHeightMeters>=0.0f &&
           std::isfinite(s.topHeightMeters) &&
           s.topHeightMeters>s.baseHeightMeters &&
           s.topHeightMeters<=100000.0f &&
           std::isfinite(s.coverage) &&
           s.coverage>=0.0f && s.coverage<=1.0f &&
           s.viewSamples>=4u && s.viewSamples<=64u;
}
// Closed-form line-of-sight integral used by H3.6B sky fog shaders.
// Matches the reference height-clamped exponential atmosphere above and
// constant sea-level density below the ground datum; O(1) per pixel.
// Returns a physically bounded extinction and is transactional on error.
inline bool EvaluateExponentialHeightFogAnalyticV1(
    const ExponentialHeightFogV1& s,
    float cameraAltitudeMeters,
    float rayY,
    float endDistanceMeters,
    float& outTransmittance) noexcept {
    if (!Validate(s) || !std::isfinite(cameraAltitudeMeters) ||
        !std::isfinite(rayY) || rayY< -1.0f || rayY>1.0f ||
        !std::isfinite(endDistanceMeters) ||
        endDistanceMeters<0.0f) return false;
    const float begin=s.startDistanceMeters;
    const float end=std::min(endDistanceMeters,s.maxDistanceMeters);
    if(end<=begin || s.densityPerMeter==0.0f) {
        outTransmittance=1.0f;
        return true;
    }
    // Integrate only the requested segment. In particular, do not evaluate
    // two full paths from zero and subtract them: that loses precision for a
    // short segment far from the camera. H(t)=initialH+vy*t is linear, so the
    // sea-level clamp splits the segment into at most one below and one above
    // portion.
    const double initialH=double(cameraAltitudeMeters)-double(s.referenceHeightMeters);
    const double k=double(s.heightFalloffPerMeter);
    const double vy=double(rayY);
    double aboveBegin=begin,aboveEnd=end,belowLength=0.0;
    if(vy>0.0) {
        const double crossing=-initialH/vy;
        if(crossing>=end) {
            aboveBegin=aboveEnd=begin;
            belowLength=end-begin;
        } else if(crossing>begin) {
            aboveBegin=crossing;
            belowLength=crossing-begin;
        }
    } else if(vy<0.0) {
        const double crossing=-initialH/vy;
        if(crossing<=begin) {
            aboveBegin=aboveEnd=begin;
            belowLength=end-begin;
        } else if(crossing<end) {
            aboveEnd=crossing;
            belowLength=end-crossing;
        }
    } else if(initialH<=0.0) {
        aboveBegin=aboveEnd=begin;
        belowLength=end-begin;
    }
    const double aboveLength=aboveEnd-aboveBegin;
    const double startH=std::max(0.0,initialH+vy*aboveBegin);
    const double endH=std::max(0.0,initialH+vy*aboveEnd);
    const double a=std::exp(-k*startH);
    const double b=std::exp(-k*endH);
    // For either ray direction, integrate exp(-k*h) without (a-b)/rate
    // cancellation. y=|k*vy*length| is the optical-height change; the
    // brighter endpoint is the start for an ascending ray and the end for a
    // descending ray. Both cases have the same stable mean expression.
    const double x=k*vy*aboveLength;
    const double y=std::abs(x);
    double mean=1.0;
    if(aboveLength>0.0 && y!=0.0) {
        if(y<1.0e-4) {
            mean=1.0-y*(0.5-y*(1.0/6.0-y*(1.0/24.0-
                y*(1.0/120.0-y/720.0))));
        } else {
            mean=-std::expm1(-y)/y;
        }
    }
    const double aboveIntegral=aboveLength*(x>=0.0?a:b)*mean;
    const double segmentIntegral=belowLength+aboveIntegral;
    const double tau=double(s.densityPerMeter)*segmentIntegral;
    if(!std::isfinite(tau))return false;
    const float transmittance=static_cast<float>(
        std::exp(-std::min(100.0,tau)));
    if (!std::isfinite(transmittance) ||
        transmittance<0.0f || transmittance>1.0f)
        return false;
    outTransmittance=transmittance;
    return true;
}

// Mean extinction integrated along a line segment. Below reference height
// we use reference density to keep free-flight-camera inputs bounded.
inline bool EvaluateExponentialHeightFogV1(
    const ExponentialHeightFogV1& s,
    float cameraAltitudeMeters,
    float rayY,
    float endDistanceMeters,
    float& outTransmittance) noexcept {
    if (!Validate(s) || !std::isfinite(cameraAltitudeMeters) ||
        !std::isfinite(rayY) || rayY< -1.0f || rayY>1.0f ||
        !std::isfinite(endDistanceMeters) ||
        endDistanceMeters<0.0f) return false;
    const float begin=s.startDistanceMeters;
    const float end=std::min(endDistanceMeters,s.maxDistanceMeters);
    if (end<=begin || s.densityPerMeter==0.0f) {
        outTransmittance=1.0f;return true;
    }
    // Bounded Simpson/midpoint reference. The GPU prototype uses the same
    // height density distribution with fewer samples for cost.
    constexpr std::uint32_t n=64u;
    const float step=(end-begin)/static_cast<float>(n);
    double tau=0.0;
    for (std::uint32_t i=0;i<n;++i) {
        const float t=begin+(float(i)+0.5f)*step;
        const float height=std::max(
            0.0f,cameraAltitudeMeters+rayY*t-s.referenceHeightMeters);
        const float extinction=s.densityPerMeter*
            std::exp(-s.heightFalloffPerMeter*height);
        tau+=double(extinction)*double(step);
    }
    const float transmittance=static_cast<float>(std::exp(
        -std::min(100.0,tau)));
    if (!std::isfinite(transmittance) ||
        transmittance<0.0f || transmittance>1.0f)
        return false;
    outTransmittance=transmittance;
    return true;
}
} // namespace black::horizon
