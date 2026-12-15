R"BH(#version 450
layout(binding=0) uniform sampler2D albedoTex;
layout(binding=1) uniform sampler2D normalTex;
layout(binding=2) uniform sampler2D depthTex;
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
bool selectList(float distance,uint count,out uint first,out uint last){
    if(grid.length()<10||grid[0]!=0x314c4442u||grid[1]!=0u||grid[2]!=count||
       grid[9]<10u||grid[9]>uint(grid.length()))return false;
    uint nx=grid[3],ny=grid[4],nz=grid[5];
    if(nx==0u||ny==0u||nz==0u||nx>262144u/ny||nx*ny>262144u/nz)return false;
    uint offsets=13u+nx+ny+nz,indices=offsets+nx*ny*nz+1u;
    if(grid[6]!=offsets||grid[7]!=indices||indices>grid[9]||
       grid[8]!=grid[9]-indices)return false;
    vec2 ndc=gl_FragCoord.xy*scene.projection.zw*2.0-1.0;
    uint x,y,z;
    if(!locateEdge(10u,nx,ndc.x*length(scene.rightScale.xyz),x)||
       !locateEdge(11u+nx,ny,ndc.y*length(scene.upScale.xyz),y)||
       !locateEdge(12u+nx+ny,nz,distance,z))return false;
    uint c=(z*ny+y)*nx+x;
    first=grid[offsets+c];last=grid[offsets+c+1u];
    if(first>last||last>grid[8])return false;
    // The table is trusted CPU-generated data; defend selected ranges/IDs.
    uint prev=0u;
    for(uint i=first;i<last;++i){
        uint id=grid[indices+i];
        if(id>=count||(i>first&&id<=prev))return false;
        prev=id;
    }
    return true;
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
    vec3 sum=evalBrdf(base,metal,n,rough,v,scene.sunDirCount.xyz,scene.sunColorLux.rgb*scene.sunColorLux.w);
    uint count=uint(records.length())/2u;
    uint first=0u,last=count;
    bool indexed=selectList(distance,count,first,last);
    if(!indexed){first=0u;last=count;}
    for(uint j=first;j<last;++j){
        uint i=indexed?grid[grid[7]+j]:j;
        vec4 pr=records[i*2u],ci=records[i*2u+1u];
        vec3 delta=pr.xyz-pos;
        float d2=dot(delta,delta);
        if(d2>=pr.w*pr.w||d2<1e-8)continue;
        float q=d2/(pr.w*pr.w);
        float falloff=max(1.0-q*q,0.0);
        sum+=evalBrdf(base,metal,n,rough,v,delta*inversesqrt(d2),ci.rgb*(ci.w*falloff*falloff/max(d2,0.01)));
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
