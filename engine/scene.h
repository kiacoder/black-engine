#pragma once

#include "mesh.h"
#include <cstddef>
#include <cstdint>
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
    bool Update(EntityHandle handle, MeshInstance instance);
    bool UpdateTransform(EntityHandle handle, const math::Mat4& world);
    bool SetBlackMeshLodEnabled(EntityHandle handle, bool enabled);
    bool IsBlackMeshLodEnabled(EntityHandle handle) const noexcept;
    bool Remove(EntityHandle handle);
    bool GetTransform(EntityHandle handle, math::Mat4& outWorld) const noexcept;
    std::shared_ptr<const MeshData> GetMesh(EntityHandle handle) const noexcept;
    bool IsAlive(EntityHandle handle) const noexcept;
    std::vector<SceneEntity> Enumerate() const;

    // Copies the deduplicated list of entity indices whose transforms changed
    // since the last ConsumeDirtyTransforms call (O(dirty) fast path §4.16).
    void ConsumeDirtyTransforms(std::vector<std::uint32_t>& outIndices);
    // Non-consuming view of the current deduplicated dirty set. Each update
    // ring slot clears its own mask only after applying these transforms.
    void GetDirtyTransforms(std::vector<std::uint32_t>& outIndices) const;
    void ClearDirtyTransforms() noexcept;

    std::uint64_t Revision() const noexcept { return revision_; }
    std::uint64_t StructureRevision() const noexcept { return structureRevision_; }
    std::uint64_t TransformRevision() const noexcept { return transformRevision_; }
    std::uint64_t MeshRevision() const noexcept { return meshRevision_; }
    std::uint64_t LodRevision() const noexcept { return lodRevision_; }
    std::size_t Size() const noexcept { return liveCount_; }
    std::size_t SlotCapacity() const noexcept { return generations_.size(); }
    static bool ValidateMeshData(const MeshData& mesh) noexcept;

private:
    void MarkTransformDirty(std::uint32_t index);

    // Data-Oriented SoA storage (§4.15): hot transform matrices live in a
    // contiguous array completely separated from shared_ptr mesh owners.
    std::vector<math::Mat4> worlds_;
    std::vector<std::shared_ptr<const MeshData>> meshes_;
    std::vector<std::uint32_t> generations_;
    std::vector<std::uint8_t> occupied_;
    std::vector<std::uint8_t> blackMeshLodEnabled_;
    std::vector<std::uint32_t> free_;

    // Dirty-bitset + deduplicated index list for O(dirty) transform refresh (§4.16).
    std::vector<std::uint64_t> dirtyBits_;
    std::vector<std::uint32_t> dirtyIndices_;

    std::uint64_t revision_ = 0;
    std::uint64_t structureRevision_ = 0;
    std::uint64_t transformRevision_ = 0;
    std::uint64_t meshRevision_ = 0;
    std::uint64_t lodRevision_ = 0;
    std::size_t liveCount_ = 0;
};

} // namespace black
