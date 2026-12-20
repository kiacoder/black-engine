#include "animation_player2d.h"
#include "scene_sprites2d.h"
#include "image_export2d.h"
#include <iostream>
#include <sstream>
#include <type_traits>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg){++checks;if(!ok)throw std::runtime_error(msg);}
template<class E=std::invalid_argument,class F>static void rejects(F f,const char* msg){
    bool bad=false;try{f();}catch(const E&){bad=true;}check(bad,msg);
}
int main() try {
    const float tiny=std::numeric_limits<float>::denorm_min();
    const float huge=std::numeric_limits<float>::max();
    check(!Affine2::trs({},0,{tiny,1}).inverse(),"inverse overflow rejected");
    check(!Affine2::trs({huge,0},0,{0.5f,1}).inverse(),"inverse translation overflow rejected");
    const auto inv=Affine2::trs({},0,{huge,huge}).inverse();
    check(inv&&inv->a>0&&inv->d>0,"large finite invertible scale");
    Texture2D texture(1,1,{0xff112233u});
    Texture2D moved(std::move(texture));
    check(!texture.valid()&&texture.width()==0&&texture.height()==0,"moved texture empty");
    check(moved.valid()&&moved.pixel(0,0)==0xff112233u,"moved texture pixel");
    rejects<std::out_of_range>([&]{texture.pixel(0,0);},"empty texture access");
    rejects([&]{sample_texture_2d(texture,{},Filter2D::nearest);},"empty texture sample");
    TextureStore2D store;
    rejects([&]{store.set(1,texture);},"empty texture registration");
    texture=moved;
    check(texture.valid()&&texture.pixel(0,0)==moved.pixel(0,0),"texture copy assignment");
    texture=std::move(moved);
    check(texture.valid()&&!moved.valid(),"texture move assignment");
    auto* ts=&texture;texture=std::move(*ts);
    check(texture.valid(),"texture self move");
    ReferenceImage2D image(2,2,0xff123456u);
    ReferenceImage2D frame(std::move(image));
    check(!image.valid()&&image.pixels().empty(),"moved image empty");
    check(frame.valid()&&frame.pixel(1,1)==0xff123456u,"moved image pixel");
    rejects<std::out_of_range>([&]{image.pixel(0,0);},"empty image access");
    rejects([&]{render_reference_2d(image,Prepared2D{});},"empty render target");
    std::ostringstream stream;
    rejects([&]{write_ppm_2d(stream,image);},"empty image export");
    check(stream.str().empty(),"rejected export leaves stream empty");
    image=frame;check(image.valid()&&image.pixels()==frame.pixels(),"image copy assignment");
    image=std::move(frame);check(image.valid()&&!frame.valid(),"image move assignment");
    Animation2D animation({{{0,0,1,1},0.25},{{1,0,1,1},0.5}});
    Animation2D timeline(std::move(animation));
    check(!animation.valid()&&animation.duration()==0,"moved timeline empty");
    check(timeline.valid()&&timeline.duration()==0.75,"timeline move");
    rejects([&]{animation.frame_index(0);},"empty timeline query");
    rejects([&]{timeline.frame_index(0,static_cast<Playback2D>(99));},"invalid playback enum");
    rejects([&]{AnimationPlayer2D bad(timeline,static_cast<Playback2D>(99));},"invalid player mode");
    rejects([&]{AnimationPlayer2D bad(animation);},"empty player source");
    animation=timeline;
    check(animation.valid()&&animation.frame_index(0.25)==1,"timeline copy assignment");
    AnimationPlayer2D player(timeline);
    player.advance(0.3);
    AnimationPlayer2D next(std::move(player));
    check(!player.valid()&&!player.playing()&&player.finished(),"moved player inactive");
    check(next.valid()&&next.frame_index()==1,"moved player progress");
    player.restart();player.play();check(!player.playing(),"empty player cannot restart");
    rejects([&]{player.seek(0);},"empty player seek");
    rejects([&]{player.advance(0);},"empty player advance");
    player=next;check(player.valid()&&player.frame_index()==1,"player copy assignment");
    static_assert(!std::is_copy_constructible_v<Scene2D>);
    static_assert(!std::is_move_constructible_v<Scene2D>);
    Scene2D a,b;
    auto first=a.create(),second=b.create();
    check(first.index==second.index&&first.generation==second.generation&&first!=second,"unique scene identity");
    check(!a.alive(second)&&!b.alive(first),"cross scene handles rejected");
    rejects([&]{a.set_parent(first,second);},"foreign parent");
    rejects([&]{a.destroy(second);},"foreign destroy");
    check(a.size()==1&&b.size()==1&&a.alive(first)&&b.alive(second),"foreign rejection preserves state");
    SceneSprites2D sprites(a);
    rejects([&]{sprites.set(second,{});},"foreign sprite");
    Entity2D old;
    {Scene2D temporary;old=temporary.create();}
    Scene2D later;later.create();check(!later.alive(old),"destroyed scene identity not reused");
    std::cout<<"PASS: "<<checks<<" checks\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
