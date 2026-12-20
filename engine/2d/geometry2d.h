#pragma once
#include "render_queue2d.h"

namespace black::two_d {
struct GeometryBatch2D {
    Material2D material{};
    OptionalClip2D clip{};
    std::vector<Vertex2D> vertices;
    std::vector<std::uint16_t> indices;
};
// Validate geometry without allocating a vertex or index copy.
inline void validate_batch_2d(const Prepared2D& prepared,const Batch2D& batch) {
    if (!batch.material.valid() || !batch.count || batch.count>16384 || batch.first>prepared.draws.size() ||
        batch.count>prepared.draws.size()-batch.first || (batch.clip && !batch.clip->valid()))
        throw std::invalid_argument("invalid geometry batch");
    for (std::size_t i=0;i<batch.count;++i) {
        const auto& draw=prepared.draws[batch.first+i];
        if (!(draw.material==batch.material) || draw.clip!=batch.clip)
            throw std::invalid_argument("inconsistent batch state");
        for (const auto& vertex:draw.vertices)
            if (!finite(vertex.position) || !finite(vertex.uv))
                throw std::invalid_argument("invalid batch vertex");
    }
}
// Each batch has its own local 16-bit indices and contiguous vertex stream.
inline GeometryBatch2D expand_batch(const Prepared2D& prepared,const Batch2D& batch) {
    validate_batch_2d(prepared,batch);
    GeometryBatch2D result{batch.material,batch.clip,{},{}};
    result.vertices.reserve(batch.count*4);
    result.indices.reserve(batch.count*6);
    for (std::size_t i=0;i<batch.count;++i) {
        const auto& draw=prepared.draws[batch.first+i];
        result.vertices.insert(result.vertices.end(),draw.vertices.begin(),draw.vertices.end());
        for (auto index:sprite_indices)
            result.indices.push_back(static_cast<std::uint16_t>(i*4+index));
    }
    return result;
}
} // namespace black::two_d
