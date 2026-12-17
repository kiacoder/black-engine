#include "tilemap2d.h"
#include "scene_sprites2d.h"
#include "reference_raster2d.h"
#include <iostream>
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
    std::cout<<"PASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
