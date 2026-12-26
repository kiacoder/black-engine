#pragma once
#include "black_math.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace black::render {
// Positive-support interval test in homogeneous clip space. An animated
// page may be outside only if every point in its *posed* local AABB is
// beyond one clip plane. Nonfinite or malformed input fails open.
inline bool AnimatedPageOutsideFrustumV1(const std::array<float,3>& lo,
    const std::array<float,3>& hi,const math::Mat4& wvp) noexcept {
    for(unsigned a=0;a<3;++a)
        if(!std::isfinite(lo[a])||!std::isfinite(hi[a])||lo[a]>hi[a])return false;
    for(const auto v:wvp.values)if(!std::isfinite(v))return false;
    for(unsigned plane=0;plane<6;++plane){
        const unsigned col=plane/2;
        double upper=0,scale=0;
        for(unsigned a=0;a<4;++a){
            const double x=wvp.at(a,col),w=wvp.at(a,3);
            const double coeff=plane==4?x:plane==5?w-x:plane%2?w-x:w+x;
            const double l=a==3?1.:lo[a],h=a==3?1.:hi[a];
            upper+=coeff*(coeff>=0?h:l);
            scale+=(std::abs(w)+std::abs(x))*(std::max)(std::abs(l),std::abs(h));
        }
        if(!std::isfinite(upper)||!std::isfinite(scale))return false;
        if(upper<-(scale*1.e-5+1.e-7))return true;
    }
    return false;
}
}
