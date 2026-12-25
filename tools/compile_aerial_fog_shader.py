"""PR-ATM-03A: joint RGB atmospheric and authored height-fog transport."""
from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_aerial_perspective_shader import generate
from compile_atmosphere_background_shader import SHADERS,find_tool,generated_header

def variant(gl):
    s=generate(gl)
    lang="Glsl" if gl else "Hlsl"
    weather=re.search(r'kWeatherPerPixel'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',(SHADERS/"black_horizon_weather_per_pixel_sources.h").read_text(),re.S).group(1)
    v="vec3" if gl else "float3";v4="vec4" if gl else "float4"
    w="camera." if gl else ""
    col="sceneLighting.colorAndLux" if gl else "sceneColorAndLux"
    def replace(a,b):
        nonlocal s
        assert s.count(a)==1,(a,s.count(a))
        s=s.replace(a,b)
    replace(f"    {v4} fogDistance,fogSource,cameraForwardTan,cameraRightAspect,cameraUpSky;",
            f"    {v4} fogDistance,fogSource,cameraForwardTan,cameraRightAspect,cameraUpSky;\n    {v4} fogHeight,fogSun,fogSunDirection;\n    {v4} fogLayers[96];")
    # Shared canonical fog integral and clipped optical-depth function.
    helpers=weather[weather.index("float heightIntegral("):weather.index("// Camera-relative AABB")]
    helpers+=weather[weather.index("float jointFogTau("):weather.index("void jointSegment(")]
    if gl:helpers=helpers.replace("weather.","camera.")
    p="atmosphere." if gl else ""
    sun="sceneLighting.directionToLight.xyz" if gl else "sceneDirectionToLight.xyz"
    enabled="sceneLighting.parameters.x" if gl else "sceneLightingParameters.x"
    angular="sceneLighting.parameters.y" if gl else "sceneLightingParameters.y"
    helpers+=f"""
// Boundary radiance before view extinction. The background LUT already
// contains atmospheric transport, so never feed it into a joint sky march.
{v} jointSkyTerminal({v} origin,{v} ray,float boundary,bool ground){{
    if({enabled}<=0.5)return {v}(0,0,0);
    {v} sun=normalize({sun});
    if(ground){{
        {v} normal=normalize(origin+ray*boundary);
        return {p}groundAlbedo.rgb*(max(0.0,dot(normal,sun))/PI)*
            sunTransmittance(normal*{p}radiiScaleHeights.x,sun)*{col}.rgb*{col}.w;
    }}
    float radius=0.5*{angular},sr=sin(radius);
    if(radius>0.0&&dot(ray,sun)>=cos(radius))
        return {col}.rgb*{col}.w/max(PI*sr*sr,1e-12);
    return {v}(0,0,0);
}}
"""
    main="void main(){" if gl else "float4 PSMain(PixelInput input): SV_TARGET{"
    replace(main,helpers+"\n"+main)
    sky="outColor=vec4(hdr.rgb,1);return;" if gl else "return float4(hdr.rgb,1);"
    # Sky already contains integrated atmosphere. Until a joint sky LUT is
    # implemented, retain precisely the old fog-on-sky optical composition.
    replace(f"    if(hdr.a<{w}cameraUpSky.w){{{sky}}}",f"    bool skyPixel=hdr.a<{w}cameraUpSky.w;")
    a=f"    float bottom={'atmosphere.' if gl else ''}radiiScaleHeights.x,top="
    skyreturn="outColor=vec4(T*hdr.rgb+(1.0-T)*"+w+"fogSource.rgb,1);return;" if gl else "return float4(T*hdr.rgb+(1.0-T)*fogSource.rgb,1);"
    replace(a, f"""    if(skyPixel&&{w}fogDistance.x<0.5){{
        float T=exp(-min(100.0,jointFogTau(ray,0.0,{w}fogSource.w)));
        {skyreturn}
    }}
    float surfaceDistance=distance;
"""+a)
    # If atmospheric participation stops before the surface, retain any
    # remaining fog in the same front-to-back accumulator.
    replace(f"    if(!nearestBoundary(origin,ray,boundary,ground)){{{sky}}}\n    distance=min(distance,boundary);\n    if(distance<=0){{{sky}}}",
            "    if(!nearestBoundary(origin,ray,boundary,ground))boundary=0.0;\n    distance=max(0.0,min(distance,boundary));")
    # Joint sky uses the real terminal boundary, not an already integrated
    # background. No fog along the ray -> preserve the existing sky LUT.
    skyret="outColor=vec4(hdr.rgb,1);return;" if gl else "return float4(hdr.rgb,1);"
    replace("    distance=max(0.0,min(distance,boundary));",f"""    distance=max(0.0,min(distance,boundary));
    if(skyPixel){{
        float weatherEnd=ground?boundary:max(boundary,{w}fogSource.w);
        if(jointFogTau(ray,0.0,weatherEnd)<=0.0){{{skyret}}}
        surfaceDistance=weatherEnd;
        distance=boundary;
        hdr.rgb=jointSkyTerminal(origin,ray,boundary,ground);
    }}""")
    replace(f"    {v} through={v}(1,1,1),scatter={v}(0,0,0);",
            f"    {v} through={v}(1,1,1),scatter={v}(0,0,0),fogScatter={v}(0,0,0);")
    replace("for(int i=0;i<32;++i){","for(int i=0;i<(skyPixel?96:32)&&distance>0.0;++i){")
    replace("        float t=(float(i)+0.5)*ds;", """        float left=float(i)*ds,right=(float(i)+1.0)*ds;
        if(skyPixel){
            float u=float(i)/96.0,v=float(i+1)/96.0;
            left=distance*u*u;right=distance*v*v;ds=right-left;
        }
        float t=skyPixel?0.5*(left+right):(float(i)+0.5)*ds;""")

    replace(f"        {v} tau=extinction*ds;",f"""        float fogTau=jointFogTau(ray,left,right);
        // Optical depth adds per spectral channel. Keep the two source
        // accumulators separate so the authored Sun is applied exactly once.
        {v} tau=extinction*ds;
        if(fogTau>0.0){{
            tau+=fogTau;
            {v} T=exp(-tau);
            {v} weight;
            for(int c=0;c<3;++c)weight[c]=tau[c]<0.001?
                1.0-tau[c]*(0.5-tau[c]/6.0):(1.0-T[c])/tau[c];
            scatter+=through*source*ds*weight;
            fogScatter+=through*{w}fogSource.rgb*fogTau*weight;
            through*=T;
            continue;
        }}
        // No fog in this segment: preserve the reference arithmetic.
""")
    a=f"    {v} result=hdr.rgb*through+scatter*{col}.rgb*{col}.w;"
    replace(a,f"""    float tail=jointFogTau(ray,distance,surfaceDistance);
    if(tail>0.0){{
        float T=exp(-min(100.0,tail));
        fogScatter+=through*{w}fogSource.rgb*(1.0-T);
        through*=T;
    }}
    {v} result=hdr.rgb*through+scatter*{col}.rgb*{col}.w+fogScatter;""")
    return s

def main():
    p=argparse.ArgumentParser();g=p.add_mutually_exclusive_group(required=True)
    g.add_argument("--write",action="store_true");g.add_argument("--check",action="store_true");args=p.parse_args()
    stem="black_horizon_atmosphere_aerial_fog"
    h,g=variant(False),variant(True)
    cpp='#pragma once\n// Generated by compile_aerial_fog_shader.py.\nnamespace black::horizon::shaders {\n'
    cpp+='inline constexpr char kAtmosphereAerialFogPixelHlsl[]=R"BH('+h+')BH";\n'
    cpp+='inline constexpr char kAtmosphereAerialFogPixelGlsl[]=R"BH('+g+')BH";\n}\n'
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/"joint.frag";b=Path(tmp)/"joint.spv";a.write_text(g,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs={SHADERS/(stem+"_sources.h"):cpp.encode(),SHADERS/(stem+".frag"):g.encode(),SHADERS/(stem+"_frag.spv"):data,SHADERS/"generated"/(stem+"_frag.h"):generated_header(data).encode()}
    for path,data in outputs.items():
        if args.write:path.write_bytes(data)
        elif not output_matches(path,data):raise SystemExit("Stale aerial fog shader "+str(path))
    print("Joint aerial fog shader synchronized")
if __name__=="__main__":main()
