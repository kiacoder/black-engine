"""Generate nearest-layer thin dielectric glass raster and HDR resolve."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
raster="""#version 450
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(binding=3) uniform sampler2D albedoTexture;
layout(binding=4) uniform sampler2D metallicRoughnessTexture;
layout(std140,binding=5) uniform Material {vec4 baseFactor;vec4 material;vec4 alpha;} params;
layout(location=0) out vec4 tintOpacity;
layout(location=1) out vec4 normalRoughness;
void main(){
 vec4 a=clamp(texture(albedoTexture,fragUv)*params.baseFactor,0.0,1.0);
 vec3 n=normalize(fragNormal);
 if(!gl_FrontFacing)n=-n;
 tintOpacity=a;
 normalRoughness=vec4(n,clamp(texture(metallicRoughnessTexture,fragUv).g*params.material.y,.045,1.0));
}
"""
resolve="""#version 450
layout(binding=0) uniform sampler2D opaqueHdr;
layout(binding=1) uniform sampler2D glassTint;
layout(binding=2) uniform sampler2D glassNormal;
layout(binding=3) uniform sampler2D glassDepth;
layout(std140,binding=7) uniform Camera {
 vec4 eye,rightScale,upScale,forwardDir,projection;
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
 if(traceReflection(origin+n*.02,reflect(-v,n),nr.w,reflected))reflection=reflected;
 result=vec4(mix(transmitted,reflection,F),background.a);
}
"""
for name,src in (("black_scene_glass_raster",raster),("black_scene_glass_resolve",resolve)):
    with tempfile.TemporaryDirectory() as tmp:
        f=Path(tmp)/"source.frag";b=Path(tmp)/"shader.spv";f.write_text(src,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(f),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True);data=b.read_bytes()
    for path,content in {SHADERS/(name+".frag"):src.encode(),SHADERS/(name+"_frag.spv"):data,
        SHADERS/("generated/"+name+"_frag.h"):generated_header(data).encode(),
        SHADERS/("generated/"+name+"_source.h"):('R"BH('+src+')BH"\n').encode()}.items():
        if args.write:path.write_bytes(content)
        elif not output_matches(path,content):raise SystemExit("stale "+str(path))
    print(name,len(data),"bytes validated")
