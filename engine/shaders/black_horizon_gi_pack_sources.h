#pragma once
namespace black::horizon::shaders {
inline constexpr char kGiPackComputeHlsl[] = R"BH(StructuredBuffer<uint> receivers:register(t0);
StructuredBuffer<uint> cfg:register(t1);
RWStructuredBuffer<uint> cache:register(u0);
#define F asfloat
#define U asuint
#define V3 float3
void packSample(uint i){
    if(i>=cfg[0])return;
    uint src=(cfg[1]+i)*24u,dst=cfg[2]+i*4u;
    if(dst+3u>=cfg[3])return;
    float coverage=F(receivers[src+7u]);
    uint count=receivers[src+11u];
    V3 reflected=V3(F(receivers[src]),F(receivers[src+1u]),F(receivers[src+2u]));
    V3 emissive=V3(F(receivers[src+4u]),F(receivers[src+5u]),F(receivers[src+6u]));
    V3 energy=reflected+emissive;
    bool bad=receivers[src+3u]!=0u||!(coverage>=0.0&&coverage<=1.00001)||count>8u||
        ((coverage>0.0)!=(count>0u));
    for(uint c=0u;c<3u;++c)if(!(reflected[c]>=0.0&&emissive[c]>=0.0&&energy[c]<=1.e6))bad=true;
    // Explicit invalid flag cannot be published as a valid surface table.
    // Zero-coverage samples are valid dark records, distinct from failure.
    if(bad||coverage==0.0)energy=V3(0,0,0);
    for(uint c=0u;c<3u;++c)cache[dst+c]=U(energy[c]);
    cache[dst+3u]=bad?0x80000000u:(coverage>0.0?(256u|count):0u);
}
[numthreads(64,1,1)] void main(uint3 id:SV_DispatchThreadID){packSample(id.x);}
)BH";
inline constexpr char kGiPackComputeGlsl[] = R"BH(#version 450
layout(local_size_x=64,local_size_y=1,local_size_z=1) in;
layout(std430,set=0,binding=0) readonly buffer Receivers {uint receivers[];};
layout(std430,set=0,binding=1) readonly buffer Config {uint cfg[];};
layout(std430,set=0,binding=2) writeonly buffer Cache {uint cache[];};
#define F uintBitsToFloat
#define U floatBitsToUint
#define V3 vec3
void packSample(uint i){
    if(i>=cfg[0])return;
    uint src=(cfg[1]+i)*24u,dst=cfg[2]+i*4u;
    if(dst+3u>=cfg[3])return;
    float coverage=F(receivers[src+7u]);
    uint count=receivers[src+11u];
    V3 reflected=V3(F(receivers[src]),F(receivers[src+1u]),F(receivers[src+2u]));
    V3 emissive=V3(F(receivers[src+4u]),F(receivers[src+5u]),F(receivers[src+6u]));
    V3 energy=reflected+emissive;
    bool bad=receivers[src+3u]!=0u||!(coverage>=0.0&&coverage<=1.00001)||count>8u||
        ((coverage>0.0)!=(count>0u));
    for(uint c=0u;c<3u;++c)if(!(reflected[c]>=0.0&&emissive[c]>=0.0&&energy[c]<=1.e6))bad=true;
    // Explicit invalid flag cannot be published as a valid surface table.
    // Zero-coverage samples are valid dark records, distinct from failure.
    if(bad||coverage==0.0)energy=V3(0,0,0);
    for(uint c=0u;c<3u;++c)cache[dst+c]=U(energy[c]);
    cache[dst+3u]=bad?0x80000000u:(coverage>0.0?(256u|count):0u);
}
void main(){packSample(gl_GlobalInvocationID.x);}
)BH";
}
