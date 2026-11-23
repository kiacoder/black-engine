#pragma once

// Horizon One H3.1 / BH-040: backend-neutral atmosphere physics inputs and
// CPU reference transmittance. This module deliberately has no RHI dependency.
// Positions are planet-centered meters. +Y is not special to the math itself;
// Scene authoring may place the camera at {0, planetRadius + altitude, 0}.

#include "black_horizon.h"

#include <cstdint>

namespace black::horizon {

struct AtmosphereSettingsV1 {
    // Earth-like defaults, expressed in SI units.
    float planetRadiusMeters = 6'360'000.0f;
    float atmosphereRadiusMeters = 6'460'000.0f;

    Float3 rayleighScatteringPerMeter{
        5.802e-6f, 13.558e-6f, 33.100e-6f};
    float rayleighScaleHeightMeters = 8'000.0f;

    Float3 mieScatteringPerMeter{
        3.996e-6f, 3.996e-6f, 3.996e-6f};
    Float3 mieExtinctionPerMeter{
        4.440e-6f, 4.440e-6f, 4.440e-6f};
    float mieScaleHeightMeters = 1'200.0f;
    float miePhaseG = 0.8f;

    Float3 ozoneAbsorptionPerMeter{
        0.650e-6f, 1.881e-6f, 0.085e-6f};
    float ozoneCenterHeightMeters = 25'000.0f;
    float ozoneHalfWidthMeters = 15'000.0f;

    Float3 groundAlbedo{0.1f, 0.1f, 0.1f};

    friend bool operator==(const AtmosphereSettingsV1&,
                           const AtmosphereSettingsV1&) = default;
};

struct SceneAtmosphereV1 {
    AtmosphereSettingsV1 settings{};
    // Engine-world Y corresponding to physical ground altitude zero.
    // The atmosphere math remains planet-centered internally; Renderer maps
    // cameraWorldY-worldGroundY into the LUT camera altitude.
    float worldGroundY = 0.0f;
    bool enabled = false;
    friend bool operator==(const SceneAtmosphereV1&,
                           const SceneAtmosphereV1&) = default;
};

struct AtmosphereDensityV1 {
    float rayleigh = 0.0f;
    float mie = 0.0f;
    float ozone = 0.0f;
};

// H3.2: stable parameter payload for native transmittance-LUT generation.
// The RHI still allocates backend-aligned 256-byte uniform buffers; this
// packed physics block occupies the first 128 bytes.
struct alignas(16) GpuAtmosphereV1 {
    float radiiScaleHeights[4]{};
    float rayleighScattering[4]{};
    float mieScatteringPhase[4]{};
    float mieExtinction[4]{};
    float ozoneAbsorption[4]{};
    float ozoneLayer[4]{};
    float groundAlbedo[4]{};
    float reserved[4]{};
};
static_assert(sizeof(GpuAtmosphereV1)==128);
static_assert(alignof(GpuAtmosphereV1)==16);

inline constexpr std::uint32_t kAtmosphereTransmittanceLutWidthV1=256;
inline constexpr std::uint32_t kAtmosphereTransmittanceLutHeightV1=64;
inline constexpr std::uint32_t kAtmosphereTransmittanceSamplesV1=64;

bool Validate(const AtmosphereSettingsV1& settings) noexcept;
bool Validate(const SceneAtmosphereV1& atmosphere) noexcept;
bool PackAtmosphereV1(const AtmosphereSettingsV1& settings,
                      GpuAtmosphereV1& output) noexcept;
// H3.4 view-specialized pack. reserved[0] carries camera altitude in meters;
// all H3.1-H3.3 fields remain byte-identical.
bool PackAtmosphereViewV1(const AtmosphereSettingsV1& settings,
                          float cameraAltitudeMeters,
                          GpuAtmosphereV1& output) noexcept;

// Maps normalized transmittance-LUT UV to the planet-centered ray represented
// by that texel, using the Hillaire-style (rho,d) parameterization. u/v must
// both be in [0,1]. Output is transactional.
bool AtmosphereTransmittanceLutUvToRayV1(
    const AtmosphereSettingsV1& settings,
    float u,float v,
    Float3& outputPositionMeters,
    Float3& outputDirection) noexcept;

// Inverse of the accepted transmittance parameterization for rays that reach
// atmosphere top without first entering the solid planet. Used by later LUT
// passes to sample the H3.2 transmittance texture. Transactional.
bool AtmosphereTransmittanceRayToLutUvV1(
    const AtmosphereSettingsV1& settings,
    const Float3& planetRelativePositionMeters,
    const Float3& direction,
    float& outputU,float& outputV) noexcept;

// H3.3: Hillaire-style isotropic high-order multiple-scattering transfer LUT.
// u = 0.5 + 0.5*cos(sun zenith); v = normalized altitude.
inline constexpr std::uint32_t kAtmosphereMultipleScatteringLutWidthV1=32;
inline constexpr std::uint32_t kAtmosphereMultipleScatteringLutHeightV1=32;
inline constexpr std::uint32_t kAtmosphereMultipleScatteringDirectionsV1=64;
inline constexpr std::uint32_t kAtmosphereMultipleScatteringRaySamplesV1=20;

bool AtmosphereMultipleScatteringLutUvToStateV1(
    const AtmosphereSettingsV1& settings,
    float u,float v,
    Float3& outputPositionMeters,
    Float3& outputSunDirectionToLight) noexcept;

// Returns Psi_ms, the RGB isotropic multiple-scattering transfer factor
// (sr^-1) for unit directional-light illuminance. The implementation follows
// the H3.3 approximation: average second-order scattering and f_ms over a
// uniform sphere of directions, then amplify by 1/(1-f_ms). Terrain/mesh
// visibility is intentionally not part of this LUT; the solid planet is.
// Invalid input leaves output unchanged.
bool EvaluateAtmosphereMultipleScatteringV1(
    const AtmosphereSettingsV1& settings,
    const Float3& planetRelativePositionMeters,
    const Float3& sunDirectionToLight,
    std::uint32_t directionCount,
    std::uint32_t raySampleCount,
    Float3& outputPsiMs) noexcept;

// H3.4: sky-view transfer LUT. The reference implementation uses a
// horizon-aware nonlinear latitude mapping and a squared Sun-plane coordinate.
inline constexpr std::uint32_t kAtmosphereSkyViewLutWidthV1=192;
inline constexpr std::uint32_t kAtmosphereSkyViewLutHeightV1=108;
inline constexpr std::uint32_t kAtmosphereSkyViewSamplesV1=30;

// Maps a sky-view texel UV to a canonical planet-centered Y-up view ray.
// The Sun azimuth is canonicalized into +X; only its zenith cosine matters.
// Camera altitude must be inside the atmosphere. Transactional.
bool AtmosphereSkyViewLutUvToRayV1(
    const AtmosphereSettingsV1& settings,
    float cameraAltitudeMeters,
    const Float3& sunDirectionToLight,
    float u,float v,
    Float3& outputCameraPositionMeters,
    Float3& outputViewDirection,
    Float3& outputCanonicalSunDirection) noexcept;

// Forward map used by the real sky background: arbitrary world-space view
// direction -> sky-view LUT UV for the authored Sun. Camera position is
// planet-centered and must remain inside the atmosphere. Transactional.
bool AtmosphereSkyViewRayToLutUvV1(
    const AtmosphereSettingsV1& settings,
    const Float3& planetRelativeCameraPositionMeters,
    const Float3& viewDirection,
    const Float3& sunDirectionToLight,
    float& outputU,float& outputV) noexcept;

// Unit-Sun sky transfer (sr^-1) along a view ray. Single scattering uses
// Rayleigh + Cornette-Shanks Mie phases; higher orders use the H3.3 Psi_ms
// CPU oracle. The view march uses 30 quadratic segments with the reference
// 0.3-in-segment sample location. The solid planet terminates the ray but
// is not shaded here. Invalid input leaves output unchanged.
bool EvaluateAtmosphereSkyRadianceV1(
    const AtmosphereSettingsV1& settings,
    const Float3& planetRelativeCameraPositionMeters,
    const Float3& viewDirection,
    const Float3& sunDirectionToLight,
    std::uint32_t sampleCount,
    Float3& outputUnitSunRadiance) noexcept;

// Production-LUT CPU oracle: same sky integration as above, but samples
// bilinearly reconstructed H3.2 (256x64) and H3.3 (32x32) CPU LUT texels.
// This separates shader/descriptor errors from the deliberate finite-LUT
// approximation relative to EvaluateAtmosphereSkyRadianceV1.
bool EvaluateAtmosphereSkyRadianceLutApproxV1(
    const AtmosphereSettingsV1& settings,
    const Float3& planetRelativeCameraPositionMeters,
    const Float3& viewDirection,
    const Float3& sunDirectionToLight,
    std::uint32_t sampleCount,
    Float3& outputUnitSunRadiance) noexcept;

// Visible Sun disk luminance derived from the same Scene Sun's angular
// diameter and illuminance. The sky-view LUT intentionally excludes the disk;
// composite this term after LUT sampling. Atmospheric transmittance and solid
// planet occlusion are applied. Invalid input is transactional.
bool EvaluateAtmosphereSunDiskLuminanceV1(
    const AtmosphereSettingsV1& settings,
    const SunLightV1& sun,
    const Float3& planetRelativeCameraPositionMeters,
    const Float3& viewDirection,
    Float3& outputLuminance) noexcept;

// CPU oracle for the H3.4B real background composite. It bilinearly samples
// the same finite 192x108 sky-view approximation used on GPU, scales unit-Sun
// transfer by the authored Scene Sun color/illuminance, then adds the physical
// disk term. This deliberately measures finite-LUT behavior rather than the
// continuous sky integral.
bool EvaluateAtmosphereBackgroundRadianceLutApproxV1(
    const AtmosphereSettingsV1& settings,
    const SunLightV1& sun,
    const Float3& planetRelativeCameraPositionMeters,
    const Float3& viewDirection,
    Float3& outputRadiance) noexcept;

// Returns normalized density multipliers at an altitude above the ground.
// Altitudes outside [0, atmosphere thickness] are accepted and return zero
// above the atmosphere; negative altitude is rejected transactionally.
bool AtmosphereDensityAtAltitudeV1(
    const AtmosphereSettingsV1& settings,
    float altitudeMeters,
    AtmosphereDensityV1& output) noexcept;

// Positive distance from a point/ray to the next outer-atmosphere boundary.
// Direction need only be finite and nonzero; it is normalized internally.
// Returns false when the ray has no forward intersection.
bool DistanceToAtmosphereBoundaryV1(
    const AtmosphereSettingsV1& settings,
    const Float3& planetRelativePositionMeters,
    const Float3& direction,
    float& outputDistanceMeters) noexcept;

// Reference optical-depth integration from the ray origin toward space.
// - RGB result is unitless transmittance in [0,1].
// - Rays that enter the solid planet are fully occluded => {0,0,0}.
// - Origins above the atmosphere are supported.
// - sampleCount is deliberately explicit so GPU/LUT convergence can be
//   checked against the same numerical contract later.
// Invalid input leaves output unchanged and returns false.
bool EvaluateAtmosphereTransmittanceToSpaceV1(
    const AtmosphereSettingsV1& settings,
    const Float3& planetRelativePositionMeters,
    const Float3& direction,
    std::uint32_t sampleCount,
    Float3& outputTransmittance) noexcept;

} // namespace black::horizon
