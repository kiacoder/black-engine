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
    vec4 emission;
} params;
layout(binding=8) uniform sampler2D emissiveTexture;
layout(location=2) out vec4 emissionLeaf;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(location=0) out vec4 result;
layout(location=1) out vec4 normalRoughness;
layout(location=3) out vec4 rasterPlane;
void main(){
    vec2 slope=vec2(dFdxFine(gl_FragCoord.z),dFdyFine(gl_FragCoord.z));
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
    result=vec4(clamp(a.rgb,0.0,1.0),metal);
    normalRoughness=vec4(n,rough);
    float leaf=(params.alpha.z>1.5||(params.alpha.z>.5&&fragUv.x>=.375))?params.alpha.w:0.0;
    rasterPlane=vec4(slope*1024.0,0,1);
    emissionLeaf=vec4(texture(emissiveTexture,fragUv).rgb*params.emission.rgb,1.0+leaf);
}
)BH"
