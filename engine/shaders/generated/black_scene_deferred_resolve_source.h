R"BH(#version 450
layout(binding=0) uniform sampler2D albedoTex;
layout(binding=1) uniform sampler2D normalTex;
layout(binding=2) uniform sampler2D depthTex;
layout(location=0) out vec4 result;
vec3 shade(vec3 base,float metal,vec3 n,float rough){
    // Diagnostic fixed world-space directional diffuse + bounded specular.
    // Not the production Horizon transport model.
    vec3 l=normalize(vec3(-0.4,0.8,-0.5));
    vec3 v=normalize(vec3(-0.8,0.2,-0.3));
    vec3 h=normalize(l+v);
    float nl=max(dot(n,l),0.0);
    float spec=pow(max(dot(n,h),0.0),mix(64.0,4.0,rough))*nl;
    return clamp(base*(0.14+0.68*nl)*(1.0-0.65*metal)+mix(vec3(0.04),base,metal)*spec*0.24,0.0,1.0);
}
void main(){
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    float d=texelFetch(depthTex,pixel,0).r;
    if(d>=1.0){result=vec4(0,0,0,1);return;}
    vec4 a=texelFetch(albedoTex,pixel,0),n=texelFetch(normalTex,pixel,0);
    result=vec4(shade(a.rgb,a.a,normalize(n.xyz),n.w),1.0);
}
)BH"
