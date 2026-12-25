"""Generate isolated compute replay from the existing fine-cache traversal functions."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();g=p.add_mutually_exclusive_group(required=True)
g.add_argument("--write",action="store_true");g.add_argument("--check",action="store_true");a=p.parse_args()
name="black_bvg_queue_replay"
s=(SHADERS/"black_scene_pbr_gi_fallback_fine_resolve.frag").read_text()
s=s[s.index("#define F(x)"):s.index("float giSupportVisibility(")]
s=s.replace("scene.giPolicy.x<1.5","true")
src="""#version 450
layout(local_size_x=32) in;
layout(std430,binding=0) readonly buffer Field{uint giField[];};
layout(std430,binding=1) readonly buffer Receivers{vec4 receivers[];};
layout(std430,binding=2) readonly buffer Queue{uint ids[];};
layout(std430,binding=3) writeonly buffer Result{uvec4 results[];};
"""+s+"""
void main(){
 uint i=gl_GlobalInvocationID.x;if(i>=ids.length())return;
 uint id=ids[i];if(id>=results.length())return;
 vec3 world=receivers[id*2u].xyz,normal=receivers[id*2u+1u].xyz;
 vec3 origin=giLoad3(0u); // overwritten from field header
 origin=vec3(F(giField[8]),F(giField[9]),F(giField[10]));
 vec3 spacing=vec3(F(giField[12]),F(giField[13]),F(giField[14]));
 uint packed=giField[15];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
 vec3 u=(world-origin)/spacing;
 bool edge=any(lessThan(u,vec3(0)))||any(greaterThan(u,vec3(dims-1u)));
 u=clamp(u,vec3(0),vec3(dims-1u));uvec3 cell=min(uvec3(u),dims-2u);
 vec3 f=u-vec3(cell);uvec3 sub=min(uvec3(f*8.0),uvec3(7));
 uvec3 sd=(dims-1u)*8u,si=cell*8u+sub;
 uvec3 octant=min(uvec3(clamp(f*8.0-vec3(sub),vec3(0),vec3(1))*2.0),uvec3(1));
 uint child=octant.x+2u*octant.y+4u*octant.z;
 uint idx=(si.z*sd.y+si.y)*sd.x+si.x,mask=giField[4]+96u*giField[5];
 uint cert=edge?0u:giField[mask+idx];
 float bias=F(giField[11]);vec3 rayOrigin=world+normalize(normal)*bias;
 uint nt=0u,tt=0u,states=0u,calls=0u;
 for(uint k=0u;k<8u;++k){
  uvec3 bits=uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
  vec3 weight=mix(1.0-f,f,notEqual(bits,uvec3(0)));
  uint v=(cert>>(2u*k))&3u;
  if(weight.x*weight.y*weight.z<=0.0){states|=3u<<(2u*k);continue;}
  uint state=v==2u?1u:0u;
  if(v==0u){vec3 delta=origin+spacing*vec3(cell+bits)-rayOrigin;float dist=length(delta);
   if(dist>bias){++calls;state=giCachedSegment(rayOrigin,delta/dist,dist,idx*8u+k,mask,sd.x*sd.y*sd.z,0xffffffffu,child,nt,tt);}
  }
  states|=state<<(2u*k);
 }
 results[id]=uvec4(nt,tt,states,calls);
}
"""
with tempfile.TemporaryDirectory() as t:
    f=Path(t)/"replay.comp";b=Path(t)/"replay.spv";f.write_text(src,encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=comp",str(f),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True);data=b.read_bytes()
outputs={SHADERS/(name+".comp"):src.encode(),SHADERS/(name+"_comp.spv"):data,
 SHADERS/("generated/"+name+"_comp.h"):generated_header(data).encode(),
 SHADERS/(name+"_sources.h"):('#pragma once\nnamespace black::horizon::shaders {\ninline constexpr char kBvgQueueReplayGlsl[]=R"BH('+src+')BH";\n}\n').encode()}
for f,v in outputs.items():
    if a.write:f.write_bytes(v)
    elif not output_matches(f,v):raise SystemExit("stale "+str(f))
print(name,len(data),"bytes validated")
