#include "engine/2d/animation_player2d.h"
#include <type_traits>
#include <utility>

using namespace black::two_d;
static_assert(std::is_same_v<decltype(std::declval<const Animation2D&>().frame(0)),
                             const AnimationFrame2D&>);
static_assert(std::is_same_v<decltype(std::declval<const AnimationPlayer2D&>().frame()),
                             const AnimationFrame2D&>);
static_assert(std::is_same_v<decltype(std::declval<Animation2D&&>().frame(0)),
                             AnimationFrame2D>, "temporary animation must return a value");
static_assert(std::is_same_v<decltype(std::declval<const Animation2D&&>().frame(0)),
                             AnimationFrame2D>, "const temporary animation must return a value");
static_assert(std::is_same_v<decltype(std::declval<AnimationPlayer2D&&>().frame()),
                             AnimationFrame2D>, "temporary player must return a value");
static_assert(std::is_same_v<decltype(std::declval<const AnimationPlayer2D&&>().frame()),
                             AnimationFrame2D>, "const temporary player must return a value");

int main() {
    const auto& from_animation = Animation2D({{{3,4,5,6},0.25}}).frame(0);
    const auto& from_player = AnimationPlayer2D(
        Animation2D({{{7,8,9,10},0.5}})).frame();
    const Animation2D named({{{1,2,3,4},0.75}});
    if (&named.frame(0) != &named.frame(0)) return 1;
    return from_animation.region.x == 3 && from_animation.region.height == 6 &&
           from_animation.duration_seconds == 0.25 && from_player.region.x == 7 &&
           from_player.region.height == 10 && from_player.duration_seconds == 0.5 ? 0 : 1;
}
