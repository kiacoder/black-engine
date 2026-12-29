#include "scene.h"
#include "engine_limits.h"
#include "geometry_validation.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <new>

namespace black {
namespace {

template <typename T>
bool same_mesh_identity(const std::shared_ptr<T>& a, const std::shared_ptr<T>& b) noexcept {
    // Aliasing shared_ptr instances can own the same allocation but point to
    // distinct MeshData objects. Both the object and owner identify geometry.
    return a.get() == b.get() && !a.owner_before(b) && !b.owner_before(a);
}

// Shared CPU reference for spot direction. The authored direction is
// deliberately not rounded to a normalized float before rotation.
bool packSpotAxis(const horizon::LocalLightV1& l,const math::Mat4& view,float (&out)[3]){
    if(!l.spot){out[0]=0;out[1]=0;out[2]=1;return true;}
    double dir[3]{};
    for(int i=0;i<3;++i)for(int k=0;k<3;++k)dir[i]+=double(l.direction[k])*view.at(k,i);
    const double len=std::sqrt(dir[0]*dir[0]+dir[1]*dir[1]+dir[2]*dir[2]);
    if(!std::isfinite(len)||len<=0)return false;
    out[0]=float(dir[0]/len);out[1]=float(dir[1]/len);out[2]=float(-dir[2]/len);
    return true;
}
} // namespace

bool Scene::SetLocalLightsV1(std::span<const horizon::LocalLightV1> lights){
    if(!limits::Within(limits::Kind::LocalLights,lights.size()))return false;
    for(const auto& l:lights)if(!horizon::Validate(l))return false;
    if(std::equal(lights.begin(),lights.end(),localLights_.begin(),localLights_.end()))return true;
    std::vector<horizon::LocalLightV1> next(lights.begin(),lights.end());
    localLights_=std::move(next);++localLightsRevision_;++revision_;return true;
}

bool Scene::PackLocalLightsViewV1(const math::Mat4& view,std::vector<std::uint32_t>& output) const {
    std::vector<std::uint32_t> scratch;
    return PackLocalLightsViewV1(view,output,scratch);
}

bool Scene::PackLocalLightsViewV1(const math::Mat4& view,std::vector<std::uint32_t>& output,
                                  std::vector<std::uint32_t>& words) const {
    if (&output==&words) return false;
    for(float x:view.values)if(!std::isfinite(x))return false;
    if(view.at(0,3)!=0||view.at(1,3)!=0||view.at(2,3)!=0||view.at(3,3)!=1)return false;
    for(int i=0;i<3;++i)for(int j=i;j<3;++j){
        double dot=0;for(int k=0;k<3;++k)dot+=double(view.at(k,i))*view.at(k,j);
        if(std::abs(dot-(i==j?1.:0.))>1.e-5)return false;
    }
    words.clear();words.reserve(localLights_.size()*16);
    const auto put=[&](float f){words.push_back(std::bit_cast<std::uint32_t>(f));};
    for(const auto& l:localLights_){
        math::Vec3 p{};
        if(!math::TryTransformPoint({l.position[0],l.position[1],l.position[2]},view,p))return false;
        put(p.x);put(p.y);put(-p.z);put(l.radius);
        for (float c : l.color) put(c);
        put(l.intensityCandela);
        float axis[3]{};
        if(!packSpotAxis(l,view,axis))return false;
        for(float x:axis)put(x);
        put(l.outerCos);words.push_back(l.spot?1u:0u);put(l.innerCos);words.push_back(0);words.push_back(0);
    }
    output.swap(words);return true;
}

bool Scene::PatchLocalLightViewSpotAxesV1(const math::Mat4& view,std::vector<std::uint32_t>& records) const {
    if(records.size()!=localLights_.size()*16)return false;
    for(float f:view.values)if(!std::isfinite(f))return false;
    // Validate every spot before mutating any output.
    for(const auto& l:localLights_)if(l.spot){float axis[3]{};if(!packSpotAxis(l,view,axis))return false;}
    for(std::size_t i=0;i<localLights_.size();++i){
        if(!localLights_[i].spot)continue;
        float axis[3]{};packSpotAxis(localLights_[i],view,axis);
        for(unsigned j=0;j<3;++j)records[i*16+8+j]=std::bit_cast<std::uint32_t>(axis[j]);
    }
    return true;
}

bool Scene::ValidateMeshData(const MeshData& mesh) noexcept {
    if (mesh.vertices.size() > std::numeric_limits<std::uint32_t>::max() ||
        mesh.indices.size() > std::numeric_limits<std::uint32_t>::max()) return false;
    if (!ValidateMeshAttributeStreams(mesh)) return false;
    for (const auto& v : mesh.vertices) {
        for (float x : v.position) if (!std::isfinite(x)) return false;
        for (float x : v.color) if (!std::isfinite(x)) return false;
    }
    const geometry::MeshInput input{mesh.vertices.size(), sizeof(MeshVertex),
        mesh.indices.empty() ? nullptr : mesh.indices.data(), mesh.indices.size(),
        std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint32_t>::max(), !mesh.vertices.empty()};
    return static_cast<bool>(geometry::ValidateMesh(input));
}

void Scene::MarkTransformDirty(std::uint32_t index) {
    const std::size_t wordIndex = index >> 6;
    const std::uint64_t bit = 1ull << (index & 63u);
    if (wordIndex >= dirtyBits_.size()) {
        dirtyBits_.resize(wordIndex + 1, 0ull);
    }
    if ((dirtyBits_[wordIndex] & bit) == 0ull) {
        // Publish the bit only after the index allocation succeeds.
        dirtyIndices_.push_back(index);
        dirtyBits_[wordIndex] |= bit;
    }
}

void Scene::RecordTransformChange(std::uint32_t index) noexcept {
    transformRevisionsBySlot_[index] = transformRevision_;
    // Stamps remain authoritative if optional journal storage cannot grow.
    // Drop the incomplete journal so every older consumer safely scans.
    try {
        const TransformChange change{transformRevision_,index};
        if (transformJournal_.size() < kTransformJournalCapacityV1) {
            const auto count=transformJournal_.size();
            if(count==transformJournal_.capacity())
                transformJournal_.reserve((std::min)(kTransformJournalCapacityV1,count+count/2u+1u));
            transformJournal_.push_back(change);
            transformJournalNext_=transformJournal_.size()%kTransformJournalCapacityV1;
        } else {
            transformJournal_[transformJournalNext_]=change;
            transformJournalNext_=(transformJournalNext_+1u)%kTransformJournalCapacityV1;
        }
    } catch (const std::bad_alloc&) {
        transformJournal_.clear();
        transformJournalNext_=0;
    }
}

bool Scene::GetTransformChangesSince(std::uint64_t identity,std::uint64_t since,
                                     std::vector<std::uint32_t>& outIndices) const {
    if (identity != IdentityV1() || since > transformRevision_) return false;
    outIndices.clear();
    if (since == transformRevision_) return true;

    const auto count=transformJournal_.size();
    const auto oldest=count==kTransformJournalCapacityV1 ? transformJournalNext_ : 0u;
    const auto newest=oldest ? oldest-1u : count ? count-1u : 0u;
    if (count && transformJournal_[newest].revision == transformRevision_ &&
        since >= transformJournal_[oldest].revision - 1u) {
        // All mutations after this cursor are available. Only the latest
        // event for each live slot survives, even if it was edited repeatedly.
        auto pos=newest;
        for (std::size_t i=0;i<count;++i) {
            const auto& change=transformJournal_[pos];
            if (change.revision <= since) break;
            const auto idx=change.index;
            if (idx<occupied_.size() && occupied_[idx] &&
                transformRevisionsBySlot_[idx]==change.revision)
                outIndices.push_back(idx);
            pos=pos ? pos-1u : count-1u;
        }
    } else {
        // A slow observer may have missed journal entries. The latest stamps
        // are enough to recover every affected currently live slot once.
        for (std::size_t idx=0;idx<occupied_.size();++idx) {
            if (occupied_[idx] && transformRevisionsBySlot_[idx]>since)
                outIndices.push_back(static_cast<std::uint32_t>(idx));
        }
    }
    return true;
}

void Scene::ConsumeDirtyTransforms(std::vector<std::uint32_t>& outIndices) {
    outIndices.clear();
    outIndices.reserve(dirtyIndices_.size());
    for (const std::uint32_t idx : dirtyIndices_) {
        const std::size_t wordIndex = idx >> 6;
        if (wordIndex < dirtyBits_.size()) {
            dirtyBits_[wordIndex] &= ~(1ull << (idx & 63u));
        }
        if (idx < occupied_.size() && occupied_[idx]) {
            outIndices.push_back(idx);
        }
    }
    dirtyIndices_.clear();
}

void Scene::GetDirtyTransforms(std::vector<std::uint32_t>& outIndices) const {
    outIndices.clear();
    outIndices.reserve(dirtyIndices_.size());
    for (const std::uint32_t idx : dirtyIndices_) {
        if (idx < occupied_.size() && occupied_[idx]) outIndices.push_back(idx);
    }
}

void Scene::ClearDirtyTransforms() noexcept {
    for (const std::uint32_t idx : dirtyIndices_) {
        const std::size_t wordIndex = idx >> 6;
        if (wordIndex < dirtyBits_.size()) {
            dirtyBits_[wordIndex] &= ~(1ull << (idx & 63u));
        }
    }
    dirtyIndices_.clear();
}

EntityHandle Scene::Add(MeshInstance instance) {
    if (!instance.mesh || !ValidateMeshData(*instance.mesh)) return {};
    for (float value : instance.world.values) if (!std::isfinite(value)) return {};
    return AddValidated(std::move(instance));
}

void Scene::ReserveSlots(std::size_t count) {
    auto reserve=[&](auto& column){if(column.capacity()<count)column.reserve(count);};
    reserve(worlds_);reserve(meshes_);reserve(generations_);
    reserve(occupied_);reserve(blackMeshLodEnabled_);reserve(transformRevisionsBySlot_);
}

bool Scene::AddBatchV1(std::span<const MeshInstance> instances,std::span<EntityHandle> output) {
    if(instances.empty()||instances.size()>kStructureBatchLimitV1||output.size()!=instances.size())return false;
    for(const auto& item:instances) {
        if(!item.mesh||!ValidateMeshData(*item.mesh))return false;
        for(float value:item.world.values)if(!std::isfinite(value))return false;
    }
    const auto additional=instances.size()>(free_.size())?instances.size()-free_.size():0u;
    if(additional>std::size_t(UINT32_MAX)-generations_.size())return false;
    ReserveSlots(generations_.size()+additional);
    for(std::size_t i=0;i<instances.size();++i)output[i]=AddValidated(instances[i]);
    return true;
}

bool Scene::RemoveBatchV1(std::span<const EntityHandle> handles) {
    if(handles.empty()||handles.size()>kStructureBatchLimitV1)return false;
    for(std::size_t i=0;i<handles.size();++i){
        if(!IsAlive(handles[i]))return false;
        for(std::size_t j=0;j<i;++j)if(handles[i]==handles[j])return false;
    }
    free_.reserve(free_.size()+handles.size());
    for(const auto handle:handles)Remove(handle); // no allocation after preflight
    return true;
}

EntityHandle Scene::AddValidated(MeshInstance instance) {
    std::uint32_t index;
    if (free_.empty()) {
        if (generations_.size() >= UINT32_MAX) return {};
        index = static_cast<std::uint32_t>(generations_.size());
        // Reserve each structure-of-arrays column before changing any size.
        // Partial allocation failure may change capacities, never slot counts.
        const auto count=generations_.size();
        if(worlds_.capacity()==count||meshes_.capacity()==count||generations_.capacity()==count||
           occupied_.capacity()==count||blackMeshLodEnabled_.capacity()==count||transformRevisionsBySlot_.capacity()==count){
            const auto growth=(std::min)(count/2u+1u,std::size_t(UINT32_MAX)-count);
            ReserveSlots(count+growth);
        }
        worlds_.emplace_back();
        meshes_.emplace_back();
        generations_.push_back(1u);
        occupied_.push_back(0u);
        blackMeshLodEnabled_.push_back(0u);
        transformRevisionsBySlot_.push_back(0);
    } else {
        index = free_.back();
        free_.pop_back();
    }
    worlds_[index] = instance.world;
    meshes_[index] = std::move(instance.mesh);
    occupied_[index] = 1u;
    transformRevisionsBySlot_[index] = 0;
    ++liveCount_;
    ++revision_;
    ++structureRevision_;
    ++meshRevision_;
    return {index, generations_[index]};
}

bool Scene::Update(EntityHandle h, MeshInstance instance) {
    if (h.index >= generations_.size() || !instance.mesh || !ValidateMeshData(*instance.mesh)) return false;
    for (float value : instance.world.values) if (!std::isfinite(value)) return false;
    if (!occupied_[h.index] || generations_[h.index] != h.generation) return false;
    const bool meshChanged = !same_mesh_identity(meshes_[h.index], instance.mesh);
    // Complete optional legacy dirty-list allocation before changing state.
    if (!meshChanged) MarkTransformDirty(h.index);
    worlds_[h.index] = instance.world;
    meshes_[h.index] = std::move(instance.mesh);
    ++revision_;
    ++transformRevision_;
    RecordTransformChange(h.index);
    if (meshChanged) ++meshRevision_;
    return true;
}

bool Scene::UpdateTransform(EntityHandle h, const math::Mat4& world) {
    for (float value : world.values) if (!std::isfinite(value)) return false;
    if (h.index >= generations_.size()) return false;
    if (!occupied_[h.index] || generations_[h.index] != h.generation) return false;
    MarkTransformDirty(h.index);
    worlds_[h.index] = world;
    ++revision_;
    ++transformRevision_;
    RecordTransformChange(h.index);
    return true;
}

bool Scene::SetBlackMeshLodEnabled(EntityHandle h, bool enabled) {
    if (!IsAlive(h)) return false;
    const std::uint8_t value = enabled ? 1u : 0u;
    if (blackMeshLodEnabled_[h.index] == value) return true;
    blackMeshLodEnabled_[h.index] = value;
    ++revision_;
    ++lodRevision_;
    return true;
}

bool Scene::IsBlackMeshLodEnabled(EntityHandle h) const noexcept {
    return IsAlive(h) && blackMeshLodEnabled_[h.index] != 0u;
}
bool Scene::SetLightingV1(
    const horizon::SceneLightingV1& lighting) noexcept {
    if (!horizon::Validate(lighting)) return false;
    if (lighting_ == lighting) return true;
    lighting_ = lighting;
    ++revision_;
    ++lightingRevision_;
    return true;
}

bool Scene::SetSunAnglesV1(float azimuthRadians,
                           float elevationRadians) noexcept {
    auto next=lighting_;
    horizon::Float3 direction{};
    if (!horizon::SunDirectionToLightFromAnglesV1(
            azimuthRadians,elevationRadians,direction))
        return false;
    next.sun.directional.directionToLight=direction;
    return SetLightingV1(next);
}

bool Scene::SetAtmosphereV1(
    const horizon::SceneAtmosphereV1& atmosphere) noexcept {
    if (!horizon::Validate(atmosphere)) return false;
    if (atmosphere_==atmosphere) return true;
    atmosphere_=atmosphere;
    ++revision_;
    ++atmosphereRevision_;
    return true;
}

bool Scene::SetWeatherV1(const horizon::WeatherEnvironmentV1& weather,
                         const horizon::WeatherProviderRegistryV1& providers) {
    if (!horizon::ValidateWeatherV1(weather, providers)) return false;
    if (weather_ == weather) return true;
    weather_ = weather;
    ++revision_;
    ++weatherRevision_;
    return true;
}

bool Scene::SetCloudLayerV1(std::size_t index,const horizon::CloudLayerV1& layer,
                            const horizon::WeatherProviderRegistryV1& providers) {
    if(index>=weather_.cloudLayers.size())return false;
    auto next=weather_;
    next.cloudLayers[index]=layer;
    return SetWeatherV1(next,providers);
}

bool Scene::SetCloudPlacementV1(std::size_t index,const horizon::WeatherPlacementV1& placement,
                                const horizon::WeatherProviderRegistryV1& providers) {
    if(index>=weather_.cloudLayers.size())return false;
    auto next=weather_;
    next.cloudLayers[index].placement=placement;
    return SetWeatherV1(next,providers);
}

bool Scene::SetCloudDensityParametersV1(std::size_t index,std::span<const float> parameters,
                                        const horizon::WeatherProviderRegistryV1& providers) {
    if(index>=weather_.cloudLayers.size())return false;
    auto next=weather_;
    next.cloudLayers[index].densityParameters.assign(parameters.begin(),parameters.end());
    return SetWeatherV1(next,providers);
}

bool Scene::SetCloudLightingParametersV1(std::size_t index,std::span<const float> parameters,
                                         const horizon::WeatherProviderRegistryV1& providers) {
    if(index>=weather_.cloudLayers.size())return false;
    auto next=weather_;
    next.cloudLayers[index].lightingParameters.assign(parameters.begin(),parameters.end());
    return SetWeatherV1(next,providers);
}

bool Scene::Remove(EntityHandle h) {
    if (h.index >= generations_.size()) return false;
    if (!occupied_[h.index] || generations_[h.index] != h.generation) return false;
    // Allocate the free-list entry before changing the slot so allocation failure leaves it intact.
    free_.push_back(h.index);
    worlds_[h.index] = math::Identity();
    meshes_[h.index].reset();
    occupied_[h.index] = 0u;
    blackMeshLodEnabled_[h.index] = 0u;
    transformRevisionsBySlot_[h.index] = 0;
    // Legacy dirty entries are about the removed generation, never a later
    // entity reusing this slot. Drop the entry before making reuse visible.
    const std::size_t wordIndex=h.index>>6;
    const std::uint64_t bit=1ull<<(h.index&63u);
    if (wordIndex<dirtyBits_.size() && (dirtyBits_[wordIndex]&bit)) {
        dirtyBits_[wordIndex]&=~bit;
        dirtyIndices_.erase(std::remove(dirtyIndices_.begin(),dirtyIndices_.end(),h.index),
                            dirtyIndices_.end());
    }
    --liveCount_;
    if (++generations_[h.index] == 0) ++generations_[h.index];
    ++revision_;
    ++structureRevision_;
    ++meshRevision_;
    return true;
}

bool Scene::IsAlive(EntityHandle h) const noexcept {
    return h.index < generations_.size() && occupied_[h.index] && generations_[h.index] == h.generation;
}

bool Scene::GetTransform(EntityHandle h, math::Mat4& outWorld) const noexcept {
    if (!IsAlive(h)) return false;
    outWorld = worlds_[h.index];
    return true;
}

std::shared_ptr<const MeshData> Scene::GetMesh(EntityHandle h) const noexcept {
    if (!IsAlive(h)) return nullptr;
    return meshes_[h.index];
}

std::vector<SceneEntity> Scene::Enumerate() const {
    std::vector<SceneEntity> result;
    result.reserve(liveCount_);
    for (std::uint32_t i = 0; i < generations_.size(); ++i) {
        if (occupied_[i]) {
            result.push_back({{i, generations_[i]}, MeshInstance{meshes_[i], worlds_[i]}});
        }
    }
    return result;
}

} // namespace black
