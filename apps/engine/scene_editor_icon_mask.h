#pragma once
#include "lucide_editor_icon_atlas.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
namespace black::app::editor_icon_mask {
using namespace lucide_editor_icons;
using Mask=std::array<std::uint8_t,size*size>;
inline int Base64Digit(char c)noexcept{
    if(c>='A'&&c<='Z')return c-'A';
    if(c>='a'&&c<='z')return c-'a'+26;
    if(c>='0'&&c<='9')return c-'0'+52;
    if(c=='+')return 62;
    if(c=='/')return 63;
    return -1;
}
struct Atlas {
    std::array<Mask,spans.size()> masks{};
    bool valid=false;
    Atlas()noexcept {
        constexpr std::size_t encoded=sizeof(rle_base64)-1;
        if(encoded%4)return;
        std::array<std::uint8_t,rle_size> bytes{};std::size_t n=0;
        for(std::size_t i=0;i<encoded;i+=4){
            const int a=Base64Digit(rle_base64[i]),b=Base64Digit(rle_base64[i+1]);
            const bool p2=rle_base64[i+2]=='=',p3=rle_base64[i+3]=='=';
            const int c=p2?0:Base64Digit(rle_base64[i+2]),d=p3?0:Base64Digit(rle_base64[i+3]);
            if(a<0||b<0||c<0||d<0||(p2&&!p3)||((p2||p3)&&i+4!=encoded))return;
            if(n>=bytes.size())return;
            bytes[n++]=std::uint8_t((a<<2)|(b>>4));
            if(!p2){if(n>=bytes.size())return;bytes[n++]=std::uint8_t((b<<4)|(c>>2));}
            if(!p3){if(n>=bytes.size())return;bytes[n++]=std::uint8_t((c<<6)|d);}
        }
        if(n!=bytes.size())return;
        for(std::size_t i=0;i<spans.size();++i){
            const auto span=spans[i];if(span.offset>n||span.count>n-span.offset)return;
            auto& mask=masks[i];std::size_t pixel=0;bool transparent=false,opaque=false;
            for(std::size_t j=span.offset;j<std::size_t(span.offset)+span.count;++j){
                const unsigned run=(bytes[j]>>4)+1,alpha=(bytes[j]&15)*17;
                if(run>mask.size()-pixel)return;
                std::fill_n(mask.begin()+pixel,run,std::uint8_t(alpha));pixel+=run;
                transparent|=alpha==0;opaque|=alpha>0;
            }
            if(pixel!=mask.size()||!transparent||!opaque)return;
        }
        valid=true;
    }
};
inline const Atlas& Data()noexcept{static const Atlas atlas;return atlas;}
// Exact area-weighted resampling of the upstream raster mask. The source
// uses 4x SVG resolution, not a font substitution or generated icon design.
inline std::uint8_t Coverage(std::size_t icon,unsigned x,unsigned y,unsigned dst)noexcept{
    const auto& atlas=Data();
    if(!atlas.valid||icon>=atlas.masks.size()||!dst||dst>128||x>=dst||y>=dst)return 0;
    const auto& mask=atlas.masks[icon];
    const unsigned x0=x*size,x1=(x+1)*size,y0=y*size,y1=(y+1)*size;
    std::uint32_t sum=0;
    for(unsigned sy=y0/dst;sy<(y1+dst-1)/dst;++sy){
        const unsigned wy=(std::min)(y1,(sy+1)*dst)-(std::max)(y0,sy*dst);
        for(unsigned sx=x0/dst;sx<(x1+dst-1)/dst;++sx){
            const unsigned wx=(std::min)(x1,(sx+1)*dst)-(std::max)(x0,sx*dst);
            sum+=std::uint32_t(mask[std::size_t(sy)*size+sx])*wx*wy;
        }
    }
    return std::uint8_t((sum+size*size/2)/(size*size));
}
inline std::uint32_t Premultiplied(std::uint8_t alpha,unsigned red,unsigned green,unsigned blue)noexcept{
    return (std::uint32_t(alpha)<<24)|((red*alpha+127)/255<<16)|((green*alpha+127)/255<<8)|((blue*alpha+127)/255);
}
}
