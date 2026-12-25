"""PR-ATM-03B: joint opaque planetary cloud, height fog and atmosphere transport."""
from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_aerial_fog_shader import variant as fog_variant
from compile_planetary_reference_shader import extract
from compile_atmosphere_background_shader import SHADERS,find_tool,generated_header

def variant(gl):
    s=fog_variant(gl)
    lang="Glsl" if gl else "Hlsl"
    cloud=re.search(r'kPlanetaryClean'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',(SHADERS/"black_horizon_planetary_clean_sources.h").read_text(),re.S).group(1)
    v="vec3" if gl else "float3";v4="vec4" if gl else "float4"
    w="camera." if gl else "";p="atmosphere." if gl else ""
    col="sceneLighting.colorAndLux" if gl else "sceneColorAndLux"
    sun="sceneLighting.directionToLight.xyz" if gl else "sceneDirectionToLight.xyz"
    enabled="sceneLighting.parameters.x" if gl else "sceneLightingParameters.x"
    def replace(a,b):
        nonlocal s
        assert s.count(a)==1,(a,s.count(a))
        s=s.replace(a,b)
    replace(f"    {v4} fogLayers[96];",f"""    {v4} fogLayers[96];
    {v4} cloudCenterActive,cloudInvRadiiPeak,cloudMinExtinction,cloudMax;
    {v4} cloudSource,cloudSun,cloudSunDirectionAlbedo,cloudDetail;""")
    helpers="".join(extract(cloud,name) for name in (
        "cloudGradientNoise","cloudLightTransport","jointSegment","planetaryRootsAt",
        "planetaryRoots","planetaryAltitudeAt"))
    density=extract(cloud,"planetaryDensityAt")
    signature=f"float planetaryDensityAt({v} pos,float sampleAlt) {{"
    assert density.count(signature)==1
    density=density.replace(signature,f"float planetaryDensityRadial({v} pos,float sampleAlt,float radial) {{")
    assert density.count("    float radial=length(pos);\n")==1
    density=density.replace("    float radial=length(pos);\n","")
    wrapper=f"float planetaryDensityAt({v} pos,float sampleAlt) {{return planetaryDensityRadial(pos,sampleAlt,length(pos));}}\n"
    helpers+=density+wrapper
    helpers+="".join(extract(cloud,name) for name in (
        "planetarySolarTau","planetarySolarT","planetaryInterval","planetaryWeather"))
    if gl:helpers=helpers.replace("weather.","camera.")
    helpers+=f"""
// Atmospheric source is unit-Sun; fog and cloud sources already carry
// authored radiance. They share RGB transmission but not source scaling.
void combinedStep({v} ray,float left,float right,float ds,float atmosphereEnd,
    float tc,{v} cloudLight,inout {v} T,inout {v} scatter,inout {v} weatherScatter){{
    if(ds<=0.0)return;
    float tf=jointFogTau(ray,left,right);
    {v} extinction={v}(0,0,0),source={v}(0,0,0);
    float atmDs=max(0.0,min(right,atmosphereEnd)-left);
    float middle=left+0.5*atmDs;
    if(atmDs>0.0){{
        float altitude0={p}reserved.x,bottom={p}radiiScaleHeights.x;
        {v} origin={v}(0,bottom+altitude0,0);
        {v} pos=origin+ray*middle;
        float radial=length(pos);
        float altitude=max(0.0,altitude0+middle*(2.0*origin.y*ray.y+middle)/max(1.0,radial+origin.y));
        {v} r,m;
        mediumComponents(altitude,r,m,extinction);
        if({enabled}>0.5){{
            {v} sun=normalize({sun});
            float mu=dot(ray,sun);
            source=sunTransmittance(pos,sun)*(r*rayleighPhase(mu)+m*miePhase(mu))+
                multipleScattering(altitude,dot(pos/max(1.0,radial),sun))*(r+m);
        }}
    }}
    {v} tau=extinction*atmDs+tf+tc;
    {v} stepT=exp(-tau),weight;
    for(int c=0;c<3;++c)weight[c]=tau[c]<0.001?
        1.0-tau[c]*(0.5-tau[c]/6.0):(1.0-stepT[c])/tau[c];
    scatter+=T*source*atmDs*weight;
    weatherScatter+=T*(tf*{w}fogSource.rgb+tc*cloudLight)*weight;
    T*=stepT;
}}
void combinedClear({v} ray,float a,float b,float atmosphereEnd,bool sky,
    inout {v} T,inout {v} scatter,inout {v} weatherScatter){{
    if(b<=a)return;
    float stop=min(b,atmosphereEnd);
    if(stop>a){{
        int steps=sky?96:32;
        float ds=(stop-a)/float(steps);
        {"[loop]" if not gl else ""} for(int i=0;i<steps;++i){{
            float l=a+float(i)*ds,r=a+float(i+1)*ds;
            if(sky){{
                float u=float(i)/float(steps),v=float(i+1)/float(steps);
                l=a+(stop-a)*u*u;r=a+(stop-a)*v*v;
            }}
            combinedStep(ray,l,r,sky?r-l:ds,atmosphereEnd,0.0,{v}(0,0,0),T,scatter,weatherScatter);
        }}
    }}
    float tf=jointFogTau(ray,max(a,stop),b);
    if(tf>0.0){{
        float tr=exp(-min(100.0,tf));
        weatherScatter+=T*{w}fogSource.rgb*(1.0-tr);T*=tr;
    }}
}}
void combinedCloud({v} ray,float a,float b,float atmosphereEnd,
    inout {v} T,inout {v} scatter,inout {v} weatherScatter){{
    if(b<=a)return;
    const int samples=64;
    float ds=(b-a)/float(samples);
    float twiceDot=2.0*dot({w}cloudCenterActive.xyz,ray),planetRadius={w}cloudInvRadiiPeak.x;
    float g={w}cloudSun.w,mu=clamp(dot(ray,{w}cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    {"[loop]" if not gl else ""} for(int i=0;i<samples;++i){{
        float left=a+float(i)*ds,right=a+float(i+1)*ds,t=(left+right)*0.5;
        {v} pos={w}cloudCenterActive.xyz+ray*t;
        float radial=length(pos);
        float alt={w}cloudMax.x+t*(twiceDot+t)/max(1.0,radial+planetRadius+{w}cloudMax.x);
        float tc=planetaryDensityRadial(pos,alt,radial)*{w}cloudMinExtinction.w*ds;
        {v} source={w}cloudSource.rgb;
        if(tc>0.0&&{w}cloudSource.w>0.5)
            source={w}cloudSunDirectionAlbedo.w*(source+{w}cloudSun.rgb*cloudLightTransport(phase,planetarySolarT(pos,alt)));
        combinedStep(ray,left,right,ds,atmosphereEnd,tc,source,T,scatter,weatherScatter);
    }}
}}
bool combinedShell({v} ray,float path,float atmosphereEnd,bool sky,{v} hdr,out {v} result){{
    result=hdr;
    if({w}cloudMax.w<=0.0||{w}cloudInvRadiiPeak.w<=0.0||{w}cloudMinExtinction.w<=0.0)return false;
    float limit=min(path,{w}fogSource.w),groundLo,groundHi;
    if({w}cloudMax.x<0.0)return false;
    if(planetaryRoots(ray,0.0,groundLo,groundHi)&&groundHi>0.0)
        limit=min(limit,max(0.0,groundLo));
    float a,b;
    if(!planetaryRoots(ray,{w}cloudInvRadiiPeak.z,a,b))return false;
    a=max(0.0,a);b=min(b,limit);
    if(b<=a)return false;
    float il,ih;bool inner=planetaryRoots(ray,{w}cloudInvRadiiPeak.y,il,ih);
    float firstEnd=inner?min(b,il):b,secondStart=max(a,ih);
    if(firstEnd<=a&&(!inner||b<=secondStart))return false;
    {v} T={v}(1,1,1),scatter={v}(0,0,0),weatherScatter={v}(0,0,0);
    float cursor=0.0;
    if(firstEnd>a){{
        combinedClear(ray,cursor,a,atmosphereEnd,sky,T,scatter,weatherScatter);
        combinedCloud(ray,a,firstEnd,atmosphereEnd,T,scatter,weatherScatter);
        cursor=firstEnd;
    }}
    if(inner&&b>secondStart){{
        combinedClear(ray,cursor,secondStart,atmosphereEnd,sky,T,scatter,weatherScatter);
        combinedCloud(ray,secondStart,b,atmosphereEnd,T,scatter,weatherScatter);
        cursor=b;
    }}
    combinedClear(ray,cursor,path,atmosphereEnd,sky,T,scatter,weatherScatter);
    result=hdr*T+scatter*{col}.rgb*{col}.w+weatherScatter;
    return true;
}}
"""
    main="void main(){" if gl else "float4 PSMain(PixelInput input): SV_TARGET{"
    replace(main,helpers+"\n"+main)
    skyreturn="outColor=vec4(transport.rgb+transport.a*hdr.rgb,1);return;" if gl else "return float4(transport.rgb+transport.a*hdr.rgb,1);"
    # Retain the exact prior sky transport. A true joint sky LUT is a separate gate.
    replace(f"""    if(skyPixel&&{w}fogDistance.x<0.5){{
        float T=exp(-min(100.0,jointFogTau(ray,0.0,{w}fogSource.w)));
        """+("outColor=vec4(T*hdr.rgb+(1.0-T)*camera.fogSource.rgb,1);return;" if gl else "return float4(T*hdr.rgb+(1.0-T)*fogSource.rgb,1);")+ "\n    }",
        f"""    if(skyPixel&&{w}fogDistance.x<0.5){{
        {v4} transport=planetaryWeather(ray,{w}fogSource.w,hdr.rgb);
        {skyreturn}
    }}""")
    # Null atmospheric medium uses the previous full-quality weather path.
    # This is mathematically the same transport and preserves its rounding.
    null=f"{p}rayleighScattering.rgb+{p}mieExtinction.rgb+{p}ozoneAbsorption.rgb"
    zero=f"all(equal({null},vec3(0)))" if gl else f"all({null}==0.0)"
    ret="outColor=vec4(min(max(jointResult,vec3(0)),vec3(65504)),1);return;" if gl else "return float4(min(max(jointResult,0.0),65504.0),1);"
    # Joint sky sets the real boundary radiance and tries shell transport
    # before the fog-only fallback. Exact empty-weather sky stays on the LUT.
    skyinit=f"""    if(skyPixel){{
        float weatherEnd=ground?boundary:max(boundary,{w}fogSource.w);
        if(jointFogTau(ray,0.0,weatherEnd)<=0.0){{"""+("outColor=vec4(hdr.rgb,1);return;" if gl else "return float4(hdr.rgb,1);")+f"""}}
        surfaceDistance=weatherEnd;
        distance=boundary;
        hdr.rgb=jointSkyTerminal(origin,ray,boundary,ground);
    }}"""
    replace(skyinit,f"""    {v} originalSky=hdr.rgb;
    if(skyPixel){{
        surfaceDistance=ground?boundary:max(boundary,{w}fogSource.w);
        distance=boundary;
        hdr.rgb=jointSkyTerminal(origin,ray,boundary,ground);
    }}""")
    replace("    "+v+" originalSky=hdr.rgb;",f"""    {v} originalSky=hdr.rgb;
    if(!skyPixel&&{zero}){{
        {v4} transport=planetaryWeather(ray,min(surfaceDistance,{w}fogSource.w),hdr.rgb);
        {skyreturn}
    }}""")
    replace("    "+v+" through="+v+"(1,1,1),scatter="+v+"(0,0,0),fogScatter="+v+"(0,0,0);",f"""    {v} jointResult;
    if(combinedShell(ray,surfaceDistance,distance,skyPixel,hdr.rgb,jointResult)){{{ret}}}
    if(skyPixel&&jointFogTau(ray,0.0,surfaceDistance)<=0.0){{
        hdr.rgb=originalSky;
        {("outColor=vec4(hdr.rgb,1);return;" if gl else "return float4(hdr.rgb,1);")}
    }}
    {v} through={v}(1,1,1),scatter={v}(0,0,0),fogScatter={v}(0,0,0);""")
    return s

def main():
    p=argparse.ArgumentParser();g=p.add_mutually_exclusive_group(required=True)
    g.add_argument("--write",action="store_true");g.add_argument("--check",action="store_true");args=p.parse_args()
    stem="black_horizon_atmosphere_aerial_planetary"
    h,g=variant(False),variant(True)
    cpp='#pragma once\n// Generated by compile_aerial_planetary_shader.py.\nnamespace black::horizon::shaders {\n'
    cpp+='inline constexpr char kAtmosphereAerialPlanetaryPixelHlsl[]=R"BH('+h+')BH";\n'
    cpp+='inline constexpr char kAtmosphereAerialPlanetaryPixelGlsl[]=R"BH('+g+')BH";\n}\n'
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/"joint.frag";b=Path(tmp)/"joint.spv";a.write_text(g,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs={SHADERS/(stem+"_sources.h"):cpp.encode(),SHADERS/(stem+".frag"):g.encode(),SHADERS/(stem+"_frag.spv"):data,SHADERS/"generated"/(stem+"_frag.h"):generated_header(data).encode()}
    for path,data in outputs.items():
        if args.write:path.write_bytes(data)
        elif not output_matches(path,data):raise SystemExit("Stale aerial planetary shader "+str(path))
    print("Joint aerial planetary shader synchronized")
if __name__=="__main__":main()
