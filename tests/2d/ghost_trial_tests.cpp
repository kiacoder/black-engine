#include "sample_frontend.h"
#include <iostream>

using namespace black::two_d;
using namespace black::two_d::sample;
static unsigned checks=0;
static void check(bool ok,const char* label) {
    ++checks;
    if (!ok) throw std::runtime_error(label);
}
static void drive(Frontend& front,ReferenceGame2D::Button key,unsigned ticks) {
    front.key(key,true);
    for(unsigned i=0;i<ticks;++i) front.advance(1.0/60.0);
    front.key(key,false);
}
static bool same_body(const Bounds2D& a,const Bounds2D& b) {
    return a.min.x==b.min.x&&a.min.y==b.min.y&&a.max.x==b.max.x&&a.max.y==b.max.y;
}
int main() try {
    Frontend trial;
    trial.advance(4.0);
    check(trial.snapshot().ticks==0&&!trial.ghost_snapshot(),"waiting before the first move is free");
    drive(trial,ReferenceGame2D::right,40);
    drive(trial,ReferenceGame2D::down,24);
    drive(trial,ReferenceGame2D::right,40);
    const auto slow=trial.best_ticks();
    check(slow>0&&slow<104&&trial.recorded_ticks()==104,"best trace stops on exact victory tick");
    check(trial.trial_finish()&&trial.trial_finish()->new_best&&
          !trial.trial_finish()->opponent_ticks,"first run creates a personal best");
    trial.restart_live();
    check(trial.best_ticks()==slow&&trial.ghost_snapshot()&&trial.ghost_snapshot()->ticks==0,
          "retry starts the saved best at tick zero");
    check(trial.render().pixels()!=ReferenceGame2D{}.render().pixels(),"visible ghost halo");
    ReplaySession2D expected(winning_trace_2d());
    // Alternate deltas including a catch-up frame: both simulations must stay in lockstep.
    trial.key(ReferenceGame2D::right,true);
    trial.advance(3.0/60.0);
    expected.seek(3);
    check(trial.ghost_snapshot()->ticks==3&&
          same_body(trial.ghost_snapshot()->body,expected.snapshot().body),
          "ghost follows original input on a catch-up frame");
    check(same_body(trial.snapshot().body,expected.snapshot().body),
          "coincident ghost never blocks the live player");
    trial.key(ReferenceGame2D::right,false);
    trial.toggle_recorded_replay();
    trial.advance(2.0/60.0);
    check(trial.replay_active()&&!trial.ghost_snapshot(),"standalone replay omits ghost");
    trial.toggle_recorded_replay();
    check(trial.snapshot().ticks==3&&trial.ghost_snapshot()->ticks==3,
          "preview preserves both live and ghost cursors");
    drive(trial,ReferenceGame2D::right,17);
    drive(trial,ReferenceGame2D::down,24);
    drive(trial,ReferenceGame2D::right,40);
    check(trial.trial_finish()&&trial.trial_finish()->opponent_ticks==slow&&
          trial.trial_finish()->new_best&&trial.best_ticks()+20==slow,
          "faster run reports exact delta and replaces the best");
    const auto fast=trial.best_ticks();
    trial.restart_live();
    drive(trial,ReferenceGame2D::right,40);
    drive(trial,ReferenceGame2D::down,24);
    drive(trial,ReferenceGame2D::right,40);
    check(trial.trial_finish()&&!trial.trial_finish()->new_best&&
          trial.trial_finish()->opponent_ticks==fast&&trial.trial_finish()->ticks==slow&&
          trial.best_ticks()==fast,"slower run preserves the record");
    trial.restart_live();
    drive(trial,ReferenceGame2D::right,20);
    drive(trial,ReferenceGame2D::down,24);
    drive(trial,ReferenceGame2D::right,40);
    check(trial.trial_finish()&&trial.trial_finish()->ticks==fast&&
          trial.trial_finish()->opponent_ticks==fast&&!trial.trial_finish()->new_best,
          "tied run preserves the original");
    std::cout<<"Ghost trial PASS: "<<checks<<" checks; initial="<<slow
             <<" faster="<<fast<<" saved="<<trial.best_ticks()<<'\n';
} catch(const std::exception& e) {std::cerr<<"Ghost trial FAIL: "<<e.what()<<'\n';return 1;}
