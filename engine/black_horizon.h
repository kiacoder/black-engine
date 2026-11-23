#pragma once

// BH-001A: backend-neutral lighting data. No RHI or Black-Mesh dependency.
// Convention: directionToLight points FROM the surface TOWARD the light.
// All colors and intensities are linear (not sRGB).
#include <array>
#include <cstdint>

namespace black::horizon {

using Float3 = std::array<float, 3>;

struct DirectionalLight {
    Float3 directionToLight{0.0f, 1.0f, 0.0f};
    Float3 color{1.0f, 1.0f, 1.0f};
    float illuminanceLux = 1000.0f;
    friend bool operator==(const DirectionalLight&,
                           const DirectionalLight&) = default;
};

struct Surface {
    Float3 baseColor{0.8f, 0.8f, 0.8f};
    float metallic = 0.0f;
    float roughness = 0.5f;
};

struct LightingEnvironment {
    Float3 ambientRadiance{0.0f, 0.0f, 0.0f};
    friend bool operator==(const LightingEnvironment&,
                           const LightingEnvironment&) = default;
};

// H2/H1.0G: scene-owned sun contract. Keep the existing DirectionalLight as
// the shading input while giving atmosphere/shadows a stable shared sun source.
struct SunLightV1 {
    DirectionalLight directional{
        {0.45f, 0.78f, 0.55f},
        {1.0f, 1.0f, 1.0f},
        3.6f};
    float angularDiameterRadians = 0.00935f; // ~0.536 degrees.
    bool enabled = true;
    friend bool operator==(const SunLightV1&, const SunLightV1&) = default;
};

struct SceneLightingV1 {
    SunLightV1 sun{};
    // Preserve the accepted classic-preview ambient default while the
    // material PBR path remains direct+emissive until filtered IBL lands.
    LightingEnvironment environment{{0.32f, 0.37f, 0.47f}};
    friend bool operator==(const SceneLightingV1&,
                           const SceneLightingV1&) = default;
};

// Reject invalid inputs rather than silently repairing authored content.
bool Validate(const DirectionalLight& light) noexcept;
bool Validate(const Surface& surface) noexcept;
bool Validate(const LightingEnvironment& environment) noexcept;
bool Validate(const SunLightV1& sun) noexcept;
bool Validate(const SceneLightingV1& lighting) noexcept;

// Authoring/time-of-day helper. +Y is up; azimuth 0 points +Z and +pi/2
// points +X. Elevation is constrained to [-pi/2,+pi/2]. Transactional.
bool SunDirectionToLightFromAnglesV1(float azimuthRadians,
                                     float elevationRadians,
                                     Float3& outputDirection) noexcept;

// Single directional light for BH-001. Evaluation returns linear radiance;
// display transfer and exposure belong to the renderer, NOT this subsystem.
// Returns {0,0,0} on invalid inputs, including zero-length normals/views.
Float3 EvaluateDirect(const DirectionalLight& light, const Surface& surface,
                      const Float3& normal, const Float3& directionToViewer) noexcept;
Float3 EvaluateAmbient(const LightingEnvironment& environment,
                       const Surface& surface) noexcept;

} // namespace black::horizon
