#pragma once
#include "scene_editor_preferences.h"
#include "scene_editor_document_win.h"
#include "scene_editor_transform_details.h"
#include "scene_editor_theme_win.h"
#include "scene_editor_resource.h"
#include "scene_editor_workspace_art_win.h"

namespace black::app::editor_preferences {
inline std::optional<Settings> Load(const std::filesystem::path& path){
    if(path.empty())return {};
    document::FileHandle file(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
    LARGE_INTEGER size{};
    if(!file||GetFileType(file.Get())!=FILE_TYPE_DISK||!GetFileSizeEx(file.Get(),&size)||size.QuadPart<=0||size.QuadPart>static_cast<LONGLONG>(maxBytes))return {};
    std::string bytes(static_cast<std::size_t>(size.QuadPart),'\0');DWORD read=0;
    if(!ReadFile(file.Get(),bytes.data(),static_cast<DWORD>(bytes.size()),&read,nullptr)||read!=bytes.size())return {};
    return Decode(bytes);
}
// Preference replacement is atomic and scoped to the user's settings file.
// Unlike scene Save As, replacing preferences is explicitly intended.
inline bool Save(const std::filesystem::path& path,const Settings& settings){
    if(path.empty())return false;
    const auto bytes=Encode(settings);if(!bytes)return false;
    GUID id{};wchar_t suffix[40]{};
    if(FAILED(CoCreateGuid(&id))||!StringFromGUID2(id,suffix,40))return false;
    auto temporary=path;temporary+=L".tmp-";temporary+=suffix;
    document::FileHandle file(CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(!file)return false;
    struct Cleanup{const std::filesystem::path& p;bool moved=false;~Cleanup(){if(!moved)DeleteFileW(p.c_str());}}cleanup{temporary};
    DWORD written=0;
    const bool success=WriteFile(file.Get(),bytes->data(),static_cast<DWORD>(bytes->size()),&written,nullptr)&&
        written==bytes->size()&&FlushFileBuffers(file.Get());
    const bool closed=file.Close();
    if(!success||!closed||!MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return false;
    cleanup.moved=true;return true;
}
inline constexpr std::array numberIds{IDC_PREF_MOVE_GAIN,IDC_PREF_ROTATE_GAIN,IDC_PREF_SCALE_GAIN,IDC_PREF_FINE_GAIN,
    IDC_PREF_MOVE_SNAP,IDC_PREF_ROTATE_SNAP,IDC_PREF_SCALE_SNAP,IDC_PREF_GIZMO_SIZE,
    IDC_PREF_FLY_SPEED,IDC_PREF_SPRINT,IDC_PREF_LOOK_GAIN,IDC_PREF_NAV_GAIN,IDC_PREF_WHEEL_GAIN};
inline constexpr std::array flagIds{IDC_PREF_SNAP,IDC_PREF_INVERT,IDC_PREF_WRAP,IDC_PREF_CENTER,
    IDC_PREF_OUTLINE,IDC_PREF_XRAY,IDC_PREF_GRID,IDC_PREF_ORIENTATION};
static_assert(numberIds.size()==numbers.size()&&flagIds.size()==flags.size());
inline void WriteControls(HWND hwnd,const Settings& settings){
    for(std::size_t i=0;i<numbers.size();++i){
        const auto text=editor_number::Format(settings.*numbers[i].value);
        SetDlgItemTextW(hwnd,numberIds[i],text.data());
    }
    for(std::size_t i=0;i<flags.size();++i)
        CheckDlgButton(hwnd,flagIds[i],settings.*flags[i].value?BST_CHECKED:BST_UNCHECKED);
    CheckDlgButton(hwnd,IDC_PREF_TAGS,settings.objectTags?BST_CHECKED:BST_UNCHECKED);
    CheckDlgButton(hwnd,IDC_PREF_AUTOSAVE,settings.autosave?BST_CHECKED:BST_UNCHECKED);
    SendDlgItemMessageW(hwnd,IDC_PREF_CHROME_ART,CB_SETCURSEL,settings.chromeArt,0);
    InvalidateRect(GetDlgItem(hwnd,IDC_PREF_ART_PREVIEW),nullptr,TRUE);
}
inline std::optional<Settings> ReadControls(HWND hwnd){
    Settings settings;
    for(std::size_t i=0;i<numbers.size();++i){
        wchar_t text[48]{};const auto field=GetDlgItem(hwnd,numberIds[i]);
        const int length=GetWindowTextLengthW(field);
        if(length<=0||length>=48||GetWindowTextW(field,text,48)!=length){SetFocus(field);return {};}
        const auto value=editor_number::Parse(std::wstring_view(text,length));
        if(!value||*value<numbers[i].minimum||*value>numbers[i].maximum){SetFocus(field);SendMessageW(field,EM_SETSEL,0,-1);return {};}
        settings.*numbers[i].value=*value;
    }
    for(std::size_t i=0;i<flags.size();++i)
        settings.*flags[i].value=IsDlgButtonChecked(hwnd,flagIds[i])==BST_CHECKED;
    settings.objectTags=IsDlgButtonChecked(hwnd,IDC_PREF_TAGS)==BST_CHECKED;
    settings.autosave=IsDlgButtonChecked(hwnd,IDC_PREF_AUTOSAVE)==BST_CHECKED;
    const auto selected=SendDlgItemMessageW(hwnd,IDC_PREF_CHROME_ART,CB_GETCURSEL,0,0);if(selected<0||selected>5)return {};
    settings.chromeArt=static_cast<unsigned>(selected);
    return Valid(settings)?std::optional{settings}:std::nullopt;
}
inline INT_PTR CALLBACK DialogProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    auto* settings=reinterpret_cast<Settings*>(GetWindowLongPtrW(hwnd,DWLP_USER));
    switch(msg){
    case WM_INITDIALOG:
        settings=reinterpret_cast<Settings*>(lp);if(!settings)return FALSE;
        SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(settings));
        editor_theme::DarkCaption(hwnd);
        for(auto id:numberIds)SendDlgItemMessageW(hwnd,id,EM_SETLIMITTEXT,47,0);
        for(int id:{IDOK,IDCANCEL,IDC_PREF_RESET})editor_theme::StyleButton(GetDlgItem(hwnd,id));
        for(const auto* label:editor_art::labels)SendDlgItemMessageW(hwnd,IDC_PREF_CHROME_ART,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
        WriteControls(hwnd,*settings);return TRUE;
    case WM_COMMAND:
        if(!settings)return FALSE;
        if(LOWORD(wp)==IDC_PREF_CHROME_ART&&HIWORD(wp)==CBN_SELCHANGE){InvalidateRect(GetDlgItem(hwnd,IDC_PREF_ART_PREVIEW),nullptr,TRUE);return TRUE;}
        if(LOWORD(wp)==IDC_PREF_RESET){WriteControls(hwnd,Settings{});SetDlgItemTextW(hwnd,IDC_PREF_STATUS,L"Defaults loaded. Apply to save, Cancel to keep previous settings.");return TRUE;}
        if(LOWORD(wp)==IDOK){
            if(auto candidate=ReadControls(hwnd)){*settings=*candidate;EndDialog(hwnd,IDOK);}
            else SetDlgItemTextW(hwnd,IDC_PREF_STATUS,L"Invalid value. Check the highlighted field and its permitted range.");
            return TRUE;
        }
        if(LOWORD(wp)==IDCANCEL){EndDialog(hwnd,IDCANCEL);return TRUE;}
        break;
    case WM_CLOSE:EndDialog(hwnd,IDCANCEL);return TRUE;
    case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(editor_theme::Background());
    case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:
        if(auto brush=editor_theme::Color(msg,reinterpret_cast<HDC>(wp),reinterpret_cast<HWND>(lp)))return brush;
        break;
    case WM_DRAWITEM:
        if(lp&&wp==IDC_PREF_ART_PREVIEW){const auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);const auto style=SendDlgItemMessageW(hwnd,IDC_PREF_CHROME_ART,CB_GETCURSEL,0,0);editor_art::Paint(item.hDC,item.rcItem,style>=0?unsigned(style):0);return TRUE;}
        if(lp&&editor_theme::Draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),wp==IDOK))return TRUE;
        break;
    }
    return FALSE;
}
inline bool Show(HINSTANCE instance,HWND owner,Settings& draft){
    return DialogBoxParamW(instance,MAKEINTRESOURCEW(IDD_EDITOR_PREFERENCES),owner,DialogProc,reinterpret_cast<LPARAM>(&draft))==IDOK;
}
}
