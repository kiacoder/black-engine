"""Generate edge-concentrated triangle GI from validated BTG1 source."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");a=p.parse_args()
name="black_scene_pbr_gi_warped_triangle_resolve"
src=(SHADERS/"black_scene_pbr_gi_triangle_resolve.frag").read_text()
assert src.count("0x42544731u")==1
src=src.replace("0x42544731u","0x42544732u")
old="    vec2 q=coord*float(n);uvec2 p=uvec2(floor(q));vec2 f=fract(q);"
new="""    vec3 bary=max(vec3(1.0-coord.x-coord.y,coord),vec3(0));
    uint mode=giField[chosen+14u];
    bary=mode==2u?sqrt(bary):pow(bary,vec3(2.0/3.0));
    coord=bary.yz/dot(bary,vec3(1));
    coord/=max(1.0,coord.x+coord.y);
    vec2 q=coord*float(n);uvec2 p=uvec2(floor(q));vec2 f=fract(q);"""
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
