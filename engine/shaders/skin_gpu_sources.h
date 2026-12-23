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
vec4 joint4(uint k) {return vec4(asFloat(jointWord(k)),asFloat(jointWord(k+1u)),asFloat(jointWord(k+2u)),asFloat(jointWord(k+3u)));}
vec4 qmul(vec4 a,vec4 b) {return vec4(a.w*b.xyz+b.w*a.xyz+cross(a.xyz,b.xyz),a.w*b.w-dot(a.xyz,b.xyz));}
vec3 qrotate(vec4 q,vec3 p) {vec3 t=2.0*cross(q.xyz,p);return p+q.w*t+cross(q.xyz,t);}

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
    // Diagnostic output is status + P/N/T. Resident output is the
    // native MeshVertex ABI (P/color), followed by one status word per vertex.
    bool resident=(inputWord(2u)&1u)!=0u;
    bool extended=(flags&4u)!=0u;
    uint stride=extended?26u:18u;
    uint v=4u+i*stride, o=i*(resident?6u:11u);
    uint status=resident?inputWord(0u)*6u+i:o;
    float shade=0.82;
    writeWord(status,0u);
    if(resident) {
        write3(o,input3(v));
        write3(o+3u,vec3(1.0,0.0,1.0)); // explicit invalid pose marker
    }
    vec3 a=vec3(0,0,0), b=vec3(0,0,0), c=vec3(0,0,0), t=vec3(0,0,0);
    vec3 na=vec3(0,0,0),nb=na,nc=na;
    float sum=0.0;
    if((flags&16u)!=0u) {
        uint pivotId=0u;float maxWeight=-1.0;
        uint jointCount=inputWord(2u)>>1u,signStride=(jointCount+31u)/32u,signBase=jointCount*12u+inputWord(3u);
        for(uint k=0u;k<(extended?8u:4u);++k){
            uint lane=k<4u?k:k-4u;
            uint jointBase=k<4u?10u:18u;
            uint weightBase=k<4u?14u:22u;
            float w=asFloat(inputWord(v+weightBase+lane));
            uint j=inputWord(v+jointBase+lane)*12u;
            if(w>maxWeight){maxWeight=w;pivotId=j/12u;}
        }
        vec4 realQ=vec4(0,0,0,0),dualQ=realQ;
        for(uint k=0u;k<(extended?8u:4u);++k){
            uint lane=k<4u?k:k-4u;
            uint jointBase=k<4u?10u:18u;
            uint weightBase=k<4u?14u:22u;
            float w=asFloat(inputWord(v+weightBase+lane));
            uint j=inputWord(v+jointBase+lane)*12u;
            vec4 q=joint4(j);
            uint jid=j/12u;uint mask=jointWord(signBase+pivotId*signStride+jid/32u);
            if((mask&(1u<<(jid%32u)))!=0u)w=-w;
            realQ+=q*w;dualQ+=joint4(j+4u)*w;
        }
        float len=length(realQ);if(!(len>1.0e-8))return;
        realQ/=len;dualQ/=len;
        a=qrotate(realQ,vec3(1,0,0));b=qrotate(realQ,vec3(0,1,0));c=qrotate(realQ,vec3(0,0,1));
        t=2.0*qmul(dualQ,vec4(-realQ.xyz,realQ.w)).xyz;sum=1.0;
    } else {
    for (uint k=0u;k<(extended?8u:4u);++k) {
        uint lane=k<4u?k:k-4u;
        uint jointBase=k<4u?10u:18u;
        uint weightBase=k<4u?14u:22u;
        float w=asFloat(inputWord(v+weightBase+lane));
        uint j=inputWord(v+jointBase+lane)*12u;
        if((flags&8u)!=0u && w>0.0) {
            vec3 x=joint3(j),y=joint3(j+3u),z=joint3(j+6u);
            float scaleJ=max(max(max(abs(x.x),abs(x.y)),abs(x.z)),max(max(max(abs(y.x),abs(y.y)),abs(y.z)),max(max(abs(z.x),abs(z.y)),abs(z.z))));
            if(!(scaleJ>0.0))return;
            x/=scaleJ;y/=scaleJ;z/=scaleJ;
            vec3 cx=cross(y,z),cy=cross(z,x),cz=cross(x,y);
            float dj=dot(x,cx),lj=length(x)*length(y)*length(z);
            if(!(lj>0.0)||!(abs(dj)>1.0e-6*lj))return;
            float factor=(w/dj)/scaleJ;
            na+=factor*cx;nb+=factor*cy;nc+=factor*cz;
        }
        sum+=w;
        a+=w*joint3(j);
        b+=w*joint3(j+3u);
        c+=w*joint3(j+6u);
        t+=w*joint3(j+9u);
    }
    if (!(sum>0.0)) return;
    a/=sum; b/=sum; c/=sum; t/=sum;
    }
    vec3 p=input3(v), localN=input3(v+3u), localT=input3(v+6u);
    // Additive bind-space morphs before LBS. Weights live after matrices in
    // palette storage, while target deltas never leave immutable bind storage.
    uint targets=inputWord(3u);
    uint weightStart=(inputWord(2u)>>1u)*12u;
    for(uint target=0u;target<targets;++target) {
        uint d=4u+inputWord(0u)*stride+(target*inputWord(0u)+i)*9u;
        float w=asFloat(jointWord(weightStart+target));
        p+=w*input3(d);
        localN+=w*input3(d+3u);
        localT+=w*input3(d+6u);
    }
    if(targets!=0u) {
        if((flags&1u)!=0u&&(!finite3(localN)||!unitize(localN)))return;
        if((flags&2u)!=0u) {
            localT-=dot(localT,localN)*localN;
            if(!finite3(localT)||!unitize(localT))return;
        }
    }
    p=p.x*a+p.y*b+p.z*c+t;
    if (!finite3(p)) return;
    if(!resident) write3(o+1u,p);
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
        vec3 n=localN;
        n=winding*(n.x*u+n.y*vC+n.z*wC);
        if((flags&8u)!=0u)n=localN.x*na+localN.y*nb+localN.z*nc;
        if (!finite3(n) || !unitize(n)) return;
        if(resident) shade=0.45+0.55*abs(dot(n,vec3(0.3,0.85,0.43)));
        else write3(o+4u,n);
        if ((flags&2u)!=0u) {
            vec3 tangent=localT;
            tangent=tangent.x*a+tangent.y*b+tangent.z*c;
            tangent-=dot(tangent,n)*n;
            if (!finite3(tangent) || !unitize(tangent)) return;
            if(!resident) {
                write3(o+7u,tangent);
                writeWord(o+10u,asUint(winding*asFloat(inputWord(v+9u))));
            }
        }
    }
    if(resident) {
        write3(o,p);
        write3(o+3u,shade*vec3(0.48,0.78,0.91));
    }
    writeWord(status,0x534b494eu);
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
float4 joint4(uint k) {return float4(asFloat(jointWord(k)),asFloat(jointWord(k+1u)),asFloat(jointWord(k+2u)),asFloat(jointWord(k+3u)));}
float4 qmul(float4 a,float4 b) {return float4(a.w*b.xyz+b.w*a.xyz+cross(a.xyz,b.xyz),a.w*b.w-dot(a.xyz,b.xyz));}
float3 qrotate(float4 q,float3 p) {float3 t=2.0*cross(q.xyz,p);return p+q.w*t+cross(q.xyz,t);}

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
    // Diagnostic output is status + P/N/T. Resident output is the
    // native MeshVertex ABI (P/color), followed by one status word per vertex.
    bool resident=(inputWord(2u)&1u)!=0u;
    bool extended=(flags&4u)!=0u;
    uint stride=extended?26u:18u;
    uint v=4u+i*stride, o=i*(resident?6u:11u);
    uint status=resident?inputWord(0u)*6u+i:o;
    float shade=0.82;
    writeWord(status,0u);
    if(resident) {
        write3(o,input3(v));
        write3(o+3u,float3(1.0,0.0,1.0)); // explicit invalid pose marker
    }
    float3 a=float3(0,0,0), b=float3(0,0,0), c=float3(0,0,0), t=float3(0,0,0);
    float3 na=float3(0,0,0),nb=na,nc=na;
    float sum=0.0;
    if((flags&16u)!=0u) {
        uint pivotId=0u;float maxWeight=-1.0;
        uint jointCount=inputWord(2u)>>1u,signStride=(jointCount+31u)/32u,signBase=jointCount*12u+inputWord(3u);
        for(uint k=0u;k<(extended?8u:4u);++k){
            uint lane=k<4u?k:k-4u;
            uint jointBase=k<4u?10u:18u;
            uint weightBase=k<4u?14u:22u;
            float w=asFloat(inputWord(v+weightBase+lane));
            uint j=inputWord(v+jointBase+lane)*12u;
            if(w>maxWeight){maxWeight=w;pivotId=j/12u;}
        }
        float4 realQ=float4(0,0,0,0),dualQ=realQ;
        for(uint k=0u;k<(extended?8u:4u);++k){
            uint lane=k<4u?k:k-4u;
            uint jointBase=k<4u?10u:18u;
            uint weightBase=k<4u?14u:22u;
            float w=asFloat(inputWord(v+weightBase+lane));
            uint j=inputWord(v+jointBase+lane)*12u;
            float4 q=joint4(j);
            uint jid=j/12u;uint mask=jointWord(signBase+pivotId*signStride+jid/32u);
            if((mask&(1u<<(jid%32u)))!=0u)w=-w;
            realQ+=q*w;dualQ+=joint4(j+4u)*w;
        }
        float len=length(realQ);if(!(len>1.0e-8))return;
        realQ/=len;dualQ/=len;
        a=qrotate(realQ,float3(1,0,0));b=qrotate(realQ,float3(0,1,0));c=qrotate(realQ,float3(0,0,1));
        t=2.0*qmul(dualQ,float4(-realQ.xyz,realQ.w)).xyz;sum=1.0;
    } else {
    for (uint k=0u;k<(extended?8u:4u);++k) {
        uint lane=k<4u?k:k-4u;
        uint jointBase=k<4u?10u:18u;
        uint weightBase=k<4u?14u:22u;
        float w=asFloat(inputWord(v+weightBase+lane));
        uint j=inputWord(v+jointBase+lane)*12u;
        if((flags&8u)!=0u && w>0.0) {
            float3 x=joint3(j),y=joint3(j+3u),z=joint3(j+6u);
            float scaleJ=max(max(max(abs(x.x),abs(x.y)),abs(x.z)),max(max(max(abs(y.x),abs(y.y)),abs(y.z)),max(max(abs(z.x),abs(z.y)),abs(z.z))));
            if(!(scaleJ>0.0))return;
            x/=scaleJ;y/=scaleJ;z/=scaleJ;
            float3 cx=cross(y,z),cy=cross(z,x),cz=cross(x,y);
            float dj=dot(x,cx),lj=length(x)*length(y)*length(z);
            if(!(lj>0.0)||!(abs(dj)>1.0e-6*lj))return;
            float factor=(w/dj)/scaleJ;
            na+=factor*cx;nb+=factor*cy;nc+=factor*cz;
        }
        sum+=w;
        a+=w*joint3(j);
        b+=w*joint3(j+3u);
        c+=w*joint3(j+6u);
        t+=w*joint3(j+9u);
    }
    if (!(sum>0.0)) return;
    a/=sum; b/=sum; c/=sum; t/=sum;
    }
    float3 p=input3(v), localN=input3(v+3u), localT=input3(v+6u);
    uint targets=inputWord(3u);
    uint weightStart=(inputWord(2u)>>1u)*12u;
    for(uint target=0u;target<targets;++target) {
        uint d=4u+inputWord(0u)*stride+(target*inputWord(0u)+i)*9u;
        float w=asFloat(jointWord(weightStart+target));
        p+=w*input3(d);
        localN+=w*input3(d+3u);
        localT+=w*input3(d+6u);
    }
    if(targets!=0u) {
        if((flags&1u)!=0u&&(!finite3(localN)||!unitize(localN)))return;
        if((flags&2u)!=0u) {
            localT-=dot(localT,localN)*localN;
            if(!finite3(localT)||!unitize(localT))return;
        }
    }
    p=p.x*a+p.y*b+p.z*c+t;
    if (!finite3(p)) return;
    if(!resident) write3(o+1u,p);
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
        float3 n=localN;
        n=winding*(n.x*u+n.y*vC+n.z*wC);
        if((flags&8u)!=0u)n=localN.x*na+localN.y*nb+localN.z*nc;
        if (!finite3(n) || !unitize(n)) return;
        if(resident) shade=0.45+0.55*abs(dot(n,float3(0.3,0.85,0.43)));
        else write3(o+4u,n);
        if ((flags&2u)!=0u) {
            float3 tangent=localT;
            tangent=tangent.x*a+tangent.y*b+tangent.z*c;
            tangent-=dot(tangent,n)*n;
            if (!finite3(tangent) || !unitize(tangent)) return;
            if(!resident) {
                write3(o+7u,tangent);
                writeWord(o+10u,asUint(winding*asFloat(inputWord(v+9u))));
            }
        }
    }
    if(resident) {
        write3(o,p);
        write3(o+3u,shade*float3(0.48,0.78,0.91));
    }
    writeWord(status,0x534b494eu);
}
)SKIN";
}
