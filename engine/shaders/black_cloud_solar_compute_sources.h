#pragma once
namespace black::horizon::shaders {
inline constexpr char kSolarColumnComputeHlsl[]=R"BH(StructuredBuffer<uint> columns : register(t0);
StructuredBuffer<uint> meta : register(t1);
RWStructuredBuffer<uint> results : register(u0);
#define F asfloat
#define U asuint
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
float cloudDensity(float3 p,float alt) {
    float R=F(meta[1]),base=F(meta[2]),top=F(meta[3]),coverage=F(meta[4]),peak=F(meta[5]);
    float h=(alt-base)/(top-base);
    if(h<=0.0||h>=1.0||coverage<=0.0||peak<=0.0)return 0.0;
    float3 offset=float3(F(meta[8]),F(meta[9]),F(meta[10]));
    float scale=F(meta[6]);
    // Full coverage needs no weather noise; zero mask needs no detail noise.
    float mask=1.0;
    [branch] if(coverage<1.0){
        float3 weather=(p*(R/length(p))-offset)/scale;
        float pattern=0.7*cloudGradientNoise(weather,1.0)+0.3*cloudGradientNoise(weather,3.0);
        mask=smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
        [branch] if(mask==0.0)return 0.0;
    }
    float3 detail=(p-offset)/scale;
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    return peak*vertical*mask*(0.65+0.35*cloudGradientNoise(detail,8.0));
}
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint id=tid.x;
    if(id>=meta[0])return;
    uint i=id*8u;
    float3 origin=float3(F(columns[i]),F(columns[i+1]),F(columns[i+2]));
    float altitude=F(columns[i+3]),begin=F(columns[i+4]),step=F(columns[i+5]);
    uint segments=columns[i+6],dst=columns[i+7];
    if(segments==0u||segments>256u||dst>=meta[14]||segments>=meta[14]-dst)return;
    float3 sun=float3(F(meta[11]),F(meta[12]),F(meta[13]));
    float tau=0.0,R=F(meta[1]),b=dot(origin,sun);
    results[dst+segments]=U(0.0);
    for(uint z=segments;z>0u;--z){
        float t=begin+(float(z)-0.5)*step;
        float3 p=origin+sun*t;
        float alt=altitude+t*(2.0*b+t)/max(1.0,length(p)+R+altitude);
        tau+=cloudDensity(p,alt)*step*F(meta[7]);
        results[dst+z-1u]=U(tau);
    }
}
)BH";
inline constexpr char kSolarColumnComputeGlsl[]=R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Columns {uint columns[];};
layout(std430,set=0,binding=1) readonly buffer Meta {uint meta[];};
layout(std430,set=0,binding=2) buffer Results {uint results[];};
#define F uintBitsToFloat
#define U floatBitsToUint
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
float cloudDensity(vec3 p,float alt) {
    float R=F(meta[1]),base=F(meta[2]),top=F(meta[3]),coverage=F(meta[4]),peak=F(meta[5]);
    float h=(alt-base)/(top-base);
    if(h<=0.0||h>=1.0||coverage<=0.0||peak<=0.0)return 0.0;
    vec3 offset=vec3(F(meta[8]),F(meta[9]),F(meta[10]));
    float scale=F(meta[6]);
    // Full coverage needs no weather noise; zero mask needs no detail noise.
    float mask=1.0;
    if(coverage<1.0){
        vec3 weather=(p*(R/length(p))-offset)/scale;
        float pattern=0.7*cloudGradientNoise(weather,1.0)+0.3*cloudGradientNoise(weather,3.0);
        mask=smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
        if(mask==0.0)return 0.0;
    }
    vec3 detail=(p-offset)/scale;
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    return peak*vertical*mask*(0.65+0.35*cloudGradientNoise(detail,8.0));
}
void main() {
    uint id=gl_GlobalInvocationID.x;
    if(id>=meta[0])return;
    uint i=id*8u;
    vec3 origin=vec3(F(columns[i]),F(columns[i+1]),F(columns[i+2]));
    float altitude=F(columns[i+3]),begin=F(columns[i+4]),step=F(columns[i+5]);
    uint segments=columns[i+6],dst=columns[i+7];
    if(segments==0u||segments>256u||dst>=meta[14]||segments>=meta[14]-dst)return;
    vec3 sun=vec3(F(meta[11]),F(meta[12]),F(meta[13]));
    float tau=0.0,R=F(meta[1]),b=dot(origin,sun);
    results[dst+segments]=U(0.0);
    for(uint z=segments;z>0u;--z){
        float t=begin+(float(z)-0.5)*step;
        vec3 p=origin+sun*t;
        float alt=altitude+t*(2.0*b+t)/max(1.0,length(p)+R+altitude);
        tau+=cloudDensity(p,alt)*step*F(meta[7]);
        results[dst+z-1u]=U(tau);
    }
}
)BH";
inline constexpr char kSolarLookupComputeHlsl[]=R"BH(StructuredBuffer<uint> optical : register(t0);
StructuredBuffer<uint> table : register(t1);
StructuredBuffer<uint> queries : register(t2);
RWStructuredBuffer<uint> results : register(u0);
#define F asfloat
#define U asuint
bool sampleColumn(uint col,float lz,out float tau){
    uint i=4u+4u*col;
    uint first=table[i],segments=table[i+1];
    if(segments==0u||segments>256u||first>=table[2]||segments>=table[2]-first){tau=0.0;return false;}
    float q=clamp((lz-F(table[i+2]))*F(table[i+3]),0.0,1.0)*float(segments);
    uint z=min(uint(q),segments-1u);
    tau=lerp(F(optical[first+z]),F(optical[first+z+1u]),q-float(z));
    return true;
}
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint id=tid.x;
    if(id>=table[3])return;
    uint i=id*4u;
    float fx=F(queries[i]),fy=F(queries[i+1]),lz=F(queries[i+2]);
    results[id]=U(-1.0);
    if(queries[i+3]==0u||!(fx>=0.0&&fy>=0.0&&fx<=float(table[0]-1u)&&fy<=float(table[1]-1u)))return;
    uint x=min(uint(fx),table[0]-2u),y=min(uint(fy),table[1]-2u);
    float ux=fx-float(x),uy=fy-float(y);
    float tau=0.0;
    for(uint dy=0u;dy<2u;++dy)for(uint dx=0u;dx<2u;++dx){
        float v;
        if(!sampleColumn((y+dy)*table[0]+x+dx,lz,v))return;
        tau+=v*(dx!=0u?ux:1.0-ux)*(dy!=0u?uy:1.0-uy);
    }
    results[id]=U(exp(-min(tau,100.0)));
}
)BH";
inline constexpr char kSolarLookupComputeGlsl[]=R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Optical {uint optical[];};
layout(std430,set=0,binding=1) readonly buffer Table {uint table[];};
layout(std430,set=0,binding=2) readonly buffer Queries {uint queries[];};
layout(std430,set=0,binding=3) buffer Results {uint results[];};
#define F uintBitsToFloat
#define U floatBitsToUint
bool sampleColumn(uint col,float lz,out float tau){
    uint i=4u+4u*col;
    uint first=table[i],segments=table[i+1];
    if(segments==0u||segments>256u||first>=table[2]||segments>=table[2]-first){tau=0.0;return false;}
    float q=clamp((lz-F(table[i+2]))*F(table[i+3]),0.0,1.0)*float(segments);
    uint z=min(uint(q),segments-1u);
    tau=mix(F(optical[first+z]),F(optical[first+z+1u]),q-float(z));
    return true;
}
void main() {
    uint id=gl_GlobalInvocationID.x;
    if(id>=table[3])return;
    uint i=id*4u;
    float fx=F(queries[i]),fy=F(queries[i+1]),lz=F(queries[i+2]);
    results[id]=U(-1.0);
    if(queries[i+3]==0u||!(fx>=0.0&&fy>=0.0&&fx<=float(table[0]-1u)&&fy<=float(table[1]-1u)))return;
    uint x=min(uint(fx),table[0]-2u),y=min(uint(fy),table[1]-2u);
    float ux=fx-float(x),uy=fy-float(y);
    float tau=0.0;
    for(uint dy=0u;dy<2u;++dy)for(uint dx=0u;dx<2u;++dx){
        float v;
        if(!sampleColumn((y+dy)*table[0]+x+dx,lz,v))return;
        tau+=v*(dx!=0u?ux:1.0-ux)*(dy!=0u?uy:1.0-uy);
    }
    results[id]=U(exp(-min(tau,100.0)));
}
)BH";
}
