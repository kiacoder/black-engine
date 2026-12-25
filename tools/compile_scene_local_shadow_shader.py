"""Generate static authored-light atlas resolve, preserving V6.2 control."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
name="black_scene_pbr_local_shadow_resolve"
src=(SHADERS/"black_scene_pbr_shadow_resolve.frag").read_text()
src=src.replace("layout(binding=10) uniform sampler2D visibilityTex;","layout(binding=10) uniform sampler2D visibilityTex;\nlayout(binding=11) uniform sampler2D pointDepth;")
# Fixed static atlas ABI: 16 lights maximum, 6 guarded faces each, 12x8.
helper="""float localVisibility(uint id,vec3 q,float radius,vec3 gn){
    const float nearZ=.1,guard=1.015625;
    const int tile=260;
    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(id>=16u||z<nearZ||radius<=nearZ)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u),slot=id*6u+f;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 center=(0.5+vec2(p.x,-p.y)/(2.0*z*guard))*float(tile)-0.5;
    ivec2 origin=ivec2(floor(center)),base=ivec2(int(slot%12u),int(slot/12u))*tile;
    float depth=radius/(radius-nearZ)*(1.0-nearZ/z);
    vec2 grad=vec2(0);
    float planeDistance=dot(gn,q);
    if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
        vec2 pn;
        if(f==0u)pn=vec2(-gn.z,gn.y);else if(f==1u)pn=vec2(gn.z,gn.y);
        else if(f==2u)pn=vec2(gn.x,-gn.z);else if(f==3u)pn=vec2(gn.x,gn.z);
        else if(f==4u)pn=gn.xy;else pn=vec2(-gn.x,gn.y);
        grad=-radius/(radius-nearZ)*nearZ*2.0*guard*vec2(pn.x,-pn.y)/(planeDistance*float(tile));
    }
    vec2 t=fract(center);float visibility=0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0),ivec2(tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        float corrected=depth+clamp(dot(grad,vec2(tap)-center),-.002,.002)-.00035;
        visibility+=w*(corrected<=texelFetch(pointDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
"""
src=src.replace("vec3 shadePbr(",helper+"vec3 shadePbr(")
src=src.replace("vec3 ray,float distance){","vec3 ray,float distance,vec3 gn){")
src=src.replace("sum+=evalBrdf(base,metal,n,rough,v,delta*inversesqrt(d2),ci.rgb*(ci.w*falloff*falloff/max(d2,0.01)));","if(dot(n,delta)<=0.0||ci.w<=0.0)continue;\n        sum+=evalBrdf(base,metal,n,rough,v,delta*inversesqrt(d2),ci.rgb*(ci.w*falloff*falloff/max(d2,0.01)))*localVisibility(i,-delta,pr.w,gn);")
src=src.replace("    if(d>=1.0){result=vec4(0);return;}\n    float distance=scene.projection.y/(d-scene.projection.x);","""    float distance=scene.projection.y/((d<1.0?d:0.999999)-scene.projection.x);
    vec3 pos=scene.eye.xyz+cameraRay()*distance;
    vec3 dx=dFdx(pos),dy=dFdy(pos);
    float dz=max(abs(dFdx(distance)),abs(dFdy(distance)));
    vec3 gn=cross(dx,dy);
    if(dz>max(.04,distance*.025)||dot(gn,gn)<1e-14)gn=vec3(0);
    else gn=normalize(gn);
    if(d>=1.0){result=vec4(0);return;}""")
src=src.replace("cameraRay(),distance),distance);","cameraRay(),distance,gn),distance);")
assert "localVisibility(i,-delta" in src and "distance,gn)" in src
with tempfile.TemporaryDirectory() as tmp:
    f=Path(tmp)/"source.frag";b=Path(tmp)/"shader.spv";f.write_text(src,encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(f),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True);data=b.read_bytes()
for path,content in {SHADERS/(name+".frag"):src.encode(),SHADERS/(name+"_frag.spv"):data,
    SHADERS/("generated/"+name+"_frag.h"):generated_header(data).encode(),
    SHADERS/("generated/"+name+"_source.h"):('R"BH('+src+')BH"\n').encode()}.items():
    if args.write:path.write_bytes(content)
    elif not output_matches(path,content):raise SystemExit("stale "+str(path))
print(name,len(data),"bytes validated")
