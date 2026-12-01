#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
void main() {
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    // No normal, MR or BRDF work when neither lighting term contributes.
    if ((sceneLighting.parameters.x<=0.5 || sceneLighting.colorAndLux.w<=0.0) && params.roughnessEnvScale.y<=0.0) {
        float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
        outColor=vec4(vec3(0.0)+vec3(0.0)+(params.emissiveFactor.xyz*textureLod(emissiveTexture,fragUv,0.0).rgb),outputAlpha);
        return;
    }
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=textureLod(normalTexture,fragUv,0.0).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*textureLod(emissiveTexture,fragUv,0.0).rgb),
        outputAlpha);
}
