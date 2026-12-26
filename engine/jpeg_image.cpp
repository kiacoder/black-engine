#include "jpeg_image.h"
#include "engine_limits.h"
#include <turbojpeg.h>
#include <memory>
#include <algorithm>
#include <iterator>
#include <exception>
#include <utility>
namespace black {
std::string_view AssetImageMime(std::span<const std::uint8_t> bytes) noexcept {
    constexpr std::uint8_t png[]{137,80,78,71,13,10,26,10};
    if(bytes.size()>=8 && std::equal(std::begin(png),std::end(png),bytes.begin()))
        return "image/png";
    if(bytes.size()>=3 && bytes[0]==0xff&&bytes[1]==0xd8&&bytes[2]==0xff)
        return "image/jpeg";
    return {};
}
bool DecodeAssetImageRgba8V1(std::span<const std::uint8_t> bytes,
                            DecodedImageRgba8V1& output,std::string& error) {
    const auto type=AssetImageMime(bytes);
    if(type=="image/png") return static_cast<bool>(DecodePngRgba8V1(bytes,output,error));
    if(type=="image/jpeg") return DecodeJpegRgba8V1(bytes,output,error);
    error="Unsupported image signature (expected PNG or JPEG)"; return false;
}

bool DecodeJpegRgba8V1(std::span<const std::uint8_t> jpeg,
                      DecodedImageRgba8V1& output,std::string& error) {
    constexpr int MaxPixels=static_cast<int>(limits::Maximum(limits::Kind::JpegPixels));
    if(jpeg.size()<4||!limits::Within(limits::Kind::JpegEncodedBytes,jpeg.size())||jpeg[0]!=0xff||jpeg[1]!=0xd8) {
        error="Invalid or excessive JPEG input"; return false;
    }
    try {
        std::unique_ptr<void,decltype(&tj3Destroy)> handle(tj3Init(TJINIT_DECOMPRESS),&tj3Destroy);
        if(!handle) {error="JPEG decoder allocation failed";return false;}
        const auto fail=[&]() {error=std::string("JPEG: ")+tj3GetErrorStr(handle.get());return false;};
        if(tj3Set(handle.get(),TJPARAM_STOPONWARNING,1)<0||
           tj3Set(handle.get(),TJPARAM_MAXPIXELS,MaxPixels)<0||
           tj3Set(handle.get(),TJPARAM_MAXMEMORY,128)<0||
           tj3Set(handle.get(),TJPARAM_SCANLIMIT,100)<0||
           tj3DecompressHeader(handle.get(),jpeg.data(),jpeg.size())<0)
            return fail();
        const int w=tj3Get(handle.get(),TJPARAM_JPEGWIDTH), h=tj3Get(handle.get(),TJPARAM_JPEGHEIGHT);
        const int colorspace=tj3Get(handle.get(),TJPARAM_COLORSPACE);
        if(w<=0||h<=0||!limits::Within(limits::Kind::JpegDimension,static_cast<std::uint64_t>((std::max)(w,h)))||
           !limits::Within(limits::Kind::JpegPixels,std::uint64_t(w)*h)||
           tj3Get(handle.get(),TJPARAM_PRECISION)!=8||
           (colorspace!=TJCS_RGB&&colorspace!=TJCS_YCbCr&&colorspace!=TJCS_GRAY)) {
            error="Unsupported JPEG dimensions, precision, or color space"; return false;
        }
        DecodedImageRgba8V1 candidate;
        candidate.width=static_cast<std::uint32_t>(w);
        candidate.height=static_cast<std::uint32_t>(h);
        candidate.rgba.resize(static_cast<std::size_t>(w)*static_cast<std::size_t>(h)*4u);
        if(tj3Decompress8(handle.get(),jpeg.data(),jpeg.size(),candidate.rgba.data(),w*4,TJPF_RGBA)<0)
            return fail();
        output=std::move(candidate);error.clear();return true;
    } catch(const std::exception&) {
        error="JPEG decode allocation failed"; return false;
    }
}
}
