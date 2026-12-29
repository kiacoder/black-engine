#pragma once
#include <windows.h>
#include <array>

namespace black::app::editor_theme {
inline bool Dark() noexcept {
    HIGHCONTRASTW hc{sizeof(hc)};
    return !SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)||!(hc.dwFlags&HCF_HIGHCONTRASTON);
}
inline constexpr COLORREF panel=RGB(32,34,38), input=RGB(22,24,27), line=RGB(59,63,70),
    muted=RGB(156,163,175), text=RGB(225,229,235), accent=RGB(37,103,179);
struct Brushes {
    HBRUSH panelBrush=CreateSolidBrush(panel),inputBrush=CreateSolidBrush(input),lineBrush=CreateSolidBrush(line);
    ~Brushes(){DeleteObject(panelBrush);DeleteObject(inputBrush);DeleteObject(lineBrush);}
};
inline Brushes& Resources(){static Brushes brushes;return brushes;}
inline HBRUSH Background() {return Dark()?Resources().panelBrush:GetSysColorBrush(COLOR_BTNFACE);}
inline INT_PTR Color(UINT msg,HDC dc,HWND child) {
    if(!Dark())return 0;
    const bool field=msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX;
    COLORREF fg=IsWindowEnabled(child)?text:muted;
    const int id=GetDlgCtrlID(child);
    if(id==313)fg=RGB(235,107,105);
    if(id==314)fg=RGB(111,211,137);
    if(id==315)fg=RGB(105,165,251);
    SetTextColor(dc,fg);SetBkColor(dc,field?input:panel);
    SetBkMode(dc,field?OPAQUE:TRANSPARENT);
    return reinterpret_cast<INT_PTR>(field?Resources().inputBrush:Resources().panelBrush);
}
inline bool Draw(const DRAWITEMSTRUCT& item,bool active=false) {
    if(item.CtlType!=ODT_BUTTON)return false;
    const bool dark=Dark(),disabled=(item.itemState&ODS_DISABLED)!=0,pressed=(item.itemState&ODS_SELECTED)!=0;
    const COLORREF background=dark?(disabled?RGB(35,37,41):active?accent:pressed?RGB(58,65,75):RGB(45,48,54)):
        GetSysColor(active?COLOR_HIGHLIGHT:COLOR_BTNFACE);
    HBRUSH brush=CreateSolidBrush(background);
    FillRect(item.hDC,&item.rcItem,brush);DeleteObject(brush);
    FrameRect(item.hDC,&item.rcItem,dark?Resources().lineBrush:GetSysColorBrush(COLOR_BTNSHADOW));
    wchar_t caption[128]{};GetWindowTextW(item.hwndItem,caption,128);
    SetBkMode(item.hDC,TRANSPARENT);
    SetTextColor(item.hDC,dark?(disabled?muted:text):GetSysColor(disabled?COLOR_GRAYTEXT:active?COLOR_HIGHLIGHTTEXT:COLOR_BTNTEXT));
    auto bounds=item.rcItem;InflateRect(&bounds,-4,-1);
    const auto font=reinterpret_cast<HFONT>(SendMessageW(item.hwndItem,WM_GETFONT,0,0));
    const auto previous=font?SelectObject(item.hDC,font):nullptr;
    DrawTextW(item.hDC,caption,-1,&bounds,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    if(previous)SelectObject(item.hDC,previous);
    if(item.itemState&ODS_FOCUS){auto focus=item.rcItem;InflateRect(&focus,-3,-3);DrawFocusRect(item.hDC,&focus);}
    return true;
}
inline void StyleButton(HWND child) {
    if(!child)return;
    const auto style=GetWindowLongPtrW(child,GWL_STYLE);
    const auto type=style&BS_TYPEMASK;
    if(type==BS_PUSHBUTTON||type==BS_DEFPUSHBUTTON)SetWindowLongPtrW(child,GWL_STYLE,(style&~BS_TYPEMASK)|BS_OWNERDRAW);
}
inline void DarkCaption(HWND window) {
    if(!Dark())return;
    HMODULE module=LoadLibraryExW(L"dwmapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!module)return;
    using SetAttribute=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
    const auto fn=reinterpret_cast<SetAttribute>(GetProcAddress(module,"DwmSetWindowAttribute"));
    if(fn){BOOL on=TRUE;fn(window,20,&on,sizeof(on));}
    FreeLibrary(module);
}
}
