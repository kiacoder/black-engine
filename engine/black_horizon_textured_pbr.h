#pragma once

// Horizon One H1.0A: backend-independent material/light parameters for
// the textured direct GGX shader. All RGB values here are LINEAR.
// The sampled RGBA8_Unorm texture is also interpreted as linear until the
// later explicit sRGB material-texture resource contract is implemented.
#include "black_horizon.h"
#include "material_asset.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace black::horizon {

// std140 and HLSL cbuffer-compatible 16 x float4 = one 256-byte CBV.
// No Vulkan push-constant expansion beyond the existing 176-byte normal ABI.
struct alignas(16) GpuTexturedPbrV1 {
    float baseFactorMetallic[4]{};    // RGB linear factor, A metallic
    float roughnessEnvScale[4]{};     // x perceptual roughness >= .045
                                      // y diagnostic non-PBR environment weight
    float directionIntensity[4]{};   // normalized direction TO light, w intensity
    float lightRgb[4]{};             // xyz linear light color
    float viewDirection[4]{};        // normalized direction TO viewer
    float emissiveFactor[4]{};       // xyz linear core glTF emissive factor
    float alphaPolicy[4]{};          // x factor A, y cutoff, z AlphaModeV1, w double-sided
    float reserved[36]{};           // guaranteed 256 byte stable descriptor ABI
};
static_assert(sizeof(GpuTexturedPbrV1) == 256);
static_assert(alignof(GpuTexturedPbrV1) == 16);
static_assert(offsetof(GpuTexturedPbrV1, roughnessEnvScale) == 16);
static_assert(offsetof(GpuTexturedPbrV1, viewDirection) == 64);
static_assert(offsetof(GpuTexturedPbrV1, emissiveFactor) == 80);
static_assert(offsetof(GpuTexturedPbrV1, alphaPolicy) == 96);
static_assert(std::is_standard_layout_v<GpuTexturedPbrV1>);
static_assert(std::is_trivially_copyable_v<GpuTexturedPbrV1>);

struct TexturedPbrMaterialV1 {
    Float3 baseColorFactor{1.0f,1.0f,1.0f};
    float metallic = 0.0f;
    // Authored factor may legally be zero (glTF). The BRDF applies the
    // numerical GGX floor only after all texture/factor multiplication.
    float perceptualRoughness = 0.5f;
    // glTF normalTexture.scale; signed finite values are valid. Ignored by
    // non-normal-mapped shaders but packed into the shared 256-byte UBO.
    float normalScale = 1.0f;
    // Core glTF emissive factor. Linear RGB in [0,1]; strength extensions
    // are deliberately outside this bounded v1 slice.
    Float3 emissiveFactor{0.0f,0.0f,0.0f};
    float baseColorAlpha = 1.0f;
    AlphaModeV1 alphaMode = AlphaModeV1::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    // Diagnostic, NOT GGX prefiltered IBL. Default zero.
    float diagnosticEnvironmentWeight = 0.0f;
};

// Rejects invalid authored material, light or view values WITHOUT mutating
// output. The source albedo texel is sampled in the shader, not copied here.
bool PackTexturedPbrV1(const TexturedPbrMaterialV1& material,
                       const DirectionalLight& light,
                       const Float3& directionToViewer,
                       GpuTexturedPbrV1& out) noexcept;

// CPU oracle: the BRDF is Black-Horizon's already-tested EvaluateDirect.
// For diagnostic environment only, add the *unfiltered* radiance sampled
// along the world normal times diffuse albedo; NOT production IBL.
Float3 EvaluateTexturedPbrV1(const TexturedPbrMaterialV1& material,
                            const DirectionalLight& light,
                            const Float3& directionToViewer,
                            const Float3& normal,
                            const Float3& linearAlbedoTexel,
                            const Float3& environmentRadiance,
                            const Float3& linearEmissiveTexel =
                                Float3{1.0f,1.0f,1.0f}) noexcept;

// H1.0F.2 CPU coverage oracle. OPAQUE ignores authored alpha and returns 1;
// MASK combines factor*texture alpha and reports whether the fragment survives;
// BLEND preserves the combined alpha for the later blend-state milestone.
bool EvaluateMaterialAlphaV1(const TexturedPbrMaterialV1& material,
                             float sampledBaseAlpha,
                             float& outAlpha,
                             bool& outVisible) noexcept;

} // namespace black::horizon
