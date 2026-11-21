#version 450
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
