#pragma once
#include "scene_editor_object_tags.h"
#include "scene_editor_icons_win.h"
#include "scene_editor_resource.h"
namespace black::app::object_tags {
inline editor_icons::Icon DisplayIcon(CustomIcon type,editor_icons::Icon automatic=editor_icons::Icon::Cube)noexcept{
    using I=editor_icons::Icon;
    switch(type){
    case CustomIcon::Cube:return I::Cube;case CustomIcon::Assembly:return I::Assembly;
    case CustomIcon::Terrain:return I::Mountain;case CustomIcon::Rock:return I::Rock;
    case CustomIcon::Tree:return I::Tree;case CustomIcon::Foliage:return I::Foliage;
    case CustomIcon::Skinned:return I::Skinned;case CustomIcon::Folder:return I::Folder;
    case CustomIcon::Focus:return I::Focus;default:return automatic;
    }
}
struct TagDraft {Metadata metadata;editor_icons::Icon automatic=editor_icons::Icon::Cube;};
inline INT_PTR CALLBACK TagDialog(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    auto* draft=reinterpret_cast<TagDraft*>(GetWindowLongPtrW(hwnd,DWLP_USER));
    switch(msg){
    case WM_INITDIALOG:
        draft=reinterpret_cast<TagDraft*>(lp);if(!draft)return FALSE;
        SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(draft));
        editor_theme::DarkCaption(hwnd);
        SendDlgItemMessageW(hwnd,IDC_TAG_EDIT,EM_SETLIMITTEXT,4*(4*kMaxTagScalars+1),0);
        SetDlgItemTextW(hwnd,IDC_TAG_EDIT,JoinTags(draft->metadata).c_str());
        for(const auto label:kIconLabels)SendDlgItemMessageW(hwnd,IDC_TAG_ICON,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.data()));
        SendDlgItemMessageW(hwnd,IDC_TAG_ICON,CB_SETCURSEL,unsigned(draft->metadata.icon),0);
        editor_theme::StyleButton(GetDlgItem(hwnd,IDOK));editor_theme::StyleButton(GetDlgItem(hwnd,IDCANCEL));return TRUE;
    case WM_COMMAND:
        if(!draft)return FALSE;
        if(LOWORD(wp)==IDCANCEL){EndDialog(hwnd,IDCANCEL);return TRUE;}
        if(LOWORD(wp)==IDC_TAG_ICON&&HIWORD(wp)==CBN_SELCHANGE){InvalidateRect(GetDlgItem(hwnd,IDC_TAG_PREVIEW),nullptr,TRUE);return TRUE;}
        if(LOWORD(wp)==IDOK){
            try{
                wchar_t text[4*(4*kMaxTagScalars+1)+1]{};
                GetDlgItemTextW(hwnd,IDC_TAG_EDIT,text,int(std::size(text)));
                auto parsed=ParseTags(text);const auto i=SendDlgItemMessageW(hwnd,IDC_TAG_ICON,CB_GETCURSEL,0,0);
                if(parsed&&i>=0&&i<LRESULT(kIconLabels.size())){Metadata candidate{static_cast<CustomIcon>(i),std::move(*parsed)};
                    if(Valid(candidate)){draft->metadata=std::move(candidate);EndDialog(hwnd,IDOK);return TRUE;}}
            }catch(const std::bad_alloc&){}
            SetDlgItemTextW(hwnd,IDC_TAG_STATUS,L"Invalid tags. Enter up to four comma-separated tags, each at most 24 characters.");return TRUE;
        }
        break;
    case WM_CLOSE:EndDialog(hwnd,IDCANCEL);return TRUE;
    case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(editor_theme::Background());
    case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:
        if(auto b=editor_theme::Color(msg,reinterpret_cast<HDC>(wp),reinterpret_cast<HWND>(lp)))return b;break;
    case WM_DRAWITEM:
        if(lp&&wp==IDC_TAG_PREVIEW&&draft){const auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            FillRect(item.hDC,&item.rcItem,editor_theme::Background());
            const auto code=SendDlgItemMessageW(hwnd,IDC_TAG_ICON,CB_GETCURSEL,0,0);
            auto box=item.rcItem;InflateRect(&box,-2,-2);editor_icons::Draw(item.hDC,box,DisplayIcon(code>=0?static_cast<CustomIcon>(code):CustomIcon::Automatic,draft->automatic),editor_theme::Dark()?editor_theme::text:GetSysColor(COLOR_WINDOWTEXT));return TRUE;}
        if(lp&&editor_theme::Draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),wp==IDOK))return TRUE;break;
    }
    return FALSE;
}
inline bool ShowTagDialog(HINSTANCE instance,HWND owner,Metadata& metadata,editor_icons::Icon automatic){
    TagDraft draft{metadata,automatic};
    if(DialogBoxParamW(instance,MAKEINTRESOURCEW(IDD_EDITOR_OBJECT_TAGS),owner,TagDialog,reinterpret_cast<LPARAM>(&draft))!=IDOK)return false;
    metadata=std::move(draft.metadata);return true;
}
}
