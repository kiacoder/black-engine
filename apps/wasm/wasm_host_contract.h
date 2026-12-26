#pragma once
#include "render_extent.h"
#include <algorithm>
#include <cmath>

namespace black::wasm {
// The browser C ABI is signed. Validate before narrowing or making any
// native/browser context calls.
constexpr bool ValidInitialExtent(int width,int height) noexcept {
    return width>0&&height>0&&render::IsValidExtent({
        static_cast<std::uint32_t>(width),static_cast<std::uint32_t>(height)});
}
// Keep output untouched on invalid input. A zero timestep is a legal redraw.
inline bool TryFrameSeconds(double seconds,float& dt) noexcept {
    if(!std::isfinite(seconds)||seconds<0.0)return false;
    dt=static_cast<float>((std::min)(seconds,0.05));
    return true;
}
}
