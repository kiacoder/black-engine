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
};

struct Surface {
    Float3 baseColor{0.8f, 0.8f, 0.8f};
    float metallic = 0.0f;
    float roughness = 0.5f;
};

struct LightingEnvironment {
    Float3 ambientRadiance{0.0f, 0.0f, 0.0f};
};

// Reject invalid inputs rather than silently repairing authored content.
bool Validate(const DirectionalLight& light) noexcept;
bool Validate(const Surface& surface) noexcept;
bool Validate(const LightingEnvironment& environment) noexcept;

// Single directional light for BH-001. Evaluation returns linear radiance;
// display transfer and exposure belong to the renderer, NOT this subsystem.
// Returns {0,0,0} on invalid inputs, including zero-length normals/views.
Float3 EvaluateDirect(const DirectionalLight& light, const Surface& surface,
                      const Float3& normal, const Float3& directionToViewer) noexcept;
Float3 EvaluateAmbient(const LightingEnvironment& environment,
                       const Surface& surface) noexcept;

} // namespace black::horizon
