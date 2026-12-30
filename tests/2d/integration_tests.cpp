#include "scene_sprites2d.h"
#include "reference_raster2d.h"
#include <iostream>
#include <random>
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
// Independently retain the original checked pixel loop and repeated edge
// arithmetic to compare the optimized, validated raster entry point.
static void old_triangle(ReferenceImage2D& image,Vec2 a,Vec2 b,Vec2 c,std::uint32_t rgba,
                         Blend2D blend,OptionalClip2D clip,const Texture2D* texture,
                         Filter2D filter,Vec2 ua,Vec2 ub,Vec2 uc) {
    const auto area=edge_2d(a,b,c.x,c.y);
    if(area==0) return;
    if(area<0) {std::swap(b,c);std::swap(ub,uc);}
    const auto box=detail::raster_bounds_2d(image,a,b,c,clip);
    const auto inside=[](double e,bool inclusive){return e>0||(e==0&&inclusive);};
    for(auto y=box.top;y<box.bottom;++y)for(auto x=box.left;x<box.right;++x) {
        const double px=double(x)+.5,py=double(y)+.5;
        if(inside(edge_2d(a,b,px,py),top_left_2d(a,b))&&
           inside(edge_2d(b,c,px,py),top_left_2d(b,c))&&inside(edge_2d(c,a,px,py),top_left_2d(c,a))) {
            auto src=rgba;
            if(texture) {
                const double inv=1.0/std::abs(area);
                const double wa=edge_2d(b,c,px,py)*inv,wb=edge_2d(c,a,px,py)*inv,wc=edge_2d(a,b,px,py)*inv;
                const Vec2 uv{float(std::clamp(wa*ua.x+wb*ub.x+wc*uc.x,0.0,1.0)),
                              float(std::clamp(wa*ua.y+wb*ub.y+wc*uc.y,0.0,1.0))};
                src=tint_pixel_2d(sample_texture_2d(*texture,uv,filter),rgba);
            }
            auto& dst=image.pixel(x,y);
            dst=blend_pixel_2d(src,dst,blend);
        }
    }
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
    // Accumulating randomized overdraw tests both windings, clipping, all
    // blend/filter combinations, edge ties and texture interpolation.
    std::mt19937 rng(61230);
    const auto random_coord=[&] {return float(int(rng()%321)-96)/8.0f;};
    const auto random_uv=[&] {return float(int(rng()%65)-16)/32.0f;};
    std::vector<std::uint32_t> texels(21);
    for(auto& texel:texels) texel=static_cast<std::uint32_t>(rng());
    const Texture2D non_square(7,3,std::move(texels));
    ReferenceImage2D baseline(32,24,0x80402010u),optimized(32,24,0x80402010u);
    for(int i=0;i<512;++i){
        const Vec2 a{random_coord(),random_coord()},b{random_coord(),random_coord()};
        const Vec2 third=i%17==0?b:Vec2{random_coord(),random_coord()};
        const auto color=static_cast<std::uint32_t>(rng());
        const auto mode=static_cast<Blend2D>(i%3);
        const auto filter=i%2?Filter2D::linear:Filter2D::nearest;
        const Texture2D* tex=i%4?&non_square:nullptr;
        const Vec2 ua{random_uv(),random_uv()},ub{random_uv(),random_uv()},uc{random_uv(),random_uv()};
        // Keep each optional construction on its own control-flow path so
        // older GCC can prove that engaged clip coordinates are initialized.
        const auto render_pair=[&](OptionalClip2D clip){
            old_triangle(baseline,a,b,third,color,mode,clip,tex,filter,ua,ub,uc);
            raster_triangle_2d(optimized,a,b,third,color,mode,clip,tex,filter,ua,ub,uc);
        };
        if(i%5==0) render_pair(ClipRect2D{-4,1,19,17});
        else if(i%5==1) render_pair(ClipRect2D{7,6,7,16});
        else render_pair(std::nullopt);
        check(optimized.pixels()==baseline.pixels(),"randomized exact checked-raster parity");
    }
    const auto before=optimized.pixels();
    rejects([&]{raster_triangle_2d(optimized,{0,0},{3,0},{0,3},0,
                                   static_cast<Blend2D>(99));},"invalid direct triangle mode rejected");
    check(optimized.pixels()==before,"invalid direct triangle leaves pixels intact");
    std::cout<<"PASS: "<<checks<<" checks\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n'; return 1;
}
