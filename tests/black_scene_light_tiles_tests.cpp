#include "scene_light_tiles_v1.h"
#include <iostream>
#include <random>
#include <limits>
using black::horizon::SceneLightTilesV1;
using V=SceneLightTilesV1::V;
int main(){
    std::mt19937 rng(20261201);
    std::uniform_real_distribution<double> unit(0.0,1.0);
    auto rand=[&](double lo,double hi){return lo+(hi-lo)*unit(rng);};
    SceneLightTilesV1 grid;
    unsigned long long checks=0;
    for(unsigned c=0;c<160;++c){
        unsigned w=c%2?1920:1280,h=c%2?1080:720;
        if(c%5==0){w=1279;h=719;}
        const double a=rand(-3.14,3.14),b=rand(-1.3,1.3);
        V f={std::cos(a)*std::cos(b),std::sin(b),std::sin(a)*std::cos(b)};
        V r={-std::sin(a),0,std::cos(a)},u=SceneLightTilesV1::cross(f,r);
        float eye[4]={float(rand(-100,100)),float(rand(-100,100)),float(rand(-100,100)),0};
        float right[4]{},up[4]{},forward[4]{},projection[4]={0,0,1.f/w,1.f/h};
        const double sy=rand(.3,1.2),sx=sy*w/h;
        for(int k=0;k<3;++k){right[k]=float(r[k]*sx);up[k]=float(u[k]*sy);forward[k]=float(f[k]);}
        float lights[32][4]{};
        for(unsigned i=0;i<16;++i){
            const double x=rand(-1.5,1.5),y=rand(-1.5,1.5),z=rand(.01,100);
            const double radius=rand(.02,25);
            for(unsigned k=0;k<3;++k)lights[2*i][k]=float(eye[k]+z*(forward[k]+x*right[k]+y*up[k]));
            lights[2*i][3]=float(radius);
            if(i==0){for(int k=0;k<3;++k)lights[0][k]=eye[k];lights[0][3]=1;}
            if(i==1){for(int k=0;k<3;++k)lights[2][k]=eye[k]-100*forward[k];lights[2][3]=1;}
        }
        if(!grid.build(w,h,eye,right,up,forward,projection,lights,16))return 1;
        const unsigned nx=(w+31)/32,ny=(h+31)/32;
        for(unsigned t=0;t<nx*ny;++t)if(!(grid.masks[t]&1u)||(grid.masks[t]&2u))return 2;
        for(unsigned i=0;i<16;++i)for(unsigned j=0;j<320;++j){
            // Oracle projects random points on or inside each light sphere.
            double zz=rand(-1,1),ang=rand(0,6.28318530718);
            double rr=std::sqrt(1-zz*zz),dist=lights[2*i][3]*(j%2?1.0:std::cbrt(unit(rng)));
            V p={lights[2*i][0]+dist*rr*std::cos(ang)-eye[0],
                 lights[2*i][1]+dist*rr*std::sin(ang)-eye[1],
                 lights[2*i][2]+dist*zz-eye[2]};
            double z=SceneLightTilesV1::dot(p,f);if(z<=0)continue;
            double x=(SceneLightTilesV1::dot(p,r)/(z*sx)+1)*.5*w;
            double y=(SceneLightTilesV1::dot(p,u)/(z*sy)+1)*.5*h;
            if(x<0||x>=w||y<0||y>=h)continue;
            ++checks;
            unsigned tile=(unsigned(y)/32)*nx+unsigned(x)/32;
            if(!(grid.masks[tile]&(1u<<i))){std::cerr<<"miss "<<c<<" "<<i<<" "<<x<<" "<<y<<"\n";return 3;}
        }
        if(!grid.build(w,h,eye,right,up,forward,projection,lights,0))return 4;
        for(auto mask:grid.masks)if(mask)return 5;
        if(grid.build(w,h,eye,right,up,forward,projection,lights,17))return 6;
        projection[2]=std::numeric_limits<float>::quiet_NaN();
        if(grid.build(w,h,eye,right,up,forward,projection,lights,16))return 7;
    }
    if(checks<100000)return 8;
    std::cout<<"PASS 160 cameras, "<<checks<<" projected light-sphere points; eye, behind-camera, partial tiles, empty and invalid inputs\n";
}
