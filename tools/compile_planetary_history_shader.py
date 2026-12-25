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
sources={};compute={}
for lang in ("Hlsl","Glsl"):
    src=re.search(r'kPlanetaryCached'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',clean,re.S).group(1)
    gl=lang=="Glsl";prefix="weather." if gl else "";v="vec3" if gl else "float3"
    noise=src[src.index("float cloudGradientNoise("):src.index("float cloudLightTransport(")]
    roots=src[src.index("bool planetaryRootsAt("):src.index("bool planetaryRoots(")].replace(prefix+"cloudInvRadiiPeak.x","F(meta[420])")
    decl=("#version 450\nlayout(local_size_x=64) in;\nlayout(std430,set=0,binding=0) readonly buffer Meta {uint meta[];};\nlayout(std430,set=0,binding=1) buffer History {uint history[];};\n#define F uintBitsToFloat\n#define U floatBitsToUint\n" if gl else "StructuredBuffer<uint> meta : register(t0);\nRWStructuredBuffer<uint> history : register(u0);\n#define F asfloat\n#define U asuint\n")
    body="""V get3(uint i){return V(F(meta[i]),F(meta[i+1u]),F(meta[i+2u]));}
MAIN {
    uint id=ID;
    if(id>=9216u)return;
    if(id==0u)for(uint j=0u;j<448u;++j)history[j]=meta[j];
    uint dst=448u+id*7u;
    history[dst+6u]=U(0.0);
    float nx=2.0*(float(id%128u)+0.5)/128.0-1.0,ny=1.0-2.0*(float(id/128u)+0.5)/72.0;
    V eye=get3(416u),offset=get3(424u);
    V ray=normalize(get3(8u)+get3(12u)*(nx*F(meta[11])*F(meta[15]))+get3(16u)*(ny*F(meta[11])));
    float R=F(meta[420]),alt=F(meta[428]),coverage=F(meta[431]),scale=F(meta[444]);
    if(!(R>=1000000.0&&R<=9000000.0&&scale>=1000.0&&scale<=1000000.0&&coverage>=0.0&&coverage<=0.45&&alt>F(meta[422])+100.0))return;
    float a,b,lo,hi,limit=F(meta[7]);
    if(planetaryRootsAt(eye,alt,ray,0.0,lo,hi)&&hi>0.0)limit=min(limit,max(0.0,lo));
    if(!planetaryRootsAt(eye,alt,ray,F(meta[422]),a,b))return;
    a=max(a,0.0);b=min(b,limit);
    if(planetaryRootsAt(eye,alt,ray,F(meta[421]),lo,hi))b=min(b,lo);
    if(!(b>a&&b<=100000.0))return;
    V p0=eye+ray*a,p1=eye+ray*b;
    // Publish geometry before the nested hash loops. FXC's cs_5_0
    // optimizer previously produced corrupt live-out endpoint values.
    // Radius remains zero on every rejected path.
    V relative0=ray*a,relative1=ray*b;
    history[dst]=U(relative0.x);history[dst+1u]=U(relative0.y);history[dst+2u]=U(relative0.z);
    history[dst+3u]=U(relative1.x);history[dst+4u]=U(relative1.y);history[dst+5u]=U(relative1.z);
    float radius=1000000.0;
    for(uint j=0u;j<64u;++j){
        V p=p0+(p1-p0)*((float(j)+0.5)/64.0);
        float r=length(p);if(!(r>=R))return;
        V q=(p*(R/r)-offset)/scale;
        if(!(length(q)<=1024.0))return;
        float pattern=0.7*cloudGradientNoise(q,1.0)+0.3*cloudGradientNoise(q,3.0);
        float margin=1.0-coverage-pattern-0.005;
        if(!(margin>0.0))return;
        radius=min(radius,margin*scale/12.8);
    }
    history[dst+6u]=U(max(0.0,radius-4.0));
}
""".replace("MAIN","void main()" if gl else "[numthreads(64,1,1)]\nvoid main(uint3 tid:SV_DispatchThreadID)").replace("ID;","gl_GlobalInvocationID.x;" if gl else "tid.x;").replace("V ",v+" ").replace("V(",v+"(")
    if not gl:
        # Raw byte-address writes make the packed uint ABI explicit on D3D.
        decl=decl.replace("RWStructuredBuffer<uint> history","RWByteAddressBuffer history")
        body=body.replace("history[j]=meta[j]","history.Store(j*4u,meta[j])")
        body=body.replace("history[dst+6u]=U(0.0)","history.Store((dst+6u)*4u,U(0.0))")
        body=body.replace("history[dst]=U(relative0.x);history[dst+1u]=U(relative0.y);history[dst+2u]=U(relative0.z);","history.Store3(dst*4u,U(relative0));")
        body=body.replace("history[dst+3u]=U(relative1.x);history[dst+4u]=U(relative1.y);history[dst+5u]=U(relative1.z);","history.Store3((dst+3u)*4u,U(relative1));")
        body=body.replace("history[dst+6u]=U(max(0.0,radius-4.0))","history.Store((dst+6u)*4u,U(max(0.0,radius-4.0)))")
        assert "history[" not in body
    compute[lang]=decl+noise+roots+body
    i=src.index("float heightIntegral(")
    src=src[:i]+("layout(std430,set=0,binding=12) readonly buffer History {uint history[];};\n" if gl else "StructuredBuffer<uint> history : register(t12);\n")+src[i:]
    helper="""V old3(uint i){return V(F(history[i]),F(history[i+1u]),F(history[i+2u]));}
bool emptyInterval(V ray,float a,float b,bool sky,out uint reason){
    reason=1u;
    if(!sky||b<=a||b>100000.0)return false;
    reason=2u;
    if(F(history[420])!=PcloudInvRadiiPeak.x||F(history[431])!=PcloudMax.w)return false;
    // Form differences in the old camera frame before measuring length.
    // Keep HLSL arithmetic precise to prevent reassociation at planet scale.
    PRECISE V eyeDelta=PcloudCenterActive.xyz-old3(416u);
    PRECISE V p0=eyeDelta+ray*a,p1=eyeDelta+ray*b;
    PRECISE V delta=p0+(p1-p0)*0.5;
    float z=dot(delta,old3(8u));
    reason=3u;if(!(z>0.0))return false;
    float x=dot(delta,old3(12u))/(z*F(history[11])*F(history[15]));
    float y=dot(delta,old3(16u))/(z*F(history[11]));
    reason=4u;if(!(abs(x)<1.0&&abs(y)<1.0))return false;
    uint ix=min(uint((x+1.0)*64.0),127u),iy=min(uint((1.0-y)*36.0),71u);
    uint i=448u+(iy*128u+ix)*7u;
    float radius=F(history[i+6u]);
    reason=5u;if(!(radius>0.0))return false;
    float wind=length(PcloudMinExtinction.xyz-old3(424u));
    PRECISE V d0=p0-old3(i),d1=p1-old3(i+3u);
    float displacement=max(length(d0),length(d1));
    reason=6u;
    if(!(wind+4.0<radius))return false;
    reason=7u;
    if(!(displacement+wind+4.0<radius))return false;
    reason=8u;return true;
}
""".replace("PRECISE ","" if gl else "precise ").replace("V ",v+" ").replace("V(",v+"(").replace("Pcloud",prefix+"cloud")
    i=src.index("bool planetaryInterval(");src=src[:i]+helper+src[i:]
    src=src.replace("float residualLimit,inout float T","float residualLimit,bool sky,inout uint visited,inout uint accepted,inout uint reason,inout float T")
    anchor="    float ds=(b-a)/float(samples);"
    assert src.count(anchor)==1
    # Explicit split outside the march: D3D's ternary previously had no
    # measurable benefit. Preserve every fog step and its operation order.
    loop="" if gl else "[loop] "
    branch="" if gl else "[branch] "
    src=src.replace(anchor,anchor+("""
    ++visited;
    BRANCHif(emptyInterval(ray,a,b,sky,reason)){
        ++accepted;
        LOOPfor(int i=0;i<samples;++i){
            float left=a+float(i)*ds,right=a+float(i+1)*ds;
            jointSegment(jointFogTau(ray,left,right),0.0,PCLOUD.rgb,T,scatter);
        }
        return false;
    }""".replace("BRANCH",branch).replace("LOOP",loop).replace("PCLOUD",prefix+"cloudSource")))
    src=src.replace("float path,"+v+" hdr)","float path,"+v+" hdr,bool sky,inout uint visited,inout uint accepted,inout uint reason)").replace("residualLimit,T,scatter)","residualLimit,sky,visited,accepted,reason,T,scatter)")
    call=("vec4" if gl else "float4")+" transport=planetaryWeather(ray,path,sceneSample.rgb);"
    assert src.count(call)==1
    src=src.replace(call,"uint visited=0u,accepted=0u,reason=0u;\n    "+call.replace("sceneSample.rgb)","sceneSample.rgb,sky,visited,accepted,reason)"))
    # Readback-only diagnostics: integer code is exactly representable in
    # FP16; never use these diagnostic captures for ordinary alpha parity.
    src=src.replace("transport.rgb+transport.a*sceneSample.rgb,1)","transport.rgb+transport.a*sceneSample.rgb,("+prefix+"cloudDetail.z>=16.0)?float((sky?0u:16u)+4u*visited+accepted+32u*reason):1.0)")
    sources[lang]=src
stem="black_cloud_planetary_history"
header="#pragma once\nnamespace black::horizon::shaders {\n"+"".join('inline constexpr char kPlanetaryHistory'+k+'[]=R"BH('+v+')BH";\n' for k,v in sources.items())+"}\n"
header=header[:-2]+"".join('inline constexpr char kPlanetaryHistoryBuild'+k+'[]=R"BH('+v+')BH";\n' for k,v in compute.items())+"}\n"
with tempfile.TemporaryDirectory() as temp:
    a=Path(temp)/"cached.frag";b=Path(temp)/"cached.spv"
    a.write_text(sources["Glsl"],encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
    data=b.read_bytes()
outputs={SHADERS/(stem+"_sources.h"):header.encode(),SHADERS/(stem+".frag"):sources["Glsl"].encode(),SHADERS/(stem+"_frag.spv"):data,SHADERS/("generated/"+stem+"_frag.h"):generated_header(data).encode()}
with tempfile.TemporaryDirectory() as temp:
    a=Path(temp)/"history.comp";b=Path(temp)/"history.spv"
    a.write_text(compute["Glsl"],encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=comp",str(a),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
    data=b.read_bytes()
outputs.update({SHADERS/(stem+".comp"):compute["Glsl"].encode(),SHADERS/(stem+"_comp.spv"):data,SHADERS/("generated/"+stem+"_comp.h"):generated_header(data).encode()})
for path,data in outputs.items():
    if args.write:path.write_bytes(data)
    elif not output_matches(path,data):raise SystemExit("Stale shader "+str(path))
print(stem,"synchronized")
