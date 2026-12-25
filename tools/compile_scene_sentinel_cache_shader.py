"""Budget-bounded sentinel replacement lists."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");a=p.parse_args()
name="black_scene_pbr_gi_sentinel_cache_resolve"
src=(SHADERS/"black_scene_pbr_gi_warped_triangle_resolve.frag").read_text()
def rep(old,new):
    global src
    assert src.count(old)==1,old
    src=src.replace(old,new)
rep("    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);\n    uint data=table+maskCount*16u+offset;", """    uint data=table+maskCount*16u+offset;
    if(count==0xffffffffu){
        if(scene.giPolicy.x>=1.5)return giSegment(o,d,distance,nt,tt);
        uint base=giField[giField.length()-1u],id=giField[base+8u+cellRay];
        if(id==0u)return giSegment(o,d,distance,nt,tt);
        uint entry=base+8u+giField[base+2u]+4u*(id-1u);
        count=giField[entry+1u];
        data=base+8u+giField[base+2u]+4u*giField[base+3u]+giField[entry];
    }""")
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
