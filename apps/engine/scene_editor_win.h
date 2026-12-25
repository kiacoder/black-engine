#pragma once
#include "scene_editor_model.h"
#include "scene_editor_resource.h"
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
#include <string>
#include <vector>

namespace black::app {
class SceneEditorWindow {
public:
    SceneEditorWindow(HINSTANCE instance,HWND owner,Scene& scene,bool& dirty)
        :instance_(instance),owner_(owner),scene_(scene),dirty_(dirty),bakedHistory_(scene){}
    ~SceneEditorWindow(){Close();annotations_.Reset();if(comInitialized_)CoUninitialize();}
    SceneEditorWindow(const SceneEditorWindow&)=delete;
    SceneEditorWindow& operator=(const SceneEditorWindow&)=delete;
    HWND Handle()const{return dialog_;}
    bool Open(bool visible=true) {
        if(!dialog_&&!annotations_) {
            if(!comInitialized_) {
                const HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
                comInitialized_=SUCCEEDED(hr);
            }
            CoCreateInstance(__uuidof(CAccPropServices),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(annotations_.GetAddressOf()));
        }
        if(!dialog_)dialog_=CreateDialogParamW(instance_,MAKEINTRESOURCEW(IDD_SCENE_EDITOR),owner_,
            DialogProc,reinterpret_cast<LPARAM>(this));
        if(!dialog_)return false;
        if(visible){ShowWindow(dialog_,SW_SHOW);SetForegroundWindow(dialog_);}
        return true;
    }
    void Close(){if(dialog_){ClearAnnotations();DestroyWindow(dialog_);}}
    bool HandleMessage(MSG& message)const {
        return dialog_&&(message.hwnd==dialog_||IsChild(dialog_,message.hwnd))&&IsDialogMessageW(dialog_,&message);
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
                (!IsWindowVisible(dialog_)||!item.focusable||(state.lVal&STATE_SYSTEM_FOCUSABLE)!=0);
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
        SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETCURSEL,row,0);
        SendMessageW(dialog_,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_ENTITIES,LBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(GetDlgItem(dialog_,IDC_EDITOR_ENTITIES)));
    }
private:
    HINSTANCE instance_{};
    HWND owner_{},dialog_{};
    Scene& scene_;
    bool& dirty_;
    std::vector<EntityHandle> handles_;
    std::optional<EntityEditSnapshot> selected_;
    SkyEdit sky_{};
    black::editor::BakedSkyEditHistoryV1 bakedHistory_;
    Microsoft::WRL::ComPtr<IAccPropServices> annotations_;
    // Windows SDK oleacc.h PROPID_ACC_NAME; local constexpr avoids an
    // unresolved extern in SDKs that do not export this GUID from uuid.lib.
    static constexpr MSAAPROPID kAccName={0x608d3df8,0x8128,0x4aa7,{0xa4,0x28,0xf5,0x5e,0x49,0x26,0x72,0x91}};
    bool comInitialized_=false;
    bool uiaReady_=false;
    struct AccessInfo {int id;const wchar_t* name;long role;bool focusable;};
    static constexpr AccessInfo accessible_[]={
        {IDC_EDITOR_ENTITIES,L"Scene entities",ROLE_SYSTEM_LIST,true},
        {IDC_EDITOR_REFRESH,L"Refresh scene",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_DUPLICATE,L"Duplicate entity",ROLE_SYSTEM_PUSHBUTTON,true},
        {IDC_EDITOR_X,L"Position X",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_Y,L"Position Y",ROLE_SYSTEM_TEXT,true},
        {IDC_EDITOR_Z,L"Position Z",ROLE_SYSTEM_TEXT,true},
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
        {IDC_EDITOR_CLOSE,L"Close editor",ROLE_SYSTEM_PUSHBUTTON,true},
    };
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
        SetDlgItemTextW(dialog_,IDC_EDITOR_STATUS,text);
        NotifyWinEvent(EVENT_OBJECT_NAMECHANGE,GetDlgItem(dialog_,IDC_EDITOR_STATUS),OBJID_CLIENT,CHILDID_SELF);
        NotifyEditorStatusAutomation(GetDlgItem(dialog_,IDC_EDITOR_STATUS));
    }
    void Changed(){
        dirty_=true;
        if(owner_)InvalidateRect(owner_,nullptr,FALSE);
    }
    static void Number(HWND hwnd,int id,float value) {
        wchar_t text[48]{};
        swprintf_s(text,L"%.9g",static_cast<double>(value));
        SetDlgItemTextW(hwnd,id,text);
    }
    static bool ReadNumber(HWND hwnd,int id,float& value) {
        const HWND edit=GetDlgItem(hwnd,id);
        const int length=GetWindowTextLengthW(edit);
        if(length<=0||length>=48)return false;
        wchar_t text[48]{};
        if(GetWindowTextW(edit,text,48)!=length)return false;
        wchar_t* end=nullptr;
        const float parsed=std::wcstof(text,&end);
        if(end==text||!end||*end||!std::isfinite(parsed))return false;
        value=parsed;return true;
    }
    static constexpr int fields[]={IDC_EDITOR_X,IDC_EDITOR_Y,IDC_EDITOR_Z,IDC_EDITOR_RED,
        IDC_EDITOR_GREEN,IDC_EDITOR_BLUE,IDC_EDITOR_METALLIC,IDC_EDITOR_ROUGHNESS};
    void ToggleEntityControls(bool enabled) {
        for(int id:fields)EnableWindow(GetDlgItem(dialog_,id),enabled);
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_APPLY),enabled);
        EnableWindow(GetDlgItem(dialog_,IDC_EDITOR_DUPLICATE),enabled);
    }
    void LoadEntity() {
        const LRESULT row=SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_GETCURSEL,0,0);
        selected_.reset();
        if(row>=0&&static_cast<std::size_t>(row)<handles_.size())
            selected_=ReadEntity(scene_,handles_[static_cast<std::size_t>(row)]);
        ToggleEntityControls(bool(selected_));
        if(!selected_){Status(L"No live entity selected. Refresh the scene.");return;}
        const auto values=ReadEdit(*selected_);
        for(unsigned i=0;i<3;++i) {
            Number(dialog_,fields[i],values.translation[i]);
            Number(dialog_,fields[i+3],values.material.color[i]);
        }
        Number(dialog_,IDC_EDITOR_METALLIC,values.material.metallic);
        Number(dialog_,IDC_EDITOR_ROUGHNESS,values.material.roughness);
        Status(selected_->mesh->material?L"Authored material factors; edits are in memory.":L"Legacy RGB edit replaces all vertex colors; edits are in memory.");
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
        if(!preferred&&selected_)preferred=selected_->handle;
        handles_.clear();
        SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_RESETCONTENT,0,0);
        int target=-1;
        const auto entities=scene_.Enumerate();
        for(const auto& e:entities){
            if(handles_.size()==4096)break;
            wchar_t label[96]{};
            swprintf_s(label,L"Entity %u:%u (%zu vertices)",e.handle.index,e.handle.generation,
                       e.instance.mesh?e.instance.mesh->vertices.size():0);
            const auto row=SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
            if(row==LB_ERR||row==LB_ERRSPACE)break;
            if(preferred&&*preferred==e.handle)target=static_cast<int>(row);
            handles_.push_back(e.handle);
        }
        if(!handles_.empty())SendDlgItemMessageW(dialog_,IDC_EDITOR_ENTITIES,LB_SETCURSEL,
                                               target>=0?target:0,0);
        LoadEntity();LoadSky();LoadBakedSky();
        if(entities.size()>handles_.size())Status(L"Scene list limited to first 4096 entities.");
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
        if(!selected_){Status(L"Choose a live entity first.");return;}
        EntityEdit value{};
        for(unsigned i=0;i<3;++i)if(!ReadNumber(dialog_,fields[i],value.translation[i])||
                                      !ReadNumber(dialog_,fields[i+3],value.material.color[i])){
            Status(L"Enter finite numeric position and RGB values.");return;
        }
        if(!ReadNumber(dialog_,IDC_EDITOR_METALLIC,value.material.metallic)||
           !ReadNumber(dialog_,IDC_EDITOR_ROUGHNESS,value.material.roughness)){
            Status(L"Enter finite material factors.");return;
        }
        Report(ApplyEntityEdit(scene_,*selected_,value));
    }
    void ApplySky(){
        SkyEdit value;
        value.atmosphereEnabled=IsDlgButtonChecked(dialog_,IDC_EDITOR_ATMOSPHERE)==BST_CHECKED;
        if(!ReadNumber(dialog_,IDC_EDITOR_GROUND,value.groundY)||!ReadNumber(dialog_,IDC_EDITOR_MIE,value.miePhase)){
            Status(L"Enter finite sky profile values.");return;
        }
        Report(ApplySkyEdit(scene_,sky_,value),true);
    }
    void Duplicate() {
        if(!selected_)return;
        const auto current=ReadEntity(scene_,selected_->handle);
        if(!current||!SameOwner(current->mesh,selected_->mesh)||current->world.values!=selected_->world.values){
            Status(L"Scene changed. Reload values first.");return;
        }
        auto world=current->world;world.at(3,0)+=0.5f;
        const auto created=scene_.Add(MeshInstance{current->mesh,world});
        if(!created){Status(L"Scene rejected duplicate.");return;}
        scene_.SetBlackMeshLodEnabled(created,scene_.IsBlackMeshLodEnabled(current->handle));
        Changed();Refresh(created);Status(L"Duplicated selected entity using shared assets.");
    }
    static INT_PTR CALLBACK DialogProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        auto* self=reinterpret_cast<SceneEditorWindow*>(GetWindowLongPtrW(hwnd,DWLP_USER));
        if(msg==WM_INITDIALOG){
            self=reinterpret_cast<SceneEditorWindow*>(lp);
            if(!self)return FALSE;
            SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(self));
            self->dialog_=hwnd;self->Annotate();self->Refresh();return TRUE;
        }
        if(!self)return FALSE;
        switch(msg){
        case WM_COMMAND:
            switch(LOWORD(wp)){
            case IDC_EDITOR_ENTITIES:if(HIWORD(wp)==LBN_SELCHANGE)self->LoadEntity();return TRUE;
            case IDC_EDITOR_REFRESH:self->Refresh();return TRUE;
            case IDC_EDITOR_RELOAD:self->LoadEntity();self->LoadSky();return TRUE;
            case IDC_EDITOR_APPLY:self->Apply();return TRUE;
            case IDC_EDITOR_APPLY_SKY:self->ApplySky();return TRUE;
            case IDC_EDITOR_APPLY_BAKED:self->ApplyBakedSky();return TRUE;
            case IDC_EDITOR_UNDO_BAKED:self->ReportBaked(self->bakedHistory_.Undo());return TRUE;
            case IDC_EDITOR_REDO_BAKED:self->ReportBaked(self->bakedHistory_.Redo());return TRUE;
            case IDC_EDITOR_DUPLICATE:self->Duplicate();return TRUE;
            case IDC_EDITOR_CLOSE:case IDCANCEL:self->Close();return TRUE;
            default:break;
            }
            break;
        case WM_CLOSE:self->Close();return TRUE;
        case WM_DESTROY:self->ClearAnnotations();break;
        case WM_NCDESTROY:self->dialog_=nullptr;SetWindowLongPtrW(hwnd,DWLP_USER,0);break;
        }
        return FALSE;
    }
};
} // namespace black::app
