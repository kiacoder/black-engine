#pragma once
#include "scene_editor_theme_win.h"
#include <algorithm>
namespace black::app::editor_art {
inline constexpr const wchar_t* labels[]={L"None",L"Graphite",L"Blueprint",L"Carbon",L"Twilight",L"Dot matrix"};
inline void Paint(HDC dc,RECT rect,unsigned style){
    if(rect.right<=rect.left||rect.bottom<=rect.top)return;
    const bool dark=editor_theme::Dark();
    if(!dark||style>5)style=0;
    HBRUSH base=CreateSolidBrush(dark?RGB(23,24,27):GetSysColor(COLOR_BTNFACE));if(!base)return;
    FillRect(dc,&rect,base);DeleteObject(base);
    if(!style)return;
    const int saved=SaveDC(dc);if(!saved)return;
    IntersectClipRect(dc,rect.left,rect.top,rect.right,rect.bottom);
    const int w=rect.right-rect.left,h=rect.bottom-rect.top;
    auto band=[&](int y1,int y2,COLORREF color){
        RECT r{rect.left,rect.top+y1,rect.right,rect.top+y2};HBRUSH b=CreateSolidBrush(color);if(b){FillRect(dc,&r,b);DeleteObject(b);}
    };
    auto lines=[&](COLORREF color,auto draw){HPEN pen=CreatePen(PS_SOLID,1,color);if(pen){const auto previous=SelectObject(dc,pen);draw();SelectObject(dc,previous);DeleteObject(pen);}};
    if(style==1||style==4){
        for(int i=0;i<16;++i){
            const int v=style==1?23+i/2:20+i/2;
            band(h*i/16,h*(i+1)/16,style==1?RGB(v,v+1,v+4):RGB(v,v+2,v+9+i/3));
        }
        if(style==4){
            lines(RGB(42,49,66),[&]{MoveToEx(dc,rect.left,rect.top+h*3/4,nullptr);LineTo(dc,rect.right,rect.top+h*3/4);});
        }
    }else if(style==2){
        lines(RGB(31,40,52),[&]{for(int x=rect.left;x<rect.right;x+=20){MoveToEx(dc,x,rect.top,nullptr);LineTo(dc,x,rect.bottom);}for(int y=rect.top;y<rect.bottom;y+=16){MoveToEx(dc,rect.left,y,nullptr);LineTo(dc,rect.right,y);}});
    }else if(style==3){
        lines(RGB(31,33,38),[&]{for(int x=rect.left-h;x<rect.right;x+=12){MoveToEx(dc,x,rect.bottom,nullptr);LineTo(dc,x+h,rect.top);}});
    }else{
        const int pitch=12;for(int y=rect.top+pitch/2;y<rect.bottom;y+=pitch)for(int x=rect.left+pitch/2;x<rect.left+w;x+=pitch)SetPixelV(dc,x,y,RGB(44,47,54));
    }
    RestoreDC(dc,saved);
}
}
