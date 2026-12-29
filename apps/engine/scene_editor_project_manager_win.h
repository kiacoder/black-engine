#pragma once
#include "scene_editor_win.h"

namespace black::app {
class ProjectManagerDialog {
    SceneEditorWindow& editor_;
    bool modal_=true;
    std::uint32_t Row(HWND h)const{
        const auto row=SendDlgItemMessageW(h,IDC_PROJECT_SCENE_LIST,LB_GETCURSEL,0,0);
        return row==LB_ERR?0:static_cast<std::uint32_t>(row+1);
    }
    static std::wstring Text(HWND h,int id){
        wchar_t value[97]{};GetDlgItemTextW(h,id,value,97);return value;
    }
    void Selection(HWND h){
        const auto* m=editor_.ProjectManifest();const auto id=Row(h);
        if(m&&m->Find(id))SetDlgItemTextW(h,IDC_PROJECT_SCENE_NAME,m->Find(id)->name.c_str());
    }
    void Refresh(HWND h,std::uint32_t selected=0){
        const auto* m=editor_.ProjectManifest();
        SendDlgItemMessageW(h,IDC_PROJECT_SCENE_LIST,LB_RESETCONTENT,0,0);
        EnableWindow(GetDlgItem(h,IDC_PROJECT_ENABLE),!m);
        for(int id:{IDC_PROJECT_SCENE_LIST,IDC_PROJECT_SCENE_NAME,IDC_PROJECT_ADD_SCENE,IDC_PROJECT_RENAME_SCENE,
            IDC_PROJECT_OPEN_SCENE,IDC_PROJECT_SET_STARTUP,IDC_PROJECT_NAME,IDC_PROJECT_RENAME})
            EnableWindow(GetDlgItem(h,id),m!=nullptr);
        if(!m){
            SetDlgItemTextW(h,IDC_PROJECT_STATUS,L"Single-scene snapshot. Enable a project to add and manage scenes.");
            return;
        }
        SetDlgItemTextW(h,IDC_PROJECT_NAME,m->name.c_str());
        for(const auto& scene:m->scenes){
            auto label=scene.name;
            if(scene.id==editor_.ActiveSceneId())label+=L"  [Active]";
            else if(!scene.bytes&&m->backing)label+=L"  [Deferred]";
            if(scene.id==m->startup)label+=L"  [Startup]";
            SendDlgItemMessageW(h,IDC_PROJECT_SCENE_LIST,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        }
        if(!m->Find(selected))selected=editor_.ActiveSceneId();
        SendDlgItemMessageW(h,IDC_PROJECT_SCENE_LIST,LB_SETCURSEL,selected-1,0);Selection(h);
        SetDlgItemTextW(h,IDC_PROJECT_STATUS,L"Switching snapshots retains edits in memory; undo history resets. Ctrl+S writes the project.");
    }
public:
    explicit ProjectManagerDialog(SceneEditorWindow& editor,bool modal=true):editor_(editor),modal_(modal){}
    static INT_PTR CALLBACK Proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
        auto* self=reinterpret_cast<ProjectManagerDialog*>(GetWindowLongPtrW(hwnd,DWLP_USER));
        if(msg==WM_INITDIALOG){
            self=reinterpret_cast<ProjectManagerDialog*>(lp);SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(self));
            if(!self)return FALSE;
            SendDlgItemMessageW(hwnd,IDC_PROJECT_NAME,EM_LIMITTEXT,96,0);SendDlgItemMessageW(hwnd,IDC_PROJECT_SCENE_NAME,EM_LIMITTEXT,96,0);
            try{self->Refresh(hwnd);}catch(const std::bad_alloc&){return FALSE;}return TRUE;
        }
        if(!self)return FALSE;
        if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(wp)==IDCANCEL)){
            if(self->modal_)EndDialog(hwnd,0);else DestroyWindow(hwnd);return TRUE;
        }
        if(msg!=WM_COMMAND)return FALSE;
        try{
            const auto command=LOWORD(wp);const auto row=self->Row(hwnd);bool result=false;std::uint32_t selected=row;
            switch(command){
            case IDC_PROJECT_ENABLE:result=self->editor_.EnableProjectManifest();break;
            case IDC_PROJECT_RENAME:result=self->editor_.SetProjectName(Text(hwnd,IDC_PROJECT_NAME));break;
            case IDC_PROJECT_ADD_SCENE:
                result=self->editor_.AddProjectScene(Text(hwnd,IDC_PROJECT_SCENE_NAME));
                if(result)selected=static_cast<std::uint32_t>(self->editor_.ProjectManifest()->scenes.size());
                break;
            case IDC_PROJECT_RENAME_SCENE:result=self->editor_.RenameProjectScene(row,Text(hwnd,IDC_PROJECT_SCENE_NAME));break;
            case IDC_PROJECT_SET_STARTUP:result=self->editor_.SetStartupScene(row);break;
            case IDC_PROJECT_SCENE_LIST:
                if(HIWORD(wp)==LBN_SELCHANGE){self->Selection(hwnd);return TRUE;}
                if(HIWORD(wp)!=LBN_DBLCLK)return FALSE;
                [[fallthrough]];
            case IDC_PROJECT_OPEN_SCENE:
                if(row==self->editor_.ActiveSceneId())return TRUE;
                if(self->editor_.QueueSceneSwitch(row)){
                    if(self->modal_)EndDialog(hwnd,1);else DestroyWindow(hwnd);
                    return TRUE;
                }
                SetDlgItemTextW(hwnd,IDC_PROJECT_STATUS,L"Level switch unavailable; wait for any active project operation.");return TRUE;
            default:return FALSE;
            }
            if(result)self->Refresh(hwnd,selected);
            else SetDlgItemTextW(hwnd,IDC_PROJECT_STATUS,L"Operation refused: invalid or duplicate name, scene limit, invalid snapshot or project size limit.");
        }catch(const std::bad_alloc&){SetDlgItemTextW(hwnd,IDC_PROJECT_STATUS,L"Project memory budget unavailable.");}
        return TRUE;
    }
};
inline void OpenProjectManager(HWND owner,SceneEditorWindow& editor){
    ProjectManagerDialog manager(editor);
    DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_PROJECT_MANAGER),owner,&ProjectManagerDialog::Proc,reinterpret_cast<LPARAM>(&manager));
}
} // namespace black::app
