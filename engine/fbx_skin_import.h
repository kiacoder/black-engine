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
// Common bind mesh and morph-target stream contract shared with glTF.
using ImportedFbxSkinPartV1=ImportedSkinnedPartV1;

// Native FBX linear-blend skinning with 1–8 positive authored influences.
// Weights are normalized; all source rigs and their mesh instances are retained.
// Bounded CPU snapshots, not GPU skinning. Geometry is Y-up/right-handed meters
// with determinant effects retained through palettes. Rig materials share the bounded static FBX texture decoder.
// Blend targets retain sparse offsets and sampled effective key weights. Rigid and morph-only
// parts have UINT32_MAX skinIndex and are transformed by their geometryWorld.
// Rigid-only scenes are accepted when authored animation exists; static-only scenes
// use the separate static importer. A rigid-only part has no morph targets or weights.
// Unsupported alternate deformers, contours other than triangles/polygons, and extra UV
// or color sets are rejected rather than silently discarded.
class FbxSkinSourceV1 {
public:
    bool Load(const std::wstring& path,std::string& error);
    const std::vector<ImportedMotionNodeV1>& RestPose() const noexcept;
    const std::vector<ImportedMotionClipV1>& Clips() const noexcept;
    bool CurveSchedule(std::size_t clip,FbxCurveScheduleV1& output,std::string& error) const;
    const std::vector<ImportedFbxSkinV1>& Skins() const noexcept;
    const std::vector<ImportedFbxSkinPartV1>& Parts() const noexcept;
    const MorphWeightsV1& RestMorphWeights() const noexcept;
    // Effective blend-key weights per source node, same order as part.morphTargets.
    bool SampleMorphWeights(std::size_t clip,double seconds,MorphWeightsV1& output,std::string& error) const;
    bool SamplePose(std::size_t clip,double seconds,
                    std::vector<ImportedMotionNodeV1>& output,std::string& error) const;
    bool DeformRest(std::vector<DeformedSkinPartV1>& output,std::string& error) const;
    bool DeformPose(std::span<const ImportedMotionNodeV1> pose,
                    std::vector<DeformedSkinPartV1>& output,std::string& error) const;
    bool DeformPose(std::span<const ImportedMotionNodeV1> pose,const MorphWeightsV1& weights,
                    std::vector<DeformedSkinPartV1>& output,std::string& error) const;
    bool SampleDeformed(std::size_t clip,double seconds,
                        std::vector<DeformedSkinPartV1>& output,std::string& error) const;
private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
};
}
