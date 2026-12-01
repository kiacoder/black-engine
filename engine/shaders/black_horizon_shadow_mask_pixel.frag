#version 450
layout(location=0) in vec2 maskUv;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(std140,set=0,binding=5) uniform Material {
    vec4 baseFactorMetallic,roughnessEnvScale,directionIntensity,lightRgb,viewDirection,emissiveFactor,alphaPolicy;
} params;
void main(){
    float coverage=clamp(textureLod(albedoTexture,maskUv,0.0).a*params.alphaPolicy.x,0.0,1.0);
    if(coverage<params.alphaPolicy.y)discard;
}
