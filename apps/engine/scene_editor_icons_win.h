#pragma once
#include "scene_editor_theme_win.h"
#include "scene_editor_icon_mask.h"
#include <commctrl.h>
#include <initializer_list>
#include <algorithm>
namespace black::app::editor_icons {
enum class Icon { Select,Move,Rotate,Scale,World,Local,ParentSpace,Pivot,Origin,Grid,Eye,Focus,Expand,
    Folder,Terminal,Refresh,Duplicate,Delete,Rename,Parent,Unparent,Branch,Check,Reload,
    Mountain,Rock,Tree,Foliage,Cube,Assembly,Skinned };
inline int Px(HWND h,int n){const auto dpi=h?GetDpiForWindow(h):96;return MulDiv(n,dpi?dpi:96,96);}
inline void Draw(HDC dc,RECT box,Icon icon,COLORREF color){
    const int extent=(std::min)(box.right-box.left,box.bottom-box.top);
    if(extent<8||!editor_icon_mask::Data().valid)return;
    const unsigned size=unsigned((std::min)(extent,128));
    const int x=(box.left+box.right-int(size))/2,y=(box.top+box.bottom-int(size))/2;
    const auto index=static_cast<std::size_t>(icon);
    if(index>=lucide_editor_icons::spans.size())return;
    HDC image=CreateCompatibleDC(dc);if(!image)return;
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=static_cast<LONG>(size);info.bmiHeader.biHeight=-static_cast<LONG>(size);
    info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    void* raw=nullptr;const auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0);
    if(!bitmap||!raw){if(bitmap)DeleteObject(bitmap);DeleteDC(image);return;}
    const auto old=SelectObject(image,bitmap);auto* pixels=static_cast<std::uint32_t*>(raw);
    for(unsigned iy=0;iy<size;++iy)for(unsigned ix=0;ix<size;++ix){
        const auto alpha=editor_icon_mask::Coverage(index,ix,iy,size);
        pixels[std::size_t(iy)*size+ix]=editor_icon_mask::Premultiplied(alpha,GetRValue(color),GetGValue(color),GetBValue(color));
    }
    const BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    AlphaBlend(dc,x,y,int(size),int(size),image,0,0,int(size),int(size),blend);
    SelectObject(image,old);DeleteObject(bitmap);DeleteDC(image);
}
static_assert(static_cast<unsigned>(Icon::Skinned)+1==lucide_editor_icons::spans.size());
inline bool DrawButton(const DRAWITEMSTRUCT& item,Icon icon,bool active=false,const wchar_t* shortText=nullptr,bool destructive=false,int maxIcon=0){
    if(item.CtlType!=ODT_BUTTON)return false;
    const bool dark=editor_theme::Dark(),disabled=(item.itemState&ODS_DISABLED)!=0,pressed=(item.itemState&ODS_SELECTED)!=0;
    POINT cursor{};GetCursorPos(&cursor);ScreenToClient(item.hwndItem,&cursor);
    RECT client{};GetClientRect(item.hwndItem,&client);
    const bool hover=!disabled&&PtInRect(&client,cursor)&&GetForegroundWindow()==GetAncestor(item.hwndItem,GA_ROOT);
    const auto background=dark?(disabled?RGB(31,33,37):active?RGB(39,81,123):pressed?RGB(55,61,68):hover?RGB(48,52,58):RGB(33,35,39)):
        GetSysColor(active||pressed?COLOR_HIGHLIGHT:COLOR_BTNFACE);
    const auto fg=dark?(disabled?RGB(105,111,120):destructive?RGB(235,120,115):active?RGB(151,207,255):RGB(214,221,229)):
        GetSysColor(disabled?COLOR_GRAYTEXT:active||pressed?COLOR_HIGHLIGHTTEXT:COLOR_BTNTEXT);
    HBRUSH b=CreateSolidBrush(background);FillRect(item.hDC,&item.rcItem,b);DeleteObject(b);
    if(active){RECT line=item.rcItem;line.top=line.bottom-Px(item.hwndItem,2);HBRUSH brush=CreateSolidBrush(dark?RGB(74,157,232):GetSysColor(COLOR_HIGHLIGHTTEXT));FillRect(item.hDC,&line,brush);DeleteObject(brush);}
    auto iconBox=item.rcItem;InflateRect(&iconBox,-Px(item.hwndItem,3),-Px(item.hwndItem,3));
    if(shortText){iconBox.right=iconBox.left+Px(item.hwndItem,maxIcon?maxIcon:17);Draw(item.hDC,iconBox,icon,fg);
        RECT label=item.rcItem;label.left=iconBox.right+Px(item.hwndItem,3);label.right-=Px(item.hwndItem,4);
        SetBkMode(item.hDC,TRANSPARENT);SetTextColor(item.hDC,fg);
        const auto font=reinterpret_cast<HFONT>(SendMessageW(item.hwndItem,WM_GETFONT,0,0));const auto old=font?SelectObject(item.hDC,font):nullptr;
        DrawTextW(item.hDC,shortText,-1,&label,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);if(old)SelectObject(item.hDC,old);
    }else {if(maxIcon>0){const int cap=Px(item.hwndItem,maxIcon);const int w=(std::min)(int(iconBox.right-iconBox.left),cap),h=(std::min)(int(iconBox.bottom-iconBox.top),cap);const int cx=(iconBox.left+iconBox.right)/2,cy=(iconBox.top+iconBox.bottom)/2;iconBox={cx-w/2,cy-h/2,cx-w/2+w,cy-h/2+h};}Draw(item.hDC,iconBox,icon,fg);}
    if(item.itemState&ODS_FOCUS){auto bounds=item.rcItem;InflateRect(&bounds,-Px(item.hwndItem,2),-Px(item.hwndItem,2));DrawFocusRect(item.hDC,&bounds);}
    return true;
}
inline LRESULT CALLBACK HoverProc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    if(msg==WM_MOUSEMOVE){if(!data){TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);SetWindowSubclass(h,HoverProc,id,1);InvalidateRect(h,nullptr,FALSE);}}
    else if(msg==WM_MOUSELEAVE){SetWindowSubclass(h,HoverProc,id,0);InvalidateRect(h,nullptr,FALSE);}
    else if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,HoverProc,id);
    return DefSubclassProc(h,msg,wp,lp);
}
inline HWND CreateTip(HWND owner){
    INITCOMMONCONTROLSEX init{sizeof(init),ICC_WIN95_CLASSES};if(!InitCommonControlsEx(&init))return nullptr;
    return CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
        CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
}
inline void AddTip(HWND tip,HWND owner,HWND child,const wchar_t* text){
    if(!child)return;
    SetWindowSubclass(child,HoverProc,1,0);
    if(!tip)return;
    TOOLINFOW t{sizeof(t),TTF_IDISHWND|TTF_SUBCLASS,owner,reinterpret_cast<UINT_PTR>(child)};
    t.lpszText=const_cast<wchar_t*>(text);SendMessageW(tip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&t));
}
}
