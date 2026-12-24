#pragma once
#include "physics3d/walk_lab.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace walk_view {
using namespace black::crate_lab;
inline Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec operator-(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec operator*(Vec a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline Vec rotate(Rotation q,Vec p){
    const Vec u{q.x,q.y,q.z},t=cross(u,p)*2;
    return p+t*q.w+cross(u,t);
}
inline std::uint32_t color(unsigned r,unsigned g,unsigned b){return (r<<16)|(g<<8)|b;}
inline std::uint32_t shade(std::uint32_t c,float a) {
    return color(static_cast<unsigned>(((c>>16)&255)*a),static_cast<unsigned>(((c>>8)&255)*a),
        static_cast<unsigned>((c&255)*a));
}
class Frame {
    struct Point {float x,y,invz;};
    std::vector<float> depth_;
    Vec eye_,right_,up_,front_;
    static constexpr float near=.09f;
    static constexpr float focal=370.f;
    Vec camera(Vec p) const {
        const auto d=p-eye_;
        return {dot(d,right_),dot(d,up_),dot(d,front_)};
    }
    Point project(Vec p) const {return {width*.5f+focal*p.x/p.z,height*.5f-focal*p.y/p.z,1/p.z};}
    static float edge(Point a,Point b,float x,float y){return (x-a.x)*(b.y-a.y)-(y-a.y)*(b.x-a.x);}
    void triangle(Point a,Point b,Point c,std::uint32_t rgb) {
        float area=edge(a,b,c.x,c.y);
        if(std::abs(area)<.0001f) return;
        if(area<0){std::swap(b,c);area=-area;}
        const int lo_x=std::max(0,int(std::floor(std::min({a.x,b.x,c.x}))));
        const int hi_x=std::min(width-1,int(std::ceil(std::max({a.x,b.x,c.x}))));
        const int lo_y=std::max(0,int(std::floor(std::min({a.y,b.y,c.y}))));
        const int hi_y=std::min(height-1,int(std::ceil(std::max({a.y,b.y,c.y}))));
        const float ax=c.y-b.y,bx=a.y-c.y,cx=b.y-a.y;
        for(int y=lo_y;y<=hi_y;++y) {
            float u=edge(b,c,lo_x+.5f,y+.5f),v=edge(c,a,lo_x+.5f,y+.5f),w=edge(a,b,lo_x+.5f,y+.5f);
            for(int x=lo_x;x<=hi_x;++x,u+=ax,v+=bx,w+=cx) {
                if(u<-.001f||v<-.001f||w<-.001f) continue;
                const float iz=(u*a.invz+v*b.invz+w*c.invz)/area;
                const auto i=y*width+x;
                if(iz>depth_[i]){depth_[i]=iz;pixels[i]=rgb;}
            }
        }
    }
    void quad(const std::array<Vec,4>& corners,std::uint32_t rgb) {
        std::array<Vec,5> clipped{};
        int n=0;
        auto prev=camera(corners.back());
        for(const auto w:corners) {
            auto now=camera(w);
            if((now.z>=near)!=(prev.z>=near)) {
                auto p=prev+(now-prev)*((near-prev.z)/(now.z-prev.z));
                p.z=near;clipped[n++]=p;
            }
            if(now.z>=near) clipped[n++]=now;
            prev=now;
        }
        for(int i=1;i+1<n;++i) triangle(project(clipped[0]),project(clipped[i]),project(clipped[i+1]),rgb);
    }
    void box(const Pose& p,std::uint32_t base,bool panel=false) {
        constexpr unsigned inds[6][4]={{0,4,6,2},{1,3,7,5},{0,1,5,4},{2,6,7,3},{0,2,3,1},{4,5,7,6}};
        constexpr Vec ns[6]={{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
        std::array<Vec,8> v{};
        for(unsigned i=0;i<8;++i)
            v[i]=p.position+rotate(p.rotation,{(i&1?1:-1)*p.half.x,(i&2?1:-1)*p.half.y,(i&4?1:-1)*p.half.z});
        for(unsigned i=0;i<6;++i) {
            const auto n=rotate(p.rotation,ns[i]);
            const std::array<Vec,4> face{v[inds[i][0]],v[inds[i][1]],v[inds[i][2]],v[inds[i][3]]};
            const auto mid=(face[0]+face[2])*.5f;
            if(dot(eye_-mid,n)<=0) continue;
            const auto light=.46f+.52f*std::max(0.f,dot(n,{-.34f,.78f,-.52f}));
            quad(face,shade(base,light));
            if(!panel) continue;
            std::array<Vec,4> detail{};
            for(unsigned k=0;k<4;++k) detail[k]=mid+(face[k]-mid)*.78f+n*.003f;
            quad(detail,shade(base,light*.74f));
            for(unsigned k=0;k<4;++k) {
                const auto p0=detail[k],v1=(detail[(k+1)%4]-p0)*.13f,v2=(detail[(k+3)%4]-p0)*.13f;
                quad({p0+n*.002f,p0+v1+n*.002f,p0+v1+v2+n*.002f,p0+v2+n*.002f},color(152,178,191));
            }
        }
    }
public:
    static constexpr int width=640,height=360;
    std::vector<std::uint32_t> pixels;
    Frame():depth_(width*height),pixels(width*height){}
    void draw(const WalkSnapshot& s,float roll=0.f,bool hotel=false) {
        std::fill(depth_.begin(),depth_.end(),0.f);
        for(int y=0;y<height;++y) {
            const auto rgb=color(10+y/27,18+y/22,30+y/17);
            std::fill_n(pixels.begin()+y*width,width,rgb);
        }
        eye_=s.player.feet+Vec{0,s.player.view_height,0};
        const auto cy=std::cos(s.player.yaw),sy=std::sin(s.player.yaw);
        const auto cp=std::cos(s.player.pitch),sp=std::sin(s.player.pitch);
        right_={cy,0,-sy}; front_={sy*cp,sp,cy*cp};up_={-sy*sp,cp,-cy*sp};
        const auto r=right_,u=up_;
        right_=r*std::cos(roll)+u*std::sin(roll);
        up_=u*std::cos(roll)-r*std::sin(roll);
        for(int x=-8;x<8;++x) for(int z=-7;z<7;++z) {
            const float a=static_cast<float>(x),b=static_cast<float>(z);
            constexpr float y=.008f,pad=.012f;
            const bool runway=x==-1||x==0;
            const auto rgb=runway?color(47,65,81):((x+z)&1)?color(38,51,63):color(43,56,68);
            quad({Vec{a+pad,y,b+pad},Vec{a+1-pad,y,b+pad},Vec{a+1-pad,y,b+1-pad},Vec{a+pad,y,b+1-pad}},rgb);
        }
        for(std::size_t i=0;i<s.boxes.size();++i) {
            const auto& b=s.boxes[i];
            const auto rgb=i==0?color(38,47,59): b.fixed? (i<=4?color(105,126,150):color(124,155,177)):
                (i==7?color(79,180,205):color(96,150,175));
            const auto hotel_rgb=i==5?color(45,99,114):i==6?color(109,129,150):i<5?rgb:color(118,134,144);
            box(b,hotel?hotel_rgb:rgb,hotel?(i>5 && i!=9 && i!=10 && i!=11):(!b.fixed || i>=5));
        }
        for(float x:{-7.804f,7.804f})
            quad({Vec{x,.68f,-6.8f},Vec{x,.68f,6.8f},Vec{x,.72f,6.8f},Vec{x,.72f,-6.8f}},color(56,158,183));
        for(float z:{-6.804f,6.804f})
            quad({Vec{-7.8f,.68f,z},Vec{7.8f,.68f,z},Vec{7.8f,.72f,z},Vec{-7.8f,.72f,z}},color(56,158,183));
    }
};
}
