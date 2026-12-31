#pragma once

#include "black_horizon.h"
#include "black_horizon_clustered_lighting.h"
#include "black_horizon_atmosphere.h"
#include "black_horizon_baked_sky.h"
#include "black_horizon_weather_environment.h"
#include "mesh.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace black {

struct EntityHandle {
    std::uint32_t index = UINT32_MAX;
    std::uint32_t generation = 0;
    friend bool operator==(EntityHandle, EntityHandle) = default;
    explicit operator bool() const noexcept { return index != UINT32_MAX; }
};

struct SceneEntity {
    EntityHandle handle;
    MeshInstance instance;
};

class Scene {
public:
    EntityHandle Add(MeshInstance instance);
    // Bounded structural batches preflight every member and complete all
    // allocations before any live slot is changed. Caller owns output storage.
    static constexpr std::size_t kStructureBatchLimitV1=128;
    bool AddBatchV1(std::span<const MeshInstance> instances,std::span<EntityHandle> output);
    bool RemoveBatchV1(std::span<const EntityHandle> handles);
    bool Update(EntityHandle handle, MeshInstance instance);
    bool UpdateTransform(EntityHandle handle, const math::Mat4& world);
    bool SetBlackMeshLodEnabled(EntityHandle handle, bool enabled);
    bool IsBlackMeshLodEnabled(EntityHandle handle) const noexcept;
    bool Remove(EntityHandle handle);
    bool SetLightingV1(const horizon::SceneLightingV1& lighting) noexcept;
    // Authored lights in world space, stable order; no silent truncation.
    bool SetLocalLightsV1(std::span<const horizon::LocalLightV1>);
    std::span<const horizon::LocalLightV1> LocalLightsV1() const noexcept {return localLights_;}
    std::uint64_t LocalLightsRevisionV1() const noexcept {return localLightsRevision_;}
    // Transform authored world-space records into +Z-forward view space
    // and pack the shared 16-word GPU ABI. Requires a rigid RH view matrix.
    bool PackLocalLightsViewV1(const math::Mat4& view,std::vector<std::uint32_t>& output) const;
    // Reuse a caller-owned scratch buffer; output remains unchanged on failure.
    bool PackLocalLightsViewV1(const math::Mat4& view,std::vector<std::uint32_t>& output,
                               std::vector<std::uint32_t>& scratch) const;
    // Hybrid GPU position ABI: records already contain world positions;
    // patch only spot directions using the exact CPU view-space reference.
    bool PatchLocalLightViewSpotAxesV1(const math::Mat4& view,std::vector<std::uint32_t>& records) const;
    bool SetSunAnglesV1(float azimuthRadians,
                        float elevationRadians) noexcept;
    const horizon::SceneLightingV1& LightingV1() const noexcept {
        return lighting_;
    }
    bool SetAtmosphereV1(
        const horizon::SceneAtmosphereV1& atmosphere) noexcept;
    const horizon::SceneAtmosphereV1& AtmosphereV1() const noexcept {
        return atmosphere_;
    }
    // Setter is transactional: bad editor values leave the prior look intact.
    bool SetBakedSkyLayerV1(horizon::BakedSkyLayerV1 sky) noexcept {
        if(!horizon::ValidateBakedSkyLayerV1(sky))return false;
        bakedSky_=std::move(sky);++revision_;++bakedSkyRevision_;return true;
    }
    const horizon::BakedSkyLayerV1& BakedSkyLayerV1() const noexcept {return bakedSky_;}
    std::uint64_t BakedSkyRevisionV1() const noexcept {return bakedSkyRevision_;}
    bool SetWeatherV1(const horizon::WeatherEnvironmentV1& weather,
                      const horizon::WeatherProviderRegistryV1& providers);
    // Edit one cloud without rebuilding or aliasing the rest of the weather
    // environment. All edits are transactional and use the same provider
    // validation as SetWeatherV1. Placement origin, wind and time offset are
    // deliberately kept together so local clouds can be moved and advected.
    bool SetCloudLayerV1(std::size_t index,const horizon::CloudLayerV1& layer,
                         const horizon::WeatherProviderRegistryV1& providers);
    bool SetCloudPlacementV1(std::size_t index,const horizon::WeatherPlacementV1& placement,
                             const horizon::WeatherProviderRegistryV1& providers);
    bool SetCloudDensityParametersV1(std::size_t index,std::span<const float> parameters,
                                     const horizon::WeatherProviderRegistryV1& providers);
    bool SetCloudLightingParametersV1(std::size_t index,std::span<const float> parameters,
                                      const horizon::WeatherProviderRegistryV1& providers);
    const horizon::WeatherEnvironmentV1& WeatherV1() const noexcept { return weather_; }
    std::uint64_t WeatherRevision() const noexcept { return weatherRevision_; }
    bool GetTransform(EntityHandle handle, math::Mat4& outWorld) const noexcept;
    std::shared_ptr<const MeshData> GetMesh(EntityHandle handle) const noexcept;
    bool IsAlive(EntityHandle handle) const noexcept;
    // Owning snapshot: retain this for async work and callers that need to
    // mutate the scene while consuming the snapshot.
    std::vector<SceneEntity> Enumerate() const;

    // Synchronous read-only traversal in the same stable slot order as
    // Enumerate. No ownership/transform copies or traversal allocation.
    // Visitor(handle, const mesh owner&, const world&) returns true to
    // continue; false stops. Borrowed references must not escape the callback
    // and the scene must not be mutated or accessed concurrently during it.
    // Detect a mutation via another alias before visiting any further slots.
    template<class Visitor>
    bool VisitEntitiesV1(Visitor&& visitor) const {
        const auto identity=IdentityV1(),revision=Revision();
        for(std::uint32_t i=0;i<generations_.size();++i){
            if(!occupied_[i])continue;
            if(!visitor(EntityHandle{i,generations_[i]},meshes_[i],worlds_[i]))
                return false;
            if(IdentityV1()!=identity||Revision()!=revision)return false;
        }
        return true;
    }

    // Copies the deduplicated list of entity indices whose transforms changed
    // since the last ConsumeDirtyTransforms call (O(dirty) fast path §4.16).
    void ConsumeDirtyTransforms(std::vector<std::uint32_t>& outIndices);
    // Non-consuming view of the legacy deduplicated dirty set. Consuming
    // or clearing it does not affect the per-observer change inventory.
    void GetDirtyTransforms(std::vector<std::uint32_t>& outIndices) const;
    void ClearDirtyTransforms() noexcept;

    // Immutable per-observer transform query. identity and since belong to
    // the same scene revision domain; invalid cursors leave output unchanged.
    // Includes each currently live slot changed after since once, in no
    // specified order. Structural/mesh/LOD changes still require reconciliation.
    // Recent consumers walk only the bounded journal of mutations since their
    // cursor; older consumers scan latest per-slot revisions instead.
    static constexpr std::size_t kTransformJournalCapacityV1 = 4096;
    bool GetTransformChangesSince(std::uint64_t identity,std::uint64_t since,
                                  std::vector<std::uint32_t>& outIndices) const;

    std::uint64_t IdentityV1() const noexcept { return identity_.value; }
    std::uint64_t Revision() const noexcept { return revision_; }
    std::uint64_t StructureRevision() const noexcept { return structureRevision_; }
    std::uint64_t TransformRevision() const noexcept { return transformRevision_; }
    std::uint64_t MeshRevision() const noexcept { return meshRevision_; }
    std::uint64_t LodRevision() const noexcept { return lodRevision_; }
    std::uint64_t LightingRevision() const noexcept {
        return lightingRevision_;
    }
    std::uint64_t AtmosphereRevision() const noexcept {
        return atmosphereRevision_;
    }
    std::size_t Size() const noexcept { return liveCount_; }
    std::size_t SlotCapacity() const noexcept { return generations_.size(); }
    static bool ValidateMeshData(const MeshData& mesh) noexcept;

private:
    // A scene's revisions are only meaningful within its lifetime.
    struct Identity {
        inline static std::atomic<std::uint64_t> next{1};
        std::uint64_t value=next.fetch_add(1,std::memory_order_relaxed);
        Identity() noexcept=default;
        Identity(const Identity&) noexcept:Identity(){}
        Identity(Identity&& other) noexcept:Identity(){other.renew();}
        Identity& operator=(const Identity& other) noexcept {if(this!=&other)renew();return *this;}
        Identity& operator=(Identity&& other) noexcept {if(this!=&other){renew();other.renew();}return *this;}
        void renew() noexcept {value=next.fetch_add(1,std::memory_order_relaxed);}
    } identity_;
    EntityHandle AddValidated(MeshInstance instance);
    void ReserveSlots(std::size_t count);
    void MarkTransformDirty(std::uint32_t index);
    void RecordTransformChange(std::uint32_t index) noexcept;

    // Data-Oriented SoA storage (§4.15): hot transform matrices live in a
    // contiguous array completely separated from shared_ptr mesh owners.
    std::vector<math::Mat4> worlds_;
    std::vector<std::shared_ptr<const MeshData>> meshes_;
    std::vector<std::uint32_t> generations_;
    std::vector<std::uint8_t> occupied_;
    std::vector<std::uint8_t> blackMeshLodEnabled_;
    std::vector<std::uint32_t> free_;

    // Legacy dirty-bitset + deduplicated index list. Kept for explicit
    // callers; renderers do not consume or clear this state.
    std::vector<std::uint64_t> dirtyBits_;
    std::vector<std::uint32_t> dirtyIndices_;

    struct TransformChange {
        std::uint64_t revision;
        std::uint32_t index;
    };
    // Authoritative latest transform revision by slot, plus a bounded
    // history for incremental observers. A removed/recycled slot has no
    // transform-change stamp until updated in its new generation.
    std::vector<std::uint64_t> transformRevisionsBySlot_;
    std::vector<TransformChange> transformJournal_;
    std::size_t transformJournalNext_=0;

    std::uint64_t revision_ = 0;
    std::uint64_t structureRevision_ = 0;
    std::uint64_t transformRevision_ = 0;
    std::uint64_t meshRevision_ = 0;
    std::uint64_t lodRevision_ = 0;
    std::uint64_t lightingRevision_ = 0;
    std::uint64_t atmosphereRevision_ = 0;
    std::uint64_t weatherRevision_ = 0;
    std::uint64_t bakedSkyRevision_ = 0;
    horizon::WeatherEnvironmentV1 weather_{};
    horizon::BakedSkyLayerV1 bakedSky_{};
    horizon::SceneLightingV1 lighting_{};
    std::vector<horizon::LocalLightV1> localLights_;
    std::uint64_t localLightsRevision_=0;
    horizon::SceneAtmosphereV1 atmosphere_{};
    std::size_t liveCount_ = 0;
};

} // namespace black
