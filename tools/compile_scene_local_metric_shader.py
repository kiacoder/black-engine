"""Generate independent compact-raster local metric-bias resolve variant."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
a=p.parse_args()
name="black_scene_pbr_gi_local_metric_resolve"
src=(SHADERS/"black_scene_pbr_gi_resolve.frag").read_text()
def replace(old,new):
    global src
    assert src.count(old)==1,old
    src=src.replace(old,new)
replace("layout(binding=12) uniform sampler2D emissionTex;","layout(binding=12) uniform sampler2D emissionTex;\nlayout(binding=14) uniform sampler2D rasterPlaneTex;")
replace("if(scene.areaPolicy.x>1.5&&scene.areaPolicy.x<3.5){","if(scene.areaPolicy.x>4.5){")
replace("    result=vec4(shadePbr(a.rgb,a.a,normal,n.w,cameraRay(),distance,gn,leaf)", """    // Keep baked GI receiver policy unchanged. Only direct area-light PCF
    // consumes the primitive slopes from the compact fourth G-buffer target.
    vec3 localGn=gn;
    vec4 slopes=texelFetch(rasterPlaneTex,pixel,0);
    if(slopes.w>.5&&!any(isnan(slopes))&&!any(isinf(slopes))){
        vec2 dz=-distance*(slopes.xy*(1.0/1024.0))/(d-scene.projection.x);
        vec3 X=ray*dz.x+stepX*distance,Y=ray*dz.y+stepY*distance;
        vec3 candidate=cross(X,Y);
        if(!any(isnan(candidate))&&!any(isinf(candidate))&&dot(candidate,candidate)>1.e-14)
            localGn=normalize(candidate);
    }
    result=vec4(shadePbr(a.rgb,a.a,normal,n.w,cameraRay(),distance,localGn,leaf)""")
with tempfile.TemporaryDirectory() as tmp:
    f=Path(tmp)/"source.frag";b=Path(tmp)/"shader.spv";f.write_text(src,encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(f),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True);data=b.read_bytes()
for path,content in {SHADERS/(name+".frag"):src.encode(),SHADERS/(name+"_frag.spv"):data,
    SHADERS/("generated/"+name+"_frag.h"):generated_header(data).encode(),
    SHADERS/("generated/"+name+"_source.h"):('R"BH('+src+')BH"\n').encode()}.items():
    if a.write:path.write_bytes(content)
    elif not output_matches(path,content):raise SystemExit("stale "+str(path))
print(name,len(data),"bytes validated")
