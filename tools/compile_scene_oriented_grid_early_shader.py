"""Generate early-reject oriented GI grid shader; preserve exact lookup order."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");a=p.parse_args()
name="black_scene_pbr_gi_oriented_grid_early_resolve"
src=(SHADERS/"black_scene_pbr_gi_oriented_grid_resolve.frag").read_text()
start=src.index("bool giOrientedSurface(");end=src.index("    while((masks.x|masks.y)!=0u){",start)
prefix=src[start:end]
prefix=prefix.replace("bool giOrientedSurface(vec3 world,vec3 gn,vec3 normal,out vec3 energy){","uvec2 giOrientedCandidates(vec3 world,out uint b){")
prefix=prefix.replace("uint b=start+giField[start+1u];","b=start+giField[start+1u];")
prefix=prefix.replace("return false;","return uvec2(0);")
prefix=prefix.replace("    float best=1.e10;uint chosen=0xffffffffu;vec2 coord=vec2(0);\n","")
prefix=prefix.replace("    uvec2 masks=uvec2(giField[address],giField[address+1u]);","    return uvec2(giField[address],giField[address+1u]);\n}")
src=src[:start]+prefix+"""bool giOrientedSurface(vec3 world,vec3 gn,vec3 normal,uint b,uvec2 masks,out vec3 energy){
    float best=1.e10;uint chosen=0xffffffffu;vec2 coord=vec2(0);
"""+src[end:]
old="""        vec4 slopes=texelFetch(rasterPlaneTex,pixel,0);
        vec3 primitive=vec3(0);
        if(slopes.w>.5"""
new="""        uint orientedBase=0u;
        uvec2 candidates=giOrientedCandidates(pos,orientedBase);
        vec3 primitive=vec3(0);
        if((candidates.x|candidates.y)!=0u){
        vec4 slopes=texelFetch(rasterPlaneTex,pixel,0);
        if(slopes.w>.5"""
assert src.count(old)==1
src=src.replace(old,new)
old="""        vec3 oriented;
        if(dot(primitive,primitive)>.5&&giOrientedSurface(pos,primitive,normal,oriented))"""
new="""        }
        vec3 oriented;
        if(dot(primitive,primitive)>.5&&giOrientedSurface(pos,primitive,normal,orientedBase,candidates,oriented))"""
assert src.count(old)==1
src=src.replace(old,new)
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
