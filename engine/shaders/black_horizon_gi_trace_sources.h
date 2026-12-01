#pragma once
namespace black::horizon::shaders {
inline constexpr char kGiTraceComputeHlsl[] = R"BH(StructuredBuffer<uint> scene:register(t0);
StructuredBuffer<uint> rays:register(t1);
RWStructuredBuffer<uint> results:register(u0);
#define V3 float3
#define F asfloat
#define U asuint
#define OUT out
V3 load3(uint p){return V3(F(scene[p]),F(scene[p+1u]),F(scene[p+2u]));}
bool boxHit(V3 lo,V3 hi,V3 o,V3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
}
bool triHit(uint p,V3 o,V3 d,float mn,float mx,OUT float t){
    V3 a=load3(p),e1=load3(p+4u)-a,e2=load3(p+8u)-a;
    V3 v=cross(d,e2);float det=dot(e1,v);
    if(abs(det)<=1.e-7*sqrt(dot(e1,e1)*dot(e2,e2)*dot(d,d)))return false;
    V3 s=o-a;float u=dot(s,v)/det;if(u<0.0||u>1.0)return false;
    V3 q=cross(s,e1);float w=dot(d,q)/det;if(w<0.0||u+w>1.0)return false;
    t=dot(e2,q)/det;return t>=mn&&t<=mx;
}
void traceRay(uint i){
    if(i>=rays[0])return;
    uint p=4u+i*12u;
    V3 o=V3(F(rays[p]),F(rays[p+1u]),F(rays[p+2u]));
    V3 d=V3(F(rays[p+4u]),F(rays[p+5u]),F(rays[p+6u]));
    float mn=F(rays[p+3u]),mx=F(rays[p+7u]),best=mx;
    uint skip=rays[p+8u],id=0xffffffffu,n=0u,nt=0u,tt=0u,status=0u;
    while(n<scene[0]){
        if(nt>=rays[1]){status=1u;break;}
        ++nt;uint a=4u+n*12u;
        uint count=scene[a+7u],escape=scene[a+8u];
        if(!boxHit(load3(a),load3(a+4u),o,d,mn,best)){n=escape;continue;}
        if(count==0u){++n;continue;}
        for(uint j=0u;j<count;++j){
            uint b=scene[2]+(scene[a+3u]+j)*12u,k=scene[b+3u];
            if(k==skip)continue;
            if(tt>=rays[2]){status=2u;break;}++tt;
            float t=0.0;
            if(triHit(b,o,d,mn,best,t)&&t<mx&&(t<best||(t==best&&k<id))){id=k;best=t;}
        }
        if(status!=0u)break;
        n=escape;
    }
    uint q=i*8u;
    results[q]=status==0u?id:0xffffffffu;results[q+1u]=U(status==0u?best:mx);
    results[q+2u]=nt;results[q+3u]=tt;results[q+4u]=status;
    results[q+5u]=0u;results[q+6u]=0u;results[q+7u]=0u;
}

[numthreads(64,1,1)] void main(uint3 id:SV_DispatchThreadID){traceRay(id.x);}
)BH";
inline constexpr char kGiTraceComputeGlsl[] = R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Scene {uint scene[];};
layout(std430,set=0,binding=1) readonly buffer Rays {uint rays[];};
layout(std430,set=0,binding=2) writeonly buffer Results {uint results[];};
#define V3 vec3
#define F uintBitsToFloat
#define U floatBitsToUint
#define OUT out
V3 load3(uint p){return V3(F(scene[p]),F(scene[p+1u]),F(scene[p+2u]));}
bool boxHit(V3 lo,V3 hi,V3 o,V3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
}
bool triHit(uint p,V3 o,V3 d,float mn,float mx,OUT float t){
    V3 a=load3(p),e1=load3(p+4u)-a,e2=load3(p+8u)-a;
    V3 v=cross(d,e2);float det=dot(e1,v);
    if(abs(det)<=1.e-7*sqrt(dot(e1,e1)*dot(e2,e2)*dot(d,d)))return false;
    V3 s=o-a;float u=dot(s,v)/det;if(u<0.0||u>1.0)return false;
    V3 q=cross(s,e1);float w=dot(d,q)/det;if(w<0.0||u+w>1.0)return false;
    t=dot(e2,q)/det;return t>=mn&&t<=mx;
}
void traceRay(uint i){
    if(i>=rays[0])return;
    uint p=4u+i*12u;
    V3 o=V3(F(rays[p]),F(rays[p+1u]),F(rays[p+2u]));
    V3 d=V3(F(rays[p+4u]),F(rays[p+5u]),F(rays[p+6u]));
    float mn=F(rays[p+3u]),mx=F(rays[p+7u]),best=mx;
    uint skip=rays[p+8u],id=0xffffffffu,n=0u,nt=0u,tt=0u,status=0u;
    while(n<scene[0]){
        if(nt>=rays[1]){status=1u;break;}
        ++nt;uint a=4u+n*12u;
        uint count=scene[a+7u],escape=scene[a+8u];
        if(!boxHit(load3(a),load3(a+4u),o,d,mn,best)){n=escape;continue;}
        if(count==0u){++n;continue;}
        for(uint j=0u;j<count;++j){
            uint b=scene[2]+(scene[a+3u]+j)*12u,k=scene[b+3u];
            if(k==skip)continue;
            if(tt>=rays[2]){status=2u;break;}++tt;
            float t=0.0;
            if(triHit(b,o,d,mn,best,t)&&t<mx&&(t<best||(t==best&&k<id))){id=k;best=t;}
        }
        if(status!=0u)break;
        n=escape;
    }
    uint q=i*8u;
    results[q]=status==0u?id:0xffffffffu;results[q+1u]=U(status==0u?best:mx);
    results[q+2u]=nt;results[q+3u]=tt;results[q+4u]=status;
    results[q+5u]=0u;results[q+6u]=0u;results[q+7u]=0u;
}

void main(){traceRay(gl_GlobalInvocationID.x);}
)BH";
}
