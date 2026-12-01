#pragma once
namespace black::horizon::shaders {
inline constexpr char kGiPublicationPixelHlsl[] = R"BH(StructuredBuffer<uint> cache:register(t10);
StructuredBuffer<uint> cfg:register(t11);
#define V3 float3
#define F asfloat
V3 sampleCache(uint i){
    uint p=193u+i*4u;
    V3 energy=V3(F(cache[p]),F(cache[p+1u]),F(cache[p+2u]));
    if(cache[p+3u]==0u)energy=V3(0,0,0);
    V3 r=energy/3.14159265358979323846;
    return pow(r/(V3(1,1,1)+r),V3(1.0/2.2,1.0/2.2,1.0/2.2));
}
float4 PSMain(float4 p:SV_POSITION):SV_TARGET{return float4(sampleCache(uint(p.y)*cfg[0]+uint(p.x)),1);}
)BH";
inline constexpr char kGiPublicationPixelGlsl[] = R"BH(#version 450
layout(std430,set=0,binding=10) readonly buffer Cache {uint cache[];};
layout(std430,set=0,binding=11) readonly buffer Config {uint cfg[];};
layout(location=0) out vec4 outColor;
#define V3 vec3
#define F uintBitsToFloat
V3 sampleCache(uint i){
    uint p=193u+i*4u;
    V3 energy=V3(F(cache[p]),F(cache[p+1u]),F(cache[p+2u]));
    if(cache[p+3u]==0u)energy=V3(0,0,0);
    V3 r=energy/3.14159265358979323846;
    return pow(r/(V3(1,1,1)+r),V3(1.0/2.2,1.0/2.2,1.0/2.2));
}
void main(){outColor=vec4(sampleCache(uint(gl_FragCoord.y)*cfg[0]+uint(gl_FragCoord.x)),1);}
)BH";
}
