R"BH(#version 450
layout(binding=0) uniform sampler2D opaqueHdr;
layout(binding=1) uniform sampler2D glassTint;
layout(binding=2) uniform sampler2D glassNormal;
layout(binding=3) uniform sampler2D glassDepth;
layout(binding=4) uniform sampler2D planarHdr;
layout(std140,binding=7) uniform Camera {
 vec4 eye,rightScale,upScale,forwardDir,projection;
 vec4 sunDirCount,sunColorLux,lights[32],planar,sky[6],giPolicy;
} scene;
layout(location=0) out vec4 result;
vec3 cameraRay(vec2 pixel){
 vec2 ndc=pixel*scene.projection.zw*2.0-1.0;
 return scene.forwardDir.xyz+ndc.x*scene.rightScale.xyz+ndc.y*scene.upScale.xyz;
}
// Bounded screen-space reflection against the opaque depth stored in HDR.a.
// Missing/off-screen information is not replaced with invented sky or black.
bool traceReflection(vec3 origin,vec3 direction,float rough,out vec3 radiance){
 vec3 right=scene.rightScale.xyz,up=scene.upScale.xyz;
 float previous=-1.0;
 for(int i=0;i<32;++i){
    float t=.045*pow(1.20,float(i));
    vec3 p=origin+direction*t;
    vec3 delta=p-scene.eye.xyz;
    float z=dot(delta,scene.forwardDir.xyz);
    if(z<=.11)return false;
    vec2 uv=vec2(dot(delta,right)/dot(right,right),dot(delta,up)/dot(up,up))/z*.5+.5;
    if(any(lessThan(uv,vec2(.002)))||any(greaterThan(uv,vec2(.998))))return false;
    ivec2 px=ivec2(uv*vec2(textureSize(opaqueHdr,0)));
    vec4 hit=texelFetch(opaqueHdr,px,0);
    if(hit.a<=0.0){previous=-1.;continue;}
    float gap=z-hit.a;
    if(previous<0.0&&gap>=0.0&&gap<max(.09,t*.20)&&i>1){
        // Roughness-dependent local footprint; reject unrelated depth samples.
        vec3 sum=hit.rgb;float weight=1.;
        int spread=int(clamp(rough*t*1.5,1.0,4.0));
        for(int k=0;k<4;++k){
            ivec2 off=k==0?ivec2(spread,0):k==1?ivec2(-spread,0):k==2?ivec2(0,spread):ivec2(0,-spread);
            ivec2 q=clamp(px+off,ivec2(0),textureSize(opaqueHdr,0)-1);
            vec4 s=texelFetch(opaqueHdr,q,0);
            if(abs(s.a-hit.a)<max(.08,hit.a*.025)){sum+=s.rgb;weight+=1.;}
        }
        radiance=sum/weight;return true;
    }
    previous=gap;
 }
 return false;
}
void main(){
 ivec2 pixel=ivec2(gl_FragCoord.xy);
 vec4 background=texelFetch(opaqueHdr,pixel,0);
 result=background;
 float d=texelFetch(glassDepth,pixel,0).r;
 if(d>=1.0)return;
 float z=scene.projection.y/(d-scene.projection.x);
 if(background.a>0.0&&z>=background.a-0.0005)return;
 vec4 material=texelFetch(glassTint,pixel,0);
 vec4 nr=texelFetch(glassNormal,pixel,0);
 if(dot(nr.xyz,nr.xyz)<.5)return;
 vec3 ray=cameraRay(gl_FragCoord.xy),v=normalize(-ray),n=normalize(nr.xyz);
 if(dot(n,v)<0)n=-n;
 float c=clamp(dot(n,v),0.0,1.0);
 // Unpolarized exact dielectric Fresnel for air/glass, IOR 1.5.
 float eta=1.0/1.5,ct=sqrt(max(0.0,1.0-eta*eta*(1.0-c*c)));
 float rs=(c-1.5*ct)/(c+1.5*ct);
 float rp=(1.5*c-ct)/(1.5*c+ct);
 float F=.5*(rs*rs+rp*rp);F=2.0*F/(1.0+F);
 // Thin parallel pane approximation: net direction unchanged, weak absorption.
 vec3 transmitted=background.rgb*(1.0-material.a*(1.0-material.rgb));
 vec3 reflection=transmitted;
 vec3 origin=scene.eye.xyz+ray*z;
 vec3 reflected;
 if(abs(origin.x-scene.planar.x)<.015&&abs(n.x)>.99){
    // The proper reflected camera has its horizontal axis reversed.
    // Depth-tested planar image supplies geometry outside the original view.
    vec2 uv=gl_FragCoord.xy*scene.projection.zw;
    uv.x=1.0-uv.x;
    vec2 texel=1.0/vec2(textureSize(planarHdr,0));
    vec4 p=texture(planarHdr,uv);
    if(p.a>0.0){
        vec3 sum=p.rgb;float weight=1.0;
        for(int i=0;i<4;++i){
            vec2 off=i==0?vec2(1,0):i==1?vec2(-1,0):i==2?vec2(0,1):vec2(0,-1);
            vec4 s=texture(planarHdr,clamp(uv+off*texel*(.5+nr.w*3.0),texel*.5,1.0-texel*.5));
            if(s.a>0.0&&abs(s.a-p.a)<max(.12,p.a*.04)){sum+=s.rgb;weight+=1.0;}
        }
        reflection=sum/weight;
    }else if(scene.giPolicy.w>0.5)reflection=p.rgb;
 }else if(traceReflection(origin+n*.02,reflect(-v,n),nr.w,reflected))reflection=reflected;
 result=vec4(mix(transmitted,reflection,F),background.a);
}
)BH"
