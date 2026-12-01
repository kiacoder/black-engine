#version 450
layout(set=0,binding=3) uniform sampler2D shadowDepth;
layout(std140,set=0,binding=5) uniform ShadowReceiver {vec4 params; uvec4 slots;};
layout(location=0) out vec4 outColor;
void main(){
    float visibility=1.0;
    if(params.x>0.5){
        ivec2 pixel=ivec2(gl_FragCoord.xy);
        // Logical window is 2x2, row zero in screen space maps to
        // the higher light-space Y page. Never filter across slots.
        int interior=int(params.z)-2*int(params.w);
        ivec2 logical=pixel/interior;
        uint slot=slots[(1-logical.y)*2+logical.x];
        if(slot>=4u){
            outColor=vec4(2.125,1.25,1,1);return;
        }
        pixel=pixel-logical*interior+ivec2(int(params.w),int(params.w));
        ivec2 base=ivec2(int(slot%2u),int(slot/2u))*int(params.z);
        int radius=params.x>1.5?1:0;
        float sum=0.0;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 q=clamp(pixel+ivec2(x,y),ivec2(0),ivec2(int(params.z)-1));
            sum+=(gl_FragCoord.z-params.y<=texelFetch(shadowDepth,base+q,0).r)?1.0:0.0;
        }
        visibility=sum/float((2*radius+1)*(2*radius+1));
    }
    outColor=vec4(vec3(.125,.25,.5)+visibility*vec3(2,1,.5),1);
}
