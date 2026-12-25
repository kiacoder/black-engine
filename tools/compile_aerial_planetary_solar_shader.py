"""PR-ATM-04A: joint transport with the existing compact GPU solar volume."""
from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_aerial_planetary_shader import variant
from compile_planetary_reference_shader import extract
from compile_atmosphere_background_shader import SHADERS,find_tool,generated_header
def source(gl):
    s=variant(gl)
    lang="Glsl" if gl else "Hlsl"
    cached=re.search(r'kPlanetaryCached'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',(SHADERS/"black_cloud_planetary_cached_sources.h").read_text(),re.S).group(1)
    decl=("#define F uintBitsToFloat\nlayout(std430,set=0,binding=14) readonly buffer SolarOptical {uint solarOptical[];};\nlayout(std430,set=0,binding=15) readonly buffer SolarTable {uint solarTable[];};\n" if gl else
          "#define F asfloat\nStructuredBuffer<uint> solarOptical : register(t14);\nStructuredBuffer<uint> solarTable : register(t15);\n")
    funcs="".join(extract(cached,n) for n in ("solarColumn","solarCache","planetarySolarT"))
    if gl:funcs=funcs.replace("weather.","camera.")
    old=extract(s,"planetarySolarT")
    assert s.count(old)==1
    return s.replace(old,decl+funcs)
def sparse_source():
    s=source(True)
    density=extract(s,"planetaryDensityRadial")
    a="""    vec3 weatherPos=(pos*(R/radial)-offset)/scale;
    vec3 detailPos=(pos-offset)/scale;
    float pattern=0.7*cloudGradientNoise(weatherPos,1.0)+0.3*cloudGradientNoise(weatherPos,3.0);
    float mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));"""
    b="""    float mask=1.0;
    if(coverage<1.0){
        vec3 weatherPos=(pos*(R/radial)-offset)/scale;
        float pattern=0.7*cloudGradientNoise(weatherPos,1.0)+0.3*cloudGradientNoise(weatherPos,3.0);
        mask=smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
        if(mask==0.0)return 0.0;
    }
    vec3 detailPos=(pos-offset)/scale;"""
    assert density.count(a)==1 and s.count(density)==1
    return s.replace(density,density.replace(a,b))
def coherent_source():
    s=source(True)
    reference=(SHADERS/"black_cloud_planetary_coherent.frag").read_text()
    noise="struct NoiseCell { ivec3 cell; uint packed; bool valid; };"+chr(10)+extract(reference,"coherentNoise")
    density=extract(reference,"coherentDensity")
    noise=noise.replace("weather.","camera.")
    density=density.replace("weather.","camera.")
    anchor=extract(s,"planetaryDensityAt")
    assert s.count(anchor)==1
    s=s.replace(anchor,noise+chr(10)+density+chr(10)+anchor)
    solar=extract(s,"planetarySolarTau")
    old="        sum+=planetaryDensityAt(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t));"
    new="""        vec3 samplePos=pos+sun*t;
        float sampleAlt=planetaryAltitudeAt(pos,alt,sun,t);
        float radial=length(samplePos);
        sum+=coherentDensity(samplePos,sampleAlt,radial,c0,c1,c2);"""
    assert solar.count(old)==1
    solar=solar.replace("    float ds=(b-a)/float(samples),sum=0.0;","""    float ds=(b-a)/float(samples),sum=0.0;
    NoiseCell c0,c1,c2;
    c0.cell=c1.cell=c2.cell=ivec3(0,0,0);
    c0.packed=c1.packed=c2.packed=0u;
    c0.valid=c1.valid=c2.valid=false;""").replace(old,new)
    original=extract(s,"planetarySolarTau")
    s=s.replace(original,solar)
    interval=extract(s,"planetaryInterval")
    old="    for(int i=0;i<samples;++i){"
    new="""    NoiseCell c0,c1,c2;
    c0.cell=c1.cell=c2.cell=ivec3(0,0,0);
    c0.packed=c1.packed=c2.packed=0u;
    c0.valid=c1.valid=c2.valid=false;
    for(int i=0;i<samples;++i){"""
    assert interval.count(old)==1
    interval=interval.replace(old,new)
    old="        float tc=planetaryDensityAt(pos,alt)*camera.cloudMinExtinction.w*ds;"
    new="""        float radial=length(pos);
        float tc=coherentDensity(pos,alt,radial,c0,c1,c2)*camera.cloudMinExtinction.w*ds;"""
    assert interval.count(old)==1
    interval=interval.replace(old,new)
    original=extract(s,"planetaryInterval")
    s=s.replace(original,interval)
    anchor="    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));\n     for(int i=0;i<samples;++i){"
    caches="""    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    NoiseCell c0,c1,c2;
    c0.cell=c1.cell=c2.cell=ivec3(0,0,0);
    c0.packed=c1.packed=c2.packed=0u;
    c0.valid=c1.valid=c2.valid=false;
    for(int i=0;i<samples;++i){"""
    assert s.count(anchor)==1
    s=s.replace(anchor,caches)
    oldDensity="        float tc=planetaryDensityRadial(pos,alt,radial)*camera.cloudMinExtinction.w*ds;"
    newDensity="        float tc=coherentDensity(pos,alt,radial,c0,c1,c2)*camera.cloudMinExtinction.w*ds;"
    assert s.count(oldDensity)==1
    s=s.replace(oldDensity,newDensity)
    return s
def gradient_source():
    s=source(True)
    reference=(SHADERS/"black_cloud_planetary_shared.frag").read_text()
    noise=extract(reference,"cloudGradientNoise").replace("weather.","camera.")
    original=extract(s,"cloudGradientNoise")
    assert s.count(original)==1
    s=s.replace(original,noise)
    density=extract(reference,"planetaryDensityAt").replace("weather.","camera.")
    before="    float mask=1.0;\n    if(coverage<1.0){"
    after="    vec3 detailPos=(pos-offset)/scale;\n    float mask=1.0;\n    if(coverage<1.0){"
    assert density.count(before)==1
    density=density.replace(before,after)
    oldDetail="    }\n    vec3 detailPos=(pos-offset)/scale;\n    float vertical="
    newDetail="    }\n    float vertical="
    assert density.count(oldDetail)==1
    density=density.replace(oldDetail,newDetail)
    signature="float planetaryDensityAt(vec3 pos,float sampleAlt) {"
    assert density.count(signature)==1
    density=density.replace(signature,"float planetaryDensityRadial(vec3 pos,float sampleAlt,float radial) {")
    assert density.count("    float radial=length(pos);\n")==1
    density=density.replace("    float radial=length(pos);\n","")
    wrapper="float planetaryDensityAt(vec3 pos,float sampleAlt){return planetaryDensityRadial(pos,sampleAlt,length(pos));}"+chr(10)
    oldRadial=extract(s,"planetaryDensityRadial")
    oldAt=extract(s,"planetaryDensityAt")
    assert s.count(oldRadial)==1 and s.count(oldAt)==1
    s=s.replace(oldRadial,density)
    s=s.replace(oldAt,wrapper)
    binding="layout(set=0,binding=7) uniform sampler2D sceneDepth;"
    assert s.count(binding)==1
    return s.replace(binding,binding+chr(10)+"layout(set=0,binding=8) uniform sampler2D cloudDensityAtlas;")
def empty_source():
    s=gradient_source()
    reference=(SHADERS/"black_cloud_planetary_empty.frag").read_text()
    certified=extract(reference,"certifiedEmpty")
    density=extract(reference,"planetaryDensityAt").replace("weather.","camera.")
    mask="    float mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));"
    assert density.count(mask)==1
    density=density.replace(mask,mask+chr(10)+"    if(mask<=0.0)return 0.0;")
    signature="float planetaryDensityAt(vec3 pos,float sampleAlt) {"
    assert density.count(signature)==1
    density=density.replace(signature,"float planetaryDensityRadial(vec3 pos,float sampleAlt,float radial) {")
    assert density.count("    float radial=length(pos);\n")==1
    density=density.replace("    float radial=length(pos);\n","")
    wrapper="float planetaryDensityAt(vec3 pos,float sampleAlt){return planetaryDensityRadial(pos,sampleAlt,length(pos));}"+chr(10)
    decl="#define F uintBitsToFloat\nlayout(std430,set=0,binding=14) readonly buffer SolarOptical {uint solarOptical[];};\nlayout(std430,set=0,binding=15) readonly buffer SolarTable {uint solarTable[];};\n"
    assert s.count(decl)==1
    s=s.replace(decl,"")
    oldRadial=extract(s,"planetaryDensityRadial")
    oldAt=extract(s,"planetaryDensityAt")
    assert s.count(oldRadial)==1 and s.count(oldAt)==1
    s=s.replace(oldRadial,decl+certified+chr(10)+density)
    s=s.replace(oldAt,wrapper)
    return s
def opaque_source():
    s=source(True)
    def replace(a,b):
        nonlocal s
        assert s.count(a)==1,(a,s.count(a))
        s=s.replace(a,b)
    for signature in ("void combinedClear(", "void combinedCloud("):
        start=s.index(signature)
        end=s.index("    if(b<=a)return;",start)+len("    if(b<=a)return;")
        s=s[:end]+chr(10)+"    if(all(equal(T,vec3(0.0))))return;"+s[end:]
    replace("            combinedStep(ray,l,r,sky?r-l:ds,atmosphereEnd,0.0,vec3(0,0,0),T,scatter,weatherScatter);",
            "            combinedStep(ray,l,r,sky?r-l:ds,atmosphereEnd,0.0,vec3(0,0,0),T,scatter,weatherScatter);"+chr(10)+
            "            if(all(equal(T,vec3(0.0))))return;")
    replace("        combinedStep(ray,left,right,ds,atmosphereEnd,tc,source,T,scatter,weatherScatter);",
            "        combinedStep(ray,left,right,ds,atmosphereEnd,tc,source,T,scatter,weatherScatter);"+chr(10)+
            "        if(all(equal(T,vec3(0.0))))return;")
    return s
def replay_probe_source():
    # Diagnostic only: RGBA16F exactly represents each integer byte 0..255.
    # Read actual shader uniforms, input textures and selected pre-FP16 output.
    s=source(True)
    names=["fogDistance","fogSource","cameraForwardTan","cameraRightAspect","cameraUpSky","fogHeight","fogSun","fogSunDirection"]
    tail=["cloudCenterActive","cloudInvRadiiPeak","cloudMinExtinction","cloudMax","cloudSource","cloudSun","cloudSunDirectionAlbedo","cloudDetail"]
    atm=["radiiScaleHeights","rayleighScattering","mieScatteringPhase","mieExtinction","ozoneAbsorption","ozoneLayer","groundAlbedo","reserved"]
    light=["directionToLight","colorAndLux","ambientRadiance","parameters"]
    helper="""vec4 probeBytes(uint word){
    return vec4(uvec4(word,word>>8u,word>>16u,word>>24u)&255u);
}
float probeUniform(int word){
    int v=word/4,c=word%4;
"""
    for i,name in enumerate(names):helper+=f"    if(v=={i})return camera.{name}[c];\n"
    helper+="    if(v<104)return camera.fogLayers[v-8][c];\n"
    for i,name in enumerate(tail,104):helper+=f"    if(v=={i})return camera.{name}[c];\n"
    for i,name in enumerate(atm,112):helper+=f"    if(v=={i})return atmosphere.{name}[c];\n"
    for i,name in enumerate(light,120):helper+=f"    if(v=={i})return sceneLighting.{name}[c];\n"
    helper+="    return 0.0;\n}\n"
    # Each diagnostic row evaluates the same center-row pixel in the actual
    # main path, rather than reconstructing a separate ray for observation.
    fields=[
        ("inputDepth",1),("inputHDR",4),("uv",2),("ndc",2),
        ("ray",3),("distance",1),("boundary",1),("terminal",3),
        ("shell",4),("firstBounds",4),("firstExtinction",3),("firstSource",3),
        ("firstTau",3),("firstStepT",3),("firstScatter",3),("firstWeather",3),
        ("cloudBounds",4),("cloudExtinction",3),("cloudSource",3),
        ("cloudTau",3),("cloudStepT",3),("cloudScatter",3),("cloudWeather",3),
        ("finalT",3),("finalScatter",3),("finalWeather",3),("result",3),
        ("steps",1),("cloudSteps",1),
        ("samplePos",3),("radial",1),("altitude",1),("sun",3),("mu",1),
        ("rayleigh",3),("mie",3),("phaseR",1),("phaseM",1),
        ("transUv",2),("transValid",1),("transValue",3),
        ("multiUv",2),("multiValue",3),("directSource",3),("multiSource",3),
        ("rightScale",1),("upScale",1),("rightTerm",3),("upTerm",3),
        ("rayPartial",3),("rayRaw",3),("rayDot",1),("rayInv",1),
        ("sunDot",1),("sunInv",1),("rayleighExponent",1),("rayleighDensity",1),
        ("horizontalNdc",1),("tanHalfFov",1),("aspectRatio",1),("rightFirstMultiply",1),
        ("rightOtherGrouping",1),("rightZeroSign",1)]
    offsets={};count=0
    for name,n in fields:offsets[name]=count;count+=n
    assert count==139,count
    globals_="int probeRow=-1,probeSteps=0,probeCloudSteps=0;\nbool probeCloud=false;\nfloat probeWord=0.0;\n"
    def record(name,expr):
        offset=offsets[name];n=dict(fields)[name]
        return "\n".join(f"    if(probeRow=={offset+i})probeWord={f'({expr})[{i}]' if n>1 else expr};" for i in range(n))+"\n"
    def insert_after(anchor,code):
        nonlocal s
        assert s.count(anchor)==1,(anchor,s.count(anchor))
        s=s.replace(anchor,anchor+"\n"+code)
    # Globals are local to each fragment invocation. Only the requested word
    # is written; every row starts with a zero sentinel.
    s=s.replace("void mediumComponents(",globals_+"bool probeFirstSource=false;"+chr(10)+"void mediumComponents(",1)
    # Keep the original arithmetic grouping; split the source into its
    # observed constituents only in this diagnostic variant.
    trans=extract(s,"sunTransmittance")
    updated=trans.replace("    if (!transmittanceUv(position,sunDirection,uv))",
        "    bool valid=transmittanceUv(position,sunDirection,uv);"+chr(10)+
        "    if(probeFirstSource){"+record("transUv","uv")+record("transValid","valid?1.0:0.0")+"}"+chr(10)+
        "    if (!valid)")
    updated=updated.replace("    return clamp(textureLod(transmittanceLut,uv,0.0).rgb,0.0,1.0);",
        "    vec3 sampled=clamp(textureLod(transmittanceLut,uv,0.0).rgb,0.0,1.0);"+chr(10)+
        "    if(probeFirstSource){"+record("transValue","sampled")+"}"+chr(10)+"    return sampled;")
    assert updated!=trans and updated.count("probeFirstSource")==2
    s=s.replace(trans,updated,1)
    multi=extract(s,"multipleScattering")
    updated=multi.replace("""    return max(
        vec3(0.0),
        textureLod(multipleScatteringLut,uv,0.0).rgb);""",
        "    vec3 sampled=max(vec3(0.0),textureLod(multipleScatteringLut,uv,0.0).rgb);"+chr(10)+
        "    if(probeFirstSource){"+record("multiUv","uv")+record("multiValue","sampled")+"}"+chr(10)+"    return sampled;")
    assert updated!=multi
    s=s.replace(multi,updated,1)
    start=s.index("void mediumComponents("); medium=s[start:s.index(chr(10)+chr(125),start)+2]
    old="    float r=exp(-altitude/atmosphere.radiiScaleHeights.z);"
    assert medium.count(old)==1
    updated=medium.replace(old,"    float rayleighExponent=-altitude/atmosphere.radiiScaleHeights.z;\\n    float r=exp(rayleighExponent);\\n".replace("\\n",chr(10))+
        "    if(probeRow>=0&&probeSteps==0){"+record("rayleighExponent","rayleighExponent")+record("rayleighDensity","r")+"}")
    s=s.replace(medium,updated,1)
    # Scope replacements to combinedStep, not the legacy integrator.
    step=s[s.index("void combinedStep("):s.index("void combinedClear(")]
    updated=step.replace("        mediumComponents(altitude,r,m,extinction);",
        "        mediumComponents(altitude,r,m,extinction);"+chr(10)+
        "        if(probeRow>=0&&probeSteps==0){"+record("samplePos","pos")+record("radial","radial")+
        record("altitude","altitude")+record("rayleigh","r")+record("mie","m")+"}")
    old="""            source=sunTransmittance(pos,sun)*(r*rayleighPhase(mu)+m*miePhase(mu))+
                multipleScattering(altitude,dot(pos/max(1.0,radial),sun))*(r+m);"""
    assert updated.count(old)==1
    updated=updated.replace(old,"""            float pr=rayleighPhase(mu),pm=miePhase(mu);
            probeFirstSource=probeRow>=0&&probeSteps==0;
            vec3 direct=sunTransmittance(pos,sun)*(r*pr+m*pm);
            vec3 multiSource=multipleScattering(altitude,dot(pos/max(1.0,radial),sun))*(r+m);
            source=direct+multiSource;
            if(probeFirstSource){"""+record("sun","sun")+record("mu","mu")+record("phaseR","pr")+record("phaseM","pm")+
            record("directSource","direct")+record("multiSource","multiSource")+
            record("sunDot","dot(sceneLighting.directionToLight.xyz,sceneLighting.directionToLight.xyz)")+
            record("sunInv","inversesqrt(dot(sceneLighting.directionToLight.xyz,sceneLighting.directionToLight.xyz))")+"""}
            probeFirstSource=false;""")
    assert updated!=step
    s=s.replace(step,updated,1)
    insert_after("    weatherScatter+=T*(tf*camera.fogSource.rgb+tc*cloudLight)*weight;\n    T*=stepT;", """    if(probeRow>=0){
        if(probeSteps==0){
"""+record("firstBounds","vec4(left,right,atmDs,tf)")+record("firstExtinction","extinction")+record("firstSource","source")+record("firstTau","tau")+record("firstStepT","stepT")+record("firstScatter","scatter")+record("firstWeather","weatherScatter")+"""
        }
        if(probeCloud&&probeCloudSteps==0){
"""+record("cloudBounds","vec4(left,right,tc,tf)")+record("cloudExtinction","extinction")+record("cloudSource","source")+record("cloudTau","tau")+record("cloudStepT","stepT")+record("cloudScatter","scatter")+record("cloudWeather","weatherScatter")+"""
        }
        ++probeSteps;
        if(probeCloud)++probeCloudSteps;
    }""")
    anchor="        combinedStep(ray,left,right,ds,atmosphereEnd,tc,source,T,scatter,weatherScatter);"
    assert s.count(anchor)==1
    s=s.replace(anchor,"        probeCloud=true;\n"+anchor+"\n        probeCloud=false;")
    insert_after("    float firstEnd=inner?min(b,il):b,secondStart=max(a,ih);",record("shell","vec4(a,b,firstEnd,secondStart)"))
    insert_after("    result=hdr*T+scatter*sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w+weatherScatter;",
        record("finalT","T")+record("finalScatter","scatter")+record("finalWeather","weatherScatter"))
    helper+="""
vec4 probeOutput(vec4 color){
"""+record("result","color.rgb")+record("steps","float(probeSteps)")+record("cloudSteps","float(probeCloudSteps)")+"""
    if(probeRow>=0)return probeBytes(floatBitsToUint(probeWord));
    return color;
}
"""
    main=s.index("void main(){")
    prefix,body=s[:main],s[main:]
    body,n=re.subn(r'outColor=(.*?);',r'outColor=probeOutput(\1);',body)
    assert n>=4,n
    anchor="    ivec2 pixel=ivec2(gl_FragCoord.xy);"
    assert body.count(anchor)==1
    body=body.replace(anchor,anchor+"""
    if(pixel.y==0&&pixel.x<496){
        outColor=probeBytes(floatBitsToUint(probeUniform(pixel.x)));return;
    }
    if(pixel.y>=1&&pixel.y<=139){
        probeRow=pixel.y-1;
        probeWord=0.0;
        pixel.y=textureSize(sceneHdr,0).y/2;
    }
""")
    oldUv="    vec2 uv=gl_FragCoord.xy/vec2(textureSize(sceneHdr,0));"
    assert body.count(oldUv)==1
    body=body.replace(oldUv,"    vec2 uv=(probeRow>=0?vec2(pixel)+vec2(0.5):gl_FragCoord.xy)/vec2(textureSize(sceneHdr,0));")
    oldRay="""    vec3 ray=normalize(forward+camera.cameraRightAspect.xyz*(ndc.x*camera.cameraForwardTan.w*camera.cameraRightAspect.w)+
        camera.cameraUpSky.xyz*(ndc.y*camera.cameraForwardTan.w));"""
    assert body.count(oldRay)==1
    newRay="""    float rightFirstMultiply=ndc.x*camera.cameraForwardTan.w;
    float rightScale=rightFirstMultiply*camera.cameraRightAspect.w;
    float upScale=ndc.y*camera.cameraForwardTan.w;
    vec3 rightTerm=camera.cameraRightAspect.xyz*rightScale;
    vec3 upTerm=camera.cameraUpSky.xyz*upScale;
    vec3 rayPartial=forward+rightTerm;
    vec3 rayRaw=rayPartial+upTerm;
    vec3 ray=normalize(rayRaw);
"""
    newRay+=record("rightScale","rightScale")+record("upScale","upScale")+record("rightTerm","rightTerm")+record("upTerm","upTerm")+record("rayPartial","rayPartial")+record("rayRaw","rayRaw")+record("rayDot","dot(rayRaw,rayRaw)")+record("rayInv","inversesqrt(dot(rayRaw,rayRaw))")
    newRay+=record("horizontalNdc","ndc.x")+record("tanHalfFov","camera.cameraForwardTan.w")+record("aspectRatio","camera.cameraRightAspect.w")+record("rightFirstMultiply","rightFirstMultiply")+record("rightOtherGrouping","ndc.x*(camera.cameraForwardTan.w*camera.cameraRightAspect.w)")+record("rightZeroSign","float(floatBitsToUint(rightTerm.y)>>31)")
    body=body.replace(oldRay,newRay)
    for anchor,code in [
        ("    float z=texelFetch(sceneDepth,pixel,0).r;",record("inputDepth","z")+record("inputHDR","hdr")+record("uv","uv")),
        ("    vec2 ndc=vec2(2*uv.x-1,1-2*uv.y);",record("ndc","ndc")),
        ("    vec3 ray=normalize(rayRaw);",record("ray","ray")),
        ("    float surfaceDistance=distance;",record("distance","distance")),
        ("    if(!nearestBoundary(origin,ray,boundary,ground))boundary=0.0;",record("boundary","boundary")),
        ("    vec3 jointResult;",record("terminal","hdr.rgb"))]:
        assert body.count(anchor)==1,(anchor,body.count(anchor))
        body=body.replace(anchor,anchor+"\n"+code)
    return prefix+helper+body
def main():
    p=argparse.ArgumentParser();g=p.add_mutually_exclusive_group(required=True)
    g.add_argument("--write",action="store_true");g.add_argument("--check",action="store_true");args=p.parse_args()
    stem="black_horizon_atmosphere_aerial_planetary_solar"
    h,g=source(False),source(True)
    cpp='#pragma once\n// Generated by compile_aerial_planetary_solar_shader.py.\nnamespace black::horizon::shaders {\n'
    cpp+='inline constexpr char kAtmosphereAerialPlanetarySolarPixelHlsl[]=R"BH('+h+')BH";\n'
    cpp+='inline constexpr char kAtmosphereAerialPlanetarySolarPixelGlsl[]=R"BH('+g+')BH";\n}\n'
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/"joint.frag";b=Path(tmp)/"joint.spv";a.write_text(g,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs={SHADERS/(stem+"_sources.h"):cpp.encode(),SHADERS/(stem+".frag"):g.encode(),SHADERS/(stem+"_frag.spv"):data,SHADERS/"generated"/(stem+"_frag.h"):generated_header(data).encode()}
    sparse=sparse_source()
    sparse_stem=stem+"_sparse"
    sparse_cpp='#pragma once\n// Generated by compile_aerial_planetary_solar_shader.py.\nnamespace black::horizon::shaders {\ninline constexpr char kAtmosphereAerialPlanetarySolarSparsePixelGlsl[]=R"BH('+sparse+')BH";\n}\n'
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/"sparse.frag";b=Path(tmp)/"sparse.spv";a.write_text(sparse,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs.update({SHADERS/(sparse_stem+"_sources.h"):sparse_cpp.encode(),SHADERS/(sparse_stem+".frag"):sparse.encode(),SHADERS/(sparse_stem+"_frag.spv"):data,SHADERS/"generated"/(sparse_stem+"_frag.h"):generated_header(data).encode()})
    coherent=coherent_source()
    coherent_stem=stem+"_coherent"
    coherent_cpp='#pragma once\n// Generated by compile_aerial_planetary_solar_shader.py.\nnamespace black::horizon::shaders {\ninline constexpr char kAtmosphereAerialPlanetarySolarCoherentPixelGlsl[]=R"BH('+coherent+')BH";\n}\n'
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/"coherent.frag";b=Path(tmp)/"coherent.spv";a.write_text(coherent,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs.update({SHADERS/(coherent_stem+"_sources.h"):coherent_cpp.encode(),SHADERS/(coherent_stem+".frag"):coherent.encode(),SHADERS/(coherent_stem+"_frag.spv"):data,SHADERS/"generated"/(coherent_stem+"_frag.h"):generated_header(data).encode()})
    gradient=gradient_source()
    gradient_stem=stem+"_gradient"
    gradient_cpp='#pragma once\n// Generated by compile_aerial_planetary_solar_shader.py.\nnamespace black::horizon::shaders {\ninline constexpr char kAtmosphereAerialPlanetarySolarGradientPixelGlsl[]=R"BH('+gradient+')BH";\n}\n'
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/"gradient.frag";b=Path(tmp)/"gradient.spv";a.write_text(gradient,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs.update({SHADERS/(gradient_stem+"_sources.h"):gradient_cpp.encode(),SHADERS/(gradient_stem+".frag"):gradient.encode(),SHADERS/(gradient_stem+"_frag.spv"):data,SHADERS/"generated"/(gradient_stem+"_frag.h"):generated_header(data).encode()})
    empty=empty_source()
    empty_stem=stem+"_empty"
    empty_cpp='#pragma once\n// Generated by compile_aerial_planetary_solar_shader.py.\nnamespace black::horizon::shaders {\ninline constexpr char kAtmosphereAerialPlanetarySolarEmptyPixelGlsl[]=R"BH('+empty+')BH";\n}\n'
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/"empty.frag";b=Path(tmp)/"empty.spv";a.write_text(empty,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs.update({SHADERS/(empty_stem+"_sources.h"):empty_cpp.encode(),SHADERS/(empty_stem+".frag"):empty.encode(),SHADERS/(empty_stem+"_frag.spv"):data,SHADERS/"generated"/(empty_stem+"_frag.h"):generated_header(data).encode()})
    opaque=opaque_source()
    opaque_stem=stem+"_opaque"
    opaque_cpp='#pragma once\n// Generated by compile_aerial_planetary_solar_shader.py.\nnamespace black::horizon::shaders {\ninline constexpr char kAtmosphereAerialPlanetarySolarOpaquePixelGlsl[]=R"BH('+opaque+')BH";\n}\n'
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/"opaque.frag";b=Path(tmp)/"opaque.spv";a.write_text(opaque,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs.update({SHADERS/(opaque_stem+"_sources.h"):opaque_cpp.encode(),SHADERS/(opaque_stem+".frag"):opaque.encode(),SHADERS/(opaque_stem+"_frag.spv"):data,SHADERS/"generated"/(opaque_stem+"_frag.h"):generated_header(data).encode()})
    replay_probe=replay_probe_source()
    replay_probe_stem=stem+"_replay_probe"
    replay_probe_cpp='#pragma once\n// Generated by compile_aerial_planetary_solar_shader.py.\nnamespace black::horizon::shaders {\ninline constexpr char kAtmosphereAerialPlanetarySolarReplayProbePixelGlsl[]=R"BH('+replay_probe+')BH";\n}\n'
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/"replay_probe.frag";b=Path(tmp)/"replay_probe.spv";a.write_text(replay_probe,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs.update({SHADERS/(replay_probe_stem+"_sources.h"):replay_probe_cpp.encode(),SHADERS/(replay_probe_stem+".frag"):replay_probe.encode(),SHADERS/(replay_probe_stem+"_frag.spv"):data,SHADERS/"generated"/(replay_probe_stem+"_frag.h"):generated_header(data).encode()})
    for path,data in outputs.items():
        if args.write:path.write_bytes(data)
        elif not output_matches(path,data):raise SystemExit("Stale joint solar shader "+str(path))
    print("Joint solar shader synchronized")
if __name__=="__main__":main()
