#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D textureA;
layout(set=0,binding=7) uniform sampler2D textureB;
layout(set=0,binding=5,std140) uniform LightingWeights {
    vec4 weights;
} light;
void main() {
    vec3 a = textureLod(textureA, vec2(0.5,0.5), 0).rgb;
    vec3 b = textureLod(textureB, vec2(0.5,0.5), 0).rgb;
    outColor = vec4(a*light.weights.x + b*light.weights.y, 1.0);
}
