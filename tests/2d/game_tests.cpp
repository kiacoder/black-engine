#include "reference_game2d.h"
#include <iostream>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg) { ++checks; if(!ok) throw std::runtime_error(msg); }
template<class F> static void rejects(F f,const char* msg) {
    bool rejected=false; try{f();}catch(const std::invalid_argument&){rejected=true;}check(rejected,msg);
}
int main() try {
    CollisionWorld2D world;
    Bounds2D body{{0,0},{2,2}};
    world.add({{{8,-10},{10,10}},{}});
    world.add({{{4,-10},{6,10}},{}});
    auto hit=world.first_hit(body,{10,0});
    check(hit&&hit->collider==1&&hit->hit.fraction==0.2,"earliest hit");
    auto slide=move_and_slide_2d(world,body,{10,3});
    check(slide.bounds.max.x==4&&slide.bounds.min.y==3,"wall slide");
    check(slide.contacts==1&&slide.remaining.x==0&&slide.remaining.y==0,"slide completion");
    check(!world.first_hit(slide.bounds,{},{}),"no penetration");
    world.add({{{-10,5},{10,7}},{}});
    slide=move_and_slide_2d(world,body,{10,10});
    check(slide.bounds.max.x==4&&slide.bounds.max.y==5&&slide.contacts==2,"corner stop");
    auto overlap=move_and_slide_2d(world,{{4.5f,0},{5.5f,1}},{1,0});
    check(overlap.initial_overlap&&overlap.applied.x==0,"initial overlap stops");
    check(move_and_slide_2d(world,{{4.5f,0},{5.5f,1}},{}).initial_overlap,"stationary overlap");
    check(!world.first_hit(body,{10,0},{2,2}),"mask excludes colliders");
    rejects([&]{world.add({{{0,0},{0,1}}, {}});},"invalid collider");
    rejects([&]{move_and_slide_2d(world,body,{}, {},0);},"invalid contact budget");
    world.clear(); check(world.size()==0,"clear world");
    slide=move_and_slide_2d(world,body,{3,-4});
    check(slide.bounds.min.x==3&&slide.bounds.min.y==-4,"unobstructed movement");
    RenderQueue2D a,b;
    Sprite2D s; s.size={2,2}; s.pivot={0,0}; s.rgba=0xff0000ffu;
    a.submit(s,{},2); a.submit(s,{},0);
    s.rgba=0xff00ff00u; b.submit(s,{},1); b.submit(s,{},2);
    std::array sources{a.prepare(),b.prepare()};
    auto merged=merge_draws_2d(sources,2);
    check(merged.draws.size()==4&&merged.batches.size()==2,"merged capacity");
    check(merged.draws[0].layer==0&&merged.draws[1].layer==1,"global order");
    check(merged.draws[2].vertices[0].rgba==0xff0000ffu&&merged.draws[3].vertices[0].rgba==0xff00ff00u,"cross source ties");
    ReferenceImage2D image(2,2); render_reference_2d(image,merged);
    check(image.pixel(0,0)==0xff00ff00u,"merged painter pixels");
    sources[0].batches.clear();
    rejects([&]{merge_draws_2d(sources);},"invalid source");
    ReferenceGame2D game;
    InputSnapshot2D input;
    check(game.render().pixel(24,24)==0xffe6c94au,"initial player pixel");
    input.set_button(ReferenceGame2D::right,true);
    for(int i=0;i<40;++i) game.advance(1.0/60.0,input);
    check(game.body().max.x==64&&!game.won(),"player stops at wall");
    input.set_button(ReferenceGame2D::right,false);
    input.set_button(ReferenceGame2D::down,true);
    for(int i=0;i<24;++i) game.advance(1.0/60.0,input);
    check(game.body().min.y==68,"move below wall");
    input.set_button(ReferenceGame2D::down,false);
    input.set_button(ReferenceGame2D::right,true);
    for(int i=0;i<40;++i) game.advance(1.0/60.0,input);
    check(game.won()&&game.ticks()==104,"scripted goal reached");
    const auto final=game.body();
    game.advance(1.0/60.0,input);
    check(game.body().min.x==final.min.x,"win stops movement");
    check(game.render().pixel(123,75)!=0xff55d37fu,"goal removed");
    ReferenceGame2D glance;
    InputSnapshot2D diagonal;
    diagonal.set_button(ReferenceGame2D::right,true);
    for(int i=0;i<18;++i) glance.advance(1.0/60.0,diagonal);
    diagonal.set_button(ReferenceGame2D::down,true);
    for(int i=0;i<12;++i) glance.advance(1.0/60.0,diagonal);
    const auto glancing=glance.body();
    check(glancing.max.x==64&&glancing.min.y>36&&glancing.min.y<38,"diagonal tile glance");
    auto glance_image=glance.render();
    check(glance_image.pixel(60,40)==0xffe6c94au,"player overlays floor tile");
    check(glance_image.pixel(64,40)==0xff947659u,"adjacent wall preserved");
    const auto digest=[](const ReferenceImage2D& frame) {
        std::uint64_t hash=14695981039346656037ull;
        for(auto pixel:frame.pixels()) for(unsigned shift=0;shift<32;shift+=8) {
            hash^=(pixel>>shift)&255u; hash*=1099511628211ull;
        }
        return hash;
    };
    std::cout<<"TRACE RGBA8 FNV1a glance="<<std::hex<<digest(glance_image)
             <<" final="<<digest(game.render())<<std::dec<<'\n';
    std::cout<<"PASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
