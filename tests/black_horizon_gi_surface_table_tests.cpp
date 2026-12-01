#include "black_horizon_gi_surface_table.h"
#include <iostream>
#include <vector>
using namespace black::horizon;
int main(){
    auto b=[](float f){return std::bit_cast<std::uint32_t>(f);};
    std::vector<std::uint32_t> t={1,1,2,2,2,b(32.76f),b(1),b(-5),b(9),b(5),b(.045f),13,0};
    for(unsigned i=0;i<4;++i)t.insert(t.end(),{b(.1f),b(.2f),b(.3f),260});
    unsigned errors=0;auto check=[&](bool ok){if(!ok)++errors;};
    check(ValidateGiSurfaceTableV1(t,1));
    check(!ValidateGiSurfaceTableV1(t,2));
    for(auto [index,value]:std::array<std::pair<unsigned,unsigned>,12>{{{0,17},{1,0},{2,6},{3,0},{4,513},{5,0x7fc00000u},{6,b(10)},{10,b(.2f)},{11,14},{12,1},{13,b(-1)},{16,0}}}){
        auto x=t;x[index]=value;check(!ValidateGiSurfaceTableV1(x,1));
    }
    auto x=t;x.pop_back();check(!ValidateGiSurfaceTableV1(x,1));
    x=t;x.push_back(0);check(!ValidateGiSurfaceTableV1(x,1));
    x=t;x[16]=269;check(!ValidateGiSurfaceTableV1(x,1));
    x=t;x[13]=0x7f800000u;check(!ValidateGiSurfaceTableV1(x,1));
    x=t;x[0]=2;x.insert(x.begin()+13,t.begin()+1,t.begin()+13);
    x[11]=25;x[23]=41;x.insert(x.end(),t.begin()+13,t.end());
    check(!ValidateGiSurfaceTableV1(x,1));
    x[14]=3;check(ValidateGiSurfaceTableV1(x,1));
    std::cout<<"GI surface table tests errors="<<errors<<"\n";return errors?1:0;
}
