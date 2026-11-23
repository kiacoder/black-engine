#include "scene.h"
#include "geometry_validation.h"
#include <cmath>
#include <limits>

namespace black {
namespace {

template <typename T>
bool same_owner(const std::shared_ptr<T>& a, const std::shared_ptr<T>& b) noexcept {
    return !a.owner_before(b) && !b.owner_before(a);
}

} // namespace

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
        dirtyBits_[wordIndex] |= bit;
        dirtyIndices_.push_back(index);
    }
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
    std::uint32_t index;
    if (free_.empty()) {
        if (generations_.size() >= UINT32_MAX) return {};
        index = static_cast<std::uint32_t>(generations_.size());
        worlds_.emplace_back();
        meshes_.emplace_back();
        generations_.push_back(1u);
        occupied_.push_back(0u);
        blackMeshLodEnabled_.push_back(0u);
    } else {
        index = free_.back();
        free_.pop_back();
    }
    worlds_[index] = instance.world;
    meshes_[index] = std::move(instance.mesh);
    occupied_[index] = 1u;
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
    const bool meshChanged = !same_owner(meshes_[h.index], instance.mesh);
    worlds_[h.index] = instance.world;
    meshes_[h.index] = std::move(instance.mesh);
    ++revision_;
    ++transformRevision_;
    if (meshChanged) {
        ++meshRevision_;
    } else {
        MarkTransformDirty(h.index);
    }
    return true;
}

bool Scene::UpdateTransform(EntityHandle h, const math::Mat4& world) {
    for (float value : world.values) if (!std::isfinite(value)) return false;
    if (h.index >= generations_.size()) return false;
    if (!occupied_[h.index] || generations_[h.index] != h.generation) return false;
    worlds_[h.index] = world;
    MarkTransformDirty(h.index);
    ++revision_;
    ++transformRevision_;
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

bool Scene::Remove(EntityHandle h) {
    if (h.index >= generations_.size()) return false;
    if (!occupied_[h.index] || generations_[h.index] != h.generation) return false;
    // Allocate the free-list entry before changing the slot so allocation failure leaves it intact.
    free_.push_back(h.index);
    worlds_[h.index] = math::Identity();
    meshes_[h.index].reset();
    occupied_[h.index] = 0u;
    blackMeshLodEnabled_[h.index] = 0u;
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
