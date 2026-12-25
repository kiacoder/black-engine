"""Generate separated sun visibility and clustered shadowed resolve."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
axis=(SHADERS/"black_scene_pbr_axis_resolve.frag").read_text()
mask="""#version 450
layout(binding=0) uniform sampler2D cameraDepth;
layout(binding=1) uniform sampler2D shadowDepth;
layout(binding=2) uniform sampler2D receiverNormal;
layout(std140,binding=7) uniform CameraShadow {
 vec4 eye,rightScale,upScale,forwardDir,projection;
 mat4 shadowMatrix;
 vec4 params;
 mat4 farMatrix;
 vec4 farParams;
} scene;
layout(location=0) out vec4 result;
void main(){
 float d=texelFetch(cameraDepth,ivec2(gl_FragCoord.xy),0).r;
 float vis=1.0;
 // Derivatives must be evaluated before divergent depth/coverage branches.
 float z=scene.projection.y/((d<1.0?d:0.999999)-scene.projection.x);
 vec2 ndc=gl_FragCoord.xy*scene.projection.zw*2.0-1.0;
 vec3 pos=scene.eye.xyz+(scene.forwardDir.xyz+ndc.x*scene.rightScale.xyz+ndc.y*scene.upScale.xyz)*z;
 vec4 q=scene.shadowMatrix*vec4(pos,1.0);
 vec2 uv=vec2(q.x,-q.y)*0.5+0.5;
 ivec2 size=ivec2(textureSize(shadowDepth,0).y);
 vec4 fq=scene.farMatrix*vec4(pos,1.0);
 vec2 fuv=vec2(fq.x,-fq.y)*0.5+0.5;
 vec2 texel=uv*vec2(size),farTexel=fuv*vec2(size);
 bool farPage=scene.farParams.y>.5&&(any(lessThan(uv,vec2(0)))||any(greaterThanEqual(uv,vec2(1)))||q.z<0||q.z>1);
 ivec2 pageOffset=ivec2(farPage?size.x:0,0);
 vec4 policy=farPage?vec4(scene.farParams.x,scene.params.yz,scene.farParams.w):scene.params;
 vec2 dx=dFdx(texel),dy=dFdy(texel);
 float zx=dFdx(q.z),zy=dFdy(q.z);
 vec2 fdx=dFdx(farTexel),fdy=dFdy(farTexel);float fzx=dFdx(fq.z),fzy=dFdy(fq.z);
 if(farPage){q=fq;uv=fuv;texel=farTexel;dx=fdx;dy=fdy;zx=fzx;zy=fzy;}
 float depthVariation=max(abs(dFdx(z)),abs(dFdy(z)));
 float det=dx.x*dy.y-dx.y*dy.x;
 vec2 grad=vec2(0);
 if(policy.z>0.5 && abs(det)>1e-6 &&
    depthVariation<max(.04,z*.025)){
    vec2 candidate=vec2(zx*dy.y-zy*dx.y,dx.x*zy-dy.x*zx)/det;
    if(!any(isnan(candidate))&&!any(isinf(candidate))&&
       all(lessThanEqual(abs(candidate),vec2(policy.w))))grad=candidate;
 }
 // Optional far-page-only coherent receiver plane. Projected depth is
 // affine across a planar raster triangle. Require a consistent four-pixel
 // depth quad before accepting a slope, including at a silhouette.
 if(farPage && scene.farParams.z>1.5 && scene.farParams.z<3.5 && d<1.0 && policy.z>.5){
    grad=vec2(0);
    bool coherentFound=false;
    float bestResidual=3.0*5.960464477539063e-8;
    float bestVariation=3.402823e38;
    ivec2 pixel=ivec2(gl_FragCoord.xy),extent=textureSize(cameraDepth,0);
    vec3 ray=scene.forwardDir.xyz+ndc.x*scene.rightScale.xyz+ndc.y*scene.upScale.xyz;
    vec3 stepX=2.0*scene.projection.z*scene.rightScale.xyz;
    vec3 stepY=2.0*scene.projection.w*scene.upScale.xyz;
    for(int sy=-1;sy<=1;sy+=2)for(int sx=-1;sx<=1;sx+=2){
        ivec2 px=pixel+ivec2(sx,0),py=pixel+ivec2(0,sy),pd=pixel+ivec2(sx,sy);
        if(any(lessThan(pd,ivec2(0)))||any(greaterThanEqual(pd,extent)))continue;
        float a=texelFetch(cameraDepth,px,0).r,b=texelFetch(cameraDepth,py,0).r,c=texelFetch(cameraDepth,pd,0).r;
        if(max(max(a,b),c)>=1.0)continue;
        float residual=abs((a-d)-(c-b));
        if(residual>bestResidual)continue;
        float ax=-z*(a-d)/(a-scene.projection.x),ay=-z*(b-d)/(b-scene.projection.x);
        float variation=max(abs(ax),abs(ay));
        if(variation>=max(.04,z*.025)||(residual==bestResidual&&variation>=bestVariation))continue;
        vec3 X=mat3(scene.farMatrix)*(ray*ax+float(sx)*stepX*(z+ax));
        vec3 Y=mat3(scene.farMatrix)*(ray*ay+float(sy)*stepY*(z+ay));
        vec2 tx=X.xy*vec2(.5,-.5)*vec2(size),ty=Y.xy*vec2(.5,-.5)*vec2(size);
        float determinant=tx.x*ty.y-tx.y*ty.x;
        if(abs(determinant)<=1e-6)continue;
        vec2 candidate=vec2(X.z*ty.y-Y.z*tx.y,tx.x*Y.z-ty.x*X.z)/determinant;
        if(any(isnan(candidate))||any(isinf(candidate))||any(greaterThan(abs(candidate),vec2(policy.w))))continue;
        grad=candidate;bestResidual=residual;bestVariation=variation;coherentFound=true;
    }
    // A shading normal is not a geometry normal. Use it only as an
    // explicitly enabled bounded hypothesis where no coherent quad exists.
    if(!coherentFound&&scene.farParams.z>2.5){
        vec3 n=texelFetch(receiverNormal,pixel,0).xyz;
        if(!any(isnan(n))&&!any(isinf(n))&&dot(n,n)>.25){
            vec3 pn=transpose(inverse(mat3(scene.farMatrix)))*n;
            if(abs(pn.z)>1e-6){
                vec2 candidate=(-pn.xy/pn.z)*vec2(2,-2)/vec2(size);
                if(!any(isnan(candidate))&&!any(isinf(candidate))&&all(lessThanEqual(abs(candidate),vec2(policy.w))))grad=candidate;
            }
        }
    }
 }
 if(farPage && scene.farParams.z>3.5 && d<1.0 && policy.z>.5){
    grad=vec2(0);
    vec4 slopes=texelFetch(receiverNormal,ivec2(gl_FragCoord.xy),0);
    if(scene.farParams.z>4.5)slopes.xy*=1.0/1024.0;
    // Rational depth derivative dz/dd; evaluated inside the raster primitive,
    // not from neighboring resolved depth values.
    if(slopes.w>.5 && !any(isnan(slopes))&&!any(isinf(slopes))){
        vec3 ray=scene.forwardDir.xyz+ndc.x*scene.rightScale.xyz+ndc.y*scene.upScale.xyz;
        vec2 dz=-z*slopes.xy/(d-scene.projection.x);
        vec3 X=mat3(scene.farMatrix)*(ray*dz.x+2.0*scene.projection.z*scene.rightScale.xyz*z);
        vec3 Y=mat3(scene.farMatrix)*(ray*dz.y+2.0*scene.projection.w*scene.upScale.xyz*z);
        vec2 tx=X.xy*vec2(.5,-.5)*vec2(size),ty=Y.xy*vec2(.5,-.5)*vec2(size);
        float determinant=tx.x*ty.y-tx.y*ty.x;
        if(abs(determinant)>1e-6){
            vec2 candidate=vec2(X.z*ty.y-Y.z*tx.y,tx.x*Y.z-ty.x*X.z)/determinant;
            if(!any(isnan(candidate))&&!any(isinf(candidate))&&all(lessThanEqual(abs(candidate),vec2(policy.w))))grad=candidate;
        }
    }
 }
 if(d<1.0){
    if(all(greaterThanEqual(uv,vec2(0)))&&all(lessThan(uv,vec2(1)))&&q.z>=0.0&&q.z<=1.0){
        ivec2 pixel=ivec2(uv*vec2(size));
        if(policy.y<0.5){
            vis=q.z-policy.x<=texelFetch(shadowDepth,pixel+pageOffset,0).r?1.0:0.0;
        }else{
            // Subtexel-continuous tent PCF: bilinearly interpolate a 3x3
            // [1,2,1] tent. Four taps per axis, weights sum to 4.
            vec2 t=uv*vec2(size)-0.5;
            ivec2 origin=ivec2(floor(t))-ivec2(1);
            vec2 f=fract(t);
            vec4 wx=vec4(1.0-f.x,2.0-f.x,1.0+f.x,f.x);
            vec4 wy=vec4(1.0-f.y,2.0-f.y,1.0+f.y,f.y);
            float sum=0.0;
            for(int y=0;y<4;++y)for(int x=0;x<4;++x){
                ivec2 p=origin+ivec2(x,y);
                // No false occlusion from clamping a missing border sample.
                float stored=1.0;
                if(all(greaterThanEqual(p,ivec2(0)))&&all(lessThan(p,size)))
                    stored=texelFetch(shadowDepth,p+pageOffset,0).r;
                float correction=clamp(dot(grad,vec2(p)+0.5-texel),-policy.w,policy.w);
                sum+=wx[x]*wy[y]*(q.z+correction-policy.x<=stored?1.0:0.0);
            }
            vis=clamp(sum/16.0,0.0,1.0);
        }
    }
 }
 result=vec4(vis,vis,vis,1.0);
}
"""
resolve=axis.replace("layout(location=0) out vec4 result;","layout(binding=10) uniform sampler2D visibilityTex;\nlayout(location=0) out vec4 result;")
resolve=resolve.replace("vec3 sum=evalBrdf(base,metal,n,rough,v,scene.sunDirCount.xyz,scene.sunColorLux.rgb*scene.sunColorLux.w);","vec3 sum=evalBrdf(base,metal,n,rough,v,scene.sunDirCount.xyz,scene.sunColorLux.rgb*scene.sunColorLux.w)*texelFetch(visibilityTex,ivec2(gl_FragCoord.xy),0).r;")
assert resolve!=axis
for name,src in (("black_scene_sun_visibility",mask),("black_scene_pbr_shadow_resolve",resolve)):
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
