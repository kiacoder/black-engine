#pragma once
#include "scene_editor_selection_outline.h"
#include <windows.h>

namespace black::app {
// One bounded, click-through layered window, owned by the real editor frame.
// This is an editor-only geometry contour, intentionally not a new Scene or
// a renderer postprocess. It cannot change the render path or source assets.
class SceneOutlineOverlay {
    HWND window_=nullptr;
    POINT offset_{};
    bool ready_=false;
public:
    ~SceneOutlineOverlay(){if(window_)DestroyWindow(window_);}
    SceneOutlineOverlay()=default;
    SceneOutlineOverlay(const SceneOutlineOverlay&)=delete;
    SceneOutlineOverlay& operator=(const SceneOutlineOverlay&)=delete;
    bool Visible()const noexcept{return ready_&&window_&&IsWindowVisible(window_);}
    void Hide()noexcept{if(window_)ShowWindow(window_,SW_HIDE);}
    bool Position(HWND owner)noexcept{
        if(!ready_||!window_||!owner||GetForegroundWindow()!=GetAncestor(owner,GA_ROOT)||IsIconic(GetAncestor(owner,GA_ROOT))){Hide();return false;}
        POINT pos=offset_;ClientToScreen(owner,&pos);
        SetWindowPos(window_,HWND_TOP,pos.x,pos.y,0,0,SWP_NOSIZE|SWP_NOACTIVATE);
        ShowWindow(window_,SW_SHOWNOACTIVATE);return true;
    }
    bool Draw(HWND owner,const editor::viewport::selection_outline::Mask& mask)noexcept{
        namespace eo=editor::viewport::selection_outline;
        ready_=false;
        if(!owner||mask.kind==eo::Kind::None||!mask.edgePixels||!mask.width||!mask.height||
           GetForegroundWindow()!=GetAncestor(owner,GA_ROOT)||IsIconic(GetAncestor(owner,GA_ROOT))){Hide();return false;}
        RECT client{};GetClientRect(owner,&client);
        if(client.right<=0||client.bottom<=0||client.right>5000||client.bottom>4000){Hide();return false;}
        const double sx=double(client.right)/mask.width,sy=double(client.bottom)/mask.height;
        const int x=(std::max)(0,int(std::floor(mask.left*sx))-1),y=(std::max)(0,int(std::floor(mask.top*sy))-1);
        const int w=(std::min)(int(client.right),int(std::ceil((mask.right+1)*sx))+1)-x;
        const int h=(std::min)(int(client.bottom),int(std::ceil((mask.bottom+1)*sy))+1)-y;
        if(w<=0||h<=0||std::uint64_t(w)*h>6000000){Hide();return false;}
        if(!window_){
            window_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",
                mask.kind==eo::Kind::Grid?L"Black Engine Construction Grid":L"Black Engine Selection Outline",WS_POPUP,0,0,w,h,GetAncestor(owner,GA_ROOT),nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!window_)return false;
        }
        HDC screen=GetDC(nullptr);if(!screen){Hide();return false;}
        HDC dc=CreateCompatibleDC(screen);
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        void* raw=nullptr;HBITMAP bitmap=dc?CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0):nullptr;
        if(!bitmap||!raw){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);ReleaseDC(nullptr,screen);Hide();return false;}
        HGDIOBJ old=SelectObject(dc,bitmap);auto* pixels=static_cast<std::uint32_t*>(raw);
        // Premultiplied orange. Dashed bounds use a softer amber.
        const std::uint32_t color=mask.kind==eo::Kind::Silhouette?0xf5f59e26u:0xd2d29927u;
        constexpr std::array<std::uint32_t,5> gridColors{0,0x402a2a2au,0x64505050u,0x6e64231eu,0x6e204169u};
        // Sparse masks: expand only covered samples into the physical DIB;
        // zero-fill transparent pixels once, instead of dividing at every
        // physical pixel on every camera move. Pixel-center nearest mapping.
        std::fill_n(pixels,std::size_t(w)*h,0u);
        for(unsigned py=mask.top;py<=mask.bottom;++py){
            const int row0=(std::max)(0,int(std::ceil(py*sy-.5))-y);
            const int row1=(std::min)(h,int(std::ceil((py+1)*sy-.5))-y);
            for(unsigned px=mask.left;px<=mask.right;++px){
                const auto ink=mask.edge[std::size_t(py)*mask.width+px];if(!ink)continue;
                const int col0=(std::max)(0,int(std::ceil(px*sx-.5))-x);
                const int col1=(std::min)(w,int(std::ceil((px+1)*sx-.5))-x);
                if(col0>=col1||row0>=row1)continue;
                const auto argb=mask.kind==eo::Kind::Grid?gridColors[(std::min)(std::size_t(ink),gridColors.size()-1)]:color;
                for(int iy=row0;iy<row1;++iy)std::fill(pixels+std::size_t(iy)*w+col0,pixels+std::size_t(iy)*w+col1,argb);
            }
        }
        offset_={x,y};POINT pos=offset_;ClientToScreen(owner,&pos);
        POINT source{};SIZE size{w,h};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        const bool ok=UpdateLayeredWindow(window_,screen,&pos,&size,dc,&source,0,&blend,ULW_ALPHA)!=FALSE;
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(nullptr,screen);
        ready_=ok;if(ok)ShowWindow(window_,SW_SHOWNOACTIVATE);else Hide();
        return ok;
    }
};
}
