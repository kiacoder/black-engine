#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=10,std140) uniform AtmosphereV1 {
    vec4 radiiScaleHeights;
    vec4 rayleighScattering;
    vec4 mieScatteringPhase;
    vec4 mieExtinction;
    vec4 ozoneAbsorption;
    vec4 ozoneLayer;
    vec4 groundAlbedo;
    vec4 reserved;
} atmosphere;

float ozoneDensity(float altitude) {
    return max(
        0.0,
        1.0-abs(altitude-atmosphere.ozoneLayer.x)/
            atmosphere.ozoneLayer.y);
}

void main() {
    const float lutWidth=256.0;
    const float lutHeight=64.0;
    const int sampleCount=64;

    float u=clamp(gl_FragCoord.x/lutWidth,0.0,1.0);
    float v=clamp(gl_FragCoord.y/lutHeight,0.0,1.0);
    float bottom=atmosphere.radiiScaleHeights.x;
    float top=atmosphere.radiiScaleHeights.y;
    float H=sqrt(max(0.0,top*top-bottom*bottom));
    float rho=H*v;
    float height=sqrt(rho*rho+bottom*bottom);
    float dMin=top-height;
    float dMax=rho+H;
    float d=dMin+u*(dMax-dMin);
    float mu=1.0;
    if (d>0.001)
        mu=clamp(
            (H*H-rho*rho-d*d)/(2.0*height*d),-1.0,1.0);
    float sinTheta=sqrt(max(0.0,1.0-mu*mu));
    vec3 origin=vec3(0.0,height,0.0);
    vec3 direction=vec3(sinTheta,mu,0.0);

    float step=d/float(sampleCount);
    vec3 opticalDepth=vec3(0.0);
    for (int i=0;i<sampleCount;++i) {
        float t=(float(i)+0.5)*step;
        vec3 p=origin+direction*t;
        float altitude=max(0.0,length(p)-bottom);
        float rayleigh=exp(
            -altitude/atmosphere.radiiScaleHeights.z);
        float mie=exp(-altitude/atmosphere.radiiScaleHeights.w);
        float ozone=ozoneDensity(altitude);
        vec3 extinction=
            atmosphere.rayleighScattering.xyz*rayleigh +
            atmosphere.mieExtinction.xyz*mie +
            atmosphere.ozoneAbsorption.xyz*ozone;
        opticalDepth+=extinction*step;
    }
    outColor=vec4(clamp(exp(-opticalDepth),0.0,1.0),1.0);
}
