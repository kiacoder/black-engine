#pragma once
namespace black::mesh::shaders {
// Device-resident repack from the page's actual two uint16 ID / float weight
// pairs into the existing Scene skin shader's 29-word immutable bind ABI.
// Bad palette indices are replaced with a zero-weight safe record, causing
// the shared deformation shader's status check to fail (no invalid loads).
inline constexpr char kPageSkinPackHlsl[]=R"PACK(
ByteAddressBuffer vtx:register(t0);
ByteAddressBuffer nrm:register(t1);
ByteAddressBuffer tan:register(t2);
ByteAddressBuffer ji:register(t3);
ByteAddressBuffer jw:register(t4);
ByteAddressBuffer ji1:register(t5);
ByteAddressBuffer jw1:register(t6);
ByteAddressBuffer meta:register(t7);
RWByteAddressBuffer dst:register(u0);
[numthreads(64,1,1)] void main(uint3 tid:SV_DispatchThreadID) {
    uint i=tid.x,count=meta.Load(0),flags=meta.Load(4),joints=meta.Load(8);
    if(i>=count)return;
    if(i==0){dst.Store4(0,uint4(count,flags,joints,0));}
    uint o=4*(4+i*29);
    dst.Store3(o,vtx.Load3(i*24));
    dst.Store3(o+12,nrm.Load3(i*12));
    uint4 t=uint4(asuint(1.0),0,0,asuint(1.0));
    if((flags&2)!=0)t=tan.Load4(i*16);
    dst.Store4(o+24,t);
    uint2 a=ji.Load2(i*8),b=ji1.Load2(i*8);
    uint4 j=uint4(a.x&65535,a.x>>16,a.y&65535,a.y>>16);
    uint4 k=uint4(b.x&65535,b.x>>16,b.y&65535,b.y>>16);
    uint4 w=jw.Load4(i*16),w1=jw1.Load4(i*16);
    if(any(j>=joints)||any(k>=joints)){j=0;k=0;w=0;w1=0;}
    dst.Store4(o+40,j);dst.Store4(o+56,w);
    dst.Store4(o+72,k);dst.Store4(o+88,w1);
    dst.Store3(o+104,vtx.Load3(i*24+12));
}
)PACK";
inline constexpr char kPageSkinPackGlsl[]=R"PACK(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer V{uint vtx[];};
layout(std430,set=0,binding=1) readonly buffer N{uint nrm[];};
layout(std430,set=0,binding=2) readonly buffer T{uint tan[];};
layout(std430,set=0,binding=3) readonly buffer I{uint ji[];};
layout(std430,set=0,binding=4) readonly buffer W{uint jw[];};
layout(std430,set=0,binding=5) readonly buffer I1{uint ji1[];};
layout(std430,set=0,binding=6) readonly buffer W1{uint jw1[];};
layout(std430,set=0,binding=7) readonly buffer M{uint meta[];};
layout(std430,set=0,binding=8) writeonly buffer D{uint dst[];};
void main() {
    uint i=gl_GlobalInvocationID.x,count=meta[0],flags=meta[1],joints=meta[2];
    if(i>=count)return;
    if(i==0){dst[0]=count;dst[1]=flags;dst[2]=joints;dst[3]=0;}
    uint o=4+i*29;
    for(uint s=0;s<3;++s){dst[o+s]=vtx[i*6+s];dst[o+3+s]=nrm[i*3+s];dst[o+26+s]=vtx[i*6+3+s];}
    uvec4 t=uvec4(floatBitsToUint(1.0),0,0,floatBitsToUint(1.0));
    if((flags&2)!=0)for(uint s=0;s<4;++s)t[s]=tan[i*4+s];
    uvec2 a=uvec2(ji[i*2],ji[i*2+1]),b=uvec2(ji1[i*2],ji1[i*2+1]);
    uvec4 j=uvec4(a.x&65535u,a.x>>16,a.y&65535u,a.y>>16);
    uvec4 k=uvec4(b.x&65535u,b.x>>16,b.y&65535u,b.y>>16);
    bool valid=all(lessThan(j,uvec4(joints)))&&all(lessThan(k,uvec4(joints)));
    for(uint s=0;s<4;++s){
        dst[o+6+s]=t[s];dst[o+10+s]=valid?j[s]:0u;
        dst[o+14+s]=valid?jw[i*4+s]:0u;dst[o+18+s]=valid?k[s]:0u;
        dst[o+22+s]=valid?jw1[i*4+s]:0u;
    }
}
)PACK";
}
