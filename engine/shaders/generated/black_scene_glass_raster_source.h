R"BH(#version 450
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(binding=3) uniform sampler2D albedoTexture;
layout(binding=4) uniform sampler2D metallicRoughnessTexture;
layout(std140,binding=5) uniform Material {vec4 baseFactor;vec4 material;vec4 alpha;} params;
layout(location=0) out vec4 tintOpacity;
layout(location=1) out vec4 normalRoughness;
void main(){
 vec4 a=clamp(texture(albedoTexture,fragUv)*params.baseFactor,0.0,1.0);
 vec3 n=normalize(fragNormal);
 if(!gl_FrontFacing)n=-n;
 tintOpacity=a;
 normalRoughness=vec4(n,clamp(texture(metallicRoughnessTexture,fragUv).g*params.material.y,.045,1.0));
}
)BH"
