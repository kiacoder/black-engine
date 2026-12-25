"""Generate oriented-chart GI resolve variant; direct BRDF and fallback unchanged."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");a=p.parse_args()
name="black_scene_pbr_gi_oriented_resolve"
src=(SHADERS/"black_scene_pbr_gi_resolve.frag").read_text()
def replace(old,new):
    global src
    assert src.count(old)==1,old
    src=src.replace(old,new)
replace("layout(binding=12) uniform sampler2D emissionTex;","layout(binding=12) uniform sampler2D emissionTex;\nlayout(binding=14) uniform sampler2D rasterPlaneTex;")
replace("vec3 giWorldBounce(",'''bool giOrientedSurface(vec3 world,vec3 gn,vec3 normal,out vec3 energy){
    uint start=giField[1u];
    if(giField[start]!=0x42534733u)return false;
    uint b=start+giField[start+1u];
    if(b+16u>giField.length()||giField[b]!=0x424f4731u)return false;
    if(any(lessThan(world,giWorldRead(b+8u)-vec3(.0002)))||
       any(greaterThan(world,giWorldRead(b+11u)+vec3(.0002))))return false;
    float best=1.e10;uint chosen=0xffffffffu;vec2 coord=vec2(0);
    for(uint i=0u;i<giField[b+2u];++i){
        uint p=b+16u+16u*i;
        vec3 o=giWorldRead(p),u=giWorldRead(p+3u),v=giWorldRead(p+6u),n=giWorldRead(p+9u);
        if(dot(gn,n)<.9995||dot(normal,n)<.90)continue;
        vec3 d=world-o;float dist=abs(dot(d,n));
        if(dist>.00015||dist>=best)continue;
        vec2 len=vec2(length(u),length(v));
        vec2 uv=vec2(dot(d,u),dot(d,v))/(len*len);
        vec2 tol=vec2(.0001)/len;
        if(any(lessThan(uv,-tol))||any(greaterThan(uv,vec2(1)+tol)))continue;
        best=dist;chosen=p;coord=clamp(uv,vec2(0),vec2(1));
    }
    if(chosen==0xffffffffu)return false;
    uvec2 size=uvec2(giField[chosen+12u],giField[chosen+13u]);
    vec2 q=coord*vec2(size-uvec2(1));uvec2 a=uvec2(q),c=min(a+uvec2(1),size-uvec2(1));
    vec2 f=fract(q);uint data=b+giField[chosen+14u];energy=vec3(0);
    for(uint axis=0u;axis<3u;++axis){
        uint face=axis*2u+(normal[axis]<0.0?1u:0u);
        uint l=data+3u*face;
        vec3 e00=giWorldRead(l+18u*(a.y*size.x+a.x));
        vec3 e10=giWorldRead(l+18u*(a.y*size.x+c.x));
        vec3 e01=giWorldRead(l+18u*(c.y*size.x+a.x));
        vec3 e11=giWorldRead(l+18u*(c.y*size.x+c.x));
        energy+=mix(mix(e00,e10,f.x),mix(e01,e11,f.x),f.y)*(normal[axis]*normal[axis]);
    }
    return true;
}
vec3 giWorldBounce(''')
replace("    if(scene.giPolicy.x>0.5)indirect=giWorldBounce(pos,normal,g,a.rgb,a.a)+mix(outdoorSky(pos,normal,a.rgb,a.a),outdoorSky(pos,-normal,a.rgb,a.a),leaf);",'''    if(scene.giPolicy.x>0.5){
        vec4 slopes=texelFetch(rasterPlaneTex,pixel,0);
        vec3 primitive=vec3(0);
        if(slopes.w>.5&&!any(isnan(slopes))&&!any(isinf(slopes))){
            vec2 zder=-distance*(slopes.xy*(1.0/1024.0))/(d-scene.projection.x);
            vec3 X=ray*zder.x+stepX*distance,Y=ray*zder.y+stepY*distance;
            vec3 crossN=cross(X,Y);
            if(!any(isnan(crossN))&&!any(isinf(crossN))&&dot(crossN,crossN)>1.e-14){
                primitive=normalize(crossN);if(dot(primitive,normal)<0)primitive=-primitive;
            }
        }
        vec3 oriented;
        if(dot(primitive,primitive)>.5&&giOrientedSurface(pos,primitive,normal,oriented))
            indirect=oriented*a.rgb*((1.0-a.a)/3.14159265358979323846);
        else indirect=giWorldBounce(pos,normal,g,a.rgb,a.a);
        indirect+=mix(outdoorSky(pos,normal,a.rgb,a.a),outdoorSky(pos,-normal,a.rgb,a.a),leaf);
    }''')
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
