
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "win32_impact_paint.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <string_view>

namespace p=black::two_d::angular;
namespace s=p::sample;
struct State { s::Lab lab; bool paused=false; double phase=0; };
static LRESULT CALLBACK procedure(HWND w,UINT message,WPARAM key,LPARAM data) {
    if(message==WM_NCCREATE) {
        const auto create=reinterpret_cast<CREATESTRUCTW*>(data);
        SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    const auto st=reinterpret_cast<State*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    switch(message) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT paint{}; auto screen=BeginPaint(w,&paint);
            RECT client{}; GetClientRect(w,&client);
            if(st&&client.right>0&&client.bottom>0) {
                const auto mem=CreateCompatibleDC(screen);
                const auto bmp=mem?CreateCompatibleBitmap(screen,client.right,client.bottom):nullptr;
                const auto old=bmp?SelectObject(mem,bmp):nullptr;
                if(old&&old!=HGDI_ERROR) {
                    s::paint_impact(mem,client,st->lab,st->paused);
                    BitBlt(screen,0,0,client.right,client.bottom,mem,0,0,SRCCOPY);
                    SelectObject(mem,old);
                } else s::paint_impact(screen,client,st->lab,st->paused);
                if(bmp) DeleteObject(bmp);
                if(mem) DeleteDC(mem);
            }
            EndPaint(w,&paint); return 0;
        }
        case WM_KEYDOWN:
            if(st&&(data&(1L<<30))==0) {
                switch(key) {
                    case VK_RETURN: if(!st->lab.fire()) PostQuitMessage(1); break;
                    case VK_SPACE: st->paused=!st->paused; st->phase=0; break;
                    case 'N': if(st->paused&&!st->lab.tick()) PostQuitMessage(1); break;
                    case 'R': *st=State{}; break;
                    case VK_ESCAPE: DestroyWindow(w); return 0;
                    default: return DefWindowProcW(w,message,key,data);
                }
                InvalidateRect(w,nullptr,FALSE);
            }
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w,message,key,data);
}
static bool proof(const State& st,const char* path) {
    constexpr int width=960,height=576;
    BITMAPINFO b{}; b.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    b.bmiHeader.biWidth=width; b.bmiHeader.biHeight=-height;
    b.bmiHeader.biPlanes=1; b.bmiHeader.biBitCount=32;
    void* bits=nullptr;
    auto dc=CreateCompatibleDC(nullptr);
    if(!dc) return false;
    auto bmp=CreateDIBSection(dc,&b,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!bmp||!bits) { if(bmp) DeleteObject(bmp); DeleteDC(dc); return false; }
    const auto old=SelectObject(dc,bmp);
    const bool ready=old&&old!=HGDI_ERROR;
    if(ready) s::paint_impact(dc,{0,0,width,height},st.lab,st.paused);
    bool ok=ready&&GdiFlush()&&GetPixel(dc,0,0)==s::backdrop;
    if(ok&&path) {
        std::ofstream out(path,std::ios::binary);
        const auto src=static_cast<const unsigned char*>(bits);
        out<<"P6\n"<<width<<" "<<height<<"\n255\n";
        for(int i=0;i<width*height;++i)
            out.put(static_cast<char>(src[4*i+2])).put(static_cast<char>(src[4*i+1]))
               .put(static_cast<char>(src[4*i]));
        out.close(); ok=static_cast<bool>(out);
    }
    if(ready) SelectObject(dc,old);
    DeleteObject(bmp); DeleteDC(dc);
    return ok;
}
int main(int argc,char** argv) {
    const bool smoke=argc==2&&std::string_view(argv[1])=="--smoke";
    const bool capture=argc==3&&std::string_view(argv[1])=="--capture";
    if(argc>1&&!smoke&&!capture) return 2;
    State st;
    const auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW cls{}; cls.hInstance=instance; cls.lpfnWndProc=procedure;
    cls.lpszClassName=L"BlackPhysicsImpactLab"; cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    if(!RegisterClassW(&cls)) return 1;
    const HWND w=CreateWindowExW(0,cls.lpszClassName,L"Black Engine - Impact Lab",
        WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,980,635,nullptr,nullptr,instance,&st);
    if(!w) return 1;
    if(smoke||capture) {
        SendMessageW(w,WM_KEYDOWN,VK_SPACE,0);
        SendMessageW(w,WM_KEYDOWN,VK_RETURN,0);
        for(int i=0;i<27;++i) SendMessageW(w,WM_KEYDOWN,'N',0);
        const auto& a=st.lab.center_hit(); const auto& b=st.lab.corner_hit();
        const bool compare=st.paused&&st.lab.elapsed()==27&&a.angle==0&&
            b.angle>2&&a.velocity.x==b.velocity.x;
        const bool paint=proof(st,capture?argv[2]:nullptr);
        SendMessageW(w,WM_KEYDOWN,'R',0);
        const bool reset=!st.paused&&!st.lab.fired()&&st.lab.elapsed()==0;
        SendMessageW(w,WM_KEYDOWN,VK_ESCAPE,0);
        const bool closed=!IsWindow(w);
        std::cout<<"Impact Lab: comparison="<<compare<<" paint="<<paint<<" reset="<<reset<<" close="<<closed<<'\n';
        return compare&&paint&&reset&&closed?0:1;
    }
    ShowWindow(w,SW_SHOW);
    using Clock=std::chrono::steady_clock;
    auto last=Clock::now();
    for(;;) {
        MSG m{};
        while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) {
            if(m.message==WM_QUIT) return static_cast<int>(m.wParam);
            TranslateMessage(&m); DispatchMessageW(&m);
        }
        const auto now=Clock::now();
        if(!st.paused&&st.lab.fired()&&st.lab.elapsed()<s::Lab::stop_ticks) {
            st.phase+=std::min(.15,std::chrono::duration<double>(now-last).count());
            bool dirty=false;
            while(st.phase>=s::seconds) {
                if(!st.lab.tick()) { DestroyWindow(w); return 1; }
                st.phase-=s::seconds; dirty=true;
            }
            if(dirty) InvalidateRect(w,nullptr,FALSE);
        }
        last=now;
        MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
}
