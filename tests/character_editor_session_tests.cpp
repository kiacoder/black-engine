#include "character_editor_session.h"
#include "fbx_skin_import.h"
#include "animation_runtime.h"
#include "skin_deform.h"
#ifdef BLACK_CHARACTER_EDITOR_TEST_COOKED
#include "character_cook.h"
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace black;

namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void checked(bool ok,const std::string& error,const char* why){if(!ok)throw std::runtime_error(std::string(why)+": "+error);}
struct Temp {
    std::filesystem::path dir;
    explicit Temp(){
        const auto token=std::chrono::steady_clock::now().time_since_epoch().count();
        dir=std::filesystem::temp_directory_path()/("black-character-editor-test-"+std::to_string(token));
        require(std::filesystem::create_directory(dir),"test folder create");
    }
    ~Temp(){std::error_code e;std::filesystem::remove_all(dir,e);}
};
std::vector<std::uint8_t> Read(const std::filesystem::path& p){
    std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
void Write(const std::filesystem::path& p,const std::vector<std::uint8_t>& b){
    std::ofstream out(p,std::ios::binary);out.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));
    require(bool(out),"write test corruption");
}
void Rechecksum(std::vector<std::uint8_t>& b){
    std::uint32_t c=0xffffffffu;
    for(std::size_t i=0;i<b.size()-4;++i){c^=b[i];for(int bit=0;bit<8;++bit)c=(c>>1)^((c&1u)?0xedb88320u:0u);}
    c^=0xffffffffu;
    for(unsigned i=0;i<4;++i)b[b.size()-4+i]=static_cast<std::uint8_t>(c>>(i*8));
}
struct Sentinels {
    std::vector<ImportedMotionNodeV1> nodes;
    std::vector<ImportedMotionClipV1> clips{{"Idle",0,2},{"Walk",0,1}};
    std::vector<ImportedSkinnedPartV1> parts;
    MorphWeightsV1 defaults;
    Sentinels(){
        nodes.resize(2);nodes[0].name="face";nodes[0].sourceId=19;nodes[0].parentIndex=1;nodes[1].name="root";nodes[1].sourceId=7;
        for(auto& n:nodes)for(auto* m:{&n.local,&n.world,&n.geometryWorld})for(int i=0;i<4;++i)m->at(i,i)=1;
        parts.resize(2);parts[0].nodeIndex=parts[1].nodeIndex=0;
        parts[0].meshIndex=parts[1].meshIndex=3;parts[1].primitiveIndex=1;
        for(auto& p:parts){p.morphTargets.resize(2);p.morphTargets[0].name="Smile";p.morphTargets[1].name="Blink";}
        defaults={{.2f,.3f},{}};
    }
};
void synthetic(const Temp& temp){
    Sentinels fixture;std::string e;CharacterEditorSessionV1 session;
    std::vector<CharacterEditorPartV1> parts;std::vector<CharacterEditorMorphV1> morphs;
    checked(BuildCharacterEditorMetadataV1(fixture.nodes,fixture.parts,fixture.defaults,parts,morphs,e),e,"metadata adapter");
    require(parts.size()==2&&morphs.size()==2&&parts[1].key==CharacterEditorPartKeyV1{19,3,1}&&
        morphs[0].key==CharacterEditorMorphKeyV1{19,0},"stable source part and deduplicated node morph identity");
    auto broken=fixture.parts;broken[1].morphTargets[1].name="Other";
    require(!BuildCharacterEditorMetadataV1(fixture.nodes,broken,fixture.defaults,parts,morphs,e)&&parts.size()==2&&morphs[1].name=="Blink","failed primitive agreement leaves metadata");
    const std::string fingerprint(64,'a');
    checked(session.Configure(fingerprint,fixture.nodes,fixture.clips,parts,morphs,e),e,"configure");
    require(session.State().selectedNodeId==19&&session.State().selectedMorph==morphs[0].key&&session.State().clipIndex==0,"default editor selections");
    auto draft=session.State();draft.selectedNodeId=7;draft.selectedPart=parts[1].key;draft.selectedMorph=morphs[1].key;
    draft.rootMotionNodeId=7;draft.rootMotionAxes=5;draft.rate=1.5;draft.crossfadeSeconds=.75;draft.loop=false;
    checked(session.Edit(draft,e),e,"single settings transaction");require(session.State()==draft&&session.CanUndo(),"settings recorded");
    require(session.SelectClip(1,e)&&session.Scrub(.5,e),"clip scrub");
    const auto smile=morphs[0].key,blink=morphs[1].key;
    require(session.SetMorphOverride(blink,-.75f,e)&&session.SetMorphOverride(smile,1.25f,e),"signed editor overrides");
    const auto authored=session.State();require(authored.overrides[0].key==smile&&authored.overrides[1].key==blink,"canonical override order");
    MorphWeightsV1 weights={{.4f,.6f},{}};
    require(session.ApplyMorphOverrides(weights,e)&&weights[0]==std::vector<float>{1.25f,-.75f},"stable node ID maps to sampled array");
    require(!session.SetMorphOverride(smile,std::numeric_limits<float>::quiet_NaN(),e)&&session.State()==authored,"nonfinite preserved state");
    require(!session.SetMorphOverride(smile,17.f,e)&&!session.SetMorphOverride({19,99},1.f,e),"out-of-range override rejected");
    require(!session.Scrub(2,e)&&!session.SelectClip(9,e)&&session.State()==authored,"invalid clip/time preserves state");
    auto invalid=authored;invalid.overrides.push_back(invalid.overrides.front());require(!session.Edit(invalid,e),"duplicate override rejected");
    invalid=authored;invalid.selectedPart={19,99,1};require(!session.Edit(invalid,e),"unknown stable part");
    invalid=authored;invalid.rootMotionAxes=8;require(!session.Edit(invalid,e),"invalid root axes");
    auto malformed=weights;malformed[1].push_back(.5f);const auto before=malformed;
    require(!session.ApplyMorphOverrides(malformed,e)&&malformed==before,"invalid sampled weights leave caller unchanged");
    require(session.Undo(e)&&session.State().overrides.size()==1&&session.CanRedo(),"undo morph edit");
    require(session.Edit(session.State(),e)&&session.CanRedo(),"no-op edit preserves redo");
    require(session.Redo(e)&&session.State()==authored,"redo restores exact editor state");
    const auto project=temp.dir/"settings.bceditor";checked(session.Save(project,e),e,"save project");
    const auto bytes=Read(project);require(!bytes.empty(),"project bytes");
    require(session.SetMorphOverride(smile,std::nullopt,e),"clear override");
    weights={{.42f,.6f},{}};require(session.ApplyMorphOverrides(weights,e)&&weights[0][0]==.42f,"clear restores animation value");
    require(session.Save(project,e)&&Read(project)!=bytes,"atomic replacement of known project");
    require(session.Open(project,e)&&!session.CanUndo()&&!session.CanRedo(),"open clears prior history");
    require(session.State().overrides.size()==1,"replacement read");
    Write(project,bytes);checked(session.Open(project,e),e,"reopen original");
    require(session.State()==authored,"exact persistent state");
    CharacterEditorSessionV1 other;require(other.Configure(std::string(64,'b'),fixture.nodes,fixture.clips,parts,morphs,e),"other asset configure");
    const auto otherState=other.State();require(!other.Open(project,e)&&other.State()==otherState,"wrong asset fingerprint rejected");
    auto corrupted=bytes;corrupted[25]^=1;const auto bad=temp.dir/"bad.bceditor";Write(bad,corrupted);
    require(!session.Open(bad,e)&&session.State()==authored,"checksum corrupted project rejected");
    corrupted=bytes;corrupted.resize(corrupted.size()-7);Write(bad,corrupted);
    require(!session.Open(bad,e)&&session.State()==authored,"truncated file rejected");
    // Valid checksum but tampered clip identity must still fail semantic validation.
    corrupted=bytes;corrupted[76]=77;Rechecksum(corrupted);Write(bad,corrupted);
    require(!session.Open(bad,e)&&session.State()==authored,"semantically invalid project rejected after valid checksum");
    require(!session.Configure("invalid",fixture.nodes,fixture.clips,parts,morphs,e)&&session.State()==authored,"invalid reconfigure leaves current project");
    const auto cycle=std::vector<ImportedMotionNodeV1>{fixture.nodes[0]};
    require(!session.Configure(fingerprint,cycle,fixture.clips,parts,morphs,e),"out of range parent");
    // Bounded history, then divergent edit invalidates redo.
    for(int i=0;i<140;++i)require(session.Scrub((i%2==0)?.1:.2,e),"history edit");
    for(int i=0;i<128;++i)require(session.Undo(e),"undo history bound");
    require(!session.CanUndo()&&session.CanRedo(),"bounded history");
    require(session.Scrub(.6,e)&&!session.CanRedo(),"divergent edit clears redo");
}
template<class Source>
void importedSession(const Source& source,const std::string& fingerprint,const std::filesystem::path& project){
    std::string e;std::vector<CharacterEditorPartV1> parts;std::vector<CharacterEditorMorphV1> morphs;
    checked(BuildCharacterEditorMetadataV1(source.RestPose(),source.Parts(),source.RestMorphWeights(),parts,morphs,e),e,"imported metadata");
    require(parts.size()==2&&morphs.size()==4,"two independent facial morph nodes");
    CharacterEditorSessionV1 session;
    checked(session.Configure(fingerprint,source.RestPose(),source.Clips(),parts,morphs,e),e,"imported configure");
    require(session.SelectClip(0,e)&&session.Scrub(.5,e),"real morph scrub");
    const auto key=CharacterEditorMorphKeyV1{source.RestPose()[0].sourceId,0};
    require(session.SetMorphOverride(key,.75f,e),"real smile override");
    require(session.Save(project,e),"real project save");
    CharacterEditorSessionV1 restored;require(restored.Configure(fingerprint,source.RestPose(),source.Clips(),parts,morphs,e)&&restored.Open(project,e),"independent editor reopen");
    require(session.State()==restored.State(),"real state roundtrip");
    MorphWeightsV1 sampled;std::vector<ImportedMotionNodeV1> pose;
    require(source.SamplePose(0,.5,pose,e)&&source.SampleMorphWeights(0,.5,sampled,e),"real imported animation sample");
    const auto original=sampled;
    require(restored.ApplyMorphOverrides(sampled,e)&&sampled[0][0]==.75f&&sampled[0][1]==original[0][1]&&sampled[1]==original[1],"override one target only");
    std::vector<DeformedSkinPartV1> output,raw;
    // Both imported GLTF and cooked Source provide same pose/weight deformation shape.
    checked(source.DeformPose(pose,sampled,output,e),e,"real edited morphology");
    checked(source.DeformPose(pose,original,raw,e),e,"real unedited morphology");
    require(output.size()==2&&raw.size()==2,"real deformation part count");
    const double delta=double(output[0].worldMesh.vertices[1].position[2])-raw[0].worldMesh.vertices[1].position[2];
    require(std::abs(delta-(.75-original[0][0])*.5)<1e-5,"actual geometry responds to persistent editor override");
    require(output[0].worldMesh.vertices[1].position[0]==raw[0].worldMesh.vertices[1].position[0],"other morph target preserved");
    require(output[1].worldMesh.vertices[1].position[0]==raw[1].worldMesh.vertices[1].position[0],"other node preserved");
    std::cout<<"imported facial editor displacement "<<delta<<" m, two nodes preserved\n";
}

template<class Source>
CharacterEditorPartKeyV1 fbxEditor(const Source& source,const std::string& fingerprint,const std::filesystem::path& project){
    std::string e;std::vector<CharacterEditorPartV1> parts;std::vector<CharacterEditorMorphV1> morphs;
    checked(BuildCharacterEditorMetadataV1(source.RestPose(),source.Parts(),source.RestMorphWeights(),parts,morphs,e),e,"FBX editor metadata");
    require(parts.size()==1&&morphs.size()==2&&source.Skins().size()==1,"FBX rig metadata and blend targets");
    const auto& originalPart=source.Parts().front();
    const auto nodeIndex=originalPart.nodeIndex;
    const auto nodeSourceId=source.RestPose()[nodeIndex].sourceId;
    require(parts.front().key.nodeSourceId==nodeSourceId&&parts.front().key.meshIndex==originalPart.meshIndex,
        "FBX editor stable authored source part identity");
    CharacterEditorSessionV1 session;
    checked(session.Configure(fingerprint,source.RestPose(),source.Clips(),parts,morphs,e),e,"FBX editor configure");
    const double seconds=source.Clips().front().durationSeconds*.5;
    require(session.SelectClip(0,e)&&session.Scrub(seconds,e),"FBX rig scrub");
    const auto key=CharacterEditorMorphKeyV1{nodeSourceId,0};
    std::vector<ImportedMotionNodeV1> pose;MorphWeightsV1 weights;
    require(source.SamplePose(0,seconds,pose,e)&&source.SampleMorphWeights(0,seconds,weights,e),"FBX editor sample");
    const auto before=weights;const float overrideValue=before[nodeIndex][0]+.25f;
    require(session.SetMorphOverride(key,overrideValue,e)&&session.Save(project,e),"FBX editor override save");
    CharacterEditorSessionV1 reopened;
    require(reopened.Configure(fingerprint,source.RestPose(),source.Clips(),parts,morphs,e)&&reopened.Open(project,e)&&reopened.State()==session.State(),"FBX editor state reopening");
    require(reopened.ApplyMorphOverrides(weights,e)&&weights[nodeIndex][0]==overrideValue&&weights[nodeIndex][1]==before[nodeIndex][1],"FBX override preserves second target");
    std::vector<DeformedSkinPartV1> changed,original;
    checked(source.DeformPose(pose,weights,changed,e),e,"FBX edited deformed rig");
    checked(source.DeformPose(pose,before,original,e),e,"FBX original deformed rig");
    require(changed.size()==1&&original.size()==1&&changed[0].worldMesh.vertices.size()==original[0].worldMesh.vertices.size(),"FBX editor topology preserved");
    double movement=0;
    for(std::size_t i=0;i<changed[0].worldMesh.vertices.size();++i)
        for(int axis=0;axis<3;++axis)movement=std::max(movement,std::abs(double(changed[0].worldMesh.vertices[i].position[axis])-original[0].worldMesh.vertices[i].position[axis]));
    require(movement>1e-4,"FBX persistent morph editing actually changes skinned geometry");
    std::cout<<"FBX edited skin maximum vertex component movement "<<movement<<" m\n";
    return parts.front().key;
}

void syntheticAuthoring(const Temp& temp){
    Sentinels f;f.nodes[1].bone=true;
    f.nodes[0].local.at(3,1)=2;f.nodes[0].world=f.nodes[0].local;f.nodes[0].geometryWorld=f.nodes[0].world;
    f.nodes[0].geometryWorld.at(3,2)=.125f;
    std::string e;std::vector<CharacterEditorPartV1> parts;std::vector<CharacterEditorMorphV1> morphs;
    checked(BuildCharacterEditorMetadataV1(f.nodes,f.parts,f.defaults,parts,morphs,e),e,"author synthetic metadata");
    CharacterEditorSessionV1 editor;checked(editor.Configure(std::string(64,'e'),f.nodes,f.clips,parts,morphs,e),e,"author configure");
    CharacterEditorBoneKeyV1 a;a.nodeSourceId=7;a.clipIndex=0;a.rotationDegrees[2]=170;
    auto b=a;b.seconds=2;b.rotationDegrees[2]=-170;b.translation[0]=2;b.scale={2,2,2};
    require(editor.SetBoneKey(a,e)&&editor.SetBoneKey(b,e),"author two transform keys");
    const auto authored=editor.State();auto pose=f.nodes;
    require(editor.ApplyAuthoredPose(0,1,pose,e),"evaluate shortest rotation key");
    require(std::abs(pose[1].local.at(0,0)+1.5f)<1e-5f&&std::abs(pose[1].local.at(0,1))<1e-5f,
        "TRS midpoint shortest quaternion arc");
    require(std::abs(pose[0].world.at(3,0)-1)<1e-5f&&std::abs(pose[0].world.at(3,1)+3)<1e-5f&&
        std::abs(pose[0].geometryWorld.at(3,2)-.1875f)<1e-5f,"authored parent rebuild child and geometry offset");
    auto invalid=b;invalid.scale[0]=0;
    require(!editor.SetBoneKey(invalid,e)&&editor.State()==authored,"singular authored scale rejected");
    invalid=b;invalid.nodeSourceId=19;
    require(!editor.SetBoneKey(invalid,e),"non-bone editing rejected");
    require(editor.Undo(e)&&editor.State().boneKeys.size()==1&&editor.Redo(e)&&editor.State()==authored,"key undo/redo");
    const auto p=temp.dir/"author.bceditor";require(editor.Save(p,e)&&editor.RemoveBoneKey(7,0,2,e)&&editor.Open(p,e)&&editor.State()==authored,"key save reopen");
    const auto old=pose;pose[0].sourceId=123;
    require(!editor.ApplyAuthoredPose(0,1,pose,e)&&pose[0].sourceId==123,"wrong pose identity transaction");
    pose=f.nodes;require(editor.ApplyAuthoredPose(1,.5,pose,e)&&pose[0].world.values==f.nodes[0].world.values,"unrelated clip unchanged");
    // Old v1 format remains readable. Save a clean v2 project and convert only
    // the empty appended vector counts, exactly matching former wire format.
    CharacterEditorSessionV1 v1;require(v1.Configure(std::string(64,'e'),f.nodes,f.clips,parts,morphs,e)&&v1.Save(p,e),"clean project");
    auto bytes=Read(p);bytes[8]=1;bytes.erase(bytes.end()-12,bytes.end()-4);Rechecksum(bytes);Write(p,bytes);
    require(editor.Open(p,e)&&editor.State()==v1.State(),"legacy v1 settings project migration");
    static_cast<void>(old);
}
void boneKeyTimeRemoval(const Temp& temp){
    Sentinels f;
    f.nodes[0].bone=f.nodes[1].bone=true;
    std::string e;
    CharacterEditorSessionV1 editor;
    require(editor.Configure(std::string(64,'a'),f.nodes,f.clips,{}, {},e),"time removal configure");
    CharacterEditorBoneKeyV1 key;key.nodeSourceId=7;key.clipIndex=0;key.seconds=.3;
    require(editor.SetBoneKey(key,e),"author decimal key");
    auto other=key;other.nodeSourceId=19;
    auto otherClip=key;otherClip.clipIndex=1;
    require(editor.SetBoneKey(other,e)&&editor.SetBoneKey(otherClip,e),"other track keys");
    const auto original=editor.State();
    const auto p=temp.dir/"bone-time.bceditor";
    require(editor.Save(p,e)&&editor.Open(p,e),"time key persistence");
    const double computed=.1+.2;
    require(computed!=key.seconds&&editor.RemoveBoneKey(7,0,computed,e),"arithmetic-roundoff key removal");
    require(editor.State().boneKeys.size()==2&&
        std::find(editor.State().boneKeys.begin(),editor.State().boneKeys.end(),other)!=editor.State().boneKeys.end()&&
        std::find(editor.State().boneKeys.begin(),editor.State().boneKeys.end(),otherClip)!=editor.State().boneKeys.end(),
        "near removal only affects requested track");
    require(editor.Undo(e)&&editor.State()==original&&editor.Redo(e)&&editor.State().boneKeys.size()==2,
        "near removal undo and redo preserve exact times");
    require(editor.Undo(e)&&editor.State()==original&&editor.CanRedo(),"undo removal");
    require(!editor.RemoveBoneKey(7,0,.31,e)&&!editor.RemoveBoneKey(19,1,computed,e)&&
        !editor.RemoveBoneKey(7,0,std::numeric_limits<double>::quiet_NaN(),e)&&
        !editor.RemoveBoneKey(7,0,-.1,e)&&editor.State()==original&&editor.CanRedo(),
        "missing, wrong track and invalid time leave history intact");
    auto close=key;close.seconds=std::nextafter(computed,1.0);
    require(editor.SetBoneKey(close,e),"distinct close authored keys remain representable");
    const auto ambiguous=editor.State();
    require(!editor.RemoveBoneKey(7,0,computed,e)&&editor.State()==ambiguous,
        "ambiguous approximate removal refuses to delete either key");
    require(editor.RemoveBoneKey(7,0,key.seconds,e)&&
        std::find(editor.State().boneKeys.begin(),editor.State().boneKeys.end(),close)!=editor.State().boneKeys.end(),
        "exact match wins even when nearby authored key exists");
}
template<class Source>
void rigAuthoring(const Source& source,const std::string& fingerprint,const std::filesystem::path& project){
    std::string e;std::vector<std::vector<std::uint32_t>> paletteIds;
    for(const auto& skin:source.Skins()){
        std::vector<std::uint32_t> ids;
        for(auto node:skin.joints)ids.push_back(source.RestPose()[node].sourceId);
        paletteIds.push_back(std::move(ids));
    }
    std::vector<CharacterEditorPartV1> parts;std::vector<CharacterEditorMorphV1> morphs;
    checked(BuildCharacterEditorMetadataV1(source.RestPose(),source.Parts(),source.RestMorphWeights(),parts,morphs,e,paletteIds),e,"rig metadata with stable palettes");
    require(!parts.empty()&&parts.front().jointSourceIds.size()>=6,"six or eight influence rig palette");
    const auto& originalPart=source.Parts().front();const auto& skin=source.Skins()[originalPart.skinIndex];
    CharacterEditorSessionV1 editor;
    checked(editor.Configure(fingerprint,source.RestPose(),source.Clips(),parts,morphs,e),e,"rig author configure");
    require(!source.Clips().empty(),"rig has animation");
    const double duration=source.Clips().front().durationSeconds,seconds=duration*.5;
    require(duration>0,"positive clip duration");
    const auto boneId=parts.front().jointSourceIds.front();
    CharacterEditorBoneKeyV1 key;key.nodeSourceId=boneId;key.clipIndex=0;key.seconds=0;
    checked(editor.SetBoneKey(key,e),e,"rig first key");
    key.seconds=duration;key.translation[0]=.6f;
    checked(editor.SetBoneKey(key,e),e,"rig second key");
    CharacterEditorVertexWeightsV1 w;w.partKey=parts.front().key;w.vertexIndex=0;
    for(std::size_t i=0;i<parts.front().jointSourceIds.size()&&i<8;++i)
        w.influences.push_back({parts.front().jointSourceIds[i],i==0?3.f:1.f});
    require(editor.SetVertexWeights(w,e),"rig normalized complete influence replacement");
    const auto saved=editor.State();require(editor.Undo(e)&&editor.State().vertexWeights.empty()&&editor.Redo(e)&&editor.State()==saved,"weight undo redo");
    auto bad=w;bad.influences[0].jointSourceId=UINT32_MAX;
    require(!editor.SetVertexWeights(bad,e)&&editor.State()==saved,"foreign palette joint rejected");
    require(editor.Save(project,e),"rig author project save");
    CharacterEditorSessionV1 reopened;
    require(reopened.Configure(fingerprint,source.RestPose(),source.Clips(),parts,morphs,e)&&reopened.Open(project,e)&&reopened.State()==saved,"rig key and weights persisted");
    std::vector<ImportedMotionNodeV1> base;
    checked(source.SamplePose(0,seconds,base,e),e,"rig sampled authored clip");
    auto edited=base;checked(reopened.ApplyAuthoredPose(0,seconds,edited,e),e,"rig authored pose");
    const auto joint=skin.joints.front();
    require(std::abs(double(edited[joint].local.at(3,0))-base[joint].local.at(3,0)-.3)<1e-5,"actual bone local key interpolation");
    std::vector<ImportedMotionNodeV1> blended;
    checked(BlendImportedPosesV1(base,edited,.5,blended,e),e,"authored pose integrates animation blending");
    require(std::abs(double(blended[joint].local.at(3,0))-base[joint].local.at(3,0)-.15)<1e-5,"half authored blend");
    auto bind=originalPart.bindMesh;
    const auto initialIndices=bind.indices;
    require(reopened.ApplyVertexWeights(parts.front().key,bind,e)&&ValidateMeshAttributeStreams(bind)&&bind.indices==initialIndices,"normalized author bind snapshot");
    require(!bind.jointWeights1.empty()&&bind.jointWeights1[0][0]>0,"authored secondary influence retained");
    require(bind.vertices.size()==originalPart.bindMesh.vertices.size(),"weight editing preserves vertex topology");
    if(bind.vertices.size()>1)require(bind.jointWeights[1]==originalPart.bindMesh.jointWeights[1],"unrelated vertex skin weights preserved");
    std::vector<math::Mat4> palette;
    checked(BuildSkinPaletteWorldV1(edited,skin.joints,skin.inverseBind,palette,e),e,"authored skin palette");
    MeshData editedMesh,originalMesh;
    checked(DeformSkinMeshWorldV1(bind,palette,editedMesh,e),e,"authored normalized skin deformation");
    checked(DeformSkinMeshWorldV1(originalPart.bindMesh,palette,originalMesh,e),e,"source skin deformation");
    double moved=0;for(int axis=0;axis<3;++axis)moved=std::max(moved,std::abs(double(editedMesh.vertices[0].position[axis])-originalMesh.vertices[0].position[axis]));
    require(moved>1e-4,"normalized vertex weights change actual skin geometry");
    auto wrong=bind;wrong.vertices.pop_back();
    const auto originalWeights=wrong.jointWeights;
    require(!reopened.ApplyVertexWeights(parts.front().key,wrong,e)&&wrong.jointWeights==originalWeights,"wrong bind cardinality leaves weights unchanged");
    require(reopened.ClearVertexWeights(parts.front().key,0,e),"clear authored weights");
    auto pristine=originalPart.bindMesh;require(reopened.ApplyVertexWeights(parts.front().key,pristine,e)&&pristine.jointWeights==originalPart.bindMesh.jointWeights,"clear reuses immutable bind");
    std::cout<<"rig author key blend and "<<w.influences.size()<<" normalized influence geometry delta "<<moved<<" m\n";
}
void logicalUsdDriver(const Temp& temp){
    Sentinels f;std::string e;
    for(auto& p:f.parts){
        p.morphTargets.resize(5);
        for(std::size_t i=0;i<5;++i){
            auto& t=p.morphTargets[i];t.name="lane"+std::to_string(i);
            t.usdDriver=i==4?"Blink":"Smile";
            t.usdKnot=std::array<float,5>{-.5f,.4f,1.f,1.5f,1.f}[i];
        }
    }
    f.defaults={{0,.5f,.5f,0,.2f},{}};
    std::vector<CharacterEditorPartV1> parts;std::vector<CharacterEditorMorphV1> morphs;
    checked(BuildCharacterEditorMetadataV1(f.nodes,f.parts,f.defaults,parts,morphs,e),e,"logical metadata");
    require(morphs.size()==2&&morphs[0].name=="Smile"&&morphs[0].usdTargets.size()==4&&
        std::abs(morphs[0].defaultWeight-.7f)<1e-6f&&morphs[1].name=="Blink","logical source identities and inverse default");
    CharacterEditorSessionV1 session;
    const auto id=std::string(64,'a');
    checked(session.Configure(id,f.nodes,f.clips,parts,morphs,e),e,"logical configure");
    const auto key=morphs[0].key;
    struct Case {float w;std::array<float,4> coefficients;};
    const Case cases[]={{-1.f,{2,0,0,0}},{-.25f,{.5f,0,0,0}},{0,{0,0,0,0}},
        {.2f,{0,.5f,0,0}},{.4f,{0,1,0,0}},{.7f,{0,.5f,.5f,0}},
        {1.f,{0,0,1,0}},{1.25f,{0,0,.5f,.5f}},{2.f,{0,0,-1,2}}};
    for(const auto& c:cases){
        checked(session.SetMorphOverride(key,c.w,e),e,"logical edit");
        MorphWeightsV1 w={{.11f,.22f,.33f,.44f,.98f},{}};
        checked(session.ApplyMorphOverrides(w,e),e,"expanded logical override");
        for(std::size_t j=0;j<4;++j)require(std::abs(w[0][j]-c.coefficients[j])<1e-6f,"resolved signed knot coefficient");
        require(w[0][4]==.98f,"unrelated driver unchanged");
    }
    const auto saved=session.State();const auto file=temp.dir/"logical.bceditor";
    checked(session.Save(file,e),e,"logical save");
    CharacterEditorSessionV1 reopened;
    require(reopened.Configure(id,f.nodes,f.clips,parts,morphs,e)&&reopened.Open(file,e)&&reopened.State()==saved,"logical save/reopen");
    require(reopened.SetMorphOverride(key,std::nullopt,e),"clear logical override");
    auto weights=f.defaults;
    require(reopened.ApplyMorphOverrides(weights,e)&&weights==f.defaults,"clear returns all authored lanes");
    require(reopened.Undo(e)&&reopened.ApplyMorphOverrides(weights,e)&&weights[0][2]==-1&&weights[0][3]==2,"undo logical clear");
    auto invalid=f.parts;invalid[1].morphTargets[1].usdKnot=.6f;
    require(!BuildCharacterEditorMetadataV1(f.nodes,invalid,f.defaults,parts,morphs,e)&&morphs.size()==2,"primitive agreement");
    invalid=f.parts;invalid[0].morphTargets[0].usdKnot=.4f;
    require(!BuildCharacterEditorMetadataV1(f.nodes,invalid,f.defaults,parts,morphs,e),"duplicate knot refused");
    invalid=f.parts;invalid[0].morphTargets[2].usdKnot=.8f;
    require(!BuildCharacterEditorMetadataV1(f.nodes,invalid,f.defaults,parts,morphs,e),"missing primary refused");
    invalid=f.parts;invalid[0].morphTargets[0].usdKnot=std::numeric_limits<float>::quiet_NaN();
    require(!BuildCharacterEditorMetadataV1(f.nodes,invalid,f.defaults,parts,morphs,e),"nonfinite knot refused");
    auto overlapping=morphs;overlapping[1].usdTargets[0].first=0;
    require(!reopened.Configure(id,f.nodes,f.clips,parts,overlapping,e),"overlapping driver lane refused");
    std::cout<<"logical USD morph driver: nine signed/interval/knot/extrapolation cases, persistence, rejection\n";
}
void fixtures(const Temp& temp){
    const auto root=std::filesystem::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_morph/face.gltf";
    GltfSkinSourceV1 source;std::string e;
    checked(source.Load(root.wstring(),e),e,"face fixture load");
    importedSession(source,"da163da053d6fe8ff161b7cf9e9705607d024bc440421f1283e0b59a58ed1c26",temp.dir/"face.bceditor");
    const auto rigPath=std::filesystem::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_fbx_skin_fidelity/rig_embedded.fbx";
    FbxSkinSourceV1 rig;checked(rig.Load(rigPath.wstring(),e),e,"FBX embedded rig load");
    rigAuthoring(rig,"295264e80dead44b94b1ef59c5c357749eccf9e61ec8882aab7674c1c2296c15",temp.dir/"fbx-author.bceditor");
    const auto eightPath=std::filesystem::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets/interchange_skin8/eight_float.gltf";
    GltfSkinSourceV1 eight;checked(eight.Load(eightPath.wstring(),e),e,"eight-weight rig load");
    rigAuthoring(eight,"66d28444d4d244343a5eb42b84dadee313cde8b0b8ab5ad5c0d096d8211d59a6",temp.dir/"eight-author.bceditor");
    const auto rawPartKey=fbxEditor(rig,"295264e80dead44b94b1ef59c5c357749eccf9e61ec8882aab7674c1c2296c15",temp.dir/"fbx.bceditor");
#ifdef BLACK_CHARACTER_EDITOR_TEST_COOKED
    const auto cooked=temp.dir/"face.bchar";
    checked(CookCharacterAssetV1(root.wstring(),cooked.wstring(),30,e),e,"cook face");
    CookedCharacterSourceV1 runtime;checked(runtime.Load(cooked.wstring(),e),e,"load offline face");
    importedSession(runtime,std::string(64,'c'),temp.dir/"cooked-face.bceditor");
    const auto cookedRig=temp.dir/"rig.bchar";
    checked(CookCharacterAssetV1(rigPath.wstring(),cookedRig.wstring(),30,e),e,"cook FBX rig");
    CookedCharacterSourceV1 cookedFbx;checked(cookedFbx.Load(cookedRig.wstring(),e),e,"offline FBX rig load");
    require(fbxEditor(cookedFbx,std::string(64,'d'),temp.dir/"cooked-fbx.bceditor")==rawPartKey,"FBX part source ID retained after cooking");
    rigAuthoring(cookedFbx,std::string(64,'f'),temp.dir/"cooked-fbx-author.bceditor");
#else
    static_cast<void>(rawPartKey);
#endif
}
}
int main(){try{const Temp temp;synthetic(temp);syntheticAuthoring(temp);boneKeyTimeRemoval(temp);logicalUsdDriver(temp);fixtures(temp);std::cout<<"character editor session tests passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
