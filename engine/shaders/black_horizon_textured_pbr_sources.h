#pragma once
// Horizon One H1.0A: textured Cook-Torrance GGX *direct* lighting.
// Uses BH-001C.4 interpolated world normal and H0.2C.3B.2 simultaneous
// 2D Texture/Cube/Uniform bindings. RGB values are linear throughout.
// There is no final tone mapping here; output remains HDR linear.
// The unfiltered environment sample is a clearly optional DIAGNOSTIC
// term, not diffuse irradiance or GGX-reflection prefilter.
namespace black::horizon::shaders {
inline constexpr char kTexturedPbrPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; float3 normal : NORMAL; };
Texture2D albedoTexture : register(t3);
SamplerState albedoSampler : register(s3);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);
cbuffer TexturedPbrParams : register(b5) {
    float4 baseFactorMetallic;
    float4 roughnessEnvScale;
    float4 directionIntensity;
    float4 lightRgb;
    float4 viewDirection;
};
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 n=normalize(input.normal);
    float3 v=normalize(viewDirection.xyz);
    float3 l=normalize(directionIntensity.xyz);
    float3 base=albedoTexture.SampleLevel(albedoSampler,float2(0.5,0.5),0).rgb*
                baseFactorMetallic.xyz;
    float metal=baseFactorMetallic.w;
    float rough=roughnessEnvScale.x;
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    float3 directRadiance=float3(0,0,0);
    if (nl>0.0 && nv>0.0 && directionIntensity.w>0.0) {
        float3 halfVec=normalize(l+v);
        float nh=saturate(dot(n,halfVec));
        float vh=saturate(dot(v,halfVec));
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        float3 F0=0.04*(1.0-metal)+base*metal;
        float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        float3 diffuse=(1.0-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*lightRgb.xyz*directionIntensity.w*nl;
    }
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
    }
    return float4(directRadiance+diagnosticEnvironment,1.0);
}
)BH";

inline constexpr char kTexturedPbrPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
} params;
void main() {
    vec3 n=normalize(fragNormal);
    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(params.directionIntensity.xyz);
    vec3 base=textureLod(albedoTexture,vec2(0.5,0.5),0.0).rgb*
              params.baseFactorMetallic.xyz;
    float metal=params.baseFactorMetallic.w;
    float rough=params.roughnessEnvScale.x;
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && params.directionIntensity.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*params.lightRgb.xyz*params.directionIntensity.w*nl;
    }
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    outColor=vec4(directRadiance+diagnosticEnvironment,1.0);
}
)BH";
} // namespace black::horizon::shaders
