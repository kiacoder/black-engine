#pragma once
namespace black::horizon::shaders {
inline constexpr char kGiBlendHlsl[]=R"BH(
StructuredBuffer<uint> history:register(t0);
StructuredBuffer<uint> target:register(t1);
StructuredBuffer<uint> cfg:register(t2);
RWStructuredBuffer<uint> result:register(u0);
[numthreads(64,1,1)] void main(uint3 id:SV_DispatchThreadID){
    if(id.x>=cfg[0])return;
    uint p=cfg[1]+id.x*4u;
    uint flags=target[p+3u];
    float a=asfloat(cfg[2]);
    for(uint c=0;c<3u;++c){
        float x=asfloat(history[p+c]),y=asfloat(target[p+c]);
        result[p+c]=history[p+3u]==flags?asuint(clamp(lerp(x,y,a),min(x,y),max(x,y))):target[p+c];
    }
    result[p+3u]=flags;
}
)BH";
inline constexpr char kGiBlendGlsl[]=R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer History {uint history[];};
layout(std430,set=0,binding=1) readonly buffer Target {uint target[];};
layout(std430,set=0,binding=2) readonly buffer Config {uint cfg[];};
layout(std430,set=0,binding=3) writeonly buffer Result {uint result[];};
void main(){
    uint i=gl_GlobalInvocationID.x;if(i>=cfg[0])return;
    uint p=cfg[1]+i*4u,flags=target[p+3u];
    float a=uintBitsToFloat(cfg[2]);
    for(uint c=0u;c<3u;++c){
        float x=uintBitsToFloat(history[p+c]),y=uintBitsToFloat(target[p+c]);
        result[p+c]=history[p+3u]==flags?floatBitsToUint(clamp(mix(x,y,a),min(x,y),max(x,y))):target[p+c];
    }
    result[p+3u]=flags;
}
)BH";
}
