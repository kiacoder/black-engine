#pragma once
namespace black::horizon::shaders {
inline constexpr char kCloudHistoryBuildHlsl[]=R"BH(StructuredBuffer<uint> records : register(t0);
StructuredBuffer<uint> meta : register(t1);
#define F asfloat
#define U asuint
RWStructuredBuffer<uint> radii : register(u0);
float3 endpoint(uint rec,uint ep){
    uint i=rec*16u+2u+ep*3u;
    return float3(F(records[i]),F(records[i+1u]),F(records[i+2u]));
}
bool supported(float3 p){
    // Experimental bounded FP32 domain. NaN fails the comparisons.
    return length(p)<=10000000.0;
}
float cloudGradientNoise(float3 q,float scale) {
    float3 p=q*scale+17.0;
    int3 cell=int3(floor(p));
    float3 f=p-float3(cell);
    float3 u=f*f*f*(f*(f*6.0-15.0)+10.0);
    float sum=0.0;
    // Keep the lattice evaluation loop compact for the legacy D3D
    // runtime compiler; avoid forced expansion inside nested ray marches.
    [loop] for(int corner=0;corner<8;++corner) {
        int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
        uint h=uint(cell.x+x)*73856093u ^ uint(cell.y+y)*19349663u ^ uint(cell.z+z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        float3 d=f-float3(x,y,z);
        uint g=h&15u;
        float a=g<8u?d.x:d.y,b=g<4u?d.y:((g==12u||g==14u)?d.x:d.z);
        float v=((g&1u)!=0u?-a:a)+((g&2u)!=0u?-b:b);
        sum+=v*(x!=0?u.x:1.0-u.x)*(y!=0?u.y:1.0-u.y)*(z!=0?u.z:1.0-u.z);
    }
    return clamp(0.5+0.5*sum,0.0,1.0);
}
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint id=tid.x;
    if(id>=meta[0])return;
    radii[id]=U(0.0);
    uint i=id*16u,count=records[i];
    if(count==0u||count>2u||records[i+1u]!=1u)return;
    float R=F(meta[2]),scale=F(meta[3]),coverage=F(meta[4]);
    if(!(R>=1000000.0&&R<=9000000.0&&scale>=1000.0&&scale<=1000000.0&&coverage>=0.0&&coverage<1.0))return;
    float3 offset=float3(F(meta[7]),F(meta[8]),F(meta[9]));
    if(!supported(offset))return;
    float radius=1000000.0;
    for(uint seg=0u;seg<count;++seg){
        float3 a=endpoint(id,seg*2u),b=endpoint(id,seg*2u+1u);
        if(!supported(a)||!supported(b))return;
        for(uint j=0u;j<64u;++j){
            float3 p=a+(b-a)*((float(j)+0.5)/64.0);
            float r=length(p);
            if(!(r>=R))return;
            float3 q=(p*(R/r)-offset)/scale;
            if(!(length(q)<=1024.0))return;
            float pattern=0.7*cloudGradientNoise(q,1.0)+0.3*cloudGradientNoise(q,3.0);
            // Deliberate FP slack; empirical GPU validation, not formal
            // proof of every backend's floating-point execution.
            float margin=1.0-coverage-pattern-0.005;
            if(!(margin>0.0))return;
            radius=min(radius,margin*scale/12.8);
        }
    }
    radii[id]=U(max(0.0,radius-4.0));
}
)BH";
inline constexpr char kCloudHistoryValidateHlsl[]=R"BH(StructuredBuffer<uint> records : register(t0);
StructuredBuffer<uint> meta : register(t1);
#define F asfloat
#define U asuint
StructuredBuffer<uint> radii : register(t2);
RWStructuredBuffer<uint> hits : register(u0);
float3 endpoint(uint rec,uint ep){
    uint i=rec*16u+2u+ep*3u;
    return float3(F(records[i]),F(records[i+1u]),F(records[i+2u]));
}
bool supported(float3 p){
    // Experimental bounded FP32 domain. NaN fails the comparisons.
    return length(p)<=10000000.0;
}
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint id=tid.x;
    if(id>=meta[1])return;
    hits[id]=0u;
    uint rec=meta[0]+id,i=rec*16u,count=records[i],previous=records[i+14u];
    if(count==0u||count>2u||records[i+1u]!=1u||previous>=meta[0])return;
    uint old=previous*16u;
    if(records[old]!=count||records[old+1u]!=1u)return;
    float radius=F(radii[previous]),wind=F(records[i+15u]);
    if(!(radius>0.0&&wind>=0.0&&wind<=1000000.0))return;
    float displacement=0.0;
    for(uint ep=0u;ep<2u*count;++ep){
        float3 a=endpoint(previous,ep),b=endpoint(rec,ep);
        if(!supported(a)||!supported(b))return;
        displacement=max(displacement,length(b-a));
    }
    if(displacement+wind+4.0<radius)hits[id]=1u;
}
)BH";
inline constexpr char kCloudHistoryBuildGlsl[]=R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Records {uint records[];};
layout(std430,set=0,binding=1) readonly buffer Meta {uint meta[];};
#define F uintBitsToFloat
#define U floatBitsToUint
layout(std430,set=0,binding=2) buffer Radii {uint radii[];};
vec3 endpoint(uint rec,uint ep){
    uint i=rec*16u+2u+ep*3u;
    return vec3(F(records[i]),F(records[i+1u]),F(records[i+2u]));
}
bool supported(vec3 p){
    // Experimental bounded FP32 domain. NaN fails the comparisons.
    return length(p)<=10000000.0;
}
float cloudGradientNoise(vec3 q,float scale) {
    vec3 p=q*scale+17.0;
    ivec3 cell=ivec3(floor(p));
    vec3 f=p-vec3(cell);
    vec3 u=f*f*f*(f*(f*6.0-15.0)+10.0);
    float sum=0.0;
    for(int z=0;z<2;++z)
    for(int y=0;y<2;++y)
    for(int x=0;x<2;++x) {
        uint h=uint(cell.x+x)*73856093u ^ uint(cell.y+y)*19349663u ^ uint(cell.z+z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        vec3 d=f-vec3(x,y,z);
        uint g=h&15u;
        float a=g<8u?d.x:d.y,b=g<4u?d.y:((g==12u||g==14u)?d.x:d.z);
        float v=((g&1u)!=0u?-a:a)+((g&2u)!=0u?-b:b);
        sum+=v*(x!=0?u.x:1.0-u.x)*(y!=0?u.y:1.0-u.y)*(z!=0?u.z:1.0-u.z);
    }
    return clamp(0.5+0.5*sum,0.0,1.0);
}
void main() {
    uint id=gl_GlobalInvocationID.x;
    if(id>=meta[0])return;
    radii[id]=U(0.0);
    uint i=id*16u,count=records[i];
    if(count==0u||count>2u||records[i+1u]!=1u)return;
    float R=F(meta[2]),scale=F(meta[3]),coverage=F(meta[4]);
    if(!(R>=1000000.0&&R<=9000000.0&&scale>=1000.0&&scale<=1000000.0&&coverage>=0.0&&coverage<1.0))return;
    vec3 offset=vec3(F(meta[7]),F(meta[8]),F(meta[9]));
    if(!supported(offset))return;
    float radius=1000000.0;
    for(uint seg=0u;seg<count;++seg){
        vec3 a=endpoint(id,seg*2u),b=endpoint(id,seg*2u+1u);
        if(!supported(a)||!supported(b))return;
        for(uint j=0u;j<64u;++j){
            vec3 p=a+(b-a)*((float(j)+0.5)/64.0);
            float r=length(p);
            if(!(r>=R))return;
            vec3 q=(p*(R/r)-offset)/scale;
            if(!(length(q)<=1024.0))return;
            float pattern=0.7*cloudGradientNoise(q,1.0)+0.3*cloudGradientNoise(q,3.0);
            // Deliberate FP slack; empirical GPU validation, not formal
            // proof of every backend's floating-point execution.
            float margin=1.0-coverage-pattern-0.005;
            if(!(margin>0.0))return;
            radius=min(radius,margin*scale/12.8);
        }
    }
    radii[id]=U(max(0.0,radius-4.0));
}
)BH";
inline constexpr char kCloudHistoryValidateGlsl[]=R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Records {uint records[];};
layout(std430,set=0,binding=1) readonly buffer Meta {uint meta[];};
#define F uintBitsToFloat
#define U floatBitsToUint
layout(std430,set=0,binding=2) readonly buffer Radii {uint radii[];};
layout(std430,set=0,binding=3) buffer Hits {uint hits[];};
vec3 endpoint(uint rec,uint ep){
    uint i=rec*16u+2u+ep*3u;
    return vec3(F(records[i]),F(records[i+1u]),F(records[i+2u]));
}
bool supported(vec3 p){
    // Experimental bounded FP32 domain. NaN fails the comparisons.
    return length(p)<=10000000.0;
}
void main() {
    uint id=gl_GlobalInvocationID.x;
    if(id>=meta[1])return;
    hits[id]=0u;
    uint rec=meta[0]+id,i=rec*16u,count=records[i],previous=records[i+14u];
    if(count==0u||count>2u||records[i+1u]!=1u||previous>=meta[0])return;
    uint old=previous*16u;
    if(records[old]!=count||records[old+1u]!=1u)return;
    float radius=F(radii[previous]),wind=F(records[i+15u]);
    if(!(radius>0.0&&wind>=0.0&&wind<=1000000.0))return;
    float displacement=0.0;
    for(uint ep=0u;ep<2u*count;++ep){
        vec3 a=endpoint(previous,ep),b=endpoint(rec,ep);
        if(!supported(a)||!supported(b))return;
        displacement=max(displacement,length(b-a));
    }
    if(displacement+wind+4.0<radius)hits[id]=1u;
}
)BH";
}
