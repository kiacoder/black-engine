"""Generate bounded barycentric triangle GI resolve variant."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");a=p.parse_args()
name="black_scene_pbr_gi_triangle_resolve"
src=(SHADERS/"black_scene_pbr_gi_oriented_grid_early_resolve.frag").read_text()
def replace(old,new):
    global src
    assert src.count(old)==1,old
    src=src.replace(old,new)
replace("vec3 giWorldBounce(", """uint giTriangleBase(vec3 world){
    uint b=giField[1u];
    if(giField[b]!=0x42534733u)return 0u;
    b+=giField[b+1u];
    if(giField[b]!=0x424f4731u)return 0u;
    b+=giField[b+1u];
    if(giField[b]!=0x4f474931u)return 0u;
    b+=giField[b+1u];
    if(b+16u>giField.length()||giField[b]!=0x42544731u)return 0u;
    if(any(lessThan(world,giWorldRead(b+8u)-vec3(.0002)))||
       any(greaterThan(world,giWorldRead(b+11u)+vec3(.0002))))return 0u;
    return b;
}
uint giTriangleIndex(uint n,uvec2 p){return p.y*(n+1u)-p.y*(p.y+1u)/2u+p.y+p.x;}
bool giTriangleEnergy(uint b,vec3 world,vec3 gn,vec3 normal,out vec3 energy){
    if(b==0u)return false;
    float best=1.e10;uint chosen=0xffffffffu;vec2 coord=vec2(0);
    for(uint i=0u;i<giField[b+2u];++i){
        uint p=b+16u+16u*i;
        vec3 o=giWorldRead(p),u=giWorldRead(p+3u),v=giWorldRead(p+6u),n=giWorldRead(p+9u);
        if(dot(gn,n)<.9995||dot(normal,n)<.80)continue;
        vec3 d=world-o;float dist=abs(dot(d,n));
        if(dist>.00015||dist>=best)continue;
        float area=dot(cross(u,v),n);
        vec2 uv=vec2(dot(cross(d,v),n),dot(cross(u,d),n))/area;
        // Tight physical barycentric edge tolerance, no rectangle extrapolation.
        vec3 tol=.00002*vec3(length(v),length(u),length(u-v))/area;
        if(uv.x< -tol.x||uv.y< -tol.y||uv.x+uv.y>1.0+tol.z)continue;
        uv=max(uv,vec2(0));uv/=max(1.0,uv.x+uv.y);
        best=dist;chosen=p;coord=uv;
    }
    if(chosen==0xffffffffu)return false;
    uint n=giField[chosen+12u],data=b+giField[chosen+13u];
    vec2 q=coord*float(n);uvec2 p=uvec2(floor(q));vec2 f=fract(q);
    uvec2 a=p,c=p,d=p;vec3 w=vec3(1,0,0);
    if(p.x+p.y<n){
        if(f.x+f.y<=1.0||p.x+p.y==n-1u){
            c=p+uvec2(1,0);d=p+uvec2(0,1);w=vec3(max(0.0,1.0-f.x-f.y),f.x,f.y);
        }else{
            a=p+uvec2(1,1);c=p+uvec2(1,0);d=p+uvec2(0,1);w=vec3(f.x+f.y-1.0,1.0-f.y,1.0-f.x);
        }
    }
    w/=dot(w,vec3(1));
    energy=vec3(0);
    for(uint axis=0u;axis<3u;++axis){
        uint face=axis*2u+(normal[axis]<0.0?1u:0u),l=data+3u*face;
        vec3 e=giWorldRead(l+18u*giTriangleIndex(n,a))*w.x+
               giWorldRead(l+18u*giTriangleIndex(n,c))*w.y+
               giWorldRead(l+18u*giTriangleIndex(n,d))*w.z;
        energy+=e*(normal[axis]*normal[axis]);
    }
    return true;
}
vec3 giWorldBounce(""")
replace("        if((candidates.x|candidates.y)!=0u){","        uint triangleBase=giTriangleBase(pos);\n        if((candidates.x|candidates.y)!=0u||triangleBase!=0u){")
replace("        else indirect=giWorldBounce(pos,normal,g,a.rgb,a.a);","        else if(dot(primitive,primitive)>.5&&giTriangleEnergy(triangleBase,pos,primitive,normal,oriented))\n            indirect=oriented*a.rgb*((1.0-a.a)/3.14159265358979323846);\n        else indirect=giWorldBounce(pos,normal,g,a.rgb,a.a);")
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
