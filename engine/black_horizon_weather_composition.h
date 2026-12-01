#pragma once
// H3.6B-002: reference HDR fog optics for a *single* pre-weather view ray.
// Backend-neutral, read-only, deterministic; not a GPU weather renderer.
#include "black_horizon_weather_environment.h"

namespace black::horizon {

enum class WeatherInputStageV1 : std::uint8_t {
    PreWeatherHDR = 0,
    AlreadyWeatheredHDR = 1
};

// Device convention: forward Z, D32 depth in [0,1], near -> 0, far -> 1.
// The ray and camera-forward vectors are normalized world-space directions.
// For sky pixels hasOpaqueSurface MUST be false: never infer sky from depth=1.
struct WeatherViewRayV1 {
    Float3 cameraWorldMeters{};
    Float3 unitDirection{0,0,-1};
    Float3 cameraForward{0,0,-1};
};
struct WeatherDepthV1 {
    bool hasOpaqueSurface = false;
    float forwardZ = 1.0f;
    float nearMeters = 0.1f;
    float farMeters = 10000.0f;
    // For sky, choose an explicit finite atmospheric integration horizon.
    float backgroundDistanceMeters = 18000.0f;
};
struct WeatherHdrInputV1 {
    WeatherViewRayV1 ray{};
    WeatherDepthV1 depth{};
    // Scene color must not have been fogged already; sky already contains
    // physical atmosphere radiance, so do not recompute sky scattering here.
    Float3 preWeatherHdr{};
    // Shared *incoming* sky/sun lighting approximation for fog in-scattering.
    // This is a source-radiance approximation, not full radiative transfer.
    Float3 fogSourceRadiance{};
    WeatherInputStageV1 stage = WeatherInputStageV1::PreWeatherHDR;
};
struct WeatherOpticalResultV1 {
    float pathLengthMeters = 0.0f;
    float transmittance = 1.0f;
    Float3 inScatteredRadiance{};
    Float3 compositedHdr{};
    bool hasOpaqueSurface = false;
};

// Computes physically bounded extinction for supported physical fog layers.
// All enabled non-noop clouds and "Replace" blends are explicitly rejected,
// rather than silently disappearing. On failure, output is unchanged.
bool EvaluateWeatherHdrReferenceV1(
    const WeatherEnvironmentV1& environment,
    const WeatherProviderRegistryV1& providers,
    const WeatherHdrInputV1& input,
    WeatherOpticalResultV1& output);

// H3.6B-012 isolated ellipsoid-cloud reference. Exactly integrates the
// squared polynomial envelope on the clipped ray, unlike GPU midpoint march.
// Supports one physical cloud, independent constant/no-op lighting, no fog.
// Explicit time drives advection. Output remains unchanged on failure.
bool EvaluateCloudHdrReferenceV1(const CloudLayerV1& layer,
    const WeatherProviderRegistryV1& providers,const WeatherHdrInputV1& input,
    float timeSeconds,WeatherOpticalResultV1& output);

// Independent high-resolution numerical oracle for a single ellipsoid with
// SunCloudLight. Lighting is already attenuated by the caller if desired.
// 512 view samples, 256 sun samples; no scene shadow geometry/multiple scatter.
bool EvaluateSunCloudHdrReferenceV1(const CloudLayerV1& layer,
    const WeatherProviderRegistryV1& providers,const WeatherHdrInputV1& input,
    float timeSeconds,const SceneLightingV1& lighting,WeatherOpticalResultV1& output);

} // namespace black::horizon
