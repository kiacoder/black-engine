struct PixelInput { float4 position : SV_POSITION; float3 ray : COLOR; };
cbuffer Sky : register(b10) { float4 wind; float4 outputSettings; };
Texture2D<float4> skyAtlas : register(t11);
SamplerState skySampler : register(s11);
float2 atlasUV(float3 d,float layer){
    float3 a=abs(d);
    float2 uv; int f; float m;
    if(a.x>=a.y && a.x>=a.z){m=a.x; f=d.x>=0?0:1; uv=float2(d.x>=0?d.z:-d.z,-d.y);}
    else if(a.y>=a.z){m=a.y; f=d.y>=0?2:3; uv=float2(-d.x,d.y>=0?d.z:-d.z);}
    else {m=a.z; f=d.z>=0?4:5; uv=float2(d.z>=0?-d.x:d.x,-d.y);}
    float2 p=clamp((uv/m*.5+.5)*1024.-.5,0.,1023.);
    float2 origin=float2(f%3, f/3)*1024.+float2(0.,layer);
    return (p+origin+.5)/float2(3072.,4096.);
}
float3 deform(float3 ray){
    if(wind.z==0. || wind.w==0.)return ray;
    float3 n=normalize(ray);
    float h=dot(n,float3(16.,9.,-13.)),v=dot(n,float3(-12.,15.,11.));
    float x=sin(h+wind.z)-sin(h),y=cos(v+2.*wind.z)-cos(v);
    return n+wind.w*float3(.014*x,.010*y,-.010*x);
}
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 d=input.ray;
    float3 ray=float3(wind.x*d.x-wind.y*d.z,d.y,wind.y*d.x+wind.x*d.z);
    float3 base=skyAtlas.SampleLevel(skySampler,atlasUV(d,0.),0).rgb;
    float3 delta=skyAtlas.SampleLevel(skySampler,atlasUV(deform(ray),2048.),0).rgb-128./255.;
    float3 rgb=clamp(base+outputSettings.x*delta,0.,.9999);
    return float4(rgb/((1.-rgb)*max(outputSettings.y,.00001)),0.);
}
