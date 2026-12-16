#include "sample_frontend.h"
#include <iostream>
using namespace black::two_d;
using namespace black::two_d::sample;
static int checks=0;
static void check(bool ok,const char* msg){++checks;if(!ok)throw std::runtime_error(msg);}
int main() try {
    auto view=fit_viewport(800,600);
    check(view.x==0&&view.y==60&&view.width==800&&view.height==480,"vertical letterbox");
    view=fit_viewport(800,240);
    check(view.x==200&&view.y==0&&view.width==400&&view.height==240,"horizontal letterbox");
    view=fit_viewport(0,200);check(view.width==0&&view.height==0,"minimized");
    view=fit_viewport(1,1);check(view.width==0,"tiny viewport");
    view=fit_viewport(320,192);check(view.width==320&&view.height==192,"exact aspect");
    ReferenceImage2D pixel(1,1,0x44332211u);
    check(bgra_pixels(pixel)[0]==0x44112233u,"BGRA channel order");
    Frontend front;
    front.key(ReferenceGame2D::right,true);
    front.advance(1.0/60.0);
    check(front.snapshot().body.min.x==22,"mapped movement");
    front.focus_lost();
    check(!front.down(ReferenceGame2D::right),"focus release");
    front.advance(1.0/60.0);
    check(front.snapshot().body.min.x==22,"no stuck movement");
    Frontend game;
    game.key(ReferenceGame2D::right,true);
    for(int i=0;i<40;++i) game.advance(1.0/60.0);
    game.key(ReferenceGame2D::right,false);
    game.key(ReferenceGame2D::down,true);
    for(int i=0;i<24;++i) game.advance(1.0/60.0);
    game.key(ReferenceGame2D::down,false);
    game.key(ReferenceGame2D::right,true);
    for(int i=0;i<40;++i) game.advance(1.0/60.0);
    ReferenceGame2D reference;replay_trace_2d(reference,winning_trace_2d());
    check(game.snapshot().won&&game.snapshot().win_tick==reference.snapshot().win_tick,"frontend replay win tick");
    check(game.render().pixels()==reference.render().pixels(),"frontend replay frame parity");
    std::cout<<"PASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
