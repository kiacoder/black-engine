#pragma once
namespace black::horizon::shaders {
inline constexpr char kGiAdaptiveSurfacePixelHlsl[] = R"BH(StructuredBuffer<uint> cache:register(t10);
StructuredBuffer<uint> cfg:register(t11);
#define V3 float3
#define V2 float2
#define I2 int2
#define F asfloat
#define MIX lerp
V3 fetch(uint index){
    uint p=index*4u;
    return V3(F(cache[p]),F(cache[p+1u]),F(cache[p+2u]));
}
uint valid(uint index){return (cache[index*4u+3u]&256u)!=0u?1u:0u;}
V3 sampleSurface(V2 pixel){
    uint side=cfg[0],extent=cfg[1];
    V2 uv=clamp(pixel*float(side)/float(extent)-.5,V2(0,0),V2(float(side-1u),float(side-1u)));
    I2 a=I2(floor(uv)),b=min(a+I2(1,1),I2(int(side)-1,int(side)-1));
    V2 f=uv-V2(a);
    uint i0=uint(a.y)*side+uint(a.x),i1=uint(a.y)*side+uint(b.x),i2=uint(b.y)*side+uint(a.x),i3=uint(b.y)*side+uint(b.x);
    uint nearest=uint(f.y<.5?a.y:b.y)*side+uint(f.x<.5?a.x:b.x);
    V3 energy=fetch(nearest);
    // Avoid blending across sampled validity/count discontinuities.
    if(cfg[2]!=0u&&valid(i0)==1u&&valid(i1)==1u&&valid(i2)==1u&&valid(i3)==1u&&
       cache[i0*4u+3u]==cache[i1*4u+3u]&&cache[i0*4u+3u]==cache[i2*4u+3u]&&cache[i0*4u+3u]==cache[i3*4u+3u]){
        energy=MIX(MIX(fetch(i0),fetch(i1),f.x),MIX(fetch(i2),fetch(i3),f.x),f.y);
    }
    uint fineSide=side*2u;
    I2 fine=clamp(I2(floor(pixel*float(fineSide)/float(extent))),I2(0,0),I2(int(fineSide)-1,int(fineSide)-1));
    uint slot=cache[(side*side+cfg[3])*4u+uint(fine.y)*fineSide+uint(fine.x)];
    if(slot<cfg[3])energy=fetch(side*side+slot);
    // Independent linear material term; no environment duplication.
    V3 albedo=V3(F(cfg[4]),F(cfg[5]),F(cfg[6]));
    V3 radiance=energy*albedo*((1.0-F(cfg[7]))/3.14159265358979323846);
    return pow(radiance/(V3(1,1,1)+radiance),V3(1.0/2.2,1.0/2.2,1.0/2.2));
}
float4 PSMain(float4 pos:SV_POSITION):SV_TARGET{return float4(sampleSurface(pos.xy),1.0);}
)BH";
inline constexpr char kGiAdaptiveSurfacePixelGlsl[] = R"BH(#version 450
layout(std430,set=0,binding=10) readonly buffer Cache {uint cache[];};
layout(std430,set=0,binding=11) readonly buffer Config {uint cfg[];};
layout(location=0) out vec4 outColor;
#define V3 vec3
#define V2 vec2
#define I2 ivec2
#define F uintBitsToFloat
#define MIX mix
V3 fetch(uint index){
    uint p=index*4u;
    return V3(F(cache[p]),F(cache[p+1u]),F(cache[p+2u]));
}
uint valid(uint index){return (cache[index*4u+3u]&256u)!=0u?1u:0u;}
V3 sampleSurface(V2 pixel){
    uint side=cfg[0],extent=cfg[1];
    V2 uv=clamp(pixel*float(side)/float(extent)-.5,V2(0,0),V2(float(side-1u),float(side-1u)));
    I2 a=I2(floor(uv)),b=min(a+I2(1,1),I2(int(side)-1,int(side)-1));
    V2 f=uv-V2(a);
    uint i0=uint(a.y)*side+uint(a.x),i1=uint(a.y)*side+uint(b.x),i2=uint(b.y)*side+uint(a.x),i3=uint(b.y)*side+uint(b.x);
    uint nearest=uint(f.y<.5?a.y:b.y)*side+uint(f.x<.5?a.x:b.x);
    V3 energy=fetch(nearest);
    // Avoid blending across sampled validity/count discontinuities.
    if(cfg[2]!=0u&&valid(i0)==1u&&valid(i1)==1u&&valid(i2)==1u&&valid(i3)==1u&&
       cache[i0*4u+3u]==cache[i1*4u+3u]&&cache[i0*4u+3u]==cache[i2*4u+3u]&&cache[i0*4u+3u]==cache[i3*4u+3u]){
        energy=MIX(MIX(fetch(i0),fetch(i1),f.x),MIX(fetch(i2),fetch(i3),f.x),f.y);
    }
    uint fineSide=side*2u;
    I2 fine=clamp(I2(floor(pixel*float(fineSide)/float(extent))),I2(0,0),I2(int(fineSide)-1,int(fineSide)-1));
    uint slot=cache[(side*side+cfg[3])*4u+uint(fine.y)*fineSide+uint(fine.x)];
    if(slot<cfg[3])energy=fetch(side*side+slot);
    // Independent linear material term; no environment duplication.
    V3 albedo=V3(F(cfg[4]),F(cfg[5]),F(cfg[6]));
    V3 radiance=energy*albedo*((1.0-F(cfg[7]))/3.14159265358979323846);
    return pow(radiance/(V3(1,1,1)+radiance),V3(1.0/2.2,1.0/2.2,1.0/2.2));
}
void main(){outColor=vec4(sampleSurface(gl_FragCoord.xy),1.0);}
)BH";
}
