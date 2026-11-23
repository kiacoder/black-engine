#version 450
layout(location=0) in vec3 direction;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform samplerCube environment;
void main() {
    vec3 hdr = textureLod(environment, normalize(direction), 1.0).rgb;
    outColor = vec4(hdr/(vec3(1.0)+hdr),1.0);
}
