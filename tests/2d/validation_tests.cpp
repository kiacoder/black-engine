#include "tilemap2d.h"
#include "scene_sprites2d.h"
#include "reference_raster2d.h"
#include "draw_merge2d.h"
#include <iostream>
#include <type_traits>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg){++checks;if(!ok)throw std::runtime_error(msg);}
template<class E=std::invalid_argument,class F>static void rejects(F f,const char* msg){
    bool bad=false;try{f();}catch(const E&){bad=true;}check(bad,msg);
}
static_assert(std::is_constructible_v<SceneSprites2D, Scene2D&>);
static_assert(std::is_constructible_v<SceneSprites2D, const Scene2D&>);
static_assert(!std::is_constructible_v<SceneSprites2D, Scene2D&&>);
static_assert(!std::is_constructible_v<SceneSprites2D, const Scene2D&&>);
int main() try {
    const Scene2D const_scene;
    const SceneSprites2D const_sprites(const_scene);
    check(const_sprites.collect({}).prepared.draws.empty(),"named const scene binding");
    Camera2D camera{{2,2},{4,4},1,0};
    TileMap2D map(1,1,{4,4}); TileDefinition2D tile;
    tile.sprite.size={4,4};tile.sprite.rgba=0xff112233u;tile.solid=true;
    map.define(1,tile);map.set(0,0,1);
    TileMap2D moved(std::move(map));
    check(!map.valid()&&moved.valid(),"tile move validity");
    check(moved.get(0,0)==1&&moved.solid(0,0),"tile move contents");
    rejects<std::out_of_range>([&]{map.get(0,0);},"empty tile access");
    rejects([&]{map.define(1,tile);},"empty tile definition");
    rejects([&]{map.collect(camera);},"empty tile collection");
    map=moved;check(map.valid()&&map.solid(0,0),"tile copy assignment");
    map=std::move(moved);check(map.valid()&&!moved.valid(),"tile move assignment");
    auto* self=&map;map=std::move(*self);
    check(map.valid()&&map.solid(0,0),"tile self move");
    const auto bad_blend=static_cast<Blend2D>(77);
    const auto bad_filter=static_cast<Filter2D>(77);
    Material2D invalid{0,bad_blend,Filter2D::nearest};
    check(!invalid.valid()&&!valid_filter_2d(bad_filter),"invalid enums");
    auto bad_tile=tile;bad_tile.material=invalid;
    rejects([&]{map.define(1,bad_tile);},"bad tile material");
    check(map.collect(camera).draws[0].material.valid(),"tile unchanged");
    Scene2D scene;SceneSprites2D sprites(scene);auto entity=scene.create();
    SpriteComponent2D component;component.material=invalid;component.enabled=false;
    rejects([&]{sprites.set(entity,component);},"disabled bad material rejected");
    check(sprites.collect(camera).disabled==0,"scene unchanged");
    RenderQueue2D queue;Sprite2D sprite;sprite.size={4,4};sprite.pivot={0,0};
    rejects([&]{queue.submit(sprite,invalid);},"queue rejects blend");
    rejects([&]{queue.submit(sprite,{0,Blend2D::alpha,bad_filter},0,0,ClipRect2D{0,0,0,0});},"empty clip rejects filter");
    check(queue.size()==0,"queue unchanged");
    queue.submit(sprite);
    auto prepared=queue.prepare();
    prepared.draws[0].material=invalid;prepared.batches[0].material=invalid;
    rejects([&]{expand_batch(prepared,prepared.batches[0]);},"geometry rejects material");
    const std::array sources{prepared};
    rejects([&]{merge_draws_2d(sources);},"merge rejects material");
    ReferenceImage2D image(4,4,0xff556677u);const auto original=image.pixels();
    rejects([&]{render_reference_2d(image,prepared);},"renderer rejects material");
    rejects([&]{blend_pixel_2d(0,0,bad_blend);},"direct blend rejects enum");
    rejects([&]{raster_triangle_2d(image,{0,0},{4,0},{0,4},0,bad_blend);},"direct triangle rejects blend");
    rejects([&]{raster_triangle_2d(image,{0,0},{4,0},{0,4},0,Blend2D::opaque,{},nullptr,bad_filter);},"direct triangle rejects filter");
    Texture2D texture(1,1,{0xffffffffu});
    const float inf=std::numeric_limits<float>::infinity();
    rejects([&]{raster_triangle_2d(image,{0,0},{4,0},{0,4},0,Blend2D::opaque,{},&texture,Filter2D::nearest,{inf,0});},"invalid direct UV");
    Texture2D valid(std::move(texture));
    rejects([&]{raster_triangle_2d(image,{0,0},{4,0},{0,4},0,Blend2D::opaque,{},&texture);},"moved texture rejected");
    check(image.pixels()==original,"invalid draws leave pixels unchanged");
    const float max=std::numeric_limits<float>::max();
    raster_triangle_2d(image,{0,0},{4,0},{0,4},0xffffffffu,Blend2D::opaque,{},&valid,
                       Filter2D::linear,{-max,max},{max,-max},{max,max});
    check(image.pixel(0,0)==0xffffffffu,"finite extreme UV clamped");
    ReferenceImage2D target(std::move(image));
    rejects([&]{raster_triangle_2d(image,{0,0},{0,0},{0,0},0,Blend2D::opaque);},"empty target even degenerate");
    check(target.valid(),"moved render target valid");
    std::cout<<"PASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
