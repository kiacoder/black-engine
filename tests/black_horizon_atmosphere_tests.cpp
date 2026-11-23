#include "black_horizon_atmosphere.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

int main() {
    using namespace black::horizon;
    int failures=0;
    const auto check=[&](bool condition,const char* label) {
        if (!condition) {
            std::cerr<<"FAIL: "<<label<<"\n";
            ++failures;
        }
    };

    AtmosphereSettingsV1 earth{};
    check(Validate(earth),"H3.1 Earth-like defaults validate");

    AtmosphereDensityV1 sea{};
    AtmosphereDensityV1 high{};
    check(AtmosphereDensityAtAltitudeV1(earth,0.0f,sea),
          "H3.1 sea-level density");
    check(AtmosphereDensityAtAltitudeV1(earth,30'000.0f,high),
          "H3.1 high-altitude density");
    check(std::abs(sea.rayleigh-1.0f)<1.0e-6f &&
          std::abs(sea.mie-1.0f)<1.0e-6f,
          "H3.1 sea-level exponential profiles start at one");
    check(high.rayleigh<sea.rayleigh && high.mie<sea.mie,
          "H3.1 density decreases with altitude");
    check(high.ozone>0.0f && sea.ozone==0.0f,
          "H3.1 ozone layer is elevated");

    AtmosphereDensityV1 above{9,9,9};
    check(AtmosphereDensityAtAltitudeV1(
              earth,150'000.0f,above) &&
          above.rayleigh==0.0f && above.mie==0.0f &&
          above.ozone==0.0f,
          "H3.1 density is zero above atmosphere");

    GpuAtmosphereV1 gpuAtmosphere{};
    check(PackAtmosphereV1(earth,gpuAtmosphere) &&
          gpuAtmosphere.radiiScaleHeights[0]==earth.planetRadiusMeters &&
          gpuAtmosphere.radiiScaleHeights[1]==earth.atmosphereRadiusMeters &&
          gpuAtmosphere.mieScatteringPhase[3]==earth.miePhaseG &&
          gpuAtmosphere.ozoneLayer[0]==earth.ozoneCenterHeightMeters,
          "H3.2 atmosphere GPU ABI pack");

    Float3 lutPosition{};
    Float3 lutDirection{};
    check(AtmosphereTransmittanceLutUvToRayV1(
              earth,0.0f,0.0f,lutPosition,lutDirection) &&
          std::abs(lutPosition[1]-earth.planetRadiusMeters)<2.0f &&
          lutDirection[1]>0.999f,
          "H3.2 LUT origin maps ground/zenith corner");
    float roundTripU=0.0f;
    float roundTripV=0.0f;
    check(AtmosphereTransmittanceRayToLutUvV1(
              earth,lutPosition,lutDirection,roundTripU,roundTripV) &&
          std::abs(roundTripU)<1.0e-5f &&
          std::abs(roundTripV)<1.0e-5f,
          "H3.3 transmittance LUT ray mapping round-trips");
    const Float3 lutPositionBeforeInvalid=lutPosition;
    const Float3 lutDirectionBeforeInvalid=lutDirection;
    check(!AtmosphereTransmittanceLutUvToRayV1(
              earth,-0.1f,0.5f,lutPosition,lutDirection) &&
          lutPosition==lutPositionBeforeInvalid &&
          lutDirection==lutDirectionBeforeInvalid,
          "H3.2 invalid LUT UV is transactional");

    Float3 msNoonPosition{};
    Float3 msNoonSun{};
    Float3 msNightPosition{};
    Float3 msNightSun{};
    Float3 msHighPosition{};
    Float3 msHighSun{};
    check(AtmosphereMultipleScatteringLutUvToStateV1(
              earth,0.98f,0.02f,msNoonPosition,msNoonSun),
          "H3.3 noon LUT state");
    check(AtmosphereMultipleScatteringLutUvToStateV1(
              earth,0.02f,0.02f,msNightPosition,msNightSun),
          "H3.3 below-horizon LUT state");
    check(AtmosphereMultipleScatteringLutUvToStateV1(
              earth,0.98f,0.70f,msHighPosition,msHighSun),
          "H3.3 high-altitude LUT state");

    Float3 msNoon{};
    Float3 msNight{};
    Float3 msHigh{};
    check(EvaluateAtmosphereMultipleScatteringV1(
              earth,msNoonPosition,msNoonSun,
              kAtmosphereMultipleScatteringDirectionsV1,
              kAtmosphereMultipleScatteringRaySamplesV1,
              msNoon),
          "H3.3 noon multiple scattering CPU oracle");
    check(EvaluateAtmosphereMultipleScatteringV1(
              earth,msNightPosition,msNightSun,
              kAtmosphereMultipleScatteringDirectionsV1,
              kAtmosphereMultipleScatteringRaySamplesV1,
              msNight),
          "H3.3 below-horizon multiple scattering CPU oracle");
    check(EvaluateAtmosphereMultipleScatteringV1(
              earth,msHighPosition,msHighSun,
              kAtmosphereMultipleScatteringDirectionsV1,
              kAtmosphereMultipleScatteringRaySamplesV1,
              msHigh),
          "H3.3 high-altitude multiple scattering CPU oracle");
    for (std::size_t c=0;c<3;++c) {
        check(std::isfinite(msNoon[c]) && msNoon[c]>=0.0f,
              "H3.3 noon Psi_ms finite/nonnegative");
        check(std::isfinite(msNight[c]) && msNight[c]>=0.0f,
              "H3.3 night Psi_ms finite/nonnegative");
        check(std::isfinite(msHigh[c]) && msHigh[c]>=0.0f,
              "H3.3 high Psi_ms finite/nonnegative");
        check(msNoon[c]>msNight[c],
              "H3.3 above-horizon Sun yields more multiple scattering");
    }

    Float3 msTransactional{0.25f,0.5f,0.75f};
    const Float3 msPrior=msTransactional;
    check(!EvaluateAtmosphereMultipleScatteringV1(
              earth,msNoonPosition,{0,0,0},
              kAtmosphereMultipleScatteringDirectionsV1,
              kAtmosphereMultipleScatteringRaySamplesV1,
              msTransactional) &&
          msTransactional==msPrior,
          "H3.3 invalid Sun direction is transactional");

    // H3.4: sky-view mapping + full single/multiple-scattering CPU oracle.
    constexpr float cameraAltitude=100.0f;
    Float3 daySun{};
    Float3 duskSun{};
    check(SunDirectionToLightFromAnglesV1(
              1.57079632679f,0.52359877559f,daySun),
          "H3.4 day Sun direction");
    check(SunDirectionToLightFromAnglesV1(
              1.57079632679f,-0.0872664626f,duskSun),
          "H3.4 dusk Sun direction");

    Float3 mappedCamera{};
    Float3 mappedView{};
    Float3 mappedSun{};
    const float skyU=(96.0f+0.5f)/
        static_cast<float>(kAtmosphereSkyViewLutWidthV1);
    const float skyV=(20.0f+0.5f)/
        static_cast<float>(kAtmosphereSkyViewLutHeightV1);
    check(AtmosphereSkyViewLutUvToRayV1(
              earth,cameraAltitude,daySun,skyU,skyV,
              mappedCamera,mappedView,mappedSun),
          "H3.4 sky-view UV maps to canonical ray");
    const float mappedViewLength=std::sqrt(
        mappedView[0]*mappedView[0]+
        mappedView[1]*mappedView[1]+
        mappedView[2]*mappedView[2]);
    check(std::abs(mappedViewLength-1.0f)<1.0e-5f &&
          std::abs(mappedCamera[1]-
              (earth.planetRadiusMeters+cameraAltitude))<1.0f,
          "H3.4 sky-view mapped ray is unit/at authored altitude");

    const Float3 cameraPosition{
        0.0f,earth.planetRadiusMeters+cameraAltitude,0.0f};
    const Float3 zenithView{0.0f,1.0f,0.0f};
    const Float3 horizonTowardSun{1.0f,0.0f,0.0f};
    const Float3 horizonAwayFromSun{-1.0f,0.0f,0.0f};
    Float3 dayZenith{};
    Float3 duskZenith{};
    Float3 dayHorizonSun{};
    Float3 dayHorizonAway{};
    check(EvaluateAtmosphereSkyRadianceV1(
              earth,cameraPosition,zenithView,daySun,
              kAtmosphereSkyViewSamplesV1,dayZenith),
          "H3.4 daytime zenith sky radiance");
    check(EvaluateAtmosphereSkyRadianceV1(
              earth,cameraPosition,zenithView,duskSun,
              kAtmosphereSkyViewSamplesV1,duskZenith),
          "H3.4 dusk zenith sky radiance");
    check(EvaluateAtmosphereSkyRadianceV1(
              earth,cameraPosition,horizonTowardSun,daySun,
              kAtmosphereSkyViewSamplesV1,dayHorizonSun),
          "H3.4 daytime toward-Sun horizon radiance");
    check(EvaluateAtmosphereSkyRadianceV1(
              earth,cameraPosition,horizonAwayFromSun,daySun,
              kAtmosphereSkyViewSamplesV1,dayHorizonAway),
          "H3.4 daytime anti-Sun horizon radiance");
    for (std::size_t c=0;c<3;++c) {
        check(std::isfinite(dayZenith[c]) && dayZenith[c]>=0.0f &&
              std::isfinite(duskZenith[c]) && duskZenith[c]>=0.0f &&
              std::isfinite(dayHorizonSun[c]) && dayHorizonSun[c]>=0.0f &&
              std::isfinite(dayHorizonAway[c]) && dayHorizonAway[c]>=0.0f,
              "H3.4 sky radiance finite/nonnegative");
        check(dayZenith[c]>duskZenith[c],
              "H3.4 day zenith brighter than below-horizon dusk");
    }
    check(dayZenith[2]>dayZenith[0],
          "H3.4 daytime zenith is blue-dominant");
    check(dayHorizonSun[0]+dayHorizonSun[1]+dayHorizonSun[2] >
          dayHorizonAway[0]+dayHorizonAway[1]+dayHorizonAway[2],
          "H3.4 Mie aureole brightens toward-Sun horizon");

    SunLightV1 physicalSun{};
    physicalSun.directional.directionToLight=daySun;
    physicalSun.directional.color={1.0f,0.97f,0.92f};
    physicalSun.directional.illuminanceLux=100000.0f;
    Float3 sunDisk{};
    Float3 offDisk{};
    check(EvaluateAtmosphereSunDiskLuminanceV1(
              earth,physicalSun,cameraPosition,daySun,sunDisk),
          "H3.4 visible Sun disk luminance");
    check(EvaluateAtmosphereSunDiskLuminanceV1(
              earth,physicalSun,cameraPosition,zenithView,offDisk),
          "H3.4 off-disk query");
    check(sunDisk[0]>0.0f && sunDisk[1]>0.0f && sunDisk[2]>0.0f &&
          offDisk==Float3{0.0f,0.0f,0.0f},
          "H3.4 Sun disk is bright only inside angular radius");
    check(sunDisk[0]>sunDisk[2],
          "H3.4 atmosphere/color warms direct Sun disk");

    Float3 skyTransactional{0.25f,0.5f,0.75f};
    const Float3 skyPrior=skyTransactional;
    check(!EvaluateAtmosphereSkyRadianceV1(
              earth,cameraPosition,{0,0,0},daySun,
              kAtmosphereSkyViewSamplesV1,skyTransactional) &&
          skyTransactional==skyPrior,
          "H3.4 invalid view direction is transactional");

    const Float3 seaPosition{0.0f,earth.planetRadiusMeters,0.0f};
    float topDistance=0.0f;
    check(DistanceToAtmosphereBoundaryV1(
              earth,seaPosition,{0,1,0},topDistance) &&
          std::abs(topDistance-100'000.0f)<2.0f,
          "H3.1 zenith boundary distance equals atmosphere thickness");

    Float3 zenith{};
    Float3 horizon{};
    Float3 highZenith{};
    Float3 groundBlocked{1,1,1};
    check(EvaluateAtmosphereTransmittanceToSpaceV1(
              earth,seaPosition,{0,1,0},256,zenith),
          "H3.1 sea-level zenith transmittance");
    check(EvaluateAtmosphereTransmittanceToSpaceV1(
              earth,seaPosition,{1,0,0},512,horizon),
          "H3.1 sea-level horizon transmittance");
    const Float3 highPosition{
        0.0f,earth.planetRadiusMeters+30'000.0f,0.0f};
    check(EvaluateAtmosphereTransmittanceToSpaceV1(
              earth,highPosition,{0,1,0},256,highZenith),
          "H3.1 high-altitude zenith transmittance");
    check(EvaluateAtmosphereTransmittanceToSpaceV1(
              earth,highPosition,{0,-1,0},256,groundBlocked),
          "H3.1 downward planet occlusion");

    for (std::size_t c=0;c<3;++c) {
        check(std::isfinite(zenith[c]) && zenith[c]>=0.0f &&
              zenith[c]<=1.0f,
              "H3.1 zenith is finite unit transmittance");
        check(horizon[c]<zenith[c],
              "H3.1 horizon path attenuates more than zenith");
        check(highZenith[c]>zenith[c],
              "H3.1 high altitude attenuates less than sea level");
        check(groundBlocked[c]==0.0f,
              "H3.1 planet blocks transmittance to space");
    }
    check(zenith[0]>zenith[1] && zenith[1]>zenith[2],
          "H3.1 Rayleigh makes blue transmittance lowest at zenith");

    const Float3 spacePosition{
        0.0f,earth.atmosphereRadiusMeters+10'000.0f,0.0f};
    Float3 away{0,0,0};
    check(EvaluateAtmosphereTransmittanceToSpaceV1(
              earth,spacePosition,{0,1,0},64,away) &&
          away==Float3{1.0f,1.0f,1.0f},
          "H3.1 space ray looking away has unit transmittance");

    const Float3 prior{0.25f,0.5f,0.75f};
    Float3 transactional=prior;
    auto invalid=earth;
    invalid.atmosphereRadiusMeters=invalid.planetRadiusMeters;
    check(!Validate(invalid),
          "H3.1 rejects zero-thickness atmosphere");
    check(!EvaluateAtmosphereTransmittanceToSpaceV1(
              invalid,seaPosition,{0,1,0},64,transactional) &&
          transactional==prior,
          "H3.1 invalid settings leave transmittance unchanged");
    invalid=earth;
    invalid.mieExtinctionPerMeter[0]=
        invalid.mieScatteringPerMeter[0]*0.5f;
    check(!Validate(invalid),
          "H3.1 extinction cannot be below scattering");
    invalid=earth;
    invalid.miePhaseG=1.0f;
    check(!Validate(invalid),
          "H3.1 rejects singular Mie phase anisotropy");

    Float3 invalidDirectionOutput=prior;
    check(!EvaluateAtmosphereTransmittanceToSpaceV1(
              earth,seaPosition,{0,0,0},64,
              invalidDirectionOutput) &&
          invalidDirectionOutput==prior,
          "H3.1 zero direction is transactional");
    check(!EvaluateAtmosphereTransmittanceToSpaceV1(
              earth,seaPosition,{0,1,0},0,
              invalidDirectionOutput) &&
          invalidDirectionOutput==prior,
          "H3.1 zero samples are transactional");

    std::cout<<"H3.1 transmittance zenith="
             <<zenith[0]<<","<<zenith[1]<<","<<zenith[2]
             <<" horizon="<<horizon[0]<<","<<horizon[1]<<","
             <<horizon[2]<<" high30km="
             <<highZenith[0]<<","<<highZenith[1]<<","
             <<highZenith[2]<<"\n";
    std::cout<<"H3.3 Psi_ms noon="
             <<msNoon[0]<<","<<msNoon[1]<<","<<msNoon[2]
             <<" belowHorizon="<<msNight[0]<<","<<msNight[1]<<","
             <<msNight[2]<<" high="
             <<msHigh[0]<<","<<msHigh[1]<<","<<msHigh[2]<<"\n";
    std::cout<<"H3.4 sky dayZenith="
             <<dayZenith[0]<<","<<dayZenith[1]<<","<<dayZenith[2]
             <<" duskZenith="<<duskZenith[0]<<","<<duskZenith[1]<<","
             <<duskZenith[2]<<" horizonSun="
             <<dayHorizonSun[0]<<","<<dayHorizonSun[1]<<","
             <<dayHorizonSun[2]<<" horizonAway="
             <<dayHorizonAway[0]<<","<<dayHorizonAway[1]<<","
             <<dayHorizonAway[2]<<" sunDisk="
             <<sunDisk[0]<<","<<sunDisk[1]<<","<<sunDisk[2]<<"\n";

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
