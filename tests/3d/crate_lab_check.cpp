#include "physics3d/crate_lab.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <stdexcept>
using namespace black::crate_lab;
static void check(bool result, const char* reason) {
    if (!result) throw std::runtime_error(reason);
}
static float length(Vec p) { return std::sqrt(p.x*p.x + p.y*p.y + p.z*p.z); }
static void advance(Lab& lab, int n) {
    for (int i=0; i<n; ++i) check(lab.tick(), "backend capacity exceeded");
}
int main() try {
    Lab lab;
    lab.shove(false);
    const auto center = lab.poses().back();
    advance(lab, 30);
    check(lab.poses().back().position.x > -1.3f, "center push did not slide");
    lab.reset(Scene::impact);
    lab.shove(true);
    const auto corner = lab.poses().back();
    check(std::abs(center.velocity.x - corner.velocity.x) < .001f, "impulse mismatch");
    check(length(center.spin) < .001f && length(corner.spin) > 2.f, "angular response mismatch");
    advance(lab, 24);
    const auto tipped = lab.poses().back().rotation;
    check(length({tipped.x,tipped.y,tipped.z}) > .05f, "corner hit did not visibly rotate");
    lab.reset(Scene::ramp);
    const float x = lab.poses().back().position.x;
    advance(lab, 180);
    const auto ramp = lab.poses().back();
    check(ramp.position.x > x+1.5f && ramp.position.y > .38f && ramp.position.y < .66f,
        "crate did not roll/slide from ramp onto floor");
    lab.reset(Scene::stack);
    advance(lab, 600);
    const auto stack = lab.poses();
    for (std::size_t i=1; i<stack.size(); ++i) {
        const auto& b=stack[i];
        check(std::abs(b.position.y - (static_cast<float>(i)-.5f)) < .07f &&
            std::abs(b.position.x)<.12f && std::abs(b.position.z)<.12f && !b.active &&
            length(b.velocity)<.001f && length(b.spin)<.001f, "stack did not settle");
    }
    std::vector<double> samples;
    for (int trial=0; trial<10; ++trial) {
        lab.reset(Scene::stack);
        for (int i=0; i<90; ++i) {
            const auto t=std::chrono::steady_clock::now();
            check(lab.tick(), "benchmark exceeded capacity");
            samples.push_back(std::chrono::duration<double,std::micro>(
                std::chrono::steady_clock::now()-t).count());
        }
    }
    std::sort(samples.begin(),samples.end());
    std::printf("Center/corner initial spin: %.3f / %.3f rad/s; 5/5 stack bodies asleep\n"
        "Ramp landed at x=%.3f y=%.3f; stack window 900 ticks (no render): median %.2f us, p99 %.2f us\n",
        length(center.spin), length(corner.spin), ramp.position.x, ramp.position.y,
        samples[samples.size()/2], samples[samples.size()*99/100-1]);
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what()); return 1;
}
