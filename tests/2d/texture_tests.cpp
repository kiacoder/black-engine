#include "atlas2d.h"
#include "image_export2d.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg) {
    ++checks; if (!ok) throw std::runtime_error(msg);
}
template<class F> static void rejects(F f,const char* msg) {
    bool rejected=false; try { f(); } catch(const std::invalid_argument&) { rejected=true; }
    check(rejected,msg);
}
int main() try {
    constexpr std::uint32_t red=0xff0000ffu,green=0xff00ff00u,blue=0xffff0000u,white=0xffffffffu;
    Texture2D texture(2,2,{red,green,blue,white});
    check(texture.width()==2&&texture.height()==2,"dimensions");
    check(sample_texture_2d(texture,{0,0},Filter2D::nearest)==red,"nearest origin");
    check(sample_texture_2d(texture,{1,0},Filter2D::nearest)==green,"nearest right");
    check(sample_texture_2d(texture,{0,1},Filter2D::nearest)==blue,"nearest bottom");
    check(sample_texture_2d(texture,{2,2},Filter2D::nearest)==white,"nearest clamp");
    check(sample_texture_2d(texture,{0.5f,0.5f},Filter2D::linear)==0xff808080u,"bilinear center");
    check(sample_texture_2d(texture,{-2,-2},Filter2D::linear)==red,"linear clamp");
    check(sample_texture_2d(texture,{0.25f,0.25f},Filter2D::linear)==red,"texel center");
    check(tint_pixel_2d(white,0x80808080u)==0x80808080u,"white tint");
    check(tint_pixel_2d(red,0xff808080u)==0xff000080u,"red tint");
    rejects([]{Texture2D bad(0,1,{});},"zero texture");
    rejects([]{Texture2D bad(2,2,{0});},"pixel count");
    rejects([&]{sample_texture_2d(texture,{0,std::numeric_limits<float>::infinity()},Filter2D::linear);},"nonfinite UV");
    TextureStore2D store;
    rejects([&]{store.set(0,texture);},"reserved handle");
    store.set(1,texture);
    check(store.find(1)!=nullptr&&!store.find(2),"lookup");
    store.set(2,Texture2D(1,1,{green}));
    store.set(2,Texture2D(1,1,{blue}));
    check(store.find(2)->pixel(0,0)==blue,"replace texture");
    check(store.erase(2)&&!store.erase(2),"erase");
    RenderQueue2D queue;
    Sprite2D s;
    s.pivot={0,0}; s.size={4,4};
    queue.submit(s,{1,Blend2D::opaque,Filter2D::nearest});
    ReferenceImage2D image(4,4);
    render_reference_2d(image,queue.prepare(),&store);
    check(image.pixel(0,0)==red&&image.pixel(3,0)==green,"textured top");
    check(image.pixel(0,3)==blue&&image.pixel(3,3)==white,"textured bottom");
    queue.clear(); s.transform=Affine2::trs({4,0},0,{-1,1});
    queue.submit(s,{1,Blend2D::opaque,Filter2D::nearest});
    render_reference_2d(image,queue.prepare(),&store);
    check(image.pixel(0,0)==green&&image.pixel(3,0)==red,"mirrored UV");
    queue.clear(); s.transform={};
    s=with_atlas_region(s,{1,0,1,1},2,2,true);
    queue.submit(s,{1,Blend2D::opaque,Filter2D::linear});
    render_reference_2d(image,queue.prepare(),&store);
    for(auto p:image.pixels()) check(p==green,"atlas texel clamp via inset");
    queue.submit(s,{99});
    ReferenceImage2D unchanged(4,4,blue);
    rejects([&]{render_reference_2d(unchanged,queue.prepare(),&store);},"missing texture");
    check(unchanged.pixel(0,0)==blue,"prevalidation");
    std::ostringstream stream;
    write_ppm_2d(stream,image);
    const auto data=stream.str();
    check(data.size()==11+48&&data.starts_with("P6\n4 4\n255\n"),"PPM header and size");
    check(data[11]==0&&static_cast<unsigned char>(data[12])==255&&data[13]==0,"PPM RGB order");
    std::cout<<"PASS: "<<checks<<" checks\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n'; return 1;
}
