#pragma once
// Horizon One H0.1: graphics texture-sampling proof, not production material
// shaders. D3D12 t0/s0; Vulkan set=0 binding=0 combined sampler.
namespace black::horizon::shaders {
inline constexpr char kSampledPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D colorTexture : register(t0);
SamplerState colorSampler : register(s0);
float4 PSMain(PixelInput input) : SV_TARGET {
    return colorTexture.SampleLevel(colorSampler, float2(0.5,0.5), 0.0);
}
)BH";
inline constexpr char kSampledPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D colorTexture;
void main() {
    outColor = textureLod(colorTexture,vec2(0.5,0.5),0.0);
}
)BH";

// H0.1C.2 shader deliberately binds at logical resource slot 3, proving
// that the versioned layout maps to HLSL t3/s3 and Vulkan set=0,binding=3.
inline constexpr char kSampledLayoutPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D colorTexture : register(t3);
SamplerState colorSampler : register(s3);
float4 PSMain(PixelInput input) : SV_TARGET {
    return colorTexture.SampleLevel(colorSampler, float2(0.5,0.5), 0.0);
}
)BH";
inline constexpr char kSampledLayoutPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D colorTexture;
void main() {
    outColor = textureLod(colorTexture,vec2(0.5,0.5),0.0);
}
)BH";
} // namespace black::horizon::shaders
