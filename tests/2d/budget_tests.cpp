#include "reference_raster2d.h"
#include <iostream>

using namespace black::two_d;

template<class Exception>
bool rejected_unchanged(const Prepared2D& p,ReferenceRenderBudget2D budget) {
    ReferenceImage2D image(8,8,0xdeadbeefu);
    const auto original=image.pixels();
    try { render_reference_2d(image,p,nullptr,budget); }
    catch (const Exception&) { return image.pixels()==original; }
    return false;
}

int main() {
    unsigned checks=0;
    const auto check=[&](bool ok,const char* label) {
        if (!ok) { std::cerr<<label<<'\n'; return false; }
        ++checks;
        return true;
    };
    Sprite2D sprite;
    sprite.size={8,8};
    sprite.pivot={0,0};
    sprite.rgba=0xff12a4e0u;
    RenderQueue2D queue;
    queue.submit(sprite);
    const auto one=queue.prepare();
    ReferenceImage2D expected(8,8),exact(8,8);
    render_reference_2d(expected,one);
    render_reference_2d(exact,one,nullptr,{1,128});
    if (!check(exact.pixels()==expected.pixels() && exact.pixel(7,7)==sprite.rgba,
               "exact budget must match defaults and cover the full image")) return 1;
    if (!check(rejected_unchanged<std::length_error>(one,{1,127}),
               "one candidate pixel short must reject without writes")) return 1;
    if (!check(rejected_unchanged<std::length_error>(one,{0,128}),
               "draw limit must reject without writes")) return 1;

    queue.submit(sprite,{0,Blend2D::additive,Filter2D::nearest});
    const auto two=queue.prepare();
    if (!check(two.batches.size()==2 && rejected_unchanged<std::length_error>(two,{2,255}),
               "later batch must not partially paint earlier batch")) return 1;

    queue.clear();
    queue.submit(sprite,{},0,0,ClipRect2D{2,3,4,5});
    ReferenceImage2D clipped(8,8);
    const auto clip=queue.prepare();
    render_reference_2d(clipped,clip,nullptr,{1,8});
    if (!check(clipped.pixel(2,3)==sprite.rgba && clipped.pixel(4,3)==0,
               "clipped area must use the same bounds as rasterization")) return 1;
    if (!check(rejected_unchanged<std::length_error>(clip,{1,7}),
               "clipped budget must be exact")) return 1;

    queue.clear();
    sprite.transform.tx=-1000;
    queue.submit(sprite);
    const auto offscreen=queue.prepare();
    ReferenceImage2D zero(8,8,7);
    const auto untouched=zero.pixels();
    render_reference_2d(zero,offscreen,nullptr,{1,0});
    if (!check(zero.pixels()==untouched,"offscreen draw needs no pixel tests")) return 1;
    auto degenerate=one;
    for (auto& vertex:degenerate.draws[0].vertices) vertex.position={1,1};
    render_reference_2d(zero,degenerate,nullptr,{1,0});
    if (!check(zero.pixels()==untouched,"degenerate draw needs no pixel tests")) return 1;

    auto malformed=two;
    malformed.draws[1].vertices[3].rgba=0;
    if (!check(rejected_unchanged<std::invalid_argument>(malformed,{2,256}),
               "malformed late draw must make no pixel changes")) return 1;
    render_reference_2d(zero,{},nullptr,{0,0});
    if (!check(zero.pixels()==untouched,"zero-budget empty list must succeed")) return 1;
    std::cout<<checks<<" reference budget checks passed\n";
}
