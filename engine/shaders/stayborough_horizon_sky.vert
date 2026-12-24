#version 450
// Sky-only vertex stream: x/y are clip coordinates, z is wind azimuth.
layout(location=0) in vec3 positionAndWind;
layout(location=1) in vec3 initialRay;
layout(location=0) out vec3 viewRay;
layout(location=1) out vec3 cloudRay;
layout(location=2) flat out float shapePhase;
void main(){
    gl_Position=vec4(positionAndWind.xy,0.999999,1.0);
    viewRay=initialRay;
    shapePhase=16.*positionAndWind.z;
    float c=cos(positionAndWind.z), s=sin(positionAndWind.z);
    cloudRay=vec3(c*initialRay.x-s*initialRay.z,initialRay.y,s*initialRay.x+c*initialRay.z);
}
