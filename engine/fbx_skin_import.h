#pragma once
#include "fbx_motion_import.h"
#include "gltf_skin_import.h"
#include <span>

namespace black {
struct ImportedFbxSkinV1 {
    std::uint32_t sourceId=0; // ufbx skin deformer typed ID
    std::string name;
    std::vector<std::uint32_t> joints; // index into RestPose()/SamplePose() in palette order
    std::vector<std::uint32_t> jointSourceIds; // FBX node IDs in palette order
    std::vector<std::uint32_t> clusters; // FBX cluster source IDs, same order
    std::vector<math::Mat4> inverseBind; // mesh geometry-local to bone-local
};
struct ImportedFbxSkinPartV1 {
    std::uint32_t nodeIndex=0,meshIndex=0,primitiveIndex=0,skinIndex=0; // array/slot indices
    MeshData bindMesh;
};


// Native FBX linear-blend skinning with 1–4 positive authored influences.
// Weights are normalized; all source rigs and their mesh instances are retained.
// Bounded CPU snapshots, not GPU skinning. Geometry is Y-up/right-handed meters
// with determinant effects retained through palettes. Textured rig materials,
// alternate deformers, contours other than triangles/polygons, and extra UV
// or color sets are rejected rather than silently discarded.
class FbxSkinSourceV1 {
public:
    bool Load(const std::wstring& path,std::string& error);
    const std::vector<ImportedMotionNodeV1>& RestPose() const noexcept;
    const std::vector<ImportedMotionClipV1>& Clips() const noexcept;
    const std::vector<ImportedFbxSkinV1>& Skins() const noexcept;
    const std::vector<ImportedFbxSkinPartV1>& Parts() const noexcept;
    bool SamplePose(std::size_t clip,double seconds,
                    std::vector<ImportedMotionNodeV1>& output,std::string& error) const;
    bool DeformRest(std::vector<DeformedSkinPartV1>& output,std::string& error) const;
    bool DeformPose(std::span<const ImportedMotionNodeV1> pose,
                    std::vector<DeformedSkinPartV1>& output,std::string& error) const;
    bool SampleDeformed(std::size_t clip,double seconds,
                        std::vector<DeformedSkinPartV1>& output,std::string& error) const;
private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
};
}
