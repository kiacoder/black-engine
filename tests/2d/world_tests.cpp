#include "collision2d.h"
#include "tilemap2d.h"
#include "reference_raster2d.h"
#include <iostream>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg) { ++checks; if(!ok) throw std::runtime_error(msg); }
template<class E=std::invalid_argument,class F> static void rejects(F f,const char* msg) {
    bool rejected=false; try {f();} catch(const E&) {rejected=true;} check(rejected,msg);
}
int main() try {
    Bounds2D a{{0,0},{2,2}},b{{4,0},{6,2}};
    check(a.valid()&&a.has_area(),"valid bounds");
    check(!overlaps_2d(a,b),"separate bounds");
    check(!overlaps_2d(a,{{2,0},{4,2}}),"touch not overlap");
    check(overlaps_2d(a,{{1,1},{3,3}}),"positive overlap");
    check(!overlaps_2d(a,{{1,1},{1,2}}),"zero area");
    rejects([&]{overlaps_2d(a,{{3,0},{2,2}});},"invalid bounds");
    const auto transformed=transformed_bounds_2d(a,Affine2::trs({10,20},0,{-2,3}));
    check(transformed.min.x==6&&transformed.max.x==10&&transformed.max.y==26,"mirrored transform");
    check(can_collide_2d({1,2},{2,1}),"mutual mask");
    check(!can_collide_2d({1,2},{2,2}),"one-way mask rejected");
    auto hit=sweep_aabb_2d(a,{4,0},b);
    check(hit&&hit->fraction==0.5&&hit->normal.x==-1&&!hit->initial_overlap,"horizontal impact");
    hit=sweep_aabb_2d(b,{-4,0},a);
    check(hit&&hit->fraction==0.5&&hit->normal.x==1,"reverse impact");
    hit=sweep_aabb_2d(a,{0,4},{{0,4},{2,6}});
    check(hit&&hit->fraction==0.5&&hit->normal.y==-1,"vertical impact");
    check(!sweep_aabb_2d(a,{1,0},b),"short movement");
    check(!sweep_aabb_2d(a,{-4,0},b),"moving away");
    check(!sweep_aabb_2d(a,{4,0},{{4,2},{6,4}}),"tangent slide");
    check(!sweep_aabb_2d(a,{0,0},b),"stationary miss");
    hit=sweep_aabb_2d(a,{0,0},{{1,1},{3,3}});
    check(hit&&hit->initial_overlap&&hit->fraction==0,"initial overlap");
    hit=sweep_aabb_2d(a,{2,0},b);
    check(hit&&hit->fraction==1,"end contact");
    hit=sweep_aabb_2d(a,{1,0},{{2,0},{4,2}});
    check(hit&&hit->fraction==0,"touch moving inward");
    check(!sweep_aabb_2d(a,{-1,0},{{2,0},{4,2}}),"touch moving outward");
    check(!sweep_aabb_2d(a,{4,0},{{4,1},{4,2}}),"degenerate target");
    rejects([&]{sweep_aabb_2d(a,{0,std::numeric_limits<float>::infinity()},b);},"nonfinite movement");
    TileMap2D map(4,2,{4,4});
    check(map.get(0,0)==0&&!map.solid(0,0),"empty tile");
    TileDefinition2D tile; tile.sprite.size={4,4}; tile.sprite.rgba=0xff0000ffu;
    tile.material.blend=Blend2D::opaque; tile.solid=true;
    map.define(1,tile);
    tile.solid=false; tile.sprite.rgba=0xff00ff00u;
    map.define(2,tile);
    map.set(0,0,1); map.set(1,0,2); map.set(3,1,1);
    check(map.solid(0,0)&&!map.solid(1,0),"tile solidity");
    rejects([&]{map.set(0,0,99);},"undefined tile");
    check(map.get(0,0)==1,"failed set unchanged");
    rejects<std::out_of_range>([&]{map.get(4,0);},"tile coordinate bounds");
    rejects([&]{map.define(0,tile);},"reserved tile");
    rejects([]{TileMap2D invalid(0,1,{4,4});},"invalid map");
    Camera2D camera{{4,2},{8,4},1,0};
    auto p=map.collect(camera);
    check(p.draws.size()==2,"visible tiles");
    check(p.draws[0].vertices[0].position.x==0&&p.draws[1].vertices[0].position.x==4,"row order and projection");
    ReferenceImage2D image(8,4);
    render_reference_2d(image,p);
    check(image.pixel(0,0)==0xff0000ffu&&image.pixel(7,3)==0xff00ff00u,"tile pixels");
    p=map.collect(camera,{},3,ClipRect2D{0,0,3,4});
    check(p.draws.size()==1&&p.draws[0].layer==3,"tile clip");
    map.set(0,0,0);
    check(!map.solid(0,0)&&map.collect(camera).draws.size()==1,"erase tile");
    std::cout<<"PASS: "<<checks<<" checks\n"; return 0;
} catch(const std::exception& e) {std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
