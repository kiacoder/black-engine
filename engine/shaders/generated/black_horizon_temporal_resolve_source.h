R"BH(#version 450
// Experimental static-world temporal resolve. Integration requires persistent
// HDR/depth histories, exact camera matrices and graph-managed resource lifetimes.
// Matrices use column vectors and Vulkan clip space (depth 0..1).
layout(set=0,binding=0) uniform sampler2D currentColor;
layout(set=0,binding=1) uniform sampler2D currentDepth;
layout(set=0,binding=2) uniform sampler2D historyColor;
layout(set=0,binding=3) uniform sampler2D historyDepth;
layout(set=0,binding=4,std140) uniform TemporalCamera {
    mat4 currentClipToWorld;
    mat4 previousWorldToClip;
    // x: history enabled, y: max history weight, z: absolute depth tolerance,
    // w: relative linear-depth tolerance.
    vec4 controls;
    // z_ndc = A + B / viewDistance; x=A, y=B.
    vec4 previousDepthProjection;
} camera;
layout(location=0) out vec4 resolved;
vec3 ycocg(vec3 c){return vec3(dot(c,vec3(.25,.5,.25)),.5*(c.r-c.b),.5*c.g-.25*(c.r+c.b));}
vec3 rgb(vec3 c){return vec3(c.x+c.y-c.z,c.x+c.z,c.x-c.y-c.z);}
void main(){
    ivec2 size=textureSize(currentColor,0),p=ivec2(gl_FragCoord.xy);
    vec3 now=texelFetch(currentColor,p,0).rgb;
    float depth=texelFetch(currentDepth,p,0).r;
    bool packedDepth=camera.previousDepthProjection.z>.5;
    float savedDepth=packedDepth?((isnan(depth)||isinf(depth))?1.0:clamp(depth,0.0,1.0)):1.0;
    resolved=vec4(now,savedDepth);
    if(camera.controls.x<.5)return;
    if(depth<0.0||depth>=.999999||isnan(depth)||isinf(depth))return;
    vec2 uv=(vec2(p)+.5)/vec2(size);
    vec4 world=camera.currentClipToWorld*vec4(uv*2.0-1.0,depth,1.0);
    if(abs(world.w)<1.e-7||any(isnan(world))||any(isinf(world)))return;
    vec4 prev=camera.previousWorldToClip*vec4(world.xyz/world.w,1.0);
    if(prev.w<=1.e-7||any(isnan(prev))||any(isinf(prev)))return;
    vec3 ndc=prev.xyz/prev.w;vec2 prevUv=ndc.xy*.5+.5;
    if(any(lessThan(prevUv,vec2(0)))||any(greaterThanEqual(prevUv,vec2(1)))||ndc.z<0.0||ndc.z>=1.0)return;
    // Validate all contributing history samples independently. Do not mix
    // foreground/background across disocclusions at a bilinear footprint.
    ivec2 hs=textureSize(historyColor,0);
    if(any(notEqual(hs,textureSize(historyDepth,0))))return;
    vec2 hp=prevUv*vec2(hs)-.5;ivec2 h0=ivec2(floor(hp));vec2 frac=fract(hp);
    vec3 history=vec3(0);float support=0.0;
    float a=camera.previousDepthProjection.x,b=camera.previousDepthProjection.y;
    float denom=ndc.z-a;
    if(abs(denom)<1.e-9)return;
    float predicted=b/denom;
    if(predicted<=0.0||isinf(predicted)||isnan(predicted))return;
    float tolerance=max(camera.controls.z,camera.controls.w*predicted);
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 h=h0+ivec2(x,y);
        if(any(lessThan(h,ivec2(0)))||any(greaterThanEqual(h,hs)))continue;
        vec4 oldDepth=texelFetch(historyDepth,h,0);
        float z=packedDepth?oldDepth.a:oldDepth.r;
        if(z<0.0||z>=.999999||isnan(z)||isinf(z))continue;
        float dz=z-a;
        if(abs(dz)<1.e-9)continue;
        float actual=b/dz;
        if(actual<=0.0||isinf(actual)||isnan(actual)||abs(actual-predicted)>tolerance)continue;
        float weight=(x==0?1.0-frac.x:frac.x)*(y==0?1.0-frac.y:frac.y);
        history+=texelFetch(historyColor,h,0).rgb*weight;support+=weight;
    }
    if(support<.5)return;
    history/=support;
    vec3 lo=vec3(1.e30),hi=vec3(-1.e30);
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
        vec3 c=ycocg(texelFetch(currentColor,clamp(p+ivec2(x,y),ivec2(0),size-1),0).rgb);
        lo=min(lo,c);hi=max(hi,c);
    }
    history=max(rgb(clamp(ycocg(history),lo,hi)),vec3(0));
    float motion=length((prevUv-uv)*vec2(size));
    float weight=clamp(camera.controls.y,0.0,.95)*support*exp2(-motion*.08);
    // High radiance disagreement commonly signals moving specular highlights,
    // uncovered texture detail, or an unmodelled transparent surface. Reduce
    // temporal blending there rather than dragging the previous color along.
    float nowL=max(dot(now,vec3(.2126,.7152,.0722)),0.0);
    float oldL=max(dot(history,vec3(.2126,.7152,.0722)),0.0);
    float relative=abs(nowL-oldL)/max(max(nowL,oldL),.02);
    float reactive=1.0-smoothstep(.15,.65,relative);
    weight*=reactive;
    resolved=vec4(mix(now,history,weight),savedDepth);
}
)BH"
