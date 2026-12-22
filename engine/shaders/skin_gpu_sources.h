#pragma once
namespace black::skin_gpu::shaders {
// Runtime RHI shader sources; Vulkan uses the embedded SPIR-V generated from GLSL.
inline constexpr char kSkinGpuGlsl[]=R"SKIN(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Mesh {uint inputWords[];};
layout(std430,set=0,binding=1) readonly buffer Joints {uint jointWords[];};
layout(std430,set=0,binding=2) writeonly buffer Output {uint outWords[];};
uint inputWord(uint k) {return inputWords[k];}
uint jointWord(uint k) {return jointWords[k];}
void writeWord(uint k,uint v) {outWords[k]=v;}
#define asFloat uintBitsToFloat
#define asUint floatBitsToUint
bool finite3(vec3 v) {return !any(isnan(v))&&!any(isinf(v));}

vec3 input3(uint k) {return vec3(asFloat(inputWord(k)),asFloat(inputWord(k+1u)),asFloat(inputWord(k+2u)));}
vec3 joint3(uint k) {return vec3(asFloat(jointWord(k)),asFloat(jointWord(k+1u)),asFloat(jointWord(k+2u)));}
void write3(uint k,vec3 v) {writeWord(k,asUint(v.x));writeWord(k+1u,asUint(v.y));writeWord(k+2u,asUint(v.z));}
bool unitize(inout vec3 v) {
    float magnitude=max(abs(v.x),max(abs(v.y),abs(v.z)));
    if (!(magnitude>0.0)) return false;
    v/=magnitude;
    float len=length(v);
    if (!(len>0.0)) return false;
    v/=len;
    return finite3(v);
}

void main() {
    uint i=gl_GlobalInvocationID.x;

    if (i>=inputWord(0u)) return;
    uint flags=inputWord(1u);
    uint v=4u+i*18u, o=i*11u;
    vec3 a=vec3(0,0,0), b=vec3(0,0,0), c=vec3(0,0,0), t=vec3(0,0,0);
    float sum=0.0;
    for (uint k=0u;k<4u;++k) {
        float w=asFloat(inputWord(v+14u+k));
        uint j=inputWord(v+10u+k)*12u;
        sum+=w;
        a+=w*joint3(j);
        b+=w*joint3(j+3u);
        c+=w*joint3(j+6u);
        t+=w*joint3(j+9u);
    }
    writeWord(o,0u);
    if (!(sum>0.0)) return;
    a/=sum; b/=sum; c/=sum; t/=sum;
    vec3 p=input3(v);
    p=p.x*a+p.y*b+p.z*c+t;
    if (!finite3(p)) return;
    write3(o+1u,p);
    if ((flags&1u)!=0u) {
        // Divide each row by a common scale before conditioning and cofactors.
        float scale=max(max(max(abs(a.x),abs(a.y)),abs(a.z)),
                    max(max(max(abs(b.x),abs(b.y)),abs(b.z)),
                        max(max(abs(c.x),abs(c.y)),abs(c.z))));
        if (!(scale>0.0)) return;
        a/=scale; b/=scale; c/=scale;
        vec3 u=cross(b,c), vC=cross(c,a), wC=cross(a,b);
        float det=dot(a,u);
        float lengths=length(a)*length(b)*length(c);
        if (!(lengths>0.0) || !(abs(det)>1.0e-6*lengths)) return;
        float winding=det<0.0?-1.0:1.0;
        vec3 n=input3(v+3u);
        n=winding*(n.x*u+n.y*vC+n.z*wC);
        if (!finite3(n) || !unitize(n)) return;
        write3(o+4u,n);
        if ((flags&2u)!=0u) {
            vec3 tangent=input3(v+6u);
            tangent=tangent.x*a+tangent.y*b+tangent.z*c;
            tangent-=dot(tangent,n)*n;
            if (!finite3(tangent) || !unitize(tangent)) return;
            write3(o+7u,tangent);
            writeWord(o+10u,asUint(winding*asFloat(inputWord(v+9u))));
        }
    }
    writeWord(o,0x534b494eu);
}
)SKIN";
inline constexpr char kSkinGpuHlsl[]=R"SKIN(ByteAddressBuffer meshWords:register(t0);
ByteAddressBuffer jointWords:register(t1);
RWByteAddressBuffer outWords:register(u0);
uint inputWord(uint k) {return meshWords.Load(k*4u);}
uint jointWord(uint k) {return jointWords.Load(k*4u);}
void writeWord(uint k,uint v) {outWords.Store(k*4u,v);}
#define asFloat asfloat
#define asUint asuint
bool finite3(float3 v) {return all(isfinite(v));}

float3 input3(uint k) {return float3(asFloat(inputWord(k)),asFloat(inputWord(k+1u)),asFloat(inputWord(k+2u)));}
float3 joint3(uint k) {return float3(asFloat(jointWord(k)),asFloat(jointWord(k+1u)),asFloat(jointWord(k+2u)));}
void write3(uint k,float3 v) {writeWord(k,asUint(v.x));writeWord(k+1u,asUint(v.y));writeWord(k+2u,asUint(v.z));}
bool unitize(inout float3 v) {
    float magnitude=max(abs(v.x),max(abs(v.y),abs(v.z)));
    if (!(magnitude>0.0)) return false;
    v/=magnitude;
    float len=length(v);
    if (!(len>0.0)) return false;
    v/=len;
    return finite3(v);
}

[numthreads(64,1,1)]
void main(uint3 dispatchId:SV_DispatchThreadID) {
    uint i=dispatchId.x;

    if (i>=inputWord(0u)) return;
    uint flags=inputWord(1u);
    uint v=4u+i*18u, o=i*11u;
    float3 a=float3(0,0,0), b=float3(0,0,0), c=float3(0,0,0), t=float3(0,0,0);
    float sum=0.0;
    for (uint k=0u;k<4u;++k) {
        float w=asFloat(inputWord(v+14u+k));
        uint j=inputWord(v+10u+k)*12u;
        sum+=w;
        a+=w*joint3(j);
        b+=w*joint3(j+3u);
        c+=w*joint3(j+6u);
        t+=w*joint3(j+9u);
    }
    writeWord(o,0u);
    if (!(sum>0.0)) return;
    a/=sum; b/=sum; c/=sum; t/=sum;
    float3 p=input3(v);
    p=p.x*a+p.y*b+p.z*c+t;
    if (!finite3(p)) return;
    write3(o+1u,p);
    if ((flags&1u)!=0u) {
        // Divide each row by a common scale before conditioning and cofactors.
        float scale=max(max(max(abs(a.x),abs(a.y)),abs(a.z)),
                    max(max(max(abs(b.x),abs(b.y)),abs(b.z)),
                        max(max(abs(c.x),abs(c.y)),abs(c.z))));
        if (!(scale>0.0)) return;
        a/=scale; b/=scale; c/=scale;
        float3 u=cross(b,c), vC=cross(c,a), wC=cross(a,b);
        float det=dot(a,u);
        float lengths=length(a)*length(b)*length(c);
        if (!(lengths>0.0) || !(abs(det)>1.0e-6*lengths)) return;
        float winding=det<0.0?-1.0:1.0;
        float3 n=input3(v+3u);
        n=winding*(n.x*u+n.y*vC+n.z*wC);
        if (!finite3(n) || !unitize(n)) return;
        write3(o+4u,n);
        if ((flags&2u)!=0u) {
            float3 tangent=input3(v+6u);
            tangent=tangent.x*a+tangent.y*b+tangent.z*c;
            tangent-=dot(tangent,n)*n;
            if (!finite3(tangent) || !unitize(tangent)) return;
            write3(o+7u,tangent);
            writeWord(o+10u,asUint(winding*asFloat(inputWord(v+9u))));
        }
    }
    writeWord(o,0x534b494eu);
}
)SKIN";
}
