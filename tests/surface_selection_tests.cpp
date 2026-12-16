#include "platform/surface_selection.h"
#include <cstdio>
using namespace black::platform;
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::fprintf(stderr,"failed at %d\n",__LINE__); return 1; } } while(false)
int main(){
    constexpr auto unknown=std::numeric_limits<uint32_t>::max();
    auto e=ChooseExtent({320,240},{640,480},{1,1},{1920,1080});
    CHECK(e.width==640 && e.height==480);
    e=ChooseExtent({320,240},{0,480},{1,1},{1920,1080});
    CHECK(e.width==0 && e.height==0);
    e=ChooseExtent({320,240},{640,0},{1,1},{1920,1080});
    CHECK(e.width==0 && e.height==0);
    e=ChooseExtent({320,240},{unknown,unknown},{1,1},{1920,1080});
    CHECK(e.width==320 && e.height==240);
    e=ChooseExtent({0,9000},{unknown,unknown},{16,16},{1920,1080});
    CHECK(e.width==16 && e.height==1080);
    e=ChooseExtent({1,1},{unknown,unknown},{9,9},{1,1});
    CHECK(e.width==0 && e.height==0);
    CHECK(ChooseImageCount(2,0)==3);
    CHECK(ChooseImageCount(2,2)==2);
    CHECK(ChooseImageCount(2,3)==3);
    CHECK(ChooseImageCount(3,2)==0);
    CHECK(ChooseImageCount(0,0)==0);
    CHECK(ChooseImageCount(unknown,0)==unknown);
    CHECK(ContainsFlags(7,3));
    CHECK(!ContainsFlags(1,3));
    CHECK(ContainsFlags(0,0));
    CHECK(SmokeUnorm8(SmokeClearRed)==20);
    CHECK(SmokeUnorm8(SmokeClearGreen)==61);
    CHECK(SmokeUnorm8(SmokeClearBlue)==115);
    CHECK(SmokeUnorm8(0.0f)==0);
    CHECK(SmokeUnorm8(1.0f)==255);
    CHECK(MatchesSmokeClearRGBA(20,61,115,255));
    CHECK(MatchesSmokeClearRGBA(18,59,113,255));
    CHECK(!MatchesSmokeClearRGBA(0,61,115,255));
    CHECK(!MatchesSmokeClearRGBA(20,61,115,254));
    CHECK(!MatchesSmokeClearRGBA(115,61,20,255));
    return 0;
}
