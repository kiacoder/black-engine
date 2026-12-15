#pragma once
namespace black::horizon::shaders {
inline constexpr char kBvgQueueReplayGlsl[]=R"BH(#version 450
layout(local_size_x=32) in;
layout(std430,binding=0) readonly buffer Field{uint giField[];};
layout(std430,binding=1) readonly buffer Receivers{vec4 receivers[];};
layout(std430,binding=2) readonly buffer Queue{uint ids[];};
layout(std430,binding=3) writeonly buffer Result{uvec4 results[];};
#define F(x) uintBitsToFloat(x)
vec3 giLoad3(uint p){return vec3(F(giField[16u+p]),F(giField[16u+p+1u]),F(giField[16u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 inv,bvec3 parallel,float mn,float mx){
    if(any(bvec3(parallel.x&&(o.x<lo.x||o.x>hi.x),parallel.y&&(o.y<lo.y||o.y>hi.y),parallel.z&&(o.z<lo.z||o.z>hi.z))))return false;
    vec3 a=(lo-o)*inv,b=(hi-o)*inv;
    vec3 lower=mix(min(a,b),vec3(-3.402823e38),parallel),upper=mix(max(a,b),vec3(3.402823e38),parallel);
    float t0=max(mn,max(lower.x,max(lower.y,lower.z))),t1=min(mx,min(upper.x,min(upper.y,upper.z)));
    return t0<=t1;
}
bool giTriHit(uint p,vec3 o,vec3 d,float mn,float mx,out float t){
    vec3 a=giLoad3(p),e1=giLoad3(p+4u)-a,e2=giLoad3(p+8u)-a;
    vec3 v=cross(d,e2);float det=dot(e1,v);
    if(abs(det)<=1.e-7*sqrt(dot(e1,e1)*dot(e2,e2)*dot(d,d)))return false;
    vec3 s=o-a;float u=dot(s,v)/det;if(u< -8.e-6||u>1.0+8.e-6)return false;
    vec3 q=cross(s,e1);float w=dot(d,q)/det;if(w< -8.e-6||u+w>1.0+8.e-6)return false;
    t=dot(e2,q)/det;return t>=mn&&t<=mx;
}


// 0 clear, 1 blocked, 2 budget exhausted. Never treat failure as visibility.
uint giSegment(vec3 o,vec3 d,float distance,inout uint nt,inout uint tt){
    bvec3 parallel=equal(d,vec3(0));vec3 inv=1.0/mix(d,vec3(1),parallel);
    uint n=0u;
    while(n<giField[16u]){
        if(nt>=giField[6u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=giField[16u+a+7u],escape=giField[16u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,inv,parallel,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=giField[7u])return 2u;
            ++tt;
            uint b=giField[18u]+(giField[16u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,uint narrowEntry,uint fineChild,inout uint nt,inout uint tt){
    bvec3 parallel=equal(d,vec3(0));vec3 inv=1.0/mix(d,vec3(1),parallel);
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=giField[entry],count=giField[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    if(narrowEntry!=0xffffffffu){
        uint narrowCount=giField[narrowEntry+1u];
        if(narrowCount!=0xffffffffu){
            count=narrowCount;
            uint base=giField[1u];
            data=base+4u+2u*giField[base+2u]+giField[narrowEntry];
        }
    }
    if(true){
        uint base=giField[giField.length()-1u];
        uint id=giField[base+8u+cellRay];
        if(id!=0u){
            uint entry=base+8u+giField[base+2u]+16u*(id-1u)+2u*fineChild;
            count=giField[entry+1u];
            data=base+8u+giField[base+2u]+16u*giField[base+3u]+giField[entry];
        }
    }
    for(uint i=0u;i<count;++i){
        if(nt>=giField[6u])return 2u;
        ++nt;
        uint a=4u+giField[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,inv,parallel,0.0,distance))continue;
        uint c=giField[16u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=giField[7u])return 2u;
            ++tt;
            uint b=giField[18u]+(giField[16u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}

void main(){
 uint i=gl_GlobalInvocationID.x;if(i>=ids.length())return;
 uint id=ids[i];if(id>=results.length())return;
 vec3 world=receivers[id*2u].xyz,normal=receivers[id*2u+1u].xyz;
 vec3 origin=giLoad3(0u); // overwritten from field header
 origin=vec3(F(giField[8]),F(giField[9]),F(giField[10]));
 vec3 spacing=vec3(F(giField[12]),F(giField[13]),F(giField[14]));
 uint packed=giField[15];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
 vec3 u=(world-origin)/spacing;
 bool edge=any(lessThan(u,vec3(0)))||any(greaterThan(u,vec3(dims-1u)));
 u=clamp(u,vec3(0),vec3(dims-1u));uvec3 cell=min(uvec3(u),dims-2u);
 vec3 f=u-vec3(cell);uvec3 sub=min(uvec3(f*8.0),uvec3(7));
 uvec3 sd=(dims-1u)*8u,si=cell*8u+sub;
 uvec3 octant=min(uvec3(clamp(f*8.0-vec3(sub),vec3(0),vec3(1))*2.0),uvec3(1));
 uint child=octant.x+2u*octant.y+4u*octant.z;
 uint idx=(si.z*sd.y+si.y)*sd.x+si.x,mask=giField[4]+96u*giField[5];
 uint cert=edge?0u:giField[mask+idx];
 float bias=F(giField[11]);vec3 rayOrigin=world+normalize(normal)*bias;
 uint nt=0u,tt=0u,states=0u,calls=0u;
 for(uint k=0u;k<8u;++k){
  uvec3 bits=uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
  vec3 weight=mix(1.0-f,f,notEqual(bits,uvec3(0)));
  uint v=(cert>>(2u*k))&3u;
  if(weight.x*weight.y*weight.z<=0.0){states|=3u<<(2u*k);continue;}
  uint state=v==2u?1u:0u;
  if(v==0u){vec3 delta=origin+spacing*vec3(cell+bits)-rayOrigin;float dist=length(delta);
   if(dist>bias){++calls;state=giCachedSegment(rayOrigin,delta/dist,dist,idx*8u+k,mask,sd.x*sd.y*sd.z,0xffffffffu,child,nt,tt);}
  }
  states|=state<<(2u*k);
 }
 results[id]=uvec4(nt,tt,states,calls);
}
)BH";
}
