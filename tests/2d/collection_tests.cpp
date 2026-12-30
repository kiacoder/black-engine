#include "tilemap2d.h"
#include "scene_sprites2d.h"
#include "reference_raster2d.h"
#include <algorithm>
#include <iostream>
#include <limits>
#include <vector>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg){++checks;if(!ok)throw std::runtime_error(msg);}
template<class E,class F>static void rejects(F f,const char* msg){
    bool bad=false;try{f();}catch(const E&){bad=true;}check(bad,msg);
}
static bool same(const Prepared2D& a,const Prepared2D& b) {
    if(a.draws.size()!=b.draws.size()||a.batches.size()!=b.batches.size())return false;
    for(std::size_t i=0;i<a.draws.size();++i) {
        const auto& x=a.draws[i];const auto& y=b.draws[i];
        if(x.layer!=y.layer||x.order!=y.order||x.material!=y.material||x.clip!=y.clip)return false;
        for(std::size_t j=0;j<4;++j) {
            const auto& u=x.vertices[j];const auto& v=y.vertices[j];
            if(u.position.x!=v.position.x||u.position.y!=v.position.y||
                u.uv.x!=v.uv.x||u.uv.y!=v.uv.y||u.rgba!=v.rgba)return false;
        }
    }
    for(std::size_t i=0;i<a.batches.size();++i) {
        const auto& x=a.batches[i];const auto& y=b.batches[i];
        if(x.first!=y.first||x.count!=y.count||x.material!=y.material||x.clip!=y.clip)return false;
    }
    return true;
}
int main() try {
    TileMap2D map(4,3,{8,8});
    TileDefinition2D a,b;
    a.sprite.size={8,8};a.sprite.rgba=0xff112233u;a.material.blend=Blend2D::opaque;
    b=a;b.sprite.rgba=0xffcc7733u;b.sprite.transform=Affine2::trs({2,-1},0.25f,{-1,1});
    b.sprite.pivot={0.25f,0.75f};b.material.blend=Blend2D::alpha;
    map.define(1,a);map.define(2,b);
    map.set(0,0,1);map.set(2,0,2);map.set(1,1,1);map.set(3,2,2);
    Camera2D camera{{16,12},{64,64},1,0};
    auto baseline=map.collect(camera);
    check(baseline.draws.size()==4,"four occupied cells");
    check(same(baseline,map.collect(camera,{},0,{}, {12,4})),"exact cell/draw budget");
    rejects<std::length_error>([&]{map.collect(camera,{},0,{}, {11,4});},"cell budget rejected");
    rejects<std::length_error>([&]{map.collect(camera,{},0,{}, {12,3});},"draw budget rejected");
    check(same(baseline,map.collect(camera)),"rejection preserves map");
    check(map.collect(camera,{},0,ClipRect2D{0,0,0,0},{12,0}).draws.empty(),"empty clip costs no draws");
    Camera2D far{{-200,-200},{16,16},1,0};
    check(map.collect(far,{},0,{}, {12,0}).draws.empty(),"culled cells cost no draws");
    TileMap2D empty(2,2,{1,1});
    check(empty.collect(camera,{},0,{}, {4,0}).draws.empty(),"empty map exact budget");
    rejects<std::length_error>([&]{empty.collect(camera,{},0,{}, {3,0});},"empty cells still scanned");
    Camera2D invalid=camera;invalid.zoom=0;
    rejects<std::invalid_argument>([&]{map.collect(invalid,{},0,{}, {0,0});},"invalid camera rejected");
    const auto transformed=Affine2::trs({18,8},0.31f,{-1,1.3f});
    Camera2D rotated{{5,15},{40,30},1.2f,0.22f};
    OptionalClip2D clip=ClipRect2D{3,2,33,26};
    // Independently reproduce the former collector with per-sprite camera calculation.
    RenderQueue2D old;
    for(std::uint32_t y=0;y<3;++y)for(std::uint32_t x=0;x<4;++x) {
        auto id=map.get(x,y);if(!id)continue;
        const auto& def=id==1?a:b;auto sprite=def.sprite;
        sprite.transform=transformed*Affine2::trs({(float(x)+0.5f)*8,(float(y)+0.5f)*8},0)*sprite.transform;
        if(!sprite_visible(sprite_vertices(sprite),rotated,clip))continue;
        sprite.transform=rotated.world_to_screen()*sprite.transform;
        old.submit(sprite,def.material,7,0,clip);
    }
    auto expected=old.prepare();
    auto actual=map.collect(rotated,transformed,7,clip);
    check(!actual.draws.empty(),"rotated fixture visible");
    check(same(expected,actual),"rotated mirrored clipped parity");
    ReferenceImage2D first(40,30),second(40,30);
    render_reference_2d(first,expected);render_reference_2d(second,actual);
    check(first.pixels()==second.pixels(),"rotated output parity");
    Scene2D scene;SceneSprites2D sprites(scene);
    auto entity=scene.create(Affine2::trs({5,15},0.2f));SpriteComponent2D comp;
    comp.sprite=b.sprite;comp.material=b.material;comp.clip=clip;comp.layer=4;
    sprites.set(entity,comp);
    auto projected=comp.sprite;projected.transform=scene.world(entity)*projected.transform;
    RenderQueue2D manual;
    if(sprite_visible(sprite_vertices(projected),rotated,clip)) {
        projected.transform=rotated.world_to_screen()*projected.transform;
        manual.submit(projected,comp.material,4,0,clip);
    }
    check(same(manual.prepare(),sprites.collect(rotated).prepared),"scene projection parity");
    // A successful frame stays usable when a later checked collection fails.
    Scene2D frame_scene;SceneSprites2D frame_sprites(frame_scene);
    const auto one=frame_scene.create(),two=frame_scene.create(Affine2::trs({2,1},0));
    SpriteComponent2D card;card.sprite.size={4,4};card.sprite.rgba=0xff112233u;
    card.material.blend=Blend2D::opaque;
    frame_sprites.set(one,card);card.sprite.rgba=0xffaabbccu;frame_sprites.set(two,card);
    const Camera2D frame_camera{{0,0},{16,16},1,0};
    SpriteCollection2D output;
    using Status=SceneCollectStatus2D;
    static_assert(noexcept(frame_sprites.try_collect(frame_camera,output)));
    check(frame_sprites.try_collect(frame_camera,output,1,{2,2,2})==Status::success,
          "checked exact budget success");
    const auto prior=frame_sprites.collect(frame_camera,1,{2,2,2});
    check(prior.visible==2&&prior.prepared.draws.size()==2&&same(prior.prepared,output.prepared),
          "checked and legacy prepared frame parity");
    SceneWorldCache2D world_cache;
    const auto cached_cold=frame_sprites.collect_cached(frame_camera,world_cache,1,{2,2,2});
    const auto cached_warm=frame_sprites.collect_cached(frame_camera,world_cache,1,{2,2,2});
    check(cached_cold.world_cache_hits==0&&cached_warm.world_cache_hits==2&&
          cached_warm.transform_visits==prior.transform_visits&&same(cached_warm.prepared,prior.prepared),
          "cached collection exact prepared frame parity");
    SpriteCollection2D cached_output;
    check(frame_sprites.try_collect_cached(frame_camera,cached_output,world_cache,1,{2,2,2})==Status::success&&
          cached_output.world_cache_hits==2&&same(cached_output.prepared,prior.prepared),"checked warm cache");
    check(frame_sprites.try_collect_cached(frame_camera,cached_output,world_cache,1,{2,2,1})==Status::transform_budget&&
          cached_output.world_cache_hits==2&&same(cached_output.prepared,prior.prepared),"cached budget refuses partial publication");
    const auto* draw_address=output.prepared.draws.data();
    const auto* batch_address=output.prepared.batches.data();
    ReferenceImage2D original(16,16);render_reference_2d(original,prior.prepared);
    const auto unchanged=[&] {
        check(output.prepared.draws.data()==draw_address&&output.prepared.batches.data()==batch_address&&
              same(prior.prepared,output.prepared),"failed collection preserves full frame buffers");
        check(output.visible==prior.visible&&output.culled==prior.culled&&
              output.disabled==prior.disabled&&output.stale==prior.stale&&
              output.transform_visits==prior.transform_visits&&output.world_cache_hits==prior.world_cache_hits,
              "failed collection preserves counters");
        ReferenceImage2D retained(16,16);render_reference_2d(retained,output.prepared);
        check(retained.pixels()==original.pixels(),"retained frame still renders exactly");
    };
    frame_scene.set_local(one,Affine2::trs({3,2},0));
    check(frame_sprites.try_collect_cached(frame_camera,cached_output,world_cache,1,{2,2,2})==Status::success&&
          cached_output.world_cache_hits==0&&same(cached_output.prepared,frame_sprites.collect(frame_camera,1,{2,2,2}).prepared)&&
          !same(cached_output.prepared,prior.prepared),"cached edit invalidates complete scene");
    check(frame_sprites.try_collect(frame_camera,output,1,{1,2,2})==Status::entry_budget,
          "entry budget status");unchanged();
    check(frame_sprites.try_collect(frame_camera,output,1,{2,1,2})==Status::draw_budget,
          "late draw budget status");unchanged();
    check(frame_sprites.try_collect(frame_camera,output,1,{2,2,1})==Status::transform_budget,
          "late transform budget status");unchanged();
    auto bad_camera=frame_camera;bad_camera.zoom=0;
    check(frame_sprites.try_collect(bad_camera,output)==Status::invalid_input,
          "invalid camera status");unchanged();
    check(frame_sprites.try_collect(frame_camera,output,0)==Status::invalid_input,
          "invalid batch status");unchanged();
    Scene2D overflowing;SceneSprites2D bad_transform(overflowing);
    const auto huge=std::numeric_limits<float>::max();
    const auto parent=overflowing.create(Affine2::trs({huge,0},0));
    const auto child=overflowing.create(Affine2::trs({huge,0},0));
    overflowing.set_parent(child,parent);bad_transform.set(child,card);
    check(bad_transform.try_collect(frame_camera,output)==Status::numeric_limit,
          "overflowing world transform status");unchanged();
    check(frame_sprites.try_collect(frame_camera,output,1,{2,2,2})==Status::success&&
          same(output.prepared,frame_sprites.collect(frame_camera,1,{2,2,2}).prepared)&&
          !same(output.prepared,prior.prepared),"successful retry publishes changed frame");
    check(frame_sprites.try_collect(far,output,1,{2,0,2})==Status::success&&
          output.prepared.draws.empty()&&output.prepared.batches.empty()&&output.visible==0&&
          output.culled==2&&output.transform_visits==2,"empty success replaces old output");
    // A one-shot queue transfers its owned list while both sorted and
    // unsorted paths preserve the stable painter order and exact batches.
    for(const bool monotonic:{true,false}) {
        RenderQueue2D queue;
        struct Key {int layer,order;std::uint32_t color;};
        std::vector<Key> expected_order;
        for(int i=0;i<257;++i) {
            const auto layer=monotonic?i/32:(i*13)%7-3;
            const auto order=monotonic?(i%32)/4:(i*17)%5;
            const auto color=0xff000000u|static_cast<std::uint32_t>(i);
            Sprite2D submitted;submitted.rgba=color;
            submitted.transform=Affine2::trs({float(i%11),float(i%13)},.01f);
            const Material2D material{static_cast<std::uint64_t>(i%3),Blend2D::alpha,Filter2D::nearest};
            const OptionalClip2D bounds=i%2?OptionalClip2D{ClipRect2D{0,0,16,16}}:std::nullopt;
            queue.submit(submitted,material,layer,order,bounds);
            expected_order.push_back({layer,order,color});
        }
        std::stable_sort(expected_order.begin(),expected_order.end(),[](const auto& x,const auto& y){
            return x.layer!=y.layer?x.layer<y.layer:x.order<y.order;
        });
        const auto copied=queue.prepare(3);
        rejects<std::invalid_argument>([&]{queue.prepare_consume(0);},"invalid consume budget");
        check(queue.size()==257&&same(copied,queue.prepare(3)),"rejected consumption preserves queue");
        const auto consumed=queue.prepare_consume(3);
        check(queue.size()==0&&same(copied,consumed),"consumed frame parity");
        for(std::size_t i=0;i<consumed.draws.size();++i) {
            const auto& draw=consumed.draws[i];const auto& key=expected_order[i];
            check(draw.layer==key.layer&&draw.order==key.order&&draw.vertices[0].rgba==key.color,
                  "independent stable painter ordering");
        }
        check(queue.prepare_consume().draws.empty(),"empty consuming queue");
        queue.submit(Sprite2D{});
        check(queue.prepare_consume().draws.size()==1&&queue.size()==0,"queue reusable after consumption");
    }
    std::cout<<"PASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
