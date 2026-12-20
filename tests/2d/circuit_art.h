#pragma once
#include "circuit_assets/sprites.h"
#include "reference_game2d.h"

namespace black::two_d::sample::art {
inline constexpr int scale=3,width=160*scale,height=96*scale;
constexpr std::uint32_t color(unsigned r,unsigned g,unsigned b,unsigned a=255) noexcept {
    return r|(g<<8)|(b<<16)|(a<<24);
}
struct Theme {
    std::uint32_t floor,wall,edge,glow,secondary,deck;
};
inline constexpr std::array<Theme,3> palettes{{
    {color(19,31,43),color(53,78,98),color(103,139,160),color(70,224,255),color(94,147,205),color(14,32,49)},
    {color(28,24,44),color(68,53,92),color(123,97,150),color(178,135,255),color(100,179,236),color(32,26,57)},
    {color(17,30,38),color(42,72,80),color(79,144,146),color(115,255,194),color(108,192,201),color(16,45,46)}
}};
inline const Theme& theme(Course2D course) { return palettes.at(static_cast<std::size_t>(course)); }
inline std::uint32_t shade(std::uint32_t value,int amount) {
    const auto channel=[&](unsigned shift) {
        return static_cast<unsigned>(std::clamp(int((value>>shift)&255u)+amount,0,255));
    };
    return color(channel(0),channel(8),channel(16),value>>24);
}
inline std::uint32_t alpha(std::uint32_t value,unsigned opacity) {
    return (value&0xffffffu)|(opacity<<24);
}
inline void put(ReferenceImage2D& img,int x,int y,std::uint32_t rgba) {
    if(x<0||y<0||x>=int(img.width())||y>=int(img.height()))return;
    auto& p=img.pixel(static_cast<std::uint32_t>(x),static_cast<std::uint32_t>(y));
    p=(rgba>>24)==255?rgba:blend_pixel_2d(rgba,p,Blend2D::alpha);
}
inline void rect(ReferenceImage2D& img,int x,int y,int w,int h,std::uint32_t rgba) {
    for(int py=y;py<y+h;++py)for(int px=x;px<x+w;++px)put(img,px,py,rgba);
}
inline ReferenceImage2D build_deck(Course2D course) {
    const auto& spec=course_spec_2d(course);
    const auto& t=theme(course);
    ReferenceImage2D img(width,height,t.deck);
    constexpr int tile=16*scale;
    for(int ty=0;ty<6;++ty)for(int tx=0;tx<10;++tx) {
        const auto sx=static_cast<std::size_t>(tx),sy=static_cast<std::size_t>(ty);
        const bool wall=spec.tiles[sy][sx]=='#';
        for(int y=0;y<tile;++y)for(int x=0;x<tile;++x) {
            const int grain=((x*13+y*7+(x^y)*3+tx*17+ty*31)%11)-5;
            auto p=shade(wall?t.wall:t.floor,grain+(wall?(23-y)/6:((tx+ty)%2)*4));
            if(x==0||y==0)p=shade(t.deck,-8);
            else if(wall&&(x==2||y==2))p=t.edge;
            else if(wall&&(x>=45||y>=45))p=shade(t.wall,-17);
            else if(!wall&&(x==2||y==2||x==46||y==46))p=shade(t.floor,10);
            else if(!wall&&y%12==8&&x%8==4)p=shade(t.floor,15);
            put(img,tx*tile+x,ty*tile+y,p);
        }
        const int ax=tx*tile,ay=ty*tile;
        const auto dot=wall?shade(t.edge,12):shade(t.floor,28);
        for(int corner:{6,40})for(int other:{6,40})rect(img,ax+corner,ay+other,2,2,dot);
        if(wall) {
            const bool exposed=ty<5 && spec.tiles[sy+1][sx]!='#';
            if(exposed) {
                for(int i=0;i<6;++i)rect(img,ax+5+i*7,ay+41,4,2,
                                           i%2?t.glow:shade(t.wall,-10));
            } else if((tx+ty)%3==0) {
                rect(img,ax+12,ay+20,24,8,shade(t.wall,-27));
                for(int i=0;i<5;++i)rect(img,ax+14+i*4,ay+22,2,4,shade(t.edge,-23));
            } else {
                rect(img,ax+12,ay+23,24,2,shade(t.edge,-18));
                rect(img,ax+16,ay+26,16,2,shade(t.wall,-12));
            }
        } else if((tx+2*ty)%3==0) {
            for(int i=0;i<7;++i)rect(img,ax+8+i*5,ay+22,2,1,shade(t.secondary,-45));
        }
    }
    const auto& split=spec.split;
    const int left=int(split.min.x*scale),right=int(split.max.x*scale);
    const int mid=int((split.min.y+split.max.y)*0.5f*scale);
    for(int x=left;x<right;x+=5)rect(img,x,mid,3,2,alpha(t.glow,143));
    return img;
}
inline const ReferenceImage2D& deck(Course2D course) {
    static const std::array<ReferenceImage2D,3> stages{
        build_deck(Course2D::classic),build_deck(Course2D::switchback),build_deck(Course2D::skyline)};
    return stages.at(static_cast<std::size_t>(course));
}
enum class Heading { up,right,down,left };
inline std::uint32_t ink(char code,const Theme& t,bool ghost) {
    if(ghost) {
        if(code=='C'||code=='B')return color(234,167,255,185);
        if(code=='S')return color(103,52,180,185);
        return color(172,113,243,156);
    }
    switch(code){
    case 'S':return color(9,15,24);
    case 'L':return color(169,190,205);
    case 'H':return color(60,101,132);
    case 'C':return t.glow;
    case 'B':return color(230,255,250);
    case 'G':return color(87,112,139);
    case 'O':return shade(t.edge,-29);
    default:return color(255,255,255);
    }
}
inline void stamp(ReferenceImage2D& out,const std::array<std::string_view,20>& asset,
                  int cx,int cy,const Theme& t,Heading direction=Heading::up,bool ghost=false) {
    for(int y=0;y<20;++y)for(int x=0;x<20;++x) {
        const auto symbol=asset[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
        if(symbol=='.')continue;
        int px=x,py=y;
        switch(direction){
        case Heading::up:break;
        case Heading::right:px=19-y;py=x;break;
        case Heading::down:px=19-x;py=19-y;break;
        case Heading::left:px=y;py=19-x;break;
        }
        put(out,cx-10+px,cy-10+py,ink(symbol,t,ghost));
    }
}
inline ReferenceImage2D compose(Course2D course,const GameSnapshot2D& frame,
                                std::optional<GameSnapshot2D> ghost=std::nullopt,
                                Heading direction=Heading::right,Heading ghost_direction=Heading::right) {
    auto out=deck(course);
    const auto& t=theme(course);
    const auto& goal=course_spec_2d(course).goal;
    const auto center=[](Bounds2D b) {return (b.min+b.max)*0.5f;};
    if(!frame.won) {
        const auto g=center(goal);
        const int x=int(g.x*scale),y=int(g.y*scale);
        const int pulse=int((frame.ticks/4)%8);
        rect(out,x-14,y-14,28,28,alpha(t.glow,static_cast<unsigned>(22+pulse*3)));
        stamp(out,assets::portal,x,y,t);
    }
    if(ghost) {
        const auto g=center(ghost->body);
        const int x=int(g.x*scale),y=int(g.y*scale);
        for(int d=-12;d<=12;++d) {
            if(d%3==0){put(out,x+d,y-12,color(179,111,241,172));put(out,x+d,y+12,color(179,111,241,172));}
        }
        stamp(out,assets::pilot,x,y,t,ghost_direction,true);
    }
    const auto p=center(frame.body);
    const int x=int(p.x*scale),y=int(p.y*scale);
    rect(out,x-10,y+6,20,7,color(3,9,16,142));
    stamp(out,assets::pilot,x,y,t,direction);
    return out;
}
} // namespace black::two_d::sample::art
