#include "animation2d.h"
#include "geometry2d.h"
#include "visibility2d.h"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg) {
    ++checks; if (!ok) throw std::runtime_error(msg);
}
static bool near(float a,float b) { return std::abs(a-b)<0.00001f; }
template<class F> static void rejects(F f,const char* msg) {
    bool rejected=false; try { f(); } catch(const std::invalid_argument&) { rejected=true; }
    check(rejected,msg);
}
int main() try {
    const ClipRect2D a{0,0,100,100},b{50,20,150,80};
    check(intersect_clip(a,b)==ClipRect2D{50,20,100,80},"intersection");
    check(intersect_clip(a,{100,0,150,50}).empty(),"touching clips empty");
    check(intersect_clip(a,{200,0,300,50}).empty(),"disjoint clips empty");
    rejects([&]{intersect_clip(a,{5,0,0,10});},"inverted clip");
    RenderQueue2D q;
    Sprite2D s;
    q.submit(s,{},0,0,a);
    q.submit(s,{},0,0,a);
    q.submit(s,{},0,0,b);
    q.submit(s);
    q.submit(s,{},0,0,ClipRect2D{0,0,0,10});
    rejects([&]{q.submit(s,{},0,0,ClipRect2D{1,1,0,0});},"invalid clip submission");
    auto p=q.prepare();
    check(p.draws.size()==4,"empty clip skipped");
    check(p.batches.size()==3&&p.batches[0].count==2,"clip state groups");
    check(p.batches[1].clip==b&&!p.batches[2].clip,"clip state retained");
    auto g=expand_batch(p,p.batches[0]);
    check(g.vertices.size()==8&&g.indices.size()==12,"expanded geometry");
    check(g.indices[6]==4&&g.indices[11]==7,"second quad local indices");
    check(g.clip==a,"expanded clip");
    check(expand_batch(p,p.batches[1]).indices[0]==0,"batch resets indices");
    auto bad=p.batches[0]; bad.first=99;
    rejects([&]{expand_batch(p,bad);},"range check");
    bad=p.batches[0]; bad.count=3;
    rejects([&]{expand_batch(p,bad);},"state check");
    bad=p.batches[0]; bad.count=0;
    rejects([&]{expand_batch(p,bad);},"empty batch rejected");
    q.clear();
    for (int i=0;i<16385;++i) q.submit(s);
    p=q.prepare();
    check(p.batches.size()==2&&p.batches[0].count==16384&&p.batches[1].count==1,"16bit split");
    g=expand_batch(p,p.batches[0]);
    check(g.vertices.size()==65536&&g.indices.size()==98304,"max local geometry");
    check(g.indices.back()==65535,"last valid 16bit index");
    auto atlas=with_atlas_region(s,{16,32,8,16},64,64);
    check(near(atlas.uv_min.x,0.25f)&&near(atlas.uv_max.y,0.75f),"atlas UV");
    atlas=with_atlas_region(s,{0,0,1,1},64,64,true);
    check(near(atlas.uv_min.x,atlas.uv_max.x)&&near(atlas.uv_min.y,atlas.uv_max.y),"one pixel inset");
    rejects([&]{with_atlas_region(s,{60,0,8,8},64,64);},"out of atlas");
    rejects([&]{with_atlas_region(s,{0,0,0,1},64,64);},"empty atlas region");
    rejects([&]{with_atlas_region(s,{0,0,1,1},0,64);},"empty texture");
    rejects([&]{with_atlas_region(s,{0xffffffffu,0,2,1},0xffffffffu,64);},"overflow-safe bounds");
    Animation2D anim({{{0,0,1,1},0.25},{{1,0,1,1},0.75}});
    check(anim.duration()==1.0,"duration");
    check(anim.frame_index(0)==0&&anim.frame_index(0.249)==0,"first frame");
    check(anim.frame_index(0.25)==1,"half open boundary");
    check(anim.frame_index(1.0)==0&&anim.frame_index(2.5)==1,"loop");
    check(anim.frame_index(1.0,Playback2D::once)==1,"once clamp");
    check(anim.frame(0.5).region.x==1,"frame payload");
    rejects([&]{anim.frame_index(-1);},"negative time");
    rejects([&]{anim.frame_index(std::numeric_limits<double>::infinity());},"infinite time");
    rejects([]{Animation2D empty({});},"empty animation");
    rejects([]{Animation2D zero({{{0,0,1,1},0}});},"zero duration");
    rejects([]{Animation2D bad_frame({{{0,0,0,1},1}});},"invalid frame region");
    Camera2D camera{{0,0},{100,100},1,0};
    s.size={10,10};
    check(sprite_visible(sprite_vertices(s),camera),"center visible");
    s.transform=Affine2::trs({100,0},0);
    check(!sprite_visible(sprite_vertices(s),camera),"outside");
    s.transform=Affine2::trs({54,0},0);
    check(sprite_visible(sprite_vertices(s),camera),"partially visible");
    check(!sprite_visible(sprite_vertices(s),camera,ClipRect2D{0,0,10,10}),"outside clip");
    check(!sprite_visible(sprite_vertices(s),camera,ClipRect2D{0,0,0,10}),"empty clip");
    camera.rotation=1.57079632679f;
    s.transform=Affine2::trs({0,54},0);
    check(sprite_visible(sprite_vertices(s),camera),"rotated camera edge");
    std::cout<<"PASS: "<<checks<<" checks\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n'; return 1;
}
