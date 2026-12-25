"""Separate opaque emissive material raster and deferred consumer."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
raster="""#version 450
layout(location=2) in vec2 fragUv;
layout(binding=3) uniform sampler2D albedoTexture;
layout(binding=4) uniform sampler2D emissiveTexture;
layout(std140,binding=5) uniform Material {
 vec4 baseFactor;
 vec4 material;
 vec4 alpha;
 vec4 emission;
} params;
layout(location=0) out vec4 result;
void main(){
 if(params.alpha.y>0.5 && texture(albedoTexture,fragUv).a*params.baseFactor.a<params.alpha.x)discard;
 float leaf=(params.alpha.z>1.5||(params.alpha.z>.5&&fragUv.x>=.375))?params.alpha.w:0.0;
 result=vec4(texture(emissiveTexture,fragUv).rgb*params.emission.rgb,1.0+leaf);
}
"""
resolve=(SHADERS/"black_scene_pbr_local_shadow_resolve.frag").read_text()
resolve=resolve.replace("layout(binding=11) uniform sampler2D pointDepth;","layout(binding=11) uniform sampler2D pointDepth;\nlayout(binding=12) uniform sampler2D emissionTex;")
old="cameraRay(),distance,gn),distance);"
assert resolve.count(old)==1
resolve=resolve.replace(old,"cameraRay(),distance,gn)+texelFetch(emissionTex,pixel,0).rgb,distance);")
for name,src in (("black_scene_emissive_raster",raster),("black_scene_pbr_emissive_resolve",resolve)):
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
