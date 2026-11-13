#pragma once

#include "mesh.h"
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
    bool Remove(EntityHandle handle);
    const MeshInstance* Get(EntityHandle handle) const noexcept;
    std::vector<SceneEntity> Enumerate() const;
    std::uint64_t Revision() const noexcept { return revision_; }
    static bool ValidateMeshData(const MeshData& mesh) noexcept;

private:
    struct Slot { MeshInstance instance; std::uint32_t generation = 1; bool occupied = false; };
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> free_;
    std::uint64_t revision_ = 0;
};

} // namespace black
