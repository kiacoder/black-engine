#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <limits>

// Diagnostic 32x32 screen tiles, 16 punctual lights, up to 1080p.
// Planes are derived from the exact camera-ray basis, not an assumed FOV.
namespace black::horizon {
struct SceneLightTilesV1 {
    static constexpr unsigned tileSize=32, maxTiles=2048;
    using V=std::array<double,3>;
    std::array<std::uint32_t,maxTiles> masks{};
    static V cross(V a,V b) {return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
    static double dot(V a,V b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
    static V scaled(V a,double s) {return {a[0]*s,a[1]*s,a[2]*s};}
    static V add(V a,V b) {return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
    static V read(const float* p) {return {p[0],p[1],p[2]};}
    static V plane(V axis,V other,V f,double t) {
        auto n=cross(other,add(f,scaled(axis,t)));
        double len=std::sqrt(dot(n,n)), sign=dot(n,axis);
        if(!std::isfinite(len)||len<1e-12||std::abs(sign)<1e-12)return {};
        return scaled(n,(sign>0?1.0:-1.0)/len);
    }
    bool build(unsigned w,unsigned h,const float* eye,const float* right,const float* up,
               const float* forward,const float* projection,const float (&lights)[32][4],unsigned count) {
        if(!w||!h||w>1920||h>1080||count>16)return false;
        const unsigned nx=(w+31)/32,ny=(h+31)/32;
        if(nx*ny>maxTiles)return false;
        masks.fill(0);
        const auto e=read(eye),r=read(right),u=read(up),f=read(forward);
        if(!std::isfinite(dot(e,e))||!std::isfinite(dot(r,r))||
           !std::isfinite(dot(u,u))||!std::isfinite(dot(f,f))||
           !std::isfinite(projection[2])||!std::isfinite(projection[3])||
           std::abs(double(projection[2])*w-1.0)>1e-5||
           std::abs(double(projection[3])*h-1.0)>1e-5)return false;
        std::array<V,61> xs{};std::array<V,35> ys{};
        for(unsigned x=0;x<=nx;++x)xs[x]=plane(r,u,f,2.0*std::min(w,x*32)*projection[2]-1.0);
        for(unsigned y=0;y<=ny;++y)ys[y]=plane(u,r,f,2.0*std::min(h,y*32)*projection[3]-1.0);
        for(unsigned x=0;x<=nx;++x)if(dot(xs[x],xs[x])<0.99)return false;
        for(unsigned y=0;y<=ny;++y)if(dot(ys[y],ys[y])<0.99)return false;
        for(unsigned i=0;i<count;++i){
            const auto pr=read(lights[i*2]), d=add(pr,scaled(e,-1));
            const double radius=lights[i*2][3];
            if(!std::isfinite(radius)||radius<=0||!std::isfinite(dot(d,d)))return false;
            // Expand for floating point ray reconstruction and coordinate rounding.
            const double bound=radius+0.01+0.00005*(std::sqrt(dot(d,d))+std::sqrt(dot(e,e))+radius);
            for(unsigned y=0;y<ny;++y){
                if(dot(ys[y],d)<-bound||dot(ys[y+1],d)>bound)continue;
                for(unsigned x=0;x<nx;++x)
                    if(dot(xs[x],d)>=-bound&&dot(xs[x+1],d)<=bound)masks[y*nx+x]|=1u<<i;
            }
        }
        return true;
    }
};
}
