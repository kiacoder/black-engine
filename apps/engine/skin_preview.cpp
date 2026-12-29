#include <set>
#include "frame_benchmark.h"
#include "app_runtime_policy.h"
#include "gltf_skin_import.h"
#include "fbx_skin_import.h"
#include "character_cook.h"
#include "character_editor_session.h"
#include "character_inspector_win.h"
#include <variant>
#include "skin_playback.h"
#include "animation_runtime.h"
#include "skin_gpu.h"
#include "rhi/rhi_device.h"
#include "renderer.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <string_view>

namespace {
bool WaitPreviewInput(unsigned waitMs) {
    return MsgWaitForMultipleObjectsEx(0,nullptr,waitMs,QS_ALLINPUT,MWMO_INPUTAVAILABLE)!=WAIT_FAILED;
}
bool PacePreviewFrame(black::app::PreviewTitleCadence::Clock::time_point start) {
    const auto wait=black::app::PreviewFrameWaitMs(start,black::app::PreviewTitleCadence::Clock::now());
    return !wait||WaitPreviewInput(wait);
}
struct State {
    bool quit=false,minimized=false,resized=false,paused=false,loop=true;
    bool toggle=false,restart=false,showInspector=false;
    int seek=0,rate=0,clip=0;
};
LRESULT CALLBACK WindowProc(HWND hwnd,UINT message,WPARAM wp,LPARAM lp) {
    auto* state=reinterpret_cast<State*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(message==WM_NCCREATE) {
        const auto* cs=reinterpret_cast<const CREATESTRUCTW*>(lp);
        state=static_cast<State*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));
    }
    if(!state) return DefWindowProcW(hwnd,message,wp,lp);
    switch(message) {
    case WM_CLOSE: state->quit=true;return 0;
    case WM_DESTROY: PostQuitMessage(0);return 0;
    case WM_SIZE:state->minimized=wp==SIZE_MINIMIZED;state->resized=true;return 0;
    case WM_KEYDOWN:
        if(lp&(1ll<<30))return 0;
        if(wp==VK_ESCAPE)state->quit=true;
        else if(wp==VK_SPACE)state->toggle=true;
        else if(wp=='R')state->restart=true;
        else if(wp=='I')state->showInspector=true;
        else if(wp=='L')state->loop=!state->loop;
        else if(wp=='N')++state->clip;
        else if(wp==VK_RIGHT)++state->seek;
        else if(wp==VK_LEFT)--state->seek;
        else if(wp==VK_UP)++state->rate;
        else if(wp==VK_DOWN)--state->rate;
        return 0;
    default:return DefWindowProcW(hwnd,message,wp,lp);
    }
}
struct Rig {
    std::variant<black::GltfSkinSourceV1,black::FbxSkinSourceV1,black::CookedCharacterSourceV1> value;
    bool Load(const std::wstring& path,std::string& error) {
        auto ext=std::filesystem::path(path).extension().wstring();
        for(auto& c:ext) if(c>=L'A'&&c<=L'Z') c=static_cast<wchar_t>(c-L'A'+L'a');
        if(ext==L".fbx") value.emplace<black::FbxSkinSourceV1>();
        else if(ext==L".bchar")value.emplace<black::CookedCharacterSourceV1>();
        else value.emplace<black::GltfSkinSourceV1>();
        return std::visit([&](auto& source){return source.Load(path,error);},value);
    }
    const std::vector<black::ImportedMotionClipV1>& Clips() const {
        return std::visit([](const auto& source)->const std::vector<black::ImportedMotionClipV1>& {return source.Clips();},value);
    }
    const std::vector<black::ImportedMotionNodeV1>& RestPose() const {
        return std::visit([](const auto& source)->const std::vector<black::ImportedMotionNodeV1>& {return source.RestPose();},value);
    }
    const std::vector<black::ImportedSkinnedPartV1>& Parts() const {
        return std::visit([](const auto& source)->const std::vector<black::ImportedSkinnedPartV1>&{return source.Parts();},value);
    }
    const black::MorphWeightsV1& RestMorphWeights() const {
        return std::visit([](const auto& source)->const black::MorphWeightsV1&{return source.RestMorphWeights();},value);
    }
    bool SamplePose(std::size_t clip,double seconds,std::vector<black::ImportedMotionNodeV1>& out,std::string& error) const {
        return std::visit([&](const auto& source){return source.SamplePose(clip,seconds,out,error);},value);
    }
    bool SampleMorphWeights(std::size_t clip,double seconds,black::MorphWeightsV1& out,std::string& error) const {
        return std::visit([&](const auto& source){
            if constexpr(requires {source.SampleMorphWeights(clip,seconds,out,error);})
                return source.SampleMorphWeights(clip,seconds,out,error);
            else {out.clear();error.clear();return true;}
        },value);
    }
    template<class Fn> bool VisitRigParts(Fn&& fn,std::string& error) const {
        return std::visit([&](const auto& source) {
            for(const auto& part:source.Parts()) {
                const auto* skin=part.skinIndex<source.Skins().size()?&source.Skins()[part.skinIndex]:nullptr;
                if(!skin&&part.skinIndex!=UINT32_MAX){error="Invalid source skin index";return false;}
                if(!fn(part,skin))return false;
            }
            return true;
        },value);
    }
    bool SampleDeformed(std::size_t clip,double seconds,std::vector<black::DeformedSkinPartV1>& out,std::string& error,
                        black::SkinGpuDeformerV1* gpu=nullptr) const {
        return std::visit([&](const auto& source) {
            if(!gpu)return source.SampleDeformed(clip,seconds,out,error);
            std::vector<black::ImportedMotionNodeV1> pose;
            if(!source.SamplePose(clip,seconds,pose,error))return false;
            std::vector<std::vector<black::math::Mat4>> palettes(source.Skins().size());
            for(std::size_t i=0;i<source.Skins().size();++i) {
                const auto& skin=source.Skins()[i];
                if(!black::BuildSkinPaletteWorldV1(pose,skin.joints,skin.inverseBind,palettes[i],error))return false;
            }
            black::MorphWeightsV1 weights;
            if(!source.SampleMorphWeights(clip,seconds,weights,error))return false;
            std::vector<black::DeformedSkinPartV1> frame;
            frame.reserve(source.Parts().size());
            for(const auto& part:source.Parts()) {
                black::DeformedSkinPartV1 dst;
                dst.nodeIndex=part.nodeIndex;dst.meshIndex=part.meshIndex;
                dst.primitiveIndex=part.primitiveIndex;dst.skinIndex=part.skinIndex;
                if(part.skinIndex!=UINT32_MAX&&part.skinIndex>=palettes.size()){error="GPU readback preview invalid skin";return false;}
                std::vector<black::SkinGpuMorphTargetViewV1> targets;
                std::span<const float> row;
                if constexpr(requires {part.morphTargets;}) {
                    if(!part.morphTargets.empty()) {
                        if(part.nodeIndex>=weights.size()){error="Missing GPU readback morph weights";return false;}
                        row=weights[part.nodeIndex];
                        for(const auto& target:part.morphTargets)targets.push_back({target.position,target.normal,target.tangent});
                    }
                }
                if(part.skinIndex==UINT32_MAX) {
                    // True GPU diagnostic for unskinned rigid/morph parts:
                    // a temporary one-weight adapter uses the sampled object
                    // transform; no authored skeleton or CPU morph bake.
                    if(part.nodeIndex>=pose.size()){error="Invalid rigid GPU pose node";return false;}
                    auto mesh=part.bindMesh;
                    mesh.jointIndices.assign(mesh.vertices.size(),black::MeshJointIndices{0,0,0,0});
                    mesh.jointWeights.assign(mesh.vertices.size(),black::MeshJointWeights{1,0,0,0});
                    const std::array<black::math::Mat4,1> palette{pose[part.nodeIndex].geometryWorld};
                    if(!gpu->Deform(mesh,palette,targets,row,dst.worldMesh,error))return false;
                    const auto& m=palette[0];
                    const double a=m.at(0,0),b=m.at(0,1),c=m.at(0,2),
                        x=m.at(1,0),y=m.at(1,1),z=m.at(1,2),u=m.at(2,0),v=m.at(2,1),w=m.at(2,2);
                    const double det=a*(y*w-z*v)-b*(x*w-z*u)+c*(x*v-y*u);
                    if(!std::isfinite(det)||det==0){error="Invalid rigid GPU determinant";return false;}
                    if(det<0)for(std::size_t k=0;k<dst.worldMesh.indices.size();k+=3)
                        std::swap(dst.worldMesh.indices[k+1],dst.worldMesh.indices[k+2]);
                } else if(!gpu->Deform(part.bindMesh,palettes[part.skinIndex],targets,row,dst.worldMesh,error))return false;
                frame.push_back(std::move(dst));
            }
            out=std::move(frame);error.clear();return true;
        },value);
    }
};
struct ComputeDevice {
    HWND window{};
    std::unique_ptr<black::rhi::IDevice> device;
    std::unique_ptr<black::SkinGpuDeformerV1> deformer;
    ~ComputeDevice(){deformer.reset();device.reset();if(window)DestroyWindow(window);}
    bool Open(black::rhi::Api backend,std::string& error) {
        window=CreateWindowExW(0,L"STATIC",L"Black skin compute",WS_POPUP,0,0,64,64,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!window){error="Cannot create hidden compute window";return false;}
        black::rhi::DeviceDesc desc{};
        desc.nativeWindow=window;desc.surfaceWidth=64;desc.surfaceHeight=64;desc.vsync=false;
        device=black::rhi::CreateDevice(backend,desc,error);
        if(!device||!device->SupportsCompute())return false;
        deformer=std::make_unique<black::SkinGpuDeformerV1>(*device);return true;
    }
};
// Compare actual imported-rig GPU frames, not only synthetic compute tests.
bool ComparePose(const std::vector<black::DeformedSkinPartV1>& a,const std::vector<black::DeformedSkinPartV1>& b,double& worst) {
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i) {
        const auto& x=a[i].worldMesh;const auto& y=b[i].worldMesh;
        if(a[i].nodeIndex!=b[i].nodeIndex||a[i].primitiveIndex!=b[i].primitiveIndex||
           x.vertices.size()!=y.vertices.size()||x.normals.size()!=y.normals.size()||
           x.tangents.size()!=y.tangents.size()||x.indices!=y.indices)return false;
        for(std::size_t j=0;j<x.vertices.size();++j)
            for(int k=0;k<3;++k)worst=(std::max)(worst,std::abs(double(x.vertices[j].position[k])-y.vertices[j].position[k]));
        for(std::size_t j=0;j<x.normals.size();++j)
            for(int k=0;k<3;++k)worst=(std::max)(worst,std::abs(double(x.normals[j][k])-y.normals[j][k]));
        for(std::size_t j=0;j<x.tangents.size();++j)
            for(int k=0;k<4;++k)worst=(std::max)(worst,std::abs(double(x.tangents[j][k])-y.tangents[j][k]));
    }
    return worst<=5e-5;
}
struct MeshBinding {
    std::vector<black::EntityHandle> handles;
    std::vector<std::array<std::uint32_t,4>> ids;
    bool Apply(black::Scene& scene,std::vector<black::DeformedSkinPartV1>& frame,std::string& error,bool preserveMaterials=false) {
        std::vector<std::shared_ptr<const black::MeshData>> staged;
        staged.reserve(frame.size());
        for(std::size_t i=0;i<frame.size();++i) {
            auto& part=frame[i];
            const std::array<std::uint32_t,4> id{part.nodeIndex,part.meshIndex,part.primitiveIndex,part.skinIndex};
            if(!black::Scene::ValidateMeshData(part.worldMesh)||
               (!handles.empty()&&(i>=ids.size()||ids[i]!=id||!scene.IsAlive(handles[i])))) {
                error="Skin snapshot failed scene validation or binding";return false;
            }
            // Geometry-focused flat raster diagnostic. Retain the imported
            // material in source/CPU-GPU comparison, not in this preview
            // snapshot: PBR/GI animation equivalence is a separate gate.
            auto& mesh=part.worldMesh;
            if(!preserveMaterials) {
            for(std::size_t v=0;v<mesh.vertices.size();++v) {
                float shade=.82f;
                if(!mesh.normals.empty()) {
                    const auto& n=mesh.normals[v];
                    shade=.45f+.55f*std::abs(.3f*n[0]+.85f*n[1]+.43f*n[2]);
                }
                mesh.vertices[v].color[0]=.48f*shade;
                mesh.vertices[v].color[1]=.78f*shade;
                mesh.vertices[v].color[2]=.91f*shade;
            }
            mesh.material.reset();
            }
            staged.push_back(std::make_shared<const black::MeshData>(std::move(mesh)));
        }
        if(handles.empty()) {
            for(std::size_t i=0;i<frame.size();++i) {
                const auto& part=frame[i];
                auto handle=scene.Add({staged[i],black::math::Identity()});
                if(!handle){error="Scene skin Add failed";return false;}
                handles.push_back(handle);ids.push_back({part.nodeIndex,part.meshIndex,part.primitiveIndex,part.skinIndex});
            }
        } else {
            if(handles.size()!=staged.size()){error="Skin part count changed";return false;}
            for(std::size_t i=0;i<handles.size();++i)
                if(!scene.Update(handles[i],{staged[i],black::math::Identity()})) {
                    error="Scene skin Update failed";return false;
                }
        }
        return true;
    }
};
bool WritePpm(const std::filesystem::path& path,unsigned width,unsigned height,
    const std::vector<std::uint8_t>& pixels) {
    if(pixels.size()!=std::size_t(width)*height*4) return false;
    std::ofstream out(path,std::ios::binary);
    out<<"P6\n"<<width<<" "<<height<<"\n255\n";
    for(std::size_t i=0;i<pixels.size();i+=4)
        out.write(reinterpret_cast<const char*>(pixels.data()+i),3);
    return bool(out);
}
std::uint64_t HashPixels(const std::vector<std::uint8_t>& pixels) {
    std::uint64_t hash=14695981039346656037ull;
    for(auto byte:pixels){hash^=byte;hash*=1099511628211ull;}
    return hash;
}

// Core glTF permits missing normals, including skinned triangles. Keep the
// cooked source immutable; expand corners and preserve every authored weight
// and UV in a flat-shaded runtime bind copy. LBS transforms generated bind
// normals; this is not post-deformation geometric normal recomputation.
// Morph topology is deliberately not remapped by this adapter.
bool GeneratePreviewNormals(black::MeshData& mesh,std::string& error) {
    using namespace black;
    if(!mesh.normals.empty())return true;
    if(!mesh.tangents.empty()||!ValidateMeshAttributeStreams(mesh)||
       mesh.indices.empty()||mesh.indices.size()%3u||mesh.indices.size()>kSkinGpuMaxVerticesV1){
        error="Cannot generate bounded flat bind normals";return false;
    }
    MeshData out=mesh;out.vertices.clear();out.normals.clear();out.texcoords0.clear();out.indices.clear();
    out.jointIndices.clear();out.jointWeights.clear();out.jointIndices1.clear();out.jointWeights1.clear();
    out.vertices.reserve(mesh.indices.size());out.normals.reserve(mesh.indices.size());
    if(!mesh.jointIndices.empty()){out.jointIndices.reserve(mesh.indices.size());out.jointWeights.reserve(mesh.indices.size());}
    if(!mesh.jointIndices1.empty()){out.jointIndices1.reserve(mesh.indices.size());out.jointWeights1.reserve(mesh.indices.size());}
    if(!mesh.texcoords0.empty())out.texcoords0.reserve(mesh.indices.size());
    for(std::size_t tri=0;tri<mesh.indices.size();tri+=3){
        const auto ia=mesh.indices[tri],ib=mesh.indices[tri+1],ic=mesh.indices[tri+2];
        if(ia>=mesh.vertices.size()||ib>=mesh.vertices.size()||ic>=mesh.vertices.size()){
            error="Bind index out of bounds";return false;
        }
        const auto& a=mesh.vertices[ia].position;const auto& b=mesh.vertices[ib].position;const auto& c=mesh.vertices[ic].position;
        const double ux=double(b[0])-a[0],uy=double(b[1])-a[1],uz=double(b[2])-a[2];
        const double vx=double(c[0])-a[0],vy=double(c[1])-a[1],vz=double(c[2])-a[2];
        const double x=uy*vz-uz*vy,y=uz*vx-ux*vz,z=ux*vy-uy*vx;
        const auto length=std::hypot(x,y,z);
        if(!std::isfinite(length)||length<=0){error="Degenerate bind triangle normal";return false;}
        const MeshNormal n{float(x/length),float(y/length),float(z/length)};
        for(auto index:{ia,ib,ic}){
            out.indices.push_back(static_cast<std::uint32_t>(out.vertices.size()));
            out.vertices.push_back(mesh.vertices[index]);out.normals.push_back(n);
            if(!mesh.texcoords0.empty())out.texcoords0.push_back(mesh.texcoords0[index]);
            if(!mesh.jointIndices.empty()){out.jointIndices.push_back(mesh.jointIndices[index]);out.jointWeights.push_back(mesh.jointWeights[index]);}
            if(!mesh.jointIndices1.empty()){out.jointIndices1.push_back(mesh.jointIndices1[index]);out.jointWeights1.push_back(mesh.jointWeights1[index]);}
        }
    }
    if(!ValidateMeshAttributeStreams(out)){error="Generated flat bind normal stream invalid";return false;}
    mesh=std::move(out);return true;
}

struct ResidentPart {
    black::ImportedSkinnedPartV1 input;
    std::vector<std::uint32_t> joints;
    std::vector<black::math::Mat4> inverseBind;
    bool standalone=false;
};
struct NewPreviewOptions {
    bool gpu=false,locomotion=false,benchmark=false,verifyTransitions=false,pbr=false,verifyEditor=false,verifyStatic=false,verifyMorphRender=false;
    unsigned crowd=1,profileFrames=0;
    std::uint32_t proofVertex=0,proofPart=UINT32_MAX;
    std::size_t initialClip=0;
    std::filesystem::path editorProject,assetPath;
};
int RunAnimationPreview(const Rig& source,const std::filesystem::path& capture,
    black::rhi::Api backend,const NewPreviewOptions& options,std::string& error) {
    using namespace black;
    namespace fs=std::filesystem;
    std::vector<ResidentPart> parts;
    if(!source.VisitRigParts([&](const auto& part,const auto* skin) {
        ResidentPart dst;dst.input.nodeIndex=part.nodeIndex;dst.input.meshIndex=part.meshIndex;
        dst.input.primitiveIndex=part.primitiveIndex;dst.input.skinIndex=part.skinIndex;
        dst.input.bindMesh=part.bindMesh;
        if constexpr(requires {part.morphTargets;})dst.input.morphTargets=part.morphTargets;
        if(options.pbr&&dst.input.bindMesh.normals.empty()&&dst.input.morphTargets.empty()){
            const auto& mesh=dst.input.bindMesh;
            if(skin&&!options.editorProject.empty()){
                bool identity=mesh.indices.size()==mesh.vertices.size();
                for(std::size_t k=0;identity&&k<mesh.indices.size();++k)identity=mesh.indices[k]==k;
                if(!identity){error="Editor requires authored normals or identity vertex mapping";return false;}
            }
            if(!GeneratePreviewNormals(dst.input.bindMesh,error))return false;
        }
        if(skin){dst.joints=skin->joints;dst.inverseBind=skin->inverseBind;}
        else {
            // The one-weight stream is solely a GPU preview adapter for
            // any unskinned geometry; no authored skeleton is invented.
            dst.standalone=true;
            dst.input.bindMesh.jointIndices.assign(dst.input.bindMesh.vertices.size(),MeshJointIndices{0,0,0,0});
            dst.input.bindMesh.jointWeights.assign(dst.input.bindMesh.vertices.size(),MeshJointWeights{1,0,0,0});
        }
        if(!options.pbr){
            for(auto& v:dst.input.bindMesh.vertices){v.color[0]=.48f;v.color[1]=.78f;v.color[2]=.91f;}
            dst.input.bindMesh.material.reset();
        } else {
            // Neutral diagnostic material for untextured assets only. Preserve
            // all actual imported material and UV/normal/tangent metadata.
            auto& mesh=dst.input.bindMesh;
            if(mesh.normals.size()!=mesh.vertices.size()){error="PBR animation requires vertex normals";return false;}
            if(mesh.texcoords0.empty())mesh.texcoords0.assign(mesh.vertices.size(),MeshTexcoord{0,0});
            if(!mesh.material){
                auto m=std::make_shared<horizon::MaterialAssetV1>();
                m->baseColorFactor={.56f,.66f,.78f,1.f};
                m->metallicFactor=mesh.pbrMetallic;m->roughnessFactor=mesh.pbrRoughness;
                mesh.material=std::move(m);
            }
        }
        parts.push_back(std::move(dst));return true;
    },error)||parts.empty())return 20;
    // Keep diagnostic layout bounded; each character has its own persistent
    // resident mesh and palette (no instancing / sharing claim).
    if(options.verifyStatic&&std::any_of(parts.begin(),parts.end(),[](const auto& p){
        return !p.standalone||!p.input.morphTargets.empty();
    })){error="Static proof accepts only static unskinned geometry";return 20;}
    if(options.crowd<1||options.crowd>32||parts.size()>64||parts.size()*options.crowd>96){
        error="Preview crowd/part count exceeds bounded diagnostic";return 20;
    }
    const auto sample=[&](std::size_t clip,double sec,std::vector<ImportedMotionNodeV1>& pose,std::string& why){
        return source.SamplePose(clip,sec,pose,why);
    };
    std::vector<AnimationStateV1> states;
    std::vector<AnimationTransitionV1> transitions;
    AnimationRootMotionV1 root{};
    if(options.locomotion){
        for(std::size_t k=0;k<source.Clips().size();++k)states.push_back({source.Clips()[k].name,k,1.,true});
        for(std::size_t i=0;i<states.size();++i)for(std::size_t j=0;j<states.size();++j)
            if(i!=j)transitions.push_back({i,j,.35});
        for(std::size_t i=0;i<source.RestPose().size();++i)
            if(source.RestPose()[i].name=="ReferenceWalkerRig"){root.nodeIndex=static_cast<std::uint32_t>(i);break;}
    }
    std::vector<AnimationRuntimeV1> runtime(options.crowd);
    if(options.locomotion)for(auto& r:runtime)
        if(!r.Configure(source.RestPose(),source.Clips(),states,transitions,root,0,error))return 21;
    CharacterEditorSessionV1 editor;
    const bool editing=!options.editorProject.empty();
    std::vector<MeshData> originalEditorMeshes;
    std::vector<CharacterEditorPartKeyV1> editorPartKeys;
    std::vector<CharacterEditorVertexWeightsV1> appliedEditorWeights;
    if(editing){
        originalEditorMeshes.reserve(parts.size());
        editorPartKeys.reserve(parts.size());
        for(const auto& part:parts){
            originalEditorMeshes.push_back(part.input.bindMesh);
            editorPartKeys.push_back({source.RestPose()[part.input.nodeIndex].sourceId,part.input.meshIndex,part.input.primitiveIndex});
        }
        std::string fingerprint;
        std::vector<CharacterEditorPartV1> partMetadata;
        std::vector<CharacterEditorMorphV1> morphMetadata;
        std::vector<std::vector<std::uint32_t>> paletteIds;
        for(const auto& part:parts)if(!part.standalone){
            if(part.input.skinIndex>=paletteIds.size())paletteIds.resize(std::size_t(part.input.skinIndex)+1u);
            auto& palette=paletteIds[part.input.skinIndex];
            std::vector<std::uint32_t> ids;
            for(const auto joint:part.joints){
                if(joint>=source.RestPose().size()){error="Editor skin joint out of bounds";return 21;}
                ids.push_back(source.RestPose()[joint].sourceId);
            }
            if(!palette.empty()&&palette!=ids){error="Editor skin palette identity mismatch";return 21;}
            palette=std::move(ids);
        }
        if(!app::FileSha256(options.assetPath,fingerprint,error)||
           !BuildCharacterEditorMetadataV1(source.RestPose(),source.Parts(),source.RestMorphWeights(),partMetadata,morphMetadata,error,paletteIds)||
           !editor.Configure(fingerprint,source.RestPose(),source.Clips(),partMetadata,morphMetadata,error))return 21;
        if(fs::exists(options.editorProject)){
            if(options.verifyEditor){error="Editor verification needs new project file";return 21;}
            if(!editor.Open(options.editorProject,error))return 21;
        }else if(!editor.SelectClip(static_cast<std::uint32_t>(options.initialClip),error))return 21;
        if(options.verifyEditor){
            const auto bone=std::find_if(editor.Nodes().begin(),editor.Nodes().end(),[](const auto& n){return n.bone;});
            if(editor.Morphs().empty()&&bone==editor.Nodes().end()){error="Editor proof requires a morph or bone";return 21;}
            auto next=editor.State();
            next.seconds=source.Clips()[options.initialClip].durationSeconds*.25;
            next.rate=.75;next.loop=false;next.crossfadeSeconds=.4;
            if(!editor.Morphs().empty()){
                const auto preferred=std::find_if(editor.Morphs().begin(),editor.Morphs().end(),[](const auto& m){return m.usdTargets.size()>1;});
                const auto& morph=preferred!=editor.Morphs().end()?*preferred:editor.Morphs().front();
                next.selectedMorph=morph.key;
                if(morph.usdTargets.size()>1)std::cout<<"LOGICAL_MORPH_PROOF driver="<<morph.name<<" expanded_lanes="<<morph.usdTargets.size()<<'\n';
                const auto linked=std::count_if(editor.Parts().begin(),editor.Parts().end(),
                    [&](const auto& p){return p.key.nodeSourceId==morph.key.nodeSourceId;});
                if(linked>1)std::cout<<"LINKED_MORPH_PROOF parts="<<linked<<" one node override\n";
                next.selectedNodeId=next.selectedMorph.nodeSourceId;
                next.overrides.push_back({next.selectedMorph,.75f});
            }else next.selectedNodeId=bone->sourceId;
            if(!editor.Edit(next,error)||!editor.CanUndo()||!editor.Undo(error)||!editor.CanRedo()||
               !editor.Redo(error)){error="Editor edit/undo/redo proof failed: "+error;return 21;}
            const auto saved=editor.State();
            if(saved.overrides.size()!=(editor.Morphs().empty()?0u:1u)||!editor.Save(options.editorProject,error)||
               !editor.Open(options.editorProject,error)||editor.State()!=saved){
                error="Editor project save/reopen proof failed: "+error;return 21;
            }
            std::cout<<"EDITOR_PROOF saved and reopened matching fingerprint, undo/redo, "<<(editor.Morphs().empty()?"":"override=.75 ")<<"rate=.75 crossfade=.4\n";
        }
    }
    SkinPlaybackClockV1 clock;
    const auto selectedClip=editing&&editor.State().clipIndex!=UINT32_MAX?editor.State().clipIndex:options.initialClip;
    if(!clock.Select(source.Clips(),selectedClip)){error="No initial playable clip";return 21;}
    if(editing){clock.Seek(editor.State().seconds);clock.SetRate(editor.State().rate);clock.SetLoop(editor.State().loop);}
    clock.SetPlaying(!editing);
    std::vector<std::vector<math::Mat4>> palettes(parts.size()*options.crowd);
    std::vector<std::vector<float>> morphWeights(palettes.size());
    const bool hasMorph=std::any_of(parts.begin(),parts.end(),[](const auto& p){return !p.input.morphTargets.empty();});
    std::vector<math::Vec3> motion(options.crowd);
    std::size_t currentState=0,targetState=0;
    bool blending=false;
    double blend=0;
    // Bound a representative initial pose, plus crowd spacing.
    std::vector<DeformedSkinPartV1> first;
    if(!source.SampleDeformed(clock.Clip(),0,first,error))return 21;
    std::array<float,3> low{},high{};
    low.fill(std::numeric_limits<float>::max());high.fill(-std::numeric_limits<float>::max());
    const auto expand=[&](const auto& frame){
        for(const auto& part:frame)for(const auto& v:part.worldMesh.vertices)for(std::size_t k=0;k<3;++k){
            low[k]=(std::min)(low[k],v.position[k]);high[k]=(std::max)(high[k],v.position[k]);
        }
    };
    expand(first);
    // Evaluate endpoint and midpoint for non-locomotion camera framing.
    if(options.pbr&&!options.locomotion)for(double sec:{clock.Duration()*.5,clock.Duration()}){
        if(!source.SampleDeformed(clock.Clip(),sec,first,error))return 21;
        expand(first);
    }
    const auto extent=(std::max)({high[0]-low[0],high[1]-low[1],high[2]-low[2],.01f});
    unsigned columns=1;while(columns*columns<options.crowd)++columns;
    const unsigned rows=(options.crowd+columns-1u)/columns;
    const float spacing=extent*1.35f;
    const float widthWorld=extent+float(columns-1u)*spacing;
    const float depthWorld=extent+float(rows-1u)*spacing;
    const math::Vec3 center{(low[0]+high[0])*.5f+float(columns-1u)*spacing*.5f,
        (low[1]+high[1])*.5f,(low[2]+high[2])*.5f+float(rows-1u)*spacing*.5f};
    const auto viewExtent=(std::max)(widthWorld,depthWorld);
    const bool horizontal=(high[2]-low[2])>2*(high[1]-low[1]);
    const math::Vec3 eye=options.crowd==1&&horizontal?
        math::Vec3{center.x+.12f*viewExtent,center.y+2.6f*viewExtent,center.z+.18f*viewExtent}:
        math::Vec3{center.x+1.15f*viewExtent,center.y+(options.crowd>1?1.2f:.55f)*viewExtent,center.z+2.3f*viewExtent};
    const math::Vec3 up=options.crowd==1&&horizontal?math::Vec3{0,0,-1}:math::Vec3{0,1,0};
    std::vector<ImportedMotionNodeV1> editorShownPose,editorBlendFrom;
    MorphWeightsV1 editorShownMorphs,editorBlendMorphs;
    double editorFadeElapsed=0.,editorFadeDuration=0.;
    std::uint32_t shownEditorClip=editing?editor.State().clipIndex:UINT32_MAX;
    auto startEditorFade=[&](){
        if(!editing||shownEditorClip==editor.State().clipIndex)return;
        shownEditorClip=editor.State().clipIndex;
        editorFadeDuration=editor.State().crossfadeSeconds;editorFadeElapsed=0.;
        editorBlendFrom=editorShownPose;editorBlendMorphs=editorShownMorphs;
    };
    auto evaluate=[&](double time,double dt)->bool {
        for(unsigned c=0;c<options.crowd;++c){
            std::vector<ImportedMotionNodeV1> pose;
            MorphWeightsV1 nodeWeights;
            if(editing){
                const auto& edit=editor.State();
                if(edit.clipIndex==UINT32_MAX){pose=source.RestPose();nodeWeights=source.RestMorphWeights();}
                else{
                    if(!sample(clock.Clip(),time,pose,error)||
                       (hasMorph&&!source.SampleMorphWeights(clock.Clip(),time,nodeWeights,error)))return false;
                    // Audition explicit root extraction from authored scrub time.
                    if(edit.rootMotionNodeId!=UINT32_MAX&&edit.rootMotionAxes){
                        const auto it=std::find_if(source.RestPose().begin(),source.RestPose().end(),[&](const auto& n){return n.sourceId==edit.rootMotionNodeId;});
                        if(it==source.RestPose().end()){error="Editor root no longer exists";return false;}
                        AnimationRootMotionV1 extraction{};
                        extraction.nodeIndex=static_cast<std::uint32_t>(it-source.RestPose().begin());
                        extraction.x=(edit.rootMotionAxes&1u)!=0;extraction.y=(edit.rootMotionAxes&2u)!=0;extraction.z=(edit.rootMotionAxes&4u)!=0;
                        AnimationRuntimeV1 audition;
                        const std::array<AnimationStateV1,1> auditionState={AnimationStateV1{"Inspector",clock.Clip(),1.,false}};
                        AnimationFrameV1 frame;
                        if(!audition.Configure(source.RestPose(),source.Clips(),auditionState,{},extraction,0,error)||
                           !audition.Tick(time,sample,frame,error))return false;
                        pose=std::move(frame.pose);motion[c]=frame.rootDelta;
                    }
                }
                if(!editor.ApplyAuthoredPose(edit.clipIndex,edit.clipIndex==UINT32_MAX?0.:time,pose,error))return false;
                if(hasMorph&&!editor.ApplyMorphOverrides(nodeWeights,error))return false;
                if(editorFadeDuration>0.&&!editorBlendFrom.empty()){
                    editorFadeElapsed=(std::min)(editorFadeDuration,editorFadeElapsed+(std::max)(0.,dt));
                    const double alpha=editorFadeElapsed/editorFadeDuration;
                    std::vector<ImportedMotionNodeV1> mixed;
                    if(!BlendImportedPosesV1(editorBlendFrom,pose,alpha,mixed,error))return false;
                    pose=std::move(mixed);
                    if(hasMorph){
                        MorphWeightsV1 weights;
                        if(!BlendMorphWeightsV1(editorBlendMorphs,nodeWeights,static_cast<float>(alpha),weights,error))return false;
                        nodeWeights=std::move(weights);
                    }
                    if(alpha>=1.){editorBlendFrom.clear();editorBlendMorphs.clear();editorFadeDuration=0.;}
                }
                editorShownPose=pose;editorShownMorphs=nodeWeights;
            }else if(options.locomotion){
                AnimationFrameV1 f;
                if(!runtime[c].Tick(dt,sample,f,error))return false;
                motion[c].x+=f.rootDelta.x;motion[c].y+=f.rootDelta.y;motion[c].z+=f.rootDelta.z;
                if(c==0){currentState=f.state;targetState=f.targetState;blend=f.blend;blending=f.transitioning;}
                if(hasMorph){
                    if(!source.SampleMorphWeights(states[f.state].clip,f.seconds,nodeWeights,error))return false;
                    if(f.transitioning){
                        MorphWeightsV1 to,mixed;
                        if(!source.SampleMorphWeights(states[f.targetState].clip,f.targetSeconds,to,error)||
                           !BlendMorphWeightsV1(nodeWeights,to,static_cast<float>(f.blend),mixed,error))return false;
                        nodeWeights=std::move(mixed);
                    }
                }
                pose=std::move(f.pose);
            } else {
                const auto dur=clock.Duration();
                const auto shifted=(c==0||dur<=0)?time:std::fmod(time+double(c)*.23,dur);
                if(!sample(clock.Clip(),shifted,pose,error)||
                   (hasMorph&&!source.SampleMorphWeights(clock.Clip(),shifted,nodeWeights,error)))return false;
            }
            for(std::size_t p=0;p<parts.size();++p){
                const auto idx=std::size_t(c)*parts.size()+p;
                auto& palette=palettes[idx];
                const auto& part=parts[p];
                if(!part.input.morphTargets.empty()){
                    if(part.input.nodeIndex>=nodeWeights.size()){error="Morph weight node missing";return false;}
                    morphWeights[idx]=nodeWeights[part.input.nodeIndex];
                }
                if(part.standalone){
                    if(part.input.nodeIndex>=pose.size()){error="Morph node missing";return false;}
                    palette={pose[part.input.nodeIndex].geometryWorld};
                }else if(!BuildSkinPaletteWorldV1(pose,part.joints,part.inverseBind,palette,error))return false;
                for(auto& m:palette){
                    m.at(3,0)+=float(c%columns)*spacing;
                    m.at(3,2)+=float(c/columns)*spacing;
                }
            }
        }
        return true;
    };
    if(!evaluate(editing?clock.Seconds():0.,0))return 21;

    State state;
    const wchar_t* name=L"BlackEngineAnimationPreview";
    WNDCLASSW wc{};wc.lpfnWndProc=WindowProc;wc.hInstance=GetModuleHandleW(nullptr);
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=name;
    if(!RegisterClassW(&wc)){error="Cannot register animation window";return 22;}
    RECT rect{0,0,960,640};AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
    HWND hwnd=CreateWindowExW(0,name,L"Black Engine | Character Animation",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,wc.hInstance,&state);
    if(!hwnd){error="Cannot create animation window";return 22;}
    struct WindowGuard { HWND handle; ~WindowGuard(){if(handle)DestroyWindow(handle);} } guard{hwnd};
    std::unique_ptr<app::CharacterInspectorWindowV1> inspector;
    if(capture.empty()&&!options.profileFrames){ShowWindow(hwnd,SW_SHOW);UpdateWindow(hwnd);}
    if(editing&&(capture.empty()||options.verifyEditor)){
        inspector=std::make_unique<app::CharacterInspectorWindowV1>(editor,options.editorProject);
        if(!inspector->Open(hwnd,capture.empty())){error="Cannot open native inspector window";return 22;}
        if(options.verifyEditor){
            if(!inspector->VerifyControls(error,options.proofVertex,options.proofPart))return 22;
            std::cout<<"NATIVE_INSPECTOR_PROOF actual Win32 controls: metadata, available morph/bone/key/weight edits, Undo/Redo, Save/Open PASS\n";
        }
    }
    // Retain original immutable bind data; an authored weight entry is a complete
    // vertex replacement, and undo must restore the source rather than compound edits.
    if(editing){
        for(std::size_t k=0;k<parts.size();++k){
            auto next=originalEditorMeshes[k];
            if(!editor.ApplyVertexWeights(editorPartKeys[k],next,error))return 23;
            parts[k].input.bindMesh=std::move(next);
        }
        appliedEditorWeights=editor.State().vertexWeights;
    }
    RECT client{};GetClientRect(hwnd,&client);
    unsigned width=static_cast<unsigned>(client.right),height=static_cast<unsigned>(client.bottom);
    Renderer renderer;Scene scene;MeshBinding binding;
    SkinGpuResidentRendererV1 resident;
    std::vector<EntityHandle> gpuSceneHandles;
    if(options.gpu&&!options.pbr) {
        if(!resident.Open(hwnd,width,height,backend,capture.empty(),error))return 23;
        for(std::size_t k=0;k<palettes.size();++k){
            const auto& p=parts[k%parts.size()].input;
            std::vector<SkinGpuMorphTargetViewV1> targets;
            for(const auto& t:p.morphTargets)targets.push_back({t.position,t.normal,t.tangent});
            if(!resident.AddMesh(p.bindMesh,palettes[k],targets,error))return 23;
        }
    } else {
        renderer.SetDirect3DGeneration({12,0});renderer.SetVsync(capture.empty()&&!options.profileFrames);
        if(options.pbr){
            RendererOptionsV1 config{};
            config.profile=RendererProfileV1::NativeHorizonV1;
            // Neutral studio-like diagnostic lighting, not a game environment.
            config.nativeDiffuseEnvironmentV1={.40f,.45f,.50f};
            horizon::SceneLightingV1 lighting{};
            lighting.sun.directional.illuminanceLux=14.f;
            lighting.environment.ambientRadiance={.35f,.40f,.45f};
            if(!scene.SetLightingV1(lighting)){error="Preview lighting rejected";return 23;}
            if(!renderer.Initialize(hwnd,width,height,backend,config)){error=renderer.LastError();return 23;}
            // Real static receiver underneath the animated object(s).
            auto floor=std::make_shared<MeshData>();
            const float floorY=low[1]-.06f*extent,halfX=widthWorld*.9f,halfZ=depthWorld*.9f;
            floor->vertices={{{center.x-halfX,floorY,center.z-halfZ},{.42f,.44f,.48f}},
                {{center.x-halfX,floorY,center.z+halfZ},{.42f,.44f,.48f}},
                {{center.x+halfX,floorY,center.z+halfZ},{.42f,.44f,.48f}},
                {{center.x+halfX,floorY,center.z-halfZ},{.42f,.44f,.48f}}};
            floor->indices={0,1,2,0,2,3};
            floor->normals.assign(4,MeshNormal{0,1,0});
            floor->texcoords0={{0,0},{0,1},{1,1},{1,0}};
            auto mat=std::make_shared<horizon::MaterialAssetV1>();
            mat->baseColorFactor={.36f,.42f,.48f,1.f};mat->roughnessFactor=.86f;
            floor->material=std::move(mat);
            if(!scene.Add({floor,math::Identity()})){error="PBR receiver add failed";return 23;}
            if(options.gpu)for(std::size_t k=0;k<palettes.size();++k){
                const auto& p=parts[k%parts.size()].input;
                auto handle=scene.Add({std::make_shared<const MeshData>(p.bindMesh),math::Identity()});
                std::vector<SkinGpuMorphTargetViewV1> targets;
                for(const auto& t:p.morphTargets)targets.push_back({t.position,t.normal,t.tangent});
                if(!handle||!renderer.BindGpuSkinMeshV1(scene,handle,palettes[k].size(),targets)){
                    error=renderer.LastError();return 23;
                }
                gpuSceneHandles.push_back(handle);
            }
        }else if(!renderer.Initialize(hwnd,width,height,backend)){error=renderer.LastError();return 23;}
    }
    // Stage fully validated replacement meshes before mutating live state.
    // GPU PBR replaces immutable Scene handles, keeping old ones alive until
    // every new binding is ready. Retirement waits for outstanding GPU fences.
    auto refreshEditorWeights=[&]()->bool{
        if(!editing||appliedEditorWeights==editor.State().vertexWeights)return true;
        std::vector<MeshData> draft;
        std::vector<std::size_t> changed;
        draft.reserve(parts.size());
        for(std::size_t k=0;k<parts.size();++k){
            auto next=originalEditorMeshes[k];
            if(!editor.ApplyVertexWeights(editorPartKeys[k],next,error))return false;
            const auto& old=parts[k].input.bindMesh;
            if(old.jointIndices!=next.jointIndices||old.jointWeights!=next.jointWeights||
               old.jointIndices1!=next.jointIndices1||old.jointWeights1!=next.jointWeights1)changed.push_back(k);
            draft.push_back(std::move(next));
        }
        if(options.gpu&&!options.pbr&&!changed.empty()){
            error="Weight editing requires PBR GPU or explicit CPU mode";return false;
        }
        if(options.gpu&&options.pbr&&!changed.empty()){
            std::vector<std::pair<std::size_t,EntityHandle>> replacements;
            auto discard=[&](){
                for(const auto& [k,h]:replacements){renderer.UnbindGpuSkinMeshV1(scene,h);scene.Remove(h);}
            };
            for(const auto k:changed){
                const auto& p=parts[k].input;
                std::vector<SkinGpuMorphTargetViewV1> targets;
                for(const auto& t:p.morphTargets)targets.push_back({t.position,t.normal,t.tangent});
                auto h=scene.Add({std::make_shared<const MeshData>(draft[k]),math::Identity()});
                if(!h){error="Authored weight mesh rejected";discard();return false;}
                if(!renderer.BindGpuSkinMeshV1(scene,h,palettes[k].size(),targets)){
                    error=renderer.LastError();scene.Remove(h);discard();return false;
                }
                replacements.emplace_back(k,h);
            }
            for(const auto& [k,h]:replacements){
                if(!renderer.UnbindGpuSkinMeshV1(scene,gpuSceneHandles[k])||!scene.Remove(gpuSceneHandles[k])){
                    error="GPU weight edit retirement failure: "+renderer.LastError();return false;
                }
                gpuSceneHandles[k]=h;
            }
            if(renderer.GpuSkinBindingCountV1()!=palettes.size()){
                error="GPU weight edit changed resident binding count";return false;
            }
        }
        for(const auto k:changed)parts[k].input.bindMesh=std::move(draft[k]);
        appliedEditorWeights=editor.State().vertexWeights;
        if(!changed.empty())std::cout<<"EDITOR_WEIGHT_REFRESH parts="<<changed.size()
            <<" gpu="<<options.gpu<<" bindings="<<renderer.GpuSkinBindingCountV1()<<'\n';
        return true;
    };
    auto view=math::LookAtRH(eye,center,up);
    auto projection=[&](){return math::PerspectiveFovRH(.75f,float(width)/float(height),extent*.01f,viewExtent*20.f);};
    auto draw=[&](std::vector<std::uint8_t>* pixels)->bool {
        if(options.gpu&&!options.pbr)return resident.Render(palettes,morphWeights,math::Multiply(view,projection()),error,pixels);
        if(options.gpu&&options.pbr){
            std::vector<SceneGpuSkinPoseV1> poses;
            poses.reserve(palettes.size());
            for(std::size_t k=0;k<palettes.size();++k)poses.push_back({gpuSceneHandles[k],palettes[k],morphWeights[k]});
            renderer.SetView(view);renderer.SetProjection(projection());
            renderer.SetVerificationReadbackEnabled(pixels!=nullptr);
            if(!renderer.RenderGpuSkinV1(scene,poses,pixels!=nullptr)){error=renderer.LastError();return false;}
            if(pixels&&!renderer.LastVerificationFramePixels(*pixels)){error=renderer.LastError();return false;}
            const auto diag=renderer.Diagnostics();
            if(diag.blackHorizonLitDrawCalls==0u||diag.sunShadowDraws==0u||
               diag.gpuSkinSceneMeshesV1!=palettes.size()||
               (pixels&&!diag.gpuSkinSceneStatusVerifiedV1)){
                error="PBR GPU path failed skin/lit/shadow/status proof";return false;
            }
            return true;
        }
        std::vector<DeformedSkinPartV1> snapshots;
        snapshots.reserve(palettes.size());
        for(std::size_t k=0;k<palettes.size();++k){
            const auto& p=parts[k%parts.size()].input;
            DeformedSkinPartV1 d;d.nodeIndex=static_cast<std::uint32_t>(k);
            d.meshIndex=p.meshIndex;d.primitiveIndex=p.primitiveIndex;d.skinIndex=p.skinIndex;
            MeshData morphed;
            const auto* bind=&p.bindMesh;
            if(!p.morphTargets.empty()){
                if(!MorphBindMeshV1(p,morphWeights[k],morphed,error))return false;bind=&morphed;
            }
            if(!DeformSkinMeshWorldV1(*bind,palettes[k],d.worldMesh,error))return false;
            snapshots.push_back(std::move(d));
        }
        if(!binding.Apply(scene,snapshots,error,options.pbr))return false;
        renderer.SetView(view);renderer.SetProjection(projection());
        renderer.SetVerificationReadbackEnabled(pixels!=nullptr);
        if(!renderer.Render(scene)){error=renderer.LastError();return false;}
        const auto firstDiag=renderer.Diagnostics();
        if(pixels&&(!renderer.Render(scene)||!renderer.LastVerificationFramePixels(*pixels))){
            error=renderer.LastError();return false;
        }
        if(options.pbr){
            const auto diag=renderer.Diagnostics();
            if(!diag.blackHorizonLitDrawCalls||
               (!firstDiag.sunShadowDraws&&!diag.sunShadowDraws&&!diag.sunClipmapPagesReused&&!diag.sunClipmapPlanHit)){
                error="CPU PBR path produced no lit/shadow draw or shadow cache reuse";return false;
            }
        }
        return true;
    };
    std::vector<std::uint8_t> morphEditedProof,morphClearedProof;
    if(options.verifyMorphRender) {
        const auto saved=editor.State();
        if(saved.overrides.empty()){error="Morph render proof requires an authored override";return 23;}
        auto cleared=saved;cleared.overrides.clear();
        const auto sampleTime=clock.Duration()*.5;
        std::vector<std::uint8_t> authored,reset,restored;
        if(!evaluate(sampleTime,0)||!draw(&authored)||
           !editor.Edit(cleared,error)||!evaluate(sampleTime,0)||!draw(&reset)||
           !editor.Undo(error)||editor.State()!=saved||!evaluate(sampleTime,0)||!draw(&restored))return 23;
        if(authored!=restored||authored==reset){error="Native morph edit did not change and restore actual rendered pixels";return 23;}
        if(!capture.empty()){morphEditedProof=std::move(authored);morphClearedProof=std::move(reset);}
        std::cout<<"NATIVE_MORPH_RENDER_PROOF edit/reset/undo exact pixel restoration PASS\n";
    }
    if(options.verifyEditor&&!editor.State().boneKeys.empty()){
        const auto saved=editor.State();
        const auto entry=saved.boneKeys.front();
        const auto sampleTime=clock.Duration()*.5;
        std::vector<std::uint8_t> authored,reset,restored;
        if(!evaluate(sampleTime,0)||!draw(&authored)||
           !editor.RemoveBoneKey(entry.nodeSourceId,entry.clipIndex,entry.seconds,error)||
           !evaluate(sampleTime,0)||!draw(&reset)||
           !editor.Undo(error)||editor.State()!=saved||
           !evaluate(sampleTime,0)||!draw(&restored))return 23;
        if(authored!=restored||authored==reset){error="Native bone edit did not change and restore actual rendered pixels";return 23;}
        std::cout<<"NATIVE_BONE_RENDER_PROOF edit/reset/undo exact pixel restoration PASS\n";
    }
    if(options.verifyEditor&&!editor.State().vertexWeights.empty()&&std::any_of(parts.begin(),parts.end(),[](const auto& p){return !p.standalone&&p.joints.size()>1u;})){
        const auto saved=editor.State();
        const auto entry=saved.vertexWeights.front();
        const auto sampleTime=clock.Duration()*.5;
        std::vector<std::uint8_t> authored,reset,restored;
        if(!evaluate(sampleTime,0)||!draw(&authored)||
           !editor.ClearVertexWeights(entry.partKey,entry.vertexIndex,error)||!refreshEditorWeights()||
           !evaluate(sampleTime,0)||!draw(&reset)||
           !editor.Undo(error)||editor.State()!=saved||!refreshEditorWeights()||
           !evaluate(sampleTime,0)||!draw(&restored))return 23;
        if(authored!=restored||authored==reset){error=authored==reset?"Native weight edit was not visible at the selected proof vertex":"Native weight edit undo did not restore actual rendered pixels";return 23;}
        std::cout<<"NATIVE_WEIGHT_RENDER_PROOF edit/reset/undo exact pixel restoration PASS\n";
    }
    if(options.verifyEditor&&source.Clips().size()>1u){
        const auto saved=editor.State();
        const auto clip=static_cast<std::uint32_t>((saved.clipIndex+1u)%source.Clips().size());
        auto alternate=saved;alternate.clipIndex=clip;alternate.seconds=source.Clips()[clip].durationSeconds*.5;
        alternate.crossfadeSeconds=.4;
        // A clip change snapshots the currently displayed edited pose and morphs.
        // Compare start and terminal blend endpoints with independently evaluated poses.
        if(!evaluate(clock.Seconds(),0))return 23;
        const auto from=editorShownPose;
        const auto fromWeights=editorShownMorphs;
        if(!editor.Edit(alternate,error)||!clock.Select(source.Clips(),clip)||!clock.Seek(alternate.seconds))return 23;
        startEditorFade();
        if(!evaluate(alternate.seconds,0))return 23;
        // Matrix comparison tolerates local TRS decomposition rounding.
        auto nearPose=[](const auto& a,const auto& b){
            if(a.size()!=b.size())return false;
            for(std::size_t n=0;n<a.size();++n)for(unsigned row=0;row<4;++row)for(unsigned col=0;col<4;++col)
                if(std::abs(a[n].world.at(row,col)-b[n].world.at(row,col))>2e-4f)return false;
            return true;
        };
        if(!nearPose(editorShownPose,from)||editorShownMorphs!=fromWeights){error="Editor crossfade start mismatch";return 23;}
        std::vector<std::uint8_t> pixels;
        if(!evaluate(alternate.seconds,.2)||!draw(&pixels)||editorFadeElapsed<.19||editorFadeDuration<=0.)return 23;
        if(!evaluate(alternate.seconds,.2)||!draw(&pixels)||editorFadeDuration!=0.)return 23;
        const auto terminal=editorShownPose;const auto terminalWeights=editorShownMorphs;
        if(!evaluate(alternate.seconds,0)||!nearPose(editorShownPose,terminal)||editorShownMorphs!=terminalWeights){
            error="Editor crossfade end mismatch";return 23;
        }
        if(!editor.Undo(error)||editor.State()!=saved||!clock.Select(source.Clips(),saved.clipIndex)||!clock.Seek(saved.seconds))return 23;
        shownEditorClip=saved.clipIndex;editorFadeDuration=0.;editorBlendFrom.clear();editorBlendMorphs.clear();
        std::cout<<"NATIVE_EDITOR_BLEND_PROOF authored clip transition start, midpoint render, end PASS\n";
    }
    auto request=[&](std::size_t next)->bool {
        for(auto& r:runtime)if(!r.RequestState(next,error))return false;
        return true;
    };
    if(options.profileFrames){
        using namespace frame_benchmark;
        std::vector<double> pose,render,total,gpu;
        pose.reserve(options.profileFrames);render.reserve(options.profileFrames);
        total.reserve(options.profileFrames);gpu.reserve(options.profileFrames);
        std::set<std::uint64_t> measured,observed;
        const auto collectGpu=[&](){
            const auto d=renderer.Diagnostics();
            for(std::uint32_t j=0;j<d.gpuTimestampCount;++j){
                const auto& timing=d.gpuTimestampResults[j];
                if(timing.scope==rhi::GpuTimestampScope::Frame&&timing.durationNanoseconds&&
                   measured.contains(timing.submissionSerial)&&observed.insert(timing.submissionSerial).second)
                    gpu.push_back(double(timing.durationNanoseconds)/1e6);
            }
        };
        for(unsigned i=0;i<30+options.profileFrames;++i){
            const auto t=clock.Duration()*double(i%options.profileFrames)/double(options.profileFrames-1);
            const auto a=Clock::now();
            if(!evaluate(t,0.))return 25;
            const auto b=Clock::now();
            if(!draw(nullptr))return 26;
            const auto c=Clock::now();
            if(i>=30){
                pose.push_back(Ms(a,b));render.push_back(Ms(b,c));total.push_back(Ms(a,c));
                const auto serial=renderer.Diagnostics().lastSubmittedSerial;if(serial)measured.insert(serial);
            }
            collectGpu();
        }
        for(unsigned i=0;i<8&&gpu.size()<measured.size();++i){if(!draw(nullptr))return 26;collectGpu();}
        Report("cpu_pose",pose);Report("cpu_draw",render);Report("cpu_total",total);Report("gpu_timestamp",gpu);
        std::size_t vertices=0;for(auto& part:parts)vertices+=part.input.bindMesh.vertices.size();
        if(gpu.size()!=options.profileFrames||measured.size()!=options.profileFrames){std::cerr<<"Incomplete GPU frame timestamp coverage\n";return 1;}
        std::cout<<"NATIVE_CHARACTER_PROFILE PASS frames="<<options.profileFrames<<" warmup=30 width="<<width<<" height="<<height
            <<" gpu_skin="<<options.gpu<<" crowd="<<options.crowd<<" total_vertices="<<vertices*options.crowd
            <<" gpu_samples="<<gpu.size()<<" measured_serials="<<measured.size()<<'\n';
        return 0;
    }
    if(!capture.empty()){
        if(!fs::create_directories(capture)){error="Verification output directory already exists";return 24;}
        if(!morphEditedProof.empty()&&(!WritePpm(capture/L"morph-edited.ppm",width,height,morphEditedProof)||
                                      !WritePpm(capture/L"morph-cleared.ppm",width,height,morphClearedProof))){
            error="Cannot write native morph edit comparison";return 24;
        }
        const unsigned ticks=options.benchmark?120u:(options.verifyTransitions?65u:30u);
        std::vector<double> timings;
        std::array<std::uint64_t,3> hashes{};
        unsigned snap=0,blendFrames=0;
        const auto wholeBegin=std::chrono::steady_clock::now();
        bool visitedWalk=false,visitedRun=false;
        for(unsigned i=0;i<=ticks;++i){
            if(options.verifyTransitions){
                if(i==8u&&!request(1))return 25;
                if(i==28u&&!request(2))return 25;
                if(i==48u&&!request(0))return 25;
            }
            const auto begin=std::chrono::steady_clock::now();
            const auto t=clock.Duration()*double(i)/ticks;
            if(!evaluate(t,options.locomotion&&i!=0?.1:0.))return 25;
            const bool snapshot=i==0u||i==ticks/2u||i==ticks;
            std::vector<std::uint8_t> pixels;
            if(!draw(snapshot?&pixels:nullptr))return 26;
            if(!snapshot&&i>0)timings.push_back(std::chrono::duration<double,std::milli>(
                std::chrono::steady_clock::now()-begin).count());
            if(blending&&blend>0&&blend<1)++blendFrames;
            visitedWalk=visitedWalk||currentState==1;visitedRun=visitedRun||currentState==2;
            if(snapshot) {
                if(!WritePpm(capture/(L"pose-"+std::to_wstring(snap)+L".ppm"),width,height,pixels)){
                    error="Invalid verification pixels";return 26;
                }
                if(pixels.size()<8){error="Empty verification pixels";return 26;}
                bool nonuniform=false;for(std::size_t k=4;k<pixels.size();k+=4)
                    if(pixels[k]!=pixels[0]||pixels[k+1]!=pixels[1]||pixels[k+2]!=pixels[2]){nonuniform=true;break;}
                if(!nonuniform){error="Rendered frame contains no visible geometry";return 26;}
                hashes[snap]=HashPixels(pixels);
                std::cout<<"capture="<<snap<<" state="<<currentState<<" target="<<targetState
                    <<" blend="<<blend<<" root_z="<<motion[0].z<<" hash="<<hashes[snap]<<'\n';++snap;
            }
        }
        const bool same=hashes[0]==hashes[1]&&hashes[1]==hashes[2];
        if(options.verifyStatic&&!same){error="Static cooked geometry changed over playback";return 27;}
        if(!options.verifyStatic&&same){error="Rendered geometry never changed";return 27;}
        if(options.verifyStatic)std::cout<<"STATIC_COOKED_RENDER_PROOF all three image hashes identical\n";
        if(options.verifyTransitions&&(!visitedWalk||!visitedRun||blendFrames<6u||std::abs(motion[0].z)<.5f)){
            error="Animation transition/root-motion proof failed";return 27;
        }
        std::sort(timings.begin(),timings.end());
        const auto q95=(timings.size()*95u+99u)/100u-1u;
        std::size_t vertices=0;for(auto& p:parts)vertices+=p.input.bindMesh.vertices.size();
        const auto wholeMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-wholeBegin).count();
        if(options.pbr){
            const auto diag=renderer.Diagnostics();
            std::cout<<"PBR lit_draws="<<diag.blackHorizonLitDrawCalls<<" shadow_draws="<<diag.sunShadowDraws
                <<" gpu_scene_meshes="<<diag.gpuSkinSceneMeshesV1<<" gpu_scene_vertices="<<diag.gpuSkinSceneVerticesV1
                <<" gpu_palette_bytes="<<diag.gpuSkinScenePaletteBytesV1<<" gpu_status_verified="<<diag.gpuSkinSceneStatusVerifiedV1<<'\n';
        }
        std::cout<<(options.gpu?"resident-gpu":"cpu")<<" characters="<<options.crowd
            <<" total_vertices="<<vertices*options.crowd<<" measured_frames="<<timings.size()
            <<" submit_ms_p50="<<timings[timings.size()/2u]<<" submit_ms_p95="<<timings[q95]
            <<" batch_wall_ms="<<wholeMs<<" including_checkpoints="<<(ticks+1u)
            <<" blend_frames="<<blendFrames<<" root_delta_z="<<motion[0].z<<'\n';
        return 0;
    }
    using Timer=std::chrono::steady_clock;
    auto previous=Timer::now();
    black::app::PreviewTitleCadence caption;
    std::wstring lastCaption;
    bool paused=editing;
    state.resized=false;
    while(!state.quit){
        MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT){state.quit=true;break;}TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        if(state.quit)break;
        const auto now=Timer::now();double elapsed=(std::min)(.25,std::chrono::duration<double>(now-previous).count());previous=now;
        if(state.minimized){if(!WaitPreviewInput(100))return 29;continue;}
        if(state.resized){
            state.resized=false;GetClientRect(hwnd,&client);
            if(client.right<=0||client.bottom<=0)continue;
            width=static_cast<unsigned>(client.right);height=static_cast<unsigned>(client.bottom);
            if(options.gpu&&!options.pbr?!resident.Resize(width,height,error):!renderer.Resize(width,height))return 28;
        }
        if(inspector){
            if(state.showInspector){inspector->Show();state.showInspector=false;}
            if(inspector->Changed()){
                const auto& edit=editor.State();
                startEditorFade();
                if(edit.clipIndex!=UINT32_MAX&&(!clock.Select(source.Clips(),edit.clipIndex)||!clock.Seek(edit.seconds)))return 29;
                clock.SetRate(edit.rate);clock.SetLoop(edit.loop);paused=true;
                if(!refreshEditorWeights())return 29;
            }
            if(inspector->TogglePlay()&&editor.State().clipIndex!=UINT32_MAX)paused=!paused;
            if(state.toggle&&editor.State().clipIndex!=UINT32_MAX)paused=!paused;
            state.toggle=false;state.seek=0;state.clip=0;state.rate=0;state.restart=false;
            clock.SetPlaying(!paused);clock.SetLoop(editor.State().loop);
            if(!clock.Advance(elapsed))return 29;
            if(!evaluate(clock.Seconds(),elapsed)||!draw(nullptr))return 29;
            if(caption.Due(Timer::now())) {
                const auto title=L"Black Engine | Character editor | "+std::to_wstring(clock.Seconds())+
                    L" s | I show inspector | Space play/pause | Esc close";
                if(title!=lastCaption){SetWindowTextW(hwnd,title.c_str());lastCaption=title;}
            }
            if(!PacePreviewFrame(now))return 29;
            continue;
        }
        if(state.toggle){paused=!paused;state.toggle=false;}
        clock.SetPlaying(!paused);clock.SetLoop(state.loop);
        if(options.locomotion) {
            if(state.clip){if(!runtime[0].Transitioning()&&!request((currentState+1u)%states.size()))return 29;state.clip=0;}
            if(state.restart){
                for(auto& r:runtime)if(!r.Configure(source.RestPose(),source.Clips(),states,transitions,root,0,error))return 29;
                std::fill(motion.begin(),motion.end(),math::Vec3{});state.restart=false;
            }
            state.seek=0;
        } else {
            if(state.restart){clock.Seek(0);state.restart=false;}
            if(state.seek){clock.Seek(std::clamp(clock.Seconds()+double(state.seek)*.1,0.,clock.Duration()));state.seek=0;}
            if(state.clip){clock.Select(source.Clips(),(clock.Clip()+static_cast<std::size_t>(state.clip))%source.Clips().size());state.clip=0;}
        }
        if(state.rate){clock.SetRate(std::clamp(clock.Rate()*std::pow(2.,double(state.rate)),.125,8.));state.rate=0;}
        if(!clock.Advance(elapsed))return 29;
        if(!evaluate(clock.Seconds(),paused?0.:elapsed*clock.Rate())||!draw(nullptr))return 29;
        if(caption.Due(Timer::now())) {
            const auto title=(options.gpu?L"Black Engine | GPU resident | ":L"Black Engine | CPU | ")+
                (options.locomotion?L"state "+std::to_wstring(currentState)+L" -> "+std::to_wstring(targetState)+L" | root Z "+std::to_wstring(motion[0].z):
                std::to_wstring(clock.Seconds())+L" s")+L" | Space pause, N next, R restart";
            if(title!=lastCaption){SetWindowTextW(hwnd,title.c_str());lastCaption=title;}
        }
        if(!PacePreviewFrame(now))return 29;
    }
    return 0;
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        namespace fs=std::filesystem;
        // A self-contained package ships cooked assets adjacent to its executable.
        // Never consult source-tree assets when that packaged default exists.
        wchar_t module[32768]{};
        const auto moduleCount=GetModuleFileNameW(nullptr,module,32768u);
        if(!moduleCount||moduleCount>=32768u){std::cerr<<"Cannot resolve runtime executable path\n";return 1;}
        const auto packageDefault=fs::path(module).parent_path()/"assets"/"locomotion.bchar";
        fs::path file=black::app::ResolveRuntimeSkinAsset(fs::path(module).parent_path());
        fs::path capture;
        auto backend=black::rhi::Api::Vulkan;
        bool gpuSkin=false,packaged=false;NewPreviewOptions options;
        for(int i=1;i<argc;++i) {
            const std::wstring_view arg=argv[i];
            if(arg==L"--asset"&&i+1<argc) file=argv[++i];
            else if(arg==L"--verify"&&i+1<argc) capture=argv[++i];
            else if(arg==L"--d3d12")backend=black::rhi::Api::Direct3D;
            else if(arg==L"--vulkan")backend=black::rhi::Api::Vulkan;
            else if(arg==L"--gpu-skin"){options.gpu=true;gpuSkin=false;}
            else if(arg==L"--gpu-readback"){gpuSkin=true;options.gpu=false;}
            else if(arg==L"--cpu-skin"){options.gpu=false;gpuSkin=false;}
            else if(arg==L"--locomotion")options.locomotion=true;
            else if(arg==L"--pbr")options.pbr=true;
            else if(arg==L"--packaged")packaged=true;
            else if(arg==L"--editor"&&i+1<argc)options.editorProject=argv[++i];
            else if(arg==L"--verify-editor")options.verifyEditor=true;
            else if(arg==L"--verify-morph-render")options.verifyMorphRender=true;
            else if(arg==L"--verify-editor-vertex"&&i+1<argc){
                std::uint64_t n=0;if(!black::app::ParseBoundedUnsigned(argv[++i],UINT32_MAX,n))return 2;
                options.proofVertex=static_cast<std::uint32_t>(n);
            }
            else if(arg==L"--verify-editor-part"&&i+1<argc){
                std::uint64_t n=0;if(!black::app::ParseBoundedUnsigned(argv[++i],UINT32_MAX-1u,n))return 2;
                options.proofPart=static_cast<std::uint32_t>(n);
            }
            else if(arg==L"--verify-static")options.verifyStatic=true;
            else if(arg==L"--verify-transitions"){options.locomotion=true;options.verifyTransitions=true;}
            else if(arg==L"--benchmark")options.benchmark=true;
            else if(arg==L"--profile-frames"&&i+1<argc&&!options.profileFrames){if(!frame_benchmark::ParseCount(std::wstring_view(argv[++i]),options.profileFrames))return 2;}
            else if(arg==L"--clip"&&i+1<argc){
                std::uint64_t n=0;if(!black::app::ParseBoundedUnsigned(argv[++i],UINT32_MAX-1u,n))return 2;
                options.initialClip=static_cast<std::size_t>(n);
            }
            else if(arg==L"--crowd"&&i+1<argc){
                std::uint64_t n=0;if(!black::app::ParseBoundedUnsigned(argv[++i],32,n)||n==0)return 2;
                options.crowd=static_cast<unsigned>(n);
            }
            else {std::cerr<<"Usage: black_skin_preview [--asset <gltf/glb/fbx/bchar>] [--vulkan|--d3d12] [--gpu-skin|--cpu-skin|--gpu-readback] [--locomotion] [--pbr] [--packaged] [--editor <project.bedit>] [--verify-editor] [--verify-morph-render] [--verify-editor-vertex N] [--verify-editor-part N] [--verify-static] [--clip N] [--crowd 1..32] [--verify <folder>] [--verify-transitions] [--benchmark] [--profile-frames 100..2000]\n";return 2;}
        }
        if(file.empty()){std::cerr<<"No default skin asset beside the executable or in its checkout; use --asset <path>.\n";return 1;}
        // Native Horizon's exact-source offline DXBC table avoids large cold
        // shader compilations on D3D12. Preserve any explicit user setting.
        if(options.pbr&&backend==black::rhi::Api::Direct3D&&
           GetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_OFFLINE_SHADERS",nullptr,0)==0)
            SetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_OFFLINE_SHADERS",L"1");
        if(packaged){
            std::error_code ec;
            const auto assetsRoot=fs::weakly_canonical(packageDefault.parent_path(),ec);
            if(ec){std::cerr<<"Package assets directory unavailable\n";return 2;}
            const auto resolved=fs::weakly_canonical(file,ec);
            if(ec||resolved.extension()!=L".bchar"){std::cerr<<"Package accepts only cooked .bchar assets\n";return 2;}
            const auto rel=fs::relative(resolved,assetsRoot,ec);
            if(ec||rel.empty()||rel.is_absolute()||*rel.begin()==L".."){
                std::cerr<<"Package asset must be inside package assets folder\n";return 2;
            }
            file=resolved;
        }
        if(options.profileFrames&&(!options.pbr||gpuSkin||!capture.empty()||options.benchmark||options.locomotion||options.verifyTransitions||options.verifyStatic||options.verifyEditor||options.verifyMorphRender||!options.editorProject.empty()))return 2;
        if(options.verifyTransitions&&capture.empty())return 2;
        if(options.benchmark&&capture.empty())return 2;
        if(options.verifyTransitions&&options.benchmark)return 2;
        if(options.locomotion&&options.initialClip!=0)return 2;
        if(options.verifyMorphRender&&!options.verifyEditor)return 2;
        if(options.verifyEditor&&(options.editorProject.empty()||capture.empty()))return 2;
        if(options.verifyStatic&&(capture.empty()||options.locomotion||options.verifyEditor))return 2;
        if(!options.editorProject.empty()&&(options.locomotion||options.benchmark||options.crowd!=1u||options.editorProject.extension()!=L".bedit"||
           (options.gpu&&!options.pbr)||file.extension()!=L".bchar")){std::cerr<<"Editor requires a .bchar and .bedit, ordinary single-character playback\n";return 2;}
        options.assetPath=file;
        if(options.locomotion&&file.filename()==L"blender_walker.glb")
            file=file.parent_path()/L"blender_locomotion.glb";
        Rig source;
        std::string error;
        if(!source.Load(file.wstring(),error)||source.Clips().empty()) {std::cerr<<error<<"\n";return 1;}
        if(options.initialClip>=source.Clips().size()){std::cerr<<"Initial clip is out of range\n";return 2;}
        if(options.gpu||options.locomotion||options.crowd>1u||options.benchmark||options.pbr||options.verifyStatic||!options.editorProject.empty()){
            if(gpuSkin|| (options.verifyTransitions&&source.Clips().size()<3u))return 2;
            const int result=RunAnimationPreview(source,capture,backend,options,error);
            if(result)std::cerr<<error<<'\n';
            return result;
        }
        black::SkinPlaybackClockV1 clock;
        if(!clock.Select(source.Clips(),options.initialClip))return 1;
        clock.SetPlaying(true);
        black::Scene scene;MeshBinding binding;
        std::vector<black::DeformedSkinPartV1> frame;
        if(!source.SampleDeformed(clock.Clip(),0,frame,error)) {std::cerr<<error<<'\n';return 1;}
        // Fixed camera from union of clip start/mid/end so the limb remains
        // inside the viewport through the pose sequence.
        std::array<float,3> low{},high{};
        low.fill(std::numeric_limits<float>::max());
        high.fill(-std::numeric_limits<float>::max());
        auto expand=[&](const auto& parts) {
            for(const auto& part:parts)for(const auto& v:part.worldMesh.vertices)
                for(std::size_t i=0;i<3;++i) {
                    low[i]=(std::min)(low[i],v.position[i]);
                    high[i]=(std::max)(high[i],v.position[i]);
                }
        };
        expand(frame);
        for(double seconds:{clock.Duration()*.5,clock.Duration()}) {
            if(!source.SampleDeformed(clock.Clip(),seconds,frame,error)){std::cerr<<error<<'\n';return 1;}
            expand(frame);
        }
        const black::math::Vec3 center{(low[0]+high[0])*.5f,(low[1]+high[1])*.5f,(low[2]+high[2])*.5f};
        const auto extent=(std::max)({high[0]-low[0],high[1]-low[1],high[2]-low[2],.01f});
        const bool horizontal=(high[2]-low[2])>2*(high[1]-low[1]);
        const black::math::Vec3 eye=horizontal?black::math::Vec3{center.x+.12f*extent,center.y+2.4f*extent,center.z+.18f*extent}:
            black::math::Vec3{center.x+1.4f*extent,center.y+.55f*extent,center.z+2.3f*extent};
        const black::math::Vec3 up=horizontal?black::math::Vec3{0,0,-1}:black::math::Vec3{0,1,0};
        if(!source.SampleDeformed(clock.Clip(),0,frame,error)||!binding.Apply(scene,frame,error)){std::cerr<<error<<'\n';return 1;}
        State state;
        const wchar_t* name=L"BlackEngineSkinPreview";
        WNDCLASSW wc{};
        wc.lpfnWndProc=WindowProc;wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=name;
        if(!RegisterClassW(&wc)) return 1;
        RECT rect{0,0,960,640};AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
        HWND hwnd=CreateWindowExW(0,name,L"Black Engine | Skeletal preview",WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,wc.hInstance,&state);
        if(!hwnd)return 1;
        if(capture.empty()){ShowWindow(hwnd,SW_SHOW);UpdateWindow(hwnd);}
        int status=0;
        {
            black::Renderer renderer;
            renderer.SetDirect3DGeneration({12,0});
            renderer.SetVsync(capture.empty());
            RECT client{};GetClientRect(hwnd,&client);
            unsigned width=static_cast<unsigned>(client.right),height=static_cast<unsigned>(client.bottom);
            if(!renderer.Initialize(hwnd,width,height,backend)) {
                std::cerr<<renderer.LastError()<<'\n';return 3;
            }
            auto view=[&](){renderer.SetView(black::math::LookAtRH(eye,center,up));
                renderer.SetProjection(black::math::PerspectiveFovRH(.75f,float(width)/float(height),extent*.01f,extent*20.f));};
            view();
            state.resized=false;
            ComputeDevice compute;
            if(gpuSkin&&!compute.Open(backend,error)) {std::cerr<<"GPU skin device failed: "<<error<<'\n';return 11;}
            auto* gpu=compute.deformer.get();
            if(gpu)std::cout<<"Explicit GPU compute skin mode, readback/reupload: "<<compute.device->AdapterName()<<'\n';
            else std::cout<<"CPU skin mode\n";
            if(!capture.empty()) {
                fs::create_directories(capture);
                renderer.SetVerificationReadbackEnabled(true);
                std::vector<std::uint8_t> pixels;
                std::array<std::uint64_t,3> hashes{};
                // Bounded continuous pose playback, with three readback
                // checkpoints. GPU mode independently compares each checkpoint
                // against the same CPU source pose before rendering.
                constexpr unsigned ticks=30;
                double maxError=0;
                const auto begin=std::chrono::steady_clock::now();
                for(unsigned i=0;i<=ticks;++i) {
                    const double time=clock.Duration()*double(i)/ticks;
                    if(!source.SampleDeformed(clock.Clip(),time,frame,error,gpu)) {std::cerr<<error<<'\n';return 4;}
                    const bool snapshot=(i==0||i==ticks/2||i==ticks);
                    if(gpu&&snapshot) {
                        std::vector<black::DeformedSkinPartV1> cpu;
                        if(!source.SampleDeformed(clock.Clip(),time,cpu,error)||!ComparePose(cpu,frame,maxError)) {
                            std::cerr<<"Imported rig GPU parity failed: "<<maxError<<'\n';return 12;
                        }
                    }
                    if(!binding.Apply(scene,frame,error))return 4;
                    renderer.SetVerificationReadbackEnabled(snapshot);
                    if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<'\n';return 5;}
                    if(snapshot) {
                        const unsigned index=i/(ticks/2);
                        if(!renderer.Render(scene)||!renderer.LastVerificationFramePixels(pixels)||
                           !WritePpm(capture/(L"pose-"+std::to_wstring(index)+L".ppm"),width,height,pixels)) {
                            std::cerr<<renderer.LastError()<<'\n';return 5;
                        }
                        hashes[index]=HashPixels(pixels);
                        std::cout<<"t="<<time<<" frame_hash="<<hashes[index]<<" scene_revision="<<scene.MeshRevision()<<'\n';
                    }
                }
                std::cout<<"31 sampled poses rendered in "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()
                         <<" seconds (includes capture overhead)\n";
                if(gpu)std::cout<<"Imported CPU/GPU max_abs="<<maxError<<'\n';
                if(hashes[0]==hashes[1]&&hashes[1]==hashes[2]) return 6; // loop endpoints may match
                std::cout<<"Native pose render readbacks demonstrate changing geometry\n";
            } else {
                using Timer=std::chrono::steady_clock;
                auto previous=Timer::now();
                black::app::PreviewTitleCadence caption;
                std::wstring lastCaption;
                while(!state.quit) {
                    MSG msg{};
                    while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                        if(msg.message==WM_QUIT){state.quit=true;break;}
                        TranslateMessage(&msg);DispatchMessageW(&msg);
                    }
                    if(state.quit)break;
                    const auto now=Timer::now();
                    const double elapsed=(std::min)(.25,std::chrono::duration<double>(now-previous).count());
                    previous=now;
                    if(state.minimized){if(!WaitPreviewInput(100)){status=10;break;}continue;}
                    if(state.resized) {
                        GetClientRect(hwnd,&client);state.resized=false;
                        if(client.right<=0||client.bottom<=0)continue;
                        width=static_cast<unsigned>(client.right);height=static_cast<unsigned>(client.bottom);
                        if(!renderer.Resize(width,height)){status=7;break;}view();
                    }
                    auto proposed=clock;
                    proposed.SetLoop(state.loop);
                    if(state.toggle){proposed.SetPlaying(!clock.Playing());state.toggle=false;}
                    if(state.restart){proposed.Seek(0);state.restart=false;}
                    if(state.seek){proposed.Seek(std::clamp(clock.Seconds()+double(state.seek)*.1,0.,clock.Duration()));state.seek=0;}
                    if(state.clip){proposed.Select(source.Clips(),(clock.Clip()+static_cast<std::size_t>(state.clip))%source.Clips().size());state.clip=0;}
                    if(state.rate){proposed.SetRate(std::clamp(clock.Rate()*std::pow(2.,double(state.rate)),.125,8.));state.rate=0;}
                    if(!proposed.Advance(elapsed)){status=8;break;}
                    if(proposed.Seconds()!=clock.Seconds()||proposed.Clip()!=clock.Clip()) {
                        if(!source.SampleDeformed(proposed.Clip(),proposed.Seconds(),frame,error,gpu)||!binding.Apply(scene,frame,error)) {
                            std::cerr<<error<<'\n';status=9;break;
                        }
                    }
                    clock=proposed;
                    if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<'\n';status=10;break;}
                    if(caption.Due(Timer::now())) {
                        const auto title=(gpuSkin?L"Black Engine | GPU skin readback | ":L"Black Engine | CPU skin | ")+std::to_wstring(clock.Seconds())+L" s | "+
                            (clock.Playing()?L"Playing":L"Paused")+L" | Space pause, R restart, N clip, arrows seek/rate, L loop";
                        if(title!=lastCaption){SetWindowTextW(hwnd,title.c_str());lastCaption=title;}
                    }
                    if(!PacePreviewFrame(now)){status=10;break;}
                }
            }
        }
        DestroyWindow(hwnd);
        return status;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
