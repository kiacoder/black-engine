R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform Material {
    vec4 baseFactor;
    vec4 material; // metal,rough,normalScale,doubleSided
    vec4 alpha; // cutoff,mask,unused,unused
} params;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(set=0,binding=6) uniform sampler2D normalTexture;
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
    vec4 a=texture(albedoTexture,fragUv)*params.baseFactor;
    if(params.alpha.y>0.5 && a.a<params.alpha.x)discard;
    vec3 n=normalize(fragNormal);
    vec4 mr=texture(metallicRoughnessTexture,fragUv);
    float metal=clamp(mr.b*params.material.x,0.0,1.0);
    float rough=clamp(mr.g*params.material.y,0.045,1.0);
    vec3 t=fragTangent-n*dot(n,fragTangent);
    if(dot(t,t)>1e-10){
        t=normalize(t);
        vec3 b=normalize(cross(n,t))*fragTangentSign;
        vec3 q=texture(normalTexture,fragUv).rgb*2.0-1.0;
        q.xy*=params.material.z;
        if(dot(q,q)>1e-10)n=normalize(t*q.x+b*q.y+n*q.z);
    }
    if(params.material.w>0.5 && !gl_FrontFacing)n=-n;
    result=vec4(shade(a.rgb,metal,n,rough),1.0);
}
)BH"
