#pragma once
#include "rhi_types.h"
#include <array>
#include <cstdint>
#include <string_view>
namespace black::rhi {
// Default to bounded multi-material reuse. Explicit 0/1/2 preserve the
// existing diagnostic A/B modes; malformed nonempty values refuse reuse.
constexpr unsigned MaterialSnapshotModeV1(std::string_view flag) noexcept {
    return flag.empty() || flag=="2" ? 2u : flag=="1" ? 1u : 0u;
}
inline constexpr std::size_t kMaterialSnapshotSetsV1=128;
inline constexpr std::size_t kMaterialSnapshotWaysV1=2;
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
        return static_cast<std::size_t>(hash)&(kMaterialSnapshotSetsV1-1u);
    }
};
template<class Value> class MaterialSnapshotCacheV1 {
    struct Entry {MaterialSnapshotKeyV1 key{};Value value{};std::uint64_t epoch=0;};
    struct Set {std::array<Entry,kMaterialSnapshotWaysV1> entries{};unsigned next=0;std::uint64_t epoch=0;};
    std::array<Set,kMaterialSnapshotSetsV1> sets_{};
    Entry last_{};
    std::uint64_t epoch_=1;
public:
    // Command-list epochs invalidate metadata in O(1), without touching old
    // immutable native descriptor storage. Even epoch wrap fails closed.
    void Clear() noexcept {
        if(++epoch_==0){sets_={};last_={};epoch_=1;}
    }
    const Value* Find(const MaterialSnapshotKeyV1& k,bool multi) noexcept {
        if(last_.epoch==epoch_&&last_.key==k)return &last_.value;
        if(!multi)return nullptr;
        auto& s=sets_[k.Bucket()];
        if(s.epoch!=epoch_)return nullptr;
        for(auto& e:s.entries)if(e.epoch==epoch_&&e.key==k){last_=e;return &last_.value;}
        return nullptr;
    }
    void Store(const MaterialSnapshotKeyV1& k,Value v,bool multi) noexcept {
        last_={k,v,epoch_};
        if(multi){
            auto& s=sets_[k.Bucket()];
            if(s.epoch!=epoch_){s.epoch=epoch_;s.next=0;}
            s.entries[s.next]=last_;s.next^=1u;
        }
    }
};
}
