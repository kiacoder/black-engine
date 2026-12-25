"""Conservative empty-list certificates and narrow-shell candidate traversal."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");a=p.parse_args()
name="black_scene_pbr_gi_fallback_shell_resolve"
src=(SHADERS/"black_scene_pbr_gi_warped_triangle_resolve.frag").read_text()
def rep(old,new):
    global src
    assert src.count(old)==1,old
    src=src.replace(old,new)
rep("uint base=giField[1u];\n            data=base+4u+2u*giField[base+2u]+giField[narrowEntry];","uint base=giField[giField.length()-1u];\n            data=base+4u+2u*giField[base+2u]+giField[narrowEntry];")
start=src.index("    if(edgeReceiver&&giField.length()>giField[1u]+4u")
end=src.index("    vec3 energy=vec3(0,0,0);",start)
src=src[:start]+"""    if(scene.giPolicy.x<1.5){
        uint base=giField[giField.length()-1u];
        uint end=base+giField[base+1u];
        // Empty original lists are valid for padded grid boundaries too.
        uint clear=giField[end+(si.z*subDims.y+si.y)*subDims.x+si.x];
        // Preserve existing blocked/clear bits; only promote unknown.
        cert|=clear&~((cert&0xaaaau)>>1u);
        if(edgeReceiver){
            uint axis=3u,side=0u,n=0u;
            for(uint a=0u;a<3u;++a)if(below[a]||above[a]){axis=a;side=above[a]?1u:0u;++n;}
            if(n==1u){
                float edge=origin[axis]+float(side)*spacing[axis]*float(dims[axis]-1u);
                float outside=(rayOrigin[axis]-edge)*(side==1u?1.0:-1.0);
                if(outside>=.006&&outside<=.0088){
                    uint a=(axis+1u)%3u,b=(axis+2u)%3u;
                    uint face=axis==0u?0u:2u*subDims.y*subDims.z;
                    if(axis==2u)face+=2u*subDims.z*subDims.x;
                    face+=side*subDims[a]*subDims[b]+si[b]*subDims[a]+si[a];
                    uint shell=giField[end+subDims.x*subDims.y*subDims.z+face];
                    if((shell&0x10000u)!=0u){
                        narrowBase=base+4u+16u*face;
                        cert|=shell&0xffffu;
                    }
                }
            }
        }
    }
"""+src[end:]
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
