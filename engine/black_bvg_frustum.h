#pragma once
#include "black_math.h"
#include <cmath>
#include <algorithm>
#include <limits>
namespace black::math {
// Conservative homogeneous clip-space support test; no perspective divide.
// Row-vector matrix; Vulkan/D3D clip depth 0 <= z <= w. Nonfinite inputs
// and uncertain boundary cases fail open. No rejection by projected center.
inline bool BvgBoxOutsideFrustum(const float* lo,const float* hi,const Mat4& wvp) noexcept {
    for(int j=0;j<3;++j)if(!std::isfinite(lo[j])||!std::isfinite(hi[j])||lo[j]>hi[j])return false;
    for(float x:wvp.values)if(!std::isfinite(x))return false;
    constexpr int axes[]={0,0,1,1,2,2};
    for(int p=0;p<6;++p){
        const int axis=axes[p];const double sign=(p%2)?-1.:1.;
        double support=0,mag=0;
        for(int j=0;j<4;++j){
            const double a=wvp.at(j,axis),b=(p==4)?0.:wvp.at(j,3);
            const double coef=b+sign*a;
            const double x=j==3?1.:coef>=0?hi[j]:lo[j];
            support+=coef*x;
            const double extent=j==3?1.:(std::max)(std::abs(double(lo[j])),std::abs(double(hi[j])));
            mag+=(std::abs(a)+std::abs(b))*extent;
        }
        // Allow FP32 vertex arithmetic, not just FP64 support roundoff.
        if(support < -1e-5*(mag+1.))return true;
    }
    return false;
}
}
