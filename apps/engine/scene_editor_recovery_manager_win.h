#pragma once
#include "scene_editor_win.h"

namespace black::app {
class RecoveryManager {
    SceneEditorWindow& editor_;
    EditorCommandObservationV1 observed_;
    std::vector<document::recovery::Snapshot> rows_;
    bool modal_=true;
    const document::recovery::Snapshot* Selected(HWND h)const{
        const auto row=SendDlgItemMessageW(h,IDC_RECOVERY_LIST,LB_GETCURSEL,0,0);
        return row!=LB_ERR&&static_cast<std::size_t>(row)<rows_.size()?&rows_[static_cast<std::size_t>(row)]:nullptr;
    }
    void Selection(HWND h){
        const auto* row=Selected(h);
        EnableWindow(GetDlgItem(h,IDC_RECOVERY_OPEN),row!=nullptr);
        EnableWindow(GetDlgItem(h,IDC_RECOVERY_DELETE),row&&row->path!=editor_.RecoveryPath());
    }
    void Refresh(HWND h){
        observed_=editor_.ObserveCommand();
        rows_.clear();SendDlgItemMessageW(h,IDC_RECOVERY_LIST,LB_RESETCONTENT,0,0);
        const auto list=document::recovery::List(editor_.RecoveryDirectory());
        if(list)rows_=*list;
        for(const auto& row:rows_){
            FILETIME local{};SYSTEMTIME time{};wchar_t date[80]{};
            if(FileTimeToLocalFileTime(&row.modified,&local)&&FileTimeToSystemTime(&local,&time))
                swprintf_s(date,80,L"%04u-%02u-%02u %02u:%02u",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute);
            const auto label=std::wstring(date)+L" | "+std::to_wstring(row.bytes/1024u)+L" KiB | "+row.path.filename().wstring();
            if(SendDlgItemMessageW(h,IDC_RECOVERY_LIST,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()))<0){rows_.clear();SendDlgItemMessageW(h,IDC_RECOVERY_LIST,LB_RESETCONTENT,0,0);break;}
        }
        SendDlgItemMessageW(h,IDC_RECOVERY_LIST,LB_SETHORIZONTALEXTENT,1000,0);
        if(!rows_.empty())SendDlgItemMessageW(h,IDC_RECOVERY_LIST,LB_SETCURSEL,0,0);
        SetDlgItemTextW(h,IDC_RECOVERY_STATUS,!list?L"Recovery directory unavailable.":rows_.empty()?L"No recovery snapshots yet.":L"Opening a copy requires Save As; old recovery copies are retained until removed.");
        Selection(h);
    }
public:
    explicit RecoveryManager(SceneEditorWindow& editor,bool modal=true):editor_(editor),observed_(editor.ObserveCommand()),modal_(modal){}
    static INT_PTR CALLBACK Proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
        auto* self=reinterpret_cast<RecoveryManager*>(GetWindowLongPtrW(hwnd,DWLP_USER));
        if(msg==WM_INITDIALOG){
            self=reinterpret_cast<RecoveryManager*>(lp);SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(self));
            if(!self||self->observed_.OwnerExpired())return FALSE;try{self->Refresh(hwnd);}catch(const std::bad_alloc&){return FALSE;}return TRUE;
        }
        if(!self)return FALSE;
        if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(wp)==IDCANCEL)){
            if(self->modal_)EndDialog(hwnd,0);else DestroyWindow(hwnd);return TRUE;
        }
        if(msg!=WM_COMMAND)return FALSE;
        if(self->observed_.OwnerExpired())return TRUE;
        try{
            const auto command=LOWORD(wp);
            if(command==IDC_RECOVERY_LIST&&HIWORD(wp)==LBN_SELCHANGE){self->Selection(hwnd);return TRUE;}
            if((command==IDC_RECOVERY_OPEN||command==IDC_RECOVERY_DELETE||
                (command==IDC_RECOVERY_LIST&&HIWORD(wp)==LBN_DBLCLK))&&self->editor_.DocumentBusy()){
                SetDlgItemTextW(hwnd,IDC_RECOVERY_STATUS,L"Wait for the background project operation to finish.");return TRUE;
            }
            if(command==IDC_RECOVERY_OPEN||(command==IDC_RECOVERY_LIST&&HIWORD(wp)==LBN_DBLCLK)){
                const auto* row=self->Selected(hwnd);if(!row)return TRUE;
                if(!self->editor_.AcceptCommand(self->observed_)){
                    self->Refresh(hwnd);SetDlgItemTextW(hwnd,IDC_RECOVERY_STATUS,L"Editor changed. Review the refreshed recovery list and retry.");return TRUE;
                }
                // Copy the path; a nested dialog may refresh/reallocate rows_.
                const auto path=row->path,folder=self->editor_.RecoveryDirectory();
                const auto observed=self->observed_;
                if(self->editor_.HasUnsavedEdits()&&MessageBoxW(hwnd,L"Recovering replaces the live editor scene. Save current edits first or continue and discard them?",L"Recover snapshot",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return TRUE;
                if(!IsWindow(hwnd)||observed.OwnerExpired())return TRUE;
                const auto* currentRow=self->Selected(hwnd);
                if(!currentRow||currentRow->path!=path||!self->editor_.AcceptCommand(observed)||self->editor_.RecoveryDirectory()!=folder){
                    self->Refresh(hwnd);SetDlgItemTextW(hwnd,IDC_RECOVERY_STATUS,L"Editor or selection changed during confirmation. Recovery cancelled.");return TRUE;
                }
                if(self->editor_.QueueDocumentLoad(path,true)){if(self->modal_)EndDialog(hwnd,1);else DestroyWindow(hwnd);return TRUE;}
                SetDlgItemTextW(hwnd,IDC_RECOVERY_STATUS,L"Recovery refused: missing, invalid or damaged snapshot. Current scene preserved.");return TRUE;
            }
            if(command==IDC_RECOVERY_DELETE){
                const auto* row=self->Selected(hwnd);if(!row||row->path==self->editor_.RecoveryPath())return TRUE;
                if(!self->editor_.AcceptCommand(self->observed_)){
                    self->Refresh(hwnd);SetDlgItemTextW(hwnd,IDC_RECOVERY_STATUS,L"Editor changed. Review the refreshed recovery list and retry.");return TRUE;
                }
                const auto path=row->path,folder=self->editor_.RecoveryDirectory();
                const auto observed=self->observed_;
                const auto expected=document::recovery::ReadManaged(folder,path);
                if(!expected){SetDlgItemTextW(hwnd,IDC_RECOVERY_STATUS,L"Snapshot unavailable; cannot safely confirm deletion.");return TRUE;}
                if(MessageBoxW(hwnd,L"Delete this recovery snapshot? This cannot be undone.",L"Delete recovery snapshot",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return TRUE;
                if(!IsWindow(hwnd)||observed.OwnerExpired())return TRUE;
                const auto* currentRow=self->Selected(hwnd);
                if(!currentRow||currentRow->path!=path||!self->editor_.AcceptCommand(observed)||self->editor_.RecoveryDirectory()!=folder||path==self->editor_.RecoveryPath()){
                    self->Refresh(hwnd);SetDlgItemTextW(hwnd,IDC_RECOVERY_STATUS,L"Editor or selection changed during confirmation. Snapshot not deleted.");return TRUE;
                }
                if(document::recovery::DeleteExpected(folder,path,*expected))self->Refresh(hwnd);
                else SetDlgItemTextW(hwnd,IDC_RECOVERY_STATUS,L"Snapshot changed or is locked; not deleted.");
                return TRUE;
            }
        }catch(const std::bad_alloc&){SetDlgItemTextW(hwnd,IDC_RECOVERY_STATUS,L"Recovery memory budget unavailable.");}
        return FALSE;
    }
};
inline void OpenRecoveryManager(HWND owner,SceneEditorWindow& editor){
    RecoveryManager manager(editor);
    DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_RECOVERY_MANAGER),owner,&RecoveryManager::Proc,reinterpret_cast<LPARAM>(&manager));
}
}
