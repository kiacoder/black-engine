#pragma once
#include "gltf_skin_import.h"
#include <cstdint>
#include <span>

namespace black {
// Shared skin metadata plus FBX source-deformer/cluster identity where authored.
struct CookedCharacterSkinV1 {
    std::string name;
    std::uint32_t skeletonNode=UINT32_MAX,sourceId=UINT32_MAX;
    std::vector<std::uint32_t> joints,jointSourceIds,clusters;
    std::vector<math::Mat4> inverseBind;
};
// Self-contained .bchar little-endian formats v1-v6; v5 retains USD logical morph knots, v6 rigid DQS policy. GLB/glTF core
// tracks retain original keys, interpolation and cubic tangents exactly.
// FBX retains authored key times + bounded bake and side samples at constant
// discontinuities; layered/cubic behavior between samples remains approximate.
bool CookCharacterAssetV1(const std::wstring& sourcePath,const std::wstring& outputPath,
                         std::uint32_t samplesPerSecond,std::string& error);
// Explicit static operation: bake draw-ready OBJ/MTL, static GLB/glTF,
// or FBX partitions into the same self-contained envelope. No automatic
// fallback from failed rig import; geometry already transformed by adapter.
bool CookStaticCharacterAssetV1(const std::wstring& sourcePath,
                                const std::wstring& outputPath,std::string& error);
class CookedCharacterSourceV1 {
public:
    bool Load(const std::wstring& path,std::string& error);
    const std::vector<ImportedMotionNodeV1>& RestPose() const noexcept;
    const std::vector<ImportedMotionClipV1>& Clips() const noexcept;
    const std::vector<CookedCharacterSkinV1>& Skins() const noexcept;
    const std::vector<ImportedSkinnedPartV1>& Parts() const noexcept;
    const MorphWeightsV1& RestMorphWeights() const noexcept;
    std::uint32_t SamplesPerSecond() const noexcept;
    bool IsStaticAsset() const noexcept;
    bool HasExactGltfCurves() const noexcept;
    bool HasAuthoredFbxSchedule() const noexcept;
    bool SamplePose(std::size_t clip,double seconds,
                    std::vector<ImportedMotionNodeV1>& output,std::string& error) const;
    bool SampleMorphWeights(std::size_t clip,double seconds,
                            MorphWeightsV1& output,std::string& error) const;
    bool DeformPose(std::span<const ImportedMotionNodeV1> pose,const MorphWeightsV1& weights,
                    std::vector<DeformedSkinPartV1>& output,std::string& error) const;
    bool DeformRest(std::vector<DeformedSkinPartV1>& output,std::string& error) const;
    bool SampleDeformed(std::size_t clip,double seconds,
                        std::vector<DeformedSkinPartV1>& output,std::string& error) const;
private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
};
}
