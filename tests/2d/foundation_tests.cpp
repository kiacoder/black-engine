#include "camera2d.h"
#include "render_queue2d.h"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg) {
    ++checks; if (!ok) throw std::runtime_error(msg);
}
static bool near(float a,float b) { return std::abs(a-b)<0.001f; }
static bool near(Vec2 a,Vec2 b) { return near(a.x,b.x)&&near(a.y,b.y); }
template<class F> static void rejects(F f,const char* msg) {
    bool rejected=false; try { f(); } catch(const std::invalid_argument&) { rejected=true; }
    check(rejected,msg);
}
int main() try {
    constexpr float pi=3.14159265358979323846f;
    const auto t=Affine2::trs({10,20},pi/2,{2,3});
    check(near(t.point({1,0}),{10,22}),"TRS rotation");
    check(near(t.point({0,1}),{7,20}),"TRS scale");
    check(t.inverse().has_value(),"invertible");
    check(near(t.inverse()->point(t.point({5,8})),{5,8}),"roundtrip");
    const auto u=Affine2::trs({1,2},0);
    check(near((t*u).point({3,4}),t.point(u.point({3,4}))),"composition");
    check(!Affine2::trs({},0,{0,1}).inverse(),"singular");
    check(!Affine2::trs({},std::numeric_limits<float>::infinity()).inverse(),"nonfinite");
    Camera2D camera{{10,20},{800,600},2,0};
    check(near(camera.project({10,20}),{400,300}),"camera center");
    check(near(camera.project({20,25}),{420,310}),"camera zoom");
    camera.rotation=pi/2;
    check(near(camera.project({10,21}),{402,300}),"camera rotation");
    check(near(camera.unproject(camera.project({15,22})),{15,22}),"camera inverse");
    camera.zoom=0; rejects([&]{camera.project({});},"zero zoom");
    camera.zoom=1; camera.viewport.x=-1;
    rejects([&]{camera.project({});},"negative viewport");
    Sprite2D sprite;
    sprite.size={8,4};
    sprite.transform=Affine2::trs({10,20},0);
    auto v=sprite_vertices(sprite);
    check(near(v[0].position,{6,18})&&near(v[2].position,{14,22}),"center pivot");
    sprite.pivot={0,0}; sprite.uv_min={1,0}; sprite.uv_max={0,1};
    sprite.rgba=0x12345678u;
    v=sprite_vertices(sprite);
    check(near(v[0].position,{10,20})&&near(v[2].position,{18,24}),"top left pivot");
    check(near(v[0].uv,{1,0})&&near(v[1].uv,{0,0}),"UV flip");
    check(v[2].rgba==sprite.rgba,"tint");
    check(sprite_indices[5]==3,"triangle indices");
    sprite.size.x=-1; rejects([&]{sprite_vertices(sprite);},"negative size");
    sprite.size={8,4};
    RenderQueue2D q;
    check(q.prepare().batches.empty(),"empty queue");
    Material2D a{1},b{2},c{1,Blend2D::additive};
    q.submit(sprite,b,1,0);
    q.submit(sprite,a,0,2);
    q.submit(sprite,b,0,2);
    q.submit(sprite,a,0,2);
    q.submit(sprite,a,0,2);
    q.submit(sprite,c,0,3);
    q.submit(sprite,a,-1,0);
    const auto p=q.prepare();
    check(p.draws.size()==7,"draw count");
    check(p.draws[0].layer==-1&&p.draws[6].layer==1,"layer order");
    check(p.draws[1].material==a&&p.draws[2].material==b&&p.draws[3].material==a,"stable tie order");
    check(p.batches.size()==5,"adjacent material groups");
    check(p.batches[0].first==0&&p.batches[0].count==2,"first group");
    check(p.batches[2].count==2,"adjacent merge");
    check(p.batches[3].material==c,"blend split");
    check(q.prepare(1).batches.size()==7,"capacity split");
    rejects([&]{q.prepare(0);},"zero batch capacity");
    rejects([&]{q.prepare(16385);},"16-bit capacity overflow");
    check(q.size()==7,"prepare non-destructive");
    sprite.size.x=-1;
    rejects([&]{q.submit(sprite);},"invalid submission");
    check(q.size()==7,"failed submission leaves queue");
    q.clear(); check(q.size()==0,"clear");
    std::cout<<"PASS: "<<checks<<" checks\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n'; return 1;
}
