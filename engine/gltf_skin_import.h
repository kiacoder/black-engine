#pragma once
#include "gltf_motion_import.h"
#include "mesh.h"
#include <span>
#include <cmath>
#include <map>
#include <set>

namespace black {
struct ImportedSkinV1 {
    std::string name;
    std::uint32_t skeletonNode=UINT32_MAX;
    std::vector<std::uint32_t> joints; // source node indices, palette order
    std::vector<math::Mat4> inverseBind; // row-vector convention
};
struct ImportedMorphTargetV1 {
    std::string name;
    // Object-local vertex-aligned deltas; missing streams are zero.
    std::vector<MeshNormal> position,normal,tangent;
    // Optional OpenUSD driver identity and nonzero authored shape knot.
    // The implicit neutral point is at zero and consumes no morph lane.
    std::string usdDriver;
    float usdKnot=1.0f;
};
// A complete, disjoint mapping is required when any USD driver is present.
inline bool ValidateUsdMorphDriversV1(std::span<const ImportedMorphTargetV1> targets) {
    if(targets.size()>64)return false;
    bool authored=false,plain=false;
    std::map<std::string,std::set<float>> groups;
    for(const auto& t:targets){
        if(t.usdDriver.empty()){
            if(t.usdKnot!=1.f)return false;
            plain=true;continue;
        }
        authored=true;
        if(t.usdDriver.size()>4096||!std::isfinite(t.usdKnot)||t.usdKnot==0.f||
           std::abs(t.usdKnot)>100.f||!groups[t.usdDriver].insert(t.usdKnot).second)return false;
    }
    if(authored&&plain)return false;
    for(const auto& group:groups)if(!group.second.contains(1.f))return false;
    return true;
}
using MorphWeightsV1=std::vector<std::vector<float>>; // node order
// Authored glTF core curves, exported without resampling. VEC3 values use
// xyz, VEC4 quaternion values use xyzw, SCALAR morph arrays use x per scalar.
// Cubic stores [in, value, out] elements per key exactly as source glTF.
enum class GltfCurvePathV1 : std::uint8_t { Translation,Rotation,Scale,Weights };
enum class GltfCurveInterpolationV1 : std::uint8_t { Linear,Step,CubicSpline,UsdHalfScale };
struct GltfCurveNodeV1 {
    std::array<float,3> translation{},scale{1,1,1};
    std::array<float,4> rotation{0,0,0,1};
    bool matrix=false; // fixed local matrix retained in the rest pose
};
struct GltfCurveTrackV1 {
    std::uint32_t node=0,weightCount=0;
    GltfCurvePathV1 path=GltfCurvePathV1::Translation;
    GltfCurveInterpolationV1 interpolation=GltfCurveInterpolationV1::Linear;
    std::vector<float> times;
    std::vector<std::array<float,4>> values;
};
struct GltfCurveDataV1 {
    std::vector<GltfCurveNodeV1> nodes;
    std::vector<std::vector<GltfCurveTrackV1>> clips;
};
// Rebuilds the same validated native glTF evaluator without a source file.
// Invalid curve data never replaces a loaded sampler.
class GltfCurveSamplerV1 {
public:
    bool Load(const GltfCurveDataV1& curves,const std::vector<ImportedMotionNodeV1>& rest,
              const std::vector<ImportedMotionClipV1>& clips,const MorphWeightsV1& weights,
              std::string& error);
    bool SamplePose(std::size_t clip,double seconds,
                    std::vector<ImportedMotionNodeV1>& output,std::string& error) const;
    bool SampleMorphWeights(std::size_t clip,double seconds,
                            MorphWeightsV1& output,std::string& error) const;
private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
};
struct ImportedSkinnedPartV1 {
    std::uint32_t nodeIndex=0,meshIndex=0,primitiveIndex=0,skinIndex=0;
    MeshData bindMesh;
    // No skin (UINT32_MAX) for standalone rigid or morph geometry.
    std::vector<ImportedMorphTargetV1> morphTargets;
};
// Transactional CPU bind-space additive morphing; preserves skin attributes.
bool MorphBindMeshV1(const ImportedSkinnedPartV1& part,std::span<const float> weights,
                    MeshData& output,std::string& error);
// Blend two node-indexed weight arrays, using finite alpha in [0,1].
bool BlendMorphWeightsV1(const MorphWeightsV1& a,const MorphWeightsV1& b,float alpha,
                        MorphWeightsV1& output,std::string& error);
struct DeformedSkinPartV1 {
    std::uint32_t nodeIndex=0,meshIndex=0,primitiveIndex=0,skinIndex=0;
    MeshData worldMesh;
};
namespace detail {
// Internal common rigid transform for source and cooked glTF character paths.
// Copies mesh streams and bakes world affine including mirrored winding.
bool BakeGltfRigidMeshWorldV1(const MeshData& bind,const math::Mat4& matrix,
    MeshData& output,std::string& error);
}
// GLB/glTF core LBS source with up to eight influences per vertex. Parses
// joint hierarchy, bind matrices, mesh/material lanes and authored transform
// clips and bounded additive core morph targets. Samples CPU world-space snapshots.
// All source mesh nodes (skinned, morph-only and rigid within a character
// scene) are retained, not merely those in the active scene.
class GltfSkinSourceV1 {
public:
    bool Load(const std::wstring& path,std::string& error);
    const std::vector<ImportedMotionNodeV1>& RestPose() const noexcept;
    const std::vector<ImportedMotionClipV1>& Clips() const noexcept;
    const std::vector<AssetImportWarningV1>& Warnings() const noexcept;
    const std::vector<ImportedSkinV1>& Skins() const noexcept;
    const std::vector<ImportedSkinnedPartV1>& Parts() const noexcept;
    const MorphWeightsV1& RestMorphWeights() const noexcept;
    bool ExportCurves(GltfCurveDataV1& output,std::string& error) const;
    bool SampleMorphWeights(std::size_t clip,double seconds,
                            MorphWeightsV1& output,std::string& error) const;
    bool DeformPose(const std::vector<ImportedMotionNodeV1>& pose,const MorphWeightsV1& weights,
                    std::vector<DeformedSkinPartV1>& output,std::string& error) const;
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
