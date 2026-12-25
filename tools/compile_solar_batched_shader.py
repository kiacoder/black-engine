"""Generate and verify BC017 live cache receiver from the clean reference."""
from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
parser=argparse.ArgumentParser()
m=parser.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=parser.parse_args()
clean=(SHADERS/"black_cloud_planetary_cached_sources.h").read_text()
sources={}
for lang in ("Hlsl","Glsl"):
    src=re.search(r'kPlanetaryCached'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',clean,re.S).group(1)
    gl=lang=="Glsl";v="vec3" if gl else "float3";v4="vec4" if gl else "float4";u4="uvec4" if gl else "uint4"
    # Hash four independent lattice corners at a time, preserving each
    # original gradient evaluation and scalar accumulation order.
    helper="""V4 gradientPlane(IV cell,V f,V u,int z){
    U4 h=(U4(uint(cell.x),uint(cell.x+1),uint(cell.x),uint(cell.x+1))*73856093u)^
         (U4(uint(cell.y),uint(cell.y),uint(cell.y+1),uint(cell.y+1))*19349663u)^
         (uint(cell.z+z)*83492791u);
    h^=h>>16;h*=0x7feb352du;h^=h>>15;
    U4 g=h&15u;
    V4 dx=V4(f.x,f.x-1.0,f.x,f.x-1.0);
    V4 dy=V4(f.y,f.y,f.y-1.0,f.y-1.0);
    V4 dz=V4(f.z-float(z),f.z-float(z),f.z-float(z),f.z-float(z));
    V4 a=SELECTA;
    V4 b=SELECTB;
    a=SIGNA;b=SIGNB;
    return (a+b)*V4(1.0-u.x,u.x,1.0-u.x,u.x)*V4(1.0-u.y,1.0-u.y,u.y,u.y)*(z!=0?u.z:1.0-u.z);
}
float cloudGradientNoise(V q,float scale){
    V p=q*scale+17.0;
    IV cell=IV(floor(p));
    V f=p-V(cell);
    V u=f*f*f*(f*(f*6.0-15.0)+10.0);
    V4 a=gradientPlane(cell,f,u,0),b=gradientPlane(cell,f,u,1);
    float sum=0.0;
    sum+=a.x;sum+=a.y;sum+=a.z;sum+=a.w;
    sum+=b.x;sum+=b.y;sum+=b.z;sum+=b.w;
    return clamp(0.5+0.5*sum,0.0,1.0);
}
"""
    if gl:
        pairs={"SELECTA":"mix(dy,dx,lessThan(g,U4(8u)))",
               "SELECTB":"mix(mix(dz,dx,equal(g&13u,U4(12u))),dy,lessThan(g,U4(4u)))",
               "SIGNA":"mix(a,-a,notEqual(g&1u,U4(0u)))",
               "SIGNB":"mix(b,-b,notEqual(g&2u,U4(0u)))"}
    else:
        pairs={"SELECTA":"g<8u?dx:dy","SELECTB":"g<4u?dy:((g&13u)==12u?dx:dz)","SIGNA":"(g&1u)!=0u?-a:a","SIGNB":"(g&2u)!=0u?-b:b"}
    for k,val in pairs.items():helper=helper.replace(k,val)
    helper=helper.replace("IV","ivec3" if gl else "int3").replace("V4",v4).replace("U4",u4).replace("V ",v+" ").replace("V(",v+"(")
    a=src.index("float cloudGradientNoise(");b=src.index("float cloudLightTransport(",a)
    src=src[:a]+helper+src[b:]
    sources[lang]=src
stem="black_cloud_planetary_batched"
header="#pragma once\nnamespace black::horizon::shaders {\n"+"".join('inline constexpr char kPlanetaryBatched'+k+'[]=R"BH('+v+')BH";\n' for k,v in sources.items())+"}\n"
with tempfile.TemporaryDirectory() as temp:
    a=Path(temp)/"cached.frag";b=Path(temp)/"cached.spv"
    a.write_text(sources["Glsl"],encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
    data=b.read_bytes()
outputs={SHADERS/(stem+"_sources.h"):header.encode(),SHADERS/(stem+".frag"):sources["Glsl"].encode(),SHADERS/(stem+"_frag.spv"):data,SHADERS/("generated/"+stem+"_frag.h"):generated_header(data).encode()}
for path,data in outputs.items():
    if args.write:path.write_bytes(data)
    elif not output_matches(path,data):raise SystemExit("Stale shader "+str(path))
print(stem,"synchronized")
