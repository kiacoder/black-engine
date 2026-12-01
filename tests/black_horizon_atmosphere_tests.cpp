#include "black_horizon_atmosphere.h"
#include "black_horizon_weather.h"

#include <algorithm>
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

    ExponentialHeightFogV1 fog{};
    float fogT=0.0f;
    check(Validate(fog),"H3.6 fog defaults validate");
    check(EvaluateExponentialHeightFogV1(
              fog,1.36f,0.0f,0.0f,fogT) && fogT==1.0f,
          "H3.6 fog zero-distance transmittance unity");
    float fogNear=0.0f,fogFar=0.0f,fogHigh=0.0f,fogLow=0.0f;
    check(EvaluateExponentialHeightFogV1(
              fog,1.36f,0.0f,100.0f,fogNear) &&
          EvaluateExponentialHeightFogV1(
              fog,1.36f,0.0f,10000.0f,fogFar) &&
          fogNear<1.0f && fogFar<fogNear && fogFar>=0.0f,
          "H3.6 fog lower atmosphere accumulates optical depth by distance");
    check(EvaluateExponentialHeightFogV1(
              fog,1.36f,1.0f,10000.0f,fogHigh) &&
          EvaluateExponentialHeightFogV1(
              fog,1.36f,-1.0f,10000.0f,fogLow) &&
          fogHigh>fogLow,
          "H3.6 fog vertically decays and stays denser below the camera");
    fog.startDistanceMeters=200.0f;
    check(EvaluateExponentialHeightFogV1(
              fog,1.36f,0.0f,100.0f,fogT) && fogT==1.0f,
          "H3.6 fog respects start distance");
    fogT=0.29f;
    check(!EvaluateExponentialHeightFogV1(
              fog,1.36f,std::numeric_limits<float>::quiet_NaN(),
              100.0f,fogT) && fogT==0.29f,
          "H3.6 fog invalid direction fails transactionally");
    // H3.6B closed-form fog must agree with the higher-cost 64-step
    // numerical reference over different elevations and view angles.
    for (const float cameraY : {-20.0f,1.36f,500.0f,4000.0f}) {
        for (const float viewY : {-0.95f,-0.22f,0.0f,0.35f,0.91f}) {
            for (const float length : {20.0f,1000.0f,18000.0f}) {
                float reference=0.0f,analytic=0.0f;
                check(EvaluateExponentialHeightFogV1(
                          fog,cameraY,viewY,length,reference) &&
                      EvaluateExponentialHeightFogAnalyticV1(
                          fog,cameraY,viewY,length,analytic) &&
                      std::abs(reference-analytic)<0.025f,
                      "H3.6B analytic fog optical depth matches numerical oracle");
            }
        }
    }
    float analyticInvalid=0.27f;
    check(!EvaluateExponentialHeightFogAnalyticV1(
              fog,1.36f,std::numeric_limits<float>::quiet_NaN(),
              1000.0f,analyticInvalid) &&
          analyticInvalid==0.27f,
          "H3.6B invalid analytic fog input transactional");
    VolumetricCloudLayerV1 clouds{};
    check(Validate(clouds),"H3.6 cloud layer defaults validate");
    clouds.topHeightMeters=clouds.baseHeightMeters;
    check(!Validate(clouds),"H3.6 invalid cloud volume bounds rejected");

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

    // Ground boundary at zero altitude: no atmosphere path to integrate,
    // but direct reflected sunlight must remain. Night and zero albedo
    // are still black; don't substitute a painted lower-hemisphere color.
    const Float3 surface{0,earth.planetRadiusMeters,0};
    Float3 groundDay{},groundNight{},groundDark{},groundLut{};
    auto absorbingGround=earth;
    absorbingGround.groundAlbedo={0,0,0};
    check(EvaluateAtmosphereSkyRadianceV1(earth,surface,{0,-1,0},{0,1,0},30,groundDay)
          && groundDay[0]>.005f && groundDay[1]>.005f && groundDay[2]>.005f,
          "daylight Lambertian planet boundary");
    check(EvaluateAtmosphereSkyRadianceV1(earth,surface,{0,-1,0},{0,-1,0},30,groundNight)
          && groundNight==Float3{0,0,0},"night ground has no direct solar reflection");
    check(EvaluateAtmosphereSkyRadianceV1(absorbingGround,surface,{0,-1,0},{0,1,0},30,groundDark)
          && groundDark==Float3{0,0,0},"absorbing ground has zero reflection");
    check(EvaluateAtmosphereSkyRadianceLutApproxV1(earth,surface,{0,-1,0},{0,1,0},30,groundLut)
          && std::abs(groundLut[0]-groundDay[0])<.002f &&
             std::abs(groundLut[1]-groundDay[1])<.002f &&
             std::abs(groundLut[2]-groundDay[2])<.002f,
          "LUT boundary approximates reference direct reflectance");
    std::cout<<"VISUAL GROUND day RGB="<<groundDay[0]<<","<<groundDay[1]<<","<<groundDay[2]
             <<" LUT="<<groundLut[0]<<","<<groundLut[1]<<","<<groundLut[2]<<"\n";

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

    // Free-fly camera can move through showcase geometry below worldGroundY.
    // Only atmosphere reference sampling is constrained, not the view camera.
    SceneAtmosphereV1 flightAtmosphere{};
    flightAtmosphere.enabled=true;
    float flightAltitude=-123.0f;
    check(ResolveAtmosphereCameraAltitudeV1(
              flightAtmosphere,1.36f,flightAltitude) &&
          std::abs(flightAltitude-1.36f)<1.0e-4f,
          "H3.5 fly camera keeps altitude above ground");
    check(ResolveAtmosphereCameraAltitudeV1(
              flightAtmosphere,-0.40f,flightAltitude) &&
          flightAltitude==0.0f,
          "H3.5 fly camera entering sphere below ground clamps reference altitude");
    check(ResolveAtmosphereCameraAltitudeV1(
              flightAtmosphere,-200.0f,flightAltitude) &&
          flightAltitude==0.0f,
          "H3.5 deep underground flight stays renderable");
    const float atmosphereThickness=earth.atmosphereRadiusMeters-
        earth.planetRadiusMeters;
    check(ResolveAtmosphereCameraAltitudeV1(
              flightAtmosphere,atmosphereThickness+150.0f,flightAltitude) &&
          flightAltitude>=0.0f && flightAltitude<atmosphereThickness,
          "H3.5 flight above upper atmosphere clamps reference altitude");
    GpuAtmosphereV1 flightGpu{};
    check(PackAtmosphereViewV1(earth,flightAltitude,flightGpu),
          "H3.5 upper-bound flight reference remains GPU-packable");
    flightAltitude=234.0f;
    check(!ResolveAtmosphereCameraAltitudeV1(
              flightAtmosphere,std::numeric_limits<float>::quiet_NaN(),flightAltitude) &&
          flightAltitude==234.0f,
          "H3.5 nonfinite camera position rejected transactionally");
    flightAtmosphere.worldGroundY=
        std::numeric_limits<float>::infinity();
    check(!ResolveAtmosphereCameraAltitudeV1(
              flightAtmosphere,1.0f,flightAltitude) &&
          flightAltitude==234.0f,
          "H3.5 invalid scene atmosphere rejected transactionally");

    // H3.5B.1 finite camera-to-surface optical path: no fog at zero
    // distance, spectrally decreasing visibility at distance and growing
    // positive single-scattered sky radiance. Invalid inputs remain atomic.
    Float3 ap0T{},ap0L{};
    const Float3 eye{0.0f,earth.planetRadiusMeters+100.0f,0.0f};
    const Float3 horizontal{1.0f,0.0f,0.0f};
    const Float3 noonSun{0.0f,1.0f,0.0f};
    check(EvaluateAerialPerspectiveSegmentV1(
              earth,eye,horizontal,0.0f,noonSun,16,ap0T,ap0L) &&
          ap0T==Float3{1,1,1} && ap0L==Float3{0,0,0},
          "H3.5B zero-length path is identity");
    Float3 apShortT{},apShortL{},apFarT{},apFarL{};
    check(EvaluateAerialPerspectiveSegmentV1(
              earth,eye,horizontal,500.0f,noonSun,24,apShortT,apShortL) &&
          EvaluateAerialPerspectiveSegmentV1(
              earth,eye,horizontal,20'000.0f,noonSun,64,apFarT,apFarL) &&
          apFarT[0]<apShortT[0] &&
          apFarT[1]<apShortT[1] &&
          apFarT[2]<apShortT[2] &&
          apFarL[0]>apShortL[0] &&
          apFarL[1]>apShortL[1] &&
          apFarL[2]>apShortL[2] &&
          apFarT[0]>=0.0f && apFarT[2]<=1.0f &&
          apFarL[0]>0.0f,
          "H3.5B distance adds extinction and positive in-scatter");
    Float3 apBadT{0.32f,0.41f,0.56f};
    Float3 apBadL{7.0f,8.0f,9.0f};
    check(!EvaluateAerialPerspectiveSegmentV1(
              earth,eye,horizontal,-1.0f,noonSun,24,apBadT,apBadL) &&
          apBadT==Float3{0.32f,0.41f,0.56f} &&
          apBadL==Float3{7.0f,8.0f,9.0f},
          "H3.5B negative optical path rejected without mutation");
    check(!EvaluateAerialPerspectiveSegmentV1(
              earth,eye,horizontal,500.0f,noonSun,0,apBadT,apBadL) &&
          apBadT==Float3{0.32f,0.41f,0.56f} &&
          apBadL==Float3{7.0f,8.0f,9.0f},
          "H3.5B zero samples rejected without mutation");

    // PR-ATM-01: finite vacuum -> atmosphere -> ground clipping.
    {
        const Float3 orbit{0,earth.atmosphereRadiusMeters+200000.f,0};
        const Float3 down{0,-1,0},up{0,1,0};
        AtmosphereRaySegmentV1 seg{};
        check(ClipAtmosphereRaySegmentV1(earth,orbit,down,1000000.,seg)&&seg.participating&&seg.groundClipped&&
              std::abs(seg.beginMeters-200000.)<.01&&std::abs(seg.endMeters-300000.)<.01,
              "PRATM orbital nadir clips entry and ground");
        check(ClipAtmosphereRaySegmentV1(earth,orbit,down,199999.,seg)&&!seg.participating,
              "PRATM finite segment ends in vacuum");
        check(ClipAtmosphereRaySegmentV1(earth,orbit,down,210000.,seg)&&seg.participating&&!seg.groundClipped&&
              std::abs(seg.endMeters-210000.)<.01,"PRATM finite endpoint inside shell");
        check(ClipAtmosphereRaySegmentV1(earth,orbit,up,1000000.,seg)&&!seg.participating,
              "PRATM looking into space has no atmosphere");
        const Float3 top{0,earth.atmosphereRadiusMeters,0};
        check(ClipAtmosphereRaySegmentV1(earth,top,up,100000.,seg)&&!seg.participating,
              "PRATM exact upper boundary outward identity");
        Float3 t{},l{},topT{},topL{};
        check(EvaluateAerialPerspectiveSegmentV1(earth,orbit,up,1000000.,noonSun,64,t,l)&&
              t==Float3{1,1,1}&&l==Float3{0,0,0},"PRATM exterior vacuum radiance identity");
        check(EvaluateAerialPerspectiveSegmentV1(earth,orbit,down,1000000.,noonSun,64,t,l)&&
              EvaluateAerialPerspectiveSegmentV1(earth,top,down,1000000.,noonSun,64,topT,topL)&&t==topT&&l==topL&&
              t[2]<t[0]&&l[0]>0,"PRATM vacuum prefix does not change same medium integration");
        unsigned rays=0,misses=0,limbs=0,ground=0;
        for(float altitude:{1.f,1000.f,100000.f,400000.f,1000000.f}){
            const Float3 eye{0,earth.atmosphereRadiusMeters+altitude,0};
            for(unsigned j=0;j<=200;++j){
                const double mu=double(j)/200.;
                const Float3 ray{float(std::sqrt(1-mu*mu)),float(-mu),0};
                check(ClipAtmosphereRaySegmentV1(earth,eye,ray,2.e7,seg),"PRATM angular shell clip");
                ++rays;
                if(!seg.participating){++misses;continue;}
                if(seg.groundClipped)++ground;else ++limbs;
                const double norm=std::hypot(double(ray[0]),double(ray[1]),double(ray[2]));
                const auto radiusAt=[&](double distance){
                    return std::hypot(double(ray[0])*distance/norm,double(eye[1])+double(ray[1])*distance/norm);
                };
                check(seg.endMeters>seg.beginMeters&&seg.beginMeters>=0&&seg.endMeters<=2.e7&&
                      std::abs(radiusAt(seg.beginMeters)-earth.atmosphereRadiusMeters)<.1&&
                      std::abs(radiusAt(seg.endMeters)-(seg.groundClipped?earth.planetRadiusMeters:earth.atmosphereRadiusMeters))<.1,
                      "PRATM independent sphere residuals");
                check(radiusAt((seg.beginMeters+seg.endMeters)*.5)>=earth.planetRadiusMeters-.1,
                      "PRATM midpoint outside solid planet");
            }
        }
        check(misses>0&&limbs>0&&ground>0,"PRATM angular sweep includes vacuum, limb and nadir");
        std::cout<<"PRATM orbital clip rays="<<rays<<" vacuum="<<misses<<" limb="<<limbs<<" ground="<<ground<<"\n";
    }
    LocalAerialPreviewV1 apPreview{};
    const SunLightV1 previewSun{};
    check(EvaluateLocalAerialPreviewV1(
              earth,previewSun,100.0f,apPreview) &&
          apPreview.extinctionPerMeter>0.0f &&
          apPreview.sourceRadiance[0]>=0.0f &&
          apPreview.sourceRadiance[1]>=0.0f &&
          apPreview.sourceRadiance[2]>=0.0f,
          "H3.5B physically derived local-preview optical coefficients");
    const auto previewBefore=apPreview;
    check(!EvaluateLocalAerialPreviewV1(
              earth,previewSun,-1.0f,apPreview) &&
          apPreview.extinctionPerMeter==
              previewBefore.extinctionPerMeter &&
          apPreview.sourceRadiance==
              previewBefore.sourceRadiance,
          "H3.5B local preview invalid altitude fails transactionally");

    // H3.5A surface direct Sun uses the *same* physical atmosphere as H3,
    // while the authored Sun and the sky's unattenuated light stay intact.
    SceneLightingV1 surfaceSource{};
    surfaceSource.sun.directional.directionToLight={0,1,0};
    surfaceSource.sun.directional.color={1,1,1};
    SceneAtmosphereV1 surfaceAtmosphere{};
    SceneLightingV1 attenuated{};
    check(AttenuateSceneSunAtCameraAltitudeV1(
              surfaceSource,surfaceAtmosphere,100.0f,attenuated) &&
          attenuated==surfaceSource,
          "H3.5A disabled atmosphere leaves authored Sun unchanged");
    surfaceAtmosphere.enabled=true;
    SceneLightingV1 noonSurface{};
    check(AttenuateSceneSunAtCameraAltitudeV1(
              surfaceSource,surfaceAtmosphere,100.0f,noonSurface) &&
          noonSurface.sun.directional.color[0]<
              surfaceSource.sun.directional.color[0] &&
          noonSurface.sun.directional.color[2]<
              noonSurface.sun.directional.color[0] &&
          noonSurface.sun.directional.color[0]<
              surfaceSource.sun.directional.color[0] &&
          surfaceSource.sun.directional.color==Float3{1,1,1} &&
          noonSurface.sun.directional.illuminanceLux==
              surfaceSource.sun.directional.illuminanceLux,
          "H3.5A daylight attenuates direct irradiance spectrally without mutating Scene");
    SceneLightingV1 lowSunSource=surfaceSource;
    check(SunDirectionToLightFromAnglesV1(
              0.0f,0.04f,lowSunSource.sun.directional.directionToLight),
          "H3.5A authored low Sun direction");
    SceneLightingV1 duskSurface{};
    check(AttenuateSceneSunAtCameraAltitudeV1(
              lowSunSource,surfaceAtmosphere,100.0f,duskSurface) &&
          duskSurface.sun.directional.color[0]<
              noonSurface.sun.directional.color[0] &&
          duskSurface.sun.directional.color[0]>
              duskSurface.sun.directional.color[2] &&
          duskSurface.sun.directional.color[0]/
              (std::max)(1.0e-6f,duskSurface.sun.directional.color[2]) >
              noonSurface.sun.directional.color[0]/
              noonSurface.sun.directional.color[2],
          "H3.5A low Sun reddens and dims more than noon");
    SceneLightingV1 higherSurface{};
    check(AttenuateSceneSunAtCameraAltitudeV1(
              surfaceSource,surfaceAtmosphere,30'000.0f,higherSurface) &&
          higherSurface.sun.directional.color[0]>=
              noonSurface.sun.directional.color[0] &&
          higherSurface.sun.directional.color[2]>=
              noonSurface.sun.directional.color[2],
          "H3.5A higher altitude has less solar extinction");
    SceneLightingV1 nightSource=surfaceSource;
    nightSource.sun.directional.directionToLight={0,-1,0};
    SceneLightingV1 nightSurface{};
    check(AttenuateSceneSunAtCameraAltitudeV1(
              nightSource,surfaceAtmosphere,100.0f,nightSurface) &&
          nightSurface.sun.directional.color==Float3{0,0,0},
          "H3.5A planet occludes night-side direct Sun");
    SceneLightingV1 untouched=surfaceSource;
    check(!AttenuateSceneSunAtCameraAltitudeV1(
              surfaceSource,surfaceAtmosphere,-10.0f,untouched) &&
          untouched==surfaceSource,
          "H3.5A invalid camera altitude fails transactionally");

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

    {
        AtmosphereSettingsV1 settings{};
        SunLightV1 sun{};sun.enabled=true;
        sun.directional.directionToLight={0,.8f,.6f};
        sun.directional.illuminanceLux=20;sun.directional.color={1,1,1};
        std::array<Float3,6> faces{},scaled{},disabled{};
        check(EvaluateAtmosphereDiffuseCubeV1(settings,sun,40,faces),"diffuse cube evaluation");
        sun.directional.illuminanceLux=40;
        check(EvaluateAtmosphereDiffuseCubeV1(settings,sun,40,scaled),"diffuse cube scale");
        for(unsigned f=0;f<6;++f){
            for(unsigned k=0;k<3;++k){
                check(std::isfinite(faces[f][k])&&faces[f][k]>=0,"diffuse cube finite");
                check(std::abs(scaled[f][k]-2*faces[f][k])<1.e-5f,"diffuse cube linear sun");
            }
            std::cout<<"DIFFUSE_FACE "<<f<<" "<<faces[f][0]<<" "<<faces[f][1]<<" "<<faces[f][2]<<"\n";
        }
        check(faces[2]!=faces[3]&&faces[2][2]>0,"diffuse sky ground distinction");
        sun.enabled=false;
        check(EvaluateAtmosphereDiffuseCubeV1(settings,sun,40,disabled)&&disabled==std::array<Float3,6>{},"diffuse disabled sun");
        auto sentinel=faces;
        check(!EvaluateAtmosphereDiffuseCubeV1(settings,sun,-1,sentinel)&&sentinel==faces,"diffuse invalid transactional");
    }
    {
        AtmosphereSettingsV1 settings{};
        const Float3 camera{0,settings.planetRadiusMeters+40,0},sun{0,.8f,.6f};
        const std::array<Float3,5> dirs{{{0,1,0},{1,0,0},{0,-1,0},{0,.8f,.6f},{0,1,0}}};
        std::array<Float3,5> batch{};
        check(EvaluateAtmosphereSkyBatchLutV1(settings,camera,sun,dirs,batch),"cached batch evaluation");
        for(unsigned i=0;i<dirs.size();++i){
            Float3 ref{};
            check(EvaluateAtmosphereSkyRadianceLutApproxV1(settings,camera,dirs[i],sun,8,ref)&&ref==batch[i],"cached LUT matches uncached LUT exactly");
        }
        check(!EvaluateAtmosphereSkyBatchLutV1(settings,camera,sun,dirs,std::span<Float3>(batch).first(4)),"cached LUT invalid size");
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
