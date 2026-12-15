R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform Material {
    vec4 baseFactor;
    vec4 material; // metal,rough,normalScale,doubleSided
    vec4 alpha; // cutoff,mask,unused,unused
} params;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(set=0,binding=6) uniform sampler2D normalTexture;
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
    vec4 planar; // plane X and receiver-side sign
} scene;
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
    for(int i=0;i<int(scene.sunDirCount.w);++i){
        vec4 pr=scene.lights[i*2],ci=scene.lights[i*2+1];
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
    vec4 a=texture(albedoTexture,fragUv)*params.baseFactor;
    if(params.alpha.y>0.5 && a.a<params.alpha.x)discard;
    vec3 n=normalize(fragNormal);
    vec4 mr=texture(metallicRoughnessTexture,fragUv);
    float metal=clamp(mr.b*params.material.x,0.0,1.0);
    float rough=clamp(mr.g*params.material.y,0.045,1.0);
    vec3 t=fragTangent-n*dot(n,fragTangent);
    if(dot(t,t)>1e-10){
        t=normalize(t);
        vec3 b=normalize(cross(n,t))*fragTangentSign;
        vec3 q=texture(normalTexture,fragUv).rgb*2.0-1.0;
        q.xy*=params.material.z;
        if(dot(q,q)>1e-10)n=normalize(t*q.x+b*q.y+n*q.z);
    }
    if(params.material.w>0.5 && !gl_FrontFacing)n=-n;
    float distance=1.0/gl_FragCoord.w;
    vec3 world=scene.eye.xyz+cameraRay()*distance;
    if(scene.planar.y*(world.x-scene.planar.x)<.01)discard;
    result=vec4(shadePbr(a.rgb,metal,n,rough,cameraRay(),distance),distance);
}
)BH"
