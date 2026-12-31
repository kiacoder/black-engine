#pragma once
#include "scene_editor_model.h"
#include "scene_editor_command_provenance.h"
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
#include "black_intelligence_editor_host.h"
#include "black_intelligence_provider.h"
#include <sstream>
#include <iomanip>
#include <limits>
#include <locale>
#endif
#include "renderer.h"
#include "scene_editor_resource.h"
#include "scene_editor_overlay_win.h"
#include "scene_editor_presentation.h"
#include "scene_editor_navigation.h"
#include "scene_editor_outline_win.h"
#include "scene_editor_outliner.h"
#include "scene_editor_document_win.h"
#include "scene_editor_recovery_win.h"
#include "scene_editor_asset_browser.h"
#include "scene_editor_transform_details.h"
#include "scene_editor_theme_win.h"
#include "scene_editor_icons_win.h"
#include "scene_editor_outliner_kind.h"
#include "scene_editor_preferences_win.h"
#include "scene_editor_object_tags_win.h"
#include "editor_uia.h"
#include "baked_sky_editor.h"
#include <windows.h>
#include <oleacc.h>
#include <oleauto.h>
#include <objbase.h>
#include <wrl/client.h>
#include <ostream>
#include <array>
#include <cwchar>
#include <filesystem>
#include <future>
#include <chrono>
#include <string>
#include <vector>

namespace black::app {
namespace ev=black::editor::viewport;
class SceneEditorWindow {
public:
    SceneEditorWindow(HINSTANCE instance,HWND owner,Scene& scene,bool& dirty,HWND dockParent=nullptr)
        :instance_(instance),owner_(owner),dockParent_(dockParent),scene_(scene),dirty_(dirty),bakedHistory_(scene){catalog_.Capture(scene_);}
    ~SceneEditorWindow(){if(SavePending()){saveJob_.wait();PollSaveJob();}if(LoadPending()){loadJob_.wait();(void)loadJob_.get();}Close();if(dockHeadingFont_)DeleteObject(dockHeadingFont_);if(dockFont_)DeleteObject(dockFont_);annotations_.Reset();if(comInitialized_)CoUninitialize();}
    SceneEditorWindow(const SceneEditorWindow&)=delete;
    SceneEditorWindow& operator=(const SceneEditorWindow&)=delete;
    HWND Handle()const{return dialog_;}
    bool DocumentLoaded()const noexcept{return documentLoaded_;}
    bool HasUnsavedEdits()const noexcept{return projectDirty_||checkpoint_.Dirty(scene_,outliner_);}
    // Capture on the UI owner thread, before a picker/dialog/callback can
    // pump messages. A later command must revalidate before any mutation.
    [[nodiscard]] EditorCommandObservationV1 ObserveCommand(EntityHandle target={})const noexcept{
        return commandOwner_.Observe(scene_,CurrentCommandRevisions(target),target);
    }
    [[nodiscard]] bool AcceptCommand(const EditorCommandObservationV1& observed,EntityHandle target={})const noexcept{
        return !DocumentBusy()&&!Dragging()&&
            commandOwner_.Inspect(observed,scene_,CurrentCommandRevisions(target),target)==EditorCommandValidityV1::Current;
    }
    bool ConfirmApplicationClose(HWND parent){
        return ConfirmApplicationCloseWith([&]{
            return MessageBoxW(parent,L"Save your scene edits before closing? Yes saves the current document (or opens Save As). No discards the edits; any existing recovery copy remains.",
                L"Unsaved Black Engine scene",MB_YESNOCANCEL|MB_ICONWARNING|MB_DEFBUTTON1);
        });
    }
    // Shared close-confirmation path; a caller-provided prompt may reenter the
    // UI owner but must not destroy this controller while its stack is active.
    template<class Prompt> bool ConfirmApplicationCloseWith(Prompt prompt){
        if(DocumentBusy()){Status(L"Project operation in progress. Wait for completion before closing.");return false;}
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
        if(intelligenceReviewActive_){Status(L"Finish the Black Intelligence review before closing.");return false;}
#endif
        EndViewportDrag(true);
        if(!HasUnsavedEdits())return true;
        const auto observed=ObserveCommand();
        const int choice=prompt();
        if(!AcceptCommand(observed)){Status(L"Editor changed during confirmation. Close again to review current edits.");return false;}
        return choice==IDNO||(choice==IDYES&&Save(false));
    }
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
    // Native host review path. The provider cannot call approval or dispatch.
    // The host selects the current entity and owns all session lifetimes.
    bool IntelligenceReviewAvailable()const noexcept{
        return dialog_&&!DocumentBusy()&&!Dragging()&&!intelligenceReviewActive_&&
            selected_&&selectedHandles_.size()==1&&IsolatedEditorEntity(scene_,outliner_,selected_->handle);
    }
    template<class Prompt> bool ReviewIntelligenceTransformWith(intelligence::SessionV1& session,
                        intelligence::ProposalTicketV1 ticket,Prompt prompt){
        using intelligence::ErrorV1;
        intelligence::CapabilitiesV1 caps;
        if(session.Capabilities(caps)!=ErrorV1::ok)return false;
        if(!IntelligenceReviewAvailable()||!outliner_.Sync(scene_)){
            (void)session.Revoke();Status(L"Select one isolated entity and stop active edits before review.");return false;
        }
        const auto target=selected_->handle;
        ReviewedEditorTransformV1 review;
        if(ObserveEditorTransform(session,scene_,outliner_,commandOwner_,CurrentCommandRevisions(target),
                                  true,ticket,review)!=ErrorV1::ok||review.proposal.target!=target){
            (void)session.Revoke();Status(L"Proposal unavailable, stale or not for this selected entity.");return false;
        }
        struct ModalGuard{bool& active;explicit ModalGuard(bool& a):active(a){active=true;}~ModalGuard(){active=false;}};
        bool confirmed=false;
        try{
            std::wostringstream message;message.imbue(std::locale::classic());
            message<<L"Black Intelligence proposes one transform for: "<<outliner_.Name(target)
                   <<L"\n\nExact world matrix (before -> after), rows:"
                   <<std::setprecision(std::numeric_limits<float>::max_digits10);
            for(int row=0;row<4;++row){
                message<<L"\n";
                for(int column=0;column<4;++column)message<<review.proposal.before.at(column,row)<<L"  ";
                message<<L" -> ";
                for(int column=0;column<4;++column)message<<review.proposal.after.at(column,row)<<L"  ";
            }
            message<<L"\n\nApply this edit? It will enter the normal Undo history. No other edit is authorized.";
            const auto text=message.str();
            {ModalGuard guard(intelligenceReviewActive_);confirmed=prompt(text)==IDYES;}
        }catch(const std::bad_alloc&){Status(L"Review budget unavailable.");(void)session.Revoke();return false;}
        if(!confirmed){(void)session.Revoke();Status(L"Black Intelligence proposal declined. No scene edit.");return false;}
        const bool idle=IntelligenceReviewAvailable()&&selected_->handle==target;
        const auto result=ApplyReviewedEditorTransform(session,scene_,outliner_,entityHistory_,commandOwner_,
                            CurrentCommandRevisions(target),idle,review);
        (void)session.Revoke(); // One native review per grant. A new review requires a new session.
        if(result!=ErrorV1::ok){Status(L"Proposal expired or could not be applied. Review a new proposal.");return false;}
        Changed();Refresh(target);UpdateEntityHistoryControls();
        Status(L"Black Intelligence transform applied; Undo and Redo are available.");return true;
    }
    bool ReviewIntelligenceTransform(intelligence::SessionV1& session,intelligence::ProposalTicketV1 ticket){
        return ReviewIntelligenceTransformWith(session,ticket,[&](const std::wstring& text){
            return MessageBoxW(dialog_,text.c_str(),L"Review Black Intelligence transform",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2);
        });
    }
    // One user-granted exchange with the process that launched this editor
    // using inherited anonymous stdio pipes. No listening socket, path,
    // serialized entity handle or provider-controlled approval is involved.
    bool ExternalIntelligenceAvailable()const noexcept{
        return !externalIntelligenceUsed_&&IntelligenceReviewAvailable();
    }
    bool ExternalIntelligenceActive()const noexcept{return externalIntelligence_.has_value();}
    bool BeginExternalIntelligence(HANDLE input,HANDLE output){
        if(!ExternalIntelligenceAvailable()||!outliner_.Sync(scene_))return false;
        DWORD outbound=0,available=0;
        if(!input||!output||input==output||GetFileType(input)!=FILE_TYPE_PIPE||
           GetFileType(output)!=FILE_TYPE_PIPE||
           !GetNamedPipeInfo(output,nullptr,&outbound,nullptr,nullptr)||outbound<2048||
           !PeekNamedPipe(input,nullptr,0,nullptr,&available,nullptr)||available!=0){
            Status(L"Start the editor through a supported local client; input must be empty.");
            return false;
        }
        const auto target=selected_->handle;
        const auto observed=ObserveCommand(target);
        math::Mat4 world;
        if(!AcceptCommand(observed,target)||!scene_.GetTransform(target,world))return false;
        try{
            std::ostringstream frame;frame.imbue(std::locale::classic());
            frame<<"{\"kind\":\"grant\",\"object\":\"selection\",\"world\":["
                 <<std::setprecision(std::numeric_limits<float>::max_digits10);
            for(std::size_t i=0;i<world.values.size();++i){
                if(!std::isfinite(world.values[i]))return false;
                if(i)frame<<',';
                frame<<world.values[i];
            }
            frame<<"]}\n";
            externalIntelligenceUsed_=true; // One grant per process/window.
            if(!WriteExternalIntelligence(output,frame.str()))return false;
            externalIntelligence_.emplace(ExternalGrant{input,output,target,observed,GetTickCount64()+120000});
            if(!SetTimer(dialog_,kExternalIntelligenceTimer,250,nullptr)){CancelExternalIntelligence();return false;}
            Status(L"Selected transform shared. Submit one local proposal, then choose Review external proposal.");
            return true;
        }catch(const std::bad_alloc&){return false;}
    }
    void CancelExternalIntelligence(bool announce=true){
        if(!externalIntelligence_)return;
        const auto grant=*externalIntelligence_;
        externalIntelligence_.reset();
        if(dialog_)KillTimer(dialog_,kExternalIntelligenceTimer);
        (void)WriteExternalIntelligence(grant.output,"{\"kind\":\"receipt\",\"status\":\"refused\"}\n");
        if(announce)Status(L"External grant cancelled. No scene edit.");
    }
    void PollExternalIntelligence(){
        if(!externalIntelligence_)return;
        const auto& grant=*externalIntelligence_;
        DWORD available=0;
        if(GetTickCount64()>=grant.deadline||!IntelligenceReviewAvailable()||
           selected_->handle!=grant.target||!AcceptCommand(grant.observed,grant.target)||
           !PeekNamedPipe(grant.input,nullptr,0,nullptr,&available,nullptr))
            CancelExternalIntelligence();
    }
    template<class Prompt> bool ReviewExternalIntelligenceWith(Prompt prompt){
        if(!externalIntelligence_)return false;
        const auto grant=*externalIntelligence_;
        auto refuse=[&]{
            if(externalIntelligence_)CancelExternalIntelligence();
            else (void)WriteExternalIntelligence(grant.output,"{\"kind\":\"receipt\",\"status\":\"refused\"}\n");
            Status(L"External proposal expired or refused. No scene edit.");
            return false;
        };
        DWORD available=0;
        if(GetTickCount64()>=grant.deadline||!IntelligenceReviewAvailable()||
           selected_->handle!=grant.target||!AcceptCommand(grant.observed,grant.target)||
           !PeekNamedPipe(grant.input,nullptr,0,nullptr,&available,nullptr))return refuse();
        constexpr std::string_view plus="BE2 PROPOSE +X\n",minus="BE2 PROPOSE -X\n";
        if(available<plus.size()){Status(L"No complete external proposal yet.");return false;}
        if(available!=plus.size())return refuse();
        std::array<char,32> frame{};DWORD received=0;
        if(!ReadFile(grant.input,frame.data(),available,&received,nullptr)||received!=available)return refuse();
        const std::string_view line(frame.data(),received);
        if(line!=plus&&line!=minus)return refuse();
        auto connected=[&]{
            DWORD extra=0;
            return GetTickCount64()<grant.deadline&&
                PeekNamedPipe(grant.input,nullptr,0,nullptr,&extra,nullptr)&&extra==0;
        };
        if(!connected())return refuse();
        externalIntelligence_.reset(); // consumed before any modal interaction
        KillTimer(dialog_,kExternalIntelligenceTimer);
        using namespace intelligence;
        SessionV1 session;std::uint64_t id=0;
        math::Mat4 world;
        if(!scene_.GetTransform(grant.target,world)||session.Open(scene_,{true,true},id)!=ErrorV1::ok)return refuse();
        ProviderEndpointV1 endpoint(session,scene_);
        world.at(3,0)+=line==plus?.1f:-.1f;
        ProposalTicketV1 ticket;
        if(endpoint.ProposeTransform({kProtocolV1,id,1},{scene_.IdentityV1(),scene_.Revision(),grant.target,world},ticket)!=ErrorV1::ok){
            (void)session.Revoke();return refuse();
        }
        const bool applied=ReviewIntelligenceTransformWith(session,ticket,[&](const std::wstring& text){
            if(!connected())return IDNO;
            const auto response=prompt(text);
            return connected()?response:IDNO;
        });
        (void)WriteExternalIntelligence(grant.output,applied
            ?"{\"kind\":\"receipt\",\"status\":\"applied\"}\n"
            :"{\"kind\":\"receipt\",\"status\":\"refused\"}\n");
        return applied;
    }
    bool ReviewExternalIntelligence(){
        return ReviewExternalIntelligenceWith([&](const std::wstring& text){
            return MessageBoxW(dialog_,text.c_str(),L"Review external Black Intelligence proposal",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2);
        });
    }
    // Explicit user-invoked offline UI demonstration, no external listener.
    bool ReviewLocalIntelligenceTransform(){
        if(!IntelligenceReviewAvailable())return false;
        using namespace intelligence;
        SessionV1 session;std::uint64_t id=0;
        if(session.Open(scene_,{true,true},id)!=ErrorV1::ok)return false;
        ProviderEndpointV1 endpoint(session,scene_);
        math::Mat4 world;
        if(!scene_.GetTransform(selected_->handle,world)){(void)session.Revoke();return false;}
        world.at(3,0)+=.1f;
        ProposalTicketV1 ticket;
        if(endpoint.ProposeTransform({kProtocolV1,id,1},{scene_.IdentityV1(),scene_.Revision(),selected_->handle,world},ticket)!=ErrorV1::ok){
            (void)session.Revoke();Status(L"Local transform proposal unavailable.");return false;
        }
        return ReviewIntelligenceTransform(session,ticket);
    }
#endif
    bool SaveDocument(const std::filesystem::path& path){
        if(DocumentBusy()||Dragging())return false;
        try {
            std::error_code ec;auto absolute=std::filesystem::absolute(path,ec);if(ec)return false;
            std::optional<document::project::Manifest> savedProject;
            auto bytes=EncodeDocumentFor(absolute,{},&savedProject);
            if(!bytes)return false;
            auto published=std::make_shared<const std::string>(std::move(*bytes));
            if(savedProject){savedProject=document::project::OpenLazy(published);if(!savedProject)return false;}
            if(!document::SaveNewFile(absolute,*published))return false;
            activeDocumentPath_.swap(absolute);activeDocumentBytes_=std::move(published);++documentCommandRevision_;
            if(savedProject)project_.swap(savedProject);projectDirty_=false;
            checkpoint_.Mark(scene_,outliner_);RecoverySuperseded();return true;
        }catch(const std::bad_alloc&){return false;}
    }
    bool SavePending()const noexcept{return saveJob_.valid();}
    bool LoadPending()const noexcept{return loadJob_.valid();}
    bool DocumentBusy()const noexcept{return SavePending()||LoadPending();}
    // Capture only UI-owned metadata and immutable mesh/texture owners. The
    // worker never observes the live scene or calls Win32 UI functions.
    bool QueueDocumentSave(const std::filesystem::path& path,bool replace,bool forceSemantic=false){
        if(DocumentBusy()||Dragging()||!dialog_){Status(L"Save unavailable while another save or drag is active.");return false;}
        if(replace&&(path!=activeDocumentPath_||!activeDocumentBytes_||activeDocumentBytes_->empty()))return false;
        if(forceSemantic&&(!project_||!document::IsProjectPath(path)))return false;
        try{
            std::error_code ec;auto absolute=std::filesystem::absolute(path,ec);if(ec)return false;
            if(!outliner_.Sync(scene_))return false;
            auto snapshot=std::make_unique<SaveSnapshot>(SaveSnapshot{scene_,outliner_,catalog_,sourcePaths_,project_,activeSceneId_,
                checkpoint_.Dirty(scene_,outliner_),forceSemantic||semanticStorage_,embeddedCatalog_,CurrentRecoveryStamp(),
                std::move(absolute),replace?activeDocumentBytes_:nullptr});
            if(!LaunchSaveJob(std::move(snapshot)))return false;
            Status(L"Saving project in background. You can keep editing.");return true;
        }catch(const std::bad_alloc&){Status(L"Save snapshot memory unavailable.");return false;}
    }
    bool QueueRecoverySnapshot(){
        if(DocumentBusy()||Dragging()||!dialog_||recoveryDirectory_.empty())return false;
        try{
            if(!outliner_.Sync(scene_))return false;
            auto snapshot=std::make_unique<SaveSnapshot>(SaveSnapshot{scene_,outliner_,catalog_,sourcePaths_,project_,activeSceneId_,
                checkpoint_.Dirty(scene_,outliner_),semanticStorage_,embeddedCatalog_,CurrentRecoveryStamp(),
                recoveryDirectory_/L"recovery.beproject",nullptr});
            snapshot->recovery.emplace(RecoveryRequest{recoveryDirectory_,recoverySlot_,
                project_?project_->name:activeDocumentPath_.stem().wstring()});
            if(!LaunchSaveJob(std::move(snapshot)))return false;
            Status(L"Saving recovery snapshot in background. You can keep editing.");return true;
        }catch(const std::bad_alloc&){Status(L"Recovery snapshot memory unavailable.");return false;}
    }
    // A successful save records the exact captured state, never newer edits.
    // The disk baseline is advanced even if the live scene has changed.
    std::optional<bool> PollSaveJob(){
        if(!SavePending()||saveJob_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return {};
        KillTimer(dialog_,kSaveTimer);
        SaveResult result;
        try{result=saveJob_.get();}catch(...){Status(L"Background save failed.");return false;}
        if(result.recovery){
            if(!result.success){Status(L"Recovery snapshot refused: disk space, quota, unsupported content or conflict. Edits retained.");return false;}
            recoverySlot_=std::move(*result.recovery);
            recoveryCadence_.Saved(result.stamp);
            Status(L"Background recovery snapshot saved separately. Original project unchanged.");
            return true;
        }
        if(!result.success){Status(L"Save refused: file changed, locked, unsupported, or unavailable. Edits retained.");return false;}
        const bool exact=CurrentRecoveryStamp()==result.stamp;
        activeDocumentPath_.swap(result.path);activeDocumentBytes_=std::move(result.bytes);++documentCommandRevision_;
        semanticStorage_=result.semantic;lastSemanticStats_=result.stats;
        if(exact){
            if(result.project)project_.swap(result.project);
            projectDirty_=false;checkpoint_.Mark(scene_,outliner_);RecoverySuperseded();
            Status(L"Background save complete. Original assets untouched.");
        }else{
            // Keep the live manifest/catalog and its revision domain intact;
            // subsequent save includes every edit since the snapshot.
            projectDirty_=true;
            Status(L"Saved captured project. Newer edits are still unsaved.");
        }
        return true;
    }
    const auto& LastSemanticEncodeStats()const noexcept{return lastSemanticStats_;}
    std::optional<std::string> EncodeDocumentFor(const std::filesystem::path& path,std::string_view previous={},std::optional<document::project::Manifest>* savedProject=nullptr){
        return EncodeSnapshot(scene_,outliner_,catalog_,sourcePaths_,project_,activeSceneId_,checkpoint_.Dirty(scene_,outliner_),
            semanticStorage_,embeddedCatalog_,path,previous,savedProject,lastSemanticStats_);
    }
    static std::optional<std::string> EncodeSnapshot(const Scene& scene,EditorOutlinerV1& tree,document::SourceCatalog& catalog,
        const std::vector<std::wstring>& labels,const std::optional<document::project::Manifest>& project,
        std::uint32_t activeId,bool sceneDirty,bool semanticStorage,bool embeddedCatalog,
        const std::filesystem::path& path,std::string_view previous,
        std::optional<document::project::Manifest>* savedProject,std::optional<document::project::IncrementalStats>& statsOut){
        statsOut.reset();
        if(document::IsProjectPath(path)){
            if(project){
                if(semanticStorage&&project->backing&&project->backing->directory.semanticStorage){
                    // Use the active scene's exact logical bytes only if it
                    // changed; no V5 intermediate compression/decompression.
                    std::optional<std::string> raw;
                    document::project::LogicalOverride change;
                    if(sceneDirty){
                        raw=document::portable::EncodeLogicalV5(scene,tree,catalog,labels);
                        if(!raw)return {};
                        change={activeId,*raw};
                    }
                    document::project::IncrementalStats stats;
                    auto encoded=document::project::EncodeSemanticIncremental(*project,raw?&change:nullptr,&stats);
                    if(encoded){
                        statsOut=stats;if(savedProject)savedProject->emplace();return encoded;
                    }
                    // Release the potentially large logical staging buffer
                    // before falling back to the full budget-checked writer.
                    raw.reset();
                }
                auto next=SnapshotProjectFor(scene,tree,catalog,labels,project,activeId,sceneDirty);if(!next||!document::project::MaterializeAll(*next))return {};
                auto encoded=semanticStorage?document::project::EncodeSemantic(*next):document::project::Encode(*next);
                if(encoded&&savedProject)savedProject->swap(next);
                return encoded;
            }
            return document::portable::EncodeProject(scene,tree,catalog,labels,
                document::portable::ProjectFormatVersion::CurrentV5,previous);
        }
        if(embeddedCatalog)return {}; // a reference-only file cannot carry imported dependencies
        const auto doc=document::Capture(scene,tree,catalog);return doc?document::Encode(*doc):std::nullopt;
    }
    bool SaveCurrentDocument(){
        if(DocumentBusy()||Dragging()||activeDocumentPath_.empty()||!activeDocumentBytes_||activeDocumentBytes_->empty())return false;
        try{
            std::optional<document::project::Manifest> savedProject;
            auto bytes=EncodeDocumentFor(activeDocumentPath_,*activeDocumentBytes_,&savedProject);
            if(!bytes)return false;
            auto published=std::make_shared<const std::string>(std::move(*bytes));
            if(savedProject){savedProject=document::project::OpenLazy(published);if(!savedProject)return false;}
            if(!document::SaveExistingFile(activeDocumentPath_,*activeDocumentBytes_,*published))return false;
            activeDocumentBytes_=std::move(published);++documentCommandRevision_;if(savedProject)project_.swap(savedProject);projectDirty_=false;checkpoint_.Mark(scene_,outliner_);RecoverySuperseded();return true;
        }catch(const std::bad_alloc&){return false;}
    }
    // Load into an isolated CPU Scene; the UI still owns the current scene and
    // renderer. A changed revision or an active drag prevents stale publication.
    bool QueueDocumentLoad(const std::filesystem::path& path,bool recovered=false){
        if(DocumentBusy()||Dragging()||!dialog_)return false;
        try{
            std::error_code ec;auto absolute=std::filesystem::absolute(path,ec);if(ec)return false;
            const bool portable=document::IsProjectPath(absolute);
            if(!portable&&(project_||recovered))return false;
            auto staged=std::make_unique<LoadResult>();
            staged->path=std::move(absolute);staged->stamp=CurrentRecoveryStamp();
            staged->recovered=recovered;staged->dirty=recovered;
            if(!portable){
                staged->scene=scene_;staged->catalog=catalog_;staged->labels=sourcePaths_;
                staged->activeId=activeSceneId_;staged->embedded=embeddedCatalog_;staged->semantic=semanticStorage_;
            }
            const auto directory=recoveryDirectory_;
            if(!SetTimer(dialog_,kLoadTimer,100,nullptr))return false;
            try{
                loadJob_=std::async(std::launch::async,[q=std::move(staged),directory,portable]() mutable -> std::unique_ptr<LoadResult>{
                    try{
                        auto bytes=q->recovered?document::recovery::ReadManaged(directory,q->path):document::ReadFileBytes(q->path);
                        if(!bytes)return {};
                        q->bytes=std::make_shared<const std::string>(std::move(*bytes));
                        if(portable){
                            std::vector<document::portable::AssetRecord> records;
                            q->labels.reserve(document::kMaxVariants);
                            const std::string_view payload=*q->bytes;
                            q->semantic=payload.starts_with(document::project::kMagicV8);q->embedded=true;
                            if(document::project::IsProject(payload)){
                                q->project=document::project::OpenLazy(q->bytes);if(!q->project)return {};
                                q->activeId=q->project->startup;
                                if(!document::project::DecodeScene(*q->project,q->activeId,q->scene,q->tree,q->catalog,&records))return {};
                            }else if(!document::portable::DecodeProject(payload,q->scene,q->tree,q->catalog,&records))return {};
                            for(auto& record:records)q->labels.push_back(std::move(record.label));
                        }else{
                            const auto doc=document::Decode(*q->bytes,q->catalog);
                            if(!doc||!document::Load(q->scene,q->tree,q->catalog,*doc))return {};
                        }
                        return std::move(q);
                    }catch(...){return {};}
                });
            }catch(...){KillTimer(dialog_,kLoadTimer);return false;}
            Status(L"Opening project in background. Current scene remains visible.");return true;
        }catch(const std::bad_alloc&){Status(L"Open snapshot memory unavailable.");return false;}
    }
    bool QueueSceneSwitch(std::uint32_t id){
        if(DocumentBusy()||Dragging()||!dialog_||!project_||!project_->Find(id)||id==activeSceneId_)return false;
        try{
            if(!outliner_.Sync(scene_))return false;
            auto staged=std::make_unique<LoadResult>();
            staged->scene=scene_;staged->tree=outliner_;staged->catalog=catalog_;staged->labels=sourcePaths_;
            staged->project=project_;staged->activeId=id;staged->stamp=CurrentRecoveryStamp();
            staged->switching=true;staged->dirty=HasUnsavedEdits();staged->embedded=true;staged->semantic=semanticStorage_;
            const bool sceneDirty=checkpoint_.Dirty(scene_,outliner_);const auto departing=activeSceneId_;
            if(!SetTimer(dialog_,kLoadTimer,100,nullptr))return false;
            try{
                loadJob_=std::async(std::launch::async,[q=std::move(staged),sceneDirty,departing]() mutable -> std::unique_ptr<LoadResult>{
                    try{
                        q->tree.AdoptValidatedMove(q->scene);
                        auto next=SnapshotProjectFor(q->scene,q->tree,q->catalog,q->labels,q->project,departing,sceneDirty);
                        if(!next||!document::project::WorkingBudget(*next))return {};
                        std::vector<document::portable::AssetRecord> records;
                        std::vector<std::wstring> labels;labels.reserve(document::kMaxVariants);
                        if(!document::project::DecodeScene(*next,q->activeId,q->scene,q->tree,q->catalog,&records))return {};
                        for(auto& r:records)labels.push_back(std::move(r.label));
                        q->labels.swap(labels);q->project.swap(next);return std::move(q);
                    }catch(...){return {};}
                });
            }catch(...){KillTimer(dialog_,kLoadTimer);return false;}
            Status(L"Preparing level in background. Current scene remains visible.");return true;
        }catch(const std::bad_alloc&){Status(L"Level snapshot memory unavailable.");return false;}
    }
    std::optional<bool> PollLoadJob(){
        if(!LoadPending()||loadJob_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return {};
        KillTimer(dialog_,kLoadTimer);
        std::unique_ptr<LoadResult> result;
        try{result=loadJob_.get();}catch(...){}
        if(!result){Status(L"Open refused: incompatible, damaged or unavailable project. Current scene preserved.");return false;}
        if(Dragging()||CurrentRecoveryStamp()!=result->stamp){
            Status(L"Background load discarded because the current scene changed. Retry when ready.");return false;
        }
        // Only this UI-thread commit changes the scene identity. All expensive
        // validation, parsing, departing-level encoding and decode ran off-thread.
        scene_=std::move(result->scene);result->tree.AdoptValidatedMove(scene_);outliner_=std::move(result->tree);
        catalog_=std::move(result->catalog);sourcePaths_.swap(result->labels);project_.swap(result->project);
        activeSceneId_=result->activeId;semanticStorage_=result->semantic;embeddedCatalog_=result->embedded;
        if(!result->switching){
            recoverySlot_.Forget();recoveryCadence_.Reset(GetTickCount64());
            if(result->recovered){activeDocumentPath_.clear();activeDocumentBytes_.reset();}
            else{activeDocumentPath_.swap(result->path);activeDocumentBytes_=std::move(result->bytes);}
        }
        projectDirty_=result->dirty;ResetAfterSceneSwitch();
        Status(result->switching?L"Level loaded. Previous edits retained in project.":result->recovered?
            L"Recovery opened as unsaved. Save As to keep it.":L"Project opened in editor preview.");
        return true;
    }
    bool LoadDocument(const std::filesystem::path& path,bool recovered=false){
        if(DocumentBusy()||Dragging())return false;
        try {
            std::error_code ec;auto absolute=std::filesystem::absolute(path,ec);if(ec)return false;
            auto bytes=recovered?document::recovery::ReadManaged(recoveryDirectory_,absolute):document::ReadFileBytes(absolute);if(!bytes)return false;
            auto snapshot=std::make_shared<const std::string>(std::move(*bytes));
            if(document::IsProjectPath(absolute)){
                // Stage labels before publication so a failed decode never edits the live inventory.
                std::vector<document::portable::AssetRecord> records;
                std::vector<std::wstring> labels;labels.reserve(document::kMaxVariants);
                std::optional<document::project::Manifest> nextProject;std::string_view payload=*snapshot;
                std::uint32_t active=0;const bool semantic=payload.starts_with(document::project::kMagicV8);
                if(document::project::IsProject(payload)){
                    nextProject=document::project::OpenLazy(snapshot);if(!nextProject)return false;
                    active=nextProject->startup;
                    if(!document::project::DecodeScene(*nextProject,active,scene_,outliner_,catalog_,&records))return false;
                }else if(!document::portable::DecodeProject(payload,scene_,outliner_,catalog_,&records))return false;
                for(auto& record:records)labels.push_back(std::move(record.label));
                sourcePaths_.swap(labels); // Display-only basenames, never authoritative paths.
                project_.swap(nextProject);activeSceneId_=active;embeddedCatalog_=true;semanticStorage_=semantic;
            }else{
                if(project_)return false; // reference-only scenes cannot replace a managed project catalog
                const auto doc=document::Decode(*snapshot,catalog_);if(!doc||!document::Load(scene_,outliner_,catalog_,*doc))return false;
            }
            recoverySlot_.Forget();recoveryCadence_.Reset(GetTickCount64());
            if(recovered){activeDocumentPath_.clear();activeDocumentBytes_.reset();}
            else{activeDocumentPath_.swap(absolute);activeDocumentBytes_=std::move(snapshot);}
            projectDirty_=recovered;ResetAfterSceneSwitch();return true;
        }catch(const std::bad_alloc&){return false;}
    }

    const std::filesystem::path& RecoveryDirectory()const noexcept{return recoveryDirectory_;}
    const std::filesystem::path& RecoveryPath()const noexcept{return recoverySlot_.Path();}
    void ConfigureRecoveryDirectory(std::filesystem::path folder){if(DocumentBusy())return;recoverySlot_.Forget();recoveryDirectory_=std::move(folder);recoveryCadence_.Reset(GetTickCount64());}
    bool RecoverDocument(const std::filesystem::path& path){return LoadDocument(path,true);}
    bool SaveRecoverySnapshot(){
        if(DocumentBusy()||Dragging()||recoveryDirectory_.empty())return false;
        try{
            const auto stamp=CurrentRecoveryStamp();
            auto bytes=EncodeDocumentFor(recoveryDirectory_/L"recovery.beproject",recoverySlot_.Previous());
            const auto title=project_?project_->name:activeDocumentPath_.stem().wstring();
            if(!bytes||!recoverySlot_.Save(recoveryDirectory_,std::move(*bytes),title)){
                Status(L"Recovery snapshot not saved: project size, disk space, quota or file conflict.");return false;
            }
            recoveryCadence_.Saved(stamp);Status(L"Recovery snapshot saved separately. Original project unchanged.");return true;
        }catch(const std::bad_alloc&){Status(L"Recovery memory budget unavailable.");return false;}
    }
    void MaybeAutosave(std::uint64_t now,std::uint64_t idle,bool busy){
        if(!preferences_.autosave||recoveryDirectory_.empty()||!recoveryCadence_.Due(now,idle,HasUnsavedEdits(),busy||Dragging()||DocumentBusy(),CurrentRecoveryStamp()))return;
        recoveryCadence_.Attempt(now);(void)QueueRecoverySnapshot();
    }
    bool SaveSemanticProject(const std::filesystem::path& path){
        if(DocumentBusy()||!project_||!document::IsProjectPath(path)||Dragging())return false;
        const bool previous=semanticStorage_;semanticStorage_=true;
        if(!SaveDocument(path)){semanticStorage_=previous;return false;}
        return true;
    }
    bool SaveSemanticProjectAs(){
        if(DocumentBusy()||Dragging())return false;
        if(!project_){Status(L"Enable a multi-scene project in Tools > Manage Project Scenes first.");return false;}
        const auto observed=ObserveCommand();
        const auto path=document::ChooseFile(dialog_,true,true);if(!path)return false;
        if(!AcceptCommand(observed)){Status(L"Editor changed during file selection. Retry Save As.");return false;}
        return QueueDocumentSave(*path,false,true);
    }
    const document::project::Manifest* ProjectManifest()const noexcept{return project_?&*project_:nullptr;}
    std::uint32_t ActiveSceneId()const noexcept{return activeSceneId_;}
    std::optional<document::project::Manifest> AssetProjectSnapshot(){
        if(Dragging())return {};
        try{
            if(project_)return SnapshotProject();
            auto encoded=document::portable::EncodeProject(scene_,outliner_,catalog_,sourcePaths_);if(!encoded)return {};
            document::project::Manifest m{L"Current scene",1,{}};
            if(!document::project::Add(m,L"Current scene",std::make_shared<const std::string>(std::move(*encoded))))return {};
            return m;
        }catch(const std::bad_alloc&){return {};}
    }
    bool EnableProjectManifest(){
        if(DocumentBusy()||Dragging())return false;if(project_)return true;
        try{
            auto encoded=document::portable::EncodeProject(scene_,outliner_,catalog_,sourcePaths_);
            if(!encoded)return false;
            document::project::Manifest m;
            m.name=document::portable::SafeAssetLabel(activeDocumentPath_.stem().wstring());
            if(!document::project::ValidName(m.name))m.name=L"Black Engine Project";
            if(!document::project::Add(m,L"Main Scene",std::make_shared<const std::string>(std::move(*encoded)))||!document::project::Encode(m))return false;
            project_=std::move(m);activeSceneId_=1;embeddedCatalog_=true;projectDirty_=true;++projectRevision_;return true;
        }catch(const std::bad_alloc&){return false;}
    }
    bool SetProjectName(std::wstring_view name){
        if(DocumentBusy()||Dragging()||!project_||!document::project::ValidName(name))return false;
        try{if(project_->name!=name){project_->name.assign(name);projectDirty_=true;++projectRevision_;}return true;}catch(const std::bad_alloc&){return false;}
    }
    bool RenameProjectScene(std::uint32_t id,std::wstring_view name){
        if(DocumentBusy()||Dragging()||!project_)return false;
        if(!document::project::Rename(*project_,id,name))return false;projectDirty_=true;++projectRevision_;return true;
    }
    bool SetStartupScene(std::uint32_t id){
        if(DocumentBusy()||Dragging()||!project_||!project_->Find(id))return false;
        if(project_->startup!=id){project_->startup=id;projectDirty_=true;++projectRevision_;}return true;
    }
    bool AddProjectScene(std::wstring_view name){
        if(DocumentBusy()||Dragging()||!project_||!document::project::ValidName(name))return false;
        try{
            auto next=SnapshotProject();if(!next)return false;
            Scene empty;EditorOutlinerV1 tree;document::SourceCatalog catalog;
            if(!catalog.Capture(empty)||!tree.Sync(empty))return false;
            auto encoded=document::portable::EncodeProject(empty,tree,catalog);if(!encoded)return false;
            if(!document::project::Add(*next,name,std::make_shared<const std::string>(std::move(*encoded)))||!document::project::WorkingBudget(*next))return false;
            project_.swap(next);projectDirty_=true;++projectRevision_;return true;
        }catch(const std::bad_alloc&){return false;}
    }
    bool SwitchProjectScene(std::uint32_t id){
        if(DocumentBusy()||Dragging()||!project_||!project_->Find(id))return false;
        if(id==activeSceneId_)return true;
        try{
            auto next=SnapshotProject();if(!next||!document::project::WorkingBudget(*next))return false;
            const bool dirty=HasUnsavedEdits();
            std::vector<document::portable::AssetRecord> records;std::vector<std::wstring> labels;labels.reserve(document::kMaxVariants);
            if(!document::project::DecodeScene(*next,id,scene_,outliner_,catalog_,&records))return false;
            for(auto& r:records)labels.push_back(std::move(r.label));
            sourcePaths_.swap(labels);project_.swap(next);activeSceneId_=id;projectDirty_=dirty;embeddedCatalog_=true;
            ResetAfterSceneSwitch();return true;
        }catch(const std::bad_alloc&){return false;}
    }

    bool ImportObservedPortableAsset(EditorCommandObservationV1& observed,
        const document::MeshOwner& mesh,std::wstring_view label,const math::Mat4& world){
        if(!AcceptCommand(observed)){Status(L"Editor changed since the asset browser opened. Reopen it before importing.");return false;}
        if(!ImportPortableAsset(mesh,label,world))return false;
        // A successful repeatable import may advance its own observation,
        // never across an editor/scene replacement.
        observed=commandOwner_.SameOwnerAndScene(observed,scene_)?ObserveCommand():EditorCommandObservationV1{};
        return true;
    }
    bool ImportPortableAsset(const document::MeshOwner& mesh,std::wstring_view label,const math::Mat4& world){
        if(Dragging())return false;
        EntityHandle imported{};
        const auto result=document::portable::ImportMesh(scene_,outliner_,catalog_,sourcePaths_,entityHistory_,mesh,label,world,imported);
        if(result!=EditorResult::Applied)return false;
        embeddedCatalog_=true;documentLoaded_=true;dirty_=true;
        try{Changed();if(dialog_)SelectCreated();UpdateEntityHistoryControls();Status(L"Asset imported. Ctrl+Z removes its instance; save as .beproject to keep the embedded dependency.");}
        catch(const std::bad_alloc&){Status(L"Asset imported; outliner refresh pending.");}
        return true;
    }

    bool SeedAssetNames(std::span<const std::pair<EntityHandle,std::string>> names) {
        if(DocumentBusy())return false;
        if(!asset_browser::SeedMetadata(scene_,outliner_,names))return false;
        try{sourcePaths_.resize(catalog_.Size());}catch(const std::bad_alloc&){return false;}
        for(const auto& [handle,path]:names){
            const auto localPath=std::filesystem::path(path);
            if(auto id=catalog_.Resolve(scene_.GetMesh(handle));id&&*id<sourcePaths_.size()&&sourcePaths_[*id].empty())
                sourcePaths_[*id]=localPath.wstring();
        }
        return true;
    }
    bool Open(bool visible=true) {
        if(!dialog_&&!annotations_) {
            if(!comInitialized_) {
                const HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
                comInitialized_=SUCCEEDED(hr);
            }
            CoCreateInstance(__uuidof(CAccPropServices),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(annotations_.GetAddressOf()));
        }
        if(!dialog_)dialog_=CreateDialogParamW(instance_,MAKEINTRESOURCEW(dockParent_?IDD_SCENE_EDITOR_DOCKED:IDD_SCENE_EDITOR),dockParent_?dockParent_:owner_,
            DialogProc,reinterpret_cast<LPARAM>(this));
        if(!dialog_)return false;
        if(!checkpoint_.Ready())checkpoint_.Mark(scene_,outliner_);
        if(!recoveryDirectory_.empty()&&!recoveryTimer_){recoveryTimer_=SetTimer(dialog_,kRecoveryTimer,15000,nullptr)!=0;}
        if(visible){ShowWindow(dialog_,SW_SHOW);if(!dockParent_)SetForegroundWindow(dialog_);}
        return true;
    }
    bool Docked()const noexcept{return dockParent_!=nullptr;}
    double GizmoRadius()const noexcept {const UINT dpi=owner_?GetDpiForWindow(owner_):96;return (std::clamp)(double(preferences_.gizmoSize)*double(dpi?dpi:96)/96.0,32.0,200.0);}
    const editor_preferences::Settings& Preferences()const noexcept{return preferences_;}
    bool ApplyPreferences(const editor_preferences::Settings& settings){
        if(Dragging()||!editor_preferences::Valid(settings))return false;
        const bool tagsChanged=preferences_.objectTags!=settings.objectTags;
        preferences_=settings;if(!settings.objectTags){tagVisibility_.Clear();sortTags_=false;}
        if(tagsChanged){if(dialog_&&dockParent_){ShowWindow(GetDlgItem(dialog_,IDC_EDITOR_TAGS),settings.objectTags?SW_SHOWNA:SW_HIDE);Refresh();}DisplayPolicyChanged();}
        centerPivot_=settings.centerPivot;selectionHighlight_=settings.outline;
        outlineXray_=settings.xray;gridEnabled_=settings.grid;orientationEnabled_=settings.orientation;
        snapPreset_={settings.moveSnap,settings.angleSnap,settings.scaleSnap};
        gizmoSnap_=settings.snapEnabled?snapPreset_:ev::GizmoSnap{};
        if(gridEnabled_){if(auto bounds=SelectionBounds()){
            gridAnchor_=ev::detail::Mul(ev::detail::Add(bounds->lo,bounds->hi),.5);gridAnchor_.y=bounds->lo.y;
        }else gridAnchor_={0,0,0};}
        if(dialog_)WriteViewportSnap();
        gridCacheValid_=orientationCacheValid_=outlineCacheValid_=false;gizmoOverlayKey_.reset();
        if(!gridEnabled_)gridOverlay_.Hide();if(!orientationEnabled_)orientationOverlay_.Hide();
        if(!selectionHighlight_)outlineOverlay_.Hide();
        Changed();RefreshDepthIfNeeded();return true;
    }
    void InitializePreferences(std::filesystem::path path){
        preferencesPath_=std::move(path);
        if(!preferencesPath_.empty())ConfigureRecoveryDirectory(preferencesPath_.parent_path()/L"Recovery");
        auto loaded=editor_preferences::Load(preferencesPath_);
        (void)ApplyPreferences(loaded.value_or(editor_preferences::Settings{}));
    }
    bool ShowPreferences(float currentFlySpeed){
        if(Dragging()||!dialog_)return false;
        (void)ReadViewportSnap(); // preferences can repair an invalid inline field
        auto draft=preferences_;draft.flySpeed=currentFlySpeed;draft.centerPivot=centerPivot_;
        draft.outline=selectionHighlight_;draft.xray=outlineXray_;draft.grid=gridEnabled_;draft.orientation=orientationEnabled_;
        draft.snapEnabled=gizmoSnap_.translation>0||gizmoSnap_.rotationDegrees>0||gizmoSnap_.scale>0;
        draft.moveSnap=float(snapPreset_.translation);draft.angleSnap=float(snapPreset_.rotationDegrees);draft.scaleSnap=float(snapPreset_.scale);
        if(!editor_preferences::Show(instance_,dockParent_?dockParent_:owner_,draft)||!ApplyPreferences(draft))return false;
        bool saved=false;try{saved=editor_preferences::Save(preferencesPath_,draft);}catch(const std::bad_alloc&){}
        Status(saved?L"Editor preferences saved. Shift + gizmo drag enables fine control.":L"Preferences applied for this session; settings file could not be saved.");
        return true;
    }
    bool ObjectTagsEnabled()const noexcept{return preferences_.objectTags;}
    std::optional<EntityHandle> PrimarySelectionHandle()const noexcept{
        return selected_?std::optional{selected_->handle}:std::nullopt;
    }
    bool SetObjectTags(EntityHandle handle,const object_tags::Metadata& data){
        if(!preferences_.objectTags||Dragging()||!outliner_.Sync(scene_)||!scene_.IsAlive(handle))return false;
        if(outliner_.Tags(handle)==data)return true;
        if(!outliner_.SetTags(scene_,handle,data))return false;
        if(AnyHiddenTags())DisplayPolicyChanged();
        if(dialog_)Refresh(handle);
        Changed();return true;
    }
    bool VisibleInViewport(EntityHandle handle)const noexcept{return tagVisibility_.Visible(outliner_.Tags(handle),preferences_.objectTags);}
    std::optional<std::vector<std::wstring>> TagNames()const{return outliner_.TagsInUse(scene_);}
    bool TagHidden(std::wstring_view tag)const{return tagVisibility_.IsHidden(tag);}
    bool AnyHiddenTags()const noexcept{return !tagVisibility_.HiddenTags().empty();}
    bool ToggleTagGroup(Renderer& renderer,std::optional<std::wstring_view> tag){
        if(!preferences_.objectTags||Dragging())return false;
        try{
            auto next=tagVisibility_;
            if(tag){if(!next.SetHidden(*tag,!next.IsHidden(*tag)))return false;}else next.Clear();
            if(!outliner_.Sync(scene_))return false;
            auto hidden=outliner_.HiddenHandles(scene_,next,true);
            if(!hidden||!renderer.SetEditorHiddenEntitiesV1(scene_,*hidden)){
                Status(L"Visibility is unavailable for this rendering profile; scene unchanged.");return false;}
            tagVisibility_=std::move(next);visibilityApplied_=!hidden->empty();
            visibilityIdentity_=scene_.IdentityV1();visibilitySceneRevision_=scene_.Revision();visibilityMetadataRevision_=outliner_.MetadataRevision();
            DisplayPolicyChanged();Refresh();Changed();
            Status(L"Tagged groups updated for this viewport only; scene objects are unchanged.");return true;
        }catch(const std::bad_alloc&){Status(L"Tag visibility budget unavailable.");return false;}
    }
    // Reconcile edits, duplicate/delete/undo and document replacement before a new frame.
    bool SyncViewportVisibility(Renderer& renderer){
        if(!AnyHiddenTags()&&!visibilityApplied_)return true;
        if(preferences_.objectTags&&visibilityIdentity_==scene_.IdentityV1()&&visibilitySceneRevision_==scene_.Revision()&&visibilityMetadataRevision_==outliner_.MetadataRevision())return true;
        try{
            if(outliner_.Sync(scene_)){
                auto hidden=outliner_.HiddenHandles(scene_,tagVisibility_,preferences_.objectTags);
                if(hidden&&renderer.SetEditorHiddenEntitiesV1(scene_,*hidden)){
                    visibilityApplied_=!hidden->empty();visibilityIdentity_=scene_.IdentityV1();visibilitySceneRevision_=scene_.Revision();visibilityMetadataRevision_=outliner_.MetadataRevision();return true;
                }
            }
        }catch(const std::bad_alloc&){}
        // Fail closed to full visibility; never let a stale filter hide unrelated objects.
        if(!renderer.SetEditorHiddenEntitiesV1(scene_,{}))return false;
        tagVisibility_.Clear();visibilityApplied_=false;DisplayPolicyChanged();Refresh();Status(L"Tag group visibility reset because the active scene/profile changed.");return true;
    }
    bool GameView()const noexcept{return gameView_;}
    bool GridEnabled()const noexcept{return gridEnabled_;}
    bool OutlineEnabled()const noexcept{return selectionHighlight_;}
    bool OutlineXray()const noexcept{return outlineXray_;}
    bool CenterPivot()const noexcept{return centerPivot_;}
    ev::GizmoSpace CoordinateSpace()const noexcept{return gizmoSpace_;}
    void SetCenterPivot(bool center){if(!Dragging()){centerPivot_=center;Changed();}}
    std::optional<ev::Point3> EntityPivot(EntityHandle handle)const {
        auto state=ReadEntity(scene_,handle);if(!state)return {};
        if(!centerPivot_)return ev::GizmoPivot(state->world);
        try{
            auto group=outliner_.TransformGroup(scene_,std::span{&handle,1});if(!group)return {};
            ev::PickStats stats{};std::optional<ev::detail::Bounds> total;
            for(auto member:*group){
                auto item=ReadEntity(scene_,member);if(!item)return {};
                auto local=viewportPickCache_.Get(item->mesh,ev::PickBudget{},stats);if(!local)return {};
                auto world=ev::detail::WorldBounds(*local,item->world);if(!world)return {};
                if(!total)total=*world;else{ev::detail::Include(*total,world->lo);ev::detail::Include(*total,world->hi);}
            }
            if(total){const auto center=ev::detail::Mul(ev::detail::Add(total->lo,total->hi),.5);if(ev::detail::Finite(center))return center;}
        }catch(const std::bad_alloc&){}
        return {};
    }
    using AssetRow=asset_browser::Row;
    asset_browser::Inventory SceneAssets()const{return asset_browser::BuildInventory(scene_,catalog_,sourcePaths_);}
    ev::selection_outline::Mask AssetThumbnail(const AssetRow& row){
        return asset_browser::Thumbnail(row,viewportPickCache_);
    }
    bool SelectAssetEntity(EntityHandle entity){
        if(!dialog_||Dragging()||!scene_.IsAlive(entity)||!outliner_.Sync(scene_))return false;
        entity=asset_browser::PickObject(outliner_,entity);
        outliner_.ExpandAncestors(scene_,entity);
        selectedHandles_={entity};filter_.clear();refreshing_=true;SetDlgItemTextW(dialog_,IDC_EDITOR_SEARCH,L"");refreshing_=false;
        Refresh(entity);Changed();return selected_&&selected_->handle==entity;
    }
    const std::vector<std::wstring>& SessionEvents()const noexcept{return sessionEvents_;}
    std::uint64_t SessionEventSerial()const noexcept{return eventSerial_;}
    int DockWidth()const noexcept{
        const UINT dpi=dockParent_?GetDpiForWindow(dockParent_):dockDpi_;
        return MulDiv(dockWidth_,dpi?dpi:96,dockBaseDpi_)+MulDiv(18,dpi?dpi:96,96);
    }
    bool ToolActive(int id)const noexcept{
        return (id==IDC_EDITOR_MODE_SELECT&&gizmoMode_==ev::GizmoMode::Select)||
            (id==IDC_EDITOR_MODE_TRANSLATE&&gizmoMode_==ev::GizmoMode::Translate)||
            (id==IDC_EDITOR_MODE_ROTATE&&gizmoMode_==ev::GizmoMode::Rotate)||
            (id==IDC_EDITOR_MODE_SCALE&&gizmoMode_==ev::GizmoMode::Scale);
    }
    void LayoutDock(int x,int y,int width,int height) {
        if(!dockParent_||!dialog_)return;
        SetDockDpi(dockParent_?GetDpiForWindow(dockParent_):GetDpiForWindow(dialog_));
        MoveWindow(dialog_,x,y,width,height,TRUE);ReflowDock();
    }
    void SetDockDpi(UINT dpi){
        if(!dockParent_||!dialog_||!dpi||dpi==dockDpi_)return;
        const auto oldDpi=dockDpi_?dockDpi_:dockBaseDpi_;
        dockScroll_=MulDiv(dockScroll_,dpi,oldDpi);
        dockDpi_=dpi;
        RefreshDockFonts();
        ReflowDock();
    }
    void Close(){if(DocumentBusy()){Status(L"Project operation in progress. Wait before closing.");return;}EndViewportDrag(true);HideViewportOverlay();if(dialog_){ClearAnnotations();DestroyWindow(dialog_);}}
    bool HandleMessage(MSG& message) {
        if(!dialog_||(message.hwnd!=dialog_&&!IsChild(dialog_,message.hwnd)))return false;
        if(message.message==WM_KEYDOWN) {
            wchar_t className[32]{};
            const HWND focus=GetFocus();
            const bool editingText=focus&&GetClassNameW(focus,className,32)>0&&
                                   lstrcmpiW(className,L"Edit")==0;
            const bool control=(GetKeyState(VK_CONTROL)&0x8000)!=0;
            if(!editingText&&control&&message.wParam=='Z'){HistoryStep((GetKeyState(VK_SHIFT)&0x8000)==0);return true;}
            if(!editingText&&control&&message.wParam=='Y'){HistoryStep(false);return true;}
            if(!editingText&&control&&message.wParam=='D'){Duplicate();return true;}
            if(!editingText&&control&&message.wParam=='S'){if(GetKeyState(VK_SHIFT)&0x8000)SaveAs();else Save();return true;}
            if(!editingText&&control&&message.wParam=='O'){OpenDocument();return true;}
            if(!editingText&&!control&&message.wParam==VK_DELETE){DeleteSelected();return true;}
        }
        return IsDialogMessageW(dialog_,&message);
    }

    bool ViewportActive()const noexcept{return dialog_&&owner_&&(dockParent_?IsWindowVisible(dockParent_):IsWindowVisible(dialog_));}
    bool Dragging()const noexcept{return viewportDrag_.Active();}
    bool RotationDragging()const noexcept{return viewportDrag_.RotationActive();}
    bool RelativeRotationDragging()const noexcept{return viewportDrag_.RelativeActive();}
    bool EnableRelativeRotation()noexcept{return viewportDrag_.EnableRelativeRotation();}
    void ViewportRelativeMotion(ev::Pixel delta){
        if(!RelativeRotationDragging())return;
        const auto result=viewportDrag_.PreviewRelative(scene_,delta);
        if(result==EditorResult::Applied)Changed();
        else if(result==EditorResult::Stale){Changed();Refresh();Status(L"Drag stopped: external changes preserved; owned previews restored.");}
    }
    bool HistoryAvailable(bool undo)const noexcept{return !Dragging()&&(undo?entityHistory_.CanUndo():entityHistory_.CanRedo());}
    void HideViewportOverlay(){viewportOverlay_.Hide();outlineOverlay_.Hide();orientationOverlay_.Hide();gridOverlay_.Hide();}
    void EnablePresentationSync(bool enabled=true)noexcept{
        if(presentationRequired_!=enabled){
            presentationRequired_=enabled;++interactionRevision_;
            // Renderer clears its override set on exit. Never trust the old
            // synchronization cursor if this editor later resumes with the
            // exact same Scene and tag membership.
            visibilityIdentity_=visibilitySceneRevision_=visibilityMetadataRevision_=0;
        }
        InvalidatePresentedFrame();
    }
    void InvalidatePresentedFrame()noexcept{
        presented_.Invalidate();presentedDepth_={};HideViewportOverlay();
        // Cache keys previously omitted transient visibility. In particular
        // X-ray has depthSerial=0, so hidden tagged descendants could reappear
        // from a stale cached contour despite the renderer hiding them.
        outlineCacheValid_=gridCacheValid_=orientationCacheValid_=false;
        gizmoOverlayKey_.reset();gizmoOverlayLayout_.reset();gizmoOverlayDrawn_=false;
    }
    void DisplayPolicyChanged()noexcept{
        ++displayPolicyRevision_;InvalidatePresentedFrame();dirty_=true;
        if(owner_)InvalidateRect(owner_,nullptr,FALSE);
    }
    std::uint64_t InteractionRevision()const noexcept{return interactionRevision_;}
    editor_presentation::FrameStamp CapturePresentation(const ev::GizmoFrame& frame)const noexcept{
        return editor_presentation::Capture(scene_,frame,displayPolicyRevision_);
    }
    bool SetViewportRenderMode(Renderer& renderer,EditorViewportModeV1 mode){
        if(Dragging()||!renderer.SetEditorViewportModeV1(mode))return false;
        if(viewportMode_!=mode){viewportMode_=mode;DisplayPolicyChanged();}
        return true;
    }
    EditorViewportModeV1 ViewportRenderMode()const noexcept{return viewportMode_;}
    ev::PickCoverage CurrentPickCoverage()const noexcept{
        // Geometry overrides render even alpha-masked triangles as opaque or
        // line geometry. Authored texture coverage only describes Rendered.
        return viewportMode_==EditorViewportModeV1::Rendered?ev::PickCoverage::AuthoredCutout:ev::PickCoverage::Geometry;
    }
    bool WantsDepthCapture()const noexcept{return !gameView_&&selectionHighlight_&&!outlineXray_;}
    void RefreshDepthIfNeeded()noexcept{
        if(presentationRequired_&&WantsDepthCapture()&&!presentedDepth_.pixels)dirty_=true;
    }
    bool ViewportFrameReady(const ev::GizmoFrame& frame)const noexcept{
        return !presentationRequired_||presented_.Matches(scene_,frame,displayPolicyRevision_);
    }
    bool PublishPresentedFrame(const editor_presentation::FrameStamp& stamp,std::uint64_t serial,
                               const ev::GizmoFrame& current,EditorDepthFrameV1 depth={}){
        if(!presented_.Publish(stamp,serial)||!presented_.Matches(scene_,current,displayPolicyRevision_)){
            InvalidatePresentedFrame();dirty_=true;return false;
        }
        presentedDepth_=depth.serial==serial?std::move(depth):EditorDepthFrameV1{};
        UpdateViewportOverlay(current);return true;
    }
    void UpdateViewportOverlay(const ev::GizmoFrame& frame,std::optional<ev::Pixel> pointer={}) {
        if(pointer)latestPointer_=pointer;
        if(gameView_||!ViewportActive()||GetForegroundWindow()!=GetAncestor(owner_,GA_ROOT)){HideViewportOverlay();return;}
        if(!ViewportFrameReady(frame)){
            // Keep the last coherent image/overlay pair until the next render.
            // A resized render target or replaced Scene cannot reuse its mask.
            if(!presented_.CanKeepOldOverlay(scene_,frame,displayPolicyRevision_))HideViewportOverlay();
            return;
        }
        UpdateGrid(frame);
        UpdateOutline(frame);
        UpdateOrientation(frame);
        if(!selected_||!VisibleInViewport(selected_->handle)){viewportOverlay_.Hide();gizmoOverlayKey_.reset();gizmoOverlayLayout_.reset();return;}
        try{
            const editor_presentation::GizmoOverlayKey key{CapturePresentation(frame),selected_->handle,
                outliner_.MetadataRevision(),gizmoMode_,gizmoSpace_,centerPivot_,GizmoRadius()};
            const bool layoutChanged=!gizmoOverlayKey_||!editor_presentation::SameGizmoOverlayKey(*gizmoOverlayKey_,key);
            if(layoutChanged){
                gizmoOverlayKey_=key;gizmoOverlayLayout_.reset();gizmoOverlayDrawn_=false;
                const auto current=ReadEntity(scene_,selected_->handle);
                if(current){
                    const auto parent=outliner_.ParentWorld(scene_,current->handle);
                    const auto pivot=EntityPivot(current->handle);
                    if(pivot)gizmoOverlayLayout_=ev::BuildGizmoLayout(gizmoMode_,gizmoSpace_,current->world,frame,key.radius,parent?&*parent:nullptr,pivot);
                }
            }
            if(!gizmoOverlayLayout_){viewportOverlay_.Hide();return;}
            auto hot=viewportDrag_.ActiveHandle();if(!hot&&latestPointer_)hot=ev::HitGizmoLayout(*gizmoOverlayLayout_,gizmoMode_,*latestPointer_);
            if(gizmoOverlayDrawn_&&hot==gizmoOverlayHot_&&viewportOverlay_.Position(owner_))return;
            gizmoOverlayHot_=hot;gizmoOverlayDrawn_=viewportOverlay_.Draw(owner_,*gizmoOverlayLayout_,hot);
            if(!gizmoOverlayDrawn_)viewportOverlay_.Hide();
        }catch(const std::bad_alloc&){gizmoOverlayKey_.reset();gizmoOverlayLayout_.reset();gizmoOverlayDrawn_=false;viewportOverlay_.Hide();}
    }
    bool ViewportPress(const ev::GizmoFrame& frame,ev::Pixel pointer,bool additive=false,bool precision=false) {
        if(!dialog_||!owner_||Dragging())return false;
        if(!ViewportFrameReady(frame)){Status(L"Waiting for the current scene frame before picking.");dirty_=true;return false;}
        if(selected_&&VisibleInViewport(selected_->handle)&&(!additive||precision)&&!gameView_) {
            const auto current=ReadEntity(scene_,selected_->handle);
            const auto parent=current?outliner_.ParentWorld(scene_,current->handle):std::nullopt;
            const auto pivot=current?EntityPivot(current->handle):std::nullopt;
            if(current&&pivot)if(auto layout=ev::BuildGizmoLayout(gizmoMode_,gizmoSpace_,current->world,frame,GizmoRadius(),parent?&*parent:nullptr,pivot)){
                if(auto hit=ev::HitGizmoLayout(*layout,gizmoMode_,pointer)){
                    if(!ReadViewportSnap())return false;
                    auto group=outliner_.TransformGroup(scene_,selectedHandles_);
                    if(!group){Status(L"Hierarchy drag exceeds the 128-entity limit or includes a stale entity.");return false;}
                    auto snap=gizmoSnap_;
                    double gain=gizmoMode_==ev::GizmoMode::Translate?preferences_.moveGain:
                        gizmoMode_==ev::GizmoMode::Rotate?preferences_.rotateGain:preferences_.scaleGain;
                    if(precision){const double fine=preferences_.fineGain;gain*=fine;
                        snap.translation*=fine;snap.rotationDegrees*=fine;snap.scale*=fine;}
                    auto drag=ev::BeginGizmo(gizmoMode_,*hit,gizmoSpace_,current->world,frame,pointer,snap,parent?&*parent:nullptr,GizmoRadius(),pivot,gain);
                    if(drag&&viewportDrag_.Begin(scene_,*group,current->handle,*drag)){Status(precision?L"Fine drag: precision multiplier and smaller snap steps.":L"Drag transform; release to commit, Escape to cancel.");return true;}
                    Status(L"Handle is edge-on or the transform is invalid. Change camera angle.");return false;
                }
            }
        }
        const auto ray=ev::BuildViewportRay(frame.view,frame.projection,frame.viewport,pointer);
        if(!ray)return false;
        ev::PickResult hit{};
        if(!AnyHiddenTags())hit=ev::PickScene(scene_,*ray,viewportPickCache_,{},CurrentPickCoverage());
        else try{auto visible=scene_.Enumerate();std::erase_if(visible,[&](const auto& e){return !VisibleInViewport(e.handle);});
            hit=ev::PickEntities(visible,*ray,viewportPickCache_,{},CurrentPickCoverage());}
        catch(const std::bad_alloc&){hit.status=ev::PickStatus::Incomplete;}
        if(hit.status==ev::PickStatus::Hit&&hit.hit){
            auto picked=asset_browser::PickObject(outliner_,hit.hit->entity);if(!VisibleInViewport(picked))picked=hit.hit->entity;
            auto row=std::find(handles_.begin(),handles_.end(),picked);
            if(row==handles_.end()){
                outliner_.ExpandAncestors(scene_,picked);
                filter_.clear();refreshing_=true;SetDlgItemTextW(dialog_,IDC_EDITOR_SEARCH,L"");refreshing_=false;Refresh();
                row=std::find(handles_.begin(),handles_.end(),picked);
            }
            if(row==handles_.end()){Status(L"Picked entity is outside the bounded outliner. Selection preserved.");return false;}
            const auto index=static_cast<int>(row-handles_.begin());
            const bool already=SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_GETSEL,index,0)>0;
            if(!additive)SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETSEL,FALSE,-1);
            if(additive&&!already&&selectedHandles_.size()>=kEditorGroupLimit){Status(L"Selection limit is 128 entities.");return false;}
            SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETSEL,!additive||!already,index);
            RevealOutlinerRow(static_cast<std::size_t>(index));
            LoadEntity();
        }else if(hit.status==ev::PickStatus::Miss&&!additive){
            SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETSEL,FALSE,-1);LoadEntity();
        }else if(hit.status!=ev::PickStatus::Miss)Status(L"Picking could not complete within the scene budget; selection preserved.");
        Changed();return false;
    }
    // Consume a gesture only after its exact requested scene/camera stamp is
    // displayed. A press and release between frames still makes one undo step.
    bool ReplayDeferredPress(const editor_presentation::DeferredPress& press){
        if(press.interactionRevision!=interactionRevision_||!editor_presentation::SameStamp(press.target,CapturePresentation(press.target.frame))||!ViewportFrameReady(press.target.frame))return false;
        const bool dragging=ViewportPress(press.target.frame,press.down,press.additive,press.precision);
        if(dragging){
            if(RotationDragging()&&EnableRelativeRotation())
                ViewportRelativeMotion({press.latest.x-press.down.x,press.latest.y-press.down.y});
            else ViewportMotion(press.latest);
            if(press.released)EndViewportDrag(false);
        }
        UpdateViewportOverlay(press.target.frame,press.latest);
        return dragging;
    }
    void ViewportMotion(ev::Pixel pointer) {
        if(!Dragging())return;
        const auto result=viewportDrag_.Preview(scene_,pointer);
        if(result==EditorResult::Applied)Changed();
        else if(result==EditorResult::Stale){Changed();Refresh();Status(L"Drag stopped: external changes preserved; owned previews restored.");}
    }
    void EndViewportDrag(bool cancel) {
        if(!Dragging())return;
        const auto entity=selected_?std::optional{selected_->handle}:std::nullopt;
        const auto result=cancel?viewportDrag_.Cancel(scene_):viewportDrag_.Commit(scene_,entityHistory_);
        Changed();
        if(dialog_){
            if(result==EditorResult::Stale)Refresh(entity);
            else {LoadEntity();UpdateEntityHistoryControls();}
            Status(result==EditorResult::Stale?L"External change preserved; drag stopped.":
            result==EditorResult::Budget?L"Undo record unavailable; original restored.":
            result==EditorResult::Invalid?L"Transform could not be completed.":
            cancel?L"Drag cancelled.":result==EditorResult::Unchanged?L"No transform change.":L"Drag committed as one undo step.");}
    }
    bool ViewportKey(WPARAM key,bool control) {
        if(!dialog_||!owner_)return false;
        if(key==VK_ESCAPE){EndViewportDrag(true);return true;}
        if(Dragging())return true;
        if(control){
            if(key=='Z'){HistoryStep(true);return true;}
            if(key=='Y'){HistoryStep(false);return true;}
            if(key=='D'){Duplicate();return true;}
            if(key=='S'){if(GetKeyState(VK_SHIFT)&0x8000)SaveAs();else Save();return true;}
            if(key=='O'){OpenDocument();return true;}
            return false;
        }
        switch(key){
        case VK_DELETE:DeleteSelected();return true;
        case 'G':gameView_=!gameView_;if(gameView_)HideViewportOverlay();Status(gameView_?L"Game view: editor overlays hidden.":L"Editor view: overlays enabled.");Changed();RefreshDepthIfNeeded();return true;
        case 'J':outlineXray_=!outlineXray_;outlineCacheValid_=false;Status(outlineXray_?L"X-ray selection outline.":L"Depth-tested selection outline when available.");Changed();RefreshDepthIfNeeded();return true;
        case 'H':selectionHighlight_=!selectionHighlight_;if(!selectionHighlight_)outlineOverlay_.Hide();outlineCacheValid_=false;Status(selectionHighlight_?L"Orange selection highlight enabled.":L"Selection highlight disabled.");Changed();RefreshDepthIfNeeded();return true;
        case 'B':
            if(!gridEnabled_){
                if(!ReadViewportSnap())return true;
                if(auto bounds=SelectionBounds()){
                    gridAnchor_=ev::detail::Mul(ev::detail::Add(bounds->lo,bounds->hi),.5);gridAnchor_.y=bounds->lo.y;
                }else gridAnchor_={0,0,0};
                gridEnabled_=true;
                Status((L"World XZ construction grid at Y="+std::to_wstring(gridAnchor_.y)+L" (B to hide)").c_str());
            }else{gridEnabled_=false;gridOverlay_.Hide();Status(L"Construction grid hidden.");}
            gridCacheValid_=false;Changed();return true;
        case 'P':centerPivot_=!centerPivot_;Status(centerPivot_?L"Pivot: selected mesh bounds center.":L"Pivot: authored object origin.");Changed();return true;
        case 'Q':gizmoMode_=ev::GizmoMode::Select;break;
        case 'W':gizmoMode_=ev::GizmoMode::Translate;break;
        case 'E':gizmoMode_=ev::GizmoMode::Rotate;break;
        case 'R':gizmoMode_=ev::GizmoMode::Scale;break;
        case VK_SPACE:gizmoMode_=static_cast<ev::GizmoMode>((static_cast<unsigned>(gizmoMode_)+1)%4);break;
        case 'X':
            if(gizmoSpace_==ev::GizmoSpace::World)gizmoSpace_=ev::GizmoSpace::Local;
            else if(gizmoSpace_==ev::GizmoSpace::Local&&selected_&&outliner_.ParentWorld(scene_,selected_->handle))gizmoSpace_=ev::GizmoSpace::Parent;
            else gizmoSpace_=ev::GizmoSpace::World;
            break;
        case 'S':if(!ReadViewportSnap())return true;gizmoSnap_=(gizmoSnap_.translation>0||gizmoSnap_.rotationDegrees>0||gizmoSnap_.scale>0)?ev::GizmoSnap{}:snapPreset_;WriteViewportSnap();break;
        default:return false;
        }
        const wchar_t* mode=gizmoMode_==ev::GizmoMode::Select?L"Select":gizmoMode_==ev::GizmoMode::Translate?L"Translate":gizmoMode_==ev::GizmoMode::Rotate?L"Rotate":L"Scale";
        const std::wstring status=std::wstring(mode)+(gizmoSpace_==ev::GizmoSpace::Local?L" | Local":gizmoSpace_==ev::GizmoSpace::Parent?L" | Parent":L" | World")+
            ((gizmoSnap_.translation>0||gizmoSnap_.rotationDegrees>0||gizmoSnap_.scale>0)?L" | Snap on":L" | Snap off")+L" | Q/W/E/R | X space | S snap";
        SetDlgItemTextW(dialog_,IDC_EDITOR_MODE_SPACE,gizmoSpace_==ev::GizmoSpace::Local?L"X Local":gizmoSpace_==ev::GizmoSpace::Parent?L"X Parent":L"X World");
        Status(status.c_str());Changed();return true;
    }
    std::optional<ev::Point3> SelectionPivot()const {
        return selected_?EntityPivot(selected_->handle):std::nullopt;
    }
    std::optional<ev::detail::Bounds> SelectionBounds()const {
        if(selectedHandles_.empty())return {};
        try{
            ev::PickStats stats{};std::optional<ev::detail::Bounds> total;
            auto group=outliner_.TransformGroup(scene_,selectedHandles_);if(!group)return {};
            for(auto handle:*group){
                auto state=ReadEntity(scene_,handle);if(!state)return {};
                auto local=viewportPickCache_.Get(state->mesh,ev::PickBudget{},stats);if(!local)return {};
                auto world=ev::detail::WorldBounds(*local,state->world);if(!world)return {};
                if(!total)total=*world;
                else{ev::detail::Include(*total,world->lo);ev::detail::Include(*total,world->hi);}
            }
            return total;
        }catch(const std::bad_alloc&){return {};}
    }
    std::optional<ev::Point3> SelectionCenter()const{
        auto bounds=SelectionBounds();
        return bounds?std::optional{ev::detail::Mul(ev::detail::Add(bounds->lo,bounds->hi),.5)}:std::nullopt;
    }

    // Focus tests only a bounded line of sight to the selected bounds center.
    // Exclude the complete selected hierarchy and objects hidden by tags.
    // Leave the previous bounds-fit behavior available when static geometry
    // cannot be evaluated within the budget (e.g. a deformed mesh).
    std::optional<ev::navigation::FocusResult> FocusCamera(const Camera& camera,
            const ev::detail::Bounds& bounds,const math::Mat4& projection)const{
        namespace nav=ev::navigation;
        const auto fallback=[&]()->std::optional<nav::FocusResult>{
            const auto result=nav::Focus(camera,bounds,projection);
            return result?std::optional{nav::FocusResult{*result,nav::FocusVisibility::Unknown,false}}:std::nullopt;
        };
        try{
            const auto group=outliner_.TransformGroup(scene_,selectedHandles_);
            if(!group||group->empty())return fallback();
            auto occluders=scene_.Enumerate();
            std::erase_if(occluders,[&](const auto& e){
                return !VisibleInViewport(e.handle)||std::find(group->begin(),group->end(),e.handle)!=group->end();
            });
            std::uint64_t remainingTriangles=300000,remainingBuild=300000;
            return nav::FocusVisible(camera,bounds,projection,[&](const Camera& candidate,ev::Point3 target){
                using namespace ev::detail;
                const auto origin=nav::Eye(candidate),delta=Sub(target,origin);
                const auto direction=Unit(delta);const double distance=Length(delta);
                if(!direction||!Finite(distance)||distance<=.02||!remainingTriangles||!remainingBuild)
                    return nav::FocusVisibility::Unknown;
                ev::PickBudget budget{};
                budget.triangles=(std::min)(remainingTriangles,std::uint64_t{100000});
                budget.buildTriangles=(std::min)(remainingBuild,std::uint64_t{100000});
                const auto hit=ev::PickEntities(occluders,ev::Ray{origin,*direction,distance-.01},
                                                viewportPickCache_,budget,CurrentPickCoverage());
                remainingTriangles-=(std::min)(remainingTriangles,hit.stats.triangles);
                remainingBuild-=(std::min)(remainingBuild,hit.stats.buildTriangles);
                if(hit.status==ev::PickStatus::Miss)return nav::FocusVisibility::Clear;
                if(hit.status==ev::PickStatus::Hit)return nav::FocusVisibility::Blocked;
                return nav::FocusVisibility::Unknown;
            });
        }catch(const std::bad_alloc&){return fallback();}
    }

    // Query the actual MSAA client accessibility objects, not a hand-built
    // mock. This is the Windows accessibility bridge used by assistive apps.
    bool AuditAccessibility(std::ostream& log)const{
        if(!dialog_||!annotations_||!uiaReady_)return false;
        unsigned passed=0;
        for(const auto& item:accessible_) {
            const HWND child=GetDlgItem(dialog_,item.id);
            Microsoft::WRL::ComPtr<IAccessible> accessible;
            if(!child||FAILED(AccessibleObjectFromWindow(child,static_cast<DWORD>(OBJID_CLIENT),IID_IAccessible,
                                      reinterpret_cast<void**>(accessible.GetAddressOf()))))return false;
            VARIANT self{};self.vt=VT_I4;self.lVal=CHILDID_SELF;
            VARIANT role{},state{};BSTR name=nullptr;
            const bool read=SUCCEEDED(accessible->get_accName(self,&name))&&
                            SUCCEEDED(accessible->get_accRole(self,&role))&&
                            SUCCEEDED(accessible->get_accState(self,&state));
            const bool correct=read&&name&&std::wstring_view(name)==item.name&&role.vt==VT_I4&&
                role.lVal==item.role&&state.vt==VT_I4&&
                (!IsWindowVisible(child)||!item.focusable||(state.lVal&STATE_SYSTEM_FOCUSABLE)!=0);
            if(!correct)log<<"EDITOR_ACCESSIBILITY control mismatch id="<<item.id
                <<" read="<<read<<" name_match="<<(name&&std::wstring_view(name)==item.name)
                <<" role="<<(role.vt==VT_I4?role.lVal:0)<<" expected_role="<<item.role
                <<" state="<<(state.vt==VT_I4?state.lVal:0)<<"\n"<<std::flush;
            if(name)SysFreeString(name);
            VariantClear(&role);VariantClear(&state);
            if(!correct)return false;
            ++passed;
        }
        HIGHCONTRASTW contrast{};contrast.cbSize=sizeof(contrast);
        if(!SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0))return false;
        log<<"EDITOR_ACCESSIBILITY PASS MSAA named/role/focus controls="<<passed
           <<" system_high_contrast="<<((contrast.dwFlags&HCF_HIGHCONTRASTON)!=0?"on":"off")<<"\n"<<std::flush;
        return true;
    }
    bool AuditKeyboard(std::ostream& log)const{
        if(!dialog_||!IsWindowVisible(dialog_))return false;
        HWND first=GetNextDlgTabItem(dialog_,nullptr,FALSE);
        if(!first)return false;
        SetFocus(first);
        HWND current=first;
        unsigned forward=0;
        do{
            const HWND next=GetNextDlgTabItem(dialog_,current,FALSE);
            if(!next)return false;
            SendMessageW(dialog_,WM_NEXTDLGCTL,FALSE,FALSE);
            if(GetFocus()!=next)return false;
            ++forward;current=next;
        }while(current!=first&&forward<64);
        unsigned reverse=0;
        do{
            const HWND next=GetNextDlgTabItem(dialog_,current,TRUE);
            if(!next)return false;
            SendMessageW(dialog_,WM_NEXTDLGCTL,TRUE,FALSE);
            if(GetFocus()!=next)return false;
            ++reverse;current=next;
        }while(current!=first&&reverse<64);
        if(forward<14||reverse!=forward||current!=first)return false;
        // Default Win32 controls inherit the system colors. Inspect current
        // text/background contrast without changing the user's OS settings.
        const auto luminance=[](COLORREF color){
            const auto linear=[](unsigned x){
                const double s=x/255.0;return s<=.04045?s/12.92:std::pow((s+.055)/1.055,2.4);
            };
            return .2126*linear(GetRValue(color))+.7152*linear(GetGValue(color))+.0722*linear(GetBValue(color));
        };
        const double a=luminance(GetSysColor(COLOR_WINDOWTEXT)),b=luminance(GetSysColor(COLOR_WINDOW));
        const double ratio=((std::max)(a,b)+.05)/((std::min)(a,b)+.05);
        log<<"EDITOR_KEYBOARD PASS forward="<<forward<<" reverse="<<reverse<<" current_window_text_contrast="<<ratio<<"\n"<<std::flush;
        return ratio>=4.5;
    }
    // Explicit native UI probes call the same controls/WM_COMMAND handlers
    // that a person uses. No alternate setter bypass.
    void Select(std::size_t row) {
        if(!dialog_||row>=handles_.size())return;
        SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETSEL,FALSE,-1);
        SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETSEL,TRUE,row);
        RevealOutlinerRow(row);
        SendMessageW(dialog_,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_ENTITIES,LBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(GetDlgItem(dialog_,IDC_EDITOR_ENTITIES)));
    }
private:
    HINSTANCE instance_{};
    HWND owner_{},dialog_{},dockParent_{};
    struct DockControl{HWND hwnd{};RECT base{};};
    std::vector<DockControl> dockControls_;
    int dockWidth_=0,dockHeight_=0,dockScroll_=0;
    UINT dockBaseDpi_=96,dockDpi_=96;
    LOGFONTW dockBaseFont_{};
    HFONT dockFont_=nullptr;
    bool dockEnvironment_=false,gameView_=false,centerPivot_=false;
    std::vector<std::wstring> sessionEvents_;
    std::uint64_t eventSerial_=0;
    Scene& scene_;
    bool& dirty_;
    std::vector<EntityHandle> handles_,selectedHandles_;
    struct PaintedRow{std::wstring title,nativeText;outliner_kind::Kind kind=outliner_kind::Kind::Mesh;object_tags::CustomIcon custom=object_tags::CustomIcon::Automatic;unsigned depth=0;bool branch=false,expanded=true,hidden=false;};
    object_tags::Visibility tagVisibility_;bool sortTags_=false,visibilityApplied_=false;
    std::uint64_t visibilityIdentity_=0,visibilitySceneRevision_=0,visibilityMetadataRevision_=0;
    std::vector<PaintedRow> paintedRows_;
    HWND dockTip_=nullptr;HFONT dockHeadingFont_=nullptr;
    EditorOutlinerV1 outliner_;
    document::SourceCatalog catalog_;
    document::EditCheckpoint checkpoint_;
    std::vector<std::wstring> sourcePaths_;
    bool documentLoaded_=false,embeddedCatalog_=false,projectDirty_=false,semanticStorage_=false;
    std::uint64_t projectRevision_=0,documentCommandRevision_=0;
    EditorCommandOwnerV1 commandOwner_;
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
    bool intelligenceReviewActive_=false;
    struct ExternalGrant{
        HANDLE input=nullptr,output=nullptr;
        EntityHandle target{};
        EditorCommandObservationV1 observed{};
        ULONGLONG deadline=0;
    };
    static constexpr UINT_PTR kExternalIntelligenceTimer=7024;
    bool externalIntelligenceUsed_=false;
    std::optional<ExternalGrant> externalIntelligence_;
    // Exactly one small grant and one small receipt; the inherited pipe must
    // have at least 2048 bytes of outbound capacity, and no other UI writes.
    static bool WriteExternalIntelligence(HANDLE pipe,std::string_view frame)noexcept{
        if(frame.empty()||frame.size()>512)return false;
        DWORD sent=0;
        return WriteFile(pipe,frame.data(),static_cast<DWORD>(frame.size()),&sent,nullptr)&&sent==frame.size();
    }
#endif
    EditorCommandRevisionsV1 CurrentCommandRevisions(EntityHandle target)const noexcept{
        // Selection/tool changes invalidate entity-specific commands. Scene-wide
        // save/open/import requests do not depend on transient viewport focus.
        return {outliner_.MetadataRevision(),projectRevision_,target?interactionRevision_:0,documentCommandRevision_};
    }
    std::filesystem::path recoveryDirectory_;
    document::recovery::Slot recoverySlot_;
    document::recovery::Cadence recoveryCadence_;
    struct LoadResult {
        Scene scene;
        EditorOutlinerV1 tree;
        document::SourceCatalog catalog;
        std::vector<std::wstring> labels;
        std::optional<document::project::Manifest> project;
        std::filesystem::path path;
        std::shared_ptr<const std::string> bytes;
        document::recovery::Stamp stamp;
        std::uint32_t activeId=0;
        bool switching=false,recovered=false,dirty=false,semantic=false,embedded=false;
    };
    std::future<std::unique_ptr<LoadResult>> loadJob_;
    static constexpr UINT_PTR kLoadTimer=7023;
    struct RecoveryRequest {
        std::filesystem::path folder;
        document::recovery::Slot slot;
        std::wstring title;
    };
    struct SaveSnapshot {
        Scene scene;
        EditorOutlinerV1 tree;
        document::SourceCatalog catalog;
        std::vector<std::wstring> labels;
        std::optional<document::project::Manifest> project;
        std::uint32_t activeId;
        bool sceneDirty,semantic,embedded;
        document::recovery::Stamp stamp;
        std::filesystem::path path;
        std::shared_ptr<const std::string> expected;
        std::optional<RecoveryRequest> recovery;
    };
    struct SaveResult {
        std::filesystem::path path;
        std::shared_ptr<const std::string> bytes;
        std::optional<document::project::Manifest> project;
        std::optional<document::project::IncrementalStats> stats;
        document::recovery::Stamp stamp;
        bool semantic=false,success=false;
        std::optional<document::recovery::Slot> recovery;
    };
    std::future<SaveResult> saveJob_;
    bool LaunchSaveJob(std::unique_ptr<SaveSnapshot> snapshot){
        if(!SetTimer(dialog_,kSaveTimer,100,nullptr))return false;
            try{
                saveJob_=std::async(std::launch::async,[snapshot=std::move(snapshot)]() mutable {
                    SaveResult result;
                    try{
                        auto& q=*snapshot;
                        // Scene copies/moves get fresh identity domains; exact
                        // copied handles and outliner metadata remain valid.
                        q.tree.AdoptValidatedMove(q.scene);
                        result.path=q.path;result.stamp=q.stamp;result.semantic=q.semantic;
                        if(q.recovery)result.recovery.emplace(std::move(q.recovery->slot));
                        const auto previous=result.recovery?result.recovery->Previous():
                            q.expected?std::string_view(*q.expected):std::string_view{};
                        auto bytes=EncodeSnapshot(q.scene,q.tree,q.catalog,q.labels,q.project,q.activeId,q.sceneDirty,
                            q.semantic,q.embedded,q.path,previous,
                            result.recovery?nullptr:&result.project,result.stats);
                        if(!bytes)return result;
                        if(result.recovery){
                            result.success=result.recovery->Save(q.recovery->folder,std::move(*bytes),q.recovery->title);
                            return result;
                        }
                        result.bytes=std::make_shared<const std::string>(std::move(*bytes));
                        if(result.project){result.project=document::project::OpenLazy(result.bytes);if(!result.project)return result;}
                        result.success=q.expected?document::SaveExistingFile(q.path,*q.expected,*result.bytes):
                            document::SaveNewFile(q.path,*result.bytes);
                    }catch(...){result.success=false;}
                    return result;
                });
            }catch(...){KillTimer(dialog_,kSaveTimer);return false;}
        return true;
    }
    static constexpr UINT_PTR kSaveTimer=7022;
    static constexpr UINT_PTR kRecoveryTimer=7021;
    bool recoveryTimer_=false;
    document::recovery::Stamp CurrentRecoveryStamp()const noexcept{
        return {scene_.IdentityV1(),scene_.Revision(),outliner_.MetadataRevision(),projectRevision_};
    }
    void RecoverySuperseded(){recoverySlot_.Superseded(recoveryDirectory_);recoveryCadence_.Reset(GetTickCount64());}
    void RecoveryTimer(){
        if(!dialog_||!IsWindowVisible(dialog_)||!IsWindowEnabled(GetAncestor(dialog_,GA_ROOT)))return;
        LASTINPUTINFO last{sizeof(LASTINPUTINFO),0};if(!GetLastInputInfo(&last))return;
        const auto now=GetTickCount64();const auto idle=static_cast<DWORD>(now)-last.dwTime;
        const bool busy=(GetAsyncKeyState(VK_LBUTTON)&0x8000)||(GetAsyncKeyState(VK_RBUTTON)&0x8000)||(GetAsyncKeyState(VK_MBUTTON)&0x8000);
        MaybeAutosave(now,idle,busy);
    }
    std::optional<document::project::Manifest> project_;
    std::optional<document::project::IncrementalStats> lastSemanticStats_;
    std::uint32_t activeSceneId_=0;
    std::optional<document::project::Manifest> SnapshotProject(){
        return SnapshotProjectFor(scene_,outliner_,catalog_,sourcePaths_,project_,activeSceneId_,checkpoint_.Dirty(scene_,outliner_));
    }
    static std::optional<document::project::Manifest> SnapshotProjectFor(const Scene& scene,EditorOutlinerV1& tree,
        document::SourceCatalog& catalog,const std::vector<std::wstring>& labels,
        const std::optional<document::project::Manifest>& project,std::uint32_t activeId,bool sceneDirty){
        if(!project||!project->Find(activeId))return {};
        auto next=*project;
        if(!sceneDirty)return next;
        const auto* prior=next.Find(activeId);
        const std::string_view previous=prior->bytes?std::string_view(*prior->bytes):std::string_view{};
        auto encoded=document::portable::EncodeProject(scene,tree,catalog,labels,
            document::portable::ProjectFormatVersion::CurrentV5,previous);
        if(!encoded)return {};
        next.scenes[activeId-1].bytes=std::make_shared<const std::string>(std::move(*encoded));return next;
    }
    void ResetAfterSceneSwitch(){
        checkpoint_.Mark(scene_,outliner_);documentLoaded_=true;entityHistory_.Clear();bakedHistory_.Reset();selected_.reset();selectedHandles_.clear();
        handles_.clear();filter_.clear();tagVisibility_.Clear();visibilityIdentity_=0;gizmoSpace_=ev::GizmoSpace::World;dirty_=true;
        try{
            Changed();
            if(dialog_){refreshing_=true;SetDlgItemTextW(dialog_,IDC_EDITOR_SEARCH,L"");refreshing_=false;
                SetDlgItemTextW(dialog_,IDC_EDITOR_MODE_SPACE,L"X World");Refresh();}
        }catch(const std::bad_alloc&){refreshing_=false;Status(L"Scene loaded. Outliner refresh is pending.");}
    }
    std::filesystem::path activeDocumentPath_;
    std::shared_ptr<const std::string> activeDocumentBytes_;
    std::wstring filter_;
    bool refreshing_=false;
    std::optional<EntityEditSnapshot> selected_;
    SkyEdit sky_{};
    black::editor::BakedSkyEditHistoryV1 bakedHistory_;
    EntityEditHistoryV1 entityHistory_;
    mutable ev::PickBoundsCache viewportPickCache_;
    ev::LiveGizmoTransaction viewportDrag_;
    SceneGizmoOverlay viewportOverlay_,orientationOverlay_;
    SceneOutlineOverlay outlineOverlay_,gridOverlay_;
    bool gridEnabled_=false,gridCacheValid_=false;
    double gridLastSnap_=0;ev::Point3 gridAnchor_{};ev::GizmoFrame gridFrame_{};
    bool selectionHighlight_=true,outlineCacheValid_=false,orientationCacheValid_=false;
    std::uint64_t outlineRevision_=0,outlineIdentity_=0;
    bool presentationRequired_=false;
    std::uint64_t displayPolicyRevision_=0,interactionRevision_=0;
    EditorViewportModeV1 viewportMode_=EditorViewportModeV1::Rendered;
    editor_presentation::PresentedFrame presented_;
    EditorDepthFrameV1 presentedDepth_{};
    std::uint64_t outlineDepthSerial_=0;
    bool outlineXray_=false,outlineDepthTested_=false;
    std::optional<ev::Pixel> latestPointer_;
    ev::GizmoFrame outlineFrame_{},orientationFrame_{};
    std::vector<EntityHandle> outlineSelection_,outlineInputSelection_;
    std::uint64_t outlineMetadataRevision_=0;
    std::optional<editor_presentation::GizmoOverlayKey> gizmoOverlayKey_;
    std::optional<ev::GizmoLayout> gizmoOverlayLayout_;
    std::optional<ev::GizmoHandle> gizmoOverlayHot_;
    bool gizmoOverlayDrawn_=false;
    ev::selection_outline::Kind outlineKind_=ev::selection_outline::Kind::None;
    ev::GizmoMode gizmoMode_=ev::GizmoMode::Translate;
    ev::GizmoSpace gizmoSpace_=ev::GizmoSpace::World;
    ev::GizmoSnap gizmoSnap_{},snapPreset_{.01,1,.01};
    editor_preferences::Settings preferences_=editor_preferences::Settings::Legacy();
    std::filesystem::path preferencesPath_;
    bool orientationEnabled_=true;
    Microsoft::WRL::ComPtr<IAccPropServices> annotations_;
    // Windows SDK oleacc.h PROPID_ACC_NAME; local constexpr avoids an
    // unresolved extern in SDKs that do not export this GUID from uuid.lib.
    static constexpr MSAAPROPID kAccName={0x608d3df8,0x8128,0x4aa7,{0xa4,0x28,0xf5,0x5e,0x49,0x26,0x72,0x91}};
    bool comInitialized_=false;
    bool uiaReady_=false;
    struct AccessInfo {int id;const wchar_t* name;long role;bool focusable;};
    static constexpr AccessInfo accessible_[]={
        {IDC_EDITOR_MODE_SELECT,L"Selection tool",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_MODE_TRANSLATE,L"Translation tool",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_MODE_ROTATE,L"Rotation tool",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_MODE_SCALE,L"Scale tool",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_MODE_SPACE,L"World or local coordinate space",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_SNAP_MOVE,L"Translation snap step",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_SNAP_ROTATE,L"Rotation snap step in degrees",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_SNAP_SCALE,L"Scale snap step",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_SEARCH,L"Search outliner",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_NAME,L"Entity name",ROLE_SYSTEM_TEXT,false},
        {IDC_EDITOR_RENAME,L"Rename entity",ROLE_SYSTEM_PUSHBUTTON,false},
        {IDC_EDITOR_PARENT,L"Parent under primary selection",ROLE_SYSTEM_PUSHBUTTON,false},
        {IDC_EDITOR_UNPARENT,L"Unparent selection",ROLE_SYSTEM_PUSHBUTTON,false},
        {IDC_EDITOR_EXPAND,L"Expand or collapse selected branch",ROLE_SYSTEM_PUSHBUTTON,false},
        {IDC_EDITOR_ENTITIES,L"Scene entities",ROLE_SYSTEM_LIST,true},
        {IDC_EDITOR_REFRESH,L"Refresh scene",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_SAVE_AS,L"Save scene as a new document",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_OPEN_DOCUMENT,L"Open editable scene document",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_DUPLICATE,L"Duplicate entity",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_DELETE,L"Delete selected entity (undoable)",ROLE_SYSTEM_PUSHBUTTON,false},
        {IDC_EDITOR_X,L"Position X",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_Y,L"Position Y",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_Z,L"Position Z",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_ROT_X,L"World rotation X degrees",ROLE_SYSTEM_TEXT,false},
        {IDC_EDITOR_ROT_Y,L"World rotation Y degrees",ROLE_SYSTEM_TEXT,false},
        {IDC_EDITOR_ROT_Z,L"World rotation Z degrees",ROLE_SYSTEM_TEXT,false},
        {IDC_EDITOR_SCALE_X,L"Scale X",ROLE_SYSTEM_TEXT,false},
        {IDC_EDITOR_SCALE_Y,L"Scale Y",ROLE_SYSTEM_TEXT,false},
        {IDC_EDITOR_SCALE_Z,L"Scale Z",ROLE_SYSTEM_TEXT,false},
        {IDC_EDITOR_RED,L"Red",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_GREEN,L"Green",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_BLUE,L"Blue",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_METALLIC,L"Metallic",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_ROUGHNESS,L"Roughness",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_APPLY,L"Apply entity",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_RELOAD,L"Reload values",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_ATMOSPHERE,L"Atmosphere enabled",ROLE_SYSTEM_CHECKBUTTON,true},
        {IDC_EDITOR_GROUND,L"Ground Y",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_MIE,L"Mie phase",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_APPLY_SKY,L"Apply sky",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_BAKED_ENABLE,L"Baked sky enabled (atlas required)",ROLE_SYSTEM_CHECKBUTTON,true},
        {IDC_EDITOR_BAKED_YAW,L"Baked sky yaw radians",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_BAKED_WIND,L"Baked sky wind radians per second",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_BAKED_CONTRAST,L"Baked cloud contrast",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_BAKED_SHAPE,L"Baked cloud shape strength",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_APPLY_BAKED,L"Apply baked sky",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_UNDO_BAKED,L"Undo baked sky",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_REDO_BAKED,L"Redo baked sky",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_UNDO_ENTITY,L"Undo entity edit",ROLE_SYSTEM_PUSHBUTTON,false},
        {IDC_EDITOR_REDO_ENTITY,L"Redo entity edit",ROLE_SYSTEM_PUSHBUTTON,false},
        {IDC_EDITOR_CLOSE,L"Close editor",ROLE_SYSTEM_PUSHBUTTON,true},
    };
    static constexpr int hiddenToolbar[]={IDC_EDITOR_MODE_SELECT,IDC_EDITOR_MODE_TRANSLATE,IDC_EDITOR_MODE_ROTATE,
        IDC_EDITOR_MODE_SCALE,IDC_EDITOR_MODE_SPACE,IDC_EDITOR_SAVE_AS,IDC_EDITOR_OPEN_DOCUMENT,
        IDC_EDITOR_UNDO_ENTITY,IDC_EDITOR_REDO_ENTITY,IDC_EDITOR_CLOSE};
    static constexpr int detailPage[]={301,302,303,304,305,306,307,308,313,314,315,332,
        IDC_EDITOR_X,IDC_EDITOR_Y,IDC_EDITOR_Z,IDC_EDITOR_ROT_X,IDC_EDITOR_ROT_Y,IDC_EDITOR_ROT_Z,
        IDC_EDITOR_SCALE_X,IDC_EDITOR_SCALE_Y,IDC_EDITOR_SCALE_Z,IDC_EDITOR_RED,IDC_EDITOR_GREEN,IDC_EDITOR_BLUE,
        IDC_EDITOR_METALLIC,IDC_EDITOR_ROUGHNESS,IDC_EDITOR_APPLY,IDC_EDITOR_RELOAD};
    static constexpr int environmentPage[]={320,321,322,323,324,325,326,327,IDC_EDITOR_ATMOSPHERE,
        IDC_EDITOR_GROUND,IDC_EDITOR_MIE,IDC_EDITOR_APPLY_SKY,IDC_EDITOR_BAKED_ENABLE,IDC_EDITOR_BAKED_YAW,
        IDC_EDITOR_BAKED_WIND,IDC_EDITOR_BAKED_CONTRAST,IDC_EDITOR_BAKED_SHAPE,IDC_EDITOR_APPLY_BAKED,
        IDC_EDITOR_UNDO_BAKED,IDC_EDITOR_REDO_BAKED};
    void DockPage(bool environment){
        dockEnvironment_=environment;
        for(int id:detailPage)ShowWindow(GetDlgItem(dialog_,id),environment?SW_HIDE:SW_SHOW);
        for(int id:environmentPage)ShowWindow(GetDlgItem(dialog_,id),environment?SW_SHOW:SW_HIDE);
        for(int id:{IDC_EDITOR_DETAIL_TAB,IDC_EDITOR_ENV_TAB})InvalidateRect(GetDlgItem(dialog_,id),nullptr,TRUE);
    }
    static editor_icons::Icon KindIcon(outliner_kind::Kind k)noexcept{
        using I=editor_icons::Icon;using K=outliner_kind::Kind;
        switch(k){case K::Assembly:return I::Assembly;case K::Skinned:return I::Skinned;case K::Terrain:return I::Mountain;
        case K::Rock:return I::Rock;case K::Tree:return I::Tree;case K::Foliage:return I::Foliage;default:return I::Cube;}
    }
    static COLORREF KindColor(outliner_kind::Kind k)noexcept{
        using K=outliner_kind::Kind;
        switch(k){case K::Assembly:return RGB(191,157,229);case K::Skinned:return RGB(231,168,113);case K::Terrain:return RGB(211,180,123);
        case K::Rock:return RGB(171,184,199);case K::Tree:case K::Foliage:return RGB(112,188,144);default:return RGB(145,185,230);}
    }
    bool DrawOutliner(const DRAWITEMSTRUCT& d){
        if(d.CtlType!=ODT_LISTBOX||d.CtlID!=IDC_EDITOR_ENTITIES)return false;
        const bool dark=editor_theme::Dark(),selected=(d.itemState&ODS_SELECTED)!=0;
        const auto bg=dark?(selected?RGB(41,72,103):(d.itemID&1)?RGB(26,28,32):RGB(23,25,29)):
            GetSysColor(selected?COLOR_HIGHLIGHT:COLOR_WINDOW);
        HBRUSH b=CreateSolidBrush(bg);FillRect(d.hDC,&d.rcItem,b);DeleteObject(b);
        if(d.itemID>=paintedRows_.size())return true;
        const auto& row=paintedRows_[d.itemID];auto px=[&](int n){return editor_icons::Px(d.hwndItem,n);};
        const auto fg=dark?(selected?RGB(237,244,251):editor_theme::text):GetSysColor(selected?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT);
        const auto muted=dark?(selected?RGB(182,207,231):RGB(151,161,173)):fg;
        if(selected){RECT accent=d.rcItem;accent.right=accent.left+px(2);HBRUSH brush=CreateSolidBrush(dark?RGB(72,151,228):fg);FillRect(d.hDC,&accent,brush);DeleteObject(brush);}
        const int indent=px(int((std::min)(row.depth,12u))*12),left=d.rcItem.left+px(6)+indent;
        const int mid=(d.rcItem.top+d.rcItem.bottom)/2;
        if(row.branch){
            const int a=px(3);POINT tri[3]{};
            if(row.expanded){tri[0]={left,mid-a/2};tri[1]={left+2*a,mid-a/2};tri[2]={left+a,mid+a};}
            else{tri[0]={left,mid-a};tri[1]={left,mid+a};tri[2]={left+2*a,mid};}
            HBRUSH brush=CreateSolidBrush(muted);const auto old=SelectObject(d.hDC,brush),pen=SelectObject(d.hDC,GetStockObject(NULL_PEN));Polygon(d.hDC,tri,3);
            SelectObject(d.hDC,pen);SelectObject(d.hDC,old);DeleteObject(brush);
        }
        RECT icon{left+px(11),mid-px(7),left+px(25),mid+px(7)};
        editor_icons::Draw(d.hDC,icon,object_tags::DisplayIcon(row.custom,KindIcon(row.kind)),dark?(row.hidden?RGB(94,103,116):KindColor(row.kind)):fg);
        RECT client{};GetClientRect(d.hwndItem,&client);
        const int right=(std::min)(d.rcItem.right,client.right),typeLeft=right-px(61);
        RECT name{icon.right+px(5),d.rcItem.top,(std::max)(int(icon.right)+px(5),typeLeft-px(4)),d.rcItem.bottom};
        const auto font=reinterpret_cast<HFONT>(SendMessageW(d.hwndItem,WM_GETFONT,0,0));const auto old=font?SelectObject(d.hDC,font):nullptr;
        SetBkMode(d.hDC,TRANSPARENT);SetTextColor(d.hDC,row.hidden?muted:fg);
        DrawTextW(d.hDC,row.title.c_str(),-1,&name,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        if(typeLeft>icon.right+px(24)){
            RECT type{typeLeft,d.rcItem.top,right-px(4),d.rcItem.bottom};
            SetTextColor(d.hDC,muted);DrawTextW(d.hDC,outliner_kind::Label(row.kind),-1,&type,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        }
        if(old)SelectObject(d.hDC,old);
        if(d.itemState&ODS_FOCUS){auto r=d.rcItem;InflateRect(&r,-px(2),-1);DrawFocusRect(d.hDC,&r);}
        return true;
    }
    bool DrawDockButton(const DRAWITEMSTRUCT& d){
        using I=editor_icons::Icon;
        switch(d.CtlID){
        case IDC_EDITOR_RENAME:return editor_icons::DrawButton(d,I::Rename);
        case IDC_EDITOR_REFRESH:return editor_icons::DrawButton(d,I::Refresh);
        case IDC_EDITOR_DUPLICATE:return editor_icons::DrawButton(d,I::Duplicate);
        case IDC_EDITOR_DELETE:return editor_icons::DrawButton(d,I::Delete,false,nullptr,true);
        case IDC_EDITOR_PARENT:return editor_icons::DrawButton(d,I::Parent);
        case IDC_EDITOR_UNPARENT:return editor_icons::DrawButton(d,I::Unparent);
        case IDC_EDITOR_EXPAND:return editor_icons::DrawButton(d,I::Branch);
        case IDC_EDITOR_APPLY:return editor_icons::DrawButton(d,I::Check,true,L"Apply");
        case IDC_EDITOR_RELOAD:return editor_icons::DrawButton(d,I::Reload,false,L"Reload");
        case IDC_EDITOR_DETAIL_TAB:case IDC_EDITOR_ENV_TAB:{
            const bool dark=editor_theme::Dark(),active=d.CtlID==IDC_EDITOR_ENV_TAB?dockEnvironment_:!dockEnvironment_;
            const auto background=dark?(active?RGB(40,44,51):RGB(33,35,39)):GetSysColor(active?COLOR_HIGHLIGHT:COLOR_BTNFACE);
            HBRUSH b=CreateSolidBrush(background);FillRect(d.hDC,&d.rcItem,b);DeleteObject(b);
            if(active){RECT line=d.rcItem;line.top=line.bottom-editor_icons::Px(d.hwndItem,2);HBRUSH brush=CreateSolidBrush(dark?RGB(72,151,228):GetSysColor(COLOR_HIGHLIGHTTEXT));FillRect(d.hDC,&line,brush);DeleteObject(brush);}
            SetBkMode(d.hDC,TRANSPARENT);SetTextColor(d.hDC,dark?(active?RGB(229,236,245):editor_theme::muted):GetSysColor(active?COLOR_HIGHLIGHTTEXT:COLOR_BTNTEXT));
            auto r=d.rcItem;const auto font=reinterpret_cast<HFONT>(SendMessageW(d.hwndItem,WM_GETFONT,0,0));const auto old=font?SelectObject(d.hDC,font):nullptr;
            DrawTextW(d.hDC,d.CtlID==IDC_EDITOR_ENV_TAB?L"Environment":L"Details",-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            if(old)SelectObject(d.hDC,old);if(d.itemState&ODS_FOCUS){InflateRect(&r,-3,-2);DrawFocusRect(d.hDC,&r);}return true;}
        case 332:{
            COLORREF color=RGB(73,77,83);
            if(selected_){
                const auto edit=ReadEdit(*selected_);
                auto channel=[](float v){return std::isfinite(v)?int(std::lround(255*std::pow((std::clamp)(v,0.f,1.f),1.f/2.2f))):0;};
                color=RGB(channel(edit.material.color[0]),channel(edit.material.color[1]),channel(edit.material.color[2]));
            }
            HBRUSH brush=CreateSolidBrush(color);FillRect(d.hDC,&d.rcItem,brush);DeleteObject(brush);
            FrameRect(d.hDC,&d.rcItem,editor_theme::Resources().lineBrush);return true;}
        default:return false;
        }
    }
    void PaintDock(HDC dc){
        RECT client{};GetClientRect(dialog_,&client);FillRect(dc,&client,editor_theme::Background());
        if(!editor_theme::Dark())return;
        auto rect=[&](int id)->std::optional<RECT>{const auto child=GetDlgItem(dialog_,id);RECT r{};
            if(!child||!(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)||!GetWindowRect(child,&r))return {};
            MapWindowPoints(HWND_DESKTOP,dialog_,reinterpret_cast<POINT*>(&r),2);return r;};
        auto divider=[&](int id){if(auto r=rect(id)){RECT line{editor_icons::Px(dialog_,8),r->top-2,client.right-editor_icons::Px(dialog_,8),r->top-1};FillRect(dc,&line,editor_theme::Resources().lineBrush);}};
        for(int id:{330,301,305,309})divider(id);
        const COLORREF colors[]={RGB(223,95,91),RGB(93,189,124),RGB(86,149,232)};
        for(int i=0;i<3;++i)for(int field:{fields[i],rotationFields[i],scaleFields[i],fields[i+3]})if(auto r=rect(field)){
            RECT stripe{r->left-editor_icons::Px(dialog_,2),r->top+1,r->left,r->bottom-1};
            HBRUSH b=CreateSolidBrush(colors[i]);FillRect(dc,&stripe,b);DeleteObject(b);
        }
    }
    void SyncOutlinerScroll(){
        if(!dockParent_||!dialog_)return;
        const HWND list=GetDlgItem(dialog_,IDC_EDITOR_ENTITIES),scroll=GetDlgItem(dialog_,IDC_EDITOR_OUTLINER_SCROLL);
        if(!list||!scroll)return;
        RECT rc{};GetClientRect(list,&rc);
        const auto count=SendMessageW(list,LB_GETCOUNT,0,0),height=SendMessageW(list,LB_GETITEMHEIGHT,0,0),top=SendMessageW(list,LB_GETTOPINDEX,0,0);
        const UINT page=height>0?UINT((std::max)(LRESULT(1),rc.bottom/height)):1u;
        SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS,0,int((std::max)(LRESULT(0),count-1)),page,int((std::max)(LRESULT(0),top))};
        SetScrollInfo(scroll,SB_CTL,&si,TRUE);EnableWindow(scroll,count>page);
    }
    void ScrollOutliner(WPARAM wp){
        const HWND list=GetDlgItem(dialog_,IDC_EDITOR_ENTITIES),scroll=GetDlgItem(dialog_,IDC_EDITOR_OUTLINER_SCROLL);
        SCROLLINFO si{sizeof(si),SIF_ALL};if(!GetScrollInfo(scroll,SB_CTL,&si))return;
        int target=si.nPos;
        switch(LOWORD(wp)){
        case SB_LINEUP:--target;break;case SB_LINEDOWN:++target;break;
        case SB_PAGEUP:target-=int(si.nPage);break;case SB_PAGEDOWN:target+=int(si.nPage);break;
        case SB_THUMBTRACK:case SB_THUMBPOSITION:target=si.nTrackPos;break;
        case SB_TOP:target=si.nMin;break;case SB_BOTTOM:target=si.nMax;break;default:return;
        }
        target=(std::clamp)(target,si.nMin,(std::max)(si.nMin,si.nMax-int(si.nPage)+1));
        SendMessageW(list,LB_SETTOPINDEX,target,0);SyncOutlinerScroll();
    }
    static LRESULT CALLBACK OutlinerScrollProc(HWND list,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
        auto* self=reinterpret_cast<SceneEditorWindow*>(data);
        if(msg==WM_MOUSEWHEEL&&self){
            UINT lines=3;SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&lines,0);
            self->outlinerWheel_+=GET_WHEEL_DELTA_WPARAM(wp);
            const int steps=self->outlinerWheel_/WHEEL_DELTA;self->outlinerWheel_%=WHEEL_DELTA;
            if(steps&&lines){const int top=int(SendMessageW(list,LB_GETTOPINDEX,0,0));RECT rc{};GetClientRect(list,&rc);
                const int item=int(SendMessageW(list,LB_GETITEMHEIGHT,0,0)),page=item>0?(std::max)(1,int(rc.bottom)/item):1;
                const int count=int(SendMessageW(list,LB_GETCOUNT,0,0)),stride=lines==WHEEL_PAGESCROLL?page:int((std::min)(lines,UINT(100)));
                const int target=(std::clamp)(top-steps*stride,0,(std::max)(0,count-page));SendMessageW(list,LB_SETTOPINDEX,target,0);self->SyncOutlinerScroll();}
            return 0;
        }
        if(msg==WM_NCDESTROY){RemoveWindowSubclass(list,OutlinerScrollProc,id);return DefSubclassProc(list,msg,wp,lp);}
        const auto result=DefSubclassProc(list,msg,wp,lp);
        if(self&&(msg==WM_KEYDOWN||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP||(msg==WM_MOUSEMOVE&&(wp&MK_LBUTTON))||msg==WM_TIMER||msg==LB_SETTOPINDEX||msg==WM_SIZE))self->SyncOutlinerScroll();
        return result;
    }
    int outlinerWheel_=0;
    void RevealOutlinerRow(std::size_t row){
        if(!dialog_||row>=handles_.size())return;
        const HWND list=GetDlgItem(dialog_,IDC_EDITOR_ENTITIES);
        SendMessageW(list,LB_SETCARETINDEX,row,TRUE);
        RECT client{};GetClientRect(list,&client);
        const auto height=SendMessageW(list,LB_GETITEMHEIGHT,0,0);
        const auto top=SendMessageW(list,LB_GETTOPINDEX,0,0);
        if(height>0&&top>=0){
            const auto visible=(std::max)(std::size_t(1),std::size_t((std::max)(0L,client.bottom)/height));
            if(row<std::size_t(top)||row>=std::size_t(top)+visible)
                SendMessageW(list,LB_SETTOPINDEX,row>visible/2?row-visible/2:0,0);
        }
    }
    int DockScale(int value)const noexcept{return MulDiv(value,dockDpi_,dockBaseDpi_);}
    void RefreshDockFonts(){
        LOGFONTW f=dockBaseFont_;
        f.lfHeight=DockScale(f.lfHeight);f.lfWidth=DockScale(f.lfWidth);
        const auto normal=CreateFontIndirectW(&f);
        f.lfWeight=FW_SEMIBOLD;const auto heading=CreateFontIndirectW(&f);
        if(!normal||!heading){if(normal)DeleteObject(normal);if(heading)DeleteObject(heading);return;}
        for(HWND child=GetWindow(dialog_,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
            const int id=GetDlgCtrlID(child);
            const bool title=id==300||id==301||id==305||id==309||id==330||id==331;
            SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(title?heading:normal),TRUE);
            wchar_t name[24]{};GetClassNameW(child,name,24);
            if(lstrcmpiW(name,L"Edit")==0&&editor_theme::Dark()){
                const int margin=MulDiv(4,dockDpi_,96);
                SendMessageW(child,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(margin,margin));
            }
        }
        if(dockFont_)DeleteObject(dockFont_);if(dockHeadingFont_)DeleteObject(dockHeadingFont_);
        dockFont_=normal;dockHeadingFont_=heading;
        SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETITEMHEIGHT,0,MulDiv(20,dockDpi_,96));
    }
    void PrepareDock(){
        RECT rc{};GetClientRect(dialog_,&rc);dockWidth_=rc.right;dockHeight_=rc.bottom;
        dockBaseDpi_=dockDpi_=GetDpiForWindow(dialog_);if(!dockBaseDpi_)dockBaseDpi_=dockDpi_=96;
        dockControls_.clear();dockScroll_=0;
        dockTip_=editor_icons::CreateTip(dialog_);
        const auto font=reinterpret_cast<HFONT>(SendMessageW(dialog_,WM_GETFONT,0,0));
        if(!font||!GetObjectW(font,sizeof(dockBaseFont_),&dockBaseFont_)){
            dockBaseFont_={};dockBaseFont_.lfHeight=-MulDiv(12,dockBaseDpi_,96);
            wcscpy_s(dockBaseFont_.lfFaceName,L"Segoe UI");
        }
        // Dock control positions should be derived once from their authored
        // dialog template; prevent the dialog manager from double-relayout.
        SetDialogDpiChangeBehavior(dialog_,DDC_DISABLE_ALL,DDC_DISABLE_ALL);
        SetWindowSubclass(GetDlgItem(dialog_,IDC_EDITOR_ENTITIES),OutlinerScrollProc,102,reinterpret_cast<DWORD_PTR>(this));
        AnnotateEditorAutomation(GetDlgItem(dialog_,IDC_EDITOR_OUTLINER_SCROLL),L"Outliner vertical scrollbar",ROLE_SYSTEM_SCROLLBAR);
        const std::pair<int,const wchar_t*> tips[]={{IDC_EDITOR_RENAME,L"Rename entity"},{IDC_EDITOR_REFRESH,L"Refresh outliner"},
            {IDC_EDITOR_DUPLICATE,L"Duplicate (Ctrl+D)"},{IDC_EDITOR_DELETE,L"Delete (undoable)"},{IDC_EDITOR_PARENT,L"Parent under primary selection"},
            {IDC_EDITOR_UNPARENT,L"Unparent selection"},{IDC_EDITOR_EXPAND,L"Expand or collapse branch"},
            {IDC_EDITOR_APPLY,L"Apply property changes"},{IDC_EDITOR_RELOAD,L"Reload entity values"}};
        for(const auto& [id,label]:tips)editor_icons::AddTip(dockTip_,dialog_,GetDlgItem(dialog_,id),label);
        for(HWND child=GetWindow(dialog_,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
            const int id=GetDlgCtrlID(child);
            if(std::find(std::begin(hiddenToolbar),std::end(hiddenToolbar),id)!=std::end(hiddenToolbar)){
                ShowWindow(child,SW_HIDE);continue;
            }
            wchar_t name[24]{};GetClassNameW(child,name,24);
            if(lstrcmpiW(name,L"Button")==0)editor_theme::StyleButton(child);
            else if(editor_theme::Dark()&&(lstrcmpiW(name,L"Edit")==0||lstrcmpiW(name,L"ListBox")==0)){
                if(lstrcmpiW(name,L"Edit")==0)SendMessageW(child,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,
                    MAKELPARAM(editor_icons::Px(child,4),editor_icons::Px(child,4)));
                auto ex=GetWindowLongPtrW(child,GWL_EXSTYLE);SetWindowLongPtrW(child,GWL_EXSTYLE,ex&~WS_EX_CLIENTEDGE);
                SetWindowPos(child,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
            }
            RECT r{};GetWindowRect(child,&r);MapWindowPoints(HWND_DESKTOP,dialog_,reinterpret_cast<POINT*>(&r),2);
            dockControls_.push_back({child,r});
        }
        AnnotateEditorAutomation(GetDlgItem(dialog_,IDC_EDITOR_DETAIL_TAB),L"Details tab",ROLE_SYSTEM_PUSHBUTTON);
        AnnotateEditorAutomation(GetDlgItem(dialog_,IDC_EDITOR_ENV_TAB),L"Environment tab",ROLE_SYSTEM_PUSHBUTTON);
        SendDlgItemMessageW(dialog_,IDC_EDITOR_SEARCH,0x1501,TRUE,reinterpret_cast<LPARAM>(L"Search entities..."));
        ShowWindow(GetDlgItem(dialog_,IDC_EDITOR_TAGS),preferences_.objectTags?SW_SHOWNA:SW_HIDE);
        RefreshDockFonts();DockPage(false);
    }
    void ReflowDock(){
        if(!dockHeight_)return;
        RECT client{};GetClientRect(dialog_,&client);
        const int h=client.bottom;
        const int scaledHeight=DockScale(dockHeight_);
        const int overflow=(std::max)(0,scaledHeight-h);
        dockScroll_=(std::clamp)(dockScroll_,0,overflow);
        SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS,0,(std::max)(0,scaledHeight-1),static_cast<UINT>((std::max)(1,h)),dockScroll_};
        SetScrollInfo(dialog_,SB_VERT,&si,TRUE);ShowScrollBar(dialog_,SB_VERT,overflow>0);
        // Showing/hiding the outer dock scrollbar changes its client width.
        // Use the post-change extent; otherwise the inner scrollbar may be
        // covered or leave a full scrollbar-width strip on the first resize.
        GetClientRect(dialog_,&client);
        const auto list=GetDlgItem(dialog_,IDC_EDITOR_ENTITIES);
        const auto previousTop=SendMessageW(list,LB_GETTOPINDEX,0,0);
        const int grow=(std::max)(0,h-scaledHeight);
        int scrollWidth=MulDiv(11,dockDpi_,96);for(const auto& ctrl:dockControls_)if(GetDlgCtrlID(ctrl.hwnd)==IDC_EDITOR_OUTLINER_SCROLL)scrollWidth=DockScale(int(ctrl.base.right-ctrl.base.left));
        for(const auto& ctrl:dockControls_){
            RECT r{DockScale(ctrl.base.left),DockScale(ctrl.base.top),DockScale(ctrl.base.right),DockScale(ctrl.base.bottom)};const int id=GetDlgCtrlID(ctrl.hwnd);
            if(id==IDC_EDITOR_ENTITIES){r.bottom+=grow;r.right=(std::max)(r.left+1,client.right-scrollWidth);}
            else if(id==IDC_EDITOR_OUTLINER_SCROLL){r.bottom+=grow;r.right=client.right;r.left=(std::max)(0L,r.right-scrollWidth);}
            else if(r.top>=BaseAfterList()) {r.top+=grow;r.bottom+=grow;}
            SetWindowPos(ctrl.hwnd,nullptr,r.left,r.top-dockScroll_,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
        }
        if(previousTop>=0&&std::size_t(previousTop)<handles_.size())SendMessageW(list,LB_SETTOPINDEX,previousTop,0);
        SyncOutlinerScroll();InvalidateRect(dialog_,nullptr,TRUE);
    }
    int BaseAfterList()const noexcept{
        for(const auto& ctrl:dockControls_)if(GetDlgCtrlID(ctrl.hwnd)==IDC_EDITOR_ENTITIES)return DockScale(ctrl.base.bottom);
        return 0;
    }
    void ScrollDock(WPARAM wp){
        SCROLLINFO si{sizeof(si),SIF_ALL};GetScrollInfo(dialog_,SB_VERT,&si);
        switch(LOWORD(wp)){
        case SB_LINEUP:dockScroll_-=MulDiv(24,dockDpi_,96);break;case SB_LINEDOWN:dockScroll_+=MulDiv(24,dockDpi_,96);break;
        case SB_PAGEUP:dockScroll_-=int(si.nPage);break;case SB_PAGEDOWN:dockScroll_+=int(si.nPage);break;
        case SB_THUMBTRACK:case SB_THUMBPOSITION:dockScroll_=si.nTrackPos;break;
        case SB_TOP:dockScroll_=0;break;case SB_BOTTOM:dockScroll_=si.nMax;break;
        default:return;
        }
        ReflowDock();
    }
    static bool SameFrame(const ev::GizmoFrame& a,const ev::GizmoFrame& b)noexcept{
        return a.view.values==b.view.values&&a.projection.values==b.projection.values&&
            a.viewport.x==b.viewport.x&&a.viewport.y==b.viewport.y&&a.viewport.width==b.viewport.width&&a.viewport.height==b.viewport.height;
    }
    void UpdateGrid(const ev::GizmoFrame& frame){
        if(!gridEnabled_){gridOverlay_.Hide();return;}
        if(gridCacheValid_&&SameFrame(frame,gridFrame_)&&gridLastSnap_==gizmoSnap_.translation){
            gridOverlay_.Position(owner_);return;
        }
        try{
            auto mask=ev::selection_outline::BuildGrid(frame,gridAnchor_,gizmoSnap_.translation);
            if(mask.kind==ev::selection_outline::Kind::Grid)gridCacheValid_=gridOverlay_.Draw(owner_,mask);else{gridOverlay_.Hide();gridCacheValid_=true;}
            gridFrame_=frame;gridLastSnap_=gizmoSnap_.translation;
        }catch(const std::bad_alloc&){gridOverlay_.Hide();gridCacheValid_=false;}
    }
    void UpdateOrientation(const ev::GizmoFrame& frame){
        if(!orientationEnabled_){orientationOverlay_.Hide();return;}
        if(orientationCacheValid_&&SameFrame(frame,orientationFrame_)&&orientationOverlay_.Position(owner_))return;
        try{
            const auto layout=ev::BuildOrientationGuide(frame,GizmoRadius()*.5);
            orientationCacheValid_=layout&&orientationOverlay_.Draw(owner_,*layout);
            if(orientationCacheValid_)orientationFrame_=frame;else orientationOverlay_.Hide();
        }catch(const std::bad_alloc&){orientationCacheValid_=false;orientationOverlay_.Hide();}
    }
    void UpdateOutline(const ev::GizmoFrame& frame){
        using namespace ev::selection_outline;
        if(!selectionHighlight_||selectedHandles_.empty()){outlineOverlay_.Hide();outlineCacheValid_=false;return;}
        try{
            // The input selection and metadata revision identify the exact
            // expanded transform group. Don't scan thousands of outliner
            // nodes again for every mouse hover on the same presented image.
            const auto depthSerial=!outlineXray_&&presentedDepth_.pixels?presentedDepth_.serial:0;
            if(outlineCacheValid_&&outlineDepthSerial_==depthSerial&&outlineInputSelection_==selectedHandles_&&
               outlineMetadataRevision_==outliner_.MetadataRevision()&&outlineIdentity_==scene_.IdentityV1()&&
               outlineRevision_==scene_.Revision()&&SameFrame(frame,outlineFrame_)){
                if(outlineKind_==Kind::None||outlineOverlay_.Position(owner_))return;
                // A cached bitmap that cannot be shown is not a valid
                // presentation. Rebuild rather than making it disappear until
                // a camera/selection edit happens.
                outlineCacheValid_=false;
            }
            auto group=outliner_.TransformGroup(scene_,selectedHandles_);
            if(!group){outlineOverlay_.Hide();outlineCacheValid_=false;return;}
            const bool sameSelection=outlineSelection_==*group&&outlineIdentity_==scene_.IdentityV1();
            // Raster once for the frame that actually presented, never reuse
            // an older contour alongside a newer gizmo even during a drag.
            std::vector<Source> sources;sources.reserve(group->size());
            ev::PickStats boundsStats{};
            for(auto handle:*group){
                if(!VisibleInViewport(handle))continue;auto state=ReadEntity(scene_,handle);if(!state)continue;
                auto bounds=viewportPickCache_.Get(state->mesh,ev::PickBudget{},boundsStats);
                sources.push_back({state->mesh,state->world,bounds});
            }
            DepthImage depth{};
            if(depthSerial)depth={*presentedDepth_.pixels,presentedDepth_.width,presentedDepth_.height,presentedDepth_.rowFloats};
            auto mask=Build(sources,frame,{},depth);
            const bool previousDepth=outlineDepthTested_;
            outlineDepthTested_=mask.depthTested;outlineDepthSerial_=depthSerial;
            const auto previousKind=outlineKind_;
            outlineKind_=mask.kind;
            bool painted=true;
            if(mask.kind==Kind::None)outlineOverlay_.Hide();
            else if(!outlineOverlay_.Draw(owner_,mask)){outlineOverlay_.Hide();outlineKind_=Kind::None;painted=false;}
            outlineSelection_=*group;outlineInputSelection_=selectedHandles_;outlineMetadataRevision_=outliner_.MetadataRevision();
            outlineIdentity_=scene_.IdentityV1();outlineRevision_=scene_.Revision();
            outlineFrame_=frame;outlineCacheValid_=painted;
            if((!sameSelection||previousKind!=outlineKind_)&&outlineKind_==Kind::Bounds&&!Dragging())
                Status(L"Dashed selection bounds: mesh contour exceeds its budget or requires deformation.");
            else if((!sameSelection||previousDepth!=outlineDepthTested_)&&!Dragging()&&outlineKind_==Kind::Silhouette)
                Status(outlineDepthTested_?L"Selection outline uses rendered scene depth. J toggles X-ray.":L"X-ray selection outline (depth not available or disabled).");
        }catch(const std::bad_alloc&){outlineOverlay_.Hide();outlineCacheValid_=false;}
    }
    void Annotate(){
        if(!annotations_)return;
        uiaReady_=AnnotateEditorAutomation(GetDlgItem(dialog_,IDC_EDITOR_STATUS),L"Editor status",ROLE_SYSTEM_STATICTEXT);
        for(const auto& item:accessible_){
            const auto child=GetDlgItem(dialog_,item.id);
            annotations_->SetHwndPropStr(child,static_cast<DWORD>(OBJID_CLIENT),CHILDID_SELF,kAccName,item.name);
            if(!AnnotateEditorAutomation(child,item.name,item.role))uiaReady_=false;
        }
    }
    void ClearAnnotations(){
        if(!annotations_||!dialog_)return;
        const MSAAPROPID props[]={kAccName};
        for(const auto& item:accessible_)
            annotations_->ClearHwndProps(GetDlgItem(dialog_,item.id),static_cast<DWORD>(OBJID_CLIENT),CHILDID_SELF,props,1);
    }


    void Status(const wchar_t* text){
        if(dockParent_){
            try{
                if(sessionEvents_.empty()||sessionEvents_.back()!=text){
                    if(sessionEvents_.size()==64)sessionEvents_.erase(sessionEvents_.begin());
                    sessionEvents_.emplace_back(text);++eventSerial_;
                }
            }catch(const std::bad_alloc&){}
            PostMessageW(dockParent_,WM_APP+100,0,0);
        }
        SetDlgItemTextW(dialog_,IDC_EDITOR_STATUS,text);
        NotifyWinEvent(EVENT_OBJECT_NAMECHANGE,GetDlgItem(dialog_,IDC_EDITOR_STATUS),OBJID_CLIENT,CHILDID_SELF);
        NotifyEditorStatusAutomation(GetDlgItem(dialog_,IDC_EDITOR_STATUS));
    }
    void Changed(){
        // A queued mouse-down belongs to the selection/tool it occurred on.
        // UI-only edits do not invalidate a rendered frame or force a draw,
        // but must prevent an old press from acting on a new gizmo.
        ++interactionRevision_;
        // Changing a tool, selection or hierarchy metadata does not change
        // the rendered scene. Reuse its exact completed camera/scene stamp.
        const auto displayed=presented_.Displayed();
        RECT extent{};
        const bool sameImage=presentationRequired_&&displayed&&owner_&&GetClientRect(owner_,&extent)&&
            displayed->frame.viewport.width==extent.right&&displayed->frame.viewport.height==extent.bottom&&
            presented_.Matches(scene_,displayed->frame,displayPolicyRevision_);
        if(sameImage)UpdateViewportOverlay(displayed->frame);
        else {dirty_=true;if(owner_)InvalidateRect(owner_,nullptr,FALSE);}
        // No toolbar/layout messages per raw mouse sample; the commit/cancel
        // refreshes controls once, and the renderer consumes the latest scene.
        if(dockParent_&&!Dragging())PostMessageW(dockParent_,WM_APP+100,0,0);
    }
    static void Number(HWND hwnd,int id,float value) {
        const auto text=editor_number::Format(value);
        SetDlgItemTextW(hwnd,id,text.data());
    }
    static bool ReadNumber(HWND hwnd,int id,float& value) {
        const HWND edit=GetDlgItem(hwnd,id);
        const int length=GetWindowTextLengthW(edit);
        if(length<=0||length>=48)return false;
        wchar_t text[48]{};
        if(GetWindowTextW(edit,text,48)!=length)return false;
        const auto parsed=editor_number::Parse(std::wstring_view(text,static_cast<std::size_t>(length)));
        if(!parsed)return false;
        value=*parsed;return true;
    }
    static constexpr int fields[]={IDC_EDITOR_X,IDC_EDITOR_Y,IDC_EDITOR_Z,IDC_EDITOR_RED,
        IDC_EDITOR_GREEN,IDC_EDITOR_BLUE,IDC_EDITOR_METALLIC,IDC_EDITOR_ROUGHNESS};
    static constexpr int rotationFields[]={IDC_EDITOR_ROT_X,IDC_EDITOR_ROT_Y,IDC_EDITOR_ROT_Z};
    static constexpr int scaleFields[]={IDC_EDITOR_SCALE_X,IDC_EDITOR_SCALE_Y,IDC_EDITOR_SCALE_Z};
    void ToggleEntityControls(bool enabled) {
        for(int id:rotationFields)EnableWindow(GetDlgItem(dialog_,id),FALSE);
        for(int id:scaleFields)EnableWindow(GetDlgItem(dialog_,id),FALSE);
        for(int id:fields)EnableWindow(GetDlgItem(dialog_,id),enabled);
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_APPLY),enabled);
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_DUPLICATE),enabled);
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_DELETE),enabled&&selected_&&
            (!outliner_.HasChildren(selected_->handle)||outliner_.Name(selected_->handle).starts_with(L"Assembly: ")));
    }
    void LoadEntity() {
        ++interactionRevision_;selected_.reset();selectedHandles_.clear();
        const LRESULT count=SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_GETSELCOUNT,0,0);
        const LRESULT caret=SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_GETCARETINDEX,0,0);
        if(count>static_cast<LRESULT>(kEditorGroupLimit)){
            ToggleEntityControls(false);for(int id:{IDC_EDITOR_NAME,IDC_EDITOR_RENAME,IDC_EDITOR_PARENT,IDC_EDITOR_UNPARENT,IDC_EDITOR_EXPAND})EnableWindow(GetDlgItem(dialog_,id),FALSE);Status(L"Reduce selection to at most 128 entities.");return;
        }
        if(count>0){
            std::array<int,kEditorGroupLimit> rows{};
            const LRESULT actual=SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_GETSELITEMS,count,reinterpret_cast<LPARAM>(rows.data()));
            for(LRESULT i=0;i<actual;++i)if(rows[i]>=0&&static_cast<std::size_t>(rows[i])<handles_.size()&&scene_.IsAlive(handles_[rows[i]]))
                selectedHandles_.push_back(handles_[rows[i]]);
            if(caret>=0&&static_cast<std::size_t>(caret)<handles_.size()&&
               std::find(selectedHandles_.begin(),selectedHandles_.end(),handles_[caret])!=selectedHandles_.end())
                selected_=ReadEntity(scene_,handles_[caret]);
            else if(!selectedHandles_.empty())selected_=ReadEntity(scene_,selectedHandles_.back());
        }
        const bool single=bool(selected_)&&selectedHandles_.size()==1;
        ToggleEntityControls(single);
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_DUPLICATE),!selectedHandles_.empty());
        const auto lifecycle=LifecycleSelection();
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_DELETE),lifecycle&&outliner_.CanRemoveGroup(scene_,*lifecycle));
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_NAME),single);
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_RENAME),single);
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_PARENT),selectedHandles_.size()>1);
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_UNPARENT),!selectedHandles_.empty());
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_EXPAND),bool(selected_));
        const auto label=single?std::wstring(outliner_.Name(selected_->handle)):std::wstring{};
        SetDlgItemTextW(dialog_,IDC_EDITOR_NAME,label.c_str());
        if(gizmoSpace_==ev::GizmoSpace::Parent&&(!selected_||!outliner_.ParentWorld(scene_,selected_->handle))){
            gizmoSpace_=ev::GizmoSpace::World;SetDlgItemTextW(dialog_,IDC_EDITOR_MODE_SPACE,L"X World");
        }
        if(dockParent_)InvalidateRect(GetDlgItem(dialog_,332),nullptr,FALSE);
        if(!selected_){Status(L"No live entity selected. Ctrl/Shift-click to add selections.");return;}
        const auto values=ReadEdit(*selected_);
        for(unsigned i=0;i<3;++i) {
            Number(dialog_,fields[i],values.translation[i]);
            Number(dialog_,fields[i+3],values.material.color[i]);
        }
        const auto trs=transform_details::Read(selected_->world);
        for(int i=0;i<3;++i){
            EnableWindow(GetDlgItem(dialog_,rotationFields[i]),single&&bool(trs));
            EnableWindow(GetDlgItem(dialog_,scaleFields[i]),single&&bool(trs));
            if(trs){Number(dialog_,rotationFields[i],trs->rotation[i]);Number(dialog_,scaleFields[i],trs->scale[i]);}
            else{SetDlgItemTextW(dialog_,rotationFields[i],L"Affine");SetDlgItemTextW(dialog_,scaleFields[i],L"Affine");}
        }
        Number(dialog_,IDC_EDITOR_METALLIC,values.material.metallic);
        Number(dialog_,IDC_EDITOR_ROUGHNESS,values.material.roughness);
        if(selectedHandles_.size()>1){
            const auto text=std::to_wstring(selectedHandles_.size())+L" entities selected. Gizmos operate as a group around the primary entity.";
            Status(text.c_str());
        }else if(!trs)Status(L"Non-TRS affine matrix: rotation/scale locked to preserve shear. Position remains editable.");
        else Status(selected_->mesh->material?L"Authored material factors; edits are in memory.":L"Legacy RGB edit replaces all vertex colors; edits are in memory.");
    }
    bool ReadViewportSnap(){
        float move=0,rotation=0,scale=0;
        if(!ReadNumber(dialog_,IDC_EDITOR_SNAP_MOVE,move)||!ReadNumber(dialog_,IDC_EDITOR_SNAP_ROTATE,rotation)||
           !ReadNumber(dialog_,IDC_EDITOR_SNAP_SCALE,scale)||move<0||move>10000||rotation<0||rotation>360||scale<0||scale>1){
            Status(L"Snap settings: move 0-10000, degrees 0-360, scale 0-1; zero disables.");return false;
        }
        gizmoSnap_={move,rotation,scale};if(move>0||rotation>0||scale>0)snapPreset_=gizmoSnap_;return true;
    }
    void WriteViewportSnap(){
        Number(dialog_,IDC_EDITOR_SNAP_MOVE,float(gizmoSnap_.translation));
        Number(dialog_,IDC_EDITOR_SNAP_ROTATE,float(gizmoSnap_.rotationDegrees));
        Number(dialog_,IDC_EDITOR_SNAP_SCALE,float(gizmoSnap_.scale));
    }
    void LoadSky(){
        sky_=ReadSky(scene_);
        CheckDlgButton(dialog_,IDC_EDITOR_ATMOSPHERE,sky_.atmosphereEnabled?BST_CHECKED:BST_UNCHECKED);
        Number(dialog_,IDC_EDITOR_GROUND,sky_.groundY);
        Number(dialog_,IDC_EDITOR_MIE,sky_.miePhase);
    }
    void LoadBakedSky(){
        const auto controls=black::editor::ReadBakedSkyControlsV1(scene_);
        CheckDlgButton(dialog_,IDC_EDITOR_BAKED_ENABLE,controls.enabled?BST_CHECKED:BST_UNCHECKED);
        Number(dialog_,IDC_EDITOR_BAKED_YAW,controls.cloudYawRadians);
        Number(dialog_,IDC_EDITOR_BAKED_WIND,controls.windRadiansPerSecond);
        Number(dialog_,IDC_EDITOR_BAKED_CONTRAST,controls.cloudContrast);
        Number(dialog_,IDC_EDITOR_BAKED_SHAPE,controls.shapeStrength);
    }
    void ReportBaked(black::editor::SkyEditResult value){
        using Result=black::editor::SkyEditResult;
        if(value==Result::applied){Changed();LoadBakedSky();Status(L"Baked sky profile updated in memory.");}
        else if(value==Result::unchanged)Status(L"No sky values changed.");
        else if(value==Result::invalid)Status(L"Invalid baked sky value or missing atlas. No changes were made.");
        else if(value==Result::external_change){LoadBakedSky();Status(L"Sky changed elsewhere; history reset. Reapply the edit.");}
        else Status(L"No sky edit in this history direction.");
    }
    void ApplyBakedSky(){
        auto controls=black::editor::ReadBakedSkyControlsV1(scene_);
        controls.enabled=IsDlgButtonChecked(dialog_,IDC_EDITOR_BAKED_ENABLE)==BST_CHECKED;
        if(!ReadNumber(dialog_,IDC_EDITOR_BAKED_YAW,controls.cloudYawRadians)||
           !ReadNumber(dialog_,IDC_EDITOR_BAKED_WIND,controls.windRadiansPerSecond)||
           !ReadNumber(dialog_,IDC_EDITOR_BAKED_CONTRAST,controls.cloudContrast)||
           !ReadNumber(dialog_,IDC_EDITOR_BAKED_SHAPE,controls.shapeStrength)){
            Status(L"Enter finite baked sky profile values.");return;
        }
        ReportBaked(bakedHistory_.Apply(controls));
    }
    void Refresh(std::optional<EntityHandle> preferred={}) {
        if(refreshing_)return;
        if(!outliner_.Sync(scene_)){Status(L"Outliner refresh could not allocate metadata.");return;}
        std::vector<EditorOutlinerV1::Row> rows;
        try {rows=outliner_.Rows(filter_,preferences_.objectTags,sortTags_);}catch(const std::bad_alloc&){Status(L"Outliner search budget unavailable.");return;}
        const bool first=handles_.empty()&&filter_.empty();
        if(!preferred&&selected_)preferred=selected_->handle;
        auto wanted=selectedHandles_;
        if(preferred&&std::find(wanted.begin(),wanted.end(),*preferred)==wanted.end())wanted={*preferred};
        // Reserve mapping before destroying the previous list and redraw
        // once, not once per each of the thousands of Horizon object rows.
        std::vector<PaintedRow> nextPaint;
        try{
            handles_.reserve(rows.size());
            if(dockParent_){
                nextPaint.reserve(rows.size());
                for(const auto& e:rows){
                    const auto name=outliner_.Name(e.handle);const auto mesh=scene_.GetMesh(e.handle);
                    std::wstring_view source;
                    if(auto id=catalog_.Resolve(mesh);id&&*id<sourcePaths_.size())source=sourcePaths_[*id];
                    const bool skinned=mesh&&(!mesh->jointIndices.empty()||!mesh->jointIndices1.empty());
                    const auto kind=outliner_kind::Classify(source,name,e.hasChildren,skinned);
                    PaintedRow row;row.title=std::wstring(name)+L" ["+std::to_wstring(e.handle.index)+L"]";
                    row.nativeText=e.label+L" ("+outliner_kind::Label(kind)+L")";row.kind=kind;row.depth=e.depth;row.branch=e.hasChildren;row.expanded=e.expanded;
                    if(preferences_.objectTags){const auto& tags=outliner_.Tags(e.handle);row.custom=tags.icon;row.hidden=!VisibleInViewport(e.handle);
                        if(!tags.tags.empty()){const auto text=object_tags::JoinTags(tags);row.title+=L"  #"+text;row.nativeText+=L" tags: "+text;}
                        if(row.hidden){row.title=L"[hidden] "+row.title;row.nativeText+=L" (hidden in viewport)";}
                    }
                    nextPaint.push_back(std::move(row));
                }
            }
        }catch(const std::bad_alloc&){Status(L"Outliner row budget unavailable; previous list kept.");return;}
        const HWND list=GetDlgItem(dialog_,IDC_EDITOR_ENTITIES);
        SendMessageW(list,WM_SETREDRAW,FALSE,0);
        struct ResumeRedraw{HWND list;~ResumeRedraw(){SendMessageW(list,WM_SETREDRAW,TRUE,0);InvalidateRect(list,nullptr,TRUE);}} resume{list};
        handles_.clear();paintedRows_.clear();
        SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_RESETCONTENT,0,0);
        int target=-1;unsigned maxWidth=0;
        for(const auto& e:rows){
            const auto& nativeText=dockParent_?nextPaint[handles_.size()].nativeText:e.label;
            const auto row=SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(nativeText.c_str()));
            if(row==LB_ERR||row==LB_ERRSPACE)break;
            if(preferred&&*preferred==e.handle)target=static_cast<int>(row);
            if(std::find(wanted.begin(),wanted.end(),e.handle)!=wanted.end())
                SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETSEL,TRUE,row);
            handles_.push_back(e.handle);maxWidth=(std::max)(maxWidth,static_cast<unsigned>(e.label.size())*9);
        }
        if(dockParent_){nextPaint.resize(handles_.size());paintedRows_.swap(nextPaint);}
        SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETHORIZONTALEXTENT,maxWidth,0);
        if(first&&wanted.empty()&&!handles_.empty()){SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETSEL,TRUE,0);target=0;}
        if(target>=0)RevealOutlinerRow(static_cast<std::size_t>(target));
        SyncOutlinerScroll();LoadEntity();LoadSky();LoadBakedSky();
        if(handles_.size()!=rows.size())Status(L"Outliner display allocation incomplete; refresh to retry.");
        else if(scene_.Size()>EditorOutlinerV1::kMaxNodes)Status(L"Outliner limited to first 4096 entities.");
        UpdateEntityHistoryControls();
    }
    void SearchOutliner(){
        if(refreshing_||Dragging())return;
        wchar_t value[97]{};GetDlgItemTextW(dialog_,IDC_EDITOR_SEARCH,value,97);
        filter_=value;Refresh();
    }
    void ShowTagMenu(){
        if(!preferences_.objectTags||!dockParent_||Dragging()||DocumentBusy())return;
        const EntityHandle target=selected_&&selectedHandles_.size()==1?selected_->handle:EntityHandle{};
        const auto observed=ObserveCommand(target);
        HMENU menu=CreatePopupMenu();if(!menu)return;
        AppendMenuW(menu,MF_STRING|(selected_&&selectedHandles_.size()==1?MF_ENABLED:MF_GRAYED),1,L"Edit selected object's tags and icon...");
        AppendMenuW(menu,MF_STRING|(sortTags_?MF_CHECKED:MF_UNCHECKED),2,L"Sort siblings by tags");
        AppendMenuW(menu,MF_STRING|MF_GRAYED,3,L"Search matches names and tags");
        RECT anchor{};GetWindowRect(GetDlgItem(dialog_,IDC_EDITOR_TAGS),&anchor);
        const auto command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_LEFTALIGN|TPM_TOPALIGN|TPM_NONOTIFY,anchor.left,anchor.bottom,0,dialog_,nullptr);DestroyMenu(menu);
        if(!command)return;
        if(!AcceptCommand(observed,target)){Status(L"Editor changed while the tag menu was open.");return;}
        if(command==2){sortTags_=!sortTags_;Refresh();return;}
        if(command!=1||!target||!selected_||selected_->handle!=target||selectedHandles_.size()!=1)return;
        try{
            const auto handle=target;auto data=outliner_.Tags(handle);
            auto automatic=editor_icons::Icon::Cube;
            if(auto it=std::find(handles_.begin(),handles_.end(),handle);it!=handles_.end()&&std::size_t(it-handles_.begin())<paintedRows_.size())automatic=KindIcon(paintedRows_[std::size_t(it-handles_.begin())].kind);
            if(!object_tags::ShowTagDialog(instance_,dialog_,data,automatic))return;
            if(!AcceptCommand(observed,handle)){Status(L"Object changed during tag editing; draft discarded.");return;}
            if(!SetObjectTags(handle,data)){Status(L"Invalid or stale tag metadata; object unchanged.");return;}
            Status(L"Object organization updated. Save As preserves tags and icons.");
        }catch(const std::bad_alloc&){Status(L"Tag metadata budget unavailable.");}
    }
    void RenameSelected(){
        if(Dragging()||!selected_||selectedHandles_.size()!=1)return;
        wchar_t value[97]{};GetDlgItemTextW(dialog_,IDC_EDITOR_NAME,value,97);
        std::wstring name=value;
        if(outliner_.Name(selected_->handle).starts_with(L"Assembly: ")&&!name.starts_with(L"Assembly: "))
            name=L"Assembly: "+name;
        if(name==L"Assembly: "||!outliner_.Rename(scene_,selected_->handle,name)){Status(L"Enter a nonempty name up to 96 characters.");return;}
        Refresh(selected_->handle);Changed();Status(L"Name updated in editor metadata; not saved to scene assets.");
    }
    void ParentSelected(bool unparent){
        if(Dragging()||!selected_)return;
        auto children=selectedHandles_;
        const auto parent=unparent?EntityHandle{}:selected_->handle;
        if(!unparent)children.erase(std::remove(children.begin(),children.end(),parent),children.end());
        if(!outliner_.SetParents(scene_,children,parent)){Status(L"Select children and the primary parent; cycles and stale entities are refused.");return;}
        Refresh(selected_->handle);Status(unparent?L"Unparented; world transforms preserved.":L"Parented under primary; children follow its gizmo transforms.");
        Changed();
    }
    void ToggleBranch(){
        if(Dragging()||!selected_)return;
        if(outliner_.ToggleExpanded(scene_,selected_->handle))Refresh(selected_->handle);
    }
    void UpdateEntityHistoryControls(){
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_UNDO_ENTITY),entityHistory_.CanUndo());
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_REDO_ENTITY),entityHistory_.CanRedo());
        if(dockParent_)PostMessageW(dockParent_,WM_APP+100,0,0);
    }
    bool SelectCreated() {
        const auto created=entityHistory_.LastCreatedGroup();
        if(created.empty()||!outliner_.Sync(scene_))return false;
        bool metadata=true;
        for(const auto& entity:created)
            {metadata=outliner_.Rename(scene_,entity.handle,entity.name)&&metadata;if(entity.tags)metadata=outliner_.SetTags(scene_,entity.handle,*entity.tags)&&metadata;}
        for(const auto& entity:created)if(entity.parent){
            metadata=scene_.IsAlive(entity.parent)&&outliner_.SetParents(scene_,std::span{&entity.handle,1},entity.parent)&&metadata;
        }
        std::vector<EntityHandle> updatedSelection;updatedSelection.reserve(created.size());
        for(const auto& entity:created){
            outliner_.ExpandAncestors(scene_,entity.handle);updatedSelection.push_back(entity.handle);
        }
        selectedHandles_.swap(updatedSelection);
        filter_.clear();refreshing_=true;SetDlgItemTextW(dialog_,IDC_EDITOR_SEARCH,L"");refreshing_=false;
        Refresh(created.back().handle);
        return metadata;
    }
    void HistoryStep(bool undo){
        if(Dragging())return;
        if(!outliner_.Sync(scene_)){Status(L"Outliner refresh failed; no history change.");return;}
        const auto removing=entityHistory_.NextRemovalStates(undo);
        if(!removing.empty()){
            std::array<EntityHandle,kEditorGroupLimit> handles{};
            bool allAlive=true;
            for(std::size_t i=0;i<removing.size();++i){
                handles[i]=removing[i].handle;allAlive=allAlive&&scene_.IsAlive(handles[i]);
            }
            if(allAlive){
                if(!outliner_.CanRemoveGroup(scene_,std::span{handles}.first(removing.size()))){
                    Status(L"Select or unparent surviving children first; history will not orphan them.");return;
                }
                try {
                    std::vector<EntityLifecycleMetadata> metadata;metadata.reserve(removing.size());
                    for(auto h:std::span{handles}.first(removing.size()))
                        metadata.push_back({std::wstring(outliner_.Name(h)),outliner_.Parent(h),outliner_.Tags(h)});
                    if(!entityHistory_.UpdateRemovalMetadataGroup(undo,std::move(metadata))){
                        Status(L"History metadata unavailable.");return;
                    }
                }catch(const std::bad_alloc&){Status(L"Undo metadata budget unavailable.");return;}
            }
        }
        ReportEntityHistory(undo?entityHistory_.Undo(scene_):entityHistory_.Redo(scene_));
    }
    void ReportEntityHistory(EditorResult result){
        if(result==EditorResult::Applied){
            Changed();
            if(entityHistory_.LastCreated()){
                const bool metadata=SelectCreated();
                Status(metadata?L"Entities restored with shared assets and hierarchy names.":L"Entities restored; some outliner metadata could not be restored.");
            }else{Refresh();Status(L"Entity edit restored.");}
        }
        else if(result==EditorResult::Stale){Refresh();Status(L"Scene changed outside editor history; entity history was reset.");}
        else if(result==EditorResult::Unchanged)Status(L"No entity edit in this history direction.");
        else Status(L"Entity edit could not be restored.");
        UpdateEntityHistoryControls();
    }
    void Report(EditorResult result,bool sky=false) {
        switch(result){
        case EditorResult::Applied:Changed();if(sky)LoadSky();else LoadEntity();Status(L"Applied. Scene updated in memory.");break;
        case EditorResult::Unchanged:Status(L"No values changed.");break;
        case EditorResult::Stale:Status(L"Scene changed since selection. Reload values first.");break;
        case EditorResult::Budget:Status(L"Material edit exceeds the bounded copy budget; transform is still editable.");break;
        case EditorResult::Invalid:Status(L"Invalid values. No scene changes were made.");break;
        }
    }
    void Apply(){
        if(Dragging())return;
        if(!selected_||selectedHandles_.size()!=1){Status(L"Select one entity for numeric material and transform edits; group gizmos remain available.");return;}
        EntityEdit value{};
        for(unsigned i=0;i<3;++i)if(!ReadNumber(dialog_,fields[i],value.translation[i])||
                                      !ReadNumber(dialog_,fields[i+3],value.material.color[i])){
            Status(L"Enter finite numeric position and RGB values.");return;
        }
        if(!ReadNumber(dialog_,IDC_EDITOR_METALLIC,value.material.metallic)||
           !ReadNumber(dialog_,IDC_EDITOR_ROUGHNESS,value.material.roughness)){
            Status(L"Enter finite material factors.");return;
        }
        const auto before=*selected_;
        const auto prior=ReadEdit(before);
        auto trs=transform_details::Read(before.world);
        if(trs){
            for(int i=0;i<3;++i)if(!ReadNumber(dialog_,rotationFields[i],trs->rotation[i])||
                                   !ReadNumber(dialog_,scaleFields[i],trs->scale[i])){
                Status(L"Enter finite rotation degrees and nonzero scale values.");return;
            }
        }
        const auto target=transform_details::Candidate(before.world,value.translation,trs?&*trs:nullptr);
        if(!target){Status(L"Invalid transform: position, rotation or scale outside editor limits.");return;}

        const auto hierarchy=outliner_.TransformGroup(scene_,selectedHandles_);
        if(!hierarchy){Status(L"Hierarchy edit exceeds 128 entities or includes stale handles.");return;}
        if(hierarchy->size()>1&&target->values!=before.world.values){
            if(value.material!=prior.material){Status(L"Apply parent transform and material as separate edits.");return;}
            std::vector<EntityEditSnapshot> originals,after;
            try {
                originals.reserve(hierarchy->size());after.reserve(hierarchy->size());
                for(auto handle:*hierarchy){
                    auto state=ReadEntity(scene_,handle);if(!state){Status(L"Hierarchy changed; reload values.");return;}
                    if(handle==before.handle&&!SnapshotMatches(scene_,before)){Status(L"Selected transform changed; reload values.");return;}
                    originals.push_back(*state);
                    const auto candidate=handle==before.handle?target:transform_details::Descendant(before.world,*target,state->world);
                    if(!candidate){Status(L"Descendant transform exceeds editor limits; nothing changed.");return;}
                    state->world=*candidate;
                    after.push_back(*state);
                }
            }catch(const std::bad_alloc&){Status(L"Hierarchy edit budget exceeded.");return;}
            const auto groupResult=ApplyTransformBatch(scene_,scene_.IdentityV1(),originals,after);
            if(groupResult==EditorResult::Applied&&!entityHistory_.CommitGroup(scene_.IdentityV1(),originals,after)){
                ApplyTransformBatch(scene_,scene_.IdentityV1(),after,originals);Changed();Refresh(before.handle);
                Status(L"Undo record unavailable; hierarchy restored.");return;
            }
            Report(groupResult);UpdateEntityHistoryControls();return;
        }
        if(value.material!=prior.material&&catalog_.Valid()&&!document::MaterialEditFitsDocument(scene_,catalog_,before.handle)){
            Status(L"Material edit would exceed the saveable scene budget or has no source asset. Transform edits remain available.");return;
        }
        const auto result=ApplyEntityEdit(scene_,before,value,&*target);
        if(result==EditorResult::Applied){
            const auto after=ReadEntity(scene_,before.handle);
            if(!after||(!SameOwner(before.mesh,after->mesh)&&catalog_.Resolve(before.mesh)&&!catalog_.TrackDerived(before.mesh,after->mesh))||
               !entityHistory_.CommitGroup(scene_.IdentityV1(),std::span{&before,1},std::span{&*after,1})){
                // Do not leave an ordinary numeric edit without its promised undo.
                const bool restored=after&&SnapshotMatches(scene_,*after)&&
                    scene_.Update(before.handle,MeshInstance{before.mesh,before.world});
                Changed();Refresh(before.handle);UpdateEntityHistoryControls();
                Status(restored?L"Undo record unavailable; original entity restored.":L"Undo record unavailable; reload entity state.");
                return;
            }
        }
        Report(result);
        UpdateEntityHistoryControls();
    }
    void ApplySky(){
        SkyEdit value;
        value.atmosphereEnabled=IsDlgButtonChecked(dialog_,IDC_EDITOR_ATMOSPHERE)==BST_CHECKED;
        if(!ReadNumber(dialog_,IDC_EDITOR_GROUND,value.groundY)||!ReadNumber(dialog_,IDC_EDITOR_MIE,value.miePhase)){
            Status(L"Enter finite sky profile values.");return;
        }
        Report(ApplySkyEdit(scene_,sky_,value),true);
    }
    bool Save(bool background=true){
        if(DocumentBusy()){Status(L"Project operation already in progress.");return false;}
        if(embeddedCatalog_&&!document::IsProjectPath(activeDocumentPath_))return SaveAsPortableProject(background);
        if(activeDocumentPath_.empty())return SaveAs(background);
        if(background)return QueueDocumentSave(activeDocumentPath_,true);
        const bool saved=SaveCurrentDocument();
        Status(saved?L"Saved current editor scene. Original assets untouched.":L"Save could not be confirmed: file changed, locked, or unavailable. Use Save As; check any recovery file.");
        return saved;
    }
    bool SaveAsPortableProject(bool background=true){
        if(DocumentBusy()||Dragging())return false;
        const auto observed=ObserveCommand();
        const auto path=document::ChooseFile(dialog_,true,true);if(!path)return false;
        if(!AcceptCommand(observed)){Status(L"Editor changed during file selection. Retry Save As.");return false;}
        if(background)return document::IsProjectPath(*path)&&QueueDocumentSave(*path,false);
        const bool saved=document::IsProjectPath(*path)&&SaveDocument(*path);
        Status(saved?L"Saved portable project with embedded geometry and textures.":L"Portable project save refused: choose a new .beproject file; unsupported content or size limit.");
        return saved;
    }
    bool SaveAs(bool background=true){
        if(DocumentBusy()||Dragging())return false;
        try {
            const auto observed=ObserveCommand();
            const auto path=document::ChooseFile(dialog_,true,embeddedCatalog_||document::IsProjectPath(activeDocumentPath_));if(!path)return false;
            if(!AcceptCommand(observed)){Status(L"Editor changed during file selection. Retry Save As.");return false;}
            if(background)return QueueDocumentSave(*path,false);
            const bool saved=SaveDocument(*path);
            Status(saved?L"Saved new editor scene. Original assets untouched.":L"Save refused: choose a new .bescene name; assets or edits may be unsupported.");
            return saved;
        }catch(const std::bad_alloc&){Status(L"Save budget unavailable.");return false;}
    }
    void OpenDocument(){
        if(DocumentBusy()){Status(L"Wait for the background project operation before opening another scene.");return;}
        if(Dragging())return;
        try {
            const auto observed=ObserveCommand();
            const auto path=document::ChooseFile(dialog_,false);if(!path)return;
            if(!AcceptCommand(observed)){Status(L"Editor changed during file selection. Retry Open.");return;}
            if(HasUnsavedEdits()&&MessageBoxW(dialog_,L"Open replaces the current preview and clears undo history. Unsaved edits are discarded. Continue?",L"Open editor scene",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return;
            if(!AcceptCommand(observed)){Status(L"Editor changed during confirmation. Retry Open.");return;}
            if(!QueueDocumentLoad(*path))Status(L"Open refused: project operation already running or incompatible scene.");
        }catch(const std::bad_alloc&){Status(L"Open budget unavailable.");}
    }
    std::optional<std::vector<EntityHandle>> LifecycleSelection()const{
        try{
            std::vector<EntityHandle> result=selectedHandles_;
            for(auto root:selectedHandles_)if(outliner_.Name(root).starts_with(L"Assembly: ")){
                auto parts=outliner_.TransformGroup(scene_,std::span{&root,1});if(!parts)return {};
                for(auto h:*parts)if(std::find(result.begin(),result.end(),h)==result.end()){
                    if(result.size()>=kEditorGroupLimit)return {};result.push_back(h);
                }
            }
            return result;
        }catch(const std::bad_alloc&){return {};}
    }
    void Duplicate() {
        if(Dragging()||!selected_||selectedHandles_.empty()){Status(L"Select entities to duplicate.");return;}
        if(!outliner_.Sync(scene_)){Status(L"Outliner refresh failed.");return;}
        const auto group=LifecycleSelection();
        if(!group||scene_.Size()>EditorOutlinerV1::kMaxNodes-group->size()){Status(L"Outliner entity limit reached.");return;}
        try {
            std::vector<EntityEditSnapshot> sources;std::vector<EntityLifecycleMetadata> metadata;
            sources.reserve(group->size());metadata.reserve(group->size());
            for(auto handle:*group){
                const auto source=ReadEntity(scene_,handle);
                if(!source||(handle==selected_->handle&&!SnapshotMatches(scene_,*selected_))){Status(L"Selection changed. Refresh first.");return;}
                auto name=std::wstring(outliner_.Name(handle));
                if(name.size()>91){
                    name.resize(91);
                    if constexpr(sizeof(wchar_t)==2)if(!name.empty()&&name.back()>=0xd800&&name.back()<=0xdbff)name.pop_back();
                }
                name+=L" Copy";
                sources.push_back(*source);metadata.push_back({std::move(name),outliner_.Parent(handle),outliner_.Tags(handle)});
            }
            std::array<EntityHandle,kEditorGroupLimit> created{};
            const auto result=entityHistory_.DuplicateGroup(scene_,sources,std::move(metadata),std::span{created}.first(sources.size()));
            if(result!=EditorResult::Applied){Report(result);return;}
            Changed();
            const bool restored=SelectCreated();
            Status(restored?L"Selection duplicated using shared assets. Ctrl+Z undoes the entire group.":L"Duplicates created; outliner metadata needs refresh.");
        }catch(const std::bad_alloc&){Status(L"Duplicate metadata budget unavailable.");}
    }
    void DeleteSelected(){
        if(Dragging()||!selected_||selectedHandles_.empty()){Status(L"Select entities to delete.");return;}
        if(!outliner_.Sync(scene_)){Status(L"Outliner refresh failed.");return;}
        const auto group=LifecycleSelection();
        if(!group||!outliner_.CanRemoveGroup(scene_,*group)){
            Status(L"Select all children explicitly or unparent them first; deletion will not orphan them.");return;
        }
        try {
            std::vector<EntityEditSnapshot> sources;std::vector<EntityLifecycleMetadata> metadata;
            sources.reserve(group->size());metadata.reserve(group->size());
            for(auto handle:*group){
                const auto source=ReadEntity(scene_,handle);
                if(!source||(handle==selected_->handle&&!SnapshotMatches(scene_,*selected_))){Status(L"Selection changed. Refresh first.");return;}
                sources.push_back(*source);metadata.push_back({std::wstring(outliner_.Name(handle)),outliner_.Parent(handle),outliner_.Tags(handle)});
            }
            const auto result=entityHistory_.DeleteGroup(scene_,sources,std::move(metadata));
            if(result!=EditorResult::Applied){Report(result);return;}
            Changed();Refresh();Status(L"Deleted selected entities in memory. Ctrl+Z restores the entire group.");
        }catch(const std::bad_alloc&){Status(L"Delete metadata budget unavailable.");}
    }
    static INT_PTR CALLBACK DialogProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        auto* self=reinterpret_cast<SceneEditorWindow*>(GetWindowLongPtrW(hwnd,DWLP_USER));
        if(msg==WM_INITDIALOG){
            self=reinterpret_cast<SceneEditorWindow*>(lp);
            if(!self)return FALSE;
            SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(self));
            self->dialog_=hwnd;SendDlgItemMessageW(hwnd,IDC_EDITOR_NAME,EM_SETLIMITTEXT,96,0);SendDlgItemMessageW(hwnd,IDC_EDITOR_SEARCH,EM_SETLIMITTEXT,96,0);self->WriteViewportSnap();self->Annotate();if(self->dockParent_)self->PrepareDock();self->Refresh();return TRUE;
        }
        if(msg==WM_MEASUREITEM&&wp==IDC_EDITOR_ENTITIES&&lp){
            reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight=editor_icons::Px(hwnd,20);return TRUE;
        }
        if(!self)return FALSE;
        switch(msg){
        case WM_TIMER:
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
            if(wp==kExternalIntelligenceTimer){self->PollExternalIntelligence();return TRUE;}
#endif
            if(wp==kLoadTimer){self->PollLoadJob();return TRUE;}if(wp==kSaveTimer){self->PollSaveJob();return TRUE;}if(wp==kRecoveryTimer){self->RecoveryTimer();return TRUE;}break;
        case WM_DPICHANGED_AFTERPARENT:
            if(self->dockParent_){self->SetDockDpi(GetDpiForWindow(hwnd));self->ReflowDock();return TRUE;}
            break;
        case WM_CTLCOLORDLG:case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:
            if(self->dockParent_)return editor_theme::Color(msg,reinterpret_cast<HDC>(wp),reinterpret_cast<HWND>(lp));
            break;
        case WM_PAINT:if(self->dockParent_){PAINTSTRUCT paint{};const auto dc=BeginPaint(hwnd,&paint);self->PaintDock(dc);EndPaint(hwnd,&paint);return TRUE;}break;
        case WM_DRAWITEM:
            if(self->dockParent_&&lp){
                const auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);
                if(self->DrawOutliner(item)||self->DrawDockButton(item))return TRUE;
                return editor_theme::Draw(item)?TRUE:FALSE;
            }
            break;
        case WM_VSCROLL:if(self->dockParent_){if(reinterpret_cast<HWND>(lp)==GetDlgItem(hwnd,IDC_EDITOR_OUTLINER_SCROLL)){self->ScrollOutliner(wp);return TRUE;}if(lp==0){self->ScrollDock(wp);return TRUE;}}break;
        case WM_COMMAND:
            switch(LOWORD(wp)){
            case IDC_EDITOR_DETAIL_TAB:self->DockPage(false);return TRUE;
            case IDC_EDITOR_ENV_TAB:self->DockPage(true);return TRUE;
            case IDC_EDITOR_ENTITIES:if(HIWORD(wp)==LBN_SELCHANGE){self->LoadEntity();self->Changed();}else if(HIWORD(wp)==LBN_DBLCLK)self->ToggleBranch();return TRUE;
            case IDC_EDITOR_MODE_SELECT:self->ViewportKey('Q',false);return TRUE;
            case IDC_EDITOR_MODE_TRANSLATE:self->ViewportKey('W',false);return TRUE;
            case IDC_EDITOR_MODE_ROTATE:self->ViewportKey('E',false);return TRUE;
            case IDC_EDITOR_MODE_SCALE:self->ViewportKey('R',false);return TRUE;
            case IDC_EDITOR_MODE_SPACE:self->ViewportKey('X',false);return TRUE;
            case IDC_EDITOR_SEARCH:if(HIWORD(wp)==EN_CHANGE)self->SearchOutliner();return TRUE;
            case IDC_EDITOR_TAGS:self->ShowTagMenu();return TRUE;
            case IDC_EDITOR_RENAME:self->RenameSelected();return TRUE;
            case IDC_EDITOR_PARENT:self->ParentSelected(false);return TRUE;
            case IDC_EDITOR_UNPARENT:self->ParentSelected(true);return TRUE;
            case IDC_EDITOR_EXPAND:self->ToggleBranch();return TRUE;
            case IDC_EDITOR_REFRESH:self->Refresh();return TRUE;
            case IDC_EDITOR_RELOAD:self->LoadEntity();self->LoadSky();return TRUE;
            case IDC_EDITOR_APPLY:self->Apply();return TRUE;
            case IDC_EDITOR_APPLY_SKY:self->ApplySky();return TRUE;
            case IDC_EDITOR_APPLY_BAKED:self->ApplyBakedSky();return TRUE;
            case IDC_EDITOR_UNDO_BAKED:self->ReportBaked(self->bakedHistory_.Undo());return TRUE;
            case IDC_EDITOR_REDO_BAKED:self->ReportBaked(self->bakedHistory_.Redo());return TRUE;
            case IDC_EDITOR_UNDO_ENTITY:self->HistoryStep(true);return TRUE;
            case IDC_EDITOR_REDO_ENTITY:self->HistoryStep(false);return TRUE;
            case IDC_EDITOR_SAVE_PORTABLE:self->SaveAsPortableProject();return TRUE;
            case IDC_EDITOR_SAVE:self->Save();return TRUE;
            case IDC_EDITOR_SAVE_AS:self->SaveAs();return TRUE;
            case IDC_EDITOR_OPEN_DOCUMENT:self->OpenDocument();return TRUE;
            case IDC_EDITOR_DUPLICATE:self->Duplicate();return TRUE;
            case IDC_EDITOR_DELETE:self->DeleteSelected();return TRUE;
            case IDC_EDITOR_CLOSE:case IDCANCEL:if(self->dockParent_){self->EndViewportDrag(true);SetFocus(self->owner_);}else self->Close();return TRUE;
            default:break;
            }
            break;
        case WM_CLOSE:if(!self->dockParent_)self->Close();return TRUE;
        case WM_DESTROY:
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
            self->CancelExternalIntelligence(false);
#endif
            KillTimer(hwnd,kLoadTimer);KillTimer(hwnd,kSaveTimer);if(self->recoveryTimer_){KillTimer(hwnd,kRecoveryTimer);self->recoveryTimer_=false;}self->ClearAnnotations();if(IsWindow(self->dockTip_))DestroyWindow(self->dockTip_);self->dockTip_=nullptr;break;
        case WM_NCDESTROY:++self->documentCommandRevision_;self->dialog_=nullptr;SetWindowLongPtrW(hwnd,DWLP_USER,0);break;
        }
        return FALSE;
    }
};
} // namespace black::app
