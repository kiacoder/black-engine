#pragma once

// H1.0B.3-B.6: backend-neutral immutable material input plus deterministic
// authored base-color mip policy. Renderer GPU upload/cache/submission is
// implemented separately in renderer.cpp so this asset contract stays RHI-free.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
#include <system_error>
#include <thread>
#endif

namespace black::horizon {

enum class ColorEncodingV1 : std::uint8_t { Linear = 0, SRGB = 1 };
enum class TextureAddressV1 : std::uint8_t { Clamp = 0, Repeat = 1 };
enum class AlphaModeV1 : std::uint8_t { Opaque = 0, Mask = 1, Blend = 2 };

// Independent opaque coverage (HDR alpha) is not material opacity. The
// supported lanes deliberately distinguish a cutout from blended radiance.
// Particle is reserved and never silently treated as a supported mesh pass.
enum class SceneCoverageV1 : std::uint8_t { Sky, Opaque, Cutout, Translucent, Particle, Unsupported };
inline constexpr SceneCoverageV1 MaterialCoverageV1(AlphaModeV1 mode) noexcept {
    switch(mode){
        case AlphaModeV1::Opaque:return SceneCoverageV1::Opaque;
        case AlphaModeV1::Mask:return SceneCoverageV1::Cutout;
        case AlphaModeV1::Blend:return SceneCoverageV1::Translucent;
    }
    return SceneCoverageV1::Unsupported;
}
struct MaterialRasterCoverageV1 {
    bool supported=false,blend=false,depthTest=false,depthWrite=false;
    std::uint8_t colorWriteMask=0;
};
inline constexpr MaterialRasterCoverageV1 CoverageRasterPolicyV1(
    SceneCoverageV1 coverage,bool independentOpaqueCoverage) noexcept {
    switch(coverage){
        case SceneCoverageV1::Sky:return {true,false,false,false,std::uint8_t(independentOpaqueCoverage?7:15)};
        case SceneCoverageV1::Opaque:
        case SceneCoverageV1::Cutout:return {true,false,true,true,15};
        case SceneCoverageV1::Translucent:return {true,true,true,false,std::uint8_t(independentOpaqueCoverage?7:15)};
        default:return {};
    }
}
struct TransparentDrawKeyV1 {std::size_t index=0;float viewZ=0;};
inline bool TransparentBackToFrontV1(const TransparentDrawKeyV1& a,const TransparentDrawKeyV1& b) noexcept {
    const bool af=std::isfinite(a.viewZ),bf=std::isfinite(b.viewZ);
    if(af!=bf)return af;
    if(af&&a.viewZ!=b.viewZ)return a.viewZ<b.viewZ;
    return a.index<b.index;
}


struct MaterialImageRgba8V1 {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    ColorEncodingV1 encoding = ColorEncodingV1::SRGB; // glTF base-color default
    std::vector<std::uint8_t> rgba; // tightly packed, top-left origin
};

// Named, immutable material asset held by shared_ptr<const MaterialAssetV1>
// on MeshData. A zero-sized image is an untextured material, not an error.
struct MaterialAssetV1 {
    std::array<float,4> baseColorFactor{1,1,1,1}; // always LINEAR multipliers
    float metallicFactor = 0.0f;
    float roughnessFactor = 0.5f;
    TextureAddressV1 wrapU = TextureAddressV1::Repeat;
    TextureAddressV1 wrapV = TextureAddressV1::Repeat;
    MaterialImageRgba8V1 baseColor;
    // glTF metallicRoughnessTexture is always linear data: G=roughness,
    // B=metallic. It may use a sampler distinct from baseColorTexture.
    TextureAddressV1 metallicRoughnessWrapU = TextureAddressV1::Repeat;
    TextureAddressV1 metallicRoughnessWrapV = TextureAddressV1::Repeat;
    MaterialImageRgba8V1 metallicRoughness{0,0,ColorEncodingV1::Linear,{}};
    // H1.0D.1: tangent-space normal texture is linear data. glTF scale has
    // no schema min/max and scales X/Y before the sampled vector is normalized.
    TextureAddressV1 normalWrapU = TextureAddressV1::Repeat;
    TextureAddressV1 normalWrapV = TextureAddressV1::Repeat;
    float normalScale = 1.0f;
    MaterialImageRgba8V1 normalMap{0,0,ColorEncodingV1::Linear,{}};
    // H1.0E.1: core glTF emissive is authored as an sRGB texture multiplied
    // by a linear RGB factor in [0,1]. Emissive strength extensions remain
    // unsupported, so core-factor validation stays bounded to [0,1].
    std::array<float,3> emissiveFactor{0,0,0};
    TextureAddressV1 emissiveWrapU = TextureAddressV1::Repeat;
    TextureAddressV1 emissiveWrapV = TextureAddressV1::Repeat;
    MaterialImageRgba8V1 emissive{0,0,ColorEncodingV1::SRGB,{}};
    // H1.0F.1: core glTF coverage/raster metadata. alphaCutoff is retained
    // even when alphaMode is not MASK so round-tripping remains explicit.
    AlphaModeV1 alphaMode = AlphaModeV1::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    // Custom static AO semantic imported into the existing vertex color stream.
    bool bakedVertexOcclusionV1 = false;
    // Explicit native thin-pane approximation; not generic glTF transmission.
    bool nativeThinGlassV1 = false;
    // Opt-in experimental planar terrain: MR red holds a repeatable luminance detail tile.
    bool nativePackedTerrainDetailV1 = false;
    // MR alpha and normal-map alpha hold planar micro-normal X/Y.
    bool nativePackedTerrainNormalV1 = false;
    // Portable bounded four-tap footprint for packed 2048-square detail.
    bool nativePackedTerrainPortableFilterV1 = false;
    bool nativePackedTerrainAdaptiveFilterV1 = false;
};

struct MaterialMipLevelRgba8V1 {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;
};

inline bool ValidateMaterialImageRgba8V1(
    const MaterialImageRgba8V1& image) noexcept {
    if (image.encoding!=ColorEncodingV1::Linear &&
        image.encoding!=ColorEncodingV1::SRGB) return false;
    if (!image.width && !image.height && image.rgba.empty()) return true;
    if (!image.width || !image.height || image.width>8192 ||
        image.height>8192) return false;
    const std::uint64_t expected=
        static_cast<std::uint64_t>(image.width)*image.height*4u;
    return expected<=64ull*1024ull*1024ull &&
           image.rgba.size()==expected;
}

// Prevent absurd image allocation, mislabelled colors and invalid sampling.
inline bool ValidateMaterialAssetV1(const MaterialAssetV1& asset) noexcept {
    for (float x:asset.baseColorFactor)
        if (!std::isfinite(x) || x<0.0f || x>1.0f) return false;
    if (!std::isfinite(asset.metallicFactor) ||
        !std::isfinite(asset.roughnessFactor) ||
        asset.metallicFactor<0.0f || asset.metallicFactor>1.0f ||
        asset.roughnessFactor<0.0f || asset.roughnessFactor>1.0f)
        return false;
    if (asset.wrapU!=TextureAddressV1::Clamp &&
        asset.wrapU!=TextureAddressV1::Repeat) return false;
    if (asset.wrapV!=TextureAddressV1::Clamp &&
        asset.wrapV!=TextureAddressV1::Repeat) return false;
    if (asset.metallicRoughnessWrapU!=TextureAddressV1::Clamp &&
        asset.metallicRoughnessWrapU!=TextureAddressV1::Repeat) return false;
    if (asset.metallicRoughnessWrapV!=TextureAddressV1::Clamp &&
        asset.metallicRoughnessWrapV!=TextureAddressV1::Repeat) return false;
    if (asset.normalWrapU!=TextureAddressV1::Clamp &&
        asset.normalWrapU!=TextureAddressV1::Repeat) return false;
    if (asset.normalWrapV!=TextureAddressV1::Clamp &&
        asset.normalWrapV!=TextureAddressV1::Repeat) return false;
    if (asset.emissiveWrapU!=TextureAddressV1::Clamp &&
        asset.emissiveWrapU!=TextureAddressV1::Repeat) return false;
    if (asset.emissiveWrapV!=TextureAddressV1::Clamp &&
        asset.emissiveWrapV!=TextureAddressV1::Repeat) return false;
    if (!std::isfinite(asset.normalScale)) return false;
    if (asset.alphaMode!=AlphaModeV1::Opaque &&
        asset.alphaMode!=AlphaModeV1::Mask &&
        asset.alphaMode!=AlphaModeV1::Blend) return false;
    if (asset.nativeThinGlassV1 && (asset.alphaMode!=AlphaModeV1::Blend || !asset.doubleSided || asset.metallicFactor!=0.f || asset.normalMap.width || asset.emissive.width || asset.emissiveFactor!=std::array<float,3>{} || asset.bakedVertexOcclusionV1)) return false;
    if (asset.nativePackedTerrainDetailV1 && (asset.alphaMode!=AlphaModeV1::Opaque || !asset.baseColor.width || !asset.normalMap.width || !asset.metallicRoughness.width || asset.emissive.width || asset.emissiveFactor!=std::array<float,3>{} || asset.metallicRoughnessWrapU!=TextureAddressV1::Repeat || asset.metallicRoughnessWrapV!=TextureAddressV1::Repeat)) return false;
    if (asset.nativePackedTerrainNormalV1 && (!asset.nativePackedTerrainDetailV1 || asset.normalWrapU!=TextureAddressV1::Repeat || asset.normalWrapV!=TextureAddressV1::Repeat)) return false;
    if (asset.nativePackedTerrainPortableFilterV1 && (!asset.nativePackedTerrainNormalV1 || asset.normalMap.width!=2048 || asset.normalMap.height!=2048 || asset.metallicRoughness.width!=2048 || asset.metallicRoughness.height!=2048)) return false;
    if (asset.nativePackedTerrainAdaptiveFilterV1 && !asset.nativePackedTerrainPortableFilterV1) return false;
    if (!std::isfinite(asset.alphaCutoff) ||
        asset.alphaCutoff<0.0f || asset.alphaCutoff>1.0f) return false;
    for (float value:asset.emissiveFactor)
        if (!std::isfinite(value) || value<0.0f || value>1.0f) return false;
    if (!ValidateMaterialImageRgba8V1(asset.baseColor) ||
        !ValidateMaterialImageRgba8V1(asset.metallicRoughness) ||
        !ValidateMaterialImageRgba8V1(asset.normalMap) ||
        !ValidateMaterialImageRgba8V1(asset.emissive)) return false;
    if (asset.metallicRoughness.width &&
        asset.metallicRoughness.encoding!=ColorEncodingV1::Linear) return false;
    if (asset.normalMap.width &&
        asset.normalMap.encoding!=ColorEncodingV1::Linear) return false;
    return !asset.emissive.width ||
        asset.emissive.encoding==ColorEncodingV1::SRGB;
}


// A deliberately bounded depth-only shadow classification. All-zero and
// all-one alpha textures stay constant under the existing linear alpha mip
// and sampler policy. Do not approximate a spatially varying cutout.
enum class ShadowMaskCoverageV1 : std::uint8_t { Unresolved, Full, Empty };
inline ShadowMaskCoverageV1 ClassifyShadowMaskCoverageV1(
    const MaterialAssetV1& material) noexcept {
    using C=ShadowMaskCoverageV1;
    if(material.alphaMode==AlphaModeV1::Opaque)return C::Full;
    if(material.alphaMode!=AlphaModeV1::Mask||!ValidateMaterialAssetV1(material))return C::Unresolved;
    const float factor=material.baseColorFactor[3],cutoff=material.alphaCutoff;
    if(cutoff==0.f)return C::Full; // shader discards strictly below cutoff
    if(factor==0.f)return C::Empty;
    // Ordinary textured draws only; missing textures remain unsupported by
    // the native shadow material path even if a CPU sample would be white.
    const auto& bytes=material.baseColor.rgba;
    if(bytes.empty())return C::Unresolved;
    bool allZero=true,allOne=true;
    for(std::size_t i=3;i<bytes.size();i+=4){
        allZero&=bytes[i]==0;allOne&=bytes[i]==255;
        if(!allZero&&!allOne)break;
    }
    if(allZero)return C::Empty;
    if(allOne)return factor>=cutoff?C::Full:C::Empty;
    return C::Unresolved;
}

inline float SrgbUnormToLinearV1(std::uint8_t value) noexcept {
    // Evaluate the original float transfer once per byte value, on the
    // current platform. This keeps its rounding and removes per-texel pow.
    static const auto decoded=[] {
        std::array<float,256> values{};
        for (unsigned i=0;i<values.size();++i) {
            const float s=static_cast<float>(i)/255.0f;
            values[i]=s<=0.04045f ? s/12.92f :
                std::pow((s+0.055f)/1.055f,2.4f);
        }
        return values;
    }();
    return decoded[value];
}
inline float DecodeMaterialChannelV1(std::uint8_t value,
                                     ColorEncodingV1 encoding) noexcept {
    return encoding==ColorEncodingV1::SRGB
        ? SrgbUnormToLinearV1(value)
        : static_cast<float>(value)/255.0f;
}

inline std::uint8_t EncodeMaterialChannelV1(
    float linear, ColorEncodingV1 encoding) noexcept {
    linear=std::clamp(linear,0.0f,1.0f);
    float encoded=linear;
    if (encoding==ColorEncodingV1::SRGB) {
        encoded=linear<=0.0031308f ? linear*12.92f :
            1.055f*std::pow(linear,1.0f/2.4f)-0.055f;
    }
    return static_cast<std::uint8_t>(std::lround(
        std::clamp(encoded,0.0f,1.0f)*255.0f));
}

// Independent rows preserve each pixel's original reduction order. Only
// large levels use up to four workers; browser builds stay cooperative.
template<class Row>
inline bool ForEachMaterialMipRowV1(std::uint32_t width,std::uint32_t height,
                                    unsigned workerLimit,Row&& row) {
#if !defined(BLACK_PLATFORM_WASM) && !defined(__EMSCRIPTEN__)
    const unsigned workers=(std::min)({4u,workerLimit,height});
    if (workers>1 && std::uint64_t(width)*height>=262144u) {
        std::array<std::jthread,3> threads;
        std::array<bool,4> good{true,true,true,true};
        auto run=[&](unsigned i) {
            const auto first=std::uint64_t(height)*i/workers;
            const auto last=std::uint64_t(height)*(i+1)/workers;
            for (auto y=first;y<last;++y)
                if (!row(static_cast<std::uint32_t>(y))) {good[i]=false;break;}
        };
        try {
            for (unsigned i=1;i<workers;++i)
                threads[i-1]=std::jthread([&,i]{run(i);});
        } catch (const std::system_error&) {
            // Complete existing workers before retrying all rows serially.
            for (auto& t:threads) if(t.joinable()) t.join();
            for (std::uint32_t y=0;y<height;++y) if(!row(y))return false;
            return true;
        }
        run(0);
        for (auto& t:threads) if(t.joinable()) t.join();
        return std::all_of(good.begin(),good.end(),[](bool ok){return ok;});
    }
#else
    (void)width;(void)workerLimit;
#endif
    for (std::uint32_t y=0;y<height;++y) if(!row(y))return false;
    return true;
}

// Deterministic authored-base-color mip policy. Every level is generated on
// the CPU so D3D12/Vulkan receive identical bytes. RGB is filtered in linear
// light and re-encoded to the source encoding; alpha is always linear. Area
// filtering covers the complete source footprint, including odd dimensions.
inline bool BuildMaterialMipChainRgba8V1(
    const MaterialImageRgba8V1& image,
    std::vector<MaterialMipLevelRgba8V1>& out,unsigned workerLimit=4) {
    if (!ValidateMaterialImageRgba8V1(image)) return false;
    if (!image.width) {
        std::vector<MaterialMipLevelRgba8V1>{}.swap(out);
        return true;
    }
    std::vector<MaterialMipLevelRgba8V1> levels;
    MaterialMipLevelRgba8V1 base{};
    base.width=image.width;
    base.height=image.height;
    base.rgba=image.rgba;
    levels.push_back(std::move(base));
    while (levels.back().width>1u || levels.back().height>1u) {
        const auto& src=levels.back();
        MaterialMipLevelRgba8V1 dst{};
        dst.width=(std::max)(1u,src.width>>1u);
        dst.height=(std::max)(1u,src.height>>1u);
        dst.rgba.resize(static_cast<std::size_t>(dst.width)*dst.height*4u);
        const double scaleX=static_cast<double>(src.width)/dst.width;
        const double scaleY=static_cast<double>(src.height)/dst.height;
        if (!ForEachMaterialMipRowV1(dst.width,dst.height,workerLimit,[&](std::uint32_t y) {
            const double y0=y*scaleY;
            const double y1=(y+1u)*scaleY;
            const std::uint32_t sy0=static_cast<std::uint32_t>(std::floor(y0));
            const std::uint32_t sy1=(std::min)(src.height,
                static_cast<std::uint32_t>(std::ceil(y1)));
            for (std::uint32_t x=0;x<dst.width;++x) {
                const double x0=x*scaleX;
                const double x1=(x+1u)*scaleX;
                const std::uint32_t sx0=static_cast<std::uint32_t>(std::floor(x0));
                const std::uint32_t sx1=(std::min)(src.width,
                    static_cast<std::uint32_t>(std::ceil(x1)));
                double sum[4]={0,0,0,0};
                double totalWeight=0.0;
                for (std::uint32_t sy=sy0;sy<sy1;++sy) {
                    const double wy=(std::max)(0.0,
                        (std::min)(y1,static_cast<double>(sy+1u))-
                        (std::max)(y0,static_cast<double>(sy)));
                    for (std::uint32_t sx=sx0;sx<sx1;++sx) {
                        const double wx=(std::max)(0.0,
                            (std::min)(x1,static_cast<double>(sx+1u))-
                            (std::max)(x0,static_cast<double>(sx)));
                        const double weight=wx*wy;
                        const std::size_t at=(static_cast<std::size_t>(sy)*src.width+sx)*4u;
                        for (std::uint32_t ch=0;ch<3;++ch)
                            sum[ch]+=DecodeMaterialChannelV1(src.rgba[at+ch],image.encoding)*weight;
                        sum[3]+=(static_cast<double>(src.rgba[at+3])/255.0)*weight;
                        totalWeight+=weight;
                    }
                }
                if (!(totalWeight>0.0)) return false;
                const std::size_t outAt=(static_cast<std::size_t>(y)*dst.width+x)*4u;
                for (std::uint32_t ch=0;ch<3;++ch)
                    dst.rgba[outAt+ch]=EncodeMaterialChannelV1(
                        static_cast<float>(sum[ch]/totalWeight),image.encoding);
                dst.rgba[outAt+3]=static_cast<std::uint8_t>(std::lround(
                    std::clamp(sum[3]/totalWeight,0.0,1.0)*255.0));
            }
            return true;
        })) return false;
        levels.push_back(std::move(dst));
    }
    out.swap(levels);
    return true;
}

// H1.0D.3 deterministic tangent-space normal-map mip policy. Base level bytes
// remain authored; generated levels decode RGB from [0,1] to [-1,1],
// normalize each contributing direction, area-average the vectors, then
// renormalize before re-encoding. Degenerate vectors/fully cancelling
// footprints fall back to +Z. Alpha remains an ordinary linear scalar.
inline bool BuildNormalMapMipChainRgba8V1(
    const MaterialImageRgba8V1& image,
    std::vector<MaterialMipLevelRgba8V1>& out,unsigned workerLimit=4) {
    if (!ValidateMaterialImageRgba8V1(image) ||
        image.encoding!=ColorEncodingV1::Linear) return false;
    if (!image.width) {
        std::vector<MaterialMipLevelRgba8V1>{}.swap(out);
        return true;
    }
    std::vector<MaterialMipLevelRgba8V1> levels;
    levels.push_back({image.width,image.height,image.rgba});
    while (levels.back().width>1u || levels.back().height>1u) {
        const auto& src=levels.back();
        MaterialMipLevelRgba8V1 dst{};
        dst.width=(std::max)(1u,src.width>>1u);
        dst.height=(std::max)(1u,src.height>>1u);
        dst.rgba.resize(static_cast<std::size_t>(dst.width)*dst.height*4u);
        const double scaleX=static_cast<double>(src.width)/dst.width;
        const double scaleY=static_cast<double>(src.height)/dst.height;
        if (!ForEachMaterialMipRowV1(dst.width,dst.height,workerLimit,[&](std::uint32_t y) {
            const double y0=y*scaleY,y1=(y+1u)*scaleY;
            const auto sy0=static_cast<std::uint32_t>(std::floor(y0));
            const auto sy1=(std::min)(src.height,
                static_cast<std::uint32_t>(std::ceil(y1)));
            for (std::uint32_t x=0;x<dst.width;++x) {
                const double x0=x*scaleX,x1=(x+1u)*scaleX;
                const auto sx0=static_cast<std::uint32_t>(std::floor(x0));
                const auto sx1=(std::min)(src.width,
                    static_cast<std::uint32_t>(std::ceil(x1)));
                double sumX=0,sumY=0,sumZ=0,sumA=0,totalWeight=0;
                for (std::uint32_t sy=sy0;sy<sy1;++sy) {
                    const double wy=(std::max)(0.0,
                        (std::min)(y1,double(sy+1u))-
                        (std::max)(y0,double(sy)));
                    for (std::uint32_t sx=sx0;sx<sx1;++sx) {
                        const double wx=(std::max)(0.0,
                            (std::min)(x1,double(sx+1u))-
                            (std::max)(x0,double(sx)));
                        const double weight=wx*wy;
                        const auto at=(static_cast<std::size_t>(sy)*src.width+sx)*4u;
                        double nx=double(src.rgba[at])/127.5-1.0;
                        double ny=double(src.rgba[at+1])/127.5-1.0;
                        double nz=double(src.rgba[at+2])/127.5-1.0;
                        const double length=std::sqrt(nx*nx+ny*ny+nz*nz); // bounded decoded components
                        if (length>1.0e-12 && std::isfinite(length)) {
                            nx/=length; ny/=length; nz/=length;
                        } else {
                            nx=0; ny=0; nz=1;
                        }
                        sumX+=nx*weight; sumY+=ny*weight; sumZ+=nz*weight;
                        sumA+=(double(src.rgba[at+3])/255.0)*weight;
                        totalWeight+=weight;
                    }
                }
                if (!(totalWeight>0.0)) return false;
                double length=std::hypot(sumX,std::hypot(sumY,sumZ));
                if (length>1.0e-12 && std::isfinite(length)) {
                    sumX/=length; sumY/=length; sumZ/=length;
                } else {
                    sumX=0; sumY=0; sumZ=1;
                }
                const auto encode=[](double v) {
                    return static_cast<std::uint8_t>(std::lround(
                        std::clamp(v*0.5+0.5,0.0,1.0)*255.0));
                };
                const auto outAt=(static_cast<std::size_t>(y)*dst.width+x)*4u;
                dst.rgba[outAt]=encode(sumX);
                dst.rgba[outAt+1]=encode(sumY);
                dst.rgba[outAt+2]=encode(sumZ);
                dst.rgba[outAt+3]=static_cast<std::uint8_t>(std::lround(
                    std::clamp(sumA/totalWeight,0.0,1.0)*255.0));
            }
            return true;
        })) return false;
        levels.push_back(std::move(dst));
    }
    out.swap(levels);
    return true;
}

// CPU reference uses GPU-style bilinear filtering in LINEAR light.
// For an SRGB image, the transfer function is applied to each texel
// BEFORE filtering. Alpha is always linear regardless of RGB encoding.
// Normal UV (0,0) maps to the top-left texel center after addressing.
inline bool SampleMaterialImageLinearV1(
    const MaterialAssetV1& material,
    float u,float v,std::array<float,4>& out) noexcept {
    if (!ValidateMaterialAssetV1(material) ||
        !std::isfinite(u) || !std::isfinite(v) ||
        std::abs(u)>1.0e6f || std::abs(v)>1.0e6f) return false;
    std::array<float,4> sampled{1,1,1,1};
    const auto& image=material.baseColor;
    if (image.width) {
        const auto coordinate=[](float uv,TextureAddressV1 address)->float {
            if (address==TextureAddressV1::Repeat)
                return uv-std::floor(uv);
            return std::clamp(uv,0.0f,1.0f);
        };
        const float fx=coordinate(u,material.wrapU)*image.width-.5f;
        const float fy=coordinate(v,material.wrapV)*image.height-.5f;
        const auto addressIndex=[](std::int64_t index,std::uint32_t size,
                                   TextureAddressV1 mode)->std::uint32_t {
            if (mode==TextureAddressV1::Clamp)
                return static_cast<std::uint32_t>(
                    std::clamp<std::int64_t>(index,0,
                        static_cast<std::int64_t>(size)-1));
            auto mod=index%static_cast<std::int64_t>(size);
            if (mod<0) mod+=size;
            return static_cast<std::uint32_t>(mod);
        };
        const auto x0=static_cast<std::int64_t>(std::floor(fx));
        const auto y0=static_cast<std::int64_t>(std::floor(fy));
        const float tx=fx-static_cast<float>(x0);
        const float ty=fy-static_cast<float>(y0);
        for (int ch=0;ch<4;++ch) {
            const auto texel=[&](std::int64_t x,std::int64_t y) {
                const std::uint32_t px=addressIndex(x,image.width,material.wrapU);
                const std::uint32_t py=addressIndex(y,image.height,material.wrapV);
                const auto byte=image.rgba[
                    (static_cast<std::size_t>(py)*image.width+px)*4u+ch];
                return ch==3 ? static_cast<float>(byte)/255.0f :
                    DecodeMaterialChannelV1(byte,image.encoding);
            };
            const float top=texel(x0,y0)*(1.0f-tx)+texel(x0+1,y0)*tx;
            const float bottom=texel(x0,y0+1)*(1.0f-tx)+texel(x0+1,y0+1)*tx;
            sampled[ch]=top*(1.0f-ty)+bottom*ty;
        }
    }
    for (std::size_t ch=0;ch<4;++ch)
        sampled[ch]*=material.baseColorFactor[ch];
    out=sampled;
    return true;
}

} // namespace black::horizon
