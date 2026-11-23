#version 450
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
