#include "black_horizon_environment_asset.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <span>
#include <string>
#include <vector>

using namespace black::horizon;

namespace {
std::uint16_t HalfAt(const PreparedHdrCube& asset,
                     std::uint32_t face,std::uint32_t mip,
                     std::uint32_t x,std::uint32_t y,
                     std::uint32_t channel) {
    const auto& s = asset.slices[face*asset.mipLevels+mip];
    std::uint16_t bits = 0;
    const auto offset = s.bufferOffset +
        static_cast<std::uint64_t>(y)*s.rowPitchBytes + x*8u + channel*2u;
    std::memcpy(&bits,asset.bytes.data()+offset,sizeof(bits));
    return bits;
}

float UnpackHalf(std::uint16_t bits) {
    const int exponent = (bits >> 10) & 31;
    const int mantissa = bits & 1023;
    if (exponent == 0) return static_cast<float>(std::ldexp(mantissa,-24));
    return static_cast<float>(std::ldexp(1024+mantissa,exponent-25));
}
}

int main() {
    int failures=0;
    auto check = [&](bool condition,const char* message) {
        if(!condition) {
            std::cerr<<"FAIL: "<<message<<"\n";
            ++failures;
        }
    };
    std::string error;
    PreparedHdrCube prepared;

    // An HDR color brighter than normalized display white must survive the
    // RGB32F -> RGBA16F + padded staging conversion exactly.
    std::vector<float> constant(8*4*3);
    for (std::size_t i=0;i<constant.size();i+=3) {
        constant[i+0]=4.0f;
        constant[i+1]=1.0f;
        constant[i+2]=0.25f;
    }
    check(PrepareHdrCubeFromEquirectangular(
        constant,8,4,32,2,prepared,error),"valid constant HDRI prepared");
    check(error.empty(),"successful preparation clears error");
    check(prepared.faceSize==32 && prepared.mipLevels==2 &&
          prepared.slices.size()==12,"prepared cube shape and 12 subresources");
    check(prepared.bytes.size()==6u*(32u*256u+16u*256u),
          "all row-pitched cube bytes allocated");
    if(prepared.slices.size()==12) {
        for (std::uint32_t face=0;face<6;++face) {
            for (std::uint32_t mip=0;mip<2;++mip) {
                const auto& slice=prepared.slices[face*2+mip];
                check(slice.face==face && slice.mip==mip &&
                      slice.width==(32u>>mip) &&
                      slice.rowPitchBytes==256 &&
                      (slice.bufferOffset & 511u)==0,
                      "per-subresource face/mip/size/alignment");
                check(HalfAt(prepared,face,mip,0,0,0)==0x4400 &&
                      HalfAt(prepared,face,mip,0,0,1)==0x3c00 &&
                      HalfAt(prepared,face,mip,0,0,2)==0x3400 &&
                      HalfAt(prepared,face,mip,0,0,3)==0x3c00,
                      "raw HDR half-float 4.0/1.0/0.25/1.0 survives");
                check(HalfAt(prepared,face,mip,slice.width-1,
                             slice.height-1,0)==0x4400,
                      "last texel of every mip/face is initialized");
                const std::uint64_t padding=slice.bufferOffset+
                    static_cast<std::uint64_t>(slice.height-1)*
                    slice.rowPitchBytes+slice.width*8u;
                if(slice.width<32)
                    check(prepared.bytes[padding]==0,
                          "mip row padding remains zero");
            }
        }
    }
    // Source pixels have unique longitude/latitude gradients. The
    // direction conversion must actually change the prepared face colors.
    std::vector<float> gradient(32*16*3);
    for (std::uint32_t y=0;y<16;++y) {
        for (std::uint32_t x=0;x<32;++x) {
            const auto idx=(y*32+x)*3u;
            gradient[idx+0]=(static_cast<float>(x)+1)*0.125f;
            gradient[idx+1]=(static_cast<float>(y)+1)*0.125f;
            gradient[idx+2]=0.25f;
        }
    }
    check(PrepareHdrCubeFromEquirectangular(
        gradient,32,16,32,2,prepared,error),
        "gradient HDRI converted to cube");
    if(prepared.slices.size()==12) {
        const float plusZ=UnpackHalf(HalfAt(prepared,4,0,16,16,0));
        const float minusZ=UnpackHalf(HalfAt(prepared,5,0,16,16,0));
        const float plusY=UnpackHalf(HalfAt(prepared,2,0,16,16,1));
        const float minusY=UnpackHalf(HalfAt(prepared,3,0,16,16,1));
        check(plusZ > minusZ + 1.5f,
              "+Z and -Z sample distinct longitudes");
        check(plusY + 1.5f < minusY,
              "+Y and -Y sample distinct latitudes");
        check(std::abs(UnpackHalf(HalfAt(prepared,0,1,8,8,2))-0.25f)
                <0.0005f,"second mip RGB values remain linear");
    }

    auto refuses = [&](std::span<const float> input,
                      std::uint32_t inW,std::uint32_t inH,
                      std::uint32_t size,std::uint32_t mips) {
        PreparedHdrCube output;
        std::string message;
        const bool success=PrepareHdrCubeFromEquirectangular(
            input,inW,inH,size,mips,output,message);
        return !success && !message.empty() && output.bytes.empty();
    };
    check(refuses(constant,0,4,32,2),"reject zero input width");
    check(refuses(constant,8,4,0,1),"reject zero cube extent");
    check(refuses(constant,8,4,2,4),"reject more mips than face extent");
    check(refuses(constant,8,4,4097,1),"reject oversized cube extent");
    check(refuses(constant,8,5,32,2),"reject truncated RGB float payload");
    check(refuses(constant,65535,65535,32,2),
          "reject excessive input size without allocation");
    std::vector<float> invalid=constant;
    invalid[1]=-1.0f;
    check(refuses(invalid,8,4,32,2),"reject negative radiance");
    invalid[1]=std::numeric_limits<float>::quiet_NaN();
    check(refuses(invalid,8,4,32,2),"reject NaN radiance");
    invalid[1]=std::numeric_limits<float>::infinity();
    check(refuses(invalid,8,4,32,2),"reject infinite radiance");
    invalid[1]=65505.0f;
    check(refuses(invalid,8,4,32,2),"reject unrepresentable HDR radiance");

    if(failures)
        std::cerr<<"H0.2C.2 environment asset CPU tests: "
                 <<failures<<" failed\n";
    else
        std::cout<<"H0.2C.2 environment asset CPU tests: "
                 "12 faces/mips, HDR precision, directions, padded rows "
                 "and malformed input verified\n";
    return failures ? 1 : 0;
}
