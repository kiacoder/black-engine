#pragma once
#include "gltf_motion_import.h"
#include "mesh.h"

namespace black {
struct ImportedSkinV1 {
    std::string name;
    std::uint32_t skeletonNode=UINT32_MAX;
    std::vector<std::uint32_t> joints; // source node indices, palette order
    std::vector<math::Mat4> inverseBind; // row-vector convention
};
struct ImportedSkinnedPartV1 {
    std::uint32_t nodeIndex=0,meshIndex=0,primitiveIndex=0,skinIndex=0;
    MeshData bindMesh;
};
struct DeformedSkinPartV1 {
    std::uint32_t nodeIndex=0,meshIndex=0,primitiveIndex=0,skinIndex=0;
    MeshData worldMesh;
};
// GLB/glTF core LBS source with up to four influences per vertex. Parses
// joint hierarchy, bind matrices, mesh/material lanes and authored transform
// clips. Samples world-space snapshots; no morphs, renderer playback or GPU
// deformation. All skinned source nodes are retained (not active-scene only).
class GltfSkinSourceV1 {
public:
    bool Load(const std::wstring& path,std::string& error);
    const std::vector<ImportedMotionNodeV1>& RestPose() const noexcept;
    const std::vector<ImportedMotionClipV1>& Clips() const noexcept;
    const std::vector<ImportedSkinV1>& Skins() const noexcept;
    const std::vector<ImportedSkinnedPartV1>& Parts() const noexcept;
    bool SamplePose(std::size_t clip,double seconds,
                    std::vector<ImportedMotionNodeV1>& output,std::string& error) const;
    bool DeformRest(std::vector<DeformedSkinPartV1>& output,std::string& error) const;
    bool SampleDeformed(std::size_t clip,double seconds,
                        std::vector<DeformedSkinPartV1>& output,std::string& error) const;
private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
};
}
