#pragma once
// BH-001C.5: fragment-stage Cook-Torrance GGX BRDF parity with EvaluateDirect.
// Uses interpolated world normals from BH-001C.4 vertex shader.
namespace black::horizon::shaders {
inline constexpr char kMaterialPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; float3 normal : NORMAL; };
cbuffer DirectionalLightingV1 : register(b1) {
    float4 bhDirection; float4 bhColorLux; float4 bhAmbient; float4 bhParameters;
};
cbuffer MaterialV1 : register(b3) {
    float4 bhBaseMetallic; float4 bhRoughnessView;
}
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 n=normalize(input.normal);
    float3 l=normalize(bhDirection.xyz);
    float3 v=normalize(bhRoughnessView.yzw);
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    if (nl<=0 || nv<=0 || bhParameters.x<0.5 || bhColorLux.w<=0)
        return float4(0,0,0,1);
    float3 h=normalize(l+v);
    float nh=saturate(dot(n,h)), vh=saturate(dot(v,h));
    float rough=bhRoughnessView.x, metal=bhBaseMetallic.w;
    float alpha=rough*rough, a2=alpha*alpha;
    float den=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*den*den);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
    float3 F0=0.04*(1.0-metal)+bhBaseMetallic.xyz*metal;
    float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
    float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
    float3 diffuse=(1.0-F)*(1.0-metal)*bhBaseMetallic.xyz/3.14159265358979323846;
    float3 result=(diffuse+spec)*bhColorLux.xyz*bhColorLux.w*nl;
    return float4(saturate(result),1);
}
)BH";
inline constexpr char kMaterialPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=0) out vec4 outColor;
layout(push_constant) uniform BhCombined {
    layout(offset=64) vec4 bhDirection;
    layout(offset=80) vec4 bhColorLux;
    layout(offset=96) vec4 bhAmbient;
    layout(offset=112) vec4 bhParameters;
    layout(offset=176) vec4 bhBaseMetallic;
    layout(offset=192) vec4 bhRoughnessView;
} bh;
void main() {
    vec3 n=normalize(fragNormal);
    vec3 l=normalize(bh.bhDirection.xyz);
    vec3 v=normalize(bh.bhRoughnessView.yzw);
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    if(nl<=0.0 || nv<=0.0 || bh.bhParameters.x<0.5 || bh.bhColorLux.w<=0.0) {
        outColor=vec4(0.0,0.0,0.0,1.0);return;
    }
    vec3 halfVector=normalize(l+v);
    float nh=max(dot(n,halfVector),0.0), vh=max(dot(v,halfVector),0.0);
    float rough=bh.bhRoughnessView.x, metal=bh.bhBaseMetallic.w;
    float alpha=rough*rough, a2=alpha*alpha;
    float den=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*den*den);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
    vec3 F0=vec3(0.04)*(1.0-metal)+bh.bhBaseMetallic.xyz*metal;
    vec3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
    vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
    vec3 diffuse=(1.0-F)*(1.0-metal)*bh.bhBaseMetallic.xyz/3.14159265358979323846;
    vec3 result=(diffuse+spec)*bh.bhColorLux.xyz*bh.bhColorLux.w*nl;
    outColor=vec4(clamp(result,0.0,1.0),1.0);
}
)BH";
} // namespace black::horizon::shaders
