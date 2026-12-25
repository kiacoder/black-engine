"""Native separable GPU axis masks; derive same PBR math from V5.2."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
name="black_scene_pbr_axis_resolve"
src=(SHADERS/"black_scene_pbr_clustered_resolve.frag").read_text()
a=src.index("bool selectList(");b=src.index("vec3 cameraRay()",a)
src=src[:a]+"""bool selectAxes(float distance,uint count,out uvec3 cells){
    if(grid.length()<11||grid[1]!=count||count==0u||count>4096u)return false;
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    if(nx==0u||ny==0u||nz==0u||nx>262144u/ny||nx*ny>262144u/nz||
       words!=(count+31u)/32u)return false;
    uint base=11u+nx+ny+nz;
    if(grid[7]!=base||base+(nx+ny+nz)*words!=uint(grid.length()))return false;
    vec2 ndc=gl_FragCoord.xy*scene.projection.zw*2.0-1.0;
    uint x,y,z;
    if(!locateEdge(8u,nx,ndc.x*length(scene.rightScale.xyz),x)||
       !locateEdge(9u+nx,ny,ndc.y*length(scene.upScale.xyz),y)||
       !locateEdge(10u+nx+ny,nz,distance,z))return false;
    cells=uvec3(x,nx+y,nx+ny+z);return true;
}
"""+src[b:]
a=src.index("    uint count=uint(records.length())");b=src.index("    return sum;",a)
body=src[src.index("        vec4 pr=records",a):b]
# Same inline arithmetic and light order in both modes. Loop words and set bits.
body=body[:body.rfind("    }")]
src=src[:a]+"""    uint count=uint(records.length())/2u;
    uvec3 cells;
    bool indexed=selectAxes(distance,count,cells);
    uint words=(count+31u)/32u;
    for(uint w=0u;w<words;++w){
        uint mask=0xffffffffu;
        if(indexed){
            uint base=grid[7];
            mask=grid[base+cells.x*words+w]&grid[base+cells.y*words+w]&grid[base+cells.z*words+w];
        }
        if(w+1u==words&&count%32u!=0u)mask&=(1u<<(count%32u))-1u;
        while(mask!=0u){
            uint i=w*32u+uint(findLSB(mask));mask&=mask-1u;
"""+body+"""        }
    }
"""+src[b:]
with tempfile.TemporaryDirectory() as tmp:
    f=Path(tmp)/"source.frag";b=Path(tmp)/"shader.spv"
    f.write_text(src,encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(f),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
    data=b.read_bytes()
for path,content in {SHADERS/(name+".frag"):src.encode(),SHADERS/(name+"_frag.spv"):data,
    SHADERS/("generated/"+name+"_frag.h"):generated_header(data).encode(),
    SHADERS/("generated/"+name+"_source.h"):('R"BH('+src+')BH"\n').encode()}.items():
    if args.write:path.write_bytes(content)
    elif not output_matches(path,content):raise SystemExit("stale shader: "+str(path))
print(name,len(data),"bytes validated")
