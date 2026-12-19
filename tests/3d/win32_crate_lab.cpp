#include "physics3d/crate_lab.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

using namespace black::crate_lab;
namespace {
using Clock = std::chrono::steady_clock;
Vec operator+(Vec a, Vec b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Vec operator*(Vec a,float s) { return {a.x*s,a.y*s,a.z*s}; }
float dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec cross(Vec a,Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
Vec rotate(Rotation q, Vec p) {
    const Vec u{q.x,q.y,q.z}, t=cross(u,p)*2;
    return p+t*q.w+cross(u,t);
}
struct View {
    Vec right, up, eye;
    float cx, cy, scale;
    View(int w, int h, float angle): cx(w*.5f),cy(h*.58f),scale(std::min(w/19.f,h/11.f)) {
        const float c=std::cos(angle),s=std::sin(angle);
        right={c,0,-s}; up={-.47f*s,.882666f,-.47f*c}; eye={.882666f*s,.47f,.882666f*c};
    }
    POINT point(Vec p) const {
        return {std::lround(cx+dot(p,right)*scale),std::lround(cy-dot(p,up)*scale)};
    }
};
struct Face { std::array<POINT,4> p; float depth; COLORREF rgb; };
COLORREF shade(COLORREF c,float k) {
    return RGB(static_cast<int>(GetRValue(c)*k),static_cast<int>(GetGValue(c)*k),static_cast<int>(GetBValue(c)*k));
}
void box_faces(std::vector<Face>& faces,const View& view,const Pose& pose,COLORREF base) {
    std::array<Vec,8> p{};
    for (unsigned i=0;i<8;++i)
        p[i]=pose.position+rotate(pose.rotation,{(i&1?1:-1)*pose.half.x,
            (i&2?1:-1)*pose.half.y,(i&4?1:-1)*pose.half.z});
    constexpr unsigned ids[6][4]={{0,4,6,2},{1,3,7,5},{0,1,5,4},{2,6,7,3},{0,2,3,1},{4,5,7,6}};
    constexpr Vec normals[6]={{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
    for (unsigned i=0;i<6;++i) {
        const auto n=rotate(pose.rotation,normals[i]);
        if (dot(n,view.eye)<=.001f) continue;
        Face f{};
        f.rgb=shade(base,.54f+.44f*std::max(0.f,dot(n,Vec{-.31f,.8f,.51f})));
        for (unsigned j=0;j<4;++j) {
            const auto v=p[ids[i][j]];
            f.p[j]=view.point(v); f.depth+=dot(v,view.eye)*.25f;
        }
        faces.push_back(f);
    }
}
void polygon(HDC dc,const Face& f) {
    SetDCBrushColor(dc,f.rgb); SetDCPenColor(dc,shade(f.rgb,.55f));
    Polygon(dc,f.p.data(),4);
}
void label(HDC dc,int x,int y,const char* s,COLORREF c) {
    SetTextColor(dc,c); TextOutA(dc,x,y,s,static_cast<int>(std::strlen(s)));
}
struct App {
    Lab lab;
    Scene scene=Scene::impact;
    bool paused=false,failed=false;
    float angle=.48f;
    unsigned long ticks=0;
    Clock::time_point last=Clock::now();
    double carry=0;
    std::string action="Ready";
    void reset(Scene next) {
        scene=next; lab.reset(next); ticks=0; carry=0; failed=false; action="Ready";
    }
    void step() { if (!failed) { failed=!lab.tick(); ++ticks; } }
    void update() {
        const auto now=Clock::now();
        const double elapsed=std::chrono::duration<double>(now-last).count();
        last=now;
        if (paused || failed) { carry=0; return; }
        carry+=std::min(elapsed,.10);
        while (carry>=Lab::step_seconds && !failed) { step(); carry-=Lab::step_seconds; }
    }
    void draw(HDC dc,int w,int h) const {
        const View view(w,h,angle);
        const auto poses=lab.poses();
        RECT frame{0,0,w,h};
        FillRect(dc,&frame,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        SelectObject(dc,GetStockObject(DC_BRUSH));
        SelectObject(dc,GetStockObject(DC_PEN));
        std::vector<Face> faces;
        box_faces(faces,view,poses.front(),RGB(60,79,98));
        for (const auto& f:faces) polygon(dc,f);
        faces.clear();
        SetDCPenColor(dc,RGB(56,76,94));
        for (int i=-8;i<=8;++i) {
            const auto a=view.point({static_cast<float>(i),.002f,-5});
            const auto b=view.point({static_cast<float>(i),.002f,5});
            MoveToEx(dc,a.x,a.y,nullptr); LineTo(dc,b.x,b.y);
        }
        for (int i=-5;i<=5;++i) {
            const auto a=view.point({-8,.002f,static_cast<float>(i)});
            const auto b=view.point({8,.002f,static_cast<float>(i)});
            MoveToEx(dc,a.x,a.y,nullptr); LineTo(dc,b.x,b.y);
        }
        for (std::size_t i=1;i<poses.size();++i) {
            const COLORREF color=poses[i].fixed ? RGB(126,149,170)
                : i==poses.size()-1 ? RGB(90,224,246)
                : poses[i].active ? RGB(115,159,208) : RGB(114,161,152);
            box_faces(faces,view,poses[i],color);
        }
        std::stable_sort(faces.begin(),faces.end(),[](const Face& a,const Face& b){return a.depth<b.depth;});
        for (const auto& f:faces) polygon(dc,f);
        SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc,TRANSPARENT);
        const char* title=scene==Scene::impact?"01 / CENTER vs CORNER":scene==Scene::ramp?"02 / RAMP DROP":"03 / FIVE-CRATE STACK";
        label(dc,22,18,"BLACK ENGINE   /   3D CRATE LAB",RGB(220,243,255));
        label(dc,22,41,title,RGB(112,228,249));
        char status[180]{};
        const auto& p=poses.back();
        std::snprintf(status,sizeof(status),"CPU | Jolt reference | 60 Hz | Tick %lu | %s | %s | Spin %.2f rad/s",
            ticks,failed?"SIM ERROR":paused?"Paused":p.active?"Running":"At rest",action.c_str(),
            std::sqrt(dot(p.spin,p.spin)));
        label(dc,22,66,status,RGB(182,208,225));
        label(dc,22,std::max(90,h-45),"1 Impact   2 Ramp   3 Stack   C Center shove   V Corner shove",RGB(220,243,255));
        label(dc,22,std::max(109,h-24),"Space Pause   N Step (paused)   R Reset   Left/Right Orbit",RGB(151,177,200));
    }
};
LRESULT CALLBACK proc(HWND window,UINT message,WPARAM key,LPARAM data) {
    if (message==WM_NCCREATE) {
        auto* create=reinterpret_cast<CREATESTRUCT*>(data);
        SetWindowLongPtr(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* a=reinterpret_cast<App*>(GetWindowLongPtr(window,GWLP_USERDATA));
    try {
        switch(message) {
        case WM_CREATE: return SetTimer(window,1,16,nullptr) ? 0 : -1;
        case WM_TIMER:
            a->update(); InvalidateRect(window,nullptr,FALSE); return 0;
        case WM_GETMINMAXINFO: {
            auto* m=reinterpret_cast<MINMAXINFO*>(data);
            m->ptMinTrackSize={660,440}; return 0;
        }
        case WM_ERASEBKGND:return 1;
        case WM_KEYDOWN:
            if ((data & (1L<<30)) && key!=VK_LEFT && key!=VK_RIGHT) return 0;
            switch(key) {
                case '1':a->reset(Scene::impact);break;
                case '2':a->reset(Scene::ramp);break;
                case '3':a->reset(Scene::stack);break;
                case 'R':a->reset(a->scene);break;
                case 'C':if(!a->failed){a->lab.shove(false);a->action="Center shove";}break;
                case 'V':if(!a->failed){a->lab.shove(true);a->action="Corner shove";}break;
                case VK_SPACE:a->paused=!a->paused;a->last=Clock::now();a->carry=0;break;
                case VK_LEFT:a->angle=std::remainder(a->angle-.09f,6.283185f);break;
                case VK_RIGHT:a->angle=std::remainder(a->angle+.09f,6.283185f);break;
                case 'N':if(a->paused)a->step();break;
                case VK_ESCAPE: DestroyWindow(window); return 0;
                default:break;
            }
            InvalidateRect(window,nullptr,FALSE);return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            RECT r{}; GetClientRect(window,&r);
            const HDC dc=BeginPaint(window,&ps);
            if (r.right>0 && r.bottom>0) {
                const auto mem=CreateCompatibleDC(dc);
                const auto bmp=mem?CreateCompatibleBitmap(dc,r.right,r.bottom):nullptr;
                if (bmp) {
                    const auto old=SelectObject(mem,bmp);
                    a->draw(mem,r.right,r.bottom);
                    BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);
                    SelectObject(mem,old);
                    DeleteObject(bmp);
                }
                if (mem) DeleteDC(mem);
            }
            EndPaint(window,&ps);return 0;
        }
        case WM_DESTROY: KillTimer(window,1);PostQuitMessage(0);return 0;
        default: break;
        }
    } catch (const std::exception&) {
        PostQuitMessage(1);return 0;
    }
    return DefWindowProc(window,message,key,data);
}
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR args,int show) {
    try {
        App app;
        WNDCLASS c{};
        c.lpfnWndProc=proc; c.hInstance=instance; c.lpszClassName=TEXT("BlackCrateLab");
        c.hCursor=LoadCursor(nullptr,IDC_ARROW);
        if (!RegisterClass(&c)) return 1;
        const HWND w=CreateWindow(c.lpszClassName,TEXT("Black Engine | 3D Crate Lab"),
            WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,960,660,
            nullptr,nullptr,instance,&app);
        if (!w) return 1;
        if (std::strcmp(args,"--smoke")==0) {
            SendMessage(w,WM_KEYDOWN,VK_SPACE,0);
            SendMessage(w,WM_KEYDOWN,'2',0);
            for (int i=0;i<180;++i) SendMessage(w,WM_KEYDOWN,'N',0);
            const bool ramp=app.ticks==180 && app.lab.poses().back().position.x>0;
            SendMessage(w,WM_KEYDOWN,'3',0);
            SendMessage(w,WM_KEYDOWN,'V',0);
            const bool spin=dot(app.lab.poses().back().spin,app.lab.poses().back().spin)>4;
            const auto dc=GetDC(w), mem=CreateCompatibleDC(dc);
            const auto bmp=CreateCompatibleBitmap(dc,960,640);
            bool paint=false;
            if(mem && bmp) {
                const auto old=SelectObject(mem,bmp);
                app.draw(mem,960,640);
                const auto pixel=GetPixel(mem,480,371);
                paint=pixel!=CLR_INVALID && pixel!=RGB(0,0,0);
                SelectObject(mem,old);
            }
            if(bmp) DeleteObject(bmp);
            if(mem) DeleteDC(mem);
            if(dc) ReleaseDC(w,dc);
            DestroyWindow(w);
            return ramp && spin && paint && !app.failed ? 0 : 1;
        }
        ShowWindow(w,show); UpdateWindow(w);
        MSG msg{};
        BOOL has=0;
        while((has=GetMessage(&msg,nullptr,0,0))>0) {
            TranslateMessage(&msg);DispatchMessage(&msg);
        }
        return has<0 ? 1 : static_cast<int>(msg.wParam);
    } catch (const std::exception& e) {
        MessageBoxA(nullptr,e.what(),"Black Engine: 3D Crate Lab",MB_ICONERROR);return 1;
    }
}
