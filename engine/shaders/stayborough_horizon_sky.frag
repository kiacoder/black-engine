#version 450
// Stayborough's bounded Project Horizon-inspired ground-level sky.
// Varying carries a world-space view ray, not a vertex color.
layout(location=0) in vec3 viewRay;
layout(location=0) out vec4 outColor;
const vec3 sun = vec3(-0.54160,0.43049,0.72143);
float hash2(ivec2 cell) {
    uint h=(uint(cell.x)*0x9e3779b9u)^(uint(cell.y)*0x85ebca6bu)^0xc2b2ae35u;
    h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
    return float(h&65535u)/65535.0;
}
float noise2(vec2 xy) {
    ivec2 c=ivec2(floor(xy));vec2 u=fract(xy);u=u*u*(3.0-2.0*u);
    return mix(mix(hash2(c),hash2(c+ivec2(1,0)),u.x),
               mix(hash2(c+ivec2(0,1)),hash2(c+ivec2(1,1)),u.x),u.y);
}
void main() {
    vec3 ray=normalize(viewRay);
    float sc=max(dot(ray,sun),0.0);
    float h=max(ray.y,0.0);
    vec3 zenith=vec3(.155,.366,.630);
    vec3 horizon=vec3(.748,.821,.885);
    float air=exp(-h*4.4);
    vec3 sky=mix(zenith,horizon,air);
    sky+=vec3(.33,.235,.115)*(pow(sc,18.0)*.70+pow(sc,115.0)*.30);
    // Flat cloud deck with a finite grazing path to approximate curvature.
    float inv=1.0/max(.10,ray.y+.07);
    vec2 p=ray.xz*(2.25*inv)+vec2(2.4,-1.7);
    float n=.61*noise2(p)+.25*noise2(p*2.17+7.0)+.10*noise2(p*4.36-5.0)+.04*noise2(p*8.6+3.0);
    float cover=smoothstep(.47,.67,n)*smoothstep(.045,.15,ray.y)*.96;
    float rim=(1.0-smoothstep(.12,.29,noise2(p+sun.xz*.19)-n+.15))*.48+pow(sc,12.0)*.36;
    vec3 cloud=mix(vec3(.63,.704,.805),vec3(.99,.968,.897),clamp(.19+rim+.38*smoothstep(.53,.71,n),0.0,1.0));
    sky=mix(sky,cloud,cover);
    sky=mix(sky,vec3(1,.982,.894),smoothstep(.99965,.99987,sc)*(1.0-cover));
    float a=atan(ray.x,ray.z);
    float farH=.150+.022*sin(a*8.+1.2)+.012*sin(a*19.)+.006*sin(a*37.);
    float nearH=.103+.019*sin(a*10.-.46)+.009*sin(a*24.);
    sky=mix(sky,vec3(.581,.693,.784),(1.0-smoothstep(farH-.004,farH+.004,ray.y))*.88);
    sky=mix(sky,vec3(.426,.565,.667),(1.0-smoothstep(nearH-.004,nearH+.004,ray.y))*.82);
    outColor=vec4(clamp(sky,0.0,1.0),1.0);
}
