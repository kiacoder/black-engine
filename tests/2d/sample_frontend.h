#pragma once
#include "replay2d.h"
#include <algorithm>
#include <cstdint>
#include <vector>
namespace black::two_d::sample {
struct Viewport { int x=0,y=0,width=0,height=0; };
inline Viewport fit_viewport(int width,int height) noexcept {
    if(width<=0||height<=0) return {};
    // 160x96 aspect ratio; use 64-bit intermediates.
    const auto w=std::int64_t(width),h=std::int64_t(height);
    const int dw=static_cast<int>(std::min(w,h*160/96));
    const int dh=static_cast<int>(std::min(h,w*96/160));
    if(dw<=0||dh<=0) return {};
    return {(width-dw)/2,(height-dh)/2,dw,dh};
}
inline std::vector<std::uint32_t> bgra_pixels(const ReferenceImage2D& image) {
    std::vector<std::uint32_t> result;
    result.reserve(image.pixels().size());
    for(auto p:image.pixels())
        result.push_back((p&0xff00ff00u)|((p&0x000000ffu)<<16)|((p&0x00ff0000u)>>16));
    return result;
}
class Frontend {
    ReferenceGame2D game_;
    InputSnapshot2D input_;
public:
    void key(ReferenceGame2D::Button button,bool down) { input_.set_button(button,down); }
    void focus_lost() noexcept { input_.focus_lost(); }
    bool down(ReferenceGame2D::Button button) const { return input_.down(button); }
    FixedStepResult2D advance(double seconds) {
        const auto result=game_.advance(seconds,input_);
        input_.begin_frame();
        return result;
    }
    GameSnapshot2D snapshot() const noexcept { return game_.snapshot(); }
    ReferenceImage2D render() const { return game_.render(); }
};
} // namespace black::two_d::sample
