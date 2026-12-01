#pragma once
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>
#include <array>
namespace black::horizon {
// Appended to the 144-word point-shadow table. Offsets are relative to
// this chart table, not the underlying resource. Fixed 12-word records:
// group, face, width, height, plane, u0,v0,u1,v1, thickness, offset, reserved.
// U,V are ascending world axes excluding face/2. Samples: RGB, valid/count.
inline bool ValidateGiSurfaceTableV1(std::span<const std::uint32_t> t,unsigned groups,bool sparseGroups=false) noexcept{
    if(t.empty()||groups<1||groups>7||t[0]<1||t[0]>16||t.size()<1+12ull*t[0]||t.size()>1+16*12+4*262144ull)return false;
    const auto f=[](std::uint32_t v){return std::bit_cast<float>(v);};
    std::uint64_t end=1+12ull*t[0];
    std::array<bool,8> seen{};
    for(unsigned i=0;i<t[0];++i){
        const auto p=1+i*12,group=t[p],face=t[p+1],w=t[p+2],h=t[p+3];
        if(!group||group>groups||face>5||w<2||h<2||w>512||h>512||t[p+10]!=end||t[p+11])return false;
        seen[group]=true;
        for(unsigned j=4;j<=9;++j)if(!std::isfinite(f(t[p+j]))||std::abs(f(t[p+j]))>1e5f)return false;
        if(f(t[p+5])>=f(t[p+7])||f(t[p+6])>=f(t[p+8])||f(t[p+9])<=0||f(t[p+9])>.1f)return false;
        for(unsigned j=0;j<i;++j){
            const unsigned q=1+j*12;
            if(t[q]==group&&t[q+1]==face&&std::abs(f(t[q+4])-f(t[p+4]))<=f(t[q+9])+f(t[p+9])&&
               f(t[q+5])<f(t[p+7])&&f(t[p+5])<f(t[q+7])&&f(t[q+6])<f(t[p+8])&&f(t[p+6])<f(t[q+8]))return false;
        }
        const auto stop=end+4ull*w*h;
        if(stop>t.size())return false;
        for(;end<stop;end+=4){
            const auto m=t[end+3];
            if(m!=0&&(m<257||m>264))return false;
            for(unsigned c=0;c<3;++c){float v=f(t[end+c]);if(!std::isfinite(v)||v<0||v>1e6f||(!m&&v!=0))return false;}
        }
    }
    for(unsigned i=1;i<=groups;++i)if(!sparseGroups&&!seen[i])return false;
    return end==t.size();
}
}
