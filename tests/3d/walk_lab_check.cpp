#include "physics3d/walk_lab.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
using namespace black::crate_lab;
static void check(bool result,const char* why){if(!result)throw std::runtime_error(why);}
static void steps(WalkLab& lab,int n,WalkInput input={}) {
    for(int i=0;i<n;++i)check(lab.tick(input),"physics capacity error");
}
int main() try {
    WalkLab lab;
    steps(lab,18);
    auto s=lab.snapshot();
    check(s.player.grounded&&std::abs(s.player.feet.y)<.06f,"player is not on the floor");
    check(s.aim_at_crate,"spawn crosshair should find starter crate");
    WalkInput push;push.shove=true;
    steps(lab,1,push);
    const auto shove=lab.snapshot();
    check(shove.shoved&&shove.boxes[7].velocity.z>.4f,"shove did not reach actual rigid body");
    steps(lab,55);
    const auto displaced=lab.snapshot().boxes[7].position.z-s.boxes[7].position.z;
    std::printf("Starter crate displaced %.3f m\n",displaced);
    check(displaced>.1f,"crate did not move");
    lab.reset();
    WalkInput left;left.strafe=-1;
    steps(lab,65,left);
    check(lab.snapshot().player.feet.x<-3,"strafe did not move");
    steps(lab,1,push);
    check(!lab.snapshot().shoved,"off-target attempt applied a shove");
    steps(lab,240,left);
    const auto wall=lab.snapshot();
    check(wall.player.feet.x<-7.0f&&wall.player.feet.x>-7.65f,"capsule passed through wall");
    WalkInput jump;jump.jump=true;
    steps(lab,1,jump);
    float peak=0;
    for(int i=0;i<70;++i) {
        steps(lab,1);
        peak=std::max(peak,lab.snapshot().player.feet.y);
    }
    check(peak>.65f&&peak<1.2f&&lab.snapshot().player.grounded,"jump did not land");
    lab.reset();
    WalkInput right;right.strafe=1;
    steps(lab,77,right);
    WalkInput up;up.forward=1;
    steps(lab,195,up);
    const auto ramp=lab.snapshot();
    std::printf("Ramp exit (%.3f, %.3f, %.3f) grounded=%d\n",ramp.player.feet.x,ramp.player.feet.y,ramp.player.feet.z,int(ramp.player.grounded));
    check(ramp.player.feet.y>1.3f&&ramp.player.feet.y<1.7f&&ramp.player.feet.z>4&&
        ramp.player.grounded,"capsule did not ascend ramp to platform");
    lab.reset();
    const auto reset=lab.snapshot();
    check(reset.boxes.size()==s.boxes.size()&&reset.boxes[7].position.z==-2.62f&&
        reset.player.feet.z==-5.f,"reset did not restore room");
    std::printf("Grounded spawn; ray shove %.3f m/s; wall x %.3f; jump peak %.3f m; ramp y %.3f; clean reset\n",
        shove.boxes[7].velocity.z,wall.player.feet.x,peak,ramp.player.feet.y);
    return 0;
} catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
