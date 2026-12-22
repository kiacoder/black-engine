#include "skin_playback.h"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
namespace {
bool near(double a,double b) {return std::abs(a-b)<1e-10;}
}
int main() {
    const std::array<black::ImportedMotionClipV1,3> clips{{{"Bend",0,2},{"Zero",0,0},{"Invalid",0,-1}}};
    black::SkinPlaybackClockV1 clock;
    if(clock.Advance(1)||clock.Seek(0)||clock.Select(clips,3)||!clock.Select(clips,0)) return 1;
    clock.SetPlaying(true);
    if(!clock.Advance(.5)||!near(clock.Seconds(),.5)||!clock.SetRate(2)||!clock.Advance(.5)||!near(clock.Seconds(),1.5)) return 2;
    if(!clock.Advance(.5)||!near(clock.Seconds(),.5)) return 3;
    clock.SetPlaying(false);
    if(!clock.Advance(1)||!near(clock.Seconds(),.5)||!clock.Seek(2)) return 4;
    if(clock.Seek(2.1)||clock.SetRate(0)||clock.Advance(-1)||clock.Select(clips,2)||!near(clock.Seconds(),2)) return 5;
    clock.SetLoop(false);clock.SetPlaying(true);
    if(!clock.Seek(1.5)||!clock.Advance(.5)||clock.Playing()||!near(clock.Seconds(),2)) return 6;
    if(!clock.Select(clips,1)) return 7;
    clock.SetPlaying(true);
    if(!clock.Advance(1)||clock.Playing()||!near(clock.Seconds(),0)) return 8;
    if(clock.Advance(std::numeric_limits<double>::quiet_NaN())) return 9;
    // 60 repeatable ticks per second; independent evaluation copies transport.
    if(!clock.Select(clips,0)||!clock.SetRate(1)) return 10;
    clock.SetLoop(true);clock.SetPlaying(true);
    for(int tick=0;tick<59;++tick) if(!clock.Advance(1.0/60)) return 11;
    auto proposed=clock;
    if(!proposed.Advance(1.0/60)||!near(proposed.Seconds(),1)||!near(clock.Seconds(),59.0/60)) return 12;
    std::cout<<"Playback clock: seek, pause, rate, loop, clip selection and deterministic ticks passed\n";
    return 0;
}
