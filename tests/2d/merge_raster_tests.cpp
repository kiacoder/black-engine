// Agent C (dot), independent BC-003\merge_raster_acceptance.cpp fixture; promoted unchanged except this provenance note.
#include "draw_merge2d.h"
#include "reference_raster2d.h"
#include <array>
#include <iostream>
#include <stdexcept>

using namespace black::two_d;

template<class Exception,class F> bool throws(F f){
    try{f();}catch(const Exception&){return true;}return false;
}
int main() try {
    unsigned checks=0;
    const auto check=[&](bool ok,const char* why){
        if(!ok) throw std::runtime_error(why);
        ++checks;
    };
    Sprite2D s;
    s.size={8,8}; s.pivot={0,0}; s.rgba=0xff112233u;
    const Material2D opaque{0,Blend2D::opaque,Filter2D::nearest};
    RenderQueue2D a,b;
    a.submit(s,opaque,1,1);
    s.rgba=0xffaabbccu;
    b.submit(s,opaque,1,1);
    const std::array sources{a.prepare(),b.prepare()};
    check(throws<std::length_error>([&]{(void)merge_draws_2d(sources,1,{2,1});}),
          "aggregate merge cap did not reject");
    const auto merged=merge_draws_2d(sources,1,{2,2});
    check(merged.draws.size()==2 && merged.batches.size()==2,"two separate batches expected");
    ReferenceImage2D image(8,8,0xffdeadbeu);
    const auto untouched=image.pixels();
    check(throws<std::length_error>([&]{render_reference_2d(image,merged,nullptr,{2,255});})
          && image.pixels()==untouched,"late raster cap partially painted");
    check(throws<std::length_error>([&]{render_reference_2d(image,merged,nullptr,{1,256});})
          && image.pixels()==untouched,"draw cap partially painted");
    auto malformed=sources;
    malformed[1].draws[0].vertices[3].rgba=0xff000001u;
    // The pinned merge checks finite/source state; the raster adds the
    // uniform-vertex-color contract. Accept rejection at either stage.
    check(throws<std::invalid_argument>([&]{
            const auto joined=merge_draws_2d(malformed,1,{2,2});
            render_reference_2d(image,joined,nullptr,{2,256});
          }) && image.pixels()==untouched,"late malformed source partially painted");
    render_reference_2d(image,merged,nullptr,{2,256});
    check(image.pixel(0,0)==s.rgba && image.pixel(7,7)==s.rgba,"exact budget/painter order");
    check(sources[0].draws[0].vertices[0].rgba==0xff112233u &&
          sources[1].draws[0].vertices[0].rgba==s.rgba,"source changed");
    std::cout << checks << "/7 combined merge/raster checks PASS\n";
    return 0;
} catch(const std::exception& e){std::cerr << e.what() << '\n';return 1;}
