#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D hdrTexture;
void main() {
    vec3 radiance = textureLod(hdrTexture, vec2(0.5,0.5), 0.0).rgb;
    outColor = vec4(radiance/(vec3(1.0)+radiance), 1.0);
}
