#pragma once
#include "gltf_skin_import.h"
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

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
};
struct CharacterEditorMorphV1 {
    CharacterEditorMorphKeyV1 key;
    std::string name;
    float defaultWeight=0;
};
struct CharacterEditorMorphOverrideV1 {
    CharacterEditorMorphKeyV1 key;
    float weight=0;
    friend bool operator==(const CharacterEditorMorphOverrideV1&,const CharacterEditorMorphOverrideV1&)=default;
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
    friend bool operator==(const CharacterEditorStateV1&,const CharacterEditorStateV1&)=default;
};

// Common glTF/FBX/cooked metadata adapter. Converts transient array indices into
// source IDs; verifies node-aligned morph defaults and primitive target agreement.
bool BuildCharacterEditorMetadataV1(std::span<const ImportedMotionNodeV1> nodes,
    std::span<const ImportedSkinnedPartV1> parts,const MorphWeightsV1& restWeights,
    std::vector<CharacterEditorPartV1>& partMetadata,
    std::vector<CharacterEditorMorphV1>& morphMetadata,std::string& error);

// Portable non-destructive inspector/session. Settings only, not topology,
// skin-weight painting, arbitrary clip key authoring or source-file editing.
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
