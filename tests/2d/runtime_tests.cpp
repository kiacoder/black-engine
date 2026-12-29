#include "scene2d.h"
#include "fixed_step2d.h"
#include "input2d.h"
#include "animation_player2d.h"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg) {
    ++checks; if (!ok) throw std::runtime_error(msg);
}
static bool near(double a,double b) { return std::abs(a-b)<0.00001; }
template<class E=std::invalid_argument,class F> static void rejects(F f,const char* msg) {
    bool rejected=false; try { f(); } catch(const E&) { rejected=true; }
    check(rejected,msg);
}
int main() try {
    Scene2D scene;
    auto root=scene.create(Affine2::trs({10,20},0,{2,2}));
    auto child=scene.create(Affine2::trs({3,4},0));
    auto leaf=scene.create(Affine2::trs({1,1},0));
    check(scene.size()==3&&scene.alive(root),"creation");
    scene.set_parent(child,root);
    scene.set_parent(leaf,child);
    auto point=scene.world(leaf).point({});
    check(near(point.x,18)&&near(point.y,30),"hierarchy composition");
    rejects([&]{scene.set_parent(root,leaf);},"cycle");
    rejects([&]{scene.set_parent(root,root);},"self parent");
    check(!scene.parent(root),"failed parent atomic");
    scene.set_local(root,Affine2::trs({5,5},0));
    point=scene.world(leaf).point({});
    check(near(point.x,9)&&near(point.y,10),"ancestor update");
    scene.destroy(child);
    check(!scene.alive(child)&&!scene.parent(leaf),"detach child");
    check(near(scene.world(leaf).tx,1),"preserve local");
    auto replacement=scene.create();
    check(replacement.index==child.index&&replacement.generation!=child.generation,"generation reuse");
    rejects([&]{scene.local(child);},"stale handle");
    rejects([&]{scene.set_parent(leaf,child);},"stale parent");
    rejects([&]{scene.destroy(child);},"stale destroy");
    check(scene.size()==3,"count after reuse");
    rejects([&]{scene.create(Affine2::trs({},std::numeric_limits<float>::infinity()));},"invalid transform");
    FixedStep2D clock(0.125,4);
    auto tick=clock.advance(0.0625);
    check(tick.steps==0&&near(tick.alpha,0.5),"fractional step");
    tick=clock.advance(0.0625);
    check(tick.steps==1&&near(tick.alpha,0),"accumulated step");
    tick=clock.advance(0.3125);
    check(tick.steps==2&&near(tick.alpha,0.5),"multiple steps");
    tick=clock.advance(1.0);
    check(tick.steps==4&&near(tick.dropped_seconds,0.5)&&near(tick.alpha,0.5),"catchup cap");
    tick=clock.advance(0);
    check(tick.steps==0&&near(tick.alpha,0.5),"zero delta");
    clock.reset();
    check(clock.advance(0).alpha==0,"reset");
    FixedStep2D sixty;
    check(sixty.advance(1.0).steps==8,"default catchup cap");
    check(sixty.advance(1.0/60.0).steps==1,"default step");
    rejects([&]{clock.advance(-1);},"negative delta");
    rejects([&]{clock.advance(std::numeric_limits<double>::quiet_NaN());},"NaN delta");
    rejects([]{FixedStep2D invalid(0);},"zero step");
    rejects([]{FixedStep2D invalid(1,0);},"zero budget");
    // Checked APIs preserve the legacy arithmetic and permit a nonthrowing caller.
    FixedStep2D checked,legacy(0.125,4);
    FixedStepResult2D checked_result;
    static_assert(noexcept(FixedStep2D{}));
    static_assert(noexcept(checked.try_configure(0.125,4)));
    static_assert(noexcept(checked.try_advance(0,checked_result)));
    check(checked.try_configure(0.125,4)&&checked.step_seconds()==0.125,"checked configure");
    for(double dt:{0.0625,0.0625,0.3125,1.0,0.0,0.03125,0.5,
                   std::numeric_limits<double>::max()}) {
        const auto expected=legacy.advance(dt);
        check(checked.try_advance(dt,checked_result)&&checked_result.steps==expected.steps&&
              checked_result.alpha==expected.alpha&&checked_result.dropped_seconds==expected.dropped_seconds,
              "checked timing agrees exactly with legacy wrapper");
    }
    checked.reset();
    check(checked.try_advance(0.0625,checked_result)&&checked_result.alpha==0.5,"checked retained phase");
    const auto infinity=std::numeric_limits<double>::infinity();
    const auto nan=std::numeric_limits<double>::quiet_NaN();
    for(double dt:{-1.0,infinity,-infinity,nan}) {
        checked_result={123,0.25,4.0};
        check(!checked.try_advance(dt,checked_result)&&checked_result.steps==123&&
              checked_result.alpha==0.25&&checked_result.dropped_seconds==4.0,
              "invalid checked delta leaves output intact");
    }
    for(double step:{0.0,-0.5,infinity,nan,std::numeric_limits<double>::max()}) {
        check(!checked.try_configure(step,4)&&checked.step_seconds()==0.125,
              "invalid checked configuration leaves interval intact");
    }
    check(!checked.try_configure(0.25,0)&&checked.step_seconds()==0.125,"zero checked budget refused");
    check(checked.try_advance(0.0625,checked_result)&&checked_result.steps==1&&checked_result.alpha==0,
          "failed checked configuration and delta leave phase intact");
    check(checked.try_advance(1.0,checked_result)&&checked_result.steps==4&&checked_result.dropped_seconds==0.5,
          "failed checked configuration leaves step cap intact");
    check(checked.try_advance(0.0625,checked_result)&&checked_result.alpha==0.5,
          "phase exists before successful reconfiguration");
    check(checked.try_configure(0.25,2)&&checked.try_advance(0.125,checked_result)&&
          checked_result.steps==0&&checked_result.alpha==0.5,"successful reconfigure resets phase");
    check(checked.try_advance(1.0,checked_result)&&checked_result.steps==2&&checked_result.dropped_seconds==0.5,
          "successful reconfigure updates cap");
    InputSnapshot2D input;
    input.set_button(7,true);
    check(input.down(7)&&input.pressed(7)&&!input.released(7),"press");
    input.begin_frame();
    input.set_button(7,true);
    check(input.down(7)&&!input.pressed(7),"repeat suppressed");
    input.set_button(7,false);
    input.set_button(7,true);
    check(input.pressed(7)&&input.released(7)&&input.down(7),"both edges");
    input.set_pointer({100,200});
    check(input.has_pointer()&&near(input.pointer_delta().x,0),"first pointer");
    input.set_pointer({103,202});
    input.set_pointer({104,205});
    check(near(input.pointer_delta().x,4)&&near(input.pointer_delta().y,5),"accumulated pointer");
    input.begin_frame();
    check(near(input.pointer_delta().x,0)&&input.down(7),"frame reset");
    input.focus_lost();
    check(!input.down(7)&&input.released(7)&&!input.has_pointer(),"focus release");
    input.set_pointer({999,999});
    check(near(input.pointer_delta().x,0),"reacquire pointer");
    rejects<std::out_of_range>([&]{input.set_button(256,true);},"button bounds");
    rejects([&]{input.set_pointer({0,std::numeric_limits<float>::infinity()});},"invalid pointer");
    Animation2D animation({{{0,0,1,1},0.25},{{1,0,1,1},0.75}});
    AnimationPlayer2D loop(animation);
    loop.advance(0.25);
    check(loop.frame_index()==1&&near(loop.time(),0.25),"advance");
    loop.pause(); loop.advance(0.5);
    check(!loop.playing()&&near(loop.time(),0.25),"pause");
    loop.play(); loop.advance(0.75);
    check(loop.playing()&&loop.frame_index()==0&&near(loop.time(),0),"wrap");
    loop.seek(2.5);
    check(loop.frame().region.x==1&&near(loop.time(),0.5),"loop seek");
    loop.advance(std::numeric_limits<double>::max());
    check(loop.time()>=0&&loop.time()<1,"large finite delta");
    loop.restart();
    check(loop.playing()&&loop.time()==0,"restart");
    AnimationPlayer2D once(animation,Playback2D::once);
    once.advance(100);
    check(once.finished()&&!once.playing()&&once.frame_index()==1,"once finish");
    once.play();
    check(!once.playing(),"finished stays stopped");
    once.seek(0);
    check(!once.finished()&&!once.playing(),"seek preserves pause");
    once.play(); once.advance(0.5);
    check(once.playing()&&once.frame_index()==1,"resume after seek");
    rejects([&]{once.seek(-1);},"invalid seek");
    rejects([&]{once.advance(-1);},"invalid advance");
    std::cout<<"PASS: "<<checks<<" checks\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n'; return 1;
}
