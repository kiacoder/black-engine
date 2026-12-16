#include "scene_sprites2d.h"
#include "reference_raster2d.h"
#include <iostream>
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
    constexpr std::uint32_t red=0xff0000ffu,blue=0xffff0000u,green=0xff00ff00u;
    Scene2D scene;
    SceneSprites2D sprites(scene);
    Camera2D camera{{0,0},{16,16},1,0};
    auto parent=scene.create(Affine2::trs({-4,-4},0));
    auto child=scene.create(Affine2::trs({2,2},0));
    scene.set_parent(child,parent);
    SpriteComponent2D c;
    c.sprite.size={4,4}; c.sprite.rgba=red;
    c.material.blend=Blend2D::opaque;
    sprites.set(child,c);
    auto top=scene.create(Affine2::trs({-2,-2},0));
    c.sprite.size={2,2}; c.sprite.rgba=blue; c.layer=1;
    sprites.set(top,c);
    auto outside=scene.create(Affine2::trs({100,100},0));
    sprites.set(outside,c);
    auto disabled=scene.create(); c.enabled=false; sprites.set(disabled,c);
    auto stale=scene.create(); sprites.set(stale,c); scene.destroy(stale);
    auto replacement=scene.create();
    check(replacement.index==stale.index&&!scene.alive(stale),"reuse stale entity");
    auto result=sprites.collect(camera);
    check(result.visible==2&&result.culled==1&&result.disabled==1&&result.stale==1,"collection counters");
    check(result.prepared.draws[0].vertices[0].position.x==4,"world to screen x");
    check(result.prepared.draws[0].vertices[0].position.y==4,"world to screen y");
    check(result.prepared.draws[1].layer==1,"painter order");
    ReferenceImage2D image(16,16);
    render_reference_2d(image,result.prepared);
    check(image.pixel(4,4)==red&&image.pixel(7,7)==red,"outer sprite");
    check(image.pixel(5,5)==blue&&image.pixel(6,6)==blue,"foreground sprite");
    check(image.pixel(3,4)==0&&image.pixel(8,7)==0,"outside pixels");
    check(sprites.prune_stale()==1&&sprites.collect(camera).stale==0,"prune stale");
    rejects([&]{sprites.set(stale,c);},"reject stale set");
    check(sprites.erase(top)&&!sprites.erase(top),"erase");
    c.enabled=true; c.layer=2; c.clip=ClipRect2D{7,7,9,9};
    c.sprite.size={8,8}; c.sprite.rgba=green;
    sprites.set(replacement,c);
    result=sprites.collect(camera);
    ReferenceImage2D clipped(16,16);
    render_reference_2d(clipped,result.prepared);
    check(clipped.pixel(7,7)==green&&clipped.pixel(8,8)==green,"clip inside");
    check(clipped.pixel(9,8)==0&&clipped.pixel(8,9)==0,"half open clip");
    check(clipped.pixel(6,6)==red,"clip preserves lower draw");
    RenderQueue2D q;
    Sprite2D s; s.size={4,4}; s.pivot={0,0}; s.rgba=0x800000ffu;
    q.submit(s);
    ReferenceImage2D alpha(4,4);
    render_reference_2d(alpha,q.prepare());
    for (auto pixel:alpha.pixels()) check(pixel==s.rgba,"single blend along diagonal");
    check(blend_pixel_2d(s.rgba,blue,Blend2D::alpha)==0xff7f0080u,"source over");
    check(blend_pixel_2d(0x0000ff00u,red,Blend2D::alpha)==red,"transparent source");
    check(blend_pixel_2d(0x800000ffu,0xff0000c8u,Blend2D::additive)==red,"additive saturation");
    q.clear(); q.submit(s,{0,Blend2D::opaque});
    s.transform=Affine2::trs({4,0},0,{-1,1});
    q.submit(s,{0,Blend2D::opaque});
    ReferenceImage2D flipped(4,4);
    render_reference_2d(flipped,q.prepare());
    for (auto pixel:flipped.pixels()) check(pixel==s.rgba,"mirrored triangle winding");
    q.submit(s,{42});
    auto invalid=q.prepare();
    ReferenceImage2D untouched(4,4,green);
    rejects([&]{render_reference_2d(untouched,invalid);},"textured command unsupported");
    check(untouched.pixel(0,0)==green,"validation before drawing");
    invalid.batches.clear();
    rejects([&]{render_reference_2d(untouched,invalid);},"missing batches");
    rejects([]{ReferenceImage2D bad(0,1);},"invalid extent");
    std::cout<<"PASS: "<<checks<<" checks\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n'; return 1;
}
