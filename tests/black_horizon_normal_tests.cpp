#include "black_horizon_normal.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

int main() {
    using namespace black;
    using horizon::Float3;
    int fails=0;
    auto check=[&](bool condition,const char* name) {
        if(!condition) { std::cerr<<"FAIL: "<<name<<'\n'; ++fails; }
    };
    auto near=[](float a,float b) {return std::abs(a-b)<1.0e-5f;};
    Float3 result{9,8,7};
    const auto identity=math::Identity();
    check(horizon::TransformNormal({0,0,1},identity,result) &&
          near(result[0],0) && near(result[1],0) &&
          near(result[2],1),"identity normal");
    auto translated=identity;
    translated.at(3,0)=100; translated.at(3,1)=-45;
    check(horizon::TransformNormal({0,0,1},translated,result) &&
          near(result[2],1),"translation must not affect normals");
    auto rotated=identity;
    // Row-vector +90 degree rotation around Z: X becomes +Y.
    rotated.at(0,0)=0; rotated.at(0,1)=1;
    rotated.at(1,0)=-1; rotated.at(1,1)=0;
    check(horizon::TransformNormal({1,0,0},rotated,result) &&
          near(result[0],0) && near(result[1],1),"rotation");
    auto scaled=identity;
    scaled.at(0,0)=2; scaled.at(1,1)=1;
    check(horizon::TransformNormal({1,1,0},scaled,result) &&
          near(result[0],1.0f/std::sqrt(5.0f)) &&
          near(result[1],2.0f/std::sqrt(5.0f)),
          "nonuniform scale inverse-transpose, not forward transform");
    auto reflected=identity;
    reflected.at(0,0)=-1;
    check(horizon::TransformNormal({1,0,0},reflected,result) &&
          near(result[0],-1),"reflected normal");
    auto sheared=identity;
    sheared.at(0,1)=2;
    check(horizon::TransformNormal({0,1,0},sheared,result) &&
          near(result[0],-2.0f/std::sqrt(5.0f)) &&
          near(result[1],1.0f/std::sqrt(5.0f)),
          "shear tilts normal to stay perpendicular to transformed tangent");
    auto singular=identity;
    singular.at(0,0)=0;
    result={9,8,7};
    check(!horizon::TransformNormal({1,0,0},singular,result) &&
          result==Float3{9,8,7},"singular transform transactional");
    auto bad=identity;
    bad.at(0,0)=std::numeric_limits<float>::quiet_NaN();
    check(!horizon::TransformNormal({0,1,0},bad,result) &&
          result==Float3{9,8,7},"nonfinite transform transactional");
    check(!horizon::TransformNormal({0,0,0},identity,result) &&
          result==Float3{9,8,7},"zero normal rejected");
    auto tiny=identity;
    tiny.at(0,0)=1.0e-5f; tiny.at(1,1)=1.0e-5f; tiny.at(2,2)=1.0e-5f;
    check(horizon::TransformNormal({0,0,1},tiny,result) &&
          near(result[2],1),"small uniform scale supported");
    horizon::GpuNormalMatrixV1 packed{};
    check(horizon::PackNormalMatrixV1(scaled,packed),"pack nonuniform normal matrix");
    check(near(packed.rows[0][0],0.5f) &&
          near(packed.rows[1][1],1.0f) &&
          near(packed.rows[2][2],1.0f),
          "GPU normal inverse-transpose scaling");
    auto oldPack=packed;
    check(!horizon::PackNormalMatrixV1(singular,packed) &&
          packed.rows[0][0]==oldPack.rows[0][0],
          "invalid GPU normal pack is transactional");
    check(horizon::PackNormalMatrixV1(reflected,packed) &&
          near(packed.rows[0][0],-1.0f),
          "GPU normal reflection sign");
    return fails?EXIT_FAILURE:EXIT_SUCCESS;
}
