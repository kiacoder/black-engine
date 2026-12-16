#pragma once
#include "geometry2d.h"
#include <span>
namespace black::two_d {
// Merge already prepared sources in caller order, preserving equal-key ties.
// Rebuild batches rather than using source batch offsets.
inline Prepared2D merge_draws_2d(std::span<const Prepared2D> sources,std::size_t max_batch=16384) {
    if (!max_batch||max_batch>16384) throw std::invalid_argument("invalid merge batch size");
    Prepared2D result;
    for (const auto& source:sources) {
        std::size_t next=0;
        for (const auto& batch:source.batches) {
            if (batch.first!=next) throw std::invalid_argument("noncontiguous source batches");
            expand_batch(source,batch);
            next+=batch.count;
        }
        if (next!=source.draws.size()) throw std::invalid_argument("incomplete source batches");
        result.draws.insert(result.draws.end(),source.draws.begin(),source.draws.end());
    }
    std::stable_sort(result.draws.begin(),result.draws.end(),[](const auto& a,const auto& b) {
        return a.layer!=b.layer?a.layer<b.layer:a.order<b.order;
    });
    for (std::size_t i=0;i<result.draws.size();++i) {
        const auto& d=result.draws[i];
        if (result.batches.empty()||result.batches.back().material!=d.material||
            result.batches.back().clip!=d.clip||result.batches.back().count==max_batch)
            result.batches.push_back({d.material,i,1,d.clip});
        else ++result.batches.back().count;
    }
    return result;
}
} // namespace black::two_d
