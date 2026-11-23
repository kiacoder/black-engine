#version 450
layout(location=0) in vec3 direction;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoMap;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform EnvironmentWeights { vec4 weights; } light;
void main() {
    vec3 albedo = textureLod(albedoMap,vec2(0.5,0.5),0.0).rgb;
    vec3 radiance = textureLod(environment,normalize(direction),0.0).rgb;
    vec3 sum = albedo * light.weights.x + radiance * light.weights.y;
    outColor = vec4(sum/(vec3(1.0)+sum),1.0);
}
