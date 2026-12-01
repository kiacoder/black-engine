#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
void main() {
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=textureLod(normalTexture,fragUv,0.0).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*textureLod(emissiveTexture,fragUv,0.0).rgb),
        outputAlpha);
}
