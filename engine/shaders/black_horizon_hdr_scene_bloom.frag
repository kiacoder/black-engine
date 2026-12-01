#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D sceneHdr;

vec3 mappedAt(ivec2 p,ivec2 size,float exposure){
    vec3 radiance=max(texelFetch(sceneHdr,clamp(p,ivec2(0,0),size-ivec2(1,1)),0).rgb,vec3(0,0,0))*exposure;
    return clamp((radiance*(2.51*radiance+0.03))/(radiance*(2.43*radiance+0.59)+0.14),0.0,1.0);
}
float perceptualLuma(vec3 c){return sqrt(max(dot(c,vec3(0.2126,0.7152,0.0722)),0.0));}
vec3 mappedBilinear(vec2 p,ivec2 size,float exposure){
    ivec2 i=ivec2(floor(p));vec2 f=p-vec2(i);
    vec3 a=mix(mappedAt(i,size,exposure),mappedAt(i+ivec2(1,0),size,exposure),f.x);
    vec3 b=mix(mappedAt(i+ivec2(0,1),size,exposure),mappedAt(i+ivec2(1,1),size,exposure),f.x);
    return mix(a,b,f.y);
}
vec3 spatialAA(ivec2 p,ivec2 size,float exposure){
    vec3 center=mappedAt(p,size,exposure);
    float m=perceptualLuma(center);
    float nw=perceptualLuma(mappedAt(p+ivec2(-1,-1),size,exposure));
    float ne=perceptualLuma(mappedAt(p+ivec2(1,-1),size,exposure));
    float sw=perceptualLuma(mappedAt(p+ivec2(-1,1),size,exposure));
    float se=perceptualLuma(mappedAt(p+ivec2(1,1),size,exposure));
    float lo=min(m,min(min(nw,ne),min(sw,se)));
    float hi=max(m,max(max(nw,ne),max(sw,se)));
    float contrast=hi-lo;
    if(contrast<max(0.035,hi*0.12))return center;
    vec2 tangent=vec2((sw+se)-(nw+ne),(nw+sw)-(ne+se));
    float magnitude=max(abs(tangent.x),abs(tangent.y));
    if(magnitude<1.e-5)return center;
    // The local gradient determines the edge tangent. Limit the footprint
    // to avoid erasing narrow features and monitor text.
    tangent=tangent/magnitude;
    vec3 a=mappedBilinear(vec2(p)-tangent*0.65,size,exposure);
    vec3 b=mappedBilinear(vec2(p)+tangent*0.65,size,exposure);
    vec3 candidate=(a+b)*0.5;
    float l=perceptualLuma(candidate);
    if(l<lo||l>hi)return center;
    // Isolated and conflicting gradients indicate fine detail, not a
    // coherent silhouette. Preserve those features instead of smearing them.
    float coherence=magnitude/max(2.0*contrast,1.e-6);
    float strength=min(0.75,contrast/max(hi,0.035))*smoothstep(0.60,0.95,coherence);
    return mix(center,candidate,strength);
}

vec3 bloomBright(ivec2 p,ivec2 size,float exposure){
    vec3 c=max(texelFetch(sceneHdr,clamp(p,ivec2(0,0),size-ivec2(1,1)),0).rgb,vec3(0,0,0))*exposure;
    float l=max(c.r,max(c.g,c.b));
    // Soft knee around exposed HDR brightness 1.0; no negative radiance.
    float soft=clamp(l-0.5,0.0,1.0);
    float contribution=max(l-1.0,soft*soft*0.25)/max(l,1.e-5);
    return c*contribution;
}
vec3 bloomGather(ivec2 p,ivec2 size,float exposure){
    // Bounded 17-tap, two-ring optical glare approximation. Scale radii
    // with resolution so the screen-space extent remains consistent.
    int a=max(1,int(float(size.y)/270.0+0.5)),b=a*3;
    vec3 sum=bloomBright(p,size,exposure)*0.12;
    sum+=(bloomBright(p+ivec2(a,0),size,exposure)+bloomBright(p+ivec2(-a,0),size,exposure)+bloomBright(p+ivec2(0,a),size,exposure)+bloomBright(p+ivec2(0,-a),size,exposure))*0.09;
    sum+=(bloomBright(p+ivec2(a,a),size,exposure)+bloomBright(p+ivec2(-a,a),size,exposure)+bloomBright(p+ivec2(a,-a),size,exposure)+bloomBright(p+ivec2(-a,-a),size,exposure))*0.05;
    sum+=(bloomBright(p+ivec2(b,0),size,exposure)+bloomBright(p+ivec2(-b,0),size,exposure)+bloomBright(p+ivec2(0,b),size,exposure)+bloomBright(p+ivec2(0,-b),size,exposure))*0.05;
    sum+=(bloomBright(p+ivec2(b,b),size,exposure)+bloomBright(p+ivec2(-b,b),size,exposure)+bloomBright(p+ivec2(b,-b),size,exposure)+bloomBright(p+ivec2(-b,-b),size,exposure))*0.03;
    return sum*0.08;
}
vec3 filmicMap(vec3 radiance){
    return clamp((radiance*(2.51*radiance+0.03))/(radiance*(2.43*radiance+0.59)+0.14),0.0,1.0);
}
vec3 encodeDisplay(vec3 c){
    c=clamp(c,0.0,1.0);
    vec3 lo=12.92*c;
    vec3 hi=1.055*pow(c,vec3(1.0/2.4,1.0/2.4,1.0/2.4))-0.055;
    return vec3(c.x<=0.0031308?lo.x:hi.x,c.y<=0.0031308?lo.y:hi.y,c.z<=0.0031308?lo.z:hi.z);
}
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy),size=textureSize(sceneHdr,0);float exposure=max(fragColor.r,0.00001);
    vec3 base=max(texelFetch(sceneHdr,p,0).rgb,vec3(0,0,0))*exposure;
    vec3 aa=spatialAA(p,size,exposure);
    vec3 glare=filmicMap(base+bloomGather(p,size,exposure))-filmicMap(base);
    outColor=vec4(encodeDisplay(clamp(aa+glare,0.0,1.0)),1.0);
}
