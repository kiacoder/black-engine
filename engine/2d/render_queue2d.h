#pragma once
#include "sprite2d.h"
#include "clip2d.h"
#include <algorithm>
#include <cstddef>
#include <vector>

namespace black::two_d {
enum class Blend2D { opaque, alpha, additive };
enum class Filter2D { nearest, linear };
struct Material2D {
    std::uint64_t texture=0;
    Blend2D blend=Blend2D::alpha;
    Filter2D filter=Filter2D::linear;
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
        if (clip && !clip->valid()) throw std::invalid_argument("invalid clip");
        auto vertices=sprite_vertices(sprite);
        if (clip && clip->empty()) return;
        draws_.push_back({layer,order,material,vertices,clip});
    }
    void clear() noexcept { draws_.clear(); }
    std::size_t size() const noexcept { return draws_.size(); }
    Prepared2D prepare(std::size_t max_sprites_per_batch=16384) const {
        if (max_sprites_per_batch==0 || max_sprites_per_batch>16384)
            throw std::invalid_argument("2D batch limit must be in [1,16384]");
        Prepared2D result;
        result.draws=draws_;
        // Painter ordering: ties retain submission order, even across textures.
        std::stable_sort(result.draws.begin(),result.draws.end(),[](const auto& a,const auto& b){
            return a.layer!=b.layer ? a.layer<b.layer : a.order<b.order;
        });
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
};
} // namespace black::two_d
