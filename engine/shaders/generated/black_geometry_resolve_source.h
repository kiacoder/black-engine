R"BH(#version 450
layout(binding=0) uniform sampler2D albedoTex;
layout(binding=1) uniform sampler2D normalTex;
layout(binding=2) uniform sampler2D depthTex;
layout(location=0) out vec4 result;
void main(){
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    vec4 a=texelFetch(albedoTex,pixel,0);
    vec4 n=texelFetch(normalTex,pixel,0);
    float d=texelFetch(depthTex,pixel,0).r;
    // Diagnostic resolve only, not physically based lighting.
    result=vec4(a.rgb*n.z*(1.0-d),1.0);
}
)BH"
