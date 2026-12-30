#version 450
layout(location=0) flat in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D displayColor;
void main() {
    vec4 src = texelFetch(displayColor,ivec2(gl_FragCoord.xy),0);
    float luma = dot(src.rgb,vec3(0.2126,0.7152,0.0722));
    vec3 adjusted = luma + (src.rgb-luma)*fragColor.b;
    adjusted = ((adjusted-0.5)*fragColor.g+0.5)*fragColor.r;
    outColor = vec4(clamp(adjusted,0.0,1.0),src.a);
}
