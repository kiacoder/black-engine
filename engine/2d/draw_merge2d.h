#pragma once
#include "geometry2d.h"
#include <span>
namespace black::two_d {
struct DrawMergeBudget2D {
    std::size_t max_sources=4096;
    std::size_t max_draws=65536;
};
// Validate the entire source without allocating expanded geometry.
// Kept separate from H-007's validate_batch_2d to avoid duplicate symbol
// or competing edits to geometry2d.h when the branches are integrated.
inline void validate_merge_source_2d(const Prepared2D& source) {
    std::size_t next=0;
    for(const auto& batch:source.batches) {
        if(batch.first!=next||!batch.count||batch.count>16384||
           next>source.draws.size()||batch.count>source.draws.size()-next||
           !batch.material.valid()||(batch.clip&&!batch.clip->valid()))
            throw std::invalid_argument("invalid source batch");
        for(std::size_t i=0;i<batch.count;++i) {
            const auto& d=source.draws[next+i];
            if(d.material!=batch.material||d.clip!=batch.clip)
                throw std::invalid_argument("inconsistent source state");
            for(const auto& v:d.vertices)
                if(!finite(v.position)||!finite(v.uv)) throw std::invalid_argument("invalid source vertex");
        }
        next+=batch.count;
    }
    if(next!=source.draws.size()) throw std::invalid_argument("incomplete source batches");
}
// Merge already prepared sources in caller order, preserving equal-key ties.
// Rebuild batches rather than using source batch offsets.
inline Prepared2D merge_draws_2d(std::span<const Prepared2D> sources,std::size_t max_batch=16384,DrawMergeBudget2D budget={}) {
    if (!max_batch||max_batch>16384) throw std::invalid_argument("invalid merge batch size");
    if(sources.size()>budget.max_sources) throw std::length_error("merge source budget exceeded");
    std::size_t total=0;
    for(const auto& source:sources) {
        if(source.draws.size()>budget.max_draws-total)
            throw std::length_error("merge draw budget exceeded");
        total+=source.draws.size();
        if(source.batches.size()>source.draws.size())
            throw std::invalid_argument("too many source batches");
    }
    for(const auto& source:sources) validate_merge_source_2d(source);
    Prepared2D result;
    result.draws.reserve(total);
    for(const auto& source:sources) {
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
