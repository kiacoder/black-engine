#pragma once
#include "scene_editor_portable_project.h"

namespace black::app::document::project {
inline constexpr std::string_view kMagicV6="BLACK_EDITOR_PROJECT_V6\n";
inline constexpr std::string_view kMagic="BLACK_EDITOR_PROJECT_V7\n";
inline constexpr std::string_view kMagicV8="BLACK_EDITOR_PROJECT_V8\n";
inline bool IsProject(std::string_view bytes)noexcept{return bytes.starts_with(kMagicV6)||bytes.starts_with(kMagic)||bytes.starts_with(kMagicV8);}
inline constexpr std::size_t kMaxScenes=32,kMaxNameBytes=96u*6u;
inline constexpr std::size_t kMaxHeaderV6=kMagic.size()+12+4+kMaxNameBytes+kMaxScenes*(4+8+8+8+4+kMaxNameBytes)+8;
inline constexpr std::size_t kMaxInnerHeader=portable::kMagic.size()+24+portable::kMaxChunks*portable::kChunkEntryBytes;
inline constexpr std::size_t kMaxBlobs=kMaxScenes*portable::kMaxChunks;
inline constexpr std::size_t kMaxHeader=kMagic.size()+16+4+kMaxNameBytes+8+
    kMaxScenes*(4+8+4+kMaxNameBytes+4+kMaxInnerHeader+4*portable::kMaxChunks)+12*kMaxBlobs;
static_assert(kMaxHeader<portable::kChunkBytes);
inline constexpr std::size_t kMaxSemanticRefs=262144,kMaxSemanticBlobs=262144;
inline constexpr std::size_t kMaxSemanticHeader=kMagic.size()+16+4+kMaxNameBytes+8+
    kMaxScenes*(4+8+4+kMaxNameBytes+4)+4*kMaxSemanticRefs+28*kMaxSemanticBlobs;
inline constexpr std::uint64_t kMaxExpandedLogical=2ull*1024u*1024u*1024u;
struct SceneRecord {
    std::uint32_t id=0;
    std::wstring name;
    std::shared_ptr<const std::string> bytes;
};
struct LazyBacking;
struct Manifest {
    std::wstring name;
    std::uint32_t startup=1;
    std::vector<SceneRecord> scenes;
    std::shared_ptr<const LazyBacking> backing;
    const SceneRecord* Find(std::uint32_t id)const noexcept{
        return id&&id<=scenes.size()&&scenes[id-1].id==id?&scenes[id-1]:nullptr;
    }
};
struct Range {
    std::uint32_t id=0;
    std::wstring name;
    std::uint64_t offset=0,length=0,digest=0;
    std::string innerHeader;std::vector<std::uint32_t> refs;
    std::vector<std::uint64_t> ends; // V8 cumulative logical fragment ends
};
struct Blob{std::uint64_t offset=0,digest=0;std::uint32_t length=0;};
struct Directory {
    std::wstring name;
    std::uint32_t startup=0;
    std::vector<Range> scenes;
    bool packed=false,semanticStorage=false;std::vector<Blob> blobs;
    std::vector<portable::ChunkEntry> semanticBlobs;
    const Range* Find(std::uint32_t id)const noexcept{return id&&id<=scenes.size()?&scenes[id-1]:nullptr;}
};
struct LazyBacking {std::shared_ptr<const std::string> bytes;Directory directory;};
inline bool ValidName(std::wstring_view name){
    return !name.empty()&&name.size()<=96&&portable::SafeAssetLabel(name)==name&&
        !std::iswspace(name.front())&&!std::iswspace(name.back());
}
inline bool ValidManifest(const Manifest& m){
    if(!ValidName(m.name)||m.scenes.empty()||m.scenes.size()>kMaxScenes||!m.Find(m.startup))return false;
    for(std::size_t i=0;i<m.scenes.size();++i){
        const auto& s=m.scenes[i];
        if(s.id!=i+1||!ValidName(s.name)||!s.bytes||!s.bytes->starts_with(portable::kMagicV5)||!portable::InspectChunks(*s.bytes))return false;
        for(std::size_t j=0;j<i;++j)if(m.scenes[j].name==s.name)return false;
    }
    return true;
}
inline std::optional<std::string> EncodeV6(const Manifest& m){
    try{
        if(!ValidManifest(m))return {};
        portable::Writer w;w.Raw(kMagicV6.data(),kMagicV6.size());w.Scalar(std::uint32_t{0});
        w.Scalar(static_cast<std::uint32_t>(m.scenes.size()));w.Scalar(m.startup);
        const auto title=EncodeName(m.name);if(!title)return {};w.Text(*title,kMaxNameBytes);
        std::uint64_t payload=0;
        for(const auto& s:m.scenes){
            const auto name=EncodeName(s.name);if(!name||s.bytes->size()>portable::kMaxProjectBytes-payload)return {};
            w.Scalar(s.id);w.Scalar(payload);w.Scalar(static_cast<std::uint64_t>(s.bytes->size()));
            w.Scalar(portable::Digest(*s.bytes));w.Text(*name,kMaxNameBytes);payload+=s.bytes->size();
        }
        if(!w.ok||w.bytes.size()+8>kMaxHeaderV6||payload>portable::kMaxProjectBytes-w.bytes.size()-8)return {};
        const auto headerBytes=static_cast<std::uint32_t>(w.bytes.size()+8);
        std::memcpy(w.bytes.data()+kMagic.size(),&headerBytes,4);
        w.Scalar(portable::Digest(w.bytes));
        for(const auto& s:m.scenes)w.Raw(s.bytes->data(),s.bytes->size());
        return w.ok?std::optional{std::move(w.bytes)}:std::nullopt;
    }catch(const std::bad_alloc&){return {};}
}
// A bounded independently readable directory, no filesystem paths. Payload
// checksums are verified on a full read; selective asset reads verify their
// inner V5 chunk checksums instead of loading the whole scene archive.
inline std::optional<Directory> InspectV6(std::string_view header,std::uint64_t fileBytes){
    try{
        if(!header.starts_with(kMagicV6)||header.size()<kMagic.size()+12+8||fileBytes>portable::kMaxProjectBytes)return {};
        std::uint32_t headerBytes=0;std::memcpy(&headerBytes,header.data()+kMagic.size(),4);
        if(headerBytes<kMagic.size()+12+8||headerBytes>kMaxHeaderV6||headerBytes>header.size()||headerBytes>fileBytes)return {};
        const auto prefix=header.substr(0,headerBytes-8);
        std::uint64_t checksum=0;std::memcpy(&checksum,header.data()+headerBytes-8,8);
        if(portable::Digest(prefix)!=checksum)return {};
        portable::Reader r(prefix.substr(kMagic.size()+4));Directory d;std::uint32_t count=0;r.Scalar(count);r.Scalar(d.startup);
        if(!r.ok||!count||count>kMaxScenes||!d.startup||d.startup>count)return {};
        auto name=[&]()->std::optional<std::wstring>{
            std::string raw;r.Text(raw,kMaxNameBytes);if(!r.ok)return {};
            auto n=DecodeName(raw);return n&&ValidName(*n)?std::move(n):std::nullopt;
        };
        auto title=name();if(!title)return {};d.name=std::move(*title);
        std::uint64_t end=headerBytes;d.scenes.reserve(count);
        for(std::uint32_t i=0;i<count;++i){
            Range s;std::uint64_t relative=0;r.Scalar(s.id);r.Scalar(relative);r.Scalar(s.length);r.Scalar(s.digest);
            auto n=name();
            if(!r.ok||!n||s.id!=i+1||relative!=end-headerBytes||!s.length||s.length>fileBytes-end)return {};
            for(const auto& previous:d.scenes)if(previous.name==*n)return {};
            s.name=std::move(*n);s.offset=end;end+=s.length;d.scenes.push_back(std::move(s));
        }
        if(r.Remaining()||end!=fileBytes)return {};
        return d;
    }catch(const std::bad_alloc&){return {};}
}
// V7 pools independently compressed V5 chunks by exact stored bytes.
// Original V5 headers and references preserve byte-exact reconstruction;
// matching hashes only narrow the search and never establish equality.
struct StorageStats {std::uint64_t expandedBytes=0,uniqueStoredBytes=0;std::size_t chunkRefs=0,uniqueChunks=0;};
inline std::optional<std::string> Encode(const Manifest& m,StorageStats* stats=nullptr){
    try{
        if(!ValidManifest(m))return {};
        portable::Writer w;w.Raw(kMagic.data(),kMagic.size());w.Scalar(std::uint32_t{0});
        w.Scalar(static_cast<std::uint32_t>(m.scenes.size()));w.Scalar(m.startup);w.Scalar(std::uint32_t{0});
        const auto title=EncodeName(m.name);if(!title)return {};w.Text(*title,kMaxNameBytes);
        struct Stored {std::string_view bytes;std::uint64_t digest;};
        std::vector<Stored> pool;
        std::map<std::pair<std::uint64_t,std::uint32_t>,std::vector<std::uint32_t>> buckets;
        StorageStats measured;
        for(const auto& scene:m.scenes){
            const auto payload=std::string_view(*scene.bytes);
            if(payload.size()>portable::kMaxProjectBytes-measured.expandedBytes)return {};
            measured.expandedBytes+=payload.size();
            const auto directory=portable::InspectChunks(payload);const auto name=EncodeName(scene.name);
            if(!directory||!name)return {};
            w.Scalar(scene.id);w.Scalar(static_cast<std::uint64_t>(payload.size()));w.Text(*name,kMaxNameBytes);
            w.Text(payload.substr(0,directory->payloadOffset),kMaxInnerHeader);
            for(const auto& entry:directory->entries){
                const auto data=payload.substr(directory->payloadOffset+entry.offset,entry.storedBytes);
                if(portable::Digest(data)!=entry.storedDigest)return {};
                auto& matches=buckets[{entry.storedDigest,entry.storedBytes}];
                std::uint32_t ref=0;
                for(auto id:matches)if(pool[id-1].bytes==data){ref=id;break;}
                if(!ref){
                    if(pool.size()>=kMaxBlobs||entry.storedBytes>portable::kMaxProjectBytes-measured.uniqueStoredBytes)return {};
                    pool.push_back({data,entry.storedDigest});ref=static_cast<std::uint32_t>(pool.size());matches.push_back(ref);
                    measured.uniqueStoredBytes+=entry.storedBytes;
                }
                w.Scalar(ref);++measured.chunkRefs;
            }
        }
        measured.uniqueChunks=pool.size();
        for(const auto& blob:pool){w.Scalar(static_cast<std::uint32_t>(blob.bytes.size()));w.Scalar(blob.digest);}
        if(!w.ok||pool.empty()||w.bytes.size()+8>kMaxHeader||measured.uniqueStoredBytes>portable::kMaxProjectBytes-w.bytes.size()-8)return {};
        const auto headerBytes=static_cast<std::uint32_t>(w.bytes.size()+8),count=static_cast<std::uint32_t>(pool.size());
        std::memcpy(w.bytes.data()+kMagic.size(),&headerBytes,4);std::memcpy(w.bytes.data()+kMagic.size()+12,&count,4);
        w.Scalar(portable::Digest(w.bytes));
        for(const auto& blob:pool)w.Raw(blob.bytes.data(),blob.bytes.size());
        if(!w.ok)return {};if(stats)*stats=measured;return std::move(w.bytes);
    }catch(const std::bad_alloc&){return {};}
}
// V8 independently compresses semantic record-aligned fragments; a mesh's
// local material ID is deliberately separate from its geometry bytes, and the
// four texture records are separated from material scalars. Byte identity is
// independent of each scene's variable-length metadata and catalog ordering.
struct SemanticStats {std::uint64_t logicalBytes=0,storedBytes=0;std::size_t refs=0,unique=0;};
inline std::optional<std::vector<std::uint32_t>> SemanticCuts(std::string_view raw){
    try{
        const auto d=portable::InspectSemanticDirectory(raw,raw.size());
        if(!d||!raw.starts_with("BESN"))return {};
        std::vector<std::uint32_t> cuts;cuts.reserve(2+d->index.materials.size()*10+d->index.meshes.size()*3);
        cuts.push_back(0);cuts.push_back(d->prefixBytes);
        auto start=[&](portable::AssetSpan span){return d->prefixBytes+span.offset;};
        auto end=[&](portable::AssetSpan span){return start(span)+span.length;};
        for(const auto& m:d->index.materials){
            cuts.push_back(start(m.data));cuts.push_back(end(m.data));
            for(const auto& t:m.textures){cuts.push_back(start(t));cuts.push_back(end(t));}
        }
        for(const auto& mesh:d->index.meshes){
            cuts.push_back(start(mesh.data));cuts.push_back(start(mesh.data)+4);cuts.push_back(end(mesh.data));
        }
        cuts.push_back(static_cast<std::uint32_t>(raw.size()));
        std::sort(cuts.begin(),cuts.end());cuts.erase(std::unique(cuts.begin(),cuts.end()),cuts.end());
        if(cuts.back()!=raw.size())return {};
        return cuts;
    }catch(const std::bad_alloc&){return {};}
}
inline std::optional<std::string> EncodeSemantic(const Manifest& m,SemanticStats* stats=nullptr){
    try{
        if(!ValidManifest(m))return {};
        portable::Writer w;w.Raw(kMagicV8.data(),kMagicV8.size());w.Scalar(std::uint32_t{0});
        w.Scalar(static_cast<std::uint32_t>(m.scenes.size()));w.Scalar(m.startup);w.Scalar(std::uint32_t{0});
        const auto title=EncodeName(m.name);if(!title)return {};w.Text(*title,kMaxNameBytes);
        struct Stored {std::string bytes;portable::ChunkEntry entry;};
        std::vector<Stored> pool;
        std::map<std::pair<std::uint64_t,std::uint32_t>,std::vector<std::uint32_t>> buckets;
        SemanticStats measured;std::uint64_t originalStored=0;
        for(const auto& scene:m.scenes){
            if(scene.bytes->size()>portable::kMaxProjectBytes-originalStored)return {};
            originalStored+=scene.bytes->size();
            const auto raw=portable::UnpackChunks(*scene.bytes);if(!raw||raw->size()>kMaxExpandedLogical-measured.logicalBytes)return {};
            measured.logicalBytes+=raw->size();
            const auto cuts=SemanticCuts(*raw);const auto name=EncodeName(scene.name);if(!cuts||!name)return {};
            std::vector<std::uint32_t> refs;
            for(std::size_t i=1;i<cuts->size();++i){
                for(std::uint32_t pos=(*cuts)[i-1];pos<(*cuts)[i];){
                    const auto n=(std::min)(portable::kChunkBytes,(*cuts)[i]-pos);
                    const auto data=std::string_view(*raw).substr(pos,n);const auto digest=portable::Digest(data);
                    auto& matches=buckets[{digest,n}];std::uint32_t ref=0;
                    for(auto id:matches){
                        const auto& candidate=pool[id-1];
                        if(candidate.entry.codec==portable::ChunkCodec::Raw){if(candidate.bytes==data){ref=id;break;}}
                        else{const auto decoded=portable::DecodeStoredChunk(candidate.bytes,candidate.entry);if(!decoded)return {};if(*decoded==data){ref=id;break;}}
                    }
                    if(!ref){
                        if(pool.size()>=kMaxSemanticBlobs)return {};
                        auto compressed=n>64?portable::CompressChunk(data):std::nullopt;
                        std::string stored=compressed?std::move(*compressed):std::string(data);
                        if(stored.size()>portable::kMaxProjectBytes-measured.storedBytes)return {};
                        portable::ChunkEntry entry{0,n,static_cast<std::uint32_t>(stored.size()),
                            compressed?portable::ChunkCodec::Lz:portable::ChunkCodec::Raw,portable::Digest(stored),digest};
                        measured.storedBytes+=stored.size();pool.push_back({std::move(stored),entry});ref=static_cast<std::uint32_t>(pool.size());matches.push_back(ref);
                    }
                    if(measured.refs==kMaxSemanticRefs)return {};
                    refs.push_back(ref);++measured.refs;pos+=n;
                }
            }
            w.Scalar(scene.id);w.Scalar(static_cast<std::uint64_t>(raw->size()));w.Text(*name,kMaxNameBytes);
            w.Scalar(static_cast<std::uint32_t>(refs.size()));for(auto ref:refs)w.Scalar(ref);
        }
        measured.unique=pool.size();
        for(const auto& blob:pool){
            const auto& e=blob.entry;w.Scalar(e.rawBytes);w.Scalar(e.storedBytes);w.Scalar(e.codec);w.Scalar(e.storedDigest);w.Scalar(e.rawDigest);
        }
        if(!w.ok||pool.empty()||w.bytes.size()+8>kMaxSemanticHeader||measured.storedBytes>portable::kMaxProjectBytes-w.bytes.size()-8)return {};
        const auto headerBytes=static_cast<std::uint32_t>(w.bytes.size()+8),count=static_cast<std::uint32_t>(pool.size());
        std::memcpy(w.bytes.data()+kMagicV8.size(),&headerBytes,4);std::memcpy(w.bytes.data()+kMagicV8.size()+12,&count,4);
        w.Scalar(portable::Digest(w.bytes));for(const auto& blob:pool)w.Raw(blob.bytes.data(),blob.bytes.size());
        if(!w.ok)return {};if(stats)*stats=measured;return std::move(w.bytes);
    }catch(const std::bad_alloc&){return {};}
}
inline std::optional<Directory> InspectV8(std::string_view header,std::uint64_t fileBytes){
    try{
        if(!header.starts_with(kMagicV8)||header.size()<kMagicV8.size()+16+8||fileBytes>portable::kMaxProjectBytes)return {};
        std::uint32_t headerBytes=0;std::memcpy(&headerBytes,header.data()+kMagicV8.size(),4);
        if(headerBytes<kMagicV8.size()+16+8||headerBytes>kMaxSemanticHeader||headerBytes>header.size()||headerBytes>fileBytes)return {};
        const auto prefix=header.substr(0,headerBytes-8);std::uint64_t checksum=0;std::memcpy(&checksum,header.data()+headerBytes-8,8);
        if(portable::Digest(prefix)!=checksum)return {};
        portable::Reader r(prefix.substr(kMagicV8.size()+4));Directory d;d.semanticStorage=true;
        std::uint32_t count=0,blobCount=0;r.Scalar(count);r.Scalar(d.startup);r.Scalar(blobCount);
        if(!r.ok||!count||count>kMaxScenes||!d.startup||d.startup>count||!blobCount||blobCount>kMaxSemanticBlobs)return {};
        auto name=[&]()->std::optional<std::wstring>{std::string text;r.Text(text,kMaxNameBytes);if(!r.ok)return {};auto n=DecodeName(text);return n&&ValidName(*n)?std::move(n):std::nullopt;};
        auto title=name();if(!title)return {};d.name=std::move(*title);
        std::size_t totalRefs=0;std::uint64_t totalLogical=0;d.scenes.reserve(count);
        for(std::uint32_t i=0;i<count;++i){
            Range scene;r.Scalar(scene.id);r.Scalar(scene.length);auto n=name();std::uint32_t refs=0;r.Scalar(refs);
            if(!r.ok||!n||scene.id!=i+1||!scene.length||scene.length>portable::kMaxProjectBytes||
                scene.length>kMaxExpandedLogical-totalLogical||!refs||refs>kMaxSemanticRefs-totalRefs||refs>r.Remaining()/4)return {};
            for(const auto& previous:d.scenes)if(previous.name==*n)return {};
            scene.name=std::move(*n);scene.refs.resize(refs);
            for(auto& ref:scene.refs){r.Scalar(ref);if(!r.ok||!ref||ref>blobCount)return {};}
            totalLogical+=scene.length;totalRefs+=refs;d.scenes.push_back(std::move(scene));
        }
        if(blobCount>r.Remaining()/28)return {};
        std::uint64_t end=headerBytes;d.semanticBlobs.resize(blobCount);
        for(auto& e:d.semanticBlobs){
            r.Scalar(e.rawBytes);r.Scalar(e.storedBytes);r.Scalar(e.codec);r.Scalar(e.storedDigest);r.Scalar(e.rawDigest);
            if(!r.ok||!e.rawBytes||e.rawBytes>portable::kChunkBytes||!e.storedBytes||e.storedBytes>fileBytes-end||
               (e.codec==portable::ChunkCodec::Raw?e.storedBytes!=e.rawBytes:e.codec!=portable::ChunkCodec::Lz||e.storedBytes>=e.rawBytes))return {};
            e.offset=end;end+=e.storedBytes;
        }
        if(r.Remaining()||end!=fileBytes)return {};
        std::vector<bool> used(blobCount);
        for(auto& scene:d.scenes){
            std::uint64_t logical=0;scene.ends.reserve(scene.refs.size());
            for(auto ref:scene.refs){
                const auto n=d.semanticBlobs[ref-1].rawBytes;if(n>scene.length-logical)return {};
                logical+=n;scene.ends.push_back(logical);used[ref-1]=true;
            }
            if(logical!=scene.length)return {};
        }
        if(std::find(used.begin(),used.end(),false)!=used.end())return {};
        return d;
    }catch(const std::bad_alloc&){return {};}
}
template<class Read> std::optional<std::string> ReadSemanticRange(const Directory& d,const Range& scene,std::uint64_t offset,std::size_t length,Read&& read){
    try{
        if(!d.semanticStorage||offset>scene.length||length>scene.length-offset||length>portable::kChunkBytes)return {};
        std::string out;out.reserve(length);
        auto pos=static_cast<std::size_t>(std::upper_bound(scene.ends.begin(),scene.ends.end(),offset)-scene.ends.begin());
        while(length){
            if(pos>=scene.refs.size())return {};
            const auto start=pos?scene.ends[pos-1]:0u;
            const auto& e=d.semanticBlobs[scene.refs[pos]-1];auto raw=read(e);
            if(!raw||raw->size()!=e.rawBytes)return {};
            const auto within=static_cast<std::size_t>(offset-start),n=(std::min)(length,raw->size()-within);
            out.append(raw->data()+within,n);offset+=n;length-=n;++pos;
        }
        return out;
    }catch(const std::bad_alloc&){return {};}
}
inline std::optional<Directory> Inspect(std::string_view header,std::uint64_t fileBytes){
    if(header.starts_with(kMagicV6))return InspectV6(header,fileBytes);
    if(header.starts_with(kMagicV8))return InspectV8(header,fileBytes);
    try{
        if(!header.starts_with(kMagic)||header.size()<kMagic.size()+16+8||fileBytes>portable::kMaxProjectBytes)return {};
        std::uint32_t headerBytes=0;std::memcpy(&headerBytes,header.data()+kMagic.size(),4);
        if(headerBytes<kMagic.size()+16+8||headerBytes>kMaxHeader||headerBytes>header.size()||headerBytes>fileBytes)return {};
        const auto prefix=header.substr(0,headerBytes-8);
        std::uint64_t checksum=0;std::memcpy(&checksum,header.data()+headerBytes-8,8);
        if(portable::Digest(prefix)!=checksum)return {};
        portable::Reader r(prefix.substr(kMagic.size()+4));Directory d;d.packed=true;
        std::uint32_t count=0,blobCount=0;r.Scalar(count);r.Scalar(d.startup);r.Scalar(blobCount);
        if(!r.ok||!count||count>kMaxScenes||!d.startup||d.startup>count||!blobCount||blobCount>kMaxBlobs)return {};
        auto name=[&]()->std::optional<std::wstring>{
            std::string raw;r.Text(raw,kMaxNameBytes);if(!r.ok)return {};
            auto n=DecodeName(raw);return n&&ValidName(*n)?std::move(n):std::nullopt;
        };
        auto title=name();if(!title)return {};d.name=std::move(*title);
        std::uint64_t expanded=0;d.scenes.reserve(count);
        std::vector<portable::ChunkIndex> indices;indices.reserve(count);
        for(std::uint32_t i=0;i<count;++i){
            Range scene;r.Scalar(scene.id);r.Scalar(scene.length);auto n=name();
            r.Text(scene.innerHeader,kMaxInnerHeader);
            if(!r.ok||!n||scene.id!=i+1||!scene.length||scene.length>portable::kMaxProjectBytes-expanded||
                !scene.innerHeader.starts_with(portable::kMagicV5))return {};
            auto index=portable::InspectChunkDirectory(scene.innerHeader,scene.length);
            if(!index||index->payloadOffset!=scene.innerHeader.size())return {};
            for(const auto& previous:d.scenes)if(previous.name==*n)return {};
            scene.name=std::move(*n);scene.refs.resize(index->entries.size());
            for(auto& ref:scene.refs){r.Scalar(ref);if(!r.ok||!ref||ref>blobCount)return {};}
            expanded+=scene.length;indices.push_back(std::move(*index));d.scenes.push_back(std::move(scene));
        }
        std::uint64_t end=headerBytes;d.blobs.resize(blobCount);
        for(auto& blob:d.blobs){
            r.Scalar(blob.length);r.Scalar(blob.digest);
            if(!r.ok||!blob.length||blob.length>portable::kChunkBytes||blob.length>fileBytes-end)return {};
            blob.offset=end;end+=blob.length;
        }
        if(r.Remaining()||end!=fileBytes)return {};
        std::vector<bool> used(blobCount);
        for(std::size_t i=0;i<d.scenes.size();++i)
            for(std::size_t j=0;j<d.scenes[i].refs.size();++j){
                const auto id=d.scenes[i].refs[j]-1;const auto& blob=d.blobs[id];const auto& e=indices[i].entries[j];
                if(blob.length!=e.storedBytes||blob.digest!=e.storedDigest)return {};
                used[id]=true;
            }
        if(std::find(used.begin(),used.end(),false)!=used.end())return {};
        return d;
    }catch(const std::bad_alloc&){return {};}
}
inline std::optional<Manifest> Decode(std::string_view bytes){
    try{
        auto dir=Inspect(bytes,bytes.size());if(!dir)return {};
        Manifest m{std::move(dir->name),dir->startup,{}};
        m.scenes.reserve(dir->scenes.size());
        if(dir->semanticStorage){
            std::uint64_t totalStored=0;
            for(auto& scene:dir->scenes){
                std::string raw;raw.reserve(static_cast<std::size_t>(scene.length));
                for(auto ref:scene.refs){
                    const auto& e=dir->semanticBlobs[ref-1];
                    auto decoded=portable::DecodeStoredChunk(bytes.substr(static_cast<std::size_t>(e.offset),e.storedBytes),e);
                    if(!decoded)return {};raw.append(*decoded);
                }
                if(raw.size()!=scene.length||!SemanticCuts(raw))return {};
                auto archive=portable::PackChunks(raw,{},nullptr,true,true);
                if(!archive||archive->size()>portable::kMaxProjectBytes-totalStored)return {};
                totalStored+=archive->size();
                m.scenes.push_back({scene.id,std::move(scene.name),std::make_shared<const std::string>(std::move(*archive))});
            }
            return m;
        }
        if(dir->packed){
            for(const auto& blob:dir->blobs)if(portable::Digest(bytes.substr(static_cast<std::size_t>(blob.offset),blob.length))!=blob.digest)return {};
            for(auto& scene:dir->scenes){
                std::string payload=std::move(scene.innerHeader);payload.reserve(static_cast<std::size_t>(scene.length));
                for(auto ref:scene.refs){const auto& blob=dir->blobs[ref-1];payload.append(bytes.substr(static_cast<std::size_t>(blob.offset),blob.length));}
                if(payload.size()!=scene.length)return {};
                m.scenes.push_back({scene.id,std::move(scene.name),std::make_shared<const std::string>(std::move(payload))});
            }
            return m;
        }
        for(auto& range:dir->scenes){
            const auto payload=bytes.substr(static_cast<std::size_t>(range.offset),static_cast<std::size_t>(range.length));
            if(!payload.starts_with(portable::kMagicV5)||portable::Digest(payload)!=range.digest||!portable::InspectChunks(payload))return {};
            m.scenes.push_back({range.id,std::move(range.name),std::make_shared<const std::string>(payload)});
        }
        return m;
    }catch(const std::bad_alloc&){return {};}
}
// Managed editor state can hold a verified immutable outer snapshot and only
// the changed per-scene archives. Keep the eager Decode API for explicit
// conversion/tests. Inactive stored bytes are checked at open, while their
// full logical/content validation happens only on activation or materialize.
inline std::optional<Manifest> OpenLazy(std::shared_ptr<const std::string> bytes){
    try{
        if(!bytes)return {};
        auto directory=Inspect(*bytes,bytes->size());if(!directory)return {};
        const auto view=std::string_view(*bytes);
        if(directory->semanticStorage){
            for(const auto& e:directory->semanticBlobs)
                if(portable::Digest(view.substr(static_cast<std::size_t>(e.offset),e.storedBytes))!=e.storedDigest)return {};
        }else if(directory->packed){
            for(const auto& e:directory->blobs)
                if(portable::Digest(view.substr(static_cast<std::size_t>(e.offset),e.length))!=e.digest)return {};
        }else for(const auto& scene:directory->scenes){
            const auto payload=view.substr(static_cast<std::size_t>(scene.offset),static_cast<std::size_t>(scene.length));
            if(!payload.starts_with(portable::kMagicV5)||portable::Digest(payload)!=scene.digest||!portable::InspectChunks(payload))return {};
        }
        Manifest m{directory->name,directory->startup,{}};
        for(const auto& scene:directory->scenes)m.scenes.push_back({scene.id,scene.name,{}});
        m.backing=std::make_shared<const LazyBacking>(LazyBacking{std::move(bytes),std::move(*directory)});
        return m;
    }catch(const std::bad_alloc&){return {};}
}
inline std::optional<std::string> ReadLogical(const LazyBacking& backing,const Range& scene){
    try{
        if(!backing.directory.semanticStorage)return {};
        std::string raw;raw.reserve(static_cast<std::size_t>(scene.length));
        const auto bytes=std::string_view(*backing.bytes);
        for(auto ref:scene.refs){
            const auto& e=backing.directory.semanticBlobs[ref-1];
            auto decoded=portable::DecodeStoredChunk(bytes.substr(static_cast<std::size_t>(e.offset),e.storedBytes),e);
            if(!decoded)return {};raw.append(*decoded);
        }
        if(raw.size()!=scene.length||!SemanticCuts(raw))return {};
        return raw;
    }catch(const std::bad_alloc&){return {};}
}
inline std::shared_ptr<const std::string> Archive(const Manifest& m,std::uint32_t id){
    try{
        const auto* scene=m.Find(id);if(!scene)return {};if(scene->bytes)return scene->bytes;
        if(!m.backing)return {};
        const auto& backing=*m.backing;const auto* range=backing.directory.Find(id);if(!range)return {};
        const auto bytes=std::string_view(*backing.bytes);
        if(backing.directory.semanticStorage){
            auto raw=ReadLogical(backing,*range);if(!raw)return {};
            auto archive=portable::PackChunks(*raw,{},nullptr,true,true);if(!archive)return {};
            return std::make_shared<const std::string>(std::move(*archive));
        }
        if(backing.directory.packed){
            std::string archive=range->innerHeader;archive.reserve(static_cast<std::size_t>(range->length));
            for(auto ref:range->refs){const auto& blob=backing.directory.blobs[ref-1];archive.append(bytes.substr(static_cast<std::size_t>(blob.offset),blob.length));}
            if(archive.size()!=range->length)return {};
            return std::make_shared<const std::string>(std::move(archive));
        }
        return std::make_shared<const std::string>(bytes.substr(static_cast<std::size_t>(range->offset),static_cast<std::size_t>(range->length)));
    }catch(const std::bad_alloc&){return {};}
}
inline bool DecodeScene(const Manifest& m,std::uint32_t id,Scene& scene,EditorOutlinerV1& tree,SourceCatalog& catalog,
    std::vector<portable::AssetRecord>* records=nullptr){
    try{
        const auto* record=m.Find(id);if(!record)return false;
        if(record->bytes)return portable::DecodeProject(*record->bytes,scene,tree,catalog,records);
        if(!m.backing)return false;
        const auto& backing=*m.backing;const auto* range=backing.directory.Find(id);if(!range)return false;
        if(backing.directory.semanticStorage){
            // No compression roundtrip: pass the actual validated V2 logical
            // payload and recomputed semantic directory into the V5 decoder.
            auto raw=ReadLogical(backing,*range);if(!raw)return false;
            const auto d=portable::InspectSemanticDirectory(*raw,raw->size());if(!d||!raw->starts_with("BESN"))return false;
            const auto inner=std::string_view(*raw).substr(d->prefixBytes);
            return inner.starts_with(portable::kMagicV2)&&portable::DecodeProject(inner,scene,tree,catalog,records,&d->index);
        }
        if(!backing.directory.packed){
            const auto payload=std::string_view(*backing.bytes).substr(static_cast<std::size_t>(range->offset),static_cast<std::size_t>(range->length));
            return portable::DecodeProject(payload,scene,tree,catalog,records);
        }
        const auto archive=Archive(m,id);return archive&&portable::DecodeProject(*archive,scene,tree,catalog,records);
    }catch(const std::bad_alloc&){return false;}
}
inline bool MaterializeAll(Manifest& m){
    try{
        auto next=m;std::uint64_t total=0;
        for(auto& scene:next.scenes){
            auto bytes=Archive(next,scene.id);if(!bytes||bytes->size()>portable::kMaxProjectBytes-total)return false;
            total+=bytes->size();scene.bytes=std::move(bytes);
        }
        next.backing.reset();if(!ValidManifest(next))return false;m=std::move(next);return true;
    }catch(const std::bad_alloc&){return false;}
}
// Conservative live working-set preflight without materializing inactive
// archives. V8 backing is counted by logical bytes, its compressed expansion
// is checked exactly when writing a complete archive as before.
inline bool WorkingBudget(const Manifest& m){
    try{
        if(!ValidName(m.name)||m.scenes.empty()||m.scenes.size()>kMaxScenes||!m.Find(m.startup))return false;
        std::uint64_t stored=0,logical=0;
        for(const auto& scene:m.scenes){
            if(scene.bytes){
                const auto ix=portable::InspectChunks(*scene.bytes);
                if(!ix||!scene.bytes->starts_with(portable::kMagicV5)||scene.bytes->size()>portable::kMaxProjectBytes-stored||
                  ix->decodedBytes>kMaxExpandedLogical-logical)return false;
                stored+=scene.bytes->size();logical+=ix->decodedBytes;
            }else{
                if(!m.backing)return false;
                const auto& d=m.backing->directory;const auto* r=d.Find(scene.id);if(!r)return false;
                if(d.semanticStorage){if(r->length>kMaxExpandedLogical-logical)return false;logical+=r->length;}
                else{if(r->length>portable::kMaxProjectBytes-stored)return false;stored+=r->length;}
            }
        }
        return true;
    }catch(const std::bad_alloc&){return false;}
}
struct LogicalOverride {std::uint32_t id=0;std::string_view bytes;};
struct IncrementalStats {
    std::size_t deferredScenes=0,logicalOverrides=0,materializedScenes=0,reusedFragments=0,newFragments=0,refs=0;
    std::uint64_t storedBytes=0;
};
// Incremental V8 writer with unchanged wire format. Deferred recipes refer
// to their original immutable blob pool; edited logical bytes are compared
// exactly against old and new candidates. Verify each reused old fragment's
// stored/raw integrity before publishing; do not reconstruct inactive scenes.
inline std::optional<std::string> EncodeSemanticIncremental(const Manifest& m,const LogicalOverride* changed=nullptr,IncrementalStats* stats=nullptr){
    try{
        if(!m.backing||!m.backing->directory.semanticStorage||!WorkingBudget(m)||
           (changed&&(!m.Find(changed->id)||changed->bytes.empty()||changed->bytes.size()>portable::kMaxProjectBytes)))return {};
        const auto& backing=*m.backing;const auto& old=backing.directory;
        const auto original=std::string_view(*backing.bytes);
        struct Stored {std::string owned;std::uint32_t oldId=0;portable::ChunkEntry entry;};
        std::vector<Stored> pool;
        using Key=std::pair<std::uint64_t,std::uint32_t>;
        std::map<Key,std::vector<std::uint32_t>> oldBuckets,newBuckets;
        for(std::size_t i=0;i<old.semanticBlobs.size();++i){const auto& e=old.semanticBlobs[i];oldBuckets[{e.rawDigest,e.rawBytes}].push_back(static_cast<std::uint32_t>(i+1));}
        std::vector<std::uint32_t> oldMap(old.semanticBlobs.size()+1);
        std::vector<bool> verified(old.semanticBlobs.size()+1);
        IncrementalStats measured;
        std::uint64_t expandedLogical=0,expandedStored=0;
        auto viewOld=[&](std::uint32_t id){const auto& e=old.semanticBlobs[id-1];return original.substr(static_cast<std::size_t>(e.offset),e.storedBytes);};
        auto readOld=[&](const portable::ChunkEntry& e){return portable::DecodeStoredChunk(original.substr(static_cast<std::size_t>(e.offset),e.storedBytes),e);};
        auto viewPool=[&](const Stored& e)->std::string_view{return e.oldId?viewOld(e.oldId):std::string_view(e.owned);};
        auto append=[&](Stored item)->std::uint32_t{
            const auto e=item.entry;
            if(pool.size()>=kMaxSemanticBlobs||e.storedBytes>portable::kMaxProjectBytes-measured.storedBytes)return 0;
            pool.push_back(std::move(item));const auto ref=static_cast<std::uint32_t>(pool.size());
            measured.storedBytes+=e.storedBytes;newBuckets[{e.rawDigest,e.rawBytes}].push_back(ref);return ref;
        };
        auto reuse=[&](std::uint32_t id)->std::uint32_t{
            if(!id||id>old.semanticBlobs.size())return 0;
            if(oldMap[id])return oldMap[id];
            const auto& e=old.semanticBlobs[id-1];
            if(!verified[id]){if(!readOld(e))return 0;verified[id]=true;}
            const auto ref=append({{},id,e});if(ref){oldMap[id]=ref;++measured.reusedFragments;}
            return ref;
        };
        auto match=[&](std::string_view data)->std::uint32_t{
            const Key key{portable::Digest(data),static_cast<std::uint32_t>(data.size())};
            if(auto it=newBuckets.find(key);it!=newBuckets.end())for(auto ref:it->second){
                const auto& item=pool[ref-1];const auto& e=item.entry;const auto stored=viewPool(item);
                if(e.codec==portable::ChunkCodec::Raw){if(stored==data)return ref;}
                else{auto decoded=portable::DecodeStoredChunk(stored,e);if(!decoded)return 0;if(*decoded==data)return ref;}
            }
            if(auto it=oldBuckets.find(key);it!=oldBuckets.end())for(auto id:it->second){
                const auto& e=old.semanticBlobs[id-1];
                auto decoded=readOld(e);if(!decoded)return 0;verified[id]=true;
                if(*decoded==data)return reuse(id);
            }
            auto compressed=data.size()>64?portable::CompressChunk(data):std::nullopt;
            std::string stored=compressed?std::move(*compressed):std::string(data);
            portable::ChunkEntry entry{0,key.second,static_cast<std::uint32_t>(stored.size()),
                compressed?portable::ChunkCodec::Lz:portable::ChunkCodec::Raw,portable::Digest(stored),key.first};
            const auto ref=append({std::move(stored),0,entry});if(ref)++measured.newFragments;return ref;
        };
        auto addRef=[&](std::vector<std::uint32_t>& refs,std::uint32_t ref){
            if(!ref||measured.refs>=kMaxSemanticRefs||pool[ref-1].entry.storedBytes>portable::kMaxProjectBytes-expandedStored)return false;
            expandedStored+=pool[ref-1].entry.storedBytes;refs.push_back(ref);++measured.refs;return true;
        };
        portable::Writer w;w.Raw(kMagicV8.data(),kMagicV8.size());w.Scalar(std::uint32_t{0});
        w.Scalar(static_cast<std::uint32_t>(m.scenes.size()));w.Scalar(m.startup);w.Scalar(std::uint32_t{0});
        const auto title=EncodeName(m.name);if(!title)return {};w.Text(*title,kMaxNameBytes);
        for(std::size_t i=0;i<m.scenes.size();++i){
            const auto& scene=m.scenes[i];const auto name=EncodeName(scene.name);
            if(!ValidName(scene.name)||!name||scene.id!=i+1)return {};
            for(std::size_t j=0;j<i;++j)if(m.scenes[j].name==scene.name)return {};
            std::vector<std::uint32_t> refs;std::uint64_t length=0;
            const bool overrideScene=changed&&changed->id==scene.id;
            if(!overrideScene&&!scene.bytes){
                const auto* recipe=old.Find(scene.id);if(!recipe)return {};
                // Verify actual semantic prefix using only its indexed ranges.
                auto prefix=ReadSemanticRange(old,*recipe,0,portable::kSemanticHeaderBytes,readOld);
                if(!prefix||!prefix->starts_with("BESN"))return {};
                std::uint32_t n=0;std::memcpy(&n,prefix->data()+4,4);
                if(n>portable::kMaxNamedSemanticBytes||n>recipe->length)return {};
                while(prefix->size()<n){auto part=ReadSemanticRange(old,*recipe,prefix->size(),
                    (std::min)(std::size_t(portable::kChunkBytes),n-prefix->size()),readOld);
                    if(!part)return {};prefix->append(*part);}
                if(!portable::InspectSemanticDirectory(*prefix,recipe->length))return {};
                length=recipe->length;refs.reserve(recipe->refs.size());
                for(auto id:recipe->refs)if(!addRef(refs,reuse(id)))return {};
                ++measured.deferredScenes;
            }else{
                std::optional<std::string> raw;std::string_view data;
                if(overrideScene){data=changed->bytes;++measured.logicalOverrides;}
                else{raw=portable::UnpackChunks(*scene.bytes);if(!raw)return {};data=*raw;++measured.materializedScenes;}
                const auto cuts=SemanticCuts(data);if(!cuts)return {};
                length=data.size();
                for(std::size_t k=1;k<cuts->size();++k)for(std::uint32_t pos=(*cuts)[k-1];pos<(*cuts)[k];){
                    const auto n=(std::min)(portable::kChunkBytes,(*cuts)[k]-pos);
                    if(!addRef(refs,match(data.substr(pos,n))))return {};pos+=n;
                }
            }
            if(!length||length>portable::kMaxProjectBytes||length>kMaxExpandedLogical-expandedLogical)return {};
            expandedLogical+=length;
            w.Scalar(scene.id);w.Scalar(length);w.Text(*name,kMaxNameBytes);
            w.Scalar(static_cast<std::uint32_t>(refs.size()));for(auto ref:refs)w.Scalar(ref);
        }
        // If this conservative expanded-fragment budget prevents reuse,
        // the editor falls back to the existing full materialized V8 writer.
        for(const auto& item:pool){const auto& e=item.entry;w.Scalar(e.rawBytes);w.Scalar(e.storedBytes);w.Scalar(e.codec);w.Scalar(e.storedDigest);w.Scalar(e.rawDigest);}
        if(!w.ok||pool.empty()||w.bytes.size()+8>kMaxSemanticHeader||measured.storedBytes>portable::kMaxProjectBytes-w.bytes.size()-8)return {};
        const auto headerBytes=static_cast<std::uint32_t>(w.bytes.size()+8),count=static_cast<std::uint32_t>(pool.size());
        std::memcpy(w.bytes.data()+kMagicV8.size(),&headerBytes,4);std::memcpy(w.bytes.data()+kMagicV8.size()+12,&count,4);
        w.Scalar(portable::Digest(w.bytes));for(const auto& blob:pool){const auto stored=viewPool(blob);w.Raw(stored.data(),stored.size());}
        if(!w.ok)return {};if(stats)*stats=measured;return std::move(w.bytes);
    }catch(const std::bad_alloc&){return {};}
}
inline bool Rename(Manifest& m,std::uint32_t id,std::wstring_view name){
    if(!m.Find(id)||!ValidName(name))return false;
    for(const auto& s:m.scenes)if(s.id!=id&&s.name==name)return false;
    try{m.scenes[id-1].name.assign(name);return true;}catch(const std::bad_alloc&){return false;}
}
inline bool Add(Manifest& m,std::wstring_view name,std::shared_ptr<const std::string> payload){
    if(m.scenes.size()>=kMaxScenes||!ValidName(name)||!payload||!payload->starts_with(portable::kMagicV5)||!portable::InspectChunks(*payload))return false;
    for(const auto& s:m.scenes)if(s.name==name)return false;
    try{m.scenes.push_back({static_cast<std::uint32_t>(m.scenes.size()+1),std::wstring(name),std::move(payload)});return true;}
    catch(const std::bad_alloc&){return false;}
}
} // namespace black::app::document::project
