#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D sceneHdr;
layout(set=0,binding=7) uniform sampler2D sceneDepth;
layout(set=0,binding=5,std140) uniform WeatherParams {
    vec4 fogDistance; // density, near, far, start
    vec4 fogSource;   // RGB radiance, max integration distance
} weather;
void main() {
    vec2 uv=vec2(0.5);
    vec3 hdr=textureLod(sceneHdr,uv,0.0).rgb;
    float z=textureLod(sceneDepth,uv,0.0).r;
    float n=weather.fogDistance.y;
    float f=weather.fogDistance.z;
    float axial=(n*f)/max(f-z*(f-n),1.e-6);
    float path=min(axial,weather.fogSource.w);
    float tau=max(weather.fogDistance.x,0.0) *
              max(path-weather.fogDistance.w,0.0);
    float T=exp(-tau);
    outColor=vec4(T*hdr+(1.0-T)*weather.fogSource.rgb,1.0);
}
