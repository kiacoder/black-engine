"""Generate grid-accelerated oriented GI, preserving sorted patch evaluation."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");a=p.parse_args()
name="black_scene_pbr_gi_oriented_grid_resolve"
src=(SHADERS/"black_scene_pbr_gi_oriented_resolve.frag").read_text()
old="    for(uint i=0u;i<giField[b+2u];++i){"
new="""    uint grid=b+giField[b+1u];
    if(grid+8u>giField.length()||giField[grid]!=0x4f474931u)return false;
    ivec3 origin=ivec3(giField[grid+2u],giField[grid+3u],giField[grid+4u]);
    ivec3 dims=ivec3(giField[grid+5u],giField[grid+6u],giField[grid+7u]);
    ivec3 cell=ivec3(floor(world*4.0))-origin;
    if(any(lessThan(cell,ivec3(0)))||any(greaterThanEqual(cell,dims)))return false;
    uint address=grid+8u+2u*uint(cell.x+dims.x*(cell.y+dims.y*cell.z));
    uvec2 masks=uvec2(giField[address],giField[address+1u]);
    while((masks.x|masks.y)!=0u){
        uint i;
        if(masks.x!=0u){i=uint(findLSB(masks.x));masks.x&=masks.x-1u;}
        else{i=32u+uint(findLSB(masks.y));masks.y&=masks.y-1u;}"""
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
