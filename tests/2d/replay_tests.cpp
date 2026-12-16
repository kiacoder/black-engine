#include "replay2d.h"
#include <sstream>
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
    std::cout<<"TRACE "<<std::hex<<hash<<std::dec<<"\nPASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
