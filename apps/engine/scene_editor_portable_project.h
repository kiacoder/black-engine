#pragma once
#include "scene_editor_document.h"
#include <cstring>

namespace black::app::document::portable {
inline constexpr std::size_t kMaxProjectBytes=512u*1024u*1024u;
inline constexpr std::string_view kMagicV1="BLACK_EDITOR_PROJECT_V1\n";
inline constexpr std::string_view kMagicV2="BLACK_EDITOR_PROJECT_V2\n";
inline constexpr std::string_view kMagic="BLACK_EDITOR_PROJECT_V3\n";
inline constexpr std::string_view kMagicV4="BLACK_EDITOR_PROJECT_V4\n";
inline constexpr std::string_view kMagicV5="BLACK_EDITOR_PROJECT_V5\n";
inline constexpr std::uint32_t kChunkBytes=1024u*1024u;
inline constexpr std::size_t kMaxChunks=(kMaxProjectBytes+kChunkBytes-1)/kChunkBytes;
inline constexpr std::size_t kChunkEntryBytes=36;
inline constexpr std::size_t kMaxProjectFileBytes=kMaxProjectBytes+kMagic.size()+24+kMaxChunks*kChunkEntryBytes;
inline constexpr std::size_t kMaxWeatherBytes=32768;
enum class ProjectFormatVersion : std::uint8_t { LegacyV1=1, CurrentV2=2, CurrentV3=3, CurrentV4=4, CurrentV5=5 };
struct AssetRecord {
    std::uint32_t id=0; // stable catalog-local source ID; zero is reserved
    std::uint64_t contentKey=0; // compatibility fingerprint, NOT authentication
    std::wstring label; // display-only, never an external dependency lookup
    bool operator==(const AssetRecord&) const=default;
};
// Compact little-endian envelope for the existing reference document and its
// immutable catalog. No external paths or executable content are interpreted.
class Writer{
public:
    bool ok=true;std::string bytes;
    std::size_t Position()const noexcept{return bytes.size();}
    void Raw(const void* ptr,std::size_t n){
        if(!ok||n>kMaxProjectBytes-bytes.size()){ok=false;return;}
        if(n)bytes.append(static_cast<const char*>(ptr),n);
    }
    template<class T> void Scalar(const T& v){
        static_assert(std::is_arithmetic_v<T>||std::is_enum_v<T>);
        if constexpr(std::is_same_v<T,bool>){const std::uint8_t b=v?1:0;Raw(&b,1);}
        else Raw(&v,sizeof(v));
    }
    template<class T,std::size_t N> void Array(const std::array<T,N>& v){for(const auto& x:v)Scalar(x);}
    template<class T> void Vector(const std::vector<T>& v,std::size_t max){
        static_assert(std::is_trivially_copyable_v<T>);
        if(!ok||v.size()>max||v.size()>UINT32_MAX||v.size()>(kMaxProjectBytes-bytes.size())/sizeof(T)){ok=false;return;}
        Scalar(static_cast<std::uint32_t>(v.size()));Raw(v.data(),v.size()*sizeof(T));
    }
    void Text(std::string_view v,std::size_t max){
        if(v.size()>max||v.size()>UINT32_MAX){ok=false;return;}Scalar(static_cast<std::uint32_t>(v.size()));Raw(v.data(),v.size());
    }
};
class Reader{
    std::string_view bytes_;std::size_t pos_=0,base_=0;
public:
    bool ok=true;
    explicit Reader(std::string_view bytes,std::size_t base=0):bytes_(bytes),base_(base){}
    std::size_t Position()const noexcept{return base_+pos_;}
    std::size_t Remaining()const noexcept{return bytes_.size()-pos_;}
    void Raw(void* ptr,std::size_t n){
        if(!ok||n>Remaining()){ok=false;return;}
        if(n){std::memcpy(ptr,bytes_.data()+pos_,n);pos_+=n;}
    }
    template<class T> void Scalar(T& v){
        static_assert(std::is_arithmetic_v<T>||std::is_enum_v<T>);
        if constexpr(std::is_same_v<T,bool>){std::uint8_t b=0;Raw(&b,1);if(b>1)ok=false;v=b!=0;}
        else Raw(&v,sizeof(v));
    }
    template<class T,std::size_t N> void Array(std::array<T,N>& v){for(auto& x:v)Scalar(x);}
    template<class T> void Vector(std::vector<T>& v,std::size_t max){
        static_assert(std::is_trivially_copyable_v<T>);
        std::uint32_t n=0;Scalar(n);
        if(!ok||n>max||n>Remaining()/sizeof(T)){ok=false;return;}
        v.resize(n);Raw(v.data(),v.size()*sizeof(T));
    }
    void Text(std::string& v,std::size_t max){
        std::uint32_t n=0;Scalar(n);if(!ok||n>max||n>Remaining()){ok=false;return;}v.resize(n);Raw(v.data(),n);
    }
};
static_assert(std::endian::native==std::endian::little&&sizeof(float)==4&&sizeof(MeshVertex)==24);
static_assert(sizeof(MeshNormal)==12&&sizeof(MeshTangent)==16&&sizeof(MeshTexcoord)==8&&sizeof(MeshJointIndices)==8&&sizeof(MeshJointWeights)==16);
struct AssetSpan {
    std::uint32_t offset=0,length=0;
    bool operator==(const AssetSpan&)const=default;
};
struct IndexedMaterial {
    AssetSpan data;std::array<AssetSpan,4> textures{};
    bool operator==(const IndexedMaterial&)const=default;
};
struct IndexedMesh {
    AssetSpan data;std::uint32_t materialId=0; // 1-based; 0 means no material
    bool operator==(const IndexedMesh&)const=default;
};
struct SemanticIndex {
    std::vector<IndexedMaterial> materials;
    std::vector<IndexedMesh> meshes;
    std::vector<std::wstring> labels; // V5 only, one safe label per source
    bool operator==(const SemanticIndex&)const=default;
};
inline AssetSpan SpanAt(std::size_t start,std::size_t end){
    return {static_cast<std::uint32_t>(start),static_cast<std::uint32_t>(end-start)};
}
template<class Ar,class Image> void ImageFields(Ar& ar,Image& i){
    ar.Scalar(i.width);ar.Scalar(i.height);ar.Scalar(i.encoding);
    const auto expected=std::uint64_t(i.width)*i.height*4u;
    if(i.width>8192||i.height>8192||expected>64u*1024u*1024u){ar.ok=false;return;}
    ar.Vector(i.rgba,static_cast<std::size_t>(expected));
    if(!horizon::ValidateMaterialImageRgba8V1(i))ar.ok=false;
}
template<class Ar,class M> void MaterialFields(Ar& ar,M& m,IndexedMaterial* indexed=nullptr){
    const auto start=ar.Position();
    auto image=[&](auto& value,std::size_t slot){
        const auto begin=ar.Position();ImageFields(ar,value);
        if(indexed)indexed->textures[slot]=SpanAt(begin,ar.Position());
    };
    ar.Array(m.baseColorFactor);ar.Scalar(m.metallicFactor);ar.Scalar(m.roughnessFactor);
    ar.Scalar(m.wrapU);ar.Scalar(m.wrapV);image(m.baseColor,0);
    ar.Scalar(m.metallicRoughnessWrapU);ar.Scalar(m.metallicRoughnessWrapV);image(m.metallicRoughness,1);
    ar.Scalar(m.normalWrapU);ar.Scalar(m.normalWrapV);ar.Scalar(m.normalScale);image(m.normalMap,2);
    ar.Array(m.emissiveFactor);ar.Scalar(m.emissiveWrapU);ar.Scalar(m.emissiveWrapV);image(m.emissive,3);
    ar.Scalar(m.alphaMode);ar.Scalar(m.alphaCutoff);ar.Scalar(m.doubleSided);
    ar.Scalar(m.bakedVertexOcclusionV1);ar.Scalar(m.nativeThinGlassV1);
    ar.Scalar(m.nativePackedTerrainDetailV1);ar.Scalar(m.nativePackedTerrainNormalV1);
    ar.Scalar(m.nativePackedTerrainPortableFilterV1);ar.Scalar(m.nativePackedTerrainAdaptiveFilterV1);
    if(indexed)indexed->data=SpanAt(start,ar.Position());
}
template<class Ar,class M> void MeshFields(Ar& ar,M& m){
    ar.Vector(m.vertices,2'000'000);ar.Vector(m.indices,6'000'000);
    const auto n=m.vertices.size();
    ar.Vector(m.normals,n);ar.Vector(m.tangents,n);ar.Vector(m.texcoords0,n);
    ar.Vector(m.jointIndices,n);ar.Vector(m.jointWeights,n);ar.Vector(m.jointIndices1,n);ar.Vector(m.jointWeights1,n);
    ar.Vector(m.triangleMaterialIds,m.indices.size()/3);
    ar.Scalar(m.pbrMetallic);ar.Scalar(m.pbrRoughness);ar.Scalar(m.jointInverseTransposeNormals);ar.Scalar(m.dualQuaternionSkinning);
}
template<class Ar,class L> void LightingFields(Ar& ar,L& l){
    ar.Array(l.sun.directional.directionToLight);ar.Array(l.sun.directional.color);ar.Scalar(l.sun.directional.illuminanceLux);
    ar.Scalar(l.sun.angularDiameterRadians);ar.Scalar(l.sun.enabled);ar.Array(l.environment.ambientRadiance);
}
template<class Ar,class L> void LocalLightFields(Ar& ar,L& l){
    ar.Array(l.position);ar.Array(l.color);ar.Scalar(l.intensityCandela);ar.Scalar(l.radius);
    ar.Scalar(l.spot);ar.Array(l.direction);ar.Scalar(l.innerCos);ar.Scalar(l.outerCos);
}
template<class Ar,class A> void AtmosphereFields(Ar& ar,A& a){
    ar.Scalar(a.enabled);ar.Scalar(a.worldGroundY);
    auto& s=a.settings;ar.Scalar(s.planetRadiusMeters);ar.Scalar(s.atmosphereRadiusMeters);
    ar.Array(s.rayleighScatteringPerMeter);ar.Scalar(s.rayleighScaleHeightMeters);ar.Array(s.mieScatteringPerMeter);
    ar.Array(s.mieExtinctionPerMeter);ar.Scalar(s.mieScaleHeightMeters);ar.Scalar(s.miePhaseG);
    ar.Array(s.ozoneAbsorptionPerMeter);ar.Scalar(s.ozoneCenterHeightMeters);ar.Scalar(s.ozoneHalfWidthMeters);ar.Array(s.groundAlbedo);
}
inline std::uint64_t Digest(std::string_view bytes){Fingerprint f;f.Bytes(bytes.data(),bytes.size());return f.Value();}
inline bool IsChunkProject(std::string_view bytes)noexcept{return bytes.starts_with(kMagic)||bytes.starts_with(kMagicV4)||bytes.starts_with(kMagicV5);}
inline bool IsProject(std::string_view bytes)noexcept{return IsChunkProject(bytes)||bytes.starts_with(kMagicV2)||bytes.starts_with(kMagicV1);}
inline constexpr std::uint32_t kSemanticHeaderBytes=16;
inline constexpr std::size_t kMaxSemanticBytes=kSemanticHeaderBytes+kMaxVariants*(40u+12u);
static_assert(kMaxSemanticBytes<kChunkBytes);
inline constexpr std::size_t kMaxNamedSemanticBytes=kMaxSemanticBytes+kMaxVariants*(4u+96u*6u);
inline std::wstring SafeAssetLabel(std::wstring_view raw);
inline std::optional<std::string> EncodeSemanticIndex(const SemanticIndex& index,bool named=false){
    if(index.materials.size()>index.meshes.size()||index.meshes.size()>kMaxVariants)return {};
    if(named&&index.labels.size()!=index.meshes.size())return {};
    Writer w;w.Raw(named?"BESN":"BESI",4);
    w.Scalar(static_cast<std::uint32_t>(kSemanticHeaderBytes+40u*index.materials.size()+12u*index.meshes.size()));
    w.Scalar(static_cast<std::uint32_t>(index.materials.size()));w.Scalar(static_cast<std::uint32_t>(index.meshes.size()));
    auto span=[&](const AssetSpan& s){w.Scalar(s.offset);w.Scalar(s.length);};
    for(const auto& m:index.materials){span(m.data);for(const auto& t:m.textures)span(t);}
    for(const auto& m:index.meshes){span(m.data);w.Scalar(m.materialId);}
    if(named){
        for(const auto& label:index.labels){
            if(SafeAssetLabel(label)!=label)return {};
            const auto encoded=label.empty()?std::optional{std::string{}}:EncodeName(label);
            if(!encoded)return {};w.Text(*encoded,96u*6u);
        }
        if(!w.ok||w.bytes.size()>kMaxNamedSemanticBytes)return {};
        const auto size=static_cast<std::uint32_t>(w.bytes.size());std::memcpy(w.bytes.data()+4,&size,4);
    }
    if(!w.ok||w.bytes.size()>(named?kMaxNamedSemanticBytes:kMaxSemanticBytes))return {};
    return std::move(w.bytes);
}
struct SemanticDirectory {
    std::uint32_t prefixBytes=0;SemanticIndex index;
};
inline std::optional<SemanticDirectory> InspectSemanticDirectory(std::string_view prefix,std::uint64_t logicalBytes){
    try{
        const bool named=prefix.starts_with("BESN");
        if((!named&&!prefix.starts_with("BESI"))||prefix.size()<kSemanticHeaderBytes||logicalBytes>kMaxProjectBytes)return {};
        Reader r(prefix.substr(4));SemanticDirectory d;std::uint32_t nm=0,ns=0;
        r.Scalar(d.prefixBytes);r.Scalar(nm);r.Scalar(ns);
        const auto fixed=kSemanticHeaderBytes+40ull*nm+12ull*ns;
        if(!r.ok||nm>ns||ns>kMaxVariants||(named?(d.prefixBytes<fixed+4ull*ns||d.prefixBytes>fixed+(4ull+96u*6u)*ns):d.prefixBytes!=fixed)||
           d.prefixBytes>prefix.size()||logicalBytes<d.prefixBytes+kMagicV2.size()+8)return {};
        const auto payloadBytes=logicalBytes-d.prefixBytes-8;
        auto span=[&](AssetSpan& s){r.Scalar(s.offset);r.Scalar(s.length);};
        auto valid=[&](const AssetSpan& s){return s.offset>=kMagicV2.size()&&s.offset<=payloadBytes&&s.length&&s.length<=payloadBytes-s.offset;};
        auto end=[](const AssetSpan& s){return std::uint64_t(s.offset)+s.length;};
        std::uint64_t priorEnd=0;
        d.index.materials.resize(nm);d.index.meshes.resize(ns);
        for(auto& m:d.index.materials){
            span(m.data);if(!valid(m.data)||(priorEnd&&m.data.offset!=priorEnd))return {};
            std::uint64_t tEnd=m.data.offset;
            for(auto& t:m.textures){
                span(t);if(!valid(t)||t.offset<tEnd||end(t)>end(m.data)||t.length>64u*1024u*1024u+32u)return {};
                tEnd=end(t);
            }
            priorEnd=end(m.data);
        }
        for(auto& m:d.index.meshes){
            span(m.data);r.Scalar(m.materialId);
            if(!valid(m.data)||m.data.length<4||m.materialId>nm||(priorEnd&&m.data.offset!=priorEnd))return {};
            priorEnd=end(m.data);
        }
        if(named){
            Reader labels(prefix.substr(static_cast<std::size_t>(fixed),d.prefixBytes-static_cast<std::size_t>(fixed)));
            d.index.labels.reserve(ns);
            for(std::uint32_t i=0;i<ns;++i){
                std::string encoded;labels.Text(encoded,96u*6u);if(!labels.ok)return {};
                auto value=encoded.empty()?std::optional{std::wstring{}}:DecodeName(encoded);
                if(!value||SafeAssetLabel(*value)!=*value)return {};
                d.index.labels.push_back(std::move(*value));
            }
            if(labels.Remaining())return {};
        }
        return r.ok?std::optional{std::move(d)}:std::nullopt;
    }catch(const std::bad_alloc&){return {};}
}
// V3: independently checked 1 MiB raw ranges. Simple deterministic LZ
// byte grammar (literal runs and 16-bit backreferences), no external
// libraries, dictionaries, filesystem accesses or cross-chunk references.
// Use raw codec whenever compression is not beneficial.
enum class ChunkCodec : std::uint32_t { Raw=0, Lz=1 };
struct ChunkEntry {
    std::uint64_t offset=0; // relative to payload start
    std::uint32_t rawBytes=0,storedBytes=0;
    ChunkCodec codec=ChunkCodec::Raw;
    std::uint64_t storedDigest=0,rawDigest=0;
};
struct ChunkIndex {
    std::uint64_t decodedBytes=0;
    std::size_t payloadOffset=0;
    std::vector<ChunkEntry> entries;
};
template<class Ar,class E> void ChunkEntryFields(Ar& ar,E& e){
    ar.Scalar(e.offset);ar.Scalar(e.rawBytes);ar.Scalar(e.storedBytes);ar.Scalar(e.codec);ar.Scalar(e.storedDigest);ar.Scalar(e.rawDigest);
}
inline std::optional<std::string> CompressChunk(std::string_view input){
    if(input.empty()||input.size()>kChunkBytes)return {};
    constexpr std::uint32_t missing=UINT32_MAX;
    std::vector<std::uint32_t> last(65536,missing);
    std::string encoded;encoded.reserve(input.size());
    const auto key=[&](std::size_t at){std::uint32_t word=0;std::memcpy(&word,input.data()+at,4);return (word*2654435761u)>>16;};
    const auto flush=[&](std::size_t begin,std::size_t end){
        while(begin<end){const auto n=(std::min)(std::size_t{128},end-begin);encoded.push_back(static_cast<char>(n-1));encoded.append(input.substr(begin,n));begin+=n;}
    };
    std::size_t pos=0,literal=0;
    while(pos+4<=input.size()){
        const auto h=key(pos);const auto previous=last[h];last[h]=static_cast<std::uint32_t>(pos);
        std::size_t length=0;
        if(previous!=missing&&pos>previous&&pos-previous<=65535u&&
           std::memcmp(input.data()+previous,input.data()+pos,4)==0){
            length=4;const auto limit=(std::min)(std::size_t{131},input.size()-pos);
            while(length<limit&&input[previous+length]==input[pos+length])++length;
        }
        if(length>=4){
            flush(literal,pos);
            const auto distance=static_cast<std::uint16_t>(pos-previous);
            encoded.push_back(static_cast<char>(0x80u|static_cast<unsigned>(length-4)));
            encoded.push_back(static_cast<char>(distance&255u));encoded.push_back(static_cast<char>(distance>>8));
            // Seed nearby suffixes while keeping long matches cheap.
            pos+=length;literal=pos;
            for(std::size_t at=pos-3;at<pos&&at+4<=input.size();++at)last[key(at)]=static_cast<std::uint32_t>(at);
        }else ++pos;
        if(encoded.size()>=input.size())return {};
    }
    flush(literal,input.size());
    return encoded.size()<input.size()?std::optional{std::move(encoded)}:std::nullopt;
}
inline std::optional<std::string> DecompressChunk(std::string_view input,std::size_t expected){
    if(!expected||expected>kChunkBytes||input.empty()||input.size()>=expected)return {};
    std::string decoded(expected,'\0');std::size_t in=0,out=0;
    while(in<input.size()){
        const auto token=static_cast<unsigned char>(input[in++]);
        if(!(token&0x80u)){
            const std::size_t n=std::size_t(token)+1;
            if(n>input.size()-in||n>expected-out)return {};
            std::memcpy(decoded.data()+out,input.data()+in,n);in+=n;out+=n;
        }else{
            const std::size_t n=std::size_t(token&0x7fu)+4;
            if(input.size()-in<2||n>expected-out)return {};
            const std::size_t distance=static_cast<unsigned char>(input[in])|
                (std::size_t(static_cast<unsigned char>(input[in+1]))<<8);in+=2;
            if(!distance||distance>out)return {};
            if(distance>=n)std::memcpy(decoded.data()+out,decoded.data()+out-distance,n);
            else for(std::size_t j=0;j<n;++j)decoded[out+j]=decoded[out+j-distance];
            out+=n;
        }
    }
    return out==expected?std::optional{std::move(decoded)}:std::nullopt;
}
// Directory inspection needs only the header and directory bytes, not the payload.
inline std::optional<ChunkIndex> InspectChunkDirectory(std::string_view file,std::uint64_t fileBytes){
    try{
        if(!IsChunkProject(file)||fileBytes>kMaxProjectFileBytes||fileBytes<kMagic.size()+24||
           file.size()>fileBytes||file.size()<kMagic.size()+24)return {};
        Reader r(file.substr(kMagic.size()));ChunkIndex result;
        std::uint32_t size=0,count=0;r.Scalar(result.decodedBytes);r.Scalar(size);r.Scalar(count);
        if(!r.ok||!result.decodedBytes||result.decodedBytes>kMaxProjectBytes||size!=kChunkBytes||
           !count||count>kMaxChunks||count!=(result.decodedBytes+kChunkBytes-1)/kChunkBytes)return {};
        result.payloadOffset=kMagic.size()+24+std::size_t(count)*kChunkEntryBytes;
        if(result.payloadOffset>file.size()||result.payloadOffset>fileBytes)return {};
        std::uint64_t offset=0,decoded=0;result.entries.resize(count);
        for(auto& e:result.entries){
            ChunkEntryFields(r,e);
            const auto wanted=(std::min)(std::uint64_t(kChunkBytes),result.decodedBytes-decoded);
            if(!r.ok||e.offset!=offset||e.rawBytes!=wanted||!e.storedBytes||
               (e.codec!=ChunkCodec::Raw&&e.codec!=ChunkCodec::Lz)||
               (e.codec==ChunkCodec::Raw?e.storedBytes!=e.rawBytes:e.storedBytes>=e.rawBytes))return {};
            offset+=e.storedBytes;decoded+=e.rawBytes;
            if(offset>fileBytes-result.payloadOffset)return {};
        }
        std::uint64_t indexDigest=0;r.Scalar(indexDigest);
        if(!r.ok||decoded!=result.decodedBytes||offset!=fileBytes-result.payloadOffset||
           indexDigest!=Digest(file.substr(0,result.payloadOffset-8)))return {};
        return result;
    }catch(const std::bad_alloc&){return {};}
}
inline std::optional<ChunkIndex> InspectChunks(std::string_view file){return InspectChunkDirectory(file,file.size());}
inline std::optional<std::string> DecodeStoredChunk(std::string_view stored,const ChunkEntry& e){
    try{
        if(!e.rawBytes||e.rawBytes>kChunkBytes||!e.storedBytes||stored.size()!=e.storedBytes||
           Digest(stored)!=e.storedDigest)return {};
        std::optional<std::string> decoded;
        if(e.codec==ChunkCodec::Raw&&e.storedBytes==e.rawBytes)decoded=std::string(stored);
        else if(e.codec==ChunkCodec::Lz)decoded=DecompressChunk(stored,e.rawBytes);
        if(!decoded||decoded->size()!=e.rawBytes||Digest(*decoded)!=e.rawDigest)return {};
        return decoded;
    }catch(const std::bad_alloc&){return {};}
}
inline std::optional<std::string> ReadChunk(std::string_view file,const ChunkIndex& index,std::size_t i){
    if(i>=index.entries.size()||index.payloadOffset>file.size())return {};
    const auto& e=index.entries[i];const auto payload=file.substr(index.payloadOffset);
    if(e.offset>payload.size()||e.storedBytes>payload.size()-e.offset)return {};
    return DecodeStoredChunk(payload.substr(static_cast<std::size_t>(e.offset),e.storedBytes),e);
}
// One bounded logical range can span at most two 1 MiB chunks. The callback
// returns independently validated decoded chunks from memory or disk.
template<class Read> std::optional<std::string> ReadChunkRange(const ChunkIndex& index,std::uint64_t offset,std::size_t length,Read&& read){
    try{
        if(length>kChunkBytes||offset>index.decodedBytes||length>index.decodedBytes-offset)return {};
        std::string result;result.reserve(length);
        while(length){
            const auto i=static_cast<std::size_t>(offset/kChunkBytes);
            const auto within=static_cast<std::size_t>(offset%kChunkBytes);
            if(i>=index.entries.size())return {};
            const auto raw=read(i);if(!raw||raw->size()!=index.entries[i].rawBytes||within>=raw->size())return {};
            const auto count=(std::min)(length,raw->size()-within);
            result.append(raw->data()+within,count);length-=count;offset+=count;
        }
        return result;
    }catch(const std::bad_alloc&){return {};}
}
struct ChunkWriteStats {
    std::size_t total=0,reused=0;
};
inline std::optional<std::string> PackChunks(std::string_view input,std::string_view previous={},ChunkWriteStats* stats=nullptr,bool v4=false,bool v5=false){
    try{
        if(input.empty()||input.size()>kMaxProjectBytes)return {};
        const auto count=static_cast<std::uint32_t>((input.size()+kChunkBytes-1)/kChunkBytes);
        const std::size_t payloadAt=kMagic.size()+24+std::size_t(count)*kChunkEntryBytes;
        std::string file(payloadAt,'\0');std::vector<ChunkEntry> entries;entries.reserve(count);
        // Old bytes are only a cache. Independently validate each candidate and
        // compare decoded bytes, not just its non-cryptographic fingerprint.
        const auto old=InspectChunks(previous);ChunkWriteStats measured{count,0};
        for(std::size_t start=0;start<input.size();start+=kChunkBytes){
            const auto raw=input.substr(start,kChunkBytes);const auto rawDigest=Digest(raw);
            const auto i=entries.size();
            if(old&&i<old->entries.size()){
                const auto& candidate=old->entries[i];
                if(candidate.rawBytes==raw.size()&&candidate.rawDigest==rawDigest){
                    const auto verified=ReadChunk(previous,*old,i);
                    if(verified&&std::string_view(*verified)==raw){
                        const auto stored=previous.substr(old->payloadOffset+static_cast<std::size_t>(candidate.offset),candidate.storedBytes);
                        if(stored.size()>kMaxProjectFileBytes-file.size())return {};
                        auto entry=candidate;entry.offset=file.size()-payloadAt;
                        entries.push_back(entry);file.append(stored);++measured.reused;continue;
                    }
                }
            }
            const auto packed=CompressChunk(raw);
            const auto stored=packed?std::string_view(*packed):raw;
            if(stored.size()>kMaxProjectFileBytes-file.size())return {};
            entries.push_back({file.size()-payloadAt,static_cast<std::uint32_t>(raw.size()),static_cast<std::uint32_t>(stored.size()),
                packed?ChunkCodec::Lz:ChunkCodec::Raw,Digest(stored),rawDigest});
            file.append(stored);
        }
        Writer header;const auto magic=v5?kMagicV5:v4?kMagicV4:kMagic;header.Raw(magic.data(),magic.size());header.Scalar(static_cast<std::uint64_t>(input.size()));
        header.Scalar(kChunkBytes);header.Scalar(count);for(const auto& e:entries)ChunkEntryFields(header,e);
        header.Scalar(Digest(header.bytes));
        if(!header.ok||header.bytes.size()!=payloadAt)return {};
        std::memcpy(file.data(),header.bytes.data(),payloadAt);if(stats)*stats=measured;return file;
    }catch(const std::bad_alloc&){return {};}
}
inline std::optional<std::string> UnpackChunks(std::string_view file){
    try{
        const auto index=InspectChunks(file);if(!index)return {};
        std::string result;result.reserve(static_cast<std::size_t>(index->decodedBytes));
        for(std::size_t i=0;i<index->entries.size();++i){auto raw=ReadChunk(file,*index,i);if(!raw)return {};result.append(*raw);}
        return result.size()==index->decodedBytes?std::optional{std::move(result)}:std::nullopt;
    }catch(const std::bad_alloc&){return {};}
}
inline std::wstring SafeAssetLabel(std::wstring_view raw){
    // Store only the leaf, not a local absolute path, UNC host, drive or folder.
    const auto last=raw.find_last_of(L"/\\:");
    if(last!=std::wstring_view::npos)raw.remove_prefix(last+1);
    if(raw.empty()||raw==L"."||raw==L"..")return {};
    raw=raw.substr(0,96);
    if constexpr(sizeof(wchar_t)==2)if(!raw.empty()&&raw.back()>=0xd800&&raw.back()<=0xdbff)raw.remove_suffix(1);
    return EncodeName(raw)?std::wstring(raw):std::wstring{};
}
inline std::vector<AssetRecord> BuildAssetRecords(const SourceCatalog& catalog,std::span<const std::wstring> labels={}){
    std::vector<AssetRecord> result;result.reserve(catalog.Size());
    std::map<const horizon::MaterialAssetV1*,std::uint64_t> materialDigests;
    for(std::size_t i=0;i<catalog.Size();++i){
        const auto& m=*catalog.Base(i);std::optional<std::uint64_t> material;
        if(m.material){
            auto it=materialDigests.find(m.material.get());
            if(it==materialDigests.end()){Fingerprint hash;hash.Material(*m.material);it=materialDigests.emplace(m.material.get(),hash.Value()).first;}
            material=it->second;
        }
        Fingerprint hash;hash.Mesh(m,material);
        result.push_back({static_cast<std::uint32_t>(i+1),hash.Value(),i<labels.size()?SafeAssetLabel(labels[i]):std::wstring{}});
    }
    return result;
}
// V2 extends the V1 payload before the checksum. Never discard unknown weather
// providers; the existing built-in weather serializer validates all parameters.
inline std::optional<std::string> EncodeProject(const Scene& scene,EditorOutlinerV1& tree,SourceCatalog& catalog,
    std::span<const std::wstring> sourceLabels={},ProjectFormatVersion version=ProjectFormatVersion::CurrentV5,
    std::string_view previous={},ChunkWriteStats* stats=nullptr,SemanticIndex* semantics=nullptr){
    try{
        if(version==ProjectFormatVersion::CurrentV3||version==ProjectFormatVersion::CurrentV4||version==ProjectFormatVersion::CurrentV5){
            const bool v5=version==ProjectFormatVersion::CurrentV5,v4=v5||version==ProjectFormatVersion::CurrentV4;SemanticIndex index;
            auto payload=EncodeProject(scene,tree,catalog,sourceLabels,ProjectFormatVersion::CurrentV2,{},nullptr,v4?&index:nullptr);
            if(!payload)return {};
            if(v4){
                if(v5){index.labels.reserve(index.meshes.size());for(std::size_t i=0;i<index.meshes.size();++i)index.labels.push_back(i<sourceLabels.size()?SafeAssetLabel(sourceLabels[i]):std::wstring{});}
                const auto prefix=EncodeSemanticIndex(index,v5);
                if(!prefix||prefix->size()>kMaxProjectBytes-payload->size())return {};
                payload->insert(0,*prefix);
            }
            return PackChunks(*payload,previous,stats,v4,v5);
        }
        if(version!=ProjectFormatVersion::LegacyV1&&version!=ProjectFormatVersion::CurrentV2)return {};
        const bool v2=version==ProjectFormatVersion::CurrentV2;
        std::string weatherText;
        if(v2){
            const auto providers=horizon::MakeBuiltinWeatherRegistryV1();
            if(!horizon::SerializeWeatherV1(scene.WeatherV1(),providers,weatherText)||weatherText.size()>kMaxWeatherBytes)return {};
        }else if(scene.WeatherV1()!=horizon::WeatherEnvironmentV1{})return {};
        const auto doc=Capture(scene,tree,catalog);if(!doc)return {};
        const auto reference=Encode(*doc);if(!reference)return {};
        Writer w;const auto magic=v2?kMagicV2:kMagicV1;w.Raw(magic.data(),magic.size());w.Text(*reference,kMaxDocumentBytes);
        w.Scalar(static_cast<std::uint32_t>(catalog.Size()));
        std::map<const horizon::MaterialAssetV1*,std::uint32_t> ids;
        std::vector<std::shared_ptr<const horizon::MaterialAssetV1>> materials;
        for(std::size_t i=0;i<catalog.Size();++i){
            const auto& mesh=catalog.Base(i);
            if(!mesh||!Scene::ValidateMeshData(*mesh))return {};
            if(mesh->material&&ids.emplace(mesh->material.get(),static_cast<std::uint32_t>(materials.size())).second)materials.push_back(mesh->material);
        }
        w.Scalar(static_cast<std::uint32_t>(materials.size()));
        SemanticIndex index;
        if(semantics){index.materials.resize(materials.size());index.meshes.resize(catalog.Size());}
        for(std::size_t i=0;i<materials.size();++i){MaterialFields(w,*materials[i],semantics?&index.materials[i]:nullptr);if(!w.ok)return {};}
        for(std::size_t i=0;i<catalog.Size();++i){
            const auto& mesh=*catalog.Base(i);const auto start=w.Position();
            const auto materialId=mesh.material?ids.at(mesh.material.get()):UINT32_MAX;
            w.Scalar(materialId);MeshFields(w,mesh);if(!w.ok)return {};
            if(semantics)index.meshes[i]={SpanAt(start,w.Position()),materialId==UINT32_MAX?0:materialId+1};
        }
        w.Scalar(bool(catalog.Atlas()));if(catalog.Atlas())ImageFields(w,*catalog.Atlas());
        LightingFields(w,scene.LightingV1());AtmosphereFields(w,scene.AtmosphereV1());
        const auto lights=scene.LocalLightsV1();if(lights.size()>65536)return {};
        w.Scalar(static_cast<std::uint32_t>(lights.size()));for(const auto& light:lights)LocalLightFields(w,light);
        if(v2){
            w.Text(weatherText,kMaxWeatherBytes);
            const auto assets=BuildAssetRecords(catalog,sourceLabels);
            w.Scalar(static_cast<std::uint32_t>(assets.size()));
            for(const auto& rec:assets){
                w.Scalar(rec.id);w.Scalar(rec.contentKey);
                const auto label=rec.label.empty()?std::optional{std::string{}}:EncodeName(rec.label);
                if(!label)return {};w.Text(*label,96u*6u);
            }
        }
        if(!w.ok)return {};
        w.Scalar(Digest(w.bytes));if(!w.ok)return {};if(semantics)*semantics=std::move(index);return std::move(w.bytes);
    }catch(const std::bad_alloc&){return {};}
}
// The exact V5 logical payload, before chunk compression. Managed V8
// saves can consume this directly instead of compressing and unpacking V5.
inline std::optional<std::string> EncodeLogicalV5(const Scene& scene,EditorOutlinerV1& tree,SourceCatalog& catalog,
    std::span<const std::wstring> labels={}){
    try{
        SemanticIndex index;
        auto raw=EncodeProject(scene,tree,catalog,labels,ProjectFormatVersion::CurrentV2,{},nullptr,&index);
        if(!raw)return {};
        index.labels.reserve(index.meshes.size());
        for(std::size_t i=0;i<index.meshes.size();++i)index.labels.push_back(i<labels.size()?SafeAssetLabel(labels[i]):std::wstring{});
        const auto prefix=EncodeSemanticIndex(index,true);
        if(!prefix||prefix->size()>kMaxProjectBytes-raw->size())return {};
        raw->insert(0,*prefix);return raw;
    }catch(const std::bad_alloc&){return {};}
}
inline bool DecodeProject(std::string_view bytes,Scene& scene,EditorOutlinerV1& tree,SourceCatalog& catalog,
    std::vector<AssetRecord>* assetRecords=nullptr,const SemanticIndex* expectedIndex=nullptr){
    try{
        if(IsChunkProject(bytes)){
            const auto payload=UnpackChunks(bytes);
            if(!payload||expectedIndex)return false;
            if(bytes.starts_with(kMagicV4)||bytes.starts_with(kMagicV5)){
                const auto directory=InspectSemanticDirectory(*payload,payload->size());
                if(!directory||bytes.starts_with(kMagicV5)!=payload->starts_with("BESN"))return false;
                const auto inner=std::string_view(*payload).substr(directory->prefixBytes);
                return inner.starts_with(kMagicV2)&&DecodeProject(inner,scene,tree,catalog,assetRecords,&directory->index);
            }
            // Exactly one V2 payload; nested envelopes are not allowed.
            return payload->starts_with(kMagicV2)&&DecodeProject(*payload,scene,tree,catalog,assetRecords);
        }
        if(!IsProject(bytes)||bytes.size()>kMaxProjectBytes||bytes.size()<kMagic.size()+8)return false;
        std::uint64_t checksum=0;std::memcpy(&checksum,bytes.data()+bytes.size()-8,8);
        bytes.remove_suffix(8);if(Digest(bytes)!=checksum)return false;
        const bool v2=bytes.starts_with(kMagicV2);bytes.remove_prefix(v2?kMagicV2.size():kMagicV1.size());Reader r(bytes,v2?kMagicV2.size():kMagicV1.size());
        std::string reference;r.Text(reference,kMaxDocumentBytes);
        std::uint32_t count=0,materialCount=0;r.Scalar(count);r.Scalar(materialCount);
        if(!r.ok||count>kMaxVariants||materialCount>count)return false;
        if(expectedIndex&&(!v2||expectedIndex->materials.size()!=materialCount||expectedIndex->meshes.size()!=count))return false;
        SemanticIndex actual;
        if(expectedIndex){actual.materials.resize(materialCount);actual.meshes.resize(count);}
        std::vector<std::shared_ptr<const horizon::MaterialAssetV1>> materials;materials.reserve(materialCount);
        for(std::uint32_t i=0;i<materialCount;++i){
            auto m=std::make_shared<horizon::MaterialAssetV1>();MaterialFields(r,*m,expectedIndex?&actual.materials[i]:nullptr);
            if(!r.ok||!horizon::ValidateMaterialAssetV1(*m))return false;
            materials.push_back(std::move(m));
        }
        Scene baseline;
        for(std::uint32_t i=0;i<count;++i){
            const auto start=r.Position();std::uint32_t id=0;r.Scalar(id);
            if(!r.ok||(id!=UINT32_MAX&&id>=materialCount))return false;
            auto mesh=std::make_shared<MeshData>();MeshFields(r,*mesh);
            if(id!=UINT32_MAX)mesh->material=materials[id];
            if(!r.ok||!baseline.Add({std::move(mesh)}))return false;
            if(expectedIndex)actual.meshes[i]={SpanAt(start,r.Position()),id==UINT32_MAX?0:id+1};
        }
        if(expectedIndex&&(actual.materials!=expectedIndex->materials||actual.meshes!=expectedIndex->meshes))return false;
        horizon::BakedSkyLayerV1 sky;bool atlas=false;r.Scalar(atlas);
        if(atlas){auto image=std::make_shared<horizon::MaterialImageRgba8V1>();ImageFields(r,*image);sky.atlas=std::move(image);}
        if(!r.ok||!baseline.SetBakedSkyLayerV1(sky))return false;
        horizon::SceneLightingV1 lighting;horizon::SceneAtmosphereV1 atmosphere;
        LightingFields(r,lighting);AtmosphereFields(r,atmosphere);
        std::uint32_t n=0;r.Scalar(n);if(!r.ok||n>65536||n>r.Remaining()/53u)return false;
        std::vector<horizon::LocalLightV1> lights(n);for(auto& light:lights)LocalLightFields(r,light);
        if(!r.ok||!baseline.SetLightingV1(lighting)||!baseline.SetAtmosphereV1(atmosphere)||!baseline.SetLocalLightsV1(lights))return false;
        SourceCatalog nextCatalog;if(!nextCatalog.Capture(baseline))return false;
        const auto referenceDoc=Decode(reference,nextCatalog);if(!referenceDoc)return false;
        const auto registry=horizon::MakeBuiltinWeatherRegistryV1();
        horizon::WeatherEnvironmentV1 weather;
        std::vector<AssetRecord> records;
        if(v2){
            std::string weatherText;r.Text(weatherText,kMaxWeatherBytes);
            if(!r.ok||!horizon::DeserializeWeatherV1(weatherText,registry,weather))return false;
            std::uint32_t recordCount=0;r.Scalar(recordCount);
            if(!r.ok||recordCount!=count||recordCount>r.Remaining()/16u)return false;
            records=BuildAssetRecords(nextCatalog);
            for(auto& rec:records){
                std::uint32_t id=0;std::uint64_t key=0;std::string encoded;
                r.Scalar(id);r.Scalar(key);r.Text(encoded,96u*6u);
                if(!r.ok||id!=rec.id||key!=rec.contentKey)return false;
                if(!encoded.empty()){
                    auto label=DecodeName(encoded);
                    if(!label||SafeAssetLabel(*label)!=*label)return false;
                    rec.label=std::move(*label);
                }
            }
        }else if(assetRecords)records=BuildAssetRecords(nextCatalog);
        if(!r.ok||r.Remaining())return false;
        if(expectedIndex&&!expectedIndex->labels.empty()){
            if(records.size()!=expectedIndex->labels.size())return false;
            for(std::size_t i=0;i<records.size();++i)if(records[i].label!=expectedIndex->labels[i])return false;
        }
        // Preserve the live slot-generation domain when replacing a loaded scene.
        Scene staged=scene;
        if(!staged.SetLightingV1(lighting)||!staged.SetAtmosphereV1(atmosphere)||
           !staged.SetLocalLightsV1(lights)||!staged.SetBakedSkyLayerV1(sky)||
           !staged.SetWeatherV1(weather,registry))return false;
        EditorOutlinerV1 nextTree;
        if(!Load(staged,nextTree,nextCatalog,*referenceDoc))return false;
        scene=std::move(staged);nextTree.AdoptValidatedMove(scene);tree=std::move(nextTree);catalog=std::move(nextCatalog);if(assetRecords)assetRecords->swap(records);return true;
    }catch(const std::bad_alloc&){return false;}
}
// Exact serialized record comparison, not hash equality. Reuse an existing
// immutable source only when every stored field and material byte matches.
class WireMatch {
    std::string_view expected_;std::size_t pos_=0;
public:
    bool ok=true;
    explicit WireMatch(std::string_view expected):expected_(expected){}
    std::size_t Position()const noexcept{return pos_;}
    void Raw(const void* ptr,std::size_t n){
        if(!ok||n>expected_.size()-pos_||(n&&std::memcmp(expected_.data()+pos_,ptr,n)!=0)){ok=false;return;}
        pos_+=n;
    }
    template<class T> void Scalar(const T& v){
        if constexpr(std::is_same_v<T,bool>){const std::uint8_t b=v?1:0;Raw(&b,1);}
        else Raw(&v,sizeof(v));
    }
    template<class T,std::size_t N> void Array(const std::array<T,N>& v){for(const auto& x:v)Scalar(x);}
    template<class T> void Vector(const std::vector<T>& v,std::size_t max){
        if(!ok||v.size()>max||v.size()>UINT32_MAX){ok=false;return;}
        Scalar(static_cast<std::uint32_t>(v.size()));if(ok)Raw(v.data(),v.size()*sizeof(T));
    }
    bool Exact()const noexcept{return ok&&pos_==expected_.size();}
};
inline MeshOwner EquivalentBase(const SourceCatalog& catalog,const MeshOwner& mesh){
    if(!mesh)return {};
    if(const auto id=catalog.Resolve(mesh);id&&SameOwner(catalog.Base(*id),mesh))return mesh;
    Writer geometry;MeshFields(geometry,*mesh);if(!geometry.ok)return {};
    std::optional<Writer> material;
    for(std::size_t i=0;i<catalog.Size();++i){
        const auto& base=catalog.Base(i);
        if(!base||base->vertices.size()!=mesh->vertices.size()||base->indices.size()!=mesh->indices.size()||
           bool(base->material)!=bool(mesh->material))continue;
        WireMatch exact(geometry.bytes);MeshFields(exact,*base);if(!exact.Exact())continue;
        if(!mesh->material||base->material==mesh->material)return base;
        if(!material){material.emplace();MaterialFields(*material,*mesh->material);if(!material->ok)return {};}
        WireMatch exactMaterial(material->bytes);MaterialFields(exactMaterial,*base->material);
        if(exactMaterial.Exact())return base;
    }
    return {};
}
// Single-threaded editor import: preflight the exact future document and
// catalog in a copy sharing immutable payloads. The live Scene identity and
// existing history remain intact. Catalog IDs are retained after undo so redo
// and future instances can still resolve their immutable asset.
inline EditorResult ImportMesh(Scene& scene,EditorOutlinerV1& tree,SourceCatalog& catalog,
    std::vector<std::wstring>& labels,EntityEditHistoryV1& history,const MeshOwner& mesh,
    std::wstring_view label,const math::Mat4& world,EntityHandle& output){
    output={};
    if(!catalog.Valid()||!mesh||!Scene::ValidateMeshData(*mesh)||!ValidWorld(world)||
       scene.Size()>=EditorOutlinerV1::kMaxNodes)return EditorResult::Invalid;
    try{
        SourceCatalog nextCatalog=catalog;auto nextLabels=labels;
        auto owner=EquivalentBase(nextCatalog,mesh);if(!owner)owner=mesh;
        const auto id=nextCatalog.AppendBase(owner);if(!id)return EditorResult::Budget;
        nextLabels.resize(nextCatalog.Size());
        auto safe=SafeAssetLabel(label);if(safe.empty())safe=L"Imported mesh "+std::to_wstring(*id+1);
        if(nextLabels[*id].empty())nextLabels[*id]=safe;
        EditorOutlinerV1 nextTree=tree;if(!nextTree.Sync(scene))return EditorResult::Budget;
        Scene staged=scene;nextTree.AdoptValidatedMove(staged);
        const MeshInstance instance{owner,world};
        EntityHandle predicted{};
        if(!staged.AddBatchV1(std::span{&instance,1},std::span{&predicted,1})||
           !nextTree.Sync(staged)||!nextTree.Rename(staged,predicted,safe))return EditorResult::Invalid;
        // Exact size check with the same serializer, without compressing the
        // full existing project on every import. No file is written.
        {
            SemanticIndex index;const auto raw=EncodeProject(staged,nextTree,nextCatalog,nextLabels,ProjectFormatVersion::CurrentV2,{},nullptr,&index);
            if(!raw)return EditorResult::Budget;
            index.labels.reserve(nextLabels.size());for(const auto& l:nextLabels)index.labels.push_back(SafeAssetLabel(l));
            const auto prefix=EncodeSemanticIndex(index,true);
            if(!prefix||prefix->size()>kMaxProjectBytes-raw->size())return EditorResult::Budget;
        }
        // The same append from an unchanged free-list predicts the live handle.
        // All potentially allocating catalog/outliner work is complete first.
        EntityLifecycleMetadata metadata{std::wstring(nextTree.Name(predicted))};
        const auto result=history.ImportMesh(scene,instance,std::move(metadata),output);
        if(result!=EditorResult::Applied)return result;
        nextTree.AdoptValidatedMove(scene);
        tree=std::move(nextTree);catalog=std::move(nextCatalog);labels.swap(nextLabels);
        return EditorResult::Applied;
    }catch(const std::bad_alloc&){return EditorResult::Budget;}
}
} // namespace black::app::document::portable
