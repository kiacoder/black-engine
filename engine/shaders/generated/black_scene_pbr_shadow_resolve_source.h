R"BH(#version 450
layout(binding=0) uniform sampler2D albedoTex;
layout(binding=1) uniform sampler2D normalTex;
layout(binding=2) uniform sampler2D depthTex;
layout(binding=10) uniform sampler2D visibilityTex;
layout(location=0) out vec4 result;
layout(set=0,binding=7,std140) uniform CameraLights {
    vec4 eye;
    vec4 rightScale;
    vec4 upScale;
    vec4 forwardDir;
    vec4 projection; // A,B,1/width,1/height
    vec4 sunDirCount;
    vec4 sunColorLux;
    vec4 lights[32]; // position/radius, color/intensity
} scene;
layout(std430,set=0,binding=8) readonly buffer LightRecords { vec4 records[]; };
layout(std430,set=0,binding=9) readonly buffer LightGrid { uint grid[]; };
bool locateEdge(uint base,uint n,float v,out uint cell){
    if(isnan(v)||isinf(v)||v<uintBitsToFloat(grid[base])||
       v>uintBitsToFloat(grid[base+n]))return false;
    uint lo=0u,hi=n;
    while(lo+1u<hi){
        uint mid=lo+(hi-lo)/2u;
        if(v<uintBitsToFloat(grid[base+mid]))hi=mid;else lo=mid;
    }
    cell=lo;return true;
}
bool selectAxes(float distance,uint count,out uvec3 cells){
    if(grid.length()<11||grid[1]!=count||count==0u||count>4096u)return false;
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    if(nx==0u||ny==0u||nz==0u||nx>262144u/ny||nx*ny>262144u/nz||
       words!=(count+31u)/32u)return false;
    uint base=11u+nx+ny+nz;
    if(grid[7]!=base||base+(nx+ny+nz)*words!=uint(grid.length()))return false;
    vec2 ndc=gl_FragCoord.xy*scene.projection.zw*2.0-1.0;
    uint x,y,z;
    if(!locateEdge(8u,nx,ndc.x*length(scene.rightScale.xyz),x)||
       !locateEdge(9u+nx,ny,ndc.y*length(scene.upScale.xyz),y)||
       !locateEdge(10u+nx+ny,nz,distance,z))return false;
    cells=uvec3(x,nx+y,nx+ny+z);return true;
}
vec3 cameraRay(){
    vec2 ndc=gl_FragCoord.xy*scene.projection.zw*2.0-1.0;
    return scene.forwardDir.xyz+ndc.x*scene.rightScale.xyz+ndc.y*scene.upScale.xyz;
}
vec3 evalBrdf(vec3 base,float metal,vec3 n,float rough,vec3 v,vec3 l,vec3 incoming){
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0)return vec3(0);
    vec3 hv=l+v;
    if(dot(hv,hv)<1e-10)return vec3(0);
    vec3 h=normalize(hv);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=(1.0-nh*nh)+nh*nh*a2;
    float D=a2/(3.141592653589793*max(denom*denom,1e-14));
    float vis=0.5/max(nl*sqrt(nv*nv*(1.0-a2)+a2)+nv*sqrt(nl*nl*(1.0-a2)+a2),1e-7);
    vec3 f0=mix(vec3(0.04),base,metal);
    vec3 F=f0+(1.0-f0)*pow(1.0-vh,5.0);
    return ((1.0-F)*(1.0-metal)*base/3.141592653589793+D*vis*F)*incoming*nl;
}
vec3 shadePbr(vec3 base,float metal,vec3 n,float rough,vec3 ray,float distance){
    vec3 v=normalize(-ray);
    vec3 pos=scene.eye.xyz+ray*distance;
    vec3 sum=evalBrdf(base,metal,n,rough,v,scene.sunDirCount.xyz,scene.sunColorLux.rgb*scene.sunColorLux.w)*texelFetch(visibilityTex,ivec2(gl_FragCoord.xy),0).r;
    uint count=uint(records.length())/2u;
    uvec3 cells;
    bool indexed=selectAxes(distance,count,cells);
    uint words=(count+31u)/32u;
    for(uint w=0u;w<words;++w){
        uint mask=0xffffffffu;
        if(indexed){
            uint base=grid[7];
            mask=grid[base+cells.x*words+w]&grid[base+cells.y*words+w]&grid[base+cells.z*words+w];
        }
        if(w+1u==words&&count%32u!=0u)mask&=(1u<<(count%32u))-1u;
        while(mask!=0u){
            uint i=w*32u+uint(findLSB(mask));mask&=mask-1u;
        vec4 pr=records[i*2u],ci=records[i*2u+1u];
        vec3 delta=pr.xyz-pos;
        float d2=dot(delta,delta);
        if(d2>=pr.w*pr.w||d2<1e-8)continue;
        float q=d2/(pr.w*pr.w);
        float falloff=max(1.0-q*q,0.0);
        sum+=evalBrdf(base,metal,n,rough,v,delta*inversesqrt(d2),ci.rgb*(ci.w*falloff*falloff/max(d2,0.01)));
        }
    }
    return sum;
}
void main(){
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    float d=texelFetch(depthTex,pixel,0).r;
    if(d>=1.0){result=vec4(0);return;}
    float distance=scene.projection.y/(d-scene.projection.x);
    vec4 a=texelFetch(albedoTex,pixel,0),n=texelFetch(normalTex,pixel,0);
    result=vec4(shadePbr(a.rgb,a.a,normalize(n.xyz),n.w,cameraRay(),distance),distance);
}
)BH"
