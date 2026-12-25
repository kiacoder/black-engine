"""PBR diagnostic variations; preserve v2 shader sources."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True);m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");args=p.parse_args()
common="""layout(set=0,binding=7,std140) uniform CameraLights {
    vec4 eye;
    vec4 rightScale;
    vec4 upScale;
    vec4 forwardDir;
    vec4 projection; // A,B,1/width,1/height
    vec4 sunDirCount;
    vec4 sunColorLux;
    vec4 lights[32]; // position/radius, color/intensity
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
"""
sources={}
for name in ("geometric","mapped"):
 s=(SHADERS/("black_scene_forward_"+name+".frag")).read_text()
 a=s.index("vec3 shade(");b=s.index("void main()",a)
 s=s[:a]+common+s[b:]
 s=s.replace("result=vec4(shade(a.rgb,metal,n,rough),1.0);","float distance=1.0/gl_FragCoord.w;\n    result=vec4(shadePbr(a.rgb,metal,n,rough,cameraRay(),distance),distance);")
 sources["black_scene_pbr_forward_"+name]=s
sources["black_scene_pbr_resolve"]="""#version 450
layout(binding=0) uniform sampler2D albedoTex;
layout(binding=1) uniform sampler2D normalTex;
layout(binding=2) uniform sampler2D depthTex;
layout(location=0) out vec4 result;
"""+common+"""void main(){
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    float d=texelFetch(depthTex,pixel,0).r;
    if(d>=1.0){result=vec4(0);return;}
    float distance=scene.projection.y/(d-scene.projection.x);
    vec4 a=texelFetch(albedoTex,pixel,0),n=texelFetch(normalTex,pixel,0);
    result=vec4(shadePbr(a.rgb,a.a,normalize(n.xyz),n.w,cameraRay(),distance),distance);
}
"""
tiled=sources["black_scene_pbr_resolve"].replace("} scene;","    vec4 unusedPadding[9];\n    uvec4 tileMasks[512];\n} scene;")
tiled=tiled.replace("    for(int i=0;i<int(scene.sunDirCount.w);++i){", """    uvec2 tile=uvec2(gl_FragCoord.xy)/32u;
    uint tileIndex=tile.y*((uint(round(1.0/scene.projection.z))+31u)/32u)+tile.x;
    uint mask=scene.tileMasks[tileIndex/4u][tileIndex%4u];
    while(mask!=0u){
        int i=findLSB(mask);
        mask &= mask-1u;""")
sources["black_scene_pbr_tiled_resolve"]=tiled
for name,source in sources.items():
 with tempfile.TemporaryDirectory() as tmp:
    f=Path(tmp)/"source.frag";b=Path(tmp)/"shader.spv";f.write_text(source,encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(f),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
    data=b.read_bytes()
 for path,content in {SHADERS/(name+".frag"):source.encode(),SHADERS/(name+"_frag.spv"):data,SHADERS/("generated/"+name+"_frag.h"):generated_header(data).encode(),SHADERS/("generated/"+name+"_source.h"):('R"BH('+source+')BH"\n').encode()}.items():
    if args.write:path.write_bytes(content)
    elif not output_matches(path,content):raise SystemExit("stale shader: "+str(path))
 print(name,len(data),"bytes validated")
