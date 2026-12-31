#pragma once
namespace black::skin_scene_gpu::shaders {
inline constexpr char kSkinSceneGlsl[]=R"SCENE(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Mesh {uint inputWords[];};
layout(std430,set=0,binding=1) readonly buffer Joints {uint jointWords[];};
layout(std430,set=0,binding=2) writeonly buffer Vertices {uint vertexWords[];};
layout(std430,set=0,binding=3) writeonly buffer Normals {uint normalWords[];};
layout(std430,set=0,binding=4) writeonly buffer Tangents {uint tangentWords[];};
uint inputWord(uint k){return inputWords[k];}
uint jointWord(uint k){return jointWords[k];}
void writeVertex(uint k,uint v){vertexWords[k]=v;}
void writeNormal(uint k,uint v){normalWords[k]=v;}
void writeTangent(uint k,uint v){tangentWords[k]=v;}
#define F uintBitsToFloat
#define U floatBitsToUint
bool finite3(vec3 v){return !any(isnan(v))&&!any(isinf(v));}

vec3 input3(uint k){return vec3(F(inputWord(k)),F(inputWord(k+1u)),F(inputWord(k+2u)));}
vec3 joint3(uint k){return vec3(F(jointWord(k)),F(jointWord(k+1u)),F(jointWord(k+2u)));}
vec4 joint4(uint k) {return vec4(F(jointWord(k)),F(jointWord(k+1u)),F(jointWord(k+2u)),F(jointWord(k+3u)));}
vec4 qmul(vec4 a,vec4 b) {return vec4(a.w*b.xyz+b.w*a.xyz+cross(a.xyz,b.xyz),a.w*b.w-dot(a.xyz,b.xyz));}
vec3 qrotate(vec4 q,vec3 p) {vec3 t=2.0*cross(q.xyz,p);return p+q.w*t+cross(q.xyz,t);}

void vertex3(uint k,vec3 v){writeVertex(k,U(v.x));writeVertex(k+1u,U(v.y));writeVertex(k+2u,U(v.z));}
void normal3(uint k,vec3 v){writeNormal(k,U(v.x));writeNormal(k+1u,U(v.y));writeNormal(k+2u,U(v.z));}
void tangent3(uint k,vec3 v){writeTangent(k,U(v.x));writeTangent(k+1u,U(v.y));writeTangent(k+2u,U(v.z));}
bool unitize(inout vec3 v) {
    float magnitude=max(abs(v.x),max(abs(v.y),abs(v.z)));
    if(!(magnitude>0.0))return false;
    v/=magnitude;
    float len=length(v);
    if(!(len>0.0))return false;
    v/=len;return finite3(v);
}
void main() {
    uint i=gl_GlobalInvocationID.x;
    uint count=inputWord(0u);
    if(i>=count)return;
    uint flags=inputWord(1u),joints=inputWord(2u),targets=inputWord(3u);
    uint v=4u+i*29u,o=i*6u,nout=i*3u,tout=i*4u,status=count*6u+i;
    vec3 p=input3(v),localN=input3(v+3u),localT=input3(v+6u);
    writeVertex(status,0u);
    // Initialize every present output even for invalid GPU-side pose. No stale
    // vertex data can be consumed; magenta marks an invalid bind fallback.
    vertex3(o,p);vertex3(o+3u,vec3(1,0,1));
    normal3(nout,localN);
    if((flags&2u)!=0u) {
        tangent3(tout,localT);
        writeTangent(tout+3u,inputWord(v+9u));
    }
    for(uint target=0u;target<targets;++target) {
        uint d=4u+count*29u+(target*count+i)*9u;
        float w=F(jointWord(joints*12u+target));
        p+=w*input3(d);localN+=w*input3(d+3u);localT+=w*input3(d+6u);
    }
    if(targets!=0u) {
        if(!finite3(localN)||!unitize(localN))return;
        if((flags&2u)!=0u) {
            localT-=dot(localT,localN)*localN;
            if(!finite3(localT)||!unitize(localT))return;
        }
    }
    vec3 a=vec3(0,0,0),b=a,c=a,t=a;
    vec3 na=vec3(0,0,0),nb=na,nc=na;
    float sum=0.0;
    if((flags&16u)!=0u) {
        uint pivotId=0u;float maxWeight=-1.0;
        uint signStride=(joints+31u)/32u,signBase=joints*12u+targets+6u;
        for(uint k=0u;k<8u;++k){
            uint setBase=k<4u?v+10u:v+18u;
            uint slot=k%4u;
            float w=F(inputWord(setBase+4u+slot));
            uint j=inputWord(setBase+slot)*12u;
            if(w>maxWeight){maxWeight=w;pivotId=j/12u;}
        }
        vec4 realQ=vec4(0,0,0,0),dualQ=realQ;
        for(uint k=0u;k<8u;++k){
            uint setBase=k<4u?v+10u:v+18u;
            uint slot=k%4u;
            float w=F(inputWord(setBase+4u+slot));
            uint j=inputWord(setBase+slot)*12u;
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
    for(uint k=0u;k<8u;++k) {
        uint setBase=k<4u?v+10u:v+18u;
        uint slot=k%4u;
        float w=F(inputWord(setBase+4u+slot));
        uint j=inputWord(setBase+slot)*12u;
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
        sum+=w;a+=w*joint3(j);b+=w*joint3(j+3u);
        c+=w*joint3(j+6u);t+=w*joint3(j+9u);
    }
    if(!(sum>0.0))return;
    a/=sum;b/=sum;c/=sum;t/=sum;
    }
    p=p.x*a+p.y*b+p.z*c+t;
    if(!finite3(p))return;
    uint boundsStart=joints*12u+targets;
    vec3 lo=joint3(boundsStart),hi=joint3(boundsStart+3u);
    if(p.x<lo.x||p.y<lo.y||p.z<lo.z||p.x>hi.x||p.y>hi.y||p.z>hi.z)return;
    float scale=max(max(max(abs(a.x),abs(a.y)),abs(a.z)),
                max(max(max(abs(b.x),abs(b.y)),abs(b.z)),
                    max(max(abs(c.x),abs(c.y)),abs(c.z))));
    if(!(scale>0.0))return;
    a/=scale;b/=scale;c/=scale;
    vec3 u=cross(b,c),vc=cross(c,a),wc=cross(a,b);
    float det=dot(a,u),lengths=length(a)*length(b)*length(c);
    if(!(lengths>0.0)||!(abs(det)>1.0e-6*lengths))return;
    float winding=det<0.0?-1.0:1.0;
    vec3 n=winding*(localN.x*u+localN.y*vc+localN.z*wc);
    if((flags&8u)!=0u)n=localN.x*na+localN.y*nb+localN.z*nc;
    if(!finite3(n)||!unitize(n))return;
    vec3 tangent=localT;
    if((flags&2u)!=0u) {
        tangent=tangent.x*a+tangent.y*b+tangent.z*c;
        tangent-=dot(tangent,n)*n;
        if(!finite3(tangent)||!unitize(tangent))return;
    }
    vertex3(o,p);vertex3(o+3u,input3(v+26u));
    normal3(nout,n);
    if((flags&2u)!=0u) {
        tangent3(tout,tangent);
        writeTangent(tout+3u,U(winding*F(inputWord(v+9u))));
    }
    writeVertex(status,0x534b494eu);
}
)SCENE";
inline constexpr char kSkinSceneHlsl[]=R"SCENE(ByteAddressBuffer meshWords:register(t0);
ByteAddressBuffer jointWords:register(t1);
RWByteAddressBuffer vertexWords:register(u0);
RWByteAddressBuffer normalWords:register(u1);
RWByteAddressBuffer tangentWords:register(u2);
uint inputWord(uint k){return meshWords.Load(k*4u);}
uint jointWord(uint k){return jointWords.Load(k*4u);}
void writeVertex(uint k,uint v){vertexWords.Store(k*4u,v);}
void writeNormal(uint k,uint v){normalWords.Store(k*4u,v);}
void writeTangent(uint k,uint v){tangentWords.Store(k*4u,v);}
#define F asfloat
#define U asuint
bool finite3(float3 v){return all(isfinite(v));}

float3 input3(uint k){return float3(F(inputWord(k)),F(inputWord(k+1u)),F(inputWord(k+2u)));}
float3 joint3(uint k){return float3(F(jointWord(k)),F(jointWord(k+1u)),F(jointWord(k+2u)));}
float4 joint4(uint k) {return float4(F(jointWord(k)),F(jointWord(k+1u)),F(jointWord(k+2u)),F(jointWord(k+3u)));}
float4 qmul(float4 a,float4 b) {return float4(a.w*b.xyz+b.w*a.xyz+cross(a.xyz,b.xyz),a.w*b.w-dot(a.xyz,b.xyz));}
float3 qrotate(float4 q,float3 p) {float3 t=2.0*cross(q.xyz,p);return p+q.w*t+cross(q.xyz,t);}

void vertex3(uint k,float3 v){writeVertex(k,U(v.x));writeVertex(k+1u,U(v.y));writeVertex(k+2u,U(v.z));}
void normal3(uint k,float3 v){writeNormal(k,U(v.x));writeNormal(k+1u,U(v.y));writeNormal(k+2u,U(v.z));}
void tangent3(uint k,float3 v){writeTangent(k,U(v.x));writeTangent(k+1u,U(v.y));writeTangent(k+2u,U(v.z));}
bool unitize(inout float3 v) {
    float magnitude=max(abs(v.x),max(abs(v.y),abs(v.z)));
    if(!(magnitude>0.0))return false;
    v/=magnitude;
    float len=length(v);
    if(!(len>0.0))return false;
    v/=len;return finite3(v);
}
[numthreads(64,1,1)]
void main(uint3 dispatchId:SV_DispatchThreadID) {
    uint i=dispatchId.x;
    uint count=inputWord(0u);
    if(i>=count)return;
    uint flags=inputWord(1u),joints=inputWord(2u),targets=inputWord(3u);
    uint v=4u+i*29u,o=i*6u,nout=i*3u,tout=i*4u,status=count*6u+i;
    float3 p=input3(v),localN=input3(v+3u),localT=input3(v+6u);
    writeVertex(status,0u);
    // Initialize every present output even for invalid GPU-side pose. No stale
    // vertex data can be consumed; magenta marks an invalid bind fallback.
    vertex3(o,p);vertex3(o+3u,float3(1,0,1));
    normal3(nout,localN);
    if((flags&2u)!=0u) {
        tangent3(tout,localT);
        writeTangent(tout+3u,inputWord(v+9u));
    }
    for(uint target=0u;target<targets;++target) {
        uint d=4u+count*29u+(target*count+i)*9u;
        float w=F(jointWord(joints*12u+target));
        p+=w*input3(d);localN+=w*input3(d+3u);localT+=w*input3(d+6u);
    }
    if(targets!=0u) {
        if(!finite3(localN)||!unitize(localN))return;
        if((flags&2u)!=0u) {
            localT-=dot(localT,localN)*localN;
            if(!finite3(localT)||!unitize(localT))return;
        }
    }
    float3 a=float3(0,0,0),b=a,c=a,t=a;
    float3 na=float3(0,0,0),nb=na,nc=na;
    float sum=0.0;
    if((flags&16u)!=0u) {
        uint pivotId=0u;float maxWeight=-1.0;
        uint signStride=(joints+31u)/32u,signBase=joints*12u+targets+6u;
        for(uint k=0u;k<8u;++k){
            uint setBase=k<4u?v+10u:v+18u;
            uint slot=k%4u;
            float w=F(inputWord(setBase+4u+slot));
            uint j=inputWord(setBase+slot)*12u;
            if(w>maxWeight){maxWeight=w;pivotId=j/12u;}
        }
        float4 realQ=float4(0,0,0,0),dualQ=realQ;
        for(uint k=0u;k<8u;++k){
            uint setBase=k<4u?v+10u:v+18u;
            uint slot=k%4u;
            float w=F(inputWord(setBase+4u+slot));
            uint j=inputWord(setBase+slot)*12u;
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
    for(uint k=0u;k<8u;++k) {
        uint setBase=k<4u?v+10u:v+18u;
        uint slot=k%4u;
        float w=F(inputWord(setBase+4u+slot));
        uint j=inputWord(setBase+slot)*12u;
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
        sum+=w;a+=w*joint3(j);b+=w*joint3(j+3u);
        c+=w*joint3(j+6u);t+=w*joint3(j+9u);
    }
    if(!(sum>0.0))return;
    a/=sum;b/=sum;c/=sum;t/=sum;
    }
    p=p.x*a+p.y*b+p.z*c+t;
    if(!finite3(p))return;
    uint boundsStart=joints*12u+targets;
    float3 lo=joint3(boundsStart),hi=joint3(boundsStart+3u);
    if(p.x<lo.x||p.y<lo.y||p.z<lo.z||p.x>hi.x||p.y>hi.y||p.z>hi.z)return;
    float scale=max(max(max(abs(a.x),abs(a.y)),abs(a.z)),
                max(max(max(abs(b.x),abs(b.y)),abs(b.z)),
                    max(max(abs(c.x),abs(c.y)),abs(c.z))));
    if(!(scale>0.0))return;
    a/=scale;b/=scale;c/=scale;
    float3 u=cross(b,c),vc=cross(c,a),wc=cross(a,b);
    float det=dot(a,u),lengths=length(a)*length(b)*length(c);
    if(!(lengths>0.0)||!(abs(det)>1.0e-6*lengths))return;
    float winding=det<0.0?-1.0:1.0;
    float3 n=winding*(localN.x*u+localN.y*vc+localN.z*wc);
    if((flags&8u)!=0u)n=localN.x*na+localN.y*nb+localN.z*nc;
    if(!finite3(n)||!unitize(n))return;
    float3 tangent=localT;
    if((flags&2u)!=0u) {
        tangent=tangent.x*a+tangent.y*b+tangent.z*c;
        tangent-=dot(tangent,n)*n;
        if(!finite3(tangent)||!unitize(tangent))return;
    }
    vertex3(o,p);vertex3(o+3u,input3(v+26u));
    normal3(nout,n);
    if((flags&2u)!=0u) {
        tangent3(tout,tangent);
        writeTangent(tout+3u,U(winding*F(inputWord(v+9u))));
    }
    writeVertex(status,0x534b494eu);
}
)SCENE";
}
