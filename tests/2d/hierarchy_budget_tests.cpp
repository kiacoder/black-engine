#include "scene_sprites2d.h"
#include <bit>
#include <iostream>
#include <limits>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg){++checks;if(!ok)throw std::runtime_error(msg);}
template<class E,class F>static void rejects(F f,const char* msg){
    bool bad=false;try{f();}catch(const E&){bad=true;}check(bad,msg);
}
int main() try {
    Scene2D scene;
    const auto root=scene.create(Affine2::trs({1,0},0));
    const auto mid=scene.create(Affine2::trs({2,0},0));
    const auto leaf=scene.create(Affine2::trs({3,0},0));
    scene.set_parent(mid,root);scene.set_parent(leaf,mid);
    std::size_t remaining=3;
    const auto world=scene.world_bounded(leaf,remaining);
    check(world.tx==6&&remaining==0,"exact traversal budget");
    check(scene.world(leaf).tx==world.tx,"legacy world parity");
    remaining=2;
    rejects<std::length_error>([&]{scene.world_bounded(leaf,remaining);},"short traversal");
    check(remaining==2,"failed traversal leaves budget unchanged");
    remaining=0;
    rejects<std::length_error>([&]{scene.world_bounded(root,remaining);},"root costs one");
    Scene2D foreign;const auto other=foreign.create();
    remaining=3;
    rejects<std::invalid_argument>([&]{scene.world_bounded(other,remaining);},"foreign entity");
    check(remaining==3,"foreign rejection preserves budget");
    const auto bad=scene.create(Affine2::trs({std::numeric_limits<float>::max(),0},0));
    const auto bad_child=scene.create(Affine2::trs({std::numeric_limits<float>::max(),0},0));
    scene.set_parent(bad_child,bad);
    rejects<std::overflow_error>([&]{scene.world_bounded(bad_child,remaining);},"overflow rejected");
    check(remaining==3,"overflow preserves budget");
    SceneSprites2D sprites(scene);SpriteComponent2D comp;
    comp.sprite.size={2,2};sprites.set(mid,comp);sprites.set(leaf,comp);
    comp.enabled=false;sprites.set(bad_child,comp);
    const auto stale=scene.create();sprites.set(stale,comp);scene.destroy(stale);
    Camera2D camera{{4,0},{16,16},1,0};
    const auto result=sprites.collect(camera,16384,{4,2,5});
    check(result.visible==2&&result.transform_visits==5,"aggregate visits include shared ancestors");
    check(result.disabled==1&&result.stale==1,"disabled and stale cost no transforms");
    rejects<std::length_error>([&]{sprites.collect(camera,16384,{4,2,4});},"late traversal rejection");
    check(sprites.collect(camera).visible==2,"collection failure leaves store intact");
    Camera2D far{{200,200},{16,16},1,0};
    const auto culled=sprites.collect(far,16384,{4,0,5});
    check(culled.culled==2&&culled.transform_visits==5,"culled transforms count");
    rejects<std::length_error>([&]{sprites.collect(far,16384,{4,0,4});},"culled work bounded");
    scene.destroy(mid);
    const auto detached=sprites.collect(camera,16384,{4,1,1});
    check(detached.visible==1&&detached.transform_visits==1&&detached.stale==2,"detached root visit");
    SceneSprites2D empty(scene);
    check(empty.collect(camera,16384,{0,0,0}).transform_visits==0,"empty zero budget");
    // Cache preserves multiplication order, the same logical budget, and all
    // mutation invalidation, even across multiple scenes and reused indices.
    Scene2D cached_scene;
    const auto a=cached_scene.create(Affine2::trs({17.2f,-.3f},.31f,{1.2f,.75f}));
    const auto b=cached_scene.create(Affine2::trs({-.8f,3.1f},-.43f,{.6f,1.4f}));
    const auto c=cached_scene.create(Affine2::trs({.07f,8.9f},.72f,{1.7f,.8f}));
    cached_scene.set_parent(b,a);cached_scene.set_parent(c,b);
    const auto exact_affine=[](Affine2 x,Affine2 y) {
        const auto bits=[](float v){return std::bit_cast<std::uint32_t>(v);};
        return bits(x.a)==bits(y.a)&&bits(x.b)==bits(y.b)&&bits(x.c)==bits(y.c)&&
               bits(x.d)==bits(y.d)&&bits(x.tx)==bits(y.tx)&&bits(x.ty)==bits(y.ty);
    };
    SceneWorldCache2D cache(2);
    bool hit=false;
    remaining=3;
    const auto cold=cached_scene.world_bounded_cached(c,remaining,cache,&hit);
    check(!hit&&remaining==0&&cache.size()==1&&exact_affine(cold,cached_scene.world(c)),
          "cold cache exact leaf-to-root product");
    remaining=3;
    check(exact_affine(cached_scene.world_bounded_cached(c,remaining,cache,&hit),cold)&&hit&&remaining==0,
          "warm cache preserves bits and logical charge");
    remaining=2;
    rejects<std::length_error>([&]{cached_scene.world_bounded_cached(c,remaining,cache,&hit);},"warm budget rejection");
    check(!hit&&remaining==2,"warm budget failure preserves caller budget");
    cached_scene.set_local(a,Affine2::trs({-9,2},.9f));
    remaining=3;
    check(exact_affine(cached_scene.world_bounded_cached(c,remaining,cache,&hit),cached_scene.world(c))&&
          !hit&&remaining==0,"ancestor edit invalidates cache");
    cached_scene.set_parent(c,a);
    remaining=2;
    check(exact_affine(cached_scene.world_bounded_cached(c,remaining,cache,&hit),cached_scene.world(c))&&
          !hit&&remaining==0,"reparent invalidates cache");
    cached_scene.destroy(a);
    remaining=1;
    check(exact_affine(cached_scene.world_bounded_cached(c,remaining,cache,&hit),cached_scene.local(c))&&
          !hit&&remaining==0,"parent destroy invalidates detached child");
    const auto reused=cached_scene.create(Affine2::trs({12,4},.3f));
    check(reused.index==a.index&&reused.generation!=a.generation,"reused fixture");
    remaining=1;
    rejects<std::invalid_argument>([&]{cached_scene.world_bounded_cached(a,remaining,cache);},"stale cached identity rejected");
    check(remaining==1,"stale cache query preserves budget");
    check(exact_affine(cached_scene.world_bounded_cached(c,remaining,cache,&hit),cached_scene.local(c))&&
          !hit&&remaining==0,"slot reuse invalidates earlier cached transforms");
    remaining=1;
    check(exact_affine(cached_scene.world_bounded_cached(reused,remaining,cache,&hit),cached_scene.local(reused))&&
          !hit&&remaining==0,"new generation uses its own transform");
    remaining=1;
    cached_scene.world_bounded_cached(c,remaining,cache);
    remaining=1;
    cached_scene.world_bounded_cached(b,remaining,cache);
    check(cache.size()==2,"cache entry cap respected");
    remaining=1;
    check(exact_affine(cached_scene.world_bounded_cached(b,remaining,cache,&hit),cached_scene.world(b))&&
          !hit&&remaining==0,"uncached overflow entries compute normally");
    remaining=1;
    check(exact_affine(foreign.world_bounded_cached(other,remaining,cache,&hit),foreign.world(other))&&
          !hit&&remaining==0&&cache.size()==1,"foreign scene invalidates cache");
    SceneWorldCache2D disabled_cache(0);
    remaining=1;
    foreign.world_bounded_cached(other,remaining,disabled_cache,&hit);
    check(!hit&&disabled_cache.size()==0&&remaining==0,"zero cache cap preserves behavior");
    std::cout<<"PASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
