#pragma once
// Horizon One H1.0D.2: tangent-space normal-mapped Cook-Torrance GGX direct
// lighting. Base color is sRGB at the resource level; metallic/roughness and
// normal textures are linear. Normal-map X/Y are scaled by glTF normalScale.
namespace black::horizon::shaders {

inline constexpr char kNormalMappedPbrVertexHlsl[] = R"BH(
struct VertexInput {
    float3 position : POSITION; float3 color : COLOR;
    float4 instRow0 : INSTANCE_WVP0; float4 instRow1 : INSTANCE_WVP1;
    float4 instRow2 : INSTANCE_WVP2; float4 instRow3 : INSTANCE_WVP3;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float4 tangent : TANGENT;
};
struct PixelInput {
    float4 position : SV_POSITION;
    float3 color : COLOR;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float3 tangent : TEXCOORD1;
    float tangentSign : TEXCOORD2;
    float2 receiverClipZW : TEXCOORD3;
};
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
cbuffer TangentFrame : register(b2) {
    float4 normalRow0; float4 normalRow1; float4 normalRow2;
    float4 tangentRow0; float4 tangentRow1; float4 tangentRow2;
}
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    bool hasInstance = (input.instRow3.w != 0.0) || (input.instRow0.x != 0.0) ||
                       (input.instRow1.y != 0.0) || (input.instRow2.z != 0.0);
    float4x4 wvp = hasInstance
        ? float4x4(input.instRow0,input.instRow1,input.instRow2,input.instRow3)
        : worldViewProjection;
    output.position = mul(float4(input.position,1),wvp);
    output.receiverClipZW=output.position.zw;
    output.color = input.color;
    output.normal = input.normal.x*normalRow0.xyz +
                    input.normal.y*normalRow1.xyz +
                    input.normal.z*normalRow2.xyz;
    output.tangent = input.tangent.x*tangentRow0.xyz +
                     input.tangent.y*tangentRow1.xyz +
                     input.tangent.z*tangentRow2.xyz;
    output.tangentSign = input.tangent.w*tangentRow0.w;
    output.uv = input.uv;
    return output;
}
)BH";

inline constexpr char kNormalMappedPbrPixelHlsl[] = R"BH(
struct PixelInput {
    float4 position : SV_POSITION;
    float3 color : COLOR;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float3 tangent : TEXCOORD1;
    float tangentSign : TEXCOORD2;
};
Texture2D albedoTexture : register(t3);
SamplerState albedoSampler : register(s3);
Texture2D metallicRoughnessTexture : register(t4);
SamplerState metallicRoughnessSampler : register(s4);
cbuffer TexturedPbrParams : register(b5) {
    float4 baseFactorMetallic;
    float4 roughnessEnvScale;
    float4 directionIntensity;
    float4 lightRgb;
    float4 viewDirection;
    float4 emissiveFactor;
    float4 alphaPolicy;
};
cbuffer SceneLightingV1 : register(b9) {
    float4 sceneDirection;
    float4 sceneColorAndLux;
    float4 sceneAmbientRadiance;
    float4 sceneLightingParameters;
};
Texture2D normalTexture : register(t6);
SamplerState normalSampler : register(s6);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);

float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float3 n=normalize(input.normal);
    float3 t=input.tangent-n*dot(n,input.tangent);
    t=normalize(t);
    float3 b=normalize(cross(n,t))*input.tangentSign;
    float3 sampled=normalTexture.SampleLevel(normalSampler,input.uv,0).rgb;
    float3 tangentNormal=float3(
        (sampled.r*2.0-1.0)*roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;

    float3 v=normalize(viewDirection.xyz);
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=albedoTexture.SampleLevel(albedoSampler,input.uv,0);
    float combinedAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5)
        clip(combinedAlpha-alphaPolicy.y);
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0);
    float metal=saturate(baseFactorMetallic.w*mr.b);
    float rough=max(0.045,saturate(roughnessEnvScale.x*mr.g));
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    float3 directRadiance=float3(0,0,0);
    if (nl>0.0 && nv>0.0 && sceneLightingParameters.x>0.5 && sceneColorAndLux.w>0.0) {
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
        directRadiance=(diffuse+spec)*sceneColorAndLux.xyz*sceneColorAndLux.w*nl;
    }
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+emissiveFactor.xyz,outputAlpha);
}
)BH";

inline constexpr char kNormalMappedPbrVertexGlsl[] = R"BH(#version 450
layout(push_constant) uniform Push {
    layout(offset=0) mat4 worldViewProjection;
    layout(offset=128) vec4 normalRow0;
    layout(offset=144) vec4 normalRow1;
    layout(offset=160) vec4 normalRow2;
    layout(offset=176) vec4 tangentRow0;
    layout(offset=192) vec4 tangentRow1;
    layout(offset=208) vec4 tangentRow2;
} pushConstants;
layout(location=0) in vec3 position;
layout(location=1) in vec3 color;
layout(location=2) in vec4 instanceRow0;
layout(location=3) in vec4 instanceRow1;
layout(location=4) in vec4 instanceRow2;
layout(location=5) in vec4 instanceRow3;
layout(location=6) in vec3 normal;
layout(location=7) in vec2 texcoord0;
layout(location=8) in vec4 tangent;
layout(location=0) out vec3 fragColor;
layout(location=1) out vec3 fragNormal;
layout(location=2) out vec2 fragUv;
layout(location=3) out vec3 fragTangent;
layout(location=4) out float fragTangentSign;
void main() {
    mat4 instanceWvp=mat4(instanceRow0,instanceRow1,instanceRow2,instanceRow3);
    mat4 wvp=(instanceRow3.w!=0.0 || instanceRow0.x!=0.0 ||
              instanceRow1.y!=0.0 || instanceRow2.z!=0.0)
        ? instanceWvp : pushConstants.worldViewProjection;
    gl_Position=wvp*vec4(position,1.0);
    fragColor=color;
    fragNormal=normal.x*pushConstants.normalRow0.xyz +
               normal.y*pushConstants.normalRow1.xyz +
               normal.z*pushConstants.normalRow2.xyz;
    fragTangent=tangent.x*pushConstants.tangentRow0.xyz +
                tangent.y*pushConstants.tangentRow1.xyz +
                tangent.z*pushConstants.tangentRow2.xyz;
    fragTangentSign=tangent.w*pushConstants.tangentRow0.w;
    fragUv=texcoord0;
}
)BH";

inline constexpr char kNormalMappedPbrPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
void main() {
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=textureLod(normalTexture,fragUv,0.0).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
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
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
} // namespace black::horizon::shaders
