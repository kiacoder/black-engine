#include "scene_sprites2d.h"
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
    std::cout<<"PASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
