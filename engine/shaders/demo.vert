#version 450
// Black Engine canonical Vulkan vertex shader (v1 demo surface).
// The engine uploads a row-major 64-byte world-view-projection block; a
// column-major mat4 read of those bytes yields the transpose, and
// matrix * vector reproduces HLSL mul(rowVector, row_major matrix) exactly.
layout(push_constant) uniform Push { mat4 worldViewProjection; } pushConstants;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 0) out vec3 fragColor;
void main() {
    gl_Position = pushConstants.worldViewProjection * vec4(position, 1.0);
    fragColor = color;
}
