#pragma once
#include "rhi_types.h"
#include <array>
#include <cstdint>
namespace black::rhi {
struct MaterialSnapshotKeyV1 {
    PipelineHandle pipeline{};
    std::array<TextureHandle,7> textures{};
    std::array<BufferHandle,16> uniforms{};
    bool operator==(const MaterialSnapshotKeyV1&) const noexcept=default;
    std::size_t Bucket() const noexcept {
        std::uint64_t hash=0xcbf29ce484222325ull;
        const auto add=[&](Handle h){hash^=(std::uint64_t(h.generation)<<32)|h.index;hash*=0x100000001b3ull;};
        add(pipeline);for(unsigned i=0;i<6;++i)add(textures[i]);if(textures[6])add(textures[6]);for(auto h:uniforms)add(h);
        hash^=hash>>32;hash^=hash>>16;
        return static_cast<std::size_t>(hash)&31u;
    }
};
template<class Value> class MaterialSnapshotCacheV1 {
    struct Entry {MaterialSnapshotKeyV1 key{};Value value{};bool valid=false;};
    struct Set {std::array<Entry,2> entries{};unsigned next=0;};
    std::array<Set,32> sets_{};
    Entry last_{};
public:
    void Clear() noexcept {last_.valid=false;for(auto& s:sets_){s.next=0;for(auto& e:s.entries)e.valid=false;}}
    const Value* Find(const MaterialSnapshotKeyV1& k,bool multi) noexcept {
        if(last_.valid&&last_.key==k)return &last_.value;
        if(!multi)return nullptr;
        auto& s=sets_[k.Bucket()];
        for(auto& e:s.entries)if(e.valid&&e.key==k){last_=e;return &last_.value;}
        return nullptr;
    }
    void Store(const MaterialSnapshotKeyV1& k,Value v,bool multi) noexcept {
        last_={k,v,true};
        if(multi){auto& s=sets_[k.Bucket()];s.entries[s.next]=last_;s.next^=1u;}
    }
};
}
