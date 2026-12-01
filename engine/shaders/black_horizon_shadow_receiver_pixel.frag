#version 450
layout(set=0,binding=3) uniform sampler2D shadowDepth;
layout(std140,set=0,binding=5) uniform ShadowReceiver {vec4 params;};
layout(location=0) out vec4 outColor;
void main(){
    float visibility=1.0;
    if(params.x>0.5){
        ivec2 pixel=ivec2(gl_FragCoord.xy);
        int radius=params.x>1.5?1:0;
        float sum=0.0;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 q=clamp(pixel+ivec2(x,y),ivec2(0),ivec2(int(params.z)-1));
            sum+=(gl_FragCoord.z-params.y<=texelFetch(shadowDepth,q,0).r)?1.0:0.0;
        }
        visibility=sum/float((2*radius+1)*(2*radius+1));
    }
    outColor=vec4(vec3(.125,.25,.5)+visibility*vec3(2,1,.5),1);
}
