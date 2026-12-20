#include "circuit_art.h"
#include "circuit_ui.h"
#include "sample_frontend.h"
#include <iostream>

using namespace black::two_d;
using namespace black::two_d::sample;
static unsigned checks=0;
static void check(bool ok,const char* name){++checks;if(!ok)throw std::runtime_error(name);}
int main() try {
    const auto menu=ui::layout(630,405,ui::Screen::courses);
    check(menu.count==3,"three visible course buttons");
    ui::Focus focus;
    focus.sync(ui::Screen::courses,menu);
    focus.tab(menu,false);
    check(focus.confirm(menu)==ui::Action::underpass,"first focus");
    focus.tab(menu,true);
    check(focus.confirm(menu)==ui::Action::skyline,"reverse focus wraps");
    const auto a=menu.buttons[0].bounds,b=menu.buttons[1].bounds;
    focus.down(menu,a.x+5,a.y+5);
    check(!focus.up(menu,b.x+5,b.y+5),"drag cannot activate another button");
    focus.down(menu,b.x+5,b.y+5);
    check(focus.up(menu,b.x+6,b.y+6)==ui::Action::switchback,"same-button click");
    focus.down(menu,b.x+5,b.y+5);focus.cancel();
    check(!focus.up(menu,b.x+5,b.y+5),"capture loss cancels activation");
    const auto result=ui::layout(630,405,ui::Screen::results);
    focus.sync(ui::Screen::results,result);
    check(focus.confirm(result)==ui::Action::retry,"result focus starts on retry");
    check(result.count==2&&result.panel.contains(result.buttons[1].bounds.x,result.buttons[1].bounds.y),
          "result buttons stay in card");
    check(!menu.hit(a.x+a.w,a.y+5),"half-open target");
    check(!ui::layout(10,4,ui::Screen::race).count,"minimized/tiny layout no actions");

    const ReferenceGame2D base;
    const auto legacy=base.render().pixels();
    const auto art1=art::compose(Course2D::classic,base.snapshot());
    const auto second=art::compose(Course2D::classic,base.snapshot());
    check(art1.valid()&&art1.width()==480&&art1.height()==288,"presentation resolution");
    check(art1.pixels()==second.pixels(),"art output deterministic for the same pose");
    check(art1.pixels()!=art::compose(Course2D::classic,base.snapshot(),base.snapshot()).pixels(),
          "ghost adds a visible overlay");
    check(art1.pixels()!=art::compose(Course2D::classic,base.snapshot(),std::nullopt,art::Heading::up).pixels(),
          "drone directional frames differ");
    check(art::deck(Course2D::classic).pixels()!=art::deck(Course2D::switchback).pixels()&&
          art::deck(Course2D::switchback).pixels()!=art::deck(Course2D::skyline).pixels(),"distinct course art");
    check(base.render().pixels()==legacy&&base.snapshot().ticks==0,"presentation never mutates simulation");
    std::cout<<"Presentation PASS: "<<checks<<" checks\n";
} catch(const std::exception& e){std::cerr<<"Presentation FAIL: "<<e.what()<<'\n';return 1;}
