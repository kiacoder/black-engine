#version 450
// Actual Black Horizon capture, split into a fixed clear sky and signed cloud contrast.
layout(location=0) in vec3 viewRay;
layout(location=1) in vec3 cloudRay;
layout(location=2) flat in float shapePhase;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D horizonAtlas;
vec2 atlasUV(vec3 d,float layer){
    vec3 a=abs(d);
    vec2 uv; int f; float m;
    if(a.x>=a.y && a.x>=a.z){m=a.x; f=d.x>=0?0:1; uv=vec2(d.x>=0?d.z:-d.z,-d.y);}
    else if(a.y>=a.z){m=a.y; f=d.y>=0?2:3; uv=vec2(-d.x,d.y>=0?d.z:-d.z);}
    else {m=a.z; f=d.z>=0?4:5; uv=vec2(d.z>=0?-d.x:d.x,-d.y);}
    vec2 p=clamp((uv/m*.5+.5)*1024.-.5,0.,1023.);
    vec2 origin=vec2(f%3, f/3)*1024.+vec2(0.,layer);
    return (p+origin+.5)/vec2(3072.,4096.);
}
vec3 deformCloud(vec3 ray,float phase) {
    // Smooth spherical warp in cloud space. The stationary atmosphere and
    // sun never go through this path. Integer harmonics wrap with the wind.
    if(phase==0.)return ray;
    vec3 n=normalize(ray);
    float h=dot(n,vec3(16.,9.,-13.));
    float v=dot(n,vec3(-12.,15.,11.));
    float waveX=sin(h+phase)-sin(h);
    float waveY=cos(v+2.*phase)-cos(v);
    return n+vec3(.014*waveX,.010*waveY,-.010*waveX);
}
void main(){
    vec3 clear=texture(horizonAtlas,atlasUV(viewRay,0.)).rgb;
    vec3 delta=texture(horizonAtlas,atlasUV(deformCloud(cloudRay,shapePhase),2048.)).rgb-vec3(128./255.);
    outColor=vec4(clamp(clear+delta,0.,1.),1.);
}
