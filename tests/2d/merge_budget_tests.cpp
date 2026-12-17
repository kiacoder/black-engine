#include "draw_merge2d.h"
#include "scene_sprites2d.h"
#include "reference_raster2d.h"
#include <iostream>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg){++checks;if(!ok)throw std::runtime_error(msg);}
template<class E,class F>static void rejects(F f,const char* msg){
    bool bad=false;try{f();}catch(const E&){bad=true;}check(bad,msg);
}
int main() try {
    Camera2D camera{{0,0},{16,16},1,0};
    Scene2D scene;SceneSprites2D sprites(scene);
    SpriteComponent2D c;c.sprite.size={2,2};
    auto first=scene.create(),second=scene.create(Affine2::trs({1,1},0));
    sprites.set(first,c);sprites.set(second,c);
    auto disabled=scene.create();c.enabled=false;sprites.set(disabled,c);
    auto stale=scene.create();sprites.set(stale,c);scene.destroy(stale);
    auto far=scene.create(Affine2::trs({100,100},0));c.enabled=true;sprites.set(far,c);
    auto exact=sprites.collect(camera,1,{5,2});
    check(exact.visible==2&&exact.culled==1&&exact.disabled==1&&exact.stale==1,"exact entry budget counts");
    check(exact.prepared.draws.size()==2&&exact.prepared.batches.size()==2,"batch size respected");
    rejects<std::length_error>([&]{sprites.collect(camera,1,{4,2});},"entry cap");
    rejects<std::length_error>([&]{sprites.collect(camera,1,{5,1});},"visible cap");
    rejects<std::invalid_argument>([&]{sprites.collect(camera,0,{5,2});},"invalid batch cap");
    check(sprites.collect(camera).visible==2,"rejection preserves store");
    Camera2D distant{{-100,-100},{16,16},1,0};
    check(sprites.collect(distant,1,{5,0}).visible==0,"culled zero draw budget");
    const Scene2D empty;SceneSprites2D none(empty);
    check(none.collect(camera,1,{0,0}).prepared.draws.empty(),"empty exact scene cap");
    RenderQueue2D a,b;
    Sprite2D s;s.size={4,4};s.pivot={0,0};s.rgba=0xff112233u;
    Material2D opaque{0,Blend2D::opaque,Filter2D::nearest};
    a.submit(s,opaque,1,1);s.rgba=0xffaabbccu;b.submit(s,opaque,1,1);
    s.rgba=0xff556677u;b.submit(s,opaque,0,0);
    std::array sources{a.prepare(),b.prepare()};
    auto merged=merge_draws_2d(sources,2,{2,3});
    check(merged.draws.size()==3&&merged.batches.size()==2,"exact merge budget");
    check(merged.draws[0].layer==0&&merged.draws[1].vertices[0].rgba==0xff112233u&&merged.draws[2].vertices[0].rgba==0xffaabbccu,"stable painter ordering");
    ReferenceImage2D image(4,4);render_reference_2d(image,merged);
    check(image.pixel(1,1)==0xffaabbccu,"equal-key pixel parity");
    rejects<std::length_error>([&]{merge_draws_2d(sources,2,{1,3});},"source cap");
    rejects<std::length_error>([&]{merge_draws_2d(sources,2,{2,2});},"total draw cap");
    check(sources[0].draws.size()==1&&sources[1].draws.size()==2,"source unchanged");
    auto malformed=sources;malformed[1].batches[0].first=1;
    rejects<std::invalid_argument>([&]{merge_draws_2d(malformed);},"later bad source offset");
    malformed=sources;malformed[1].draws[0].vertices[0].uv.x=std::numeric_limits<float>::infinity();
    rejects<std::invalid_argument>([&]{merge_draws_2d(malformed);},"later nonfinite UV");
    malformed=sources;malformed[1].batches[0].count=0;
    rejects<std::invalid_argument>([&]{merge_draws_2d(malformed);},"zero source batch");
    malformed=sources;malformed[1].batches.clear();
    rejects<std::invalid_argument>([&]{merge_draws_2d(malformed);},"incomplete source");
    check(merge_draws_2d({},1,{0,0}).draws.empty(),"zero source and draw budget");
    std::array empty_sources{Prepared2D{},Prepared2D{}};
    check(merge_draws_2d(empty_sources,1,{2,0}).draws.empty(),"empty sources counted");
    rejects<std::length_error>([&]{merge_draws_2d(empty_sources,1,{1,0});},"empty source cap");
    std::cout<<"PASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
