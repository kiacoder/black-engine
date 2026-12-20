#version 450
layout(location=0) in vec3 viewRay;
layout(location=0) out vec4 outColor;
layout(set=0,binding=10,std140) uniform Sky { vec4 wind; vec4 outputSettings; };
layout(set=0,binding=11) uniform sampler2D skyAtlas;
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
vec3 deform(vec3 ray){
    if(wind.z==0. || wind.w==0.)return ray;
    vec3 n=normalize(ray);
    float h=dot(n,vec3(16.,9.,-13.)),v=dot(n,vec3(-12.,15.,11.));
    float x=sin(h+wind.z)-sin(h),y=cos(v+2.*wind.z)-cos(v);
    return n+wind.w*vec3(.014*x,.010*y,-.010*x);
}
void main(){
    vec3 ray=vec3(wind.x*viewRay.x-wind.y*viewRay.z,viewRay.y,wind.y*viewRay.x+wind.x*viewRay.z);
    vec3 clear=texture(skyAtlas,atlasUV(viewRay,0.)).rgb;
    vec3 delta=texture(skyAtlas,atlasUV(deform(ray),2048.)).rgb-vec3(128./255.);
    // The bake is display-referred. Invert native Reinhard once so that
    // composing with HDR geometry does not double-tone-map the sky.
    vec3 rgb=clamp(clear+outputSettings.x*delta,0.,.9999);
    outColor=vec4(rgb/((1.-rgb)*max(outputSettings.y,.00001)),0.);
}
