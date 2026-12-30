#pragma once
#include "geometry2d.h"
#include "texture2d.h"
#include <limits>
#include <utility>

namespace black::two_d {
// Tiny deterministic CPU reference for flat-color and textured sprites.
// RGBA8 straight alpha. Screen-space pixel centers, top-left fill rule.
class ReferenceImage2D {
    std::uint32_t width_,height_;
    std::vector<std::uint32_t> pixels_;
    // Only the validated raster entry point may access clipped rows directly.
    friend void raster_triangle_2d(ReferenceImage2D&,Vec2,Vec2,Vec2,std::uint32_t,
                                   Blend2D,OptionalClip2D,const Texture2D*,Filter2D,Vec2,Vec2,Vec2);
    static std::size_t checked_size(std::uint32_t w,std::uint32_t h) {
        if (!w || !h || w>4096 || h>4096) throw std::invalid_argument("invalid reference image extent");
        return std::size_t(w)*h;
    }
public:
    ReferenceImage2D(std::uint32_t w,std::uint32_t h,std::uint32_t clear=0):
        width_(w),height_(h),pixels_(checked_size(w,h),clear) {}
    ReferenceImage2D(const ReferenceImage2D&)=default;
    ReferenceImage2D& operator=(const ReferenceImage2D& other) {
        if(this!=&other) { ReferenceImage2D copy(other); *this=std::move(copy); }
        return *this;
    }
    ReferenceImage2D(ReferenceImage2D&& other) noexcept
        :width_(std::exchange(other.width_,0)),height_(std::exchange(other.height_,0)),
         pixels_(std::move(other.pixels_)) {other.pixels_.clear();}
    ReferenceImage2D& operator=(ReferenceImage2D&& other) noexcept {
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
    std::uint32_t& pixel(std::uint32_t x,std::uint32_t y) {
        if (x>=width_ || y>=height_) throw std::out_of_range("pixel outside image");
        return pixels_[std::size_t(y)*width_+x];
    }
    const std::vector<std::uint32_t>& pixels() const noexcept { return pixels_; }
};
namespace detail {
// Internal arithmetic for an already-validated blend mode.
inline std::uint32_t blend_pixel_validated_2d(std::uint32_t src,std::uint32_t dst,Blend2D mode) noexcept {
    if (mode==Blend2D::opaque) return src;
    const auto channel=[](std::uint32_t c,unsigned shift){return (c>>shift)&255u;};
    const auto a=channel(src,24),da=channel(dst,24);
    const auto alpha_num=a*255u+da*(255u-a);
    std::uint32_t out=((alpha_num+127u)/255u)<<24;
    for (unsigned shift=0;shift<24;shift+=8) {
        const auto s=channel(src,shift),d=channel(dst,shift);
        const auto value=mode==Blend2D::additive?
            std::min(255u,d+(s*a+127u)/255u):
            (alpha_num?(s*a*255u+d*da*(255u-a)+alpha_num/2u)/alpha_num:0u);
        out|=value<<shift;
    }
    return out;
}
} // namespace detail
inline std::uint32_t blend_pixel_2d(std::uint32_t src,std::uint32_t dst,Blend2D mode) {
    if (!valid_blend_2d(mode)) throw std::invalid_argument("invalid blend mode");
    return detail::blend_pixel_validated_2d(src,dst,mode);
}
inline double edge_2d(Vec2 a,Vec2 b,double x,double y) noexcept {
    return (double(b.x)-a.x)*(y-a.y)-(double(b.y)-a.y)*(x-a.x);
}
inline bool top_left_2d(Vec2 a,Vec2 b) noexcept {
    return b.y<a.y || (b.y==a.y && b.x>a.x);
}
namespace detail {
struct RasterBounds2D {
    std::uint32_t left=0,top=0,right=0,bottom=0;
    std::uint64_t pixel_tests() const noexcept {
        return std::uint64_t(right-left)*(bottom-top);
    }
};
// Inputs have already passed finite/clip checks. Clamp before integer conversion.
inline RasterBounds2D raster_bounds_2d(const ReferenceImage2D& image,
                                       Vec2 a,Vec2 b,Vec2 c,OptionalClip2D clip) noexcept {
    double l=0,t=0,r=image.width(),bottom=image.height();
    if (clip) {
        l=std::max(l,double(clip->left)); t=std::max(t,double(clip->top));
        r=std::min(r,double(clip->right)); bottom=std::min(bottom,double(clip->bottom));
    }
    l=std::max(l,std::floor(double(std::min({a.x,b.x,c.x}))));
    t=std::max(t,std::floor(double(std::min({a.y,b.y,c.y}))));
    r=std::min(r,std::ceil(double(std::max({a.x,b.x,c.x}))));
    bottom=std::min(bottom,std::ceil(double(std::max({a.y,b.y,c.y}))));
    if (l>=r || t>=bottom) return {};
    return {static_cast<std::uint32_t>(l),static_cast<std::uint32_t>(t),
            static_cast<std::uint32_t>(r),static_cast<std::uint32_t>(bottom)};
}
} // namespace detail
inline void raster_triangle_2d(ReferenceImage2D& image,Vec2 a,Vec2 b,Vec2 c,
                               std::uint32_t rgba,Blend2D blend,OptionalClip2D clip={},
                               const Texture2D* texture=nullptr,Filter2D filter=Filter2D::nearest,
                               Vec2 ua={},Vec2 ub={},Vec2 uc={}) {
    if (!image.valid()||!valid_blend_2d(blend)||!valid_filter_2d(filter)||
        !finite(a)||!finite(b)||!finite(c)||!finite(ua)||!finite(ub)||!finite(uc)||
        (texture&&!texture->valid())||(clip&&!clip->valid()))
        throw std::invalid_argument("invalid reference triangle");
    const auto area=edge_2d(a,b,c.x,c.y);
    if (area==0) return;
    if (area<0) { std::swap(b,c); std::swap(ub,uc); }
    const auto box=detail::raster_bounds_2d(image,a,b,c,clip);
    const auto inside=[](double e,bool inclusive){return e>0 || (e==0 && inclusive);};
    const bool ab=top_left_2d(a,b),bc=top_left_2d(b,c),ca=top_left_2d(c,a);
    const double inv=texture?1.0/std::abs(area):0.0;
    // Valid image extent and clamped half-open bounds prove every row and
    // column below is inside the pixel allocation. Public pixel() stays checked.
    for (auto y=box.top;y<box.bottom;++y) {
        auto* row=image.pixels_.data()+std::size_t(y)*image.width_;
        const double py=double(y)+0.5;
        for (auto x=box.left;x<box.right;++x) {
            const double px=double(x)+0.5;
            const double eab=edge_2d(a,b,px,py);
            if (!inside(eab,ab)) continue;
            const double ebc=edge_2d(b,c,px,py);
            if (!inside(ebc,bc)) continue;
            const double eca=edge_2d(c,a,px,py);
            if (inside(eca,ca)) {
                auto& d=row[x];
                auto src=rgba;
                if (texture) {
                    const double wa=ebc*inv;
                    const double wb=eca*inv;
                    const double wc=eab*inv;
                    const Vec2 uv{
                        float(std::clamp(wa*ua.x+wb*ub.x+wc*uc.x,0.0,1.0)),
                        float(std::clamp(wa*ua.y+wb*ub.y+wc*uc.y,0.0,1.0))};
                    src=tint_pixel_2d(sample_texture_2d(*texture,uv,filter),rgba);
                }
                d=detail::blend_pixel_validated_2d(src,d,blend);
            }
        }
    }
}
struct ReferenceRenderBudget2D {
    std::size_t max_draws=65536;
    // Number of candidate pixel positions examined, including overdraw.
    std::uint64_t max_pixel_tests=64ull*1024*1024;
};
inline void validate_reference_frame_2d(const ReferenceImage2D& image,const Prepared2D& prepared,
                                        const TextureStore2D* textures=nullptr,
                                        ReferenceRenderBudget2D budget={}) {
    if(!image.valid()) throw std::invalid_argument("invalid reference image");
    if (prepared.draws.size()>budget.max_draws || prepared.batches.size()>budget.max_draws)
        throw std::length_error("reference draw budget exceeded");
    auto remaining=budget.max_pixel_tests;
    const auto charge=[&](Vec2 a,Vec2 b,Vec2 c,OptionalClip2D clip) {
        if (edge_2d(a,b,c.x,c.y)==0) return;
        const auto tests=detail::raster_bounds_2d(image,a,b,c,clip).pixel_tests();
        if (tests>remaining) throw std::length_error("reference pixel-test budget exceeded");
        remaining-=tests;
    };
    // Prevalidate all commands, so malformed or unsupported draws do not
    // partially modify the destination.
    std::size_t next=0;
    for (const auto& batch:prepared.batches) {
        if (batch.first!=next ||
            (batch.material.texture!=0 && (!textures || !textures->find(batch.material.texture) || !textures->find(batch.material.texture)->valid())) ||
            !batch.material.valid())
            throw std::invalid_argument("unsupported reference batch");
        validate_batch_2d(prepared,batch);
        for (std::size_t i=0;i<batch.count;++i) {
            const auto& v=prepared.draws[batch.first+i].vertices;
            for (std::size_t j=1;j<4;++j)
                if (v[0].rgba!=v[j].rgba)
                    throw std::invalid_argument("reference renderer requires flat colors");
            charge(v[0].position,v[1].position,v[2].position,batch.clip);
            charge(v[0].position,v[2].position,v[3].position,batch.clip);
        }
        next+=batch.count;
    }
    if (next!=prepared.draws.size()) throw std::invalid_argument("incomplete reference batches");
}
inline void render_reference_2d(ReferenceImage2D& image,const Prepared2D& prepared,
                                const TextureStore2D* textures=nullptr,
                                ReferenceRenderBudget2D budget={}) {
    validate_reference_frame_2d(image,prepared,textures,budget);
    for (const auto& draw:prepared.draws) {
        const auto& v=draw.vertices;
        const auto* texture=draw.material.texture?textures->find(draw.material.texture):nullptr;
        raster_triangle_2d(image,v[0].position,v[1].position,v[2].position,v[0].rgba,
                           draw.material.blend,draw.clip,texture,draw.material.filter,v[0].uv,v[1].uv,v[2].uv);
        raster_triangle_2d(image,v[0].position,v[2].position,v[3].position,v[0].rgba,
                           draw.material.blend,draw.clip,texture,draw.material.filter,v[0].uv,v[2].uv,v[3].uv);
    }
}
} // namespace black::two_d
