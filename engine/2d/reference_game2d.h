#pragma once
#include "kinematic2d.h"
#include "courses2d.h"
#include "fixed_step2d.h"
#include "input2d.h"
#include "scene_sprites2d.h"
#include "tilemap2d.h"
#include "draw_merge2d.h"
#include "reference_raster2d.h"
namespace black::two_d {
// Small headless reference game: arrow-like mapped buttons, solid walls,
// collect a goal by overlap. All coordinates in world pixels.
struct GameSnapshot2D {
    Bounds2D body;
    bool won;
    std::uint64_t ticks;
    std::optional<std::uint64_t> win_tick;
    std::optional<std::uint64_t> split_tick{};
};
class ReferenceGame2D {
    Scene2D scene_;
    SceneSprites2D sprites_{scene_};
    TileMap2D map_{10,6,{16,16}};
    CollisionWorld2D world_;
    FixedStep2D clock_{1.0/60.0,8};
    Entity2D player_,goal_;
    Bounds2D body_{{20,20},{28,28}};
    Course2D course_;
    Bounds2D goal_bounds_,split_bounds_;
    bool won_=false;
    std::uint64_t ticks_=0;
    std::optional<std::uint64_t> win_tick_,split_tick_;
public:
    enum Button : std::size_t { left=0,right=1,up=2,down=3 };
    explicit ReferenceGame2D(Course2D course=Course2D::classic)
        :course_(course),goal_bounds_(course_spec_2d(course).goal),
         split_bounds_(course_spec_2d(course).split) {
        const auto& spec=course_spec_2d(course);
        TileDefinition2D floor;
        floor.sprite.size={16,16}; floor.sprite.rgba=spec.floor;
        floor.material.blend=Blend2D::opaque; map_.define(1,floor);
        auto wall=floor; wall.sprite.rgba=spec.wall; wall.solid=true; map_.define(2,wall);
        for(std::uint32_t y=0;y<6;++y) for(std::uint32_t x=0;x<10;++x) {
            const bool solid=spec.tiles[y][x]=='#';
            map_.set(x,y,solid?2u:1u);
            if(solid) world_.add({{{float(x)*16,float(y)*16},{float(x+1)*16,float(y+1)*16}},{}});
        }
        player_=scene_.create(Affine2::trs({24,24},0));
        goal_=scene_.create(Affine2::trs((goal_bounds_.min+goal_bounds_.max)*0.5f,0));
        SpriteComponent2D c; c.sprite.size={8,8}; c.sprite.rgba=0xffe6c94au; c.layer=2;
        c.material.blend=Blend2D::opaque; sprites_.set(player_,c);
        c.sprite.rgba=0xff55d37fu; sprites_.set(goal_,c);
    }
    ReferenceGame2D(const ReferenceGame2D&)=delete;
    ReferenceGame2D& operator=(const ReferenceGame2D&)=delete;
    Bounds2D body() const noexcept { return body_; }
    bool won() const noexcept { return won_; }
    std::uint64_t ticks() const noexcept { return ticks_; }
    GameSnapshot2D snapshot() const noexcept { return {body_,won_,ticks_,win_tick_,split_tick_}; }
    // One exact simulation tick, independent of the frame accumulator.
    void tick(const InputSnapshot2D& input) {
        if(ticks_==std::numeric_limits<std::uint64_t>::max())
            throw std::overflow_error("simulation tick overflow");
        if(!won_) {
            const float dx=float(int(input.down(right))-int(input.down(left)));
            const float dy=float(int(input.down(down))-int(input.down(up)));
            const float scale=(dx!=0&&dy!=0)?0.70710678118f:1.f;
            body_=move_and_slide_2d(world_,body_,{dx*scale*2,dy*scale*2}).bounds;
            scene_.set_local(player_,Affine2::trs((body_.min+body_.max)*0.5f,0));
            if(!split_tick_&&overlaps_2d(body_,split_bounds_)) split_tick_=ticks_+1;
            if((course_==Course2D::classic||split_tick_)&&overlaps_2d(body_,goal_bounds_)) {
                won_=true; win_tick_=ticks_+1; sprites_.erase(goal_);
            }
        }
        ++ticks_;
    }
    template<class Observer>
    FixedStepResult2D advance_observed(double elapsed,const InputSnapshot2D& input,Observer&& observer) {
        static_assert(noexcept(observer(input)),"tick observer must be noexcept");
        const auto step=clock_.advance(elapsed);
        for(std::uint32_t i=0;i<step.steps;++i) {
            tick(input);
            observer(input);
        }
        return step;
    }
    FixedStepResult2D advance(double elapsed,const InputSnapshot2D& input) {
        return advance_observed(elapsed,input,[](const InputSnapshot2D&) noexcept {});
    }
    ReferenceImage2D render(std::optional<Bounds2D> ghost=std::nullopt) const {
        Camera2D camera{{80,48},{160,96},1,0};
        RenderQueue2D overlay;
        if (course_!=Course2D::classic) {
            Sprite2D gate;
            gate.transform=Affine2::trs((split_bounds_.min+split_bounds_.max)*0.5f,0);
            gate.size={split_bounds_.max.x-split_bounds_.min.x,2.f};
            gate.rgba=split_tick_?0x8055d37fu:0xc0e7d170u;
            overlay.submit(gate,{},1);
        }
        if (ghost) {
            // Presentation only; no entity, collider or change to the live simulation.
            Sprite2D echo;
            echo.size=ghost->max-ghost->min+Vec2{2,2};
            echo.transform=Affine2::trs((ghost->min+ghost->max)*0.5f,0);
            echo.rgba=0x94ff83c8u; // translucent violet, packed RGBA8
            overlay.submit(echo,{},1);
        }
        const std::array sources{map_.collect(camera),sprites_.collect(camera).prepared,
                                 overlay.prepare_consume()};
        ReferenceImage2D image(160,96,0xff000000u);
        render_reference_2d(image,merge_draws_2d(sources));
        return image;
    }
};
} // namespace black::two_d
