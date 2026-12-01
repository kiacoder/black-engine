#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F uintBitsToFloat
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
void main(){
    vec3 pos=fragColor,n=vec3(0,0,-1),v=normalize(-pos);
    float rough=.55,metal=.35;vec3 base=vec3(.6,.4,.2);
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
    outColor=vec4(sum,1.0);
}
