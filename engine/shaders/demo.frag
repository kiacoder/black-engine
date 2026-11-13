#version 450
// Black Engine canonical Vulkan pixel shader (v1 demo surface).
layout(location = 0) in vec3 color;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(color, 1.0);
}
