#pragma once
#include "render_queue2d.h"
#include <map>
#include <utility>
namespace black::two_d {
class Texture2D {
    std::uint32_t width_,height_;
    std::vector<std::uint32_t> pixels_;
    // The checked sampler clamps all indices before reading owned texels.
    friend std::uint32_t sample_texture_2d(const Texture2D&,Vec2,Filter2D);
public:
    Texture2D(std::uint32_t w,std::uint32_t h,std::vector<std::uint32_t> pixels):
        width_(w),height_(h),pixels_(std::move(pixels)) {
        if (!w || !h || w>4096 || h>4096 || pixels_.size()!=std::size_t(w)*h)
            throw std::invalid_argument("invalid CPU texture");
    }
    Texture2D(const Texture2D&)=default;
    Texture2D& operator=(const Texture2D& other) {
        if(this!=&other) { Texture2D copy(other); *this=std::move(copy); }
        return *this;
    }
    Texture2D(Texture2D&& other) noexcept
        :width_(std::exchange(other.width_,0)),height_(std::exchange(other.height_,0)),
         pixels_(std::move(other.pixels_)) {other.pixels_.clear();}
    Texture2D& operator=(Texture2D&& other) noexcept {
        if(this!=&other) {
            pixels_=std::move(other.pixels_);
            width_=std::exchange(other.width_,0); height_=std::exchange(other.height_,0);
            other.pixels_.clear();
        }
        return *this;
    }
    bool valid() const noexcept {return width_!=0&&height_!=0&&pixels_.size()==std::size_t(width_)*height_;}
    std::uint32_t width() const noexcept { return width_; }
    std::uint32_t height() const noexcept { return height_; }
    std::uint32_t pixel(std::uint32_t x,std::uint32_t y) const {
        if (x>=width_ || y>=height_) throw std::out_of_range("texture coordinate");
        return pixels_[std::size_t(y)*width_+x];
    }
};
class TextureStore2D {
    std::map<std::uint64_t,Texture2D> textures_;
public:
    void set(std::uint64_t id,Texture2D texture) {
        if (!id || !texture.valid()) throw std::invalid_argument("invalid texture registration");
        textures_.insert_or_assign(id,std::move(texture));
    }
    bool erase(std::uint64_t id) { return textures_.erase(id)!=0; }
    const Texture2D* find(std::uint64_t id) const {
        const auto it=textures_.find(id);
        return it==textures_.end()?nullptr:&it->second;
    }
};
inline std::uint32_t sample_texture_2d(const Texture2D& texture,Vec2 uv,Filter2D filter) {
    if (!texture.valid() || !finite(uv)) throw std::invalid_argument("invalid texture sample");
    const double u=std::clamp(double(uv.x),0.0,1.0),v=std::clamp(double(uv.y),0.0,1.0);
    const auto clamp_index=[](double n,std::uint32_t size) {
        return static_cast<std::uint32_t>(std::clamp(n,0.0,double(size-1)));
    };
    const auto texel=[&](std::uint32_t x,std::uint32_t y) noexcept {
        return texture.pixels_[std::size_t(y)*texture.width_+x];
    };
    if (filter==Filter2D::nearest)
        return texel(clamp_index(std::floor(u*texture.width()),texture.width()),
                     clamp_index(std::floor(v*texture.height()),texture.height()));
    if (filter!=Filter2D::linear) throw std::invalid_argument("unsupported texture filter");
    const double x=u*texture.width()-0.5,y=v*texture.height()-0.5;
    const double lx=std::floor(x),ly=std::floor(y),fx=x-lx,fy=y-ly;
    const auto x0=clamp_index(lx,texture.width()),x1=clamp_index(lx+1,texture.width());
    const auto y0=clamp_index(ly,texture.height()),y1=clamp_index(ly+1,texture.height());
    const auto a=texel(x0,y0),b=texel(x1,y0);
    const auto c=texel(x0,y1),d=texel(x1,y1);
    std::uint32_t result=0;
    for (unsigned shift=0;shift<32;shift+=8) {
        const auto ch=[shift](std::uint32_t p){return double((p>>shift)&255u);};
        const double value=(ch(a)*(1-fx)+ch(b)*fx)*(1-fy)+(ch(c)*(1-fx)+ch(d)*fx)*fy;
        result|=static_cast<std::uint32_t>(std::clamp(std::floor(value+0.5),0.0,255.0))<<shift;
    }
    return result;
}
inline std::uint32_t tint_pixel_2d(std::uint32_t texel,std::uint32_t tint) noexcept {
    std::uint32_t result=0;
    for (unsigned shift=0;shift<32;shift+=8)
        result|=((((texel>>shift)&255u)*((tint>>shift)&255u)+127u)/255u)<<shift;
    return result;
}
} // namespace black::two_d
