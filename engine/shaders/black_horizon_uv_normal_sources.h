#pragma once
// H1.0B.1 opt-in UV0 extension of BH-001C.4 world-normal vertex shader.
// Vertex slot 3: float2 TEXCOORD0 / Vulkan location 7.
// Unchanged: slot 0 24-byte pos/color, slot 1 optional instance WVP,
// slot 2 float3 normal, WVP and normal-matrix push/root constants.
namespace black::horizon::shaders {
inline constexpr char kUvNormalVertexHlsl[] = R"BH(
struct VertexInput {
    float3 position : POSITION; float3 color : COLOR;
    float4 instRow0 : INSTANCE_WVP0; float4 instRow1 : INSTANCE_WVP1;
    float4 instRow2 : INSTANCE_WVP2; float4 instRow3 : INSTANCE_WVP3;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
};
struct PixelInput {
    float4 position : SV_POSITION;
    float3 color : COLOR;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float2 receiverClipZW : TEXCOORD3;
};
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
cbuffer NormalMatrix : register(b2) {
    float4 normalRow0; float4 normalRow1; float4 normalRow2;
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
    output.uv = input.uv;
    return output;
}
)BH";

inline constexpr char kUvNormalVertexGlsl[] = R"BH(#version 450
layout(push_constant) uniform Push {
    layout(offset=0) mat4 worldViewProjection;
    layout(offset=128) vec4 normalRow0;
    layout(offset=144) vec4 normalRow1;
    layout(offset=160) vec4 normalRow2;
} pushConstants;
layout(location=0) in vec3 position;
layout(location=1) in vec3 color;
layout(location=2) in vec4 instanceRow0;
layout(location=3) in vec4 instanceRow1;
layout(location=4) in vec4 instanceRow2;
layout(location=5) in vec4 instanceRow3;
layout(location=6) in vec3 normal;
layout(location=7) in vec2 texcoord0;
layout(location=0) out vec3 fragColor;
layout(location=1) out vec3 fragNormal;
layout(location=2) out vec2 fragUv;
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
    fragUv=texcoord0;
}
)BH";
} // namespace black::horizon::shaders
