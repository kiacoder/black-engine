#pragma once
#include "black_horizon_shadow_pages.h"
#include "scene.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace black::render {
// Directional-shadow planning compacts its input (e.g. excludes thin glass).
// Its CSR entries therefore index plan.casters, never renderer batch order.
// The caster ID uses the same generation-safe identity as the Scene's
// renderer-owned slot-to-batch map. Zero is reserved for invalid IDs.
constexpr std::uint64_t ShadowCasterIdV1(EntityHandle entity) noexcept {
    return entity.index!=UINT32_MAX ? ((std::uint64_t(entity.generation)<<32)|entity.index)+1u : 0u;
}

constexpr std::optional<EntityHandle> DecodeShadowCasterIdV1(std::uint64_t id) noexcept {
    if(!id)return {};
    const auto packed=id-1u;
    const EntityHandle entity{static_cast<std::uint32_t>(packed),static_cast<std::uint32_t>(packed>>32)};
    if(entity.index==UINT32_MAX)return {};
    return entity;
}

// entityAt(batch) must return the actual batch's EntityHandle; caller uses the
// existing renderer slot map. Reject stale generations and malformed plans
// instead of silently drawing a different mesh into a reusable shadow tile.
template<class EntityAt>
std::optional<std::uint32_t> ResolveShadowCasterBatchV1(
    const horizon::DirectionalShadowPlanV1& plan,std::uint32_t compactIndex,
    std::span<const std::uint32_t> slotToBatch,std::size_t batchCount,
    const EntityAt& entityAt) noexcept {
    if(compactIndex>=plan.casters.size())return {};
    const auto entity=DecodeShadowCasterIdV1(plan.casters[compactIndex].id);
    if(!entity||entity->index>=slotToBatch.size())return {};
    const auto batch=slotToBatch[entity->index];
    if(batch==UINT32_MAX||batch>=batchCount||entityAt(batch)!=*entity)return {};
    return batch;
}
} // namespace black::render
