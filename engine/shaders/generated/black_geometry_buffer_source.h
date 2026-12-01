R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 albedo;
layout(location=1) out vec4 normalRoughness;
void main(){
    albedo=vec4(fragColor,1.0);
    normalRoughness=vec4(0.5,0.5,1.0,0.25);
}
)BH"
