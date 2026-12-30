#pragma once
#include "gltf_skin_import.h"
#include <array>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include <utility>

namespace black {

struct CharacterEditorPartKeyV1 {
    std::uint32_t nodeSourceId=UINT32_MAX,meshIndex=UINT32_MAX,primitiveIndex=UINT32_MAX;
    friend bool operator==(const CharacterEditorPartKeyV1&,const CharacterEditorPartKeyV1&)=default;
};
struct CharacterEditorMorphKeyV1 {
    std::uint32_t nodeSourceId=UINT32_MAX,targetIndex=UINT32_MAX;
    friend bool operator==(const CharacterEditorMorphKeyV1&,const CharacterEditorMorphKeyV1&)=default;
};
struct CharacterEditorPartV1 {
    CharacterEditorPartKeyV1 key;
    std::string name;
    std::uint32_t vertexCount=0;
    std::vector<std::uint32_t> jointSourceIds; // palette order, empty for morph-only or metadata-only parts
};
struct CharacterEditorMorphV1 {
    CharacterEditorMorphKeyV1 key;
    std::string name;
    float defaultWeight=0;
    // Empty for the legacy direct lane; otherwise expanded target index / knot pairs.
    std::vector<std::pair<std::uint32_t,float>> usdTargets{};
};
struct CharacterEditorMorphOverrideV1 {
    CharacterEditorMorphKeyV1 key;
    float weight=0;
    friend bool operator==(const CharacterEditorMorphOverrideV1&,const CharacterEditorMorphOverrideV1&)=default;
};
// Additive parent-space translations/meters and rotations/degrees, positive
// componentwise local-axis scales. Each track holds endpoint keys outside its
// range; in-between rotations use shortest-path quaternion interpolation.
struct CharacterEditorBoneKeyV1 {
    std::uint32_t nodeSourceId=UINT32_MAX,clipIndex=UINT32_MAX;
    double seconds=0;
    std::array<float,3> translation{},rotationDegrees{},scale={1,1,1};
    friend bool operator==(const CharacterEditorBoneKeyV1&,const CharacterEditorBoneKeyV1&)=default;
};
struct CharacterEditorInfluenceV1 {
    std::uint32_t jointSourceId=UINT32_MAX;
    float weight=0;
    friend bool operator==(const CharacterEditorInfluenceV1&,const CharacterEditorInfluenceV1&)=default;
};
struct CharacterEditorVertexWeightsV1 {
    CharacterEditorPartKeyV1 partKey;
    std::uint32_t vertexIndex=0;
    std::vector<CharacterEditorInfluenceV1> influences;
    friend bool operator==(const CharacterEditorVertexWeightsV1&,const CharacterEditorVertexWeightsV1&)=default;
};
struct CharacterEditorStateV1 {
    std::uint32_t clipIndex=UINT32_MAX; // rest pose when no clip is available/selected
    double seconds=0,rate=1,crossfadeSeconds=.25;
    bool loop=true;
    std::uint32_t selectedNodeId=UINT32_MAX;
    CharacterEditorPartKeyV1 selectedPart;
    CharacterEditorMorphKeyV1 selectedMorph;
    std::uint32_t rootMotionNodeId=UINT32_MAX;
    std::uint32_t rootMotionAxes=0; // 1 X, 2 Y, 4 Z, selected node's parent coordinates
    std::vector<CharacterEditorMorphOverrideV1> overrides;
    std::vector<CharacterEditorBoneKeyV1> boneKeys;
    std::vector<CharacterEditorVertexWeightsV1> vertexWeights;
    friend bool operator==(const CharacterEditorStateV1&,const CharacterEditorStateV1&)=default;
};

// Common glTF/FBX/cooked metadata adapter. Converts transient array indices into
// source IDs; verifies node-aligned morph defaults and primitive target agreement.
bool BuildCharacterEditorMetadataV1(std::span<const ImportedMotionNodeV1> nodes,
    std::span<const ImportedSkinnedPartV1> parts,const MorphWeightsV1& restWeights,
    std::vector<CharacterEditorPartV1>& partMetadata,
    std::vector<CharacterEditorMorphV1>& morphMetadata,std::string& error,
    std::span<const std::vector<std::uint32_t>> paletteJointSourceIds={});

// Portable non-destructive inspector/session. Bone keys are additive overlays
// on existing clips or rest pose, vertex weights are complete palette-bound
// per-vertex replacements. No topology, new bones or source-file editing.
// SourceFingerprint is the lowercase 64-character SHA-256 of the asset identity
// supplied by the caller. The session never saves mutable playback position on
// every frame; scrub is an explicit undoable authoring edit.
class CharacterEditorSessionV1 {
public:
    bool Configure(std::string sourceFingerprint,std::span<const ImportedMotionNodeV1> nodes,
        std::span<const ImportedMotionClipV1> clips,std::span<const CharacterEditorPartV1> parts,
        std::span<const CharacterEditorMorphV1> morphs,std::string& error);
    bool Valid() const noexcept {return !nodes_.empty();}
    const std::string& SourceFingerprint() const noexcept {return fingerprint_;}
    const CharacterEditorStateV1& State() const noexcept {return state_;}
    const std::vector<ImportedMotionNodeV1>& Nodes() const noexcept {return nodes_;}
    const std::vector<ImportedMotionClipV1>& Clips() const noexcept {return clips_;}
    const std::vector<CharacterEditorPartV1>& Parts() const noexcept {return parts_;}
    const std::vector<CharacterEditorMorphV1>& Morphs() const noexcept {return morphs_;}
    bool Edit(CharacterEditorStateV1 next,std::string& error);
    bool SelectClip(std::uint32_t clipIndex,std::string& error);
    bool Scrub(double seconds,std::string& error);
    bool SetMorphOverride(CharacterEditorMorphKeyV1 key,std::optional<float> weight,std::string& error);
    bool SetBoneKey(CharacterEditorBoneKeyV1 key,std::string& error);
    // Exact time wins; otherwise a unique same-track key within a bounded
    // floating-point roundoff tolerance (at most 1 ns) may be removed.
    // Ambiguous, missing and invalid times leave state and history unchanged.
    bool RemoveBoneKey(std::uint32_t nodeSourceId,std::uint32_t clipIndex,double seconds,std::string& error);
    bool SetVertexWeights(CharacterEditorVertexWeightsV1 replacement,std::string& error);
    bool ClearVertexWeights(CharacterEditorPartKeyV1 key,std::uint32_t vertexIndex,std::string& error);
    bool ApplyAuthoredPose(std::uint32_t clipIndex,double seconds,std::vector<ImportedMotionNodeV1>& pose,std::string& error) const;
    bool ApplyVertexWeights(CharacterEditorPartKeyV1 key,MeshData& mesh,std::string& error) const;
    bool CanUndo() const noexcept {return !undo_.empty();}
    bool CanRedo() const noexcept {return !redo_.empty();}
    bool Undo(std::string& error);
    bool Redo(std::string& error);
    bool Save(const std::filesystem::path& path,std::string& error) const;
    bool Open(const std::filesystem::path& path,std::string& error); // matching asset; clears history on success
    bool ApplyMorphOverrides(MorphWeightsV1& weights,std::string& error) const;
private:
    bool Validate(CharacterEditorStateV1& draft,std::string& error) const;
    std::string fingerprint_;
    std::vector<ImportedMotionNodeV1> nodes_;
    std::vector<ImportedMotionClipV1> clips_;
    std::vector<CharacterEditorPartV1> parts_;
    std::vector<CharacterEditorMorphV1> morphs_;
    CharacterEditorStateV1 state_;
    std::vector<CharacterEditorStateV1> undo_,redo_;
};
}
