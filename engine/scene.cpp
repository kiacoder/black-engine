#include "scene.h"
#include "geometry_validation.h"
#include <cmath>
#include <limits>

namespace black {

bool Scene::ValidateMeshData(const MeshData& mesh) noexcept {
    if (mesh.vertices.size() > std::numeric_limits<std::uint32_t>::max() ||
        mesh.indices.size() > std::numeric_limits<std::uint32_t>::max()) return false;
    for (const auto& v : mesh.vertices) {
        for (float x : v.position) if (!std::isfinite(x)) return false;
        for (float x : v.color) if (!std::isfinite(x)) return false;
    }
    const geometry::MeshInput input{mesh.vertices.size(), sizeof(MeshVertex),
        mesh.indices.empty() ? nullptr : mesh.indices.data(), mesh.indices.size(),
        std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint32_t>::max(), !mesh.vertices.empty()};
    return static_cast<bool>(geometry::ValidateMesh(input));
}

EntityHandle Scene::Add(MeshInstance instance) {
    if (!instance.mesh || !ValidateMeshData(*instance.mesh)) return {};
    for (float value : instance.world.values) if (!std::isfinite(value)) return {};
    std::uint32_t index;
    if (free_.empty()) {
        if (slots_.size() >= UINT32_MAX) return {};
        index = static_cast<std::uint32_t>(slots_.size());
        slots_.emplace_back();
    } else { index = free_.back(); free_.pop_back(); }
    auto& slot = slots_[index]; slot.instance = std::move(instance); slot.occupied = true;
    ++revision_;
    return {index, slot.generation};
}

bool Scene::Update(EntityHandle h, MeshInstance instance) {
    if (h.index >= slots_.size() || !instance.mesh || !ValidateMeshData(*instance.mesh)) return false;
    for (float value : instance.world.values) if (!std::isfinite(value)) return false;
    auto& slot = slots_[h.index];
    if (!slot.occupied || slot.generation != h.generation) return false;
    slot.instance = std::move(instance); ++revision_; return true;
}

bool Scene::Remove(EntityHandle h) {
    if (h.index >= slots_.size()) return false;
    auto& slot = slots_[h.index];
    if (!slot.occupied || slot.generation != h.generation) return false;
    // Allocate the free-list entry before changing the slot so allocation failure leaves it intact.
    free_.push_back(h.index);
    slot.instance = {}; slot.occupied = false;
    if (++slot.generation == 0) ++slot.generation;
    ++revision_;
    return true;
}

const MeshInstance* Scene::Get(EntityHandle h) const noexcept {
    if (h.index >= slots_.size()) return nullptr;
    const auto& slot = slots_[h.index];
    return slot.occupied && slot.generation == h.generation ? &slot.instance : nullptr;
}

std::vector<SceneEntity> Scene::Enumerate() const {
    std::vector<SceneEntity> result;
    for (std::uint32_t i = 0; i < slots_.size(); ++i)
        if (slots_[i].occupied) result.push_back({{i, slots_[i].generation}, slots_[i].instance});
    return result;
}

} // namespace black
