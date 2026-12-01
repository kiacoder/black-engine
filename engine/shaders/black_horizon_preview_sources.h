#pragma once
// BH-001D visual demo shader: GGX direct light plus vertex color,
// soft constant ambient, Reinhard tone mapping and linear-to-display gamma.
// The separately verified kMaterialPixel* shaders remain untouched.
namespace black::horizon::shaders {
inline constexpr char kPreviewPixelHlsl[] = R"BH(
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
    float3 baseColor=saturate(input.color * bhBaseMetallic.xyz);
    float metal=bhBaseMetallic.w, rough=bhRoughnessView.x;
    float3 direct=0.0;
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    if(nl>0.0 && nv>0.0 && bhParameters.x>0.5 && bhColorLux.w>0.0) {
        float3 h=normalize(l+v);
        float nh=saturate(dot(n,h)), vh=saturate(dot(v,h));
        float alpha=rough*rough, a2=alpha*alpha;
        float den=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*den*den);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        float3 F0=0.04*(1.0-metal)+baseColor*metal;
        float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        float3 diffuse=(1.0-F)*(1.0-metal)*baseColor/3.14159265358979323846;
        direct=(diffuse+spec)*bhColorLux.xyz*bhColorLux.w*nl;
    }
    float3 f0=0.04*(1.0-metal)+baseColor*metal;
    // Analytic studio reflection cards are a temporary visual reference,
    // NOT environment-map reflections or GI. Their width follows roughness.
    float3 reflection=reflect(-v,n);
    float exponent=lerp(150.0,8.0,rough);
    float cardA=pow(saturate(dot(reflection,normalize(float3(-0.45,0.50,0.74)))),exponent);
    float cardB=pow(saturate(dot(reflection,normalize(float3(0.58,0.18,0.80)))),exponent*0.60);
    float3 cards=f0*(cardA*2.7+cardB*1.1)*(1.0-0.48*rough);
    float3 ambient=baseColor*bhAmbient.xyz*(1.0-metal)*0.70 +
                   f0*bhAmbient.xyz*0.32;
    float3 radiance=max(direct+ambient+cards,0.0);
    // H3.5B preview: the source RGB and effective optical extinction are
    // derived from the physical atmosphere CPU reference. This is a local
    // homogeneous approximation using the fragment's view-space depth,
    // not a full direction-dependent aerial perspective volume. Slot w=0
    // disables the experiment and exactly preserves legacy shading.
    if (bhAmbient.w>0.0 && bhDirection.w>0.0) {
        // In D3D12 SV_POSITION.w is the interpolated view-space clip W.
        // Unlike Vulkan gl_FragCoord.w it must NOT be reciprocated.
        float viewMeters=bhAmbient.w*max(input.position.w,0.0);
        float throughput=exp(-min(80.0,bhDirection.w*viewMeters));
        radiance=radiance*throughput+
                 bhParameters.yzw*(1.0-throughput);
    }
    float3 mapped=(radiance*(2.51*radiance+0.03))/
                  (radiance*(2.43*radiance+0.59)+0.14);
    float3 displayColor=pow(saturate(mapped),1.0/2.2);
    return float4(saturate(displayColor),1.0);
}
)BH";
inline constexpr char kPreviewPixelGlsl[] = R"BH(#version 450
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
    vec3 baseColor=clamp(fragColor*bh.bhBaseMetallic.xyz,0.0,1.0);
    float metal=bh.bhBaseMetallic.w, rough=bh.bhRoughnessView.x;
    vec3 direct=vec3(0.0);
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl>0.0 && nv>0.0 && bh.bhParameters.x>0.5 && bh.bhColorLux.w>0.0) {
        vec3 h=normalize(l+v);
        float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
        float alpha=rough*rough,a2=alpha*alpha;
        float den=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*den*den);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k),g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+baseColor*metal;
        vec3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(1.0-F)*(1.0-metal)*baseColor/3.14159265358979323846;
        direct=(diffuse+spec)*bh.bhColorLux.xyz*bh.bhColorLux.w*nl;
    }
    vec3 f0=vec3(0.04)*(1.0-metal)+baseColor*metal;
    // Analytic reflection cards, not environment reflection probes or GI.
    vec3 reflection=reflect(-v,n);
    float exponent=mix(150.0,8.0,rough);
    float cardA=pow(max(dot(reflection,normalize(vec3(-0.45,0.50,0.74))),0.0),exponent);
    float cardB=pow(max(dot(reflection,normalize(vec3(0.58,0.18,0.80))),0.0),exponent*0.60);
    vec3 cards=f0*(cardA*2.7+cardB*1.1)*(1.0-0.48*rough);
    vec3 ambient=baseColor*bh.bhAmbient.xyz*(1.0-metal)*0.70 +
                 f0*bh.bhAmbient.xyz*0.32;
    vec3 radiance=max(direct+ambient+cards,vec3(0.0));
    // H3.5B local homogeneous prototype: gl_FragCoord.w is reciprocal
    // view depth, matching SV_POSITION.w on native Direct3D.
    if(bh.bhAmbient.w>0.0 && bh.bhDirection.w>0.0) {
        // Vulkan gl_FragCoord.w is reciprocal view-space clip W.
        float viewMeters=bh.bhAmbient.w/max(gl_FragCoord.w,0.000001);
        float throughput=exp(-min(80.0,bh.bhDirection.w*viewMeters));
        radiance=radiance*throughput+
                 bh.bhParameters.yzw*(1.0-throughput);
    }
    vec3 mapped=(radiance*(2.51*radiance+0.03))/
                (radiance*(2.43*radiance+0.59)+0.14);
    vec3 displayColor=pow(clamp(mapped,0.0,1.0),vec3(1.0/2.2));
    outColor=vec4(clamp(displayColor,0.0,1.0),1.0);
}
)BH";
} // namespace black::horizon::shaders
