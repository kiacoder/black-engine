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

bool PackTangentFrameV1(const math::Mat4& m,
                        GpuTangentFrameV1& output) noexcept {
    GpuNormalMatrixV1 normal{};
    if (!PackNormalMatrixV1(m,normal)) return false;

    const double a=m.at(0,0), b=m.at(0,1), c=m.at(0,2);
    const double d=m.at(1,0), e=m.at(1,1), f=m.at(1,2);
    const double g=m.at(2,0), h=m.at(2,1), i=m.at(2,2);
    const double det=
        a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if (!std::isfinite(det) || det==0.0) return false;

    GpuTangentFrameV1 packed{};
    for (int row=0;row<3;++row)
        for (int col=0;col<4;++col)
            packed.normalRows[row][col]=normal.rows[row][col];
    for (int row=0;row<3;++row)
        for (int col=0;col<3;++col) {
            const float value=m.at(row,col);
            if (!std::isfinite(value)) return false;
            packed.tangentRows[row][col]=value;
        }
    packed.tangentRows[0][3]=det<0.0 ? -1.0f : 1.0f;
    output=packed;
    return true;
}

bool PerturbNormalTangentSpaceV1(
    const Float3& localNormal,
    const std::array<float,4>& localTangent,
    const math::Mat4& world,
    const Float3& sampledNormalRgb,
    float normalScale,
    Float3& output) noexcept {
    if (!std::isfinite(normalScale)) return false;
    for (float value:localTangent)
        if (!std::isfinite(value)) return false;
    if (localTangent[3]!=1.0f && localTangent[3]!=-1.0f)
        return false;
    for (float value:sampledNormalRgb)
        if (!std::isfinite(value) || value<0.0f || value>1.0f)
            return false;

    Float3 n{};
    if (!TransformNormal(localNormal,world,n)) return false;

    const double tx=
        double(localTangent[0])*world.at(0,0)+
        double(localTangent[1])*world.at(1,0)+
        double(localTangent[2])*world.at(2,0);
    const double ty=
        double(localTangent[0])*world.at(0,1)+
        double(localTangent[1])*world.at(1,1)+
        double(localTangent[2])*world.at(2,1);
    const double tz=
        double(localTangent[0])*world.at(0,2)+
        double(localTangent[1])*world.at(1,2)+
        double(localTangent[2])*world.at(2,2);
    const double dot=tx*n[0]+ty*n[1]+tz*n[2];
    double ox=tx-dot*n[0], oy=ty-dot*n[1], oz=tz-dot*n[2];
    const double tangentLength=std::hypot(ox,std::hypot(oy,oz));
    if (!(tangentLength>1.0e-14) || !std::isfinite(tangentLength))
        return false;
    ox/=tangentLength; oy/=tangentLength; oz/=tangentLength;

    const double a=world.at(0,0), b=world.at(0,1), c=world.at(0,2);
    const double d=world.at(1,0), e=world.at(1,1), f=world.at(1,2);
    const double g=world.at(2,0), h=world.at(2,1), i=world.at(2,2);
    const double det=
        a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if (!std::isfinite(det) || det==0.0) return false;
    const double handedness=
        double(localTangent[3])*(det<0.0 ? -1.0 : 1.0);

    // glTF bitangent convention: B = cross(N,T) * tangent.w.
    double bx=(double(n[1])*oz-double(n[2])*oy)*handedness;
    double by=(double(n[2])*ox-double(n[0])*oz)*handedness;
    double bz=(double(n[0])*oy-double(n[1])*ox)*handedness;
    const double bitangentLength=std::hypot(bx,std::hypot(by,bz));
    if (!(bitangentLength>1.0e-14) || !std::isfinite(bitangentLength))
        return false;
    bx/=bitangentLength; by/=bitangentLength; bz/=bitangentLength;

    double sx=(double(sampledNormalRgb[0])*2.0-1.0)*normalScale;
    double sy=(double(sampledNormalRgb[1])*2.0-1.0)*normalScale;
    double sz=double(sampledNormalRgb[2])*2.0-1.0;
    const double sampleLength=std::hypot(sx,std::hypot(sy,sz));
    if (!(sampleLength>1.0e-14) || !std::isfinite(sampleLength))
        return false;
    sx/=sampleLength; sy/=sampleLength; sz/=sampleLength;

    double wx=ox*sx+bx*sy+double(n[0])*sz;
    double wy=oy*sx+by*sy+double(n[1])*sz;
    double wz=oz*sx+bz*sy+double(n[2])*sz;
    const double worldLength=std::hypot(wx,std::hypot(wy,wz));
    if (!(worldLength>1.0e-14) || !std::isfinite(worldLength))
        return false;
    wx/=worldLength; wy/=worldLength; wz/=worldLength;

    output={static_cast<float>(wx),static_cast<float>(wy),
            static_cast<float>(wz)};
    return true;
}
} // namespace black::horizon
