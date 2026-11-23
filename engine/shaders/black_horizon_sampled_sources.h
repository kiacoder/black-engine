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

// H1.0B.5: fixed outside-[0,1] UV probe. A 2x2 texture sampled at
// (1.25,1.25) distinguishes all four independent U/V Repeat/Clamp modes.
// The pipeline still carries the production Texture2D@3 + UBO@5 + Cube@7
// layout so per-binding sampler state is tested.
inline constexpr char kAddressProbePixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D colorTexture : register(t3);
SamplerState colorSampler : register(s3);
float4 PSMain(PixelInput input) : SV_TARGET {
    return colorTexture.SampleLevel(colorSampler,float2(1.25,1.25),0.0);
}
)BH";
inline constexpr char kAddressProbePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D colorTexture;
void main() {
    outColor = textureLod(colorTexture,vec2(1.25,1.25),0.0);
}
)BH";

// H1.0B.6: explicit LOD1 probe for uploaded Texture2D mip chains.
inline constexpr char kMipProbePixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D colorTexture : register(t3);
SamplerState colorSampler : register(s3);
float4 PSMain(PixelInput input) : SV_TARGET {
    return colorTexture.SampleLevel(colorSampler,float2(0.5,0.5),1.0);
}
)BH";
inline constexpr char kMipProbePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D colorTexture;
void main() {
    outColor = textureLod(colorTexture,vec2(0.5,0.5),1.0);
}
)BH";

 // H0.1C.3: two sampled Texture2Ds + a real 256-byte uniform buffer.
 // Logical slots: texture A = 3, weights = 5, texture B = 7.
 // The same per-draw resource layout is consumed by D3D12 and Vulkan.
inline constexpr char kTextureLightPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D textureA : register(t3);
SamplerState samplerA : register(s3);
Texture2D textureB : register(t7);
SamplerState samplerB : register(s7);
cbuffer LightingWeights : register(b5) { float4 weights; };
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 a = textureA.SampleLevel(samplerA, float2(0.5,0.5), 0).rgb;
    float3 b = textureB.SampleLevel(samplerB, float2(0.5,0.5), 0).rgb;
    return float4(a*weights.x + b*weights.y, 1.0);
}
)BH";
inline constexpr char kTextureLightPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D textureA;
layout(set=0,binding=7) uniform sampler2D textureB;
layout(set=0,binding=5,std140) uniform LightingWeights {
    vec4 weights;
} light;
void main() {
    vec3 a = textureLod(textureA, vec2(0.5,0.5), 0).rgb;
    vec3 b = textureLod(textureB, vec2(0.5,0.5), 0).rgb;
    outColor = vec4(a*light.weights.x + b*light.weights.y, 1.0);
}
)BH";

 // H0.2A: prove that an HDR fragment output survives in a 16-bit float
 // render target *before* display mapping. Output contains R=4.0 (>1).
inline constexpr char kHdrRadiancePixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
float4 PSMain(PixelInput input) : SV_TARGET {
    return float4(4.0, 1.0, 0.25, 1.0);
}
)BH";
inline constexpr char kHdrRadiancePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
void main() {
    outColor = vec4(4.0, 1.0, 0.25, 1.0);
}
)BH";

// H0.2C.3B.2: one material Texture2D + HDR environment Cube +
// real descriptor-backed light weights, in ONE fragment draw.
// This proves correct typed resource binding, not a physically based BRDF.
// Logical resources: albedo t3/s3, light b5, environment t7/s7.
inline constexpr char kEnvironmentMaterialPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D albedoMap : register(t3);
SamplerState albedoSampler : register(s3);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);
cbuffer EnvironmentWeights : register(b5) { float4 weights; };
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 albedo = albedoMap.SampleLevel(albedoSampler,float2(0.5,0.5),0.0).rgb;
    float3 radiance = environment.SampleLevel(environmentSampler,
                                             normalize(input.color),0.0).rgb;
    float3 sum = albedo * weights.x + radiance * weights.y;
    return float4(sum/(1.0+sum),1.0);
}
)BH";
inline constexpr char kEnvironmentMaterialPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 direction;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoMap;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform EnvironmentWeights { vec4 weights; } light;
void main() {
    vec3 albedo = textureLod(albedoMap,vec2(0.5,0.5),0.0).rgb;
    vec3 radiance = textureLod(environment,normalize(direction),0.0).rgb;
    vec3 sum = albedo * light.weights.x + radiance * light.weights.y;
    outColor = vec4(sum/(vec3(1.0)+sum),1.0);
}
)BH";

// Tone mapping is explicit, after HDR sampling, into a separate RGBA8
// output: Reinhard linear x/(1+x). This fixture is not the production
// filmic tonemapper or sRGB display transform.
inline constexpr char kHdrTonePixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D hdrTexture : register(t0);
SamplerState hdrSampler : register(s0);
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 radiance = hdrTexture.SampleLevel(hdrSampler, float2(0.5,0.5), 0.0).rgb;
    return float4(radiance/(1.0+radiance), 1.0);
}
)BH";
inline constexpr char kHdrTonePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D hdrTexture;
void main() {
    vec3 radiance = textureLod(hdrTexture, vec2(0.5,0.5), 0.0).rgb;
    outColor = vec4(radiance/(vec3(1.0)+radiance), 1.0);
}
)BH";

 // H0.2B: direction-addressed RGBA16_Float cubemap, explicit mip sampling.
 // The vertex COLOR is an arbitrary signed 3D direction (not display RGB).
inline constexpr char kCubeLod0PixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
TextureCube environment : register(t3);
SamplerState environmentSampler : register(s3);
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 hdr = environment.SampleLevel(environmentSampler, normalize(input.color), 0.0).rgb;
    return float4(hdr/(1.0+hdr), 1.0);
}
)BH";
inline constexpr char kCubeLod1PixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
TextureCube environment : register(t3);
SamplerState environmentSampler : register(s3);
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 hdr = environment.SampleLevel(environmentSampler, normalize(input.color), 1.0).rgb;
    return float4(hdr/(1.0+hdr), 1.0);
}
)BH";
inline constexpr char kCubeLod0PixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 direction;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform samplerCube environment;
void main() {
    vec3 hdr = textureLod(environment, normalize(direction), 0.0).rgb;
    outColor = vec4(hdr/(vec3(1.0)+hdr),1.0);
}
)BH";
inline constexpr char kCubeLod1PixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 direction;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform samplerCube environment;
void main() {
    vec3 hdr = textureLod(environment, normalize(direction), 1.0).rgb;
    outColor = vec4(hdr/(vec3(1.0)+hdr),1.0);
}
)BH";

// H0.2C.3B: scene-wide per-pixel HDR composite. Expects a fragment-sampled
// RGBA16_Float scene target at logical Texture2D slot zero. Exposure comes
// from identical RGB vertex attributes of the full-screen triangle.
// Deliberately simple linear Reinhard operator, NOT final ACES/sRGB output.
inline constexpr char kHdrSceneCompositePixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D sceneHdr : register(t0);
SamplerState sceneSampler : register(s0);
float4 PSMain(PixelInput input) : SV_TARGET {
    uint width, height;
    sceneHdr.GetDimensions(width,height);
    float2 uv = input.position.xy / max(float2(width,height),float2(1.0,1.0));
    float3 hdr = max(sceneHdr.SampleLevel(sceneSampler,uv,0.0).rgb,float3(0.0,0.0,0.0));
    float exposure = max(input.color.r,0.00001);
    float3 scaledRadiance = hdr * exposure;
    return float4(scaledRadiance / (1.0 + scaledRadiance), 1.0);
}
)BH";
inline constexpr char kHdrSceneCompositePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D sceneHdr;
void main() {
    vec2 uv = gl_FragCoord.xy / vec2(textureSize(sceneHdr,0));
    vec3 hdr = max(textureLod(sceneHdr,uv,0.0).rgb,vec3(0.0));
    float exposure = max(fragColor.r,0.00001);
    vec3 linear = hdr * exposure;
    outColor = vec4(linear / (vec3(1.0) + linear), 1.0);
}
)BH";
} // namespace black::horizon::shaders
