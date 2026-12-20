#include "walk_render.h"
#include <windows.h>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace {
using namespace black::crate_lab;
using Clock=std::chrono::steady_clock;
using walk_view::Frame;
constexpr auto title=TEXT("Black Engine | Walkable Crate Lab");
void label(HDC dc,int x,int y,const char* text,COLORREF c){
    SetTextColor(dc,c);TextOutA(dc,x,y,text,static_cast<int>(std::strlen(text)));
}
struct App {
    WalkLab lab;
    Frame frame;
    std::array<bool,256> keys{};
    bool paused=false,jump=false,shove=false,error=false;
    unsigned tick=0;
    Clock::time_point last=Clock::now();
    double carry=0;
    void reset(){lab.reset();keys.fill(false);tick=0;carry=0;last=Clock::now();jump=shove=error=false;}
    bool key(unsigned k) const {return keys[k];}
    void step(){
        if(error)return;
        WalkInput in;
        in.forward=int(key('W'))-int(key('S'));in.strafe=int(key('D'))-int(key('A'));
        in.yaw_delta=.027f*(int(key(VK_RIGHT))-int(key(VK_LEFT)));
        in.pitch_delta=.022f*(int(key(VK_UP))-int(key(VK_DOWN)));
        in.jump=jump;in.shove=shove;jump=shove=false;
        error=!lab.tick(in);++tick;
    }
    void update(){
        const auto now=Clock::now();const auto elapsed=std::chrono::duration<double>(now-last).count();last=now;
        if(paused||error){carry=0;return;}
        carry+=std::min(elapsed,.10);
        while(carry>=Lab::step_seconds&&!error){step();carry-=Lab::step_seconds;}
    }
    void paint(HDC dc,int w,int h){
        const auto state=lab.snapshot();
        frame.draw(state);
        BITMAPINFO b{};
        b.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);b.bmiHeader.biWidth=Frame::width;
        b.bmiHeader.biHeight=-Frame::height;b.bmiHeader.biBitCount=32;b.bmiHeader.biPlanes=1;
        const double scale=std::min(w/double(Frame::width),h/double(Frame::height));
        const int vw=static_cast<int>(Frame::width*scale),vh=static_cast<int>(Frame::height*scale);
        const int ox=(w-vw)/2,oy=(h-vh)/2;
        RECT rect{0,0,w,h};FillRect(dc,&rect,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        SetStretchBltMode(dc,COLORONCOLOR);
        StretchDIBits(dc,ox,oy,vw,vh,0,0,Frame::width,Frame::height,frame.pixels.data(),&b,DIB_RGB_COLORS,SRCCOPY);
        const COLORREF ink=RGB(230,244,251), accent=RGB(109,230,241);
        SelectObject(dc,GetStockObject(DC_BRUSH));SelectObject(dc,GetStockObject(DC_PEN));
        SetDCBrushColor(dc,RGB(12,21,32));
        RECT header{ox+12,oy+11,ox+312,oy+71};
        FillRect(dc,&header,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SetBkMode(dc,TRANSPARENT);SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
        label(dc,ox+22,oy+19,"BLACK ENGINE   /   CRATE LAB WALKTHROUGH",ink);
        char status[120]{};
        std::snprintf(status,sizeof(status),"JOLT  |  60 Hz  |  %s  |  TICK %u",
            error?"SIM ERROR":paused?"PAUSED":state.player.grounded?"GROUNDED":"AIRBORNE",tick);
        label(dc,ox+22,oy+43,status,accent);
        SetDCPenColor(dc,state.aim_at_crate?accent:ink);
        const int x=w/2,y=h/2;
        MoveToEx(dc,x-9,y,nullptr);LineTo(dc,x-3,y);MoveToEx(dc,x+4,y,nullptr);LineTo(dc,x+10,y);
        MoveToEx(dc,x,y-9,nullptr);LineTo(dc,x,y-3);MoveToEx(dc,x,y+4,nullptr);LineTo(dc,x,y+10);
        if(state.aim_at_crate) label(dc,x+14,y+9,"E  SHOVE",accent);
        RECT help{ox+12,oy+vh-47,ox+vw-12,oy+vh-12};
        FillRect(dc,&help,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        label(dc,ox+22,oy+vh-38,"WASD Move   Arrows Look   E Shove   Space Jump   R Reset   P Pause   N Step",ink);
    }
};
LRESULT CALLBACK proc(HWND window,UINT message,WPARAM key,LPARAM data){
    if(message==WM_NCCREATE) {
        const auto* c=reinterpret_cast<CREATESTRUCT*>(data);
        SetWindowLongPtr(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(c->lpCreateParams));
    }
    auto* a=reinterpret_cast<App*>(GetWindowLongPtr(window,GWLP_USERDATA));
    try{
        switch(message) {
        case WM_CREATE:return SetTimer(window,1,16,nullptr)?0:-1;
        case WM_TIMER:a->update();InvalidateRect(window,nullptr,FALSE);return 0;
        case WM_GETMINMAXINFO:reinterpret_cast<MINMAXINFO*>(data)->ptMinTrackSize={710,445};return 0;
        case WM_ERASEBKGND:return 1;
        case WM_KILLFOCUS:a->keys.fill(false);a->jump=a->shove=false;return 0;
        case WM_KEYUP:if(key<256)a->keys[key]=false;return 0;
        case WM_KEYDOWN:
            if(key<256)a->keys[key]=true;
            if(data&(1L<<30))return 0;
            switch(key){
            case 'R':a->reset();break;
            case 'P':a->paused=!a->paused;a->last=Clock::now();a->carry=0;break;
            case 'N':if(a->paused)a->step();break;
            case 'E':a->shove=true;break;
            case VK_SPACE:a->jump=true;break;
            case VK_ESCAPE:DestroyWindow(window);return 0;
            default:break;
            }
            InvalidateRect(window,nullptr,FALSE);return 0;
        case WM_PAINT:{
            PAINTSTRUCT paint{};const auto dc=BeginPaint(window,&paint);
            RECT rect{};GetClientRect(window,&rect);
            const auto back=CreateCompatibleDC(dc);
            const auto bitmap=back&&rect.right>0&&rect.bottom>0?CreateCompatibleBitmap(dc,rect.right,rect.bottom):nullptr;
            if(bitmap){
                const auto old=SelectObject(back,bitmap);
                a->paint(back,rect.right,rect.bottom);
                BitBlt(dc,0,0,rect.right,rect.bottom,back,0,0,SRCCOPY);
                SelectObject(back,old);DeleteObject(bitmap);
            }
            if(back)DeleteDC(back);
            EndPaint(window,&paint);return 0;}
        case WM_DESTROY:KillTimer(window,1);PostQuitMessage(0);return 0;
        default:break;
        }
    }catch(const std::exception&){PostQuitMessage(1);return 0;}
    return DefWindowProc(window,message,key,data);
}
bool prove(HWND w,App& a,const char* capture,bool after_shove){
    SendMessage(w,WM_KEYDOWN,'P',0);
    for(int i=0;i<18;++i)SendMessage(w,WM_KEYDOWN,'N',0);
    const auto before=a.lab.snapshot();
    SendMessage(w,WM_KEYDOWN,'E',0);SendMessage(w,WM_KEYDOWN,'N',0);
    const auto pushed=a.lab.snapshot();
    SendMessage(w,WM_KEYDOWN,'W',0);
    for(int i=0;i<20;++i)SendMessage(w,WM_KEYDOWN,'N',0);
    SendMessage(w,WM_KEYUP,'W',0);
    const auto after=a.lab.snapshot();
    if(!(before.player.grounded&&before.aim_at_crate&&pushed.shoved&&pushed.boxes[7].velocity.z>.4f&&
         after.player.feet.z>before.player.feet.z+.5f&&!a.error))return false;
    if(capture){
        SendMessage(w,WM_KEYDOWN,'R',0);
        for(int i=0;i<18;++i)SendMessage(w,WM_KEYDOWN,'N',0);
        if(after_shove) {
            SendMessage(w,WM_KEYDOWN,'E',0);
            for(int i=0;i<26;++i)SendMessage(w,WM_KEYDOWN,'N',0);
        }
    }
    const auto dc=GetDC(w),back=CreateCompatibleDC(dc);
    constexpr int width=1280,height=720;
    BITMAPINFO b{};
    b.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);b.bmiHeader.biWidth=width;b.bmiHeader.biHeight=-height;
    b.bmiHeader.biBitCount=32;b.bmiHeader.biPlanes=1;
    void* bits=nullptr;
    const auto bmp=CreateDIBSection(dc,&b,DIB_RGB_COLORS,&bits,nullptr,0);
    bool ok=false;
    if(back&&bmp&&bits){
        const auto old=SelectObject(back,bmp);
        a.paint(back,width,height);GdiFlush();
        const auto center=GetPixel(back,width/2,height/2);
        const auto floor=GetPixel(back,width/2+100,height/2+130);
        ok=center!=CLR_INVALID&&floor!=CLR_INVALID&&center!=floor;
        if(capture){
            constexpr DWORD bytes=width*height*4;
            BITMAPFILEHEADER f{};f.bfType=0x4d42;f.bfOffBits=sizeof(f)+sizeof(b.bmiHeader);f.bfSize=f.bfOffBits+bytes;
            std::ofstream out(capture,std::ios::binary);
            out.write(reinterpret_cast<const char*>(&f),sizeof(f));
            out.write(reinterpret_cast<const char*>(&b.bmiHeader),sizeof(b.bmiHeader));
            out.write(static_cast<const char*>(bits),bytes);
            out.close();ok=ok&&!out.fail();
        }
        SelectObject(back,old);
    }
    if(bmp)DeleteObject(bmp);
    if(back)DeleteDC(back);
    if(dc)ReleaseDC(w,dc);
    return ok;
}
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE,LPSTR args,int show) {
    try {
        App app;
        WNDCLASS c{};c.lpfnWndProc=proc;c.hInstance=inst;c.lpszClassName=TEXT("BlackCrateWalkLab");
        c.hCursor=LoadCursor(nullptr,IDC_ARROW);
        if(!RegisterClass(&c))return 1;
        const auto window=CreateWindow(c.lpszClassName,title,WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,
            1110,680,nullptr,nullptr,inst,&app);
        if(!window)return 1;
        const bool after_shove=std::strcmp(args,"--capture-after")==0;
        const char* capture=after_shove?"walk-after.bmp":std::strcmp(args,"--capture")==0?"walk-before.bmp":nullptr;
        if(capture||std::strcmp(args,"--smoke")==0){
            const auto ok=prove(window,app,capture,after_shove);DestroyWindow(window);return ok?0:1;
        }
        ShowWindow(window,show);UpdateWindow(window);
        MSG msg{};BOOL has=0;
        while((has=GetMessage(&msg,nullptr,0,0))>0){TranslateMessage(&msg);DispatchMessage(&msg);}
        return has<0?1:static_cast<int>(msg.wParam);
    }catch(const std::exception& e){MessageBoxA(nullptr,e.what(),"Black Engine: Walkable Lab",MB_ICONERROR);return 1;}
}
