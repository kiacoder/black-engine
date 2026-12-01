#version 450
layout(set=0,binding=3) uniform sampler2D shadowDepth;
layout(std140,set=0,binding=5) uniform ShadowTable {vec4 params;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];};
layout(location=0) in vec3 world;
layout(location=0) out vec4 outColor;
void main(){
    float visibility=1.0,selected=0.25;
    if(params.x>0.5){
        vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
        float z=dot(vec4(world,1.0),lightDepth);
        if(z>=0.0&&z<=1.0)for(uint l=0u;l<tableLayout.x;++l){
            float size=levels[l].z*params.z;
            vec2 page=floor(xy/size);
            vec2 local=page-levels[l].xy;
            if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
            uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x);
            uint slot=slots[index/4u][index%4u];
            if(slot>=tableLayout.w)continue;
            float physical=params.z+2.0*params.w;
            vec2 fractional=xy/size-page;
            ivec2 pixel=ivec2(floor(vec2(fractional.x,1.0-fractional.y)*params.z+params.w));
            ivec2 base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
            int radius=params.x>1.5?1:0;
            float sum=0.0;
            for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
                ivec2 q=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
                float stored=texelFetch(shadowDepth,base+q,0).r;
                sum+=(stored>=1.0||z-params.y<=stored)?1.0:0.0;
            }
            visibility=sum/float((2*radius+1)*(2*radius+1));
            selected=1.0/float(l+1u);
            break;
        }
    }
    // Alpha is diagnostic level selection, not a production material alpha.
    outColor= vec4(vec3(.125,.25,.5)+visibility*vec3(2,1,.5),selected);
}
