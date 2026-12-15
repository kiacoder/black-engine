R"BH(#version 450
layout(location=2) in vec2 fragUv;
layout(binding=3) uniform sampler2D albedoTexture;
layout(binding=4) uniform sampler2D emissiveTexture;
layout(std140,binding=5) uniform Material {
 vec4 baseFactor;
 vec4 material;
 vec4 alpha;
 vec4 emission;
} params;
layout(location=0) out vec4 result;
void main(){
 if(params.alpha.y>0.5 && texture(albedoTexture,fragUv).a*params.baseFactor.a<params.alpha.x)discard;
 float leaf=(params.alpha.z>1.5||(params.alpha.z>.5&&fragUv.x>=.375))?params.alpha.w:0.0;
 result=vec4(texture(emissiveTexture,fragUv).rgb*params.emission.rgb,1.0+leaf);
}
)BH"
