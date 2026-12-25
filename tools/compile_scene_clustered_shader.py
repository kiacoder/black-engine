"""Generate the opt-in BDL1 deferred PBR fragment consumer from V3."""
from shaders.spirv_artifacts import output_matches
import argparse, subprocess, tempfile
from pathlib import Path
from compile_preview_shader import find_tool, generated_header, SHADERS
p=argparse.ArgumentParser()
m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
name="black_scene_pbr_clustered_resolve"
src=(SHADERS/"black_scene_pbr_resolve.frag").read_text()
src=src.replace("} scene;", """} scene;
layout(std430,set=0,binding=8) readonly buffer LightRecords { vec4 records[]; };
layout(std430,set=0,binding=9) readonly buffer LightGrid { uint grid[]; };
bool locateEdge(uint base,uint n,float v,out uint cell){
    if(isnan(v)||isinf(v)||v<uintBitsToFloat(grid[base])||
       v>uintBitsToFloat(grid[base+n]))return false;
    uint lo=0u,hi=n;
    while(lo+1u<hi){
        uint mid=lo+(hi-lo)/2u;
        if(v<uintBitsToFloat(grid[base+mid]))hi=mid;else lo=mid;
    }
    cell=lo;return true;
}
bool selectList(float distance,uint count,out uint first,out uint last){
    if(grid.length()<10||grid[0]!=0x314c4442u||grid[1]!=0u||grid[2]!=count||
       grid[9]<10u||grid[9]>uint(grid.length()))return false;
    uint nx=grid[3],ny=grid[4],nz=grid[5];
    if(nx==0u||ny==0u||nz==0u||nx>262144u/ny||nx*ny>262144u/nz)return false;
    uint offsets=13u+nx+ny+nz,indices=offsets+nx*ny*nz+1u;
    if(grid[6]!=offsets||grid[7]!=indices||indices>grid[9]||
       grid[8]!=grid[9]-indices)return false;
    vec2 ndc=gl_FragCoord.xy*scene.projection.zw*2.0-1.0;
    uint x,y,z;
    if(!locateEdge(10u,nx,ndc.x*length(scene.rightScale.xyz),x)||
       !locateEdge(11u+nx,ny,ndc.y*length(scene.upScale.xyz),y)||
       !locateEdge(12u+nx+ny,nz,distance,z))return false;
    uint c=(z*ny+y)*nx+x;
    first=grid[offsets+c];last=grid[offsets+c+1u];
    if(first>last||last>grid[8])return false;
    // The table is trusted CPU-generated data; defend selected ranges/IDs.
    uint prev=0u;
    for(uint i=first;i<last;++i){
        uint id=grid[indices+i];
        if(id>=count||(i>first&&id<=prev))return false;
        prev=id;
    }
    return true;
}""")
src=src.replace("    for(int i=0;i<int(scene.sunDirCount.w);++i){\n        vec4 pr=scene.lights[i*2],ci=scene.lights[i*2+1];", """    uint count=uint(records.length())/2u;
    uint first=0u,last=count;
    bool indexed=selectList(distance,count,first,last);
    if(!indexed){first=0u;last=count;}
    for(uint j=first;j<last;++j){
        uint i=indexed?grid[grid[7]+j]:j;
        vec4 pr=records[i*2u],ci=records[i*2u+1u];""")
assert "selectList(distance,count" in src and "scene.lights[i*2]" not in src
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
