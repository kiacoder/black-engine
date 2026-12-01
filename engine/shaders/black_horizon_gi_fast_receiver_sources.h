#pragma once
namespace black::horizon::shaders {
inline constexpr char kGiVisibilityComputeHlsl[] = R"BH(StructuredBuffer<uint> scene:register(t0);
StructuredBuffer<uint> params:register(t1);
RWStructuredBuffer<uint> mask:register(u0);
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
    V3 s=o-a;float u=dot(s,v)/det;if(u< -8.e-6||u>1.0+8.e-6)return false;
    V3 q=cross(s,e1);float w=dot(d,q)/det;if(w< -8.e-6||u+w>1.0+8.e-6)return false;
    t=dot(e2,q)/det;return t>=mn&&t<=mx;
}

void trace(V3 o,V3 d,float mn,float mx,uint skip,OUT uint id,OUT uint hitOffset,OUT float best, inout uint nt,inout uint tt,inout uint status){
    uint n=0u;id=0xffffffffu;hitOffset=0u;best=mx;
    while(n<scene[0]){
        if(nt>=params[1]){status=1u;break;}
        ++nt;uint a=4u+n*12u;
        uint count=scene[a+7u],escape=scene[a+8u];
        if(!boxHit(load3(a),load3(a+4u),o,d,mn,best)){n=escape;continue;}
        if(count==0u){++n;continue;}
        for(uint j=0u;j<count;++j){
            uint b=scene[2]+(scene[a+3u]+j)*12u,k=scene[b+3u];
            if(k==skip)continue;
            if(tt>=params[2]){status=2u;break;}++tt;
            float t=0.0;
            if(triHit(b,o,d,mn,best,t)&&t<mx&&(t<best||(t==best&&k<id))){id=k;best=t;hitOffset=b;}
        }
        if(status!=0u)break;
        n=escape;
    }

}
V3 read3(uint p){return V3(F(params[p]),F(params[p+1u]),F(params[p+2u]));}
#define U3 uint3

void receiver(uint i){
    if(i>=params[0])return;
    uint p=16u+i*12u;
    V3 pos=read3(p),normal=normalize(read3(p+4u)),origin=read3(4u),spacing=read3(8u);
    float bias=F(params[7]),metal=F(params[p+7u]);
    U3 dims=U3(params[12],params[13],params[14]);
    V3 u=(pos-origin)/spacing;
    V3 r=V3(0,0,0),e=r,v=r;
    uint bits=0u,blocked=0u,nt=0u,tt=0u,status=0u;
    if(any(u<V3(0,0,0))||any(u>V3(dims-U3(1,1,1))))status=4u;
    else{
        U3 base=min(U3(u),dims-U3(2,2,2));
        V3 f=u-V3(base),rayOrigin=pos+normal*bias;
        for(uint k=0u;k<8u;++k){
            U3 corner=base+U3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
            float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
            if(w<=0.0)continue;
            if(params[p+3u]!=0u){
                V3 delta=origin+spacing*V3(corner)-rayOrigin;float dist=length(delta);
                if(dist>bias){
                    uint id,off;float t;
                    trace(rayOrigin,delta/dist,0.0,dist,0xffffffffu,id,off,t,nt,tt,status);
                    if(status!=0u)break;
                    if(id!=0xffffffffu){++blocked;continue;}
                }
            }
            bits|=1u<<k;
        }
    }
    mask[i]=status!=0u?0x80000000u:bits;
}
[numthreads(64,1,1)] void main(uint3 id:SV_DispatchThreadID){receiver(id.x);}
)BH";
inline constexpr char kGiFastReceiverComputeHlsl[] = R"BH(StructuredBuffer<uint> mask:register(t0);
StructuredBuffer<uint> rangeCfg:register(t3);
StructuredBuffer<uint> params:register(t1);
StructuredBuffer<uint> lobes:register(t2);
RWStructuredBuffer<uint> results:register(u0);
#define V3 float3
#define F asfloat
#define U asuint
#define OUT out
V3 read3(uint p){return V3(F(params[p]),F(params[p+1u]),F(params[p+2u]));}
#define U3 uint3

V3 readLobe(uint p){return V3(F(lobes[p]),F(lobes[p+1u]),F(lobes[p+2u]));}
void receiver(uint i){
    if(i>=params[0])return;
    uint p=16u+i*12u;
    V3 pos=read3(p),normal=normalize(read3(p+4u)),origin=read3(4u),spacing=read3(8u);
    float bias=F(params[7]),metal=F(params[p+7u]);
    U3 dims=U3(params[12],params[13],params[14]);
    V3 u=(pos-origin)/spacing;
    V3 r=V3(0,0,0),e=r,v=r;
    float coverage=0.0;uint accepted=0u,blocked=0u,nt=0u,tt=0u,status=0u;
    if((mask[i]&0x80000000u)!=0u||any(u<V3(0,0,0))||any(u>V3(dims-U3(1,1,1))))status=4u;
    else{
        U3 base=min(U3(u),dims-U3(2,2,2));
        V3 f=u-V3(base),rayOrigin=pos+normal*bias;
        for(uint k=0u;k<8u;++k){
            U3 corner=base+U3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
            float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
            if(w<=0.0)continue;
            if((mask[i]&(1u<<k))==0u){++blocked;continue;}
            uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
            for(uint a=0u;a<3u;++a){
                float weight=w*normal[a]*normal[a];if(weight==0.0)continue;
                uint l=(probe*6u+a*2u+(normal[a]<0.0?1u:0u))*16u;
                if(lobes[l+3u]!=0u){status=8u;break;}
                r+=readLobe(l)*weight;e+=readLobe(l+4u)*weight;v+=readLobe(l+8u)*weight;
            }
            if(status!=0u)break;
            coverage+=w;++accepted;
        }
    }
    if(status!=0u||coverage<=0.0){r=V3(0,0,0);e=r;v=r;coverage=0.0;}
    else{r/=coverage;e/=coverage;v/=coverage;}
    uint q=rangeCfg[2]+i*4u;
    if(q+3u>=rangeCfg[3])return;
    V3 energy=r+e;
    bool bad=status!=0u||!(coverage>=0.0&&coverage<=1.00001)||accepted>8u||((coverage>0.0)!=(accepted>0u));
    for(uint c=0u;c<3u;++c)if(!(r[c]>=0.0&&e[c]>=0.0&&energy[c]<=1.e6))bad=true;
    if(bad||coverage==0.0)energy=V3(0,0,0);
    for(uint c=0u;c<3u;++c)results[q+c]=U(energy[c]);
    results[q+3u]=bad?0x80000000u:(coverage>0.0?(256u|accepted):0u);
}
[numthreads(64,1,1)] void main(uint3 id:SV_DispatchThreadID){if(id.x<rangeCfg[1])receiver(rangeCfg[0]+id.x);}
)BH";
inline constexpr char kGiVisibilityComputeGlsl[] = R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Scene {uint scene[];};
layout(std430,set=0,binding=1) readonly buffer Rays {uint params[];};
layout(std430,set=0,binding=2) writeonly buffer Mask {uint mask[];};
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
    V3 s=o-a;float u=dot(s,v)/det;if(u< -8.e-6||u>1.0+8.e-6)return false;
    V3 q=cross(s,e1);float w=dot(d,q)/det;if(w< -8.e-6||u+w>1.0+8.e-6)return false;
    t=dot(e2,q)/det;return t>=mn&&t<=mx;
}

void trace(V3 o,V3 d,float mn,float mx,uint skip,OUT uint id,OUT uint hitOffset,OUT float best, inout uint nt,inout uint tt,inout uint status){
    uint n=0u;id=0xffffffffu;hitOffset=0u;best=mx;
    while(n<scene[0]){
        if(nt>=params[1]){status=1u;break;}
        ++nt;uint a=4u+n*12u;
        uint count=scene[a+7u],escape=scene[a+8u];
        if(!boxHit(load3(a),load3(a+4u),o,d,mn,best)){n=escape;continue;}
        if(count==0u){++n;continue;}
        for(uint j=0u;j<count;++j){
            uint b=scene[2]+(scene[a+3u]+j)*12u,k=scene[b+3u];
            if(k==skip)continue;
            if(tt>=params[2]){status=2u;break;}++tt;
            float t=0.0;
            if(triHit(b,o,d,mn,best,t)&&t<mx&&(t<best||(t==best&&k<id))){id=k;best=t;hitOffset=b;}
        }
        if(status!=0u)break;
        n=escape;
    }

}
V3 read3(uint p){return V3(F(params[p]),F(params[p+1u]),F(params[p+2u]));}
#define U3 uvec3

void receiver(uint i){
    if(i>=params[0])return;
    uint p=16u+i*12u;
    V3 pos=read3(p),normal=normalize(read3(p+4u)),origin=read3(4u),spacing=read3(8u);
    float bias=F(params[7]),metal=F(params[p+7u]);
    U3 dims=U3(params[12],params[13],params[14]);
    V3 u=(pos-origin)/spacing;
    V3 r=V3(0,0,0),e=r,v=r;
    uint bits=0u,blocked=0u,nt=0u,tt=0u,status=0u;
    if(any(lessThan(u,V3(0,0,0)))||any(greaterThan(u,V3(dims-U3(1,1,1)))))status=4u;
    else{
        U3 base=min(U3(u),dims-U3(2,2,2));
        V3 f=u-V3(base),rayOrigin=pos+normal*bias;
        for(uint k=0u;k<8u;++k){
            U3 corner=base+U3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
            float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
            if(w<=0.0)continue;
            if(params[p+3u]!=0u){
                V3 delta=origin+spacing*V3(corner)-rayOrigin;float dist=length(delta);
                if(dist>bias){
                    uint id,off;float t;
                    trace(rayOrigin,delta/dist,0.0,dist,0xffffffffu,id,off,t,nt,tt,status);
                    if(status!=0u)break;
                    if(id!=0xffffffffu){++blocked;continue;}
                }
            }
            bits|=1u<<k;
        }
    }
    mask[i]=status!=0u?0x80000000u:bits;
}
void main(){receiver(gl_GlobalInvocationID.x);}
)BH";
inline constexpr char kGiFastReceiverComputeGlsl[] = R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Mask {uint mask[];};
layout(std430,set=0,binding=4) readonly buffer RangeCfg {uint rangeCfg[];};
layout(std430,set=0,binding=1) readonly buffer Rays {uint params[];};
layout(std430,set=0,binding=2) readonly buffer Lobes {uint lobes[];};
layout(std430,set=0,binding=3) writeonly buffer Results {uint results[];};
#define V3 vec3
#define F uintBitsToFloat
#define U floatBitsToUint
#define OUT out
V3 read3(uint p){return V3(F(params[p]),F(params[p+1u]),F(params[p+2u]));}
#define U3 uvec3

V3 readLobe(uint p){return V3(F(lobes[p]),F(lobes[p+1u]),F(lobes[p+2u]));}
void receiver(uint i){
    if(i>=params[0])return;
    uint p=16u+i*12u;
    V3 pos=read3(p),normal=normalize(read3(p+4u)),origin=read3(4u),spacing=read3(8u);
    float bias=F(params[7]),metal=F(params[p+7u]);
    U3 dims=U3(params[12],params[13],params[14]);
    V3 u=(pos-origin)/spacing;
    V3 r=V3(0,0,0),e=r,v=r;
    float coverage=0.0;uint accepted=0u,blocked=0u,nt=0u,tt=0u,status=0u;
    if(any(lessThan(u,V3(0,0,0)))||any(greaterThan(u,V3(dims-U3(1,1,1)))))status=4u;
    else{
        U3 base=min(U3(u),dims-U3(2,2,2));
        V3 f=u-V3(base),rayOrigin=pos+normal*bias;
        for(uint k=0u;k<8u;++k){
            U3 corner=base+U3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
            float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
            if(w<=0.0)continue;
            if((mask[i]&(1u<<k))==0u){++blocked;continue;}
            uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
            for(uint a=0u;a<3u;++a){
                float weight=w*normal[a]*normal[a];if(weight==0.0)continue;
                uint l=(probe*6u+a*2u+(normal[a]<0.0?1u:0u))*16u;
                if(lobes[l+3u]!=0u){status=8u;break;}
                r+=readLobe(l)*weight;e+=readLobe(l+4u)*weight;v+=readLobe(l+8u)*weight;
            }
            if(status!=0u)break;
            coverage+=w;++accepted;
        }
    }
    if(status!=0u||coverage<=0.0){r=V3(0,0,0);e=r;v=r;coverage=0.0;}
    else{r/=coverage;e/=coverage;v/=coverage;}
    uint q=rangeCfg[2]+i*4u;
    if(q+3u>=rangeCfg[3])return;
    V3 energy=r+e;
    bool bad=status!=0u||!(coverage>=0.0&&coverage<=1.00001)||accepted>8u||((coverage>0.0)!=(accepted>0u));
    for(uint c=0u;c<3u;++c)if(!(r[c]>=0.0&&e[c]>=0.0&&energy[c]<=1.e6))bad=true;
    if(bad||coverage==0.0)energy=V3(0,0,0);
    for(uint c=0u;c<3u;++c)results[q+c]=U(energy[c]);
    results[q+3u]=bad?0x80000000u:(coverage>0.0?(256u|accepted):0u);
}
void main(){if(gl_GlobalInvocationID.x<rangeCfg[1])receiver(rangeCfg[0]+gl_GlobalInvocationID.x);}
)BH";
inline constexpr char kGiFastTransportComputeHlsl[] = R"BH(StructuredBuffer<uint> lightEnergy:register(t3);
StructuredBuffer<uint> rangeCfg:register(t2);
StructuredBuffer<uint> scene:register(t0);
StructuredBuffer<uint> params:register(t1);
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

void trace(V3 o,V3 d,float mn,float mx,uint skip,OUT uint id,OUT uint hitOffset,OUT float best, inout uint nt,inout uint tt,inout uint status){
    uint n=0u;id=0xffffffffu;hitOffset=0u;best=mx;
    while(n<scene[0]){
        if(nt>=params[1]){status=1u;break;}
        ++nt;uint a=4u+n*12u;
        uint count=scene[a+7u],escape=scene[a+8u];
        if(!boxHit(load3(a),load3(a+4u),o,d,mn,best)){n=escape;continue;}
        if(count==0u){++n;continue;}
        for(uint j=0u;j<count;++j){
            uint b=scene[2]+(scene[a+3u]+j)*12u,k=scene[b+3u];
            if(k==skip)continue;
            if(tt>=params[2]){status=2u;break;}++tt;
            float t=0.0;
            if(triHit(b,o,d,mn,best,t)&&t<mx&&(t<best||(t==best&&k<id))){id=k;best=t;hitOffset=b;}
        }
        if(status!=0u)break;
        n=escape;
    }

}
V3 read3(uint p){return V3(F(params[p]),F(params[p+1u]),F(params[p+2u]));}
float radical(uint x){
    x=(x<<16u)|(x>>16u);x=((x&0x55555555u)<<1u)|((x&0xaaaaaaaau)>>1u);
    x=((x&0x33333333u)<<2u)|((x&0xccccccccu)>>2u);
    x=((x&0x0f0f0f0fu)<<4u)|((x&0xf0f0f0f0u)>>4u);
    x=((x&0x00ff00ffu)<<8u)|((x&0xff00ff00u)>>8u);
    return float(x)*2.3283064365386963e-10;
}
groupshared V3 sr[64],se[64],sv[64];
groupshared uint ss[64],sh[64],sl[64],sb[64],sn[64],st[64];
void transport(uint group,uint lane){
    if(group>=params[0])return;
    uint query=params[7]+group*12u,samples=params[3];
    V3 pos=read3(query),normal=normalize(read3(query+4u)),environment=read3(query+8u);
    float bias=F(params[query+3u]),maxDist=F(params[query+7u]);
    V3 tangent=normalize(cross(abs(normal.y)<.9?V3(0,1,0):V3(1,0,0),normal));
    V3 bitangent=cross(normal,tangent),origin=pos+normal*bias;
    V3 r=V3(0,0,0),e=r,v=r;
    uint failure=0u,hits=0u,visible=0u,blocked=0u,nodes=0u,triangles=0u;
    const float pi=3.14159265358979323846;
    for(uint i=lane;i<samples;i+=64u){
        uint nt=0u,tt=0u,status=0u,id,off;float dist;
        float u=(float(i)+.5)/float(samples),phi=2.0*pi*radical(i),rad=sqrt(u);
        V3 dir=tangent*(rad*cos(phi))+bitangent*(rad*sin(phi))+normal*sqrt(1.0-u);
        trace(origin,dir,bias,maxDist,0xffffffffu,id,off,dist,nt,tt,status);
        if(status==0u){
            if(id==0xffffffffu)v+=environment;
            else{
                ++hits;
                V3 a=load3(off),hn=normalize(cross(load3(off+4u)-a,load3(off+8u)-a));
                if(dot(hn,dir)<0.0){
                    uint mat=8u+id*8u;
                    e+=read3(mat+4u);
                    V3 albedo=read3(mat),hitPosition=origin+dir*dist,shadowOrigin=hitPosition+hn*bias;
                    for(uint l=0u;l<params[4];++l){
                        uint light=params[6]+l*8u;
                        V3 delta=read3(light)-hitPosition;float r2=dot(delta,delta);
                        if(r2<=bias*bias)continue;
                        float radius=F(params[light+3u]),attenuation=1.0/r2;
                        if(radius>0.0){
                            float ratio=r2/(radius*radius);
                            if(ratio>=1.0)continue;
                            float falloff=1.0-ratio*ratio;
                            attenuation=falloff*falloff/max(r2,.0001);
                        }
                        float cosine=dot(hn,delta/sqrt(r2));if(cosine<=0.0)continue;
                        V3 sd=read3(light)-shadowOrigin;float len=length(sd);
                        if(len<=2.0*bias)continue;
                        uint blocker,bOff;float bDist;
                        trace(shadowOrigin,sd/len,bias,len-bias,id,blocker,bOff,bDist,nt,tt,status);
                        if(status!=0u)break;
                        if(blocker!=0xffffffffu){++blocked;continue;}
                        ++visible;r+=albedo*V3(F(lightEnergy[l*3u]),F(lightEnergy[l*3u+1u]),F(lightEnergy[l*3u+2u]))*(cosine*attenuation/pi);
                    }
                }
            }
        }
        nodes+=nt;triangles+=tt;failure|=status;
    }
    sr[lane]=r;se[lane]=e;sv[lane]=v;ss[lane]=failure;
    sh[lane]=hits;sl[lane]=visible;sb[lane]=blocked;sn[lane]=nodes;st[lane]=triangles;
    GroupMemoryBarrierWithGroupSync();
    for(uint stride=32u;stride>0u;stride>>=1u){
        if(lane<stride){
            sr[lane]+=sr[lane+stride];se[lane]+=se[lane+stride];sv[lane]+=sv[lane+stride];
            ss[lane]|=ss[lane+stride];sh[lane]+=sh[lane+stride];sl[lane]+=sl[lane+stride];
            sb[lane]+=sb[lane+stride];sn[lane]+=sn[lane+stride];st[lane]+=st[lane+stride];
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if(lane==0u){
        uint p=group*16u;float scale=ss[0]==0u?pi/float(samples):0.0;
        for(uint j=0u;j<3u;++j){results[p+j]=U(sr[0][j]*scale);results[p+4u+j]=U(se[0][j]*scale);results[p+8u+j]=U(sv[0][j]*scale);}
        results[p+3u]=ss[0];results[p+7u]=sh[0];results[p+11u]=sl[0];results[p+12u]=sb[0];
        results[p+13u]=sn[0];results[p+14u]=st[0];results[p+15u]=0u;
    }
}
[numthreads(64,1,1)] void main(uint3 group:SV_GroupID,uint3 local:SV_GroupThreadID){if(group.x<rangeCfg[1])transport(rangeCfg[0]+group.x,local.x);}
)BH";
inline constexpr char kGiFastTransportComputeGlsl[] = R"BH(#version 450
layout(std430,set=0,binding=4) readonly buffer LightEnergy {uint lightEnergy[];};
layout(std430,set=0,binding=3) readonly buffer RangeCfg {uint rangeCfg[];};
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Scene {uint scene[];};
layout(std430,set=0,binding=1) readonly buffer Rays {uint params[];};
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

void trace(V3 o,V3 d,float mn,float mx,uint skip,OUT uint id,OUT uint hitOffset,OUT float best, inout uint nt,inout uint tt,inout uint status){
    uint n=0u;id=0xffffffffu;hitOffset=0u;best=mx;
    while(n<scene[0]){
        if(nt>=params[1]){status=1u;break;}
        ++nt;uint a=4u+n*12u;
        uint count=scene[a+7u],escape=scene[a+8u];
        if(!boxHit(load3(a),load3(a+4u),o,d,mn,best)){n=escape;continue;}
        if(count==0u){++n;continue;}
        for(uint j=0u;j<count;++j){
            uint b=scene[2]+(scene[a+3u]+j)*12u,k=scene[b+3u];
            if(k==skip)continue;
            if(tt>=params[2]){status=2u;break;}++tt;
            float t=0.0;
            if(triHit(b,o,d,mn,best,t)&&t<mx&&(t<best||(t==best&&k<id))){id=k;best=t;hitOffset=b;}
        }
        if(status!=0u)break;
        n=escape;
    }

}
V3 read3(uint p){return V3(F(params[p]),F(params[p+1u]),F(params[p+2u]));}
float radical(uint x){
    x=(x<<16u)|(x>>16u);x=((x&0x55555555u)<<1u)|((x&0xaaaaaaaau)>>1u);
    x=((x&0x33333333u)<<2u)|((x&0xccccccccu)>>2u);
    x=((x&0x0f0f0f0fu)<<4u)|((x&0xf0f0f0f0u)>>4u);
    x=((x&0x00ff00ffu)<<8u)|((x&0xff00ff00u)>>8u);
    return float(x)*2.3283064365386963e-10;
}
shared V3 sr[64],se[64],sv[64];
shared uint ss[64],sh[64],sl[64],sb[64],sn[64],st[64];
void transport(uint group,uint lane){
    if(group>=params[0])return;
    uint query=params[7]+group*12u,samples=params[3];
    V3 pos=read3(query),normal=normalize(read3(query+4u)),environment=read3(query+8u);
    float bias=F(params[query+3u]),maxDist=F(params[query+7u]);
    V3 tangent=normalize(cross(abs(normal.y)<.9?V3(0,1,0):V3(1,0,0),normal));
    V3 bitangent=cross(normal,tangent),origin=pos+normal*bias;
    V3 r=V3(0,0,0),e=r,v=r;
    uint failure=0u,hits=0u,visible=0u,blocked=0u,nodes=0u,triangles=0u;
    const float pi=3.14159265358979323846;
    for(uint i=lane;i<samples;i+=64u){
        uint nt=0u,tt=0u,status=0u,id,off;float dist;
        float u=(float(i)+.5)/float(samples),phi=2.0*pi*radical(i),rad=sqrt(u);
        V3 dir=tangent*(rad*cos(phi))+bitangent*(rad*sin(phi))+normal*sqrt(1.0-u);
        trace(origin,dir,bias,maxDist,0xffffffffu,id,off,dist,nt,tt,status);
        if(status==0u){
            if(id==0xffffffffu)v+=environment;
            else{
                ++hits;
                V3 a=load3(off),hn=normalize(cross(load3(off+4u)-a,load3(off+8u)-a));
                if(dot(hn,dir)<0.0){
                    uint mat=8u+id*8u;
                    e+=read3(mat+4u);
                    V3 albedo=read3(mat),hitPosition=origin+dir*dist,shadowOrigin=hitPosition+hn*bias;
                    for(uint l=0u;l<params[4];++l){
                        uint light=params[6]+l*8u;
                        V3 delta=read3(light)-hitPosition;float r2=dot(delta,delta);
                        if(r2<=bias*bias)continue;
                        float radius=F(params[light+3u]),attenuation=1.0/r2;
                        if(radius>0.0){
                            float ratio=r2/(radius*radius);
                            if(ratio>=1.0)continue;
                            float falloff=1.0-ratio*ratio;
                            attenuation=falloff*falloff/max(r2,.0001);
                        }
                        float cosine=dot(hn,delta/sqrt(r2));if(cosine<=0.0)continue;
                        V3 sd=read3(light)-shadowOrigin;float len=length(sd);
                        if(len<=2.0*bias)continue;
                        uint blocker,bOff;float bDist;
                        trace(shadowOrigin,sd/len,bias,len-bias,id,blocker,bOff,bDist,nt,tt,status);
                        if(status!=0u)break;
                        if(blocker!=0xffffffffu){++blocked;continue;}
                        ++visible;r+=albedo*V3(F(lightEnergy[l*3u]),F(lightEnergy[l*3u+1u]),F(lightEnergy[l*3u+2u]))*(cosine*attenuation/pi);
                    }
                }
            }
        }
        nodes+=nt;triangles+=tt;failure|=status;
    }
    sr[lane]=r;se[lane]=e;sv[lane]=v;ss[lane]=failure;
    sh[lane]=hits;sl[lane]=visible;sb[lane]=blocked;sn[lane]=nodes;st[lane]=triangles;
    barrier();
    for(uint stride=32u;stride>0u;stride>>=1u){
        if(lane<stride){
            sr[lane]+=sr[lane+stride];se[lane]+=se[lane+stride];sv[lane]+=sv[lane+stride];
            ss[lane]|=ss[lane+stride];sh[lane]+=sh[lane+stride];sl[lane]+=sl[lane+stride];
            sb[lane]+=sb[lane+stride];sn[lane]+=sn[lane+stride];st[lane]+=st[lane+stride];
        }
        barrier();
    }
    if(lane==0u){
        uint p=group*16u;float scale=ss[0]==0u?pi/float(samples):0.0;
        for(uint j=0u;j<3u;++j){results[p+j]=U(sr[0][j]*scale);results[p+4u+j]=U(se[0][j]*scale);results[p+8u+j]=U(sv[0][j]*scale);}
        results[p+3u]=ss[0];results[p+7u]=sh[0];results[p+11u]=sl[0];results[p+12u]=sb[0];
        results[p+13u]=sn[0];results[p+14u]=st[0];results[p+15u]=0u;
    }
}
void main(){if(gl_WorkGroupID.x<rangeCfg[1])transport(rangeCfg[0]+gl_WorkGroupID.x,gl_LocalInvocationID.x);}
)BH";
}
