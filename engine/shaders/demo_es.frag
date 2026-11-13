#version 320 es
precision highp float;
// Black Engine canonical OpenGL ES 3.2 fragment shader (v1 demo surface).
layout(location = 0) in vec3 fragColor;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
