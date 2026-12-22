#pragma once
// The standard engine flat-color diagnostic shader ABI. Kept in a shared
// header to use the exact same native shader and transform convention.
namespace black::skin_gpu::graphics {
inline constexpr char kHlslVertex[]=R"(
struct VertexInput {
    float3 position : POSITION;
    float3 color : COLOR;
    float4 instRow0 : INSTANCE_WVP0;
    float4 instRow1 : INSTANCE_WVP1;
    float4 instRow2 : INSTANCE_WVP2;
    float4 instRow3 : INSTANCE_WVP3;
};
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    bool hasInstance = (input.instRow3.w != 0.0f) || (input.instRow0.x != 0.0f) ||
                       (input.instRow1.y != 0.0f) || (input.instRow2.z != 0.0f);
    float4x4 wvp = hasInstance
        ? float4x4(input.instRow0, input.instRow1, input.instRow2, input.instRow3)
        : worldViewProjection;
    output.position = mul(float4(input.position, 1.0), wvp);
    output.color = input.color;
    return output;
}
float4 PSMain(PixelInput input) : SV_TARGET {
    return float4(input.color, 1.0);
}
)";
inline constexpr char kHlslPixel[]=R"(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
float4 PSMain(PixelInput input) : SV_TARGET {
    return float4(input.color, 1.0);
}
)";
inline constexpr char kGlslVertex[]=R"(#version 450
layout(push_constant) uniform Push { mat4 worldViewProjection; } pushConstants;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 0) out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : pushConstants.worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";
inline constexpr char kGlslPixel[]=R"(#version 450
layout(location = 0) in vec3 fragColor;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)";
}
