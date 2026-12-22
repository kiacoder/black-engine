#include "geometry_cache.h"
#include "geometry_cache_frame_codec.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <fstream>
#include <limits>
#include <type_traits>
namespace black {
namespace {
constexpr std::array<std::uint8_t,8> Magic={'B','L','A','C','K','G','E','O'};
constexpr std::size_t Header=24,Prefix=8,Record=16;
bool Fail(std::string& e,const char* why){e=why;return false;}
bool OriginOk(GeometryCacheOriginV1 o) noexcept {
    return static_cast<std::uint32_t>(o)<=static_cast<std::uint32_t>(GeometryCacheOriginV1::AlembicBridge);
}
bool TimeOk(double x) noexcept {return std::isfinite(x)&&std::abs(x)<=1e9;}
template<class T> void Put(std::span<std::uint8_t> b,std::size_t pos,T x) {
    static_assert(std::is_unsigned_v<T>);
    for(std::size_t i=0;i<sizeof(T);++i)b[pos+i]=static_cast<std::uint8_t>(x>>(8u*i));
}
template<class T> T Get(std::span<const std::uint8_t> b,std::size_t p) {
    static_assert(std::is_unsigned_v<T>);
    T x=0;for(std::size_t i=0;i<sizeof(T);++i)x|=T(b[p+i])<<(i*8u);
    return x;
}
// Compare the entire immutable material input rather than pointer identity:
// cache decode creates new shared_ptr owners even for byte-identical images.
bool SameImage(const horizon::MaterialImageRgba8V1& a,const horizon::MaterialImageRgba8V1& b) {
    return a.width==b.width&&a.height==b.height&&a.encoding==b.encoding&&a.rgba==b.rgba;
}
bool SameMaterial(const std::shared_ptr<const horizon::MaterialAssetV1>& x,
                  const std::shared_ptr<const horizon::MaterialAssetV1>& y) {
    if(!x||!y)return bool(x)==bool(y);
    const auto& a=*x;const auto& b=*y;
    return a.baseColorFactor==b.baseColorFactor&&a.metallicFactor==b.metallicFactor&&
        a.roughnessFactor==b.roughnessFactor&&a.wrapU==b.wrapU&&a.wrapV==b.wrapV&&
        SameImage(a.baseColor,b.baseColor)&&a.metallicRoughnessWrapU==b.metallicRoughnessWrapU&&
        a.metallicRoughnessWrapV==b.metallicRoughnessWrapV&&SameImage(a.metallicRoughness,b.metallicRoughness)&&
        a.normalWrapU==b.normalWrapU&&a.normalWrapV==b.normalWrapV&&a.normalScale==b.normalScale&&
        SameImage(a.normalMap,b.normalMap)&&a.emissiveFactor==b.emissiveFactor&&
        a.emissiveWrapU==b.emissiveWrapU&&a.emissiveWrapV==b.emissiveWrapV&&SameImage(a.emissive,b.emissive)&&
        a.alphaMode==b.alphaMode&&a.alphaCutoff==b.alphaCutoff&&a.doubleSided==b.doubleSided&&
        a.bakedVertexOcclusionV1==b.bakedVertexOcclusionV1&&a.nativeThinGlassV1==b.nativeThinGlassV1&&
        a.nativePackedTerrainDetailV1==b.nativePackedTerrainDetailV1&&
        a.nativePackedTerrainNormalV1==b.nativePackedTerrainNormalV1&&
        a.nativePackedTerrainPortableFilterV1==b.nativePackedTerrainPortableFilterV1&&
        a.nativePackedTerrainAdaptiveFilterV1==b.nativePackedTerrainAdaptiveFilterV1;
}
bool SameIdentity(const ImportedStaticPart& left,const ImportedStaticPart& right) {
    const auto& a=left.mesh;const auto& b=right.mesh;
    if(left.name!=right.name||a.vertices.size()!=b.vertices.size()||a.indices!=b.indices||
       a.normals.size()!=b.normals.size()||a.tangents.size()!=b.tangents.size()||
       a.texcoords0!=b.texcoords0||a.triangleMaterialIds!=b.triangleMaterialIds||
       a.pbrMetallic!=b.pbrMetallic||a.pbrRoughness!=b.pbrRoughness||
       !SameMaterial(a.material,b.material)||
       (!a.tangents.empty()&&a.normals.empty()))return false;
    for(std::size_t i=0;i<a.vertices.size();++i)
        for(unsigned j=0;j<3;++j)if(a.vertices[i].color[j]!=b.vertices[i].color[j])return false;
    for(std::size_t i=0;i<a.tangents.size();++i)
        if(a.tangents[i][3]!=b.tangents[i][3]||
           (a.tangents[i][3]!=1.f&&a.tangents[i][3]!=-1.f))return false;
    return true;
}
using Direction=std::array<double,3>;
bool Normalize(Direction& v) {
    const auto norm=std::hypot(v[0],v[1],v[2]);
    if(!std::isfinite(norm)||norm<=1e-10)return false;
    for(auto& q:v)q/=norm;
    return true;
}
template<class T> bool BlendDirection(const T& a,const T& b,double t,Direction& out) {
    Direction x{a[0],a[1],a[2]},y{b[0],b[1],b[2]};
    if(!Normalize(x)||!Normalize(y))return false;
    // Do not guess rotation axes for opposite directions.
    const auto dot=x[0]*y[0]+x[1]*y[1]+x[2]*y[2];
    if(dot<=-0.999999)return false;
    for(unsigned j=0;j<3;++j)out[j]=(1.-t)*x[j]+t*y[j];
    return Normalize(out);
}
bool BlendParts(std::span<ImportedStaticPart> left,std::span<const ImportedStaticPart> right,double t) {
    if(left.size()!=right.size())return false;
    // Require identical part ordering, not a heuristic nearest-name match.
    for(std::size_t p=0;p<left.size();++p)if(!SameIdentity(left[p],right[p]))return false;
    for(std::size_t p=0;p<left.size();++p){
        auto& a=left[p].mesh;const auto& b=right[p].mesh;
        for(std::size_t i=0;i<a.vertices.size();++i){
            for(unsigned j=0;j<3;++j){
                const auto n=(1.-t)*double(a.vertices[i].position[j])+t*double(b.vertices[i].position[j]);
                if(!std::isfinite(n)||std::abs(n)>std::numeric_limits<float>::max())return false;
                a.vertices[i].position[j]=static_cast<float>(n);
            }
            if(!a.normals.empty()){
                Direction n{};
                if(!BlendDirection(a.normals[i],b.normals[i],t,n))return false;
                for(unsigned j=0;j<3;++j)a.normals[i][j]=static_cast<float>(n[j]);
                if(!a.tangents.empty()){
                    Direction tangent{};
                    if(!BlendDirection(a.tangents[i],b.tangents[i],t,tangent))return false;
                    // Reproject to orthogonal tangent basis after direction blend.
                    const auto dot=tangent[0]*n[0]+tangent[1]*n[1]+tangent[2]*n[2];
                    for(unsigned j=0;j<3;++j)tangent[j]-=dot*n[j];
                    if(!Normalize(tangent))return false;
                    for(unsigned j=0;j<3;++j)a.tangents[i][j]=static_cast<float>(tangent[j]);
                }
            }
        }
        if(!ValidateMeshAttributeStreams(a))return false;
    }
    return true;
}
bool ExtensionOk(const std::filesystem::path& path) {
    auto ext=path.extension().wstring();
    for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c+L'a'-L'A');
    return ext==L".bgcache";
}
}
const char* GeometryCacheInterpolationNameV1(GeometryCacheInterpolationV1 value) noexcept {
    switch(value) {
        case GeometryCacheInterpolationV1::ExactAuthored:return "exact-authored";
        case GeometryCacheInterpolationV1::Linear:return "linear-index-correspondence";
        case GeometryCacheInterpolationV1::IncompatibleHold:return "incompatible-previous-hold";
    }
    return "invalid";
}
const char* GeometryCacheOriginNameV1(GeometryCacheOriginV1 value) noexcept {
    switch(value) {
        case GeometryCacheOriginV1::ExplicitSamples:return "explicit static samples";
        case GeometryCacheOriginV1::OpenUsdSdkBridge:return "OpenUSD SDK bridge samples";
        case GeometryCacheOriginV1::AlembicNative:return "native Alembic SDK samples";
        case GeometryCacheOriginV1::AlembicBridge:return "Alembic external bridge samples";
    }
    return "invalid";
}
bool GeometryCacheBuilderV1::Append(double seconds,std::span<const ImportedStaticPart> parts,std::string& error) {
    try {
        if(!OriginOk(origin_)||!TimeOk(seconds)||frames_.size()>=kGeometryCacheMaxFramesV1||
           (!frames_.empty()&&(seconds<=frames_.back().seconds||seconds-frames_.front().seconds>3600.)))
            return Fail(error,"Invalid cache origin, time or sample count");
        Encoded draft;draft.seconds=seconds;
        if(!detail::EncodeCacheFramePartsV1(parts,draft.bytes,error))return false;
        const auto limit=kGeometryCacheMaxBytesV1-Header-Prefix;
        if(byteCount_>limit||Record>limit-byteCount_||draft.bytes.size()>limit-byteCount_-Record)
            return Fail(error,"Geometry cache byte budget exceeded");
        const auto add=Record+draft.bytes.size();
        frames_.push_back(std::move(draft));byteCount_+=add;
        error.clear();return true;
    } catch(const std::exception&) {return Fail(error,"Geometry cache append allocation failure");}
}
bool GeometryCacheBuilderV1::Save(const std::filesystem::path& path,std::string& error) const {
    try {
        if(!ExtensionOk(path)||frames_.empty()||!OriginOk(origin_))return Fail(error,"Cache save requires .bgcache and valid frames");
        if(byteCount_>kGeometryCacheMaxBytesV1-Header-Prefix)return Fail(error,"Cache save byte budget exceeded");
        // Pre-size once and write verified offsets: no transient reallocations or
        // duplicate payload vector. This is also portable on GCC's strict optimizer.
        const auto length=Prefix+byteCount_;
        std::vector<std::uint8_t> bytes(Header+length);
        std::copy(Magic.begin(),Magic.end(),bytes.begin());
        Put<std::uint32_t>(bytes,8,1u);Put<std::uint64_t>(bytes,12,length);
        Put<std::uint32_t>(bytes,Header,static_cast<std::uint32_t>(origin_));
        Put<std::uint32_t>(bytes,Header+4,static_cast<std::uint32_t>(frames_.size()));
        std::size_t offset=Header+Prefix;
        for(const auto& frame:frames_) {
            if(Record>bytes.size()-offset||frame.bytes.size()>bytes.size()-offset-Record)
                return Fail(error,"Cache save extent mismatch");
            Put<std::uint64_t>(bytes,offset,std::bit_cast<std::uint64_t>(frame.seconds));
            Put<std::uint64_t>(bytes,offset+8,frame.bytes.size());offset+=Record;
            std::copy(frame.bytes.begin(),frame.bytes.end(),bytes.begin()+static_cast<std::ptrdiff_t>(offset));
            offset+=frame.bytes.size();
        }
        if(offset!=bytes.size())return Fail(error,"Cache save length mismatch");
        Put<std::uint32_t>(bytes,20,detail::CacheCrc32V1(std::span<const std::uint8_t>(bytes).subspan(Header)));
        return detail::SaveCacheBytesAtomicV1(path,bytes,error);
    } catch(const std::exception&) {return Fail(error,"Geometry cache save allocation or filesystem failure");}
}
bool SaveGeometryCacheV1(const std::filesystem::path& path,std::span<const GeometryCacheFrameV1> frames,
    std::string& error,GeometryCacheOriginV1 origin) {
    GeometryCacheBuilderV1 builder(origin);
    for(const auto& f:frames)if(!builder.Append(f.seconds,f.parts,error))return false;
    return builder.Save(path,error);
}
struct GeometryCacheSourceV1::Impl {
    struct Extent {std::size_t offset=0,size=0;};
    GeometryCacheOriginV1 origin=GeometryCacheOriginV1::ExplicitSamples;
    std::vector<std::uint8_t> bytes;
    std::vector<Extent> frameSpans;
    std::vector<GeometryCacheSampleV1> samples;
};
bool GeometryCacheSourceV1::Load(const std::filesystem::path& path,std::string& error) {
    try {
        if(!ExtensionOk(path))return Fail(error,"Geometry cache load requires .bgcache");
        const auto size=std::filesystem::file_size(path);
        if(size<Header+Prefix+Record||size>kGeometryCacheMaxBytesV1)return Fail(error,"Cache file size outside bounds");
        auto draft=std::make_shared<Impl>();draft->bytes.resize(static_cast<std::size_t>(size));
        std::ifstream in(path,std::ios::binary);
        if(!in.read(reinterpret_cast<char*>(draft->bytes.data()),static_cast<std::streamsize>(size))||
           in.peek()!=std::char_traits<char>::eof())return Fail(error,"Geometry cache read failed");
        const std::span<const std::uint8_t> bytes(draft->bytes);
        if(!std::equal(Magic.begin(),Magic.end(),bytes.begin())||Get<std::uint32_t>(bytes,8)!=1u||
           Get<std::uint64_t>(bytes,12)!=bytes.size()-Header||
           Get<std::uint32_t>(bytes,20)!=detail::CacheCrc32V1(bytes.subspan(Header)))
            return Fail(error,"Cache magic/version/length/CRC mismatch");
        draft->origin=static_cast<GeometryCacheOriginV1>(Get<std::uint32_t>(bytes,Header));
        const auto count=Get<std::uint32_t>(bytes,Header+4);
        if(!OriginOk(draft->origin)||count==0||count>kGeometryCacheMaxFramesV1||
           count>(bytes.size()-Header-Prefix)/Record)
            return Fail(error,"Cache frame table outside bounds");
        draft->samples.reserve(count);draft->frameSpans.reserve(count);
        std::size_t offset=Header+Prefix;
        for(std::uint32_t i=0;i<count;++i) {
            if(Record>bytes.size()-offset)return Fail(error,"Truncated cache sample record");
            const auto time=std::bit_cast<double>(Get<std::uint64_t>(bytes,offset));
            const auto length=Get<std::uint64_t>(bytes,offset+8);offset+=Record;
            if(!TimeOk(time)||length==0||length>bytes.size()-offset||
               (i&&(time<=draft->samples.back().seconds||time-draft->samples.front().seconds>3600.)))
                return Fail(error,"Invalid cache sample time or payload extent");
            const auto n=static_cast<std::size_t>(length);
            std::vector<ImportedStaticPart> parts;
            if(!detail::DecodeCacheFramePartsV1(bytes.subspan(offset,n),parts,error))return false;
            GeometryCacheSampleV1 sample;sample.seconds=time;sample.partCount=parts.size();
            sample.low.fill(std::numeric_limits<float>::max());sample.high.fill(-std::numeric_limits<float>::max());
            for(const auto& p:parts){
                sample.vertexCount+=p.mesh.vertices.size();sample.triangleCount+=p.mesh.indices.size()/3u;
                for(const auto& v:p.mesh.vertices)for(std::size_t k=0;k<3;++k){
                    sample.low[k]=(std::min)(sample.low[k],v.position[k]);
                    sample.high[k]=(std::max)(sample.high[k],v.position[k]);
                }
            }
            draft->samples.push_back(sample);draft->frameSpans.push_back({offset,n});offset+=n;
        }
        if(offset!=bytes.size())return Fail(error,"Trailing geometry cache data");
        impl_=std::move(draft);error.clear();return true;
    } catch(const std::exception&) {return Fail(error,"Geometry cache read filesystem or allocation failure");}
}
const std::vector<GeometryCacheSampleV1>& GeometryCacheSourceV1::Samples() const noexcept {
    static const std::vector<GeometryCacheSampleV1> empty;
    return impl_?impl_->samples:empty;
}
GeometryCacheOriginV1 GeometryCacheSourceV1::Origin() const noexcept {
    return impl_?impl_->origin:GeometryCacheOriginV1::ExplicitSamples;
}
bool GeometryCacheSourceV1::SampleFrame(std::size_t frame,std::vector<ImportedStaticPart>& output,std::string& error) const {
    if(!impl_||frame>=impl_->frameSpans.size())return Fail(error,"Cache frame out of bounds");
    const auto extent=impl_->frameSpans[frame];
    return detail::DecodeCacheFramePartsV1(std::span<const std::uint8_t>(impl_->bytes).subspan(extent.offset,extent.size),output,error);
}
bool GeometryCacheSourceV1::Sample(double seconds,std::vector<ImportedStaticPart>& output,std::string& error) const {
    if(!impl_||!TimeOk(seconds)||seconds<impl_->samples.front().seconds||seconds>impl_->samples.back().seconds)
        return Fail(error,"Time outside cache samples");
    const auto it=std::upper_bound(impl_->samples.begin(),impl_->samples.end(),seconds,
        [](double value,const GeometryCacheSampleV1& s){return value<s.seconds;});
    return SampleFrame(static_cast<std::size_t>((it-impl_->samples.begin())-1),output,error);
}
bool GeometryCacheSourceV1::SampleInterpolated(double seconds,std::vector<ImportedStaticPart>& output,
    GeometryCacheInterpolationV1& result,std::string& error) const {
    try {
        if(!impl_||!TimeOk(seconds)||seconds<impl_->samples.front().seconds||seconds>impl_->samples.back().seconds)
            return Fail(error,"Time outside cache samples");
        const auto it=std::lower_bound(impl_->samples.begin(),impl_->samples.end(),seconds,
            [](const GeometryCacheSampleV1& s,double value){return s.seconds<value;});
        const auto hi=static_cast<std::size_t>(it-impl_->samples.begin());
        std::vector<ImportedStaticPart> left;
        if(it!=impl_->samples.end()&&it->seconds==seconds) {
            if(!SampleFrame(hi,left,error))return false;
            output=std::move(left);result=GeometryCacheInterpolationV1::ExactAuthored;
            return true;
        }
        if(hi==0||hi>=impl_->samples.size())return Fail(error,"No cache interpolation bracket");
        if(!SampleFrame(hi-1,left,error))return false;
        std::vector<ImportedStaticPart> right;
        if(!SampleFrame(hi,right,error))return false;
        const double alpha=(seconds-impl_->samples[hi-1].seconds)/
                           (impl_->samples[hi].seconds-impl_->samples[hi-1].seconds);
        if(!std::isfinite(alpha)||alpha<0.||alpha>1.)return Fail(error,"Invalid cache interpolation fraction");
        // Mutate only a local draft; any incompatible attribute or direction
        // restores the entire authored previous frame, never a partial blend.
        if(BlendParts(left,right,alpha)) {
            output=std::move(left);result=GeometryCacheInterpolationV1::Linear;
        } else {
            if(!SampleFrame(hi-1,left,error))return false;
            output=std::move(left);result=GeometryCacheInterpolationV1::IncompatibleHold;
        }
        error.clear();return true;
    } catch(const std::exception&) {return Fail(error,"Geometry cache interpolation allocation failure");}
}
}
