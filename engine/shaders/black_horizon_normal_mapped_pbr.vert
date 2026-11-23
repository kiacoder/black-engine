#version 450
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
