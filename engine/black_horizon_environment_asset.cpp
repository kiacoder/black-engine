#include "black_horizon_environment_asset.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>

namespace black::horizon {
namespace {

constexpr double kPi = 3.141592653589793238462643383279502884;
constexpr std::uint64_t kMaxOutputBytes = 512ull << 20;
constexpr std::uint64_t kMaxInputTexels = 32ull << 20;

std::uint16_t PositiveFloatToHalf(float value) noexcept {
    if (value == 0.0f) return 0;
    const std::uint32_t bits = std::bit_cast<std::uint32_t>(value);
    const std::uint32_t mantissa = bits & 0x7fffffu;
    int exponent = static_cast<int>((bits >> 23) & 255u) - 127 + 15;
    if (exponent <= 0) {
        if (exponent < -10) return 0;
        const std::uint32_t withLeadingOne = mantissa | 0x800000u;
        const int shift = 14 - exponent;
        std::uint32_t half = withLeadingOne >> shift;
        const std::uint32_t mask = (1u << shift) - 1u;
        const std::uint32_t remainder = withLeadingOne & mask;
        const std::uint32_t midpoint = 1u << (shift - 1);
        if (remainder > midpoint || (remainder == midpoint && (half & 1u)))
            ++half;
        return static_cast<std::uint16_t>(half);
    }
    std::uint32_t fraction = mantissa >> 13;
    const std::uint32_t remainder = mantissa & 0x1fffu;
    if (remainder > 0x1000u || (remainder == 0x1000u && (fraction & 1u))) {
        ++fraction;
        if (fraction == 1024u) {
            fraction = 0;
            ++exponent;
        }
    }
    if (exponent >= 31)
        return 0x7bff; // saturation only at a binary16 rounding boundary
    return static_cast<std::uint16_t>((exponent << 10) | fraction);
}

std::array<double,3> CubeDirection(std::uint32_t face, double u,
                                    double v) noexcept {
    // Direct3D/Vulkan conventional cubemap axes, v increases downward.
    std::array<double,3> result{};
    switch (face) {
    case 0: result = {1.0,-v,-u}; break; // +X
    case 1: result = {-1.0,-v,u}; break; // -X
    case 2: result = {u,1.0,v}; break; // +Y
    case 3: result = {u,-1.0,-v}; break; // -Y
    case 4: result = {u,-v,1.0}; break; // +Z
    default: result = {-u,-v,-1.0}; break; // -Z
    }
    const double inv = 1.0 / std::sqrt(
        result[0]*result[0] + result[1]*result[1] +
        result[2]*result[2]);
    for (double& axis : result) axis *= inv;
    return result;
}

std::array<float,3> SampleEquirect(
    std::span<const float> rgb, std::uint32_t width,
    std::uint32_t height, const std::array<double,3>& d) noexcept {
    const double longitude = std::atan2(d[2], d[0]);
    const double latitudeY = std::acos((std::clamp)(d[1],-1.0,1.0));
    const double u = longitude/(2.0*kPi) + 0.5;
    const double v = latitudeY/kPi;
    const double px = u*width - 0.5;
    const double py = v*height - 0.5;
    const auto x0 = static_cast<std::int64_t>(std::floor(px));
    const auto y0 = static_cast<std::int64_t>(std::floor(py));
    const double xf = px - std::floor(px);
    const double yf = py - std::floor(py);
    const auto wrapX = [width](std::int64_t x) noexcept -> std::uint32_t {
        const auto w = static_cast<std::int64_t>(width);
        return static_cast<std::uint32_t>((x % w + w) % w);
    };
    const auto clampY = [height](std::int64_t y) noexcept -> std::uint32_t {
        return static_cast<std::uint32_t>((std::clamp)(
            y,std::int64_t{0},static_cast<std::int64_t>(height-1)));
    };
    const std::uint32_t ax = wrapX(x0), bx = wrapX(x0+1);
    const std::uint32_t ay = clampY(y0), by = clampY(y0+1);
    std::array<float,3> result{};
    for (std::uint32_t c=0;c<3;++c) {
        const double a = rgb[(static_cast<std::size_t>(ay)*width+ax)*3+c];
        const double b = rgb[(static_cast<std::size_t>(ay)*width+bx)*3+c];
        const double cc = rgb[(static_cast<std::size_t>(by)*width+ax)*3+c];
        const double dd = rgb[(static_cast<std::size_t>(by)*width+bx)*3+c];
        result[c] = static_cast<float>(
            ((1.0-xf)*a + xf*b)*(1.0-yf) +
            ((1.0-xf)*cc + xf*dd)*yf);
    }
    return result;
}

} // namespace

bool PrepareHdrCubeFromEquirectangular(
    std::span<const float> rgb32f, std::uint32_t inputWidth,
    std::uint32_t inputHeight, std::uint32_t cubeFaceSize,
    std::uint32_t mipLevels, PreparedHdrCube& out, std::string& error) {
    error.clear();
    out = {};
    if (!inputWidth || !inputHeight ||
        static_cast<std::uint64_t>(inputWidth)*inputHeight > kMaxInputTexels ||
        !cubeFaceSize || cubeFaceSize > 4096u ||
        !mipLevels || mipLevels > 8u) {
        error = "Invalid HDR equirectangular dimensions or unsupported cube size/mip count";
        return false;
    }
    std::uint32_t maxMipCount = 1u;
    for (std::uint32_t size=cubeFaceSize; size>1; size>>=1)
        ++maxMipCount;
    if (mipLevels > maxMipCount) {
        error = "Cube has more mips than the face dimensions permit";
        return false;
    }
    const std::uint64_t inputFloats =
        static_cast<std::uint64_t>(inputWidth)*inputHeight*3u;
    if (rgb32f.size() != inputFloats) {
        error = "HDR input requires exactly width*height*3 RGB32F elements";
        return false;
    }
    for (const float channel : rgb32f) {
        if (!std::isfinite(channel) || channel < 0.0f ||
            channel > 65504.0f) {
            error = "HDR RGB32F data contains NaN, infinity, negative or unrepresentable radiance";
            return false;
        }
    }

    std::vector<HdrCubeUploadSlice> slices;
    slices.reserve(static_cast<std::size_t>(6*mipLevels));
    std::uint64_t cursor = 0;
    for (std::uint32_t face=0; face<6; ++face) {
        for (std::uint32_t mip=0; mip<mipLevels; ++mip) {
            const std::uint32_t width = (std::max)(1u,cubeFaceSize >> mip);
            const std::uint32_t row = ((width*8u + 255u) / 256u) * 256u;
            cursor = (cursor+511u) & ~std::uint64_t{511u};
            const std::uint64_t bytes = static_cast<std::uint64_t>(row)*width;
            if (cursor > kMaxOutputBytes || bytes > kMaxOutputBytes-cursor) {
                error = "HDR Cube would exceed the 512 MiB staging memory cap";
                return false;
            }
            slices.push_back({face,mip,width,width,row,cursor});
            cursor += bytes;
        }
    }
    PreparedHdrCube result;
    result.faceSize = cubeFaceSize;
    result.mipLevels = mipLevels;
    result.slices = std::move(slices);
    result.bytes.resize(static_cast<std::size_t>(cursor),0);
    for (const auto& slice : result.slices) {
        const double size = static_cast<double>(slice.width);
        for (std::uint32_t y=0;y<slice.height;++y) {
            for (std::uint32_t x=0;x<slice.width;++x) {
                const double u = 2.0*(static_cast<double>(x)+0.5)/size - 1.0;
                const double v = 2.0*(static_cast<double>(y)+0.5)/size - 1.0;
                const auto direction = CubeDirection(slice.face,u,v);
                const auto sample = SampleEquirect(
                    rgb32f,inputWidth,inputHeight,direction);
                const std::uint16_t half[4] = {
                    PositiveFloatToHalf(sample[0]),
                    PositiveFloatToHalf(sample[1]),
                    PositiveFloatToHalf(sample[2]),
                    0x3c00u
                };
                auto* dst = result.bytes.data()+slice.bufferOffset+
                    static_cast<std::uint64_t>(y)*slice.rowPitchBytes+
                    static_cast<std::uint64_t>(x)*8u;
                std::memcpy(dst,half,sizeof(half));
            }
        }
    }
    out = std::move(result);
    return true;
}

bool PrepareAtmosphereReflectionCubeV1(const AtmosphereSettingsV1& settings,
    const SunLightV1& sun,float altitude,PreparedHdrCube& out,std::string& error,bool cachedLut){
    error.clear();
    std::array<Float3,6> diffuse{};
    if(!EvaluateAtmosphereDiffuseCubeV1(settings,sun,altitude,diffuse,cachedLut)){
        error="Invalid atmosphere reflection inputs";return false;
    }
    constexpr unsigned samples=192;
    std::array<Float3,samples> directions{},radiances{};
    if(sun.enabled&&sun.directional.illuminanceLux>0){
        const Float3 position{0,settings.planetRadiusMeters+altitude,0};
        for(unsigned i=0;i<samples;++i){
            const double y=1-2*(i+.5)/samples,phi=2*kPi*std::fmod(i*.6180339887498948482,1.);
            const double ring=std::sqrt(1-y*y);
            auto& d=directions[i];d={float(ring*std::cos(phi)),float(y),float(ring*std::sin(phi))};
        }
        if(cachedLut&&!EvaluateAtmosphereSkyBatchLutV1(settings,position,sun.directional.directionToLight,directions,radiances)){
            error="Cached sky batch failed";return false;
        }
        for(unsigned i=0;i<samples;++i){
            auto& rad=radiances[i];const auto& d=directions[i];
            if(!cachedLut&&!EvaluateAtmosphereSkyRadianceV1(settings,position,d,sun.directional.directionToLight,8,rad)){
                error="Atmosphere reflection sample failed";return false;
            }
            for(unsigned k=0;k<3;++k){
                rad[k]*=sun.directional.illuminanceLux*sun.directional.color[k];
                if(!std::isfinite(rad[k])||rad[k]<0||rad[k]>65504){error="Reflection radiance exceeds HDR range";return false;}
            }
        }
    }
    PreparedHdrCube next;next.faceSize=16;next.mipLevels=5;
    constexpr double powers[4]={64.,16.,4.,1.};
    std::uint64_t cursor=0;
    for(unsigned face=0;face<6;++face)for(unsigned mip=0;mip<5;++mip){
        const unsigned size=16u>>mip;
        cursor=(cursor+511u)&~std::uint64_t(511u);
        next.slices.push_back({face,mip,size,size,256,cursor});cursor+=size*256u;
    }
    next.bytes.resize(std::size_t(cursor),0);
    for(const auto& slice:next.slices)for(unsigned y=0;y<slice.height;++y)for(unsigned x=0;x<slice.width;++x){
        Float3 rgb{};
        if(slice.mip==4)rgb=diffuse[slice.face];
        else if(sun.enabled&&sun.directional.illuminanceLux>0){
            const auto dir=CubeDirection(slice.face,2*(x+.5)/slice.width-1,2*(y+.5)/slice.height-1);
            double total=0;std::array<double,3> accum{};
            for(unsigned i=0;i<samples;++i){
                const auto& d=directions[i];
                const double cosine=(std::max)(0.,dir[0]*d[0]+dir[1]*d[1]+dir[2]*d[2]);
                const double weight=std::pow(cosine,powers[slice.mip]);
                total+=weight;for(unsigned k=0;k<3;++k)accum[k]+=weight*radiances[i][k];
            }
            if(!(total>0)){error="Empty reflection lobe";return false;}
            for(unsigned k=0;k<3;++k)rgb[k]=float(accum[k]/total);
        }
        const std::uint16_t half[4]={PositiveFloatToHalf(rgb[0]),PositiveFloatToHalf(rgb[1]),PositiveFloatToHalf(rgb[2]),0x3c00};
        std::memcpy(next.bytes.data()+slice.bufferOffset+y*slice.rowPitchBytes+x*8,half,sizeof(half));
    }
    out=std::move(next);return true;
}

} // namespace black::horizon
