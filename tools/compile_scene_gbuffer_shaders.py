"""Canonical material GBuffer and independent forward/resolve shader variants."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True);m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");args=p.parse_args()
light="""vec3 shade(vec3 base,float metal,vec3 n,float rough){
    // Diagnostic fixed world-space directional diffuse + bounded specular.
    // Not the production Horizon transport model.
    vec3 l=normalize(vec3(-0.4,0.8,-0.5));
    vec3 v=normalize(vec3(-0.8,0.2,-0.3));
    vec3 h=normalize(l+v);
    float nl=max(dot(n,l),0.0);
    float spec=pow(max(dot(n,h),0.0),mix(64.0,4.0,rough))*nl;
    return clamp(base*(0.14+0.68*nl)*(1.0-0.65*metal)+mix(vec3(0.04),base,metal)*spec*0.24,0.0,1.0);
}
"""
sources={}
for mapped in (False,True):
    for mrt in (False,True):
        name="black_scene_"+("gbuffer" if mrt else "forward")+("_mapped" if mapped else "_geometric")
        s="""#version 450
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
"""
        if mapped:s+="""layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(set=0,binding=6) uniform sampler2D normalTexture;
"""
        s+="layout(location=0) out vec4 result;\n"
        if mrt:s+="layout(location=1) out vec4 normalRoughness;\n"
        else:s+=light
        s+="""void main(){
    vec4 a=texture(albedoTexture,fragUv)*params.baseFactor;
    if(params.alpha.y>0.5 && a.a<params.alpha.x)discard;
    vec3 n=normalize(fragNormal);
    vec4 mr=texture(metallicRoughnessTexture,fragUv);
    float metal=clamp(mr.b*params.material.x,0.0,1.0);
    float rough=clamp(mr.g*params.material.y,0.045,1.0);
"""
        if mapped:s+="""    vec3 t=fragTangent-n*dot(n,fragTangent);
    if(dot(t,t)>1e-10){
        t=normalize(t);
        vec3 b=normalize(cross(n,t))*fragTangentSign;
        vec3 q=texture(normalTexture,fragUv).rgb*2.0-1.0;
        q.xy*=params.material.z;
        if(dot(q,q)>1e-10)n=normalize(t*q.x+b*q.y+n*q.z);
    }
"""
        s+="    if(params.material.w>0.5 && !gl_FrontFacing)n=-n;\n"
        if mrt:s+="    result=vec4(clamp(a.rgb,0.0,1.0),metal);\n    normalRoughness=vec4(n,rough);\n"
        else:s+="    result=vec4(shade(a.rgb,metal,n,rough),1.0);\n"
        sources[name]=s+"}\n"
sources["black_scene_deferred_resolve"]="""#version 450
layout(binding=0) uniform sampler2D albedoTex;
layout(binding=1) uniform sampler2D normalTex;
layout(binding=2) uniform sampler2D depthTex;
layout(location=0) out vec4 result;
"""+light+"""void main(){
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    float d=texelFetch(depthTex,pixel,0).r;
    if(d>=1.0){result=vec4(0,0,0,1);return;}
    vec4 a=texelFetch(albedoTex,pixel,0),n=texelFetch(normalTex,pixel,0);
    result=vec4(shade(a.rgb,a.a,normalize(n.xyz),n.w),1.0);
}
"""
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
