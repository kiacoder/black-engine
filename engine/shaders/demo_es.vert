#version 320 es
precision highp float;
// Black Engine canonical OpenGL ES 3.2 vertex shader (v1 demo surface).
// The driver compiles ESSL at runtime; glslc 320-es validation is a
// build-time syntax/semantics proxy (see RHI_HOSTING_CONTRACT.md).
layout(std140, binding = 0) uniform Transform { mat4 worldViewProjection; };
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 0) out vec3 fragColor;
void main() {
    gl_Position = worldViewProjection * vec4(position, 1.0);
    fragColor = color;
}
