#pragma once
namespace black::horizon::shaders {
inline constexpr char kClusteredLightingComputeHlsl[] = R"BH(StructuredBuffer<uint> lights : register(t0);
StructuredBuffer<uint> samples : register(t1);
StructuredBuffer<uint> grid : register(t2);
RWStructuredBuffer<uint> results : register(u0);
#define F asfloat
#define U asuint
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint id=tid.x;
    if(id>=grid[0])return;
    uint p=id*16;
    float3 pos=float3(F(samples[p]),F(samples[p+1]),F(samples[p+2]));
    uint c=samples[p+3];
    float3 n=normalize(float3(F(samples[p+4]),F(samples[p+5]),F(samples[p+6])));
    float rough=F(samples[p+7]);
    float3 v=normalize(float3(F(samples[p+8]),F(samples[p+9]),F(samples[p+10])));
    float metal=F(samples[p+11]);
    float3 base=float3(F(samples[p+12]),F(samples[p+13]),F(samples[p+14]));
    bool clustered=grid[2]!=0u&&c<grid[3];
    uint first=0u,last=grid[1];
    if(clustered){first=grid[4+c];last=grid[5+c];}
    float3 sum=float3(0.0,0.0,0.0);
    for(uint i=first;i<last;++i){
        uint light=clustered?grid[5+grid[3]+i]:i;
        sum+=lightValue(light,pos,n,v,rough,metal,base);
    }
    results[id*4]=U(sum.x);results[id*4+1]=U(sum.y);results[id*4+2]=U(sum.z);
    results[id*4+3]=last-first;
}
)BH";
inline constexpr char kClusteredLightingComputeGlsl[] = R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=1) readonly buffer Samples {uint samples[];};
layout(std430,set=0,binding=2) readonly buffer Grid {uint grid[];};
layout(std430,set=0,binding=3) buffer Results {uint results[];};
#define F uintBitsToFloat
#define U floatBitsToUint
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
void main() {
    uint id=gl_GlobalInvocationID.x;
    if(id>=grid[0])return;
    uint p=id*16;
    vec3 pos=vec3(F(samples[p]),F(samples[p+1]),F(samples[p+2]));
    uint c=samples[p+3];
    vec3 n=normalize(vec3(F(samples[p+4]),F(samples[p+5]),F(samples[p+6])));
    float rough=F(samples[p+7]);
    vec3 v=normalize(vec3(F(samples[p+8]),F(samples[p+9]),F(samples[p+10])));
    float metal=F(samples[p+11]);
    vec3 base=vec3(F(samples[p+12]),F(samples[p+13]),F(samples[p+14]));
    bool clustered=grid[2]!=0u&&c<grid[3];
    uint first=0u,last=grid[1];
    if(clustered){first=grid[4+c];last=grid[5+c];}
    vec3 sum=vec3(0.0,0.0,0.0);
    for(uint i=first;i<last;++i){
        uint light=clustered?grid[5+grid[3]+i]:i;
        sum+=lightValue(light,pos,n,v,rough,metal,base);
    }
    results[id*4]=U(sum.x);results[id*4+1]=U(sum.y);results[id*4+2]=U(sum.z);
    results[id*4+3]=last-first;
}
)BH";
inline constexpr char kClusterAxisAssignHlsl[] = R"BH(StructuredBuffer<uint> lights : register(t0);
RWStructuredBuffer<uint> grid : register(u0);
#define F asfloat
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint id=tid.x;
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    if(id>=(nx+ny+nz)*words)return;
    uint cell=id/words,word=id%words;
    uint axis=cell<nx?0u:cell<nx+ny?1u:2u;
    uint edge=8u+cell+axis;
    float lo=F(grid[edge]),hi=F(grid[edge+1]);
    float normLo=sqrt(1.0+lo*lo),normHi=sqrt(1.0+hi*hi);
    uint mask=0u;
    for(uint b=0u;b<32u;++b){
        uint index=word*32u+b;
        if(index>=grid[1])break;
        uint i=index*16u;
        if(F(lights[i+7])<=0.0||(lights[i+4]==0u&&lights[i+5]==0u&&lights[i+6]==0u))continue;
        float z=F(lights[i+2]),r=F(lights[i+3]);
        float p=F(lights[i+axis]);
        // Float rounding guard covers edge upload and lookup at boundaries.
        // Conservative extra work is allowed, missing contributions are not.
        float pad=1.e-5*(1.0+abs(p)+abs(z)+r)*(1.0+abs(lo)+abs(hi));
        bool hit=axis==2u?(z+r+pad>=lo&&z-r-pad<=hi):
            (p-lo*z>=-r*normLo-pad&&hi*z-p>=-r*normHi-pad);
        if(hit)mask|=1u<<b;
    }
    grid[grid[7]+id]=mask;
}
)BH";
inline constexpr char kClusterAxisEvaluateHlsl[] = R"BH(StructuredBuffer<uint> lights : register(t0);
StructuredBuffer<uint> samples : register(t1);
StructuredBuffer<uint> grid : register(t2);
RWStructuredBuffer<uint> results : register(u0);
#define F asfloat
#define U asuint
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint id=tid.x;
    if(id>=grid[0])return;
    uint p=id*16;
    float3 pos=float3(F(samples[p]),F(samples[p+1]),F(samples[p+2]));
    uint c=samples[p+3];
    float3 n=normalize(float3(F(samples[p+4]),F(samples[p+5]),F(samples[p+6])));
    float rough=F(samples[p+7]);
    float3 v=normalize(float3(F(samples[p+8]),F(samples[p+9]),F(samples[p+10])));
    float metal=F(samples[p+11]);
    float3 base=float3(F(samples[p+12]),F(samples[p+13]),F(samples[p+14]));
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    float3 sum=float3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    results[id*4]=U(sum.x);results[id*4+1]=U(sum.y);results[id*4+2]=U(sum.z);
    results[id*4+3]=evaluated;
}
)BH";
inline constexpr char kClusterAxisAssignGlsl[] = R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=1) buffer Grid {uint grid[];};
#define F uintBitsToFloat
void main() {
    uint id=gl_GlobalInvocationID.x;
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    if(id>=(nx+ny+nz)*words)return;
    uint cell=id/words,word=id%words;
    uint axis=cell<nx?0u:cell<nx+ny?1u:2u;
    uint edge=8u+cell+axis;
    float lo=F(grid[edge]),hi=F(grid[edge+1]);
    float normLo=sqrt(1.0+lo*lo),normHi=sqrt(1.0+hi*hi);
    uint mask=0u;
    for(uint b=0u;b<32u;++b){
        uint index=word*32u+b;
        if(index>=grid[1])break;
        uint i=index*16u;
        if(F(lights[i+7])<=0.0||(lights[i+4]==0u&&lights[i+5]==0u&&lights[i+6]==0u))continue;
        float z=F(lights[i+2]),r=F(lights[i+3]);
        float p=F(lights[i+axis]);
        // Float rounding guard covers edge upload and lookup at boundaries.
        // Conservative extra work is allowed, missing contributions are not.
        float pad=1.e-5*(1.0+abs(p)+abs(z)+r)*(1.0+abs(lo)+abs(hi));
        bool hit=axis==2u?(z+r+pad>=lo&&z-r-pad<=hi):
            (p-lo*z>=-r*normLo-pad&&hi*z-p>=-r*normHi-pad);
        if(hit)mask|=1u<<b;
    }
    grid[grid[7]+id]=mask;
}
)BH";
inline constexpr char kClusterAxisEvaluateGlsl[] = R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=1) readonly buffer Samples {uint samples[];};
layout(std430,set=0,binding=2) readonly buffer Grid {uint grid[];};
layout(std430,set=0,binding=3) buffer Results {uint results[];};
#define F uintBitsToFloat
#define U floatBitsToUint
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
void main() {
    uint id=gl_GlobalInvocationID.x;
    if(id>=grid[0])return;
    uint p=id*16;
    vec3 pos=vec3(F(samples[p]),F(samples[p+1]),F(samples[p+2]));
    uint c=samples[p+3];
    vec3 n=normalize(vec3(F(samples[p+4]),F(samples[p+5]),F(samples[p+6])));
    float rough=F(samples[p+7]);
    vec3 v=normalize(vec3(F(samples[p+8]),F(samples[p+9]),F(samples[p+10])));
    float metal=F(samples[p+11]);
    vec3 base=vec3(F(samples[p+12]),F(samples[p+13]),F(samples[p+14]));
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    results[id*4]=U(sum.x);results[id*4+1]=U(sum.y);results[id*4+2]=U(sum.z);
    results[id*4+3]=evaluated;
}
)BH";
inline constexpr char kClusterAxisRasterPixelHlsl[] = R"BH(StructuredBuffer<uint> lights : register(t10);
StructuredBuffer<uint> grid : register(t11);
#define F asfloat
struct PixelInput {float4 position:SV_POSITION;float3 color:COLOR;};
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
float4 PSMain(PixelInput input):SV_TARGET{
    float3 pos=input.color,n=float3(0,0,-1),v=normalize(-pos);
    float rough=.55,metal=.35;float3 base=float3(.6,.4,.2);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    float3 sum=float3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return float4(sum,1.0);
}
)BH";
inline constexpr char kClusterAxisRasterPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F uintBitsToFloat
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
void main(){
    vec3 pos=fragColor,n=vec3(0,0,-1),v=normalize(-pos);
    float rough=.55,metal=.35;vec3 base=vec3(.6,.4,.2);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    outColor=vec4(sum,1.0);
}
)BH";
inline constexpr char kLocalLightPbrPixelHlsl[] = R"BH(

struct PixelInput {
    float4 position : SV_POSITION;
    float3 color : COLOR;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float3 tangent : TEXCOORD1;
    float tangentSign : TEXCOORD2;
};
Texture2D albedoTexture : register(t3);
SamplerState albedoSampler : register(s3);
Texture2D metallicRoughnessTexture : register(t4);
SamplerState metallicRoughnessSampler : register(s4);
cbuffer TexturedPbrParams : register(b5) {
    float4 baseFactorMetallic;
    float4 roughnessEnvScale;
    float4 directionIntensity;
    float4 lightRgb;
    float4 viewDirection;
    float4 emissiveFactor;
    float4 alphaPolicy;
};
cbuffer SceneLightingV1 : register(b9) {
    float4 sceneDirection;
    float4 sceneColorAndLux;
    float4 sceneAmbientRadiance;
    float4 sceneLightingParameters;
};
Texture2D normalTexture : register(t6);
SamplerState normalSampler : register(s6);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);
Texture2D emissiveTexture : register(t8);
SamplerState emissiveSampler : register(s8);

StructuredBuffer<uint> lights : register(t10);
StructuredBuffer<uint> grid : register(t11);
#define F(x) asfloat(x)
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
float3 localRadiance(float px,float py,float deviceDepth,float3 worldNormal,float rough,float metal,float3 base){
    if(grid[1]==0u)return float3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    float3 pos=float3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    float3 n=normalize(float3(dot(worldNormal,float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
    float3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    float3 sum=float3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float3 n=normalize(input.normal);
    float3 t=input.tangent-n*dot(n,input.tangent);
    t=normalize(t);
    float3 b=normalize(cross(n,t))*input.tangentSign;
    float3 sampled=normalTexture.SampleLevel(normalSampler,input.uv,0).rgb;
    float3 tangentNormal=float3(
        (sampled.r*2.0-1.0)*roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;

    float3 v=normalize(viewDirection.xyz);
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=albedoTexture.SampleLevel(albedoSampler,input.uv,0);
    float combinedAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5)
        clip(combinedAlpha-alphaPolicy.y);
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0);
    float metal=saturate(baseFactorMetallic.w*mr.b);
    float rough=max(0.045,saturate(roughnessEnvScale.x*mr.g));
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    float3 directRadiance=float3(0,0,0);
    if (nl>0.0 && nv>0.0 && sceneLightingParameters.x>0.5 && sceneColorAndLux.w>0.0) {
        float3 halfVec=normalize(l+v);
        float nh=saturate(dot(n,halfVec));
        float vh=saturate(dot(v,halfVec));
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        float3 F0=0.04*(1.0-metal)+base*metal;
        float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        float3 diffuse=(1.0-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneColorAndLux.xyz*sceneColorAndLux.w*nl;
    }
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+(emissiveFactor.xyz*emissiveTexture.SampleLevel(emissiveSampler,input.uv,0).rgb),outputAlpha);
}
)BH";
inline constexpr char kLocalLightPbrPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
void main() {
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=textureLod(normalTexture,fragUv,0.0).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*textureLod(emissiveTexture,fragUv,0.0).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kLocalLightTransformHlsl[] = R"BH(StructuredBuffer<uint> worldLights : register(t0);
StructuredBuffer<uint> grid : register(t1);
RWStructuredBuffer<uint> transformed : register(u0);
#define F asfloat
#define U asuint
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint id=tid.x;
    if(id>=grid[1])return;
    uint i=id*16u,c=grid[0];
    for(uint k=0u;k<16u;++k)transformed[i+k]=worldLights[i+k];
    // CPU identity packing uses reflected Z; recover authored RH axes.
    float3 p=float3(F(worldLights[i]),F(worldLights[i+1]),-F(worldLights[i+2]));
    precise float3 pos;
    for(uint j=0u;j<3u;++j){
        uint a=c+4u+3u*j;
        precise float x=p.x*F(grid[a])+p.y*F(grid[a+1]);
        precise float y=x+p.z*F(grid[a+2]);
        pos[j]=y+F(grid[c+15u+j]);
    }
    transformed[i]=U(pos.x);transformed[i+1]=U(pos.y);transformed[i+2]=U(pos.z);
    // Spot axis words already contain the exact CPU-normalized view axis.
}
)BH";
inline constexpr char kLocalLightTransformGlsl[] = R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer World {uint worldLights[];};
layout(std430,set=0,binding=1) readonly buffer Grid {uint grid[];};
layout(std430,set=0,binding=2) buffer View {uint transformed[];};
#define F uintBitsToFloat
#define U floatBitsToUint
void main() {
    uint id=gl_GlobalInvocationID.x;
    if(id>=grid[1])return;
    uint i=id*16u,c=grid[0];
    for(uint k=0u;k<16u;++k)transformed[i+k]=worldLights[i+k];
    // CPU identity packing uses reflected Z; recover authored RH axes.
    vec3 p=vec3(F(worldLights[i]),F(worldLights[i+1]),-F(worldLights[i+2]));
    precise vec3 pos;
    for(uint j=0u;j<3u;++j){
        uint a=c+4u+3u*j;
        precise float x=p.x*F(grid[a])+p.y*F(grid[a+1]);
        precise float y=x+p.z*F(grid[a+2]);
        pos[j]=y+F(grid[c+15u+j]);
    }
    transformed[i]=U(pos.x);transformed[i+1]=U(pos.y);transformed[i+2]=U(pos.z);
    // Spot axis words already contain the exact CPU-normalized view axis.
}
)BH";
inline constexpr char kLocalLightTexturedPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; float3 normal : NORMAL; float2 uv : TEXCOORD0; };
Texture2D albedoTexture : register(t3);
SamplerState albedoSampler : register(s3);
Texture2D metallicRoughnessTexture : register(t4);
SamplerState metallicRoughnessSampler : register(s4);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);
cbuffer TexturedPbrParams : register(b5) {
    float4 baseFactorMetallic;
    float4 roughnessEnvScale;
    float4 directionIntensity;
    float4 lightRgb;
    float4 viewDirection;
    float4 emissiveFactor;
    float4 alphaPolicy;
};
cbuffer SceneLightingV1 : register(b9) {
    float4 sceneDirection;
    float4 sceneColorAndLux;
    float4 sceneAmbientRadiance;
    float4 sceneLightingParameters;
};
StructuredBuffer<uint> lights : register(t10);
StructuredBuffer<uint> grid : register(t11);
#define F(x) asfloat(x)
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
float3 localRadiance(float px,float py,float deviceDepth,float3 worldNormal,float rough,float metal,float3 base){
    if(grid[1]==0u)return float3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    float3 pos=float3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    float3 n=normalize(float3(dot(worldNormal,float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
    float3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    float3 sum=float3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float3 n=normalize(input.normal);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;
    float3 v=normalize(viewDirection.xyz);
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=albedoTexture.SampleLevel(albedoSampler,input.uv,0);
    float coverageAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5 &&
        coverageAlpha<alphaPolicy.y) discard;
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0);
    float metal=saturate(baseFactorMetallic.w*mr.b);
    float rough=max(0.045,saturate(roughnessEnvScale.x*mr.g));
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    float3 directRadiance=float3(0,0,0);
    if (nl>0.0 && nv>0.0 && sceneLightingParameters.x>0.5 && sceneColorAndLux.w>0.0) {
        float3 halfVec=normalize(l+v);
        float nh=saturate(dot(n,halfVec));
        float vh=saturate(dot(v,halfVec));
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        float3 F0=0.04*(1.0-metal)+base*metal;
        float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        float3 diffuse=(1.0-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneColorAndLux.xyz*sceneColorAndLux.w*nl;
    }
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+emissiveFactor.xyz,outputAlpha);
}
)BH";
inline constexpr char kLocalLightTexturedPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
void main() {
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kLocalLightNormalPixelHlsl[] = R"BH(
struct PixelInput {
    float4 position : SV_POSITION;
    float3 color : COLOR;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float3 tangent : TEXCOORD1;
    float tangentSign : TEXCOORD2;
};
Texture2D albedoTexture : register(t3);
SamplerState albedoSampler : register(s3);
Texture2D metallicRoughnessTexture : register(t4);
SamplerState metallicRoughnessSampler : register(s4);
cbuffer TexturedPbrParams : register(b5) {
    float4 baseFactorMetallic;
    float4 roughnessEnvScale;
    float4 directionIntensity;
    float4 lightRgb;
    float4 viewDirection;
    float4 emissiveFactor;
    float4 alphaPolicy;
};
cbuffer SceneLightingV1 : register(b9) {
    float4 sceneDirection;
    float4 sceneColorAndLux;
    float4 sceneAmbientRadiance;
    float4 sceneLightingParameters;
};
Texture2D normalTexture : register(t6);
SamplerState normalSampler : register(s6);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);

StructuredBuffer<uint> lights : register(t10);
StructuredBuffer<uint> grid : register(t11);
#define F(x) asfloat(x)
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
float3 localRadiance(float px,float py,float deviceDepth,float3 worldNormal,float rough,float metal,float3 base){
    if(grid[1]==0u)return float3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    float3 pos=float3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    float3 n=normalize(float3(dot(worldNormal,float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
    float3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    float3 sum=float3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float3 n=normalize(input.normal);
    float3 t=input.tangent-n*dot(n,input.tangent);
    t=normalize(t);
    float3 b=normalize(cross(n,t))*input.tangentSign;
    float3 sampled=normalTexture.SampleLevel(normalSampler,input.uv,0).rgb;
    float3 tangentNormal=float3(
        (sampled.r*2.0-1.0)*roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;

    float3 v=normalize(viewDirection.xyz);
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=albedoTexture.SampleLevel(albedoSampler,input.uv,0);
    float combinedAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5)
        clip(combinedAlpha-alphaPolicy.y);
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0);
    float metal=saturate(baseFactorMetallic.w*mr.b);
    float rough=max(0.045,saturate(roughnessEnvScale.x*mr.g));
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    float3 directRadiance=float3(0,0,0);
    if (nl>0.0 && nv>0.0 && sceneLightingParameters.x>0.5 && sceneColorAndLux.w>0.0) {
        float3 halfVec=normalize(l+v);
        float nh=saturate(dot(n,halfVec));
        float vh=saturate(dot(v,halfVec));
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        float3 F0=0.04*(1.0-metal)+base*metal;
        float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        float3 diffuse=(1.0-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneColorAndLux.xyz*sceneColorAndLux.w*nl;
    }
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+emissiveFactor.xyz,outputAlpha);
}
)BH";
inline constexpr char kLocalLightNormalPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
void main() {
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=textureLod(normalTexture,fragUv,0.0).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kLocalLightEmissivePixelHlsl[] = R"BH(

struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; float3 normal : NORMAL; float2 uv : TEXCOORD0; };
Texture2D albedoTexture : register(t3);
SamplerState albedoSampler : register(s3);
Texture2D metallicRoughnessTexture : register(t4);
SamplerState metallicRoughnessSampler : register(s4);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);
Texture2D emissiveTexture : register(t8);
SamplerState emissiveSampler : register(s8);
cbuffer TexturedPbrParams : register(b5) {
    float4 baseFactorMetallic;
    float4 roughnessEnvScale;
    float4 directionIntensity;
    float4 lightRgb;
    float4 viewDirection;
    float4 emissiveFactor;
    float4 alphaPolicy;
};
cbuffer SceneLightingV1 : register(b9) {
    float4 sceneDirection;
    float4 sceneColorAndLux;
    float4 sceneAmbientRadiance;
    float4 sceneLightingParameters;
};
StructuredBuffer<uint> lights : register(t10);
StructuredBuffer<uint> grid : register(t11);
#define F(x) asfloat(x)
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
float3 localRadiance(float px,float py,float deviceDepth,float3 worldNormal,float rough,float metal,float3 base){
    if(grid[1]==0u)return float3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    float3 pos=float3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    float3 n=normalize(float3(dot(worldNormal,float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
    float3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    float3 sum=float3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float3 n=normalize(input.normal);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;
    float3 v=normalize(viewDirection.xyz);
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=albedoTexture.SampleLevel(albedoSampler,input.uv,0);
    float coverageAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5 &&
        coverageAlpha<alphaPolicy.y) discard;
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0);
    float metal=saturate(baseFactorMetallic.w*mr.b);
    float rough=max(0.045,saturate(roughnessEnvScale.x*mr.g));
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    float3 directRadiance=float3(0,0,0);
    if (nl>0.0 && nv>0.0 && sceneLightingParameters.x>0.5 && sceneColorAndLux.w>0.0) {
        float3 halfVec=normalize(l+v);
        float nh=saturate(dot(n,halfVec));
        float vh=saturate(dot(v,halfVec));
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        float3 F0=0.04*(1.0-metal)+base*metal;
        float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        float3 diffuse=(1.0-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneColorAndLux.xyz*sceneColorAndLux.w*nl;
    }
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+(emissiveFactor.xyz*emissiveTexture.SampleLevel(emissiveSampler,input.uv,0).rgb),outputAlpha);
}
)BH";
inline constexpr char kLocalLightEmissivePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
void main() {
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*textureLod(emissiveTexture,fragUv,0.0).rgb),
        outputAlpha);
}
)BH";
}
