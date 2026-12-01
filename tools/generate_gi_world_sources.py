"""Generate chart-free PBR variants from the existing live local-shadow shaders.
The same FP32 intersection and bias policy as the receiver oracle is retained.
Two-sided certified subcells skip visibility rays; uncertain rays use any-hit BVH.
Continuous trilinear interpolation and bounded visibility normalization reduce geometric lighting discontinuities.
"""
import argparse,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]/"engine/shaders"
p=argparse.ArgumentParser();p.add_argument("--check",action="store_true");args=p.parse_args()
source=(root/"black_horizon_local_shadow_live_sources.h").read_text()
receiver=(root/"black_horizon_gi_receiver_sources.h").read_text()
def without_reflections(src):
    start=src.index("vec3 giRgb8(")
    end=src.index("void main()",start)
    src=src[:start]+src[end:]
    src,n=re.subn(r"\n            rad=giLocalReflection\([^\n]*\);","",src)
    assert n>=1 and "giLocalReflection" not in src
    return src

def with_candidates(src,reflections=False):
    if not reflections:src=without_reflections(src)
    else:src=src.replace("pointTable[144u]!=0x47495737u","pointTable[144u]!=0x47495739u")
    src=src.replace("fieldMagic==0x47495737u)","fieldMagic==0x47495737u||fieldMagic==0x47495738u||fieldMagic==0x47495739u)")
    anchor="vec3 giWorldRead("
    helper=r"""
uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,inout uint nt,inout uint tt){
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=pointTable[entry],count=pointTable[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    for(uint i=0u;i<count;++i){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+pointTable[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance))continue;
        uint c=pointTable[160u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}
"""
    assert src.count(anchor)==1
    src=src.replace(anchor,helper+anchor)
    old="uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);"
    new="uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*pointTable[149u],subDims.x*subDims.y*subDims.z,nt,tt);"
    assert src.count(old)==1
    return src.replace(old,new)

out="#pragma once\nnamespace black::horizon::shaders {\n"
for family in ("Textured","Normal","Emissive","Pbr"):
    for lang in ("Hlsl","Glsl"):
        h=lang=="Hlsl"
        s=re.search(r'kLocalShadow'+family+'Pixel'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',source,re.S).group(1)
        r=re.search(r'kGiReceiverCompute'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',receiver,re.S).group(1)
        # Borrow the precise original intersection functions; rename all helpers.
        fn=r[r.index("V3 load3"):r.index("void trace")]
        fn=re.sub(r"scene\[([^\]]+)\]",r"pointTable[160u+\1]",fn)
        for a,b in [("load3","giLoad3"),("boxHit","giBoxHit"),("triHit","giTriHit")]:fn=fn.replace(a,b)
        fn=fn.replace("OUT float t","out float t")
        fn+=r"""
// 0 clear, 1 blocked, 2 budget exhausted. Never treat failure as visibility.
uint giSegment(V3 o,V3 d,float distance,inout uint nt,inout uint tt){
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
V3 giWorldRead(uint p){return V3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
V3 giWorldBounce(float px,float py,float depth,V3 normal,V3 geometricNormal,V3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return V3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    V4 p=V4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    V3 world=V3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    V3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    U3 dims=U3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    V3 u=(world-origin)/spacing;
    V3 margin=V3(.03,.03,.03)/spacing;
    bool edgeReceiver=EDGE_RECEIVER;
    if(OUTSIDE)return V3(0,0,0);
    u=clamp(u,V3(0,0,0),V3(dims-U3(1,1,1)));
    U3 cell=min(U3(u),dims-U3(2,2,2));
    V3 f=u-V3(cell);
    U3 sub=min(U3(f*8.0),U3(7,7,7));
    U3 subDims=(dims-U3(1,1,1))*8u;
    U3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    V3 rayOrigin=world+normalize(geometricNormal)*bias;
    V3 energy=V3(0,0,0);
    float coverage=0.0,unresolvedWeight=0.0;
    uint nt=0u,tt=0u;
    // Continuous tensor-product weights remove artificial tetrahedral planes.
    // All eight corners share the same face interpolation across grid cells.
    for(uint k=0u;k<8u;++k){
        U3 corner=cell+U3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float wx=(k&1u)!=0u?f.x:1.0-f.x;
        float wy=(k&2u)!=0u?f.y:1.0-f.y;
        float wz=(k&4u)!=0u?f.z:1.0-f.z;
        float w=wx*wy*wz;
        if(w<=0.0)continue;
        uint visibility=(cert>>(2u*k))&3u;
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            V3 delta=origin+spacing*V3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
                if(state==2u){unresolvedWeight+=w;continue;}
                if(state==1u)continue;
            }
        }
        uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
        for(uint a=0u;a<3u;++a){
            float nw=normal[a]*normal[a];
            if(nw>1e-8){
                uint l=(probe*6u+a*2u+(normal[a]<0.0?1u:0u))*16u;
                V3 lobe=giWorldRead(start+l);
                if(compactLobes==0u)lobe+=giWorldRead(start+l+4u);
                energy+=lobe*(w*nw);
            }
        }
        coverage+=w;
    }
    // Do not magnify a nearly invisible probe to full brightness.
    // Low supported weight fades smoothly to zero instead of jumping.
    return energy/max(coverage+unresolvedWeight,0.25)*base*((1.0-metal)/3.14159265358979323846);
}
"""
        if h:
            # Keep expensive visibility traversal in dynamic loops instead of
            # cloning the BVH/triangle code for every probe at compile time.
            for signature in ("for(uint k=0u;k<8u;++k){", "while(n<pointTable[160u]){", "for(uint j=0u;j<c;++j){"):
                assert fn.count(signature)==1, signature
                fn=fn.replace(signature,"[loop] "+signature)
        outside="any(u< -margin)||any(u>V3(dims-U3(1,1,1))+margin)" if h else "any(lessThan(u,-margin))||any(greaterThan(u,V3(dims-U3(1,1,1))+margin))"
        fn=fn.replace("OUTSIDE",outside)
        edge="any(u<V3(0,0,0))||any(u>V3(dims-U3(1,1,1)))" if h else "any(lessThan(u,V3(0,0,0)))||any(greaterThan(u,V3(dims-U3(1,1,1))))"
        fn=fn.replace("EDGE_RECEIVER",edge)
        for a,b in [("V3","float3" if h else "vec3"),("V4","float4" if h else "vec4"),("U3","uint3" if h else "uvec3"),("U4","uint4" if h else "uvec4")]:fn=fn.replace(a,b)
        if not h:
            fn=fn.replace("fieldMagic==0x47495736u)","fieldMagic==0x47495736u||fieldMagic==0x47495737u)")
            fn+=r"""
vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495737u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
"""
        anchor="float4 PSMain(" if h else "void main()"
        assert s.count(anchor)==1
        s=s.replace(anchor,fn+anchor)
        anchor=("float3" if h else "vec3")+" diagnosticEnvironment="
        assert s.count(anchor)==1
        xyz="input.position.x,input.position.y,input.position.z,n,(dot(n,input.normal)<0.0?-input.normal:input.normal)" if h else "gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal)"
        s=s.replace(anchor,f"directRadiance+=giWorldBounce({xyz},base,metal);\n    "+anchor)
        if not h:
            # Replace only the environment specular radiance, not diffuse GI.
            for direction in ("dir","reflected"):
                begin="vec3 rad=mix(textureLod(environment,"+direction+",floor(mip)).rgb,"
                count=s.count(begin)
                if direction=="reflected":assert count==1
                if count:
                    start=s.index(begin)
                    end=s.index("fract(mip));",start)+len("fract(mip));")
                    s=s[:end]+"\n            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,"+direction+",rough,rad);"+s[end:]
        out+=f'inline constexpr char kGiWorld{family}Pixel{lang}[] = R"BH({s})BH";\n'
        if not h:
            out+=f'inline constexpr char kGiWorld{family}NoReflectionPixelGlsl[] = R"BH({without_reflections(s)})BH";\n'
            out+=f'inline constexpr char kGiWorld{family}CandidatesPixelGlsl[] = R"BH({with_candidates(s)})BH";\n'
            out+=f'inline constexpr char kGiWorld{family}CandidatesReflectionPixelGlsl[] = R"BH({with_candidates(s,True)})BH";\n'
        if not h:
            anchor="    float visibility=0.0;\n    for(int y=0;y<2;++y)"
            assert s.count(anchor)==1
            s=s.replace(anchor,r"""    // Optional bounded PCSS-like contact hardening. The attenuation radius
    // is not the emitter radius: the latter is an explicit metric input.
    if(pointProjection.w>2.0){
        float emitter=pointProjection.w-2.0;
        float projectionScale=float(tile)/(2.0*z*pointProjection.y);
        float search=clamp(emitter*projectionScale,1.0,3.0);
        // Keep the entire footprint inside its cube face. Existing PCF
        // handles boundary pixels until cross-face sampling is implemented.
        if(all(greaterThanEqual(center,vec2(4)))&&all(lessThanEqual(center,vec2(tile-5)))){
            float sumBlocker=0.0,countBlocker=0.0;
            float A=pointLightRadius.w/(pointLightRadius.w-pointProjection.x);
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                ivec2 tap=ivec2(floor(center+vec2(x,y)*search+0.5));
                float stored=texelFetch(pointShadowDepth,base+tap,0).r;
                float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                if(stored<1.0&&stored<receiver){
                    float blocker=pointProjection.x/max(1.0-stored/A,1.e-7);
                    sumBlocker+=clamp(blocker,pointProjection.x,z);countBlocker+=1.0;
                }
            }
            if(countBlocker>0.0){
                float blocker=sumBlocker/countBlocker;
                float penumbra=clamp(emitter*max(z-blocker,0.0)/max(blocker,pointProjection.x)*projectionScale,0.0,3.0);
                if(penumbra>0.75){
                    // Nine bilinear PCF samples at fractional offsets. Each
                    // tap uses a plane-corrected receiver depth.
                    float softened=0.0,total=0.0;
                    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                        vec2 cp=center+vec2(i,j)*penumbra;
                        ivec2 lo=ivec2(floor(cp));vec2 w=fract(cp);
                        float kernel=float((2-abs(i))*(2-abs(j)));
                        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                            ivec2 tap=lo+ivec2(x,y);
                            float bw=(x==0?1.0-w.x:w.x)*(y==0?1.0-w.y:w.y)*kernel;
                            float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                            softened+=bw*(receiver<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);total+=bw;
                        }
                    }
                    // Blend smoothly to the original center PCF.
                    float original=0.0;
                    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                        ivec2 tap=origin+ivec2(x,y);
                        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
                        original+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
                    }
                    return mix(original,softened/max(total,1.e-6),smoothstep(.75,1.5,penumbra));
                }
            }
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)""")
        if not h:
            out+=f'inline constexpr char kGiWorld{family}PenumbraPixelGlsl[] = R"BH({s})BH";\n'
        if not h:
            out+=f'inline constexpr char kGiWorld{family}PenumbraNoReflectionPixelGlsl[] = R"BH({without_reflections(s)})BH";\n'
out+="}\n";path=root/"black_horizon_gi_world_sources.h"
if args.check:
    if not path.exists() or path.read_text()!=out:raise SystemExit("world GI stale")
else:path.write_text(out,encoding="utf-8",newline="\n")
print("Twenty-eight chart-free world GI variants synchronized")
