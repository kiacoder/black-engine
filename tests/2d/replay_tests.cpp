#include "replay2d.h"
#include <sstream>
#include <type_traits>
#include <iostream>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg){++checks;if(!ok)throw std::runtime_error(msg);}
template<class F>static void rejects(F f,const char* msg){
    bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}check(bad,msg);
}
int main() try {
    InputTrace2D trace;
    trace.append(2,2);trace.append(3,2);trace.append(1,8);
    check(trace.ticks()==6&&trace.runs().size()==2,"coalescing");
    check(trace.runs()[0].ticks==5,"coalesced count");
    rejects([&]{trace.append(0,0);},"zero run");
    rejects([&]{trace.append(1,16);},"invalid mask");
    rejects([&]{trace.append(InputTrace2D::max_ticks,0);},"tick cap");
    check(trace.ticks()==6,"rejected run unchanged");
    std::ostringstream encoded;encode_trace_2d(encoded,trace);
    check(encoded.str()=="BE2D-1\n5 2\n1 8\n","canonical encoding");
    std::istringstream input(encoded.str());
    const auto decoded=decode_trace_2d(input);
    check(decoded.ticks()==6&&decoded.runs()[1].mask==8,"round trip");
    for(const char* bad:{"","BE2D-2\n","BE2D-1\n1 2","BE2D-1\n0 0\n",
                        "BE2D-1\n01 2\n","BE2D-1\n1 16\n","BE2D-1\n1 -1\n",
                        "BE2D-1\n1 2 3\n","BE2D-1\n36001 0\n","BE2D-1\n36000 0\n1 0\n",
                        "BE2D-1\n123456789012345678901234567890123 0\n"}) {
        rejects([&]{std::istringstream s(bad);decode_trace_2d(s);},"malformed trace");
    }
    InputSnapshot2D buttons;
    buttons.set_button(ReferenceGame2D::right,true);
    buttons.set_button(ReferenceGame2D::down,true);
    check(capture_buttons_2d(buttons)==10,"capture mapped buttons");
    auto win=winning_trace_2d();
    ReferenceGame2D first,second;
    replay_trace_2d(first,win);
    std::ostringstream out;encode_trace_2d(out,win);
    std::istringstream in(out.str());replay_trace_2d(second,decode_trace_2d(in));
    check(first.won()&&second.won()&&first.ticks()==104,"winning replay");
    check(first.body().min.x==second.body().min.x&&first.body().min.y==second.body().min.y,"matching state");
    check(first.render().pixels()==second.render().pixels(),"matching frames");
    InputTrace2D empty;ReferenceGame2D idle;replay_trace_2d(idle,empty);
    check(idle.ticks()==0&&!idle.won(),"empty replay");
    const auto frame=first.render();
    std::uint64_t hash=14695981039346656037ull;
    for(auto pixel:frame.pixels())for(unsigned shift=0;shift<32;shift+=8){
        hash^=(pixel>>shift)&255u;hash*=1099511628211ull;
    }
    check(hash==0x4406c48b7d244ba5ull,"pinned reference frame");
    ReferenceGame2D live;
    InputRecorder2D recorder;
    InputSnapshot2D controls;
    controls.set_button(ReferenceGame2D::right,true);
    auto step=recorder.advance(live,0.5/60.0,controls);
    check(step.steps==0&&recorder.trace().ticks()==0,"no simulated tick recorded");
    step=recorder.advance(live,3.5/60.0,controls);
    check(step.steps==4&&recorder.trace().ticks()==4,"multi-tick recording");
    for(int i=0;i<36;++i) recorder.advance(live,1.0/60.0,controls);
    controls.set_button(ReferenceGame2D::right,false);
    controls.set_button(ReferenceGame2D::down,true);
    for(int i=0;i<24;++i) recorder.advance(live,1.0/60.0,controls);
    controls.set_button(ReferenceGame2D::down,false);
    controls.set_button(ReferenceGame2D::right,true);
    for(int i=0;i<40;++i) recorder.advance(live,1.0/60.0,controls);
    check(live.won()&&live.ticks()==104,"live recorded win");
    check(recorder.complete()&&recorder.trace().ticks()==104&&recorder.trace().runs().size()==3,"complete recording");
    check(live.snapshot().win_tick==91&&live.snapshot().win_tick==first.snapshot().win_tick,"exact win tick matches direct replay");
    std::ostringstream saved;encode_trace_2d(saved,recorder.trace());
    std::istringstream loaded(saved.str());
    ReplaySession2D session(decode_trace_2d(loaded));
    check(session.position()==0&&session.length()==104&&!session.playing(),"session starts paused");
    check(session.advance(5)==0,"paused advance");
    check(session.step()&&session.position()==1,"single step");
    session.play();
    check(session.advance(39)==39&&session.position()==40,"bounded advance");
    check(session.snapshot().body.max.x==64,"replayed wall contact");
    session.pause();
    check(session.advance(10)==0,"pause preserves state");
    session.seek(104);
    const auto state=session.snapshot(),original=live.snapshot();
    check(session.finished()&&!session.playing(),"seek to end");
    check(state.won&&state.win_tick==original.win_tick&&state.ticks==original.ticks,"replay snapshot matches");
    check(state.body.min.x==original.body.min.x&&state.body.min.y==original.body.min.y,"replay position matches");
    check(session.render().pixels()==live.render().pixels(),"recorded frame exact");
    session.play();check(!session.playing()&&!session.step(),"end remains paused");
    session.seek(0);
    check(!session.snapshot().won&&session.position()==0,"rewind resets game");
    session.play();
    check(session.advance(1000)==104&&session.finished()&&!session.playing(),"play stops at end");
    bool bad_seek=false;try{session.seek(105);}catch(const std::out_of_range&){bad_seek=true;}
    check(bad_seek&&session.position()==104,"invalid seek preserves session");
    recorder.reset();
    for(std::uint32_t i=0;i<InputTrace2D::max_ticks;++i)recorder.observe(controls);
    check(recorder.complete()&&recorder.trace().ticks()==InputTrace2D::max_ticks,"recorder exact capacity");
    recorder.observe(controls);
    check(!recorder.complete()&&recorder.trace().ticks()==InputTrace2D::max_ticks,"recorder reports truncated prefix");
    recorder.reset();check(recorder.complete()&&recorder.trace().ticks()==0,"recorder reset");
    ReferenceGame2D capped;
    auto capped_step=recorder.advance(capped,1.0,controls);
    check(capped_step.steps==8&&capped_step.dropped_seconds>0&&recorder.trace().ticks()==8,"only executed catchup ticks recorded");
    static_assert(!std::is_move_constructible_v<ReplaySession2D>);
    static_assert(!std::is_copy_constructible_v<ReplaySession2D>);
    InputTrace2D source; source.append(7,2);
    InputTrace2D moved(std::move(source));
    check(source.ticks()==0&&source.runs().empty(),"moved trace resets source");
    check(moved.ticks()==7&&moved.runs().size()==1,"move preserves trace");
    source.append(2,8);
    check(source.ticks()==2&&source.runs()[0].mask==8,"moved source reusable");
    moved=std::move(source);
    check(moved.ticks()==2&&source.ticks()==0&&source.runs().empty(),"move assignment resets source");
    auto* self=&moved;
    moved=std::move(*self);
    check(moved.ticks()==2&&moved.runs().size()==1,"self move preserves trace");
    InputTrace2D full;full.append(InputTrace2D::max_ticks,0);
    InputTrace2D taken(std::move(full));
    full.append(1,1);
    check(taken.ticks()==InputTrace2D::max_ticks&&full.ticks()==1,"full moved trace reusable");
    std::ostringstream moved_text;encode_trace_2d(moved_text,full);
    check(moved_text.str()=="BE2D-1\n1 1\n","moved source encoding");
    InputTrace2D copy=moved;
    check(copy.ticks()==2&&copy.runs()[0].mask==8,"copy preserves invariant");
    std::cout<<"TRACE "<<std::hex<<hash<<std::dec<<"\nPASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
