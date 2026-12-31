"""V31/V32: generate live queue shaders from the exact fine-cache resolve source."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();g=p.add_mutually_exclusive_group(required=True)
g.add_argument("--write",action="store_true");g.add_argument("--check",action="store_true");a=p.parse_args()
s=(SHADERS/"black_scene_pbr_gi_fallback_fine_resolve.frag").read_text()
def replace(t,old,new):
    if t.count(old)!=1:raise ValueError(old)
    return t.replace(old,new)
start=s.index("vec3 giWorldBounce(")
domain=s[s.index("    vec3 origin=giWorldRead(8u)",start):s.index("    vec3 energy=vec3(0,0,0);",start)]
domain=domain.replace("return vec3(0,0,0);","return;")
# Receiver prepass only changes outputs after the original chart selection and domain check.
pre=replace(s,"layout(location=0) out vec4 result;","layout(location=0) out vec4 result;\nlayout(location=1) out vec4 receiverNormal;")
i=pre.index("    vec3 energy=vec3(0,0,0);",pre.index("vec3 giWorldBounce("))
j=pre.index("\n}\n",i)
pre=pre[:i]+"    result=vec4(world,1);receiverNormal=vec4(geometricNormal,1);return vec3(0);"+pre[j:]
pre=replace(pre,"void main(){","void main(){\n    result=vec4(0);receiverNormal=vec4(0);")
pre=replace(pre,"    result=vec4(shadePbr(a.rgb,a.a,normal,n.w,cameraRay(),distance,gn,leaf)+em.rgb+indirect,distance);","    // Receiver outputs are written only by regional GI.")
# Only opt-in resolve consumes cache. Full bitwise receiver identity guard.
resolve=replace(s,"layout(location=0) out vec4 result;","layout(location=0) out vec4 result;\nlayout(std430,binding=15) readonly buffer QueueResult{uint queueResult[];};")
resolve=replace(resolve,"    uint nt=0u,tt=0u;\n    // Continuous", """    uint nt=0u,tt=0u;
    uint qid=uint(gl_FragCoord.y)*uint(textureSize(depthTex,0).x)+uint(gl_FragCoord.x);
    uint pixels=uint(textureSize(depthTex,0).x)*uint(textureSize(depthTex,0).y);
    uint slot=queueResult[qid];
    uvec4 qa=uvec4(0),qb=uvec4(0);
    if(slot>0u&&slot<=(queueResult.length()-pixels)/8u){
        uint a=pixels+(slot-1u)*8u;
        qa=uvec4(queueResult[a],queueResult[a+1u],queueResult[a+2u],queueResult[a+3u]);
        qb=uvec4(queueResult[a+4u],queueResult[a+5u],queueResult[a+6u],queueResult[a+7u]);
    }
    bool reuse=(qa.w>>16u)==0x4251u && all(equal(qa.xyz,floatBitsToUint(world))) && all(equal(qb.xyz,floatBitsToUint(geometricNormal)));
    // Continuous""")
needle="                uint state=giCachedSegment("
i=resolve.index(needle,resolve.index("vec3 giWorldBounce("))
j=resolve.index(";",i)
resolve=resolve[:i]+resolve[i:j].replace("uint state=giCachedSegment(","uint state=reuse?((qa.w>>(2u*k))&3u):giCachedSegment(")+resolve[j:]
# Real compute stages: reset, classify, prefix, scatter and indirect trace.
head="#version 450\nlayout(local_size_x=64) in;\n"
field="layout(std430,binding=0) readonly buffer Field{uint giField[];};\n"
positions="layout(std430,binding=1) readonly buffer Positions{vec4 positions[];};\n"
normals="layout(std430,binding=2) readonly buffer Normals{vec4 normals[];};\n"
common=s[s.index("#define F(x)"):s.index("float giSupportVisibility(")].replace("scene.giPolicy.x<1.5","true")
common+="\nvec3 giWorldRead(uint p){return vec3(F(giField[p]),F(giField[p+1u]),F(giField[p+2u]));}\n"
# In classification the domain may return early; key and result cleared before it.
reset=head+"""layout(std430,binding=0) buffer Histogram{uint hist[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i<hist.length())hist[i]=0u;}
"""
classify=head+field+positions+normals+"""layout(std430,binding=3) buffer Keys{uint keys[];};
layout(std430,binding=4) buffer Histogram{uint hist[];};
layout(std430,binding=5) buffer Result{uint results[];};
"""+common+"""
void main(){
 uint id=gl_GlobalInvocationID.x;if(id>=positions.length())return;
 keys[id]=0xffffffffu;results[id]=0u;
 if(positions[id].w!=1.0)return;
 vec3 world=positions[id].xyz,geometricNormal=normals[id].xyz;
"""+domain+"""
 uint idx=(si.z*subDims.y+si.y)*subDims.x+si.x,mask=start+96u*giField[5u];
 uint table=mask+subDims.x*subDims.y*subDims.z,full=0u,cost=0u,unknown=0u;
 for(uint k=0u;k<8u;++k){
  float wx=(k&1u)!=0u?f.x:1.0-f.x,wy=(k&2u)!=0u?f.y:1.0-f.y,wz=(k&4u)!=0u?f.z:1.0-f.z;
  if(wx*wy*wz<=0.0||((cert>>(2u*k))&3u)!=0u)continue;
  ++unknown;uint ray=idx*8u+k,entry=table+2u*ray,count=giField[entry+1u];
  if(count==0xffffffffu){++full;continue;}
  uint base=giField[giField.length()-1u],rid=giField[base+8u+ray];
  if(rid!=0u)count=giField[base+8u+giField[base+2u]+16u*(rid-1u)+2u*fineChild+1u];
  cost+=count;
 }
 if(unknown==0u)return;
 uint key=(full*8u+min(cost/32u,7u))*32u+(idx&31u);
 keys[id]=key;atomicAdd(hist[key],1u);
}
"""
prefix="""#version 450
layout(local_size_x=1) in;
layout(std430,binding=0) buffer Histogram{uint hist[];};
layout(std430,binding=1) buffer Queue{uint ids[];};
layout(std430,binding=2) buffer Args{uint args[];};
void main(){uint total=0u;for(uint i=0u;i<hist.length();++i){uint n=hist[i];hist[i]=total;total+=n;}
 ids[1]=total;ids[0]=total<=ids.length()-2u?total:0u;args[0]=(ids[0]+31u)/32u;args[1]=1u;args[2]=1u;}
"""
scatter=head+"""layout(std430,binding=0) readonly buffer Keys{uint keys[];};
layout(std430,binding=1) buffer Histogram{uint hist[];};
layout(std430,binding=2) buffer Queue{uint ids[];};
void main(){uint id=gl_GlobalInvocationID.x;if(id>=keys.length())return;uint k=keys[id];
 if(k>=hist.length()||ids[0]==0u)return;uint j=atomicAdd(hist[k],1u);if(j<ids[0]&&j+2u<ids.length())ids[j+2u]=id;}
"""
trace=head.replace("64","32")+field+positions+normals+"""layout(std430,binding=3) readonly buffer Queue{uint ids[];};
layout(std430,binding=4) buffer Result{uint results[];};
"""+common+"""
void main(){
 uint i=gl_GlobalInvocationID.x;if(i>=ids[0]||i+2u>=ids.length()||i>=(results.length()-positions.length())/8u)return;
 uint id=ids[i+2u];if(id>=positions.length()||positions[id].w!=1.0)return;
 vec3 world=positions[id].xyz,geometricNormal=normals[id].xyz;
"""+domain+"""
 uint nt=0u,tt=0u,states=0u,calls=0u;
 for(uint k=0u;k<8u;++k){
  uvec3 corner=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
  float wx=(k&1u)!=0u?f.x:1.0-f.x,wy=(k&2u)!=0u?f.y:1.0-f.y,wz=(k&4u)!=0u?f.z:1.0-f.z;
  float w=wx*wy*wz;if(w<=0.0)continue;
  uint visibility=(cert>>(2u*k))&3u;
  if(visibility==0u){
   vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
   float dist=length(delta);
   if(dist>bias){
    uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*giField[5u],subDims.x*subDims.y*subDims.z,narrowBase==0xffffffffu?narrowBase:narrowBase+2u*k,fineChild,nt,tt);
    states|=state<<(2u*k);++calls;
   }
  }
 }
 uint a=positions.length()+i*8u;uvec3 wbits=floatBitsToUint(world),nbits=floatBitsToUint(geometricNormal);
 results[a]=wbits.x;results[a+1u]=wbits.y;results[a+2u]=wbits.z;results[a+3u]=0x42510000u|states;
 results[a+4u]=nbits.x;results[a+5u]=nbits.y;results[a+6u]=nbits.z;results[a+7u]=calls;
 results[id]=i+1u;
}
"""
stages=[("receiver","frag",pre),("resolve","frag",resolve),("reset","comp",reset),("classify","comp",classify),("prefix","comp",prefix),("scatter","comp",scatter),("trace","comp",trace)]
# Samplerless texture reads preserve RGBA32F receiver bits and avoid both copies.
def direct(src):
    src=replace(src,"#version 450\n","#version 450\n#extension GL_EXT_samplerless_texture_functions : require\n")
    src=replace(src,positions,"layout(binding=1) uniform texture2D positions;\n")
    src=replace(src,normals,"layout(binding=2) uniform texture2D normals;\n")
    src=src.replace("positions.length()","uint(textureSize(positions,0).x*textureSize(positions,0).y)")
    src=src.replace("positions[id]","texelFetch(positions,ivec2(int(id)%textureSize(positions,0).x,int(id)/textureSize(positions,0).x),0)")
    src=src.replace("normals[id]","texelFetch(normals,ivec2(int(id)%textureSize(normals,0).x,int(id)/textureSize(normals,0).x),0)")
    return src
stages.extend([("direct_classify","comp",direct(classify)),("direct_trace","comp",direct(trace))])
# V35 separate, opt-in shadow-bias candidate. Retain legacy bias for
# invalid/grazing normals and clipped receiver-plane corrections.
bias=replace(s,"        corrected-=bias;","""        float rawSlope=dot(grad,vec2(tap)-center);
        if(dot(gn,gn)>.5&&abs(planeDistance)>=slopeThreshold&&abs(rawSlope)<=.002){
            float A=radius/(radius-nearZ);
            float tapZ=A*nearZ/max(A-corrected,1.e-6);
            float metric=max(0.0,A*nearZ*(1.0/max(nearZ,tapZ-.005)-1.0/tapZ));
            bias=min(bias,metric);
        }
        corrected-=bias;""")
stages.append(("bias_cap","frag",bias))
# V38: reconstruct the receiver from the original G-buffer in compute.
# Use the same scalar expressions and chart predicates as the raster receiver.
camera=s[s.index("layout(set=0,binding=7,std140) uniform CameraLights"):s.index("layout(std430,set=0,binding=8)")]
camera=camera.replace("binding=7,std140) uniform","binding=6,std140) uniform")
images="""layout(binding=1) uniform texture2D depthTex;
layout(binding=2) uniform texture2D normalTex;
layout(binding=7) uniform texture2D albedoTex;
layout(binding=8) uniform texture2D rasterPlaneTex;
"""
ray=s[s.index("vec3 cameraRay()"):s.index("vec3 evalBrdf(")]
ray=ray.replace("cameraRay()","cameraRay(ivec2 pixel)").replace("gl_FragCoord.xy","(vec2(pixel)+vec2(.5))")
charts=s[s.index("bool giSurfaceEnergy("):s.index("vec3 giWorldBounce(")]
body=pre[pre.index("    float d=texelFetch(depthTex,pixel,0).r;",pre.index("void main(){")):pre.index("        indirect+=mix(outdoorSky",pre.index("void main(){"))]
body=body.replace("cameraRay()","cameraRay(pixel)")
body=replace(body,"    if(d>=1.0){result=vec4(0);return;}","    if(d>=1.0)return false;")
i=body.index("    vec4 em=texelFetch(emissionTex");j=body.index("        uint orientedBase",i)
body=body[:i]+"    if(scene.giPolicy.x<=.5)return false;\n"+body[j:]
i=body.index("        if(dot(primitive,primitive)>.5&&giOrientedSurface")
body=body[:i]+"""    if(dot(primitive,primitive)>.5&&giOrientedSurface(pos,primitive,normal,orientedBase,candidates,oriented))return false;
    if(dot(primitive,primitive)>.5&&giTriangleEnergy(triangleBase,pos,primitive,normal,oriented))return false;
    if(a.a>=.999||dot(a.rgb,a.rgb)<=3e-12)return false;
    if(scene.giPolicy.w>2.5&&giSurfaceEnergy(pos,g,normal,oriented))return false;
    world=pos;geometricNormal=g;return true;
}
"""
# Only classify pays for chart selection; trace receives the same-frame list.
# Reject out-of-domain receivers before fetching paired derivatives.
body=replace(body,"    if(d>=1.0)return false;\n","")
body=replace(body,"    float d=texelFetch(depthTex,pixel,0).r;","    float d=texelFetch(depthTex,pixel,0).r;if(d>=1.0)return false;")
geometryBody=body[:body.index("    if(scene.giPolicy.x<=.5)")]+ "    world=pos;geometricNormal=g;return true;\n}\n"
geometryBody=replace(geometryBody,"vec4 a=texelFetch(albedoTex,pixel,0),n=texelFetch(normalTex,pixel,0);","vec4 n=texelFetch(normalTex,pixel,0);")
body=replace(body,"    vec3 pos=scene.eye.xyz+cameraRay(pixel)*distance;","""    vec3 pos=scene.eye.xyz+cameraRay(pixel)*distance;
    vec3 gridOrigin=giWorldRead(8u),gridSpacing=giWorldRead(12u);
    uint packedDims=giField[15u];uvec3 gridDims=uvec3(packedDims&255u,(packedDims>>8u)&255u,(packedDims>>16u)&255u);
    vec3 uvw=(pos-gridOrigin)/gridSpacing,edge=vec3(.03)/gridSpacing;
    if(any(lessThan(uvw,-edge))||any(greaterThan(uvw,vec3(gridDims-uvec3(1))+edge)))return false;""")
receiver=ray+charts+"bool reconstruct(ivec2 pixel,out vec3 world,out vec3 geometricNormal){\n"+body
traceReceiver=ray+"bool reconstruct(ivec2 pixel,out vec3 world,out vec3 geometricNormal){\n"+geometryBody
def fused(src,tracing=False):
    src=replace(src,"#version 450\n","#version 450\n#extension GL_EXT_samplerless_texture_functions : require\n")
    src=replace(src,positions+normals,(images[:images.index("layout(binding=7)")] if tracing else images)+camera)
    src=src.replace("positions.length()","uint(textureSize(depthTex,0).x*textureSize(depthTex,0).y)")
    src=replace(src,"void main(){",(traceReceiver if tracing else receiver)+"\nvoid main(){")
    src=src.replace("||positions[id].w!=1.0","")
    src=src.replace(" if(positions[id].w!=1.0)return;\n","")
    src=replace(src," vec3 world=positions[id].xyz,geometricNormal=normals[id].xyz;"," vec3 world,geometricNormal;if(!reconstruct(ivec2(int(id)%textureSize(depthTex,0).x,int(id)/textureSize(depthTex,0).x),world,geometricNormal))return;")
    return src
stages.extend([("fused_classify","comp",fused(classify)),("fused_trace","comp",fused(trace,True))])
# V40 bounded one-workgroup exclusive scan. Each lane owns nine consecutive
# counters, scans its local segment then participates in a shared 256-lane scan.
parallelPrefix="""#version 450
layout(local_size_x=256) in;
layout(std430,binding=0) buffer Histogram{uint hist[];};
layout(std430,binding=1) buffer Queue{uint ids[];};
layout(std430,binding=2) buffer Args{uint args[];};
shared uint sums[256];
// Saturation is associative for nonnegative uint values and prevents a
// wrapped total from admitting an invalid queue after overflows.
uint saturatingAdd(uint a,uint b){return b>0xffffffffu-a?0xffffffffu:a+b;}
void main(){
 if(any(notEqual(gl_WorkGroupID,uvec3(0u))))return;
 uint lane=gl_LocalInvocationID.x,base=lane*9u;
 uint queueWords=uint(ids.length()),argWords=uint(args.length());
 // The compact classifier ABI is exactly 2304 bins. A mismatched range
 // cannot safely be scanned or traced; clear any available dispatch header.
 // This branch is uniform across the workgroup before the first barrier.
 if(uint(hist.length())!=2304u||queueWords<2u||argWords<3u){
  if(lane==0u){
   if(queueWords>0u)ids[0]=0u;
   if(queueWords>1u)ids[1]=0u;
   if(argWords>0u)args[0]=0u;
   if(argWords>1u)args[1]=1u;
   if(argWords>2u)args[2]=1u;
  }
  return;
 }
 uint localPrefix[9];uint total=0u;
 for(uint j=0u;j<9u;++j){localPrefix[j]=total;total=saturatingAdd(total,hist[base+j]);}
 sums[lane]=total;barrier();
 for(uint stride=1u;stride<256u;stride*=2u){
  uint add=lane>=stride?sums[lane-stride]:0u;
  barrier();sums[lane]=saturatingAdd(sums[lane],add);barrier();
 }
 uint offset=lane==0u?0u:sums[lane-1u];
 for(uint j=0u;j<9u;++j)hist[base+j]=saturatingAdd(offset,localPrefix[j]);
 if(lane==255u){
  uint n=sums[lane],capacity=queueWords-2u;
  // Preserve the existing all-or-nothing queue contract: a truncated
  // prefix would otherwise invalidate scatter bucket offsets/trace slots.
  ids[1]=n;ids[0]=n<=capacity?n:0u;
  args[0]=ids[0]/32u+(ids[0]%32u!=0u?1u:0u);args[1]=1u;args[2]=1u;
 }
}
"""
# Temporary map phase: zero is inactive, bucket+1 otherwise. Scatter clears the
# map before any trace publishes its slot; overflow therefore leaves it zero.
compactClassify=fused(classify)
compactClassify=replace(compactClassify,"layout(std430,binding=3) buffer Keys{uint keys[];};\n","")
compactClassify=replace(compactClassify,"layout(std430,binding=5) buffer Result{uint results[];};","layout(std430,binding=3) buffer Result{uint results[];};")
compactClassify=replace(compactClassify," keys[id]=0xffffffffu;results[id]=0u;"," results[id]=0u;")
compactClassify=replace(compactClassify," keys[id]=key;atomicAdd(hist[key],1u);"," results[id]=key+1u;atomicAdd(hist[key],1u);")
compactScatter="""#version 450
layout(local_size_x=64) in;
layout(std430,binding=0) buffer Result{uint results[];};
layout(std430,binding=1) buffer Histogram{uint hist[];};
layout(std430,binding=2) buffer Queue{uint ids[];};
void main(){
 if(gl_GlobalInvocationID.y!=0u||gl_GlobalInvocationID.z!=0u)return;
 uint id=gl_GlobalInvocationID.x;
 uint resultWords=uint(results.length()),queueWords=uint(ids.length());
 // Keep the three-buffer ABI. Derive the exact pixel extent only after
 // proving the two-word header and eight-word-per-slot reserve fit.
 if(queueWords<2u)return;
 uint capacity=queueWords-2u;
 if(capacity>resultWords/8u)return;
 uint accepted=ids[0];
 if(accepted>capacity)return;
 uint pixels=resultWords-8u*capacity;
 if(id>=pixels)return;
 uint key=results[id];results[id]=0u;
 if(key==0u||key>uint(hist.length())||accepted==0u)return;
 uint j=atomicAdd(hist[key-1u],1u);
 // j+2 cannot wrap because the validated capacity is queueWords-2.
 if(j<accepted&&j<capacity)ids[j+2u]=id;
}
"""
stages.extend([("parallel_prefix","comp",parallelPrefix),("compact_classify","comp",compactClassify),("compact_scatter","comp",compactScatter)])
# V42 weighted pre-traversal ordering; identical membership and ray budgets.
weightedClassify=replace(compactClassify,"uint key=(full*8u+min(cost/32u,7u))*32u+(idx&31u);","uint key=min((full*256u+cost)/32u,71u)*32u+(idx&31u);")
stages.append(("weighted_classify","comp",weightedClassify))
# V44 aliases the already validated 16-byte-aligned geometry prefix.
# Scalar field addresses remain unchanged for variable-length tables.
vectorTrace=fused(trace,True)
vectorTrace=replace(vectorTrace,"#define F(x) uintBitsToFloat(x)","layout(std430,binding=7) readonly buffer Geometry{uvec4 geometry[];};\n#define F(x) uintBitsToFloat(x)")
vectorTrace=replace(vectorTrace,"vec3 giLoad3(uint p){return vec3(F(giField[16u+p]),F(giField[16u+p+1u]),F(giField[16u+p+2u]));}","vec3 giLoad3(uint p){return uintBitsToFloat(geometry[(16u+p)/4u].xyz);}")
vectorTrace=replace(vectorTrace,"""        uint a=4u+n*12u,c=giField[16u+a+7u],escape=giField[16u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,inv,parallel,0.0,distance)){n=escape;continue;}""","""        uint a=4u+n*12u;
        uint v=(16u+a)/4u;
        uvec4 lo=geometry[v],hi=geometry[v+1u];
        uint c=hi.w,escape=giField[16u+a+8u];
        if(!giBoxHit(uintBitsToFloat(lo.xyz),uintBitsToFloat(hi.xyz),o,inv,parallel,0.0,distance)){n=escape;continue;}""")
vectorTrace=replace(vectorTrace,"giField[16u+a+3u]+j","lo.w+j") if vectorTrace.count("giField[16u+a+3u]+j")==1 else vectorTrace.replace("giField[16u+a+3u]+j","lo.w+j",1)
vectorTrace=replace(vectorTrace,"""        uint a=4u+giField[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,inv,parallel,0.0,distance))continue;
        uint c=giField[16u+a+7u];""","""        uint a=4u+giField[data+i]*12u;
        uint v=(16u+a)/4u;
        uvec4 lo=geometry[v],hi=geometry[v+1u];
        if(!giBoxHit(uintBitsToFloat(lo.xyz),uintBitsToFloat(hi.xyz),o,inv,parallel,0.0,distance))continue;
        uint c=hi.w;""")
vectorTrace=replace(vectorTrace,"giField[16u+a+3u]+j","lo.w+j")
stages.append(("vector_trace","comp",vectorTrace))
for name,stage,src in stages:
    name="black_bvg_live_queue_"+name
    with tempfile.TemporaryDirectory() as t:
        f=Path(t)/("shader."+stage);b=Path(t)/"shader.spv";f.write_text(src,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage="+stage,str(f),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True);data=b.read_bytes()
    outputs={SHADERS/(name+"."+stage):src.encode(),SHADERS/(name+"_"+stage+".spv"):data,
      SHADERS/("generated/"+name+"_"+stage+".h"):generated_header(data).encode(),
      SHADERS/("generated/"+name+"_source.h"):('R"BH('+src+')BH"\n').encode()}
    for f,v in outputs.items():
        if a.write:f.write_bytes(v)
        elif not output_matches(f,v):raise SystemExit("stale "+str(f))
    print(name,len(data),"bytes validated")
