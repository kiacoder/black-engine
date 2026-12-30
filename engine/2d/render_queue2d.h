#pragma once
#include "sprite2d.h"
#include "clip2d.h"
#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace black::two_d {
enum class Blend2D { opaque, alpha, additive };
enum class Filter2D { nearest, linear };
inline constexpr bool valid_blend_2d(Blend2D mode) noexcept {
    return mode==Blend2D::opaque||mode==Blend2D::alpha||mode==Blend2D::additive;
}
inline constexpr bool valid_filter_2d(Filter2D filter) noexcept {
    return filter==Filter2D::nearest||filter==Filter2D::linear;
}
struct Material2D {
    std::uint64_t texture=0;
    Blend2D blend=Blend2D::alpha;
    Filter2D filter=Filter2D::linear;
    constexpr bool valid() const noexcept {return valid_blend_2d(blend)&&valid_filter_2d(filter);}
    constexpr bool operator==(const Material2D& r) const noexcept {
        return texture==r.texture && blend==r.blend && filter==r.filter;
    }
};
struct Draw2D {
    std::int32_t layer=0;
    std::int32_t order=0;
    Material2D material{};
    std::array<Vertex2D,4> vertices{};
    OptionalClip2D clip{};
};
struct Batch2D {
    Material2D material;
    std::size_t first;
    std::size_t count;
    OptionalClip2D clip{};
};
struct Prepared2D {
    std::vector<Draw2D> draws;
    std::vector<Batch2D> batches;
};
class RenderQueue2D {
    std::vector<Draw2D> draws_;
public:
    void submit(const Sprite2D& sprite,Material2D material={},std::int32_t layer=0,
                std::int32_t order=0,OptionalClip2D clip=std::nullopt) {
        if (!material.valid()) throw std::invalid_argument("invalid material");
        if (clip && !clip->valid()) throw std::invalid_argument("invalid clip");
        auto vertices=sprite_vertices(sprite);
        if (clip && clip->empty()) return;
        draws_.push_back({layer,order,material,vertices,clip});
    }
    void clear() noexcept { draws_.clear(); }
    std::size_t size() const noexcept { return draws_.size(); }
private:
    static void validate_batch_limit(std::size_t max_sprites_per_batch) {
        if (max_sprites_per_batch==0 || max_sprites_per_batch>16384)
            throw std::invalid_argument("2D batch limit must be in [1,16384]");
    }
    static Prepared2D prepare_owned(std::vector<Draw2D> draws,std::size_t max_sprites_per_batch) {
        Prepared2D result;
        result.draws=std::move(draws);
        // Painter ordering: ties retain submission order, even across textures.
        // Monotonic queues (including row-major tiles) need no sort.
        const auto less=[](const auto& a,const auto& b) {
            return a.layer!=b.layer ? a.layer<b.layer : a.order<b.order;
        };
        if(!std::is_sorted(result.draws.begin(),result.draws.end(),less))
            std::stable_sort(result.draws.begin(),result.draws.end(),less);
        for (std::size_t i=0;i<result.draws.size();++i) {
            const auto& draw=result.draws[i];
            if (result.batches.empty() || !(result.batches.back().material==draw.material) ||
                result.batches.back().clip!=draw.clip ||
                result.batches.back().count==max_sprites_per_batch)
                result.batches.push_back({draw.material,i,1,draw.clip});
            else ++result.batches.back().count;
        }
        return result;
    }
public:
    // Reusable queue: existing non-consuming API and painter order.
    Prepared2D prepare(std::size_t max_sprites_per_batch=16384) const {
        validate_batch_limit(max_sprites_per_batch);
        return prepare_owned(draws_,max_sprites_per_batch);
    }
    // One-shot queue: transfer its draw storage without copying. Invalid
    // limits leave the queue intact; once accepted, the queue is consumed
    // even if subsequent preparation cannot allocate the batch storage.
    Prepared2D prepare_consume(std::size_t max_sprites_per_batch=16384) {
        validate_batch_limit(max_sprites_per_batch);
        auto owned=std::move(draws_);
        draws_.clear();
        return prepare_owned(std::move(owned),max_sprites_per_batch);
    }
};
} // namespace black::two_d
