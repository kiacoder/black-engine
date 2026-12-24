#include "engine/2d/scene_sprites2d.h"
#include <type_traits>

using black::two_d::Scene2D;
using black::two_d::SceneSprites2D;

static_assert(std::is_constructible_v<SceneSprites2D, Scene2D&>);
static_assert(std::is_constructible_v<SceneSprites2D, const Scene2D&>);
static_assert(!std::is_constructible_v<SceneSprites2D, Scene2D&&>,
              "Sprite store must not bind to a temporary scene");
static_assert(!std::is_constructible_v<SceneSprites2D, const Scene2D&&>,
              "Sprite store must not bind to a const temporary scene");

int main() {
    const Scene2D scene;
    const SceneSprites2D sprites(scene);
    const auto collected = sprites.collect({});
    return collected.prepared.draws.empty() ? 0 : 1;
}
