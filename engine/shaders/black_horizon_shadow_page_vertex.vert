#version 450
layout(push_constant) uniform Push {mat4 worldViewProjection;} pushConstants;
layout(location=0) in vec3 position;
void main(){
    gl_Position=pushConstants.worldViewProjection*vec4(position,1.0);
    gl_Position.y=-gl_Position.y;
}
