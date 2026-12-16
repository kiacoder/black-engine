#pragma once
#include "atlas2d.h"
#include "visibility2d.h"
#include "render_queue2d.h"
#include <map>
#include <utility>
namespace black::two_d {
struct TileDefinition2D {
    Sprite2D sprite{};
    Material2D material{};
    bool solid=false;
};
class TileMap2D {
    std::uint32_t width_,height_;
    Vec2 cell_;
    std::vector<std::uint32_t> cells_;
    std::map<std::uint32_t,TileDefinition2D> definitions_;
    std::size_t offset(std::uint32_t x,std::uint32_t y) const {
        if(x>=width_||y>=height_) throw std::out_of_range("tile coordinates");
        return std::size_t(y)*width_+x;
    }
    static std::size_t size_for(std::uint32_t w,std::uint32_t h,Vec2 cell) {
        if(!w||!h||w>4096||h>4096||!finite(cell)||cell.x<=0||cell.y<=0||
            !finite({float(w)*cell.x,float(h)*cell.y}))
            throw std::invalid_argument("invalid tile map dimensions");
        return std::size_t(w)*h;
    }
public:
    TileMap2D(std::uint32_t w,std::uint32_t h,Vec2 cell):
        width_(w),height_(h),cell_(cell),cells_(size_for(w,h,cell),0) {}
    void define(std::uint32_t id,TileDefinition2D definition) {
        if(!id) throw std::invalid_argument("tile zero reserved for empty");
        sprite_vertices(definition.sprite);
        definitions_.insert_or_assign(id,std::move(definition));
    }
    void set(std::uint32_t x,std::uint32_t y,std::uint32_t id) {
        if(id&&!definitions_.contains(id)) throw std::invalid_argument("undefined tile");
        cells_[offset(x,y)]=id;
    }
    std::uint32_t get(std::uint32_t x,std::uint32_t y) const { return cells_[offset(x,y)]; }
    bool solid(std::uint32_t x,std::uint32_t y) const {
        const auto id=get(x,y);
        return id&&definitions_.at(id).solid;
    }
    // Local map origin is the upper-left corner; tile placement is at cell center.
    // Row-major collection is stable; sprite-local transform and pivot are respected.
    Prepared2D collect(const Camera2D& camera,Affine2 map_transform={},
                       std::int32_t layer=0,OptionalClip2D clip={}) const {
        if(!map_transform.valid()||(clip&&!clip->valid()))
            throw std::invalid_argument("invalid tile collection state");
        const auto view=camera.world_to_screen();
        RenderQueue2D queue;
        for(std::uint32_t y=0;y<height_;++y) for(std::uint32_t x=0;x<width_;++x) {
            const auto id=get(x,y);
            if(!id) continue;
            const auto& d=definitions_.at(id);
            auto sprite=d.sprite;
            sprite.transform=map_transform*Affine2::trs(
                {(float(x)+0.5f)*cell_.x,(float(y)+0.5f)*cell_.y},0)*sprite.transform;
            if(!sprite_visible(sprite_vertices(sprite),camera,clip)) continue;
            sprite.transform=view*sprite.transform;
            queue.submit(sprite,d.material,layer,0,clip);
        }
        return queue.prepare();
    }
};
} // namespace black::two_d
