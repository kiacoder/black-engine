"""Generate clipped planar reflection controls and a thin-glass planar resolve."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
sources={}
for variant in ("geometric","mapped"):
    src=(SHADERS/f"black_scene_pbr_forward_{variant}.frag").read_text()
    old="vec4 lights[32]; // position/radius, color/intensity"
    assert old in src
    src=src.replace(old,old+"\n    vec4 planar; // plane X and receiver-side sign")
    old="    float distance=1.0/gl_FragCoord.w;"
    assert old in src
    src=src.replace(old,old+"\n    vec3 world=scene.eye.xyz+cameraRay()*distance;\n    if(scene.planar.y*(world.x-scene.planar.x)<.01)discard;")
    sources[f"black_scene_planar_{variant}"]=src
src=(SHADERS/"black_scene_glass_resolve.frag").read_text()
src=src.replace("layout(binding=3) uniform sampler2D glassDepth;","layout(binding=3) uniform sampler2D glassDepth;\nlayout(binding=4) uniform sampler2D planarHdr;")
src=src.replace(" vec4 eye,rightScale,upScale,forwardDir,projection;"," vec4 eye,rightScale,upScale,forwardDir,projection;\n vec4 sunDirCount,sunColorLux,lights[32],planar,sky[6],giPolicy;")
old=" if(traceReflection(origin+n*.02,reflect(-v,n),nr.w,reflected))reflection=reflected;"
assert old in src
src=src.replace(old,""" if(abs(origin.x-scene.planar.x)<.015&&abs(n.x)>.99){
    // The proper reflected camera has its horizontal axis reversed.
    // Depth-tested planar image supplies geometry outside the original view.
    vec2 uv=gl_FragCoord.xy*scene.projection.zw;
    uv.x=1.0-uv.x;
    vec2 texel=1.0/vec2(textureSize(planarHdr,0));
    vec4 p=texture(planarHdr,uv);
    if(p.a>0.0){
        vec3 sum=p.rgb;float weight=1.0;
        for(int i=0;i<4;++i){
            vec2 off=i==0?vec2(1,0):i==1?vec2(-1,0):i==2?vec2(0,1):vec2(0,-1);
            vec4 s=texture(planarHdr,clamp(uv+off*texel*(.5+nr.w*3.0),texel*.5,1.0-texel*.5));
            if(s.a>0.0&&abs(s.a-p.a)<max(.12,p.a*.04)){sum+=s.rgb;weight+=1.0;}
        }
        reflection=sum/weight;
    }else if(scene.giPolicy.w>0.5)reflection=p.rgb;
 }else if(traceReflection(origin+n*.02,reflect(-v,n),nr.w,reflected))reflection=reflected;""")
sources["black_scene_glass_planar_resolve"]=src
for name,src in sources.items():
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
