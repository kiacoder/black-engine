#include "scene_sprites2d.h"
#include "atlas2d.h"
#include "image_export2d.h"
#include <fstream>
#include <iostream>
using namespace black::two_d;
int main(int argc,char** argv) try {
    if(argc!=2) { std::cerr<<"Usage: black_2d_demo output.ppm\n"; return 2; }
    TextureStore2D textures;
    textures.set(1,Texture2D(2,2,{0xffe6c94au,0xffa66a1eu,0xffa66a1eu,0xffe6c94au}));
    Scene2D scene; SceneSprites2D sprites(scene);
    Camera2D camera{{0,0},{320,180},1,0};
    SpriteComponent2D floor;
    floor.sprite.size={290,150}; floor.sprite.rgba=0xff30271eu;
    floor.material.blend=Blend2D::opaque;
    sprites.set(scene.create(),floor);
    for(int y=0;y<4;++y) for(int x=0;x<7;++x) {
        SpriteComponent2D tile;
        tile.layer=1; tile.sprite.size={36,28};
        tile.material={1,Blend2D::opaque,Filter2D::nearest};
        sprites.set(scene.create(Affine2::trs({float(x*40-120),float(y*32-48)},0)),tile);
    }
    SpriteComponent2D player;
    player.layer=2; player.sprite.size={48,48}; player.sprite.rgba=0xd0e854ffu;
    sprites.set(scene.create(Affine2::trs({10,-4},0.35f)),player);
    ReferenceImage2D image(320,180,0xff161016u);
    const auto collected=sprites.collect(camera);
    render_reference_2d(image,collected.prepared,&textures);
    std::ofstream out(argv[1],std::ios::binary);
    write_ppm_2d(out,image);
    std::cout<<"Rendered "<<collected.visible<<" sprites to 320x180 PPM\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
