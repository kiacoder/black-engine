R"BH(#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(local_size_x=32) in;
layout(std430,binding=0) readonly buffer Field{uint giField[];};
layout(binding=1) uniform texture2D depthTex;
layout(binding=2) uniform texture2D normalTex;
layout(set=0,binding=6,std140) uniform CameraLights {
    vec4 eye;
    vec4 rightScale;
    vec4 upScale;
    vec4 forwardDir;
    vec4 projection; // A,B,1/width,1/height
    vec4 sunDirCount;
    vec4 sunColorLux;
    vec4 lights[32]; // position/radius, color/intensity
    vec4 planar;
    vec4 sky[6];
    vec4 giPolicy;
    vec4 areaPolicy;
} scene;
layout(std430,binding=3) readonly buffer Queue{uint ids[];};
layout(std430,binding=4) buffer Result{uint results[];};
layout(std430,binding=7) readonly buffer Geometry{uvec4 geometry[];};
#define F(x) uintBitsToFloat(x)
vec3 giLoad3(uint p){return uintBitsToFloat(geometry[(16u+p)/4u].xyz);}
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
        uint a=4u+n*12u;
        uint v=(16u+a)/4u;
        uvec4 lo=geometry[v],hi=geometry[v+1u];
        uint c=hi.w,escape=giField[16u+a+8u];
        if(!giBoxHit(uintBitsToFloat(lo.xyz),uintBitsToFloat(hi.xyz),o,inv,parallel,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=giField[7u])return 2u;
            ++tt;
            uint b=giField[18u]+(lo.w+j)*12u;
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
        uint v=(16u+a)/4u;
        uvec4 lo=geometry[v],hi=geometry[v+1u];
        if(!giBoxHit(uintBitsToFloat(lo.xyz),uintBitsToFloat(hi.xyz),o,inv,parallel,0.0,distance))continue;
        uint c=hi.w;
        for(uint j=0u;j<c;++j){
            if(tt>=giField[7u])return 2u;
            ++tt;
            uint b=giField[18u]+(lo.w+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}

vec3 giWorldRead(uint p){return vec3(F(giField[p]),F(giField[p+1u]),F(giField[p+2u]));}

vec3 cameraRay(ivec2 pixel){
    vec2 ndc=(vec2(pixel)+vec2(.5))*scene.projection.zw*2.0-1.0;
    return scene.forwardDir.xyz+ndc.x*scene.rightScale.xyz+ndc.y*scene.upScale.xyz;
}
bool reconstruct(ivec2 pixel,out vec3 world,out vec3 geometricNormal){
    float d=texelFetch(depthTex,pixel,0).r;if(d>=1.0)return false;
    float distance=scene.projection.y/((d<1.0?d:0.999999)-scene.projection.x);
    vec3 pos=scene.eye.xyz+cameraRay(pixel)*distance;
    vec3 ray=cameraRay(pixel);
    ivec2 extent=textureSize(depthTex,0);
    float zx=texelFetch(depthTex,ivec2(min(pixel.x^1,extent.x-1),pixel.y),0).r;
    float zy=texelFetch(depthTex,ivec2(pixel.x,min(pixel.y^1,extent.y-1)),0).r;
    float zc=d<1.0?d:.999999;
    zx=zx<1.0?zx:.999999;zy=zy<1.0?zy:.999999;
    float sx=(pixel.x&1)==0?1.0:-1.0,sy=(pixel.y&1)==0?1.0:-1.0;
    float ddx=-distance*(zx-zc)/(zx-scene.projection.x)*sx;
    float ddy=-distance*(zy-zc)/(zy-scene.projection.x)*sy;
    vec3 stepX=2.0*scene.projection.z*scene.rightScale.xyz;
    vec3 stepY=2.0*scene.projection.w*scene.upScale.xyz;
    vec3 dx=ray*ddx+stepX*(distance+sx*ddx);
    vec3 dy=ray*ddy+stepY*(distance+sy*ddy);
    float dz=max(abs(ddx),abs(ddy));
    // At a silhouette, the original paired sample may belong to another
    // object. Try the opposite one-sided derivative only where necessary.
    if(scene.areaPolicy.x>2.5&&dz>max(.04,distance*.025)&&d<1.0){
        ivec2 px=pixel-ivec2(int(sx),0),py=pixel-ivec2(0,int(sy));
        if(px.x>=0&&px.x<extent.x){
            float q=texelFetch(depthTex,px,0).r;
            if(q<1.0){
                float v=distance*(q-zc)/(q-scene.projection.x)*sx;
                if(abs(v)<abs(ddx)){ddx=v;dx=ray*v+stepX*(distance-sx*v);}
            }
        }
        if(py.y>=0&&py.y<extent.y){
            float q=texelFetch(depthTex,py,0).r;
            if(q<1.0){
                float v=distance*(q-zc)/(q-scene.projection.x)*sy;
                if(abs(v)<abs(ddy)){ddy=v;dy=ray*v+stepY*(distance-sy*v);}
            }
        }
        dz=max(abs(ddx),abs(ddy));
    }
    vec3 gn=cross(dx,dy);
    if(dz>max(.04,distance*.025)||dot(gn,gn)<1e-14)gn=vec3(0);
    else gn=normalize(gn);
    vec4 n=texelFetch(normalTex,pixel,0);
    vec3 normal=normalize(n.xyz);
    vec3 g=dot(gn,gn)<.5?normal:gn;
    if(dot(g,normal)<0)g=-g;
    world=pos;geometricNormal=g;return true;
}

void main(){
 uint i=gl_GlobalInvocationID.x;if(i>=ids[0]||i+2u>=ids.length()||i>=(results.length()-uint(textureSize(depthTex,0).x*textureSize(depthTex,0).y))/8u)return;
 uint id=ids[i+2u];if(id>=uint(textureSize(depthTex,0).x*textureSize(depthTex,0).y))return;
 vec3 world,geometricNormal;if(!reconstruct(ivec2(int(id)%textureSize(depthTex,0).x,int(id)/textureSize(depthTex,0).x),world,geometricNormal))return;
    vec3 origin=giWorldRead(8u),spacing=giWorldRead(12u);
    uint packed=giField[15u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bvec3 below=lessThan(u,vec3(0)),above=greaterThan(u,vec3(dims-uvec3(1)));
    bool edgeReceiver=any(below)||any(above);
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return;
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uvec3 octant=min(uvec3(clamp(f*8.0-vec3(sub),vec3(0),vec3(1))*2.0),uvec3(1));
    uint fineChild=octant.x+2u*octant.y+4u*octant.z;
    uint start=giField[4u];
    uint fieldMagic=giField[0u];
    const uint compactLobes=1u;
    const uint fastUnknown=0u;
    uint cert=edgeReceiver?0u:giField[start+96u*giField[5u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(giField[11u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
    uint narrowBase=0xffffffffu;
    if(edgeReceiver&&giField.length()>giField[1u]+4u&&giField[giField[1u]+3u]==8800u){
        uint axis=3u,side=0u,n=0u;
        for(uint a=0u;a<3u;++a)if(below[a]||above[a]){axis=a;side=above[a]?1u:0u;++n;}
        if(n==1u){
            float edge=origin[axis]+float(side)*spacing[axis]*float(dims[axis]-1u);
            float outside=(rayOrigin[axis]-edge)*(side==1u?1.0:-1.0);
            if(outside>=.006&&outside<=.0088){
                uint a=(axis+1u)%3u,b=(axis+2u)%3u;
                uint face=axis==0u?0u:2u*subDims.y*subDims.z;
                if(axis==2u)face+=2u*subDims.z*subDims.x;
                face+=side*subDims[a]*subDims[b]+si[b]*subDims[a]+si[a];
                narrowBase=giField[1u]+4u+16u*face;
                uint base=giField[1u],maskStart=base+giField[base+1u];
                if(giField.length()==maskStart+giField[base+2u]/8u)
                    cert=giField[maskStart+face];
            }
        }
    }

 uint nt=0u,tt=0u,states=0u,calls=0u;
 for(uint k=0u;k<8u;++k){
  uvec3 corner=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
  float wx=(k&1u)!=0u?f.x:1.0-f.x,wy=(k&2u)!=0u?f.y:1.0-f.y,wz=(k&4u)!=0u?f.z:1.0-f.z;
  float w=wx*wy*wz;if(w<=0.0)continue;
  uint visibility=(cert>>(2u*k))&3u;
  if(visibility==0u){
   vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
   float dist=length(delta);
   if(dist>bias){
    uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*giField[5u],subDims.x*subDims.y*subDims.z,narrowBase==0xffffffffu?narrowBase:narrowBase+2u*k,fineChild,nt,tt);
    states|=state<<(2u*k);++calls;
   }
  }
 }
 uint a=uint(textureSize(depthTex,0).x*textureSize(depthTex,0).y)+i*8u;uvec3 wbits=floatBitsToUint(world),nbits=floatBitsToUint(geometricNormal);
 results[a]=wbits.x;results[a+1u]=wbits.y;results[a+2u]=wbits.z;results[a+3u]=0x42510000u|states;
 results[a+4u]=nbits.x;results[a+5u]=nbits.y;results[a+6u]=nbits.z;results[a+7u]=calls;
 results[id]=i+1u;
}
)BH"
