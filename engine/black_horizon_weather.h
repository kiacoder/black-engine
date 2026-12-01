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
    // At or below the datum, density remains capped at sea level.
    const auto pathIntegral=[&](double distance) {
        const double initialH=double(cameraAltitudeMeters-s.referenceHeightMeters);
        const double k=double(s.heightFalloffPerMeter);
        const double vy=double(rayY);
        double aboveStart=0.0;
        double aboveLength=distance;
        if (vy<0.0) {
            aboveLength=initialH>0.0
                ? std::min(distance,initialH/(-vy)):0.0;
        } else if (vy>0.0 && initialH<0.0) {
            aboveStart=std::min(distance,-initialH/vy);
            aboveLength=distance-aboveStart;
        } else if (initialH<=0.0 && vy<=0.0) {
            // A ray starting exactly at the datum and pointing upward
            // enters the atmosphere immediately; do not clamp it to sea level.
            aboveLength=0.0;
        }
        const double startH=std::max(0.0,initialH+vy*aboveStart);
        const double endH=std::max(0.0,startH+vy*aboveLength);
        const double rate=k*vy;
        const double a=std::exp(-k*startH);
        const double b=std::exp(-k*endH);
        const double aboveIntegral=std::abs(rate)<1.0e-9
            ? aboveLength*a : (a-b)/rate;
        return std::max(0.0,aboveIntegral+distance-aboveLength);
    };
    const double tau=double(s.densityPerMeter)*
        std::max(0.0,pathIntegral(end)-pathIntegral(begin));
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
