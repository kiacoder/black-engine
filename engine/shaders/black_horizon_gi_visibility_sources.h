#pragma once
namespace black::horizon::shaders {
inline constexpr char kGiVisibilityBakeComputeHlsl[] = R"BH(StructuredBuffer<uint> scene:register(t0);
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


// Face order +X,-X,+Y,-Y,+Z,-Z. Unnormalized rays store axis depth.
V3 faceRay(uint f,float x,float y){
    if(f==0u)return V3(1,y,-x);if(f==1u)return V3(-1,y,x);
    if(f==2u)return V3(x,1,-y);if(f==3u)return V3(x,-1,y);
    if(f==4u)return V3(x,y,1);return V3(-x,y,-1);
}
void cacheDepth(uint i){
    uint res=params[16u+params[0]*12u+0u],faceSize=res*res;
    if(i>=params[3]*6u*faceSize)return;
    uint probe=i/(6u*faceSize),f=(i/faceSize)%6u,pixel=i%faceSize;
    U3 dims=U3(params[12],params[13],params[14]);
    U3 cell=U3(probe%dims.x,(probe/dims.x)%dims.y,probe/(dims.x*dims.y));
    V3 origin=read3(4u)+read3(8u)*V3(cell);
    float x=2.0*(float(pixel%res)+.5)/float(res)-1.0;
    float y=1.0-2.0*(float(pixel/res)+.5)/float(res);
    uint id,off,nt=0u,tt=0u,status=0u;float depth;
    trace(origin,faceRay(f,x,y),F(params[7]),F(params[16u+params[0]*12u+1u]),0xffffffffu,id,off,depth,nt,tt,status);
    results[i]=status==0u?U(depth):0u;
}
[numthreads(64,1,1)] void main(uint3 id:SV_DispatchThreadID){cacheDepth(id.x);}
)BH";
inline constexpr char kGiVisibilitySampleComputeHlsl[] = R"BH(StructuredBuffer<uint> scene:register(t0);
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

#define I2 int2
bool cacheVisible(uint probe,V3 delta,float bias){
    V3 a=abs(delta);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];if(z<=bias)return true;
    uint f=2u*axis+(delta[axis]<0.0?1u:0u);
    float2 p;
    if(f==0u)p=float2(-delta.z,delta.y);else if(f==1u)p=float2(delta.z,delta.y);
    else if(f==2u)p=float2(delta.x,-delta.z);else if(f==3u)p=float2(delta.x,delta.z);
    else if(f==4u)p=delta.xy;else p=float2(-delta.x,delta.y);
    uint res=params[16u+params[0]*12u+0u],base=(probe*6u+f)*res*res;
    float2 uv=(float2(p.x,-p.y)/z*.5+.5)*float(res);
    I2 nearest=clamp(I2(floor(uv)),I2(0,0),I2(int(res)-1,int(res)-1));
    float depth=F(scene[base+uint(nearest.y)*res+uint(nearest.x)]);
    if(params[16u+params[0]*12u+3u]!=0u){
        I2 start=I2(floor(uv-.5));
        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
            I2 t=clamp(start+I2(x,y),I2(0,0),I2(int(res)-1,int(res)-1));
            depth=min(depth,F(scene[base+uint(t.y)*res+uint(t.x)]));
        }
    }
    // Zero means invalid ray; fail closed. Finite-range misses store max depth.
    return depth>0.0&&z<=depth+F(params[16u+params[0]*12u+2u]);
}
void receiver(uint i){
    if(i>=params[0])return;
    uint p=16u+i*12u;
    V3 pos=read3(p),normal=normalize(read3(p+4u)),origin=read3(4u),spacing=read3(8u);
    float bias=F(params[7]),metal=F(params[p+7u]);
    U3 dims=U3(params[12],params[13],params[14]);
    V3 u=(pos-origin)/spacing;
    V3 r=V3(0,0,0),e=r,v=r;
    float coverage=0.0;uint accepted=0u,blocked=0u,nt=0u,tt=0u,status=0u;
    if(any(u<V3(0,0,0))||any(u>V3(dims-U3(1,1,1))))status=4u;
    else{
        U3 base=min(U3(u),dims-U3(2,2,2));
        V3 f=u-V3(base),rayOrigin=pos+normal*bias;
        for(uint k=0u;k<8u;++k){
            U3 corner=base+U3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
            float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
            if(w<=0.0)continue;
            uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
            if(params[p+3u]!=0u&&!cacheVisible(probe,rayOrigin-(origin+spacing*V3(corner)),bias)){++blocked;continue;}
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
    // Only reflected+emissive indirect energy. Environment is separate
    // to avoid counting existing sky lighting twice. Lambert diffuse
    // reference, no specular or Fresnel term.
    V3 diffuse=(r+e)*read3(p+8u)*((1.0-metal)/3.14159265358979323846);
    uint q=i*24u;
    for(uint a=0u;a<3u;++a){results[q+a]=U(r[a]);results[q+4u+a]=U(e[a]);results[q+8u+a]=U(v[a]);results[q+12u+a]=U(diffuse[a]);}
    results[q+3u]=status;results[q+7u]=U(coverage);results[q+11u]=accepted;results[q+15u]=blocked;
    results[q+16u]=nt;results[q+17u]=tt;
    for(uint a=18u;a<24u;++a)results[q+a]=0u;
}
[numthreads(64,1,1)] void main(uint3 id:SV_DispatchThreadID){receiver(id.x);}
)BH";
inline constexpr char kGiVisibilityBakeComputeGlsl[] = R"BH(#version 450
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


// Face order +X,-X,+Y,-Y,+Z,-Z. Unnormalized rays store axis depth.
V3 faceRay(uint f,float x,float y){
    if(f==0u)return V3(1,y,-x);if(f==1u)return V3(-1,y,x);
    if(f==2u)return V3(x,1,-y);if(f==3u)return V3(x,-1,y);
    if(f==4u)return V3(x,y,1);return V3(-x,y,-1);
}
void cacheDepth(uint i){
    uint res=params[16u+params[0]*12u+0u],faceSize=res*res;
    if(i>=params[3]*6u*faceSize)return;
    uint probe=i/(6u*faceSize),f=(i/faceSize)%6u,pixel=i%faceSize;
    U3 dims=U3(params[12],params[13],params[14]);
    U3 cell=U3(probe%dims.x,(probe/dims.x)%dims.y,probe/(dims.x*dims.y));
    V3 origin=read3(4u)+read3(8u)*V3(cell);
    float x=2.0*(float(pixel%res)+.5)/float(res)-1.0;
    float y=1.0-2.0*(float(pixel/res)+.5)/float(res);
    uint id,off,nt=0u,tt=0u,status=0u;float depth;
    trace(origin,faceRay(f,x,y),F(params[7]),F(params[16u+params[0]*12u+1u]),0xffffffffu,id,off,depth,nt,tt,status);
    results[i]=status==0u?U(depth):0u;
}
void main(){cacheDepth(gl_GlobalInvocationID.x);}
)BH";
inline constexpr char kGiVisibilitySampleComputeGlsl[] = R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Scene {uint scene[];};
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

#define I2 ivec2
bool cacheVisible(uint probe,V3 delta,float bias){
    V3 a=abs(delta);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];if(z<=bias)return true;
    uint f=2u*axis+(delta[axis]<0.0?1u:0u);
    vec2 p;
    if(f==0u)p=vec2(-delta.z,delta.y);else if(f==1u)p=vec2(delta.z,delta.y);
    else if(f==2u)p=vec2(delta.x,-delta.z);else if(f==3u)p=vec2(delta.x,delta.z);
    else if(f==4u)p=delta.xy;else p=vec2(-delta.x,delta.y);
    uint res=params[16u+params[0]*12u+0u],base=(probe*6u+f)*res*res;
    vec2 uv=(vec2(p.x,-p.y)/z*.5+.5)*float(res);
    I2 nearest=clamp(I2(floor(uv)),I2(0,0),I2(int(res)-1,int(res)-1));
    float depth=F(scene[base+uint(nearest.y)*res+uint(nearest.x)]);
    if(params[16u+params[0]*12u+3u]!=0u){
        I2 start=I2(floor(uv-.5));
        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
            I2 t=clamp(start+I2(x,y),I2(0,0),I2(int(res)-1,int(res)-1));
            depth=min(depth,F(scene[base+uint(t.y)*res+uint(t.x)]));
        }
    }
    // Zero means invalid ray; fail closed. Finite-range misses store max depth.
    return depth>0.0&&z<=depth+F(params[16u+params[0]*12u+2u]);
}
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
            uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
            if(params[p+3u]!=0u&&!cacheVisible(probe,rayOrigin-(origin+spacing*V3(corner)),bias)){++blocked;continue;}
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
    // Only reflected+emissive indirect energy. Environment is separate
    // to avoid counting existing sky lighting twice. Lambert diffuse
    // reference, no specular or Fresnel term.
    V3 diffuse=(r+e)*read3(p+8u)*((1.0-metal)/3.14159265358979323846);
    uint q=i*24u;
    for(uint a=0u;a<3u;++a){results[q+a]=U(r[a]);results[q+4u+a]=U(e[a]);results[q+8u+a]=U(v[a]);results[q+12u+a]=U(diffuse[a]);}
    results[q+3u]=status;results[q+7u]=U(coverage);results[q+11u]=accepted;results[q+15u]=blocked;
    results[q+16u]=nt;results[q+17u]=tt;
    for(uint a=18u;a<24u;++a)results[q+a]=0u;
}
void main(){receiver(gl_GlobalInvocationID.x);}
)BH";
}
