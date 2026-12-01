#pragma once
namespace black::horizon::shaders {
inline constexpr char kGiTransportComputeHlsl[] = R"BH(StructuredBuffer<uint> scene:register(t0);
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
                        ++visible;r+=albedo*read3(light+4u)*(cosine*attenuation/pi);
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
[numthreads(64,1,1)] void main(uint3 group:SV_GroupID,uint3 local:SV_GroupThreadID){transport(group.x,local.x);}
)BH";
inline constexpr char kGiTransportComputeGlsl[] = R"BH(#version 450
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
                        ++visible;r+=albedo*read3(light+4u)*(cosine*attenuation/pi);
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
void main(){transport(gl_WorkGroupID.x,gl_LocalInvocationID.x);}
)BH";
}
