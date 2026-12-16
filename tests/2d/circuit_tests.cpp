#include "sample_frontend.h"
#include <iostream>

using namespace black::two_d;
using namespace black::two_d::sample;
static unsigned checks=0;
static void check(bool ok,const char* label) {
    ++checks;
    if(!ok)throw std::runtime_error(label);
}
static void play(Frontend& f,const InputTrace2D& trace) {
    for(const auto& run:trace.runs()) {
        for(std::size_t i=0;i<4;++i)
            f.key(static_cast<ReferenceGame2D::Button>(i),(run.mask&(1u<<i))!=0);
        for(std::uint32_t t=0;t<run.ticks;++t)f.advance(1.0/60.0);
    }
    f.focus_lost();
}
int main() try {
    Frontend circuit;
    std::array<InputTrace2D,courses_2d.size()> saved;
    std::array<std::vector<std::uint32_t>,courses_2d.size()> layouts;
    for(const auto course:courses_2d) {
        const auto i=static_cast<std::size_t>(course);
        circuit.select_course(course);
        layouts[i]=circuit.render().pixels();
        check(circuit.course()==course&&circuit.best_ticks()==0,"course starts without another map's record");
        const auto route=winning_trace_2d(course);
        play(circuit,route);
        const auto live=circuit.snapshot();
        check(live.won&&live.split_tick&&*live.split_tick<*live.win_tick,"route wins after hitting split");
        check(circuit.best_ticks()==*live.win_tick&&live.win_tick<=route.ticks(),"exact win prefix saved");
        saved[i]=circuit.best_trace();
        validate_best_run(saved[i],course);
        ReplaySession2D replay(saved[i],course);
        replay.seek(saved[i].ticks());
        check(replay.snapshot().win_tick==live.win_tick&&replay.snapshot().split_tick==live.split_tick&&
              replay.render().pixels()==circuit.render().pixels(),"same course replay preserves split and final pixels");
        std::wcout<<course_spec_2d(course).name<<L": split="<<*live.split_tick<<L" finish="<<*live.win_tick<<L'\n';
    }
    check(layouts[0]!=layouts[1]&&layouts[1]!=layouts[2]&&layouts[0]!=layouts[2],"three distinct starting layouts");
    for(const auto course:courses_2d) {
        const auto i=static_cast<std::size_t>(course);
        circuit.select_course(course);
        check(circuit.ghost_snapshot()&&circuit.ghost_snapshot()->ticks==0&&
              circuit.best_ticks()==saved[i].ticks(),"selection restores only that course's ghost");
        play(circuit,winning_trace_2d(course));
        check(circuit.ghost_split_tick()==circuit.snapshot().split_tick&&circuit.trial_finish()&&
              circuit.trial_finish()->opponent_ticks==saved[i].ticks()&&!circuit.trial_finish()->new_best,
              "matching ghost gives a tied split and finish");
        circuit.play_demo();
        for(std::uint32_t frame=0;frame<winning_trace_2d(course).ticks();++frame)circuit.advance(1.0/60.0);
        check(circuit.replay_finished()&&circuit.snapshot().won,"built-in demonstration wins the selected map");
    }
    bool wrong=false;
    try{validate_best_run(saved[0],Course2D::switchback);}
    catch(const std::invalid_argument&){wrong=true;}
    check(wrong,"Underpass trace rejected as Switchback personal best");
    std::wcout<<L"Circuit PASS: "<<checks<<L" checks\n";
} catch(const std::exception& e){std::cerr<<"Circuit FAIL: "<<e.what()<<'\n';return 1;}
