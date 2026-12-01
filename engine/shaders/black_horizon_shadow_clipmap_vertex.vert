#version 450
layout(push_constant) uniform Push {mat4 worldViewProjection;} pushConstants;
layout(location=0) in vec3 position;
layout(location=0) out vec3 world;
void main(){world=position;gl_Position=pushConstants.worldViewProjection*vec4(position,1);gl_Position.y=-gl_Position.y;}
