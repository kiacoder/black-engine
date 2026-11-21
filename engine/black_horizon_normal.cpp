#include "black_horizon_normal.h"

#include <algorithm>
#include <cmath>

namespace black::horizon {
bool TransformNormal(const Float3& n, const math::Mat4& m,
                     Float3& output) noexcept {
    for (float v : n) if (!std::isfinite(v)) return false;
    for (float v : m.values) if (!std::isfinite(v)) return false;
    const double a=m.at(0,0), b=m.at(0,1), c=m.at(0,2);
    const double d=m.at(1,0), e=m.at(1,1), f=m.at(1,2);
    const double g=m.at(2,0), h=m.at(2,1), i=m.at(2,2);
    const double c00=e*i-f*h, c01=f*g-d*i, c02=d*h-e*g;
    const double c10=c*h-b*i, c11=a*i-c*g, c12=b*g-a*h;
    const double c20=b*f-c*e, c21=c*d-a*f, c22=a*e-b*d;
    const double det=a*c00+b*c01+c*c02;
    // Relative degeneracy guard: absolute threshold alone rejects legitimately
    // small uniform models and accepts numerically unstable huge transforms.
    const double scale=std::max({std::abs(a),std::abs(b),std::abs(c),
        std::abs(d),std::abs(e),std::abs(f),
        std::abs(g),std::abs(h),std::abs(i)});
    if (!(scale>0) || !std::isfinite(scale)) return false;
    const double normalizedDet=det/(scale*scale*scale);
    if (!std::isfinite(normalizedDet) || std::abs(normalizedDet)<1.0e-10)
        return false;
    // n * cofactor(A) / det is n * inverse(A)^T for row-vector storage.
    const double x=(n[0]*c00+n[1]*c10+n[2]*c20)/det;
    const double y=(n[0]*c01+n[1]*c11+n[2]*c21)/det;
    const double z=(n[0]*c02+n[1]*c12+n[2]*c22)/det;
    const double mag=std::hypot(x,std::hypot(y,z));
    if (!(mag>1.0e-14) || !std::isfinite(mag)) return false;
    const double xx=x/mag, yy=y/mag, zz=z/mag;
    if (!std::isfinite(xx)||!std::isfinite(yy)||!std::isfinite(zz))
        return false;
    Float3 value{static_cast<float>(xx),static_cast<float>(yy),
                 static_cast<float>(zz)};
    output=value;
    return true;
}
bool PackNormalMatrixV1(const math::Mat4& m, GpuNormalMatrixV1& output) noexcept {
    for(float x:m.values) if(!std::isfinite(x)) return false;
    const double a=m.at(0,0), b=m.at(0,1), c=m.at(0,2);
    const double d=m.at(1,0), e=m.at(1,1), f=m.at(1,2);
    const double g=m.at(2,0), h=m.at(2,1), i=m.at(2,2);
    const double cof[3][3]={
        {e*i-f*h, f*g-d*i, d*h-e*g},
        {c*h-b*i, a*i-c*g, b*g-a*h},
        {b*f-c*e, c*d-a*f, a*e-b*d}
    };
    const double det=a*cof[0][0]+b*cof[0][1]+c*cof[0][2];
    const double scale=std::max({std::abs(a),std::abs(b),std::abs(c),
                                std::abs(d),std::abs(e),std::abs(f),
                                std::abs(g),std::abs(h),std::abs(i)});
    if(!(scale>0.0) || !std::isfinite(scale) ||
       !std::isfinite(det) || std::abs(det/(scale*scale*scale))<1.0e-10)
        return false;
    GpuNormalMatrixV1 packed{};
    for(int row=0;row<3;++row)
        for(int col=0;col<3;++col) {
            const double v=cof[row][col]/det;
            if(!std::isfinite(v) || std::abs(v)>3.402823466e38)
                return false;
            packed.rows[row][col]=static_cast<float>(v);
        }
    output=packed;
    return true;
}
} // namespace black::horizon
