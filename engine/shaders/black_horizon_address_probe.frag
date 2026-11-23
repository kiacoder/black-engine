#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D colorTexture;
void main() {
    outColor = textureLod(colorTexture,vec2(1.25,1.25),0.0);
}
