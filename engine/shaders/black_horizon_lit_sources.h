#pragma once
// BH-001C initial hardware shader proof. Flat +Z test normal only;
// this intentionally DOES NOT claim production normal/material support.
namespace black::horizon::shaders {
inline constexpr char kLitPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
cbuffer DirectionalLightingV1 : register(b1) {
    float4 bhDirection;
    float4 bhColorLux;
    float4 bhAmbient;
    float4 bhParameters;
};
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 n = float3(0,0,1);
    float ndotl = saturate(dot(n, normalize(bhDirection.xyz)));
    float lightScale = bhParameters.x > 0.5 ? ndotl * bhColorLux.w * 0.001 : 0.0;
    float3 linearColor = input.color * (bhAmbient.xyz + bhColorLux.xyz * lightScale);
    return float4(saturate(linearColor), 1);
}
)BH";
inline constexpr char kLitPixelGlsl[] = R"BH(#version 450
layout(location = 0) in vec3 fragColor;
layout(location = 0) out vec4 outColor;
layout(push_constant) uniform BhLighting {
    layout(offset = 64) vec4 bhDirection;
    layout(offset = 80) vec4 bhColorLux;
    layout(offset = 96) vec4 bhAmbient;
    layout(offset = 112) vec4 bhParameters;
} bh;
void main() {
    vec3 n = vec3(0.0,0.0,1.0);
    float ndotl = max(dot(n, normalize(bh.bhDirection.xyz)),0.0);
    float lightScale = bh.bhParameters.x > 0.5 ? ndotl * bh.bhColorLux.w * 0.001 : 0.0;
    vec3 linearColor = fragColor * (bh.bhAmbient.xyz + bh.bhColorLux.xyz * lightScale);
    outColor = vec4(clamp(linearColor,0.0,1.0),1.0);
}
)BH";
} // namespace black::horizon::shaders

namespace black::horizon::shaders {
// BH-001C.3: real vertex-supplied normal stream, slot 2 / location 6.
// This prototype consumes LOCAL normals with an identity object transform.
// The normal-matrix GPU contract is a separate follow-up.
inline constexpr char kNormalVertexHlsl[] = R"BH(
struct VertexInput {
    float3 position : POSITION;
    float3 color : COLOR;
    float4 instRow0 : INSTANCE_WVP0;
    float4 instRow1 : INSTANCE_WVP1;
    float4 instRow2 : INSTANCE_WVP2;
    float4 instRow3 : INSTANCE_WVP3;
    float3 normal : NORMAL;
};
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; float3 normal : NORMAL; };
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    bool hasInstance = (input.instRow3.w != 0.0) || (input.instRow0.x != 0.0) ||
                       (input.instRow1.y != 0.0) || (input.instRow2.z != 0.0);
    float4x4 wvp = hasInstance
        ? float4x4(input.instRow0,input.instRow1,input.instRow2,input.instRow3)
        : worldViewProjection;
    output.position = mul(float4(input.position,1),wvp);
    output.color = input.color;
    output.normal = input.normal;
    return output;
}
)BH";
inline constexpr char kNormalPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; float3 normal : NORMAL; };
cbuffer DirectionalLightingV1 : register(b1) {
    float4 bhDirection;
    float4 bhColorLux;
    float4 bhAmbient;
    float4 bhParameters;
};
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 n = normalize(input.normal);
    float ndotl = saturate(dot(n,normalize(bhDirection.xyz)));
    float direct = bhParameters.x > 0.5 ? ndotl * bhColorLux.w * 0.001 : 0.0;
    float3 rgb = input.color * (bhAmbient.xyz + bhColorLux.xyz * direct);
    return float4(saturate(rgb),1);
}
)BH";
inline constexpr char kNormalVertexGlsl[] = R"BH(#version 450
layout(push_constant) uniform Push { mat4 worldViewProjection; } pushConstants;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 6) in vec3 normal;
layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec3 fragNormal;
void main() {
    mat4 instanceWvp = mat4(instanceRow0,instanceRow1,instanceRow2,instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 ||
                instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : pushConstants.worldViewProjection;
    gl_Position = wvp * vec4(position,1.0);
    fragColor = color;
    fragNormal = normal;
}
)BH";
inline constexpr char kNormalPixelGlsl[] = R"BH(#version 450
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormal;
layout(location = 0) out vec4 outColor;
layout(push_constant) uniform BhLighting {
    layout(offset = 64) vec4 bhDirection;
    layout(offset = 80) vec4 bhColorLux;
    layout(offset = 96) vec4 bhAmbient;
    layout(offset = 112) vec4 bhParameters;
} bh;
void main() {
    vec3 n = normalize(fragNormal);
    float ndotl = max(dot(n,normalize(bh.bhDirection.xyz)),0.0);
    float direct = bh.bhParameters.x > 0.5 ? ndotl * bh.bhColorLux.w * 0.001 : 0.0;
    vec3 rgb = fragColor * (bh.bhAmbient.xyz + bh.bhColorLux.xyz * direct);
    outColor = vec4(clamp(rgb,0.0,1.0),1.0);
}
)BH";
} // namespace black::horizon::shaders
