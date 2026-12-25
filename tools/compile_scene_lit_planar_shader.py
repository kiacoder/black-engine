"""Reuse deferred world-space GI and shared shadow maps in the reflected camera."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
gi=(SHADERS/"black_scene_pbr_gi_resolve.frag").read_text()
helper=gi[gi.index("layout(std430,binding=13)"):gi.index("void main(){")]
local=gi[gi.index("float localVisibility("):gi.index("vec3 shadePbr(")]
sun="""layout(binding=10) uniform sampler2D sunDepth;
layout(binding=11) uniform sampler2D pointDepth;
layout(binding=8) uniform sampler2D emissionTex;
layout(std140,binding=14) uniform SunMap {vec4 unusedCamera[5];mat4 shadowMatrix;vec4 params;mat4 farMatrix;vec4 farParams;} shadow;
float reflectedSun(vec3 world,vec3 gn){
    mat4 matrix=shadow.shadowMatrix;vec4 policy=shadow.params;
    vec3 q=(matrix*vec4(world,1)).xyz;
    vec2 uv=vec2(q.x,-q.y)*.5+.5;
    ivec2 size=ivec2(textureSize(sunDepth,0).y);ivec2 pageOffset=ivec2(0);
    if(shadow.farParams.y>.5&&(any(lessThan(uv,vec2(0)))||any(greaterThanEqual(uv,vec2(1)))||q.z<0||q.z>1)){
        matrix=shadow.farMatrix;policy=vec4(shadow.farParams.x,shadow.params.yz,shadow.farParams.w);
        q=(matrix*vec4(world,1)).xyz;uv=vec2(q.x,-q.y)*.5+.5;pageOffset.x=size.x;
    }
    if(any(lessThan(uv,vec2(0)))||any(greaterThanEqual(uv,vec2(1)))||q.z<0||q.z>1)return 1;
    vec2 t=uv*vec2(size)-.5;ivec2 origin=ivec2(floor(t))-1;
    vec2 f=fract(t);
    vec4 wx=vec4(1-f.x,2-f.x,1+f.x,f.x),wy=vec4(1-f.y,2-f.y,1+f.y,f.y);
    // Analytic receiver-plane slope in orthographic shadow coordinates.
    mat3 m=mat3(matrix);
    vec3 pn=transpose(inverse(m))*gn;
    vec2 grad=abs(pn.z)>1e-6?(-pn.xy/pn.z)*vec2(2,-2)/vec2(size):vec2(0);
    if(any(isnan(grad))||any(isinf(grad)))grad=vec2(0);
    float vis=0;
    for(int y=0;y<4;++y)for(int x=0;x<4;++x){
        ivec2 p=origin+ivec2(x,y);
        float stored=1;
        if(all(greaterThanEqual(p,ivec2(0)))&&all(lessThan(p,size)))stored=texelFetch(sunDepth,p+pageOffset,0).r;
        float correction=clamp(dot(grad,vec2(p)-t),-policy.w,policy.w);
        vis+=wx[x]*wy[y]*(q.z+correction-policy.x<=stored?1:0);
    }
    return vis/16;
}
"""
for variant in ("geometric","mapped"):
    name="black_scene_lit_planar_"+variant
    src=(SHADERS/("black_scene_planar_"+variant+".frag")).read_text()
    src=src.replace("    vec4 alpha; // cutoff,mask,unused,unused","    vec4 alpha; // cutoff,mask,unused,unused\n    vec4 emission;")
    src=src.replace("    vec4 planar; // plane X and receiver-side sign","    vec4 planar; // plane X and receiver-side sign\n    vec4 sky[6];\n    vec4 giPolicy;\n    vec4 areaPolicy;")
    src=src.replace("vec3 shadePbr(",sun+helper+local+"vec3 shadePbr(")
    src=src.replace("vec3 ray,float distance){","vec3 ray,float distance,vec3 gn,float leaf){")
    src=src.replace("vec3 sum=evalBrdf(base,metal,n,rough,v,scene.sunDirCount.xyz,scene.sunColorLux.rgb*scene.sunColorLux.w);","""vec3 incoming=scene.sunColorLux.rgb*scene.sunColorLux.w;
    vec3 sum=(evalBrdf(base,metal,n,rough,v,scene.sunDirCount.xyz,incoming)*(1.0-leaf)+base*(1.0-metal)*incoming*(leaf*max(dot(-n,scene.sunDirCount.xyz),0.0)/3.141592653589793))*reflectedSun(pos,gn);""")
    src=src.replace("sum+=evalBrdf(base,metal,n,rough,v,delta*inversesqrt(d2),ci.rgb*(ci.w*falloff*falloff/max(d2,0.01)));","if(dot(n,delta)<=0||ci.w<=0)continue;\n        sum+=evalBrdf(base,metal,n,rough,v,delta*inversesqrt(d2),ci.rgb*(ci.w*falloff*falloff/max(d2,0.01)))*localVisibility(uint(i),-delta,pr.w,gn,0u);")
    # Zero angular contribution is exact for finite inputs; skip before shadow sampling.
    src=src.replace("if(dot(n,delta)<=0.0||ci.w<=0.0)continue;","if(dot(n,delta)<=0.0||ci.w<=0.0||(scene.giPolicy.z>0.0&&delta.y<=0.0))continue;")
    src=src.replace("if(dot(n,delta)<=0||ci.w<=0)continue;","if(dot(n,delta)<=0||ci.w<=0||(scene.giPolicy.z>0.0&&delta.y<=0.0))continue;")
    src=src.replace("ci.rgb*(ci.w*falloff*falloff/max(d2,0.01))","ci.rgb*(ci.w*falloff*falloff*(scene.giPolicy.z>0.0?max(delta.y*inversesqrt(d2),0.0):1.0)/max(d2+scene.giPolicy.z*scene.giPolicy.z,0.01))")
    src=src.replace("        if(dot(n,delta)<=0||ci.w<=0","        if(scene.areaPolicy.x>.5){sum+=localLight(uint(i),pr,ci,pos,base,metal,n,rough,v,gn,falloff);continue;}\n        if(dot(n,delta)<=0||ci.w<=0")
    old="result=vec4(shadePbr(a.rgb,metal,n,rough,cameraRay(),distance),distance);"
    assert old in src
    src=src.replace(old,"""vec3 gn=normalize(fragNormal);
    if(dot(gn,n)<0)gn=-gn;
    float leaf=scene.giPolicy.x>.5&&(params.alpha.z>1.5||(params.alpha.z>.5&&fragUv.x>=.375))?params.alpha.w:0.0;
    vec3 indirect=scene.giPolicy.x>.5?giWorldBounce(world,n,gn,a.rgb,metal)+mix(outdoorSky(world,n,a.rgb,metal),outdoorSky(world,-n,a.rgb,metal),leaf):vec3(0);
    result=vec4(shadePbr(a.rgb,metal,n,rough,cameraRay(),distance,gn,leaf)+indirect+texture(emissionTex,fragUv).rgb*params.emission.rgb,distance);""")
    depth=src[:src.index("void main(){")]+"""void main(){
    vec4 a=texture(albedoTexture,fragUv)*params.baseFactor;
    if(params.alpha.y>0.5 && a.a<params.alpha.x)discard;
    float distance=1.0/gl_FragCoord.w;
    vec3 world=scene.eye.xyz+cameraRay()*distance;
    if(scene.planar.y*(world.x-scene.planar.x)<.01)discard;
    result=vec4(0);
}
"""
    early=src.replace("#version 450","#version 450\nlayout(early_fragment_tests) in;")
    # Same read-only SSBO descriptor, two compatible views. Only the aligned
    # geometry prefix is addressed as uvec4; scalar variable tables unchanged.
    vector=early
    def once(a,b):
        global vector
        assert vector.count(a)==1,a
        vector=vector.replace(a,b)
    once("layout(std430,binding=13) readonly buffer GiWorldField {uint giField[];};","layout(std430,binding=13) readonly buffer GiWorldField {uint giField[];};\nlayout(std430,binding=13) readonly buffer GeometryAlias {uvec4 geometry[];};")
    once("vec3 giLoad3(uint p){return vec3(F(giField[16u+p]),F(giField[16u+p+1u]),F(giField[16u+p+2u]));}","vec3 giLoad3(uint p){return uintBitsToFloat(geometry[(16u+p)/4u].xyz);}")
    once("""        uint a=4u+n*12u,c=giField[16u+a+7u],escape=giField[16u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,inv,parallel,0.0,distance)){n=escape;continue;}""","""        uint a=4u+n*12u,v=(16u+a)/4u;
        uvec4 lo=geometry[v],hi=geometry[v+1u];
        uint c=hi.w,escape=giField[16u+a+8u];
        if(!giBoxHit(uintBitsToFloat(lo.xyz),uintBitsToFloat(hi.xyz),o,inv,parallel,0.0,distance)){n=escape;continue;}""")
    once("""        uint a=4u+giField[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,inv,parallel,0.0,distance))continue;
        uint c=giField[16u+a+7u];""","""        uint a=4u+giField[data+i]*12u,v=(16u+a)/4u;
        uvec4 lo=geometry[v],hi=geometry[v+1u];
        if(!giBoxHit(uintBitsToFloat(lo.xyz),uintBitsToFloat(hi.xyz),o,inv,parallel,0.0,distance))continue;
        uint c=hi.w;""")
    assert vector.count("uint b=giField[18u]+(giField[16u+a+3u]+j)*12u;")==2
    vector=vector.replace("uint b=giField[18u]+(giField[16u+a+3u]+j)*12u;","uint b=giField[18u]+(lo.w+j)*12u;")
    # V50: preserve the entire direct numerator and leaf transmission.
    # A finite zero RGB contribution cannot change when multiplied by visibility.
    direct="    vec3 sum=(evalBrdf(base,metal,n,rough,v,scene.sunDirCount.xyz,incoming)*(1.0-leaf)+base*(1.0-metal)*incoming*(leaf*max(dot(-n,scene.sunDirCount.xyz),0.0)/3.141592653589793))*reflectedSun(pos,gn);"
    assert early.count(direct)==1
    zero=early.replace(direct,direct.replace("vec3 sum=(", "vec3 sum=(").replace("*reflectedSun(pos,gn);",";")+"\n    if(any(notEqual(sum,vec3(0))))sum*=reflectedSun(pos,gn);\n    if(dot(n,v)<=0.0)return sum;")
    # V52: resolve exact cached-list metadata before computing a normalized ray.
    # Sentinel dispatch still precedes narrow-list override. Empty lists consume
    # zero traversal budget and return clear; no visibility approximation.
    empty=early
    def empty_once(a,b):
        global empty
        assert empty.count(a)==1,a
        empty=empty.replace(a,b)
    empty_once("uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,uint narrowEntry,inout uint nt,inout uint tt){\n    bvec3 parallel=equal(d,vec3(0));vec3 inv=1.0/mix(d,vec3(1),parallel);","uint giCachedSegment(vec3 o,vec3 delta,float bias,uint cellRay,uint maskStart,uint maskCount,uint narrowEntry,inout uint nt,inout uint tt){")
    empty_once("    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);","    if(count==0xffffffffu){float distance=length(delta);if(!(distance>bias))return 0u;return giSegment(o,delta/distance,distance,nt,tt);}")
    empty_once("    for(uint i=0u;i<count;++i){\n        if(nt>=giField[6u])return 2u;","    if(count==0u)return 0u;\n    float distance=length(delta);if(!(distance>bias))return 0u;\n    vec3 d=delta/distance;\n    bvec3 parallel=equal(d,vec3(0));vec3 inv=1.0/mix(d,vec3(1),parallel);\n    for(uint i=0u;i<count;++i){\n        if(nt>=giField[6u])return 2u;")
    empty_once("""            float dist=length(delta);
            if(dist>bias){
                uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*giField[5u],subDims.x*subDims.y*subDims.z,narrowBase==0xffffffffu?narrowBase:narrowBase+2u*k,nt,tt);
                if(state==2u){unresolvedWeight+=w;continue;}
                if(state==1u)continue;
            }""","""            uint state=giCachedSegment(rayOrigin,delta,bias,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*giField[5u],subDims.x*subDims.y*subDims.z,narrowBase==0xffffffffu?narrowBase:narrowBase+2u*k,nt,tt);
            if(state==2u){unresolvedWeight+=w;continue;}
            if(state==1u)continue;""")
    for name,src in ((name,src),(name+"_depth",depth),(name+"_equal",early),(name+"_vector_equal",vector),(name+"_zero_equal",zero),(name+"_empty_equal",empty)):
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
