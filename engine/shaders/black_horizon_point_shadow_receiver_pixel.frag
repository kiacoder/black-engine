#version 450
layout(set=0,binding=3) uniform sampler2D shadowDepth;
layout(std140,set=0,binding=5) uniform PointShadowTable {vec4 lightRadius;vec4 projection;uvec4 atlasLayout;uvec4 slots0;uvec4 slots1;vec4 receivers[48];};
layout(location=0) out vec4 outColor;
float PointShadowVisibilityV1(vec3 world){
    vec3 q=world-lightRadius.xyz,a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<projection.x||dot(q,q)>lightRadius.w*lightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?slots0[f]:slots1[f-4u];
    if(slot>=atlasLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*projection.y);
    int tile=int(atlasLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%atlasLayout.y,slot/atlasLayout.y)*tile;
    float depth=lightRadius.w/(lightRadius.w-projection.x)*(1.0-projection.x/z);
    if(projection.w<0.5)return depth-projection.z<=texelFetch(shadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth-projection.z<=texelFetch(shadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
void main(){
    uint i=uint(gl_FragCoord.y)*6u+uint(gl_FragCoord.x);
    float visibility=PointShadowVisibilityV1(receivers[min(i,47u)].xyz);
    outColor=vec4(visibility,0.75*visibility,0.25,1.0);
}
