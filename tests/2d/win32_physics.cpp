
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "physics_sandbox.h"
#include "fixed_step2d.h"
#include "rigid_fixture.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <string>
#include <string_view>

namespace p=black::two_d::physics;
namespace s=p::sample;
namespace r=black::two_d::rigid;
struct State {
    s::Sandbox sandbox;
    black::two_d::FixedStep2D clock;
    bool paused=false;
    std::unique_ptr<r::sample::Scene> rigid;
    std::size_t warm=0;
    bool failed=false, markers=true;
    void choose(s::Room room) { rigid.reset(); sandbox.reset(room); clock.reset(); paused=false; }
    void choose_rigid() {
        rigid=std::make_unique<r::sample::Scene>(); clock.reset(); paused=false; failed=false; warm=0;
    }
    void tick() {
        if(!rigid) { sandbox.tick(); return; }
        if(!failed) { const auto step=rigid->tick(); failed=!step.advanced; warm=step.warm_points; }
    }
};
static void fill(HDC dc,RECT r,COLORREF color) {
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
static void draw(HWND window,HDC dc,const State& st) {
    RECT client{}; GetClientRect(window,&client);
    fill(dc,client,RGB(14,22,32));
    const auto scale=std::min(double(client.right)/s::width,double(client.bottom)/(s::height+100));
    if(scale<=0) return;
    const auto cx=(double(client.right)-s::width*scale)*.5;
    const auto cy=(double(client.bottom)-(s::height+100)*scale)*.5;
    const auto x=[&](double v){return LONG(std::lround(cx+v*scale));};
    const auto y=[&](double v){return LONG(std::lround(cy+v*scale));};
    const auto box=[&](double l,double t,double r,double b,COLORREF c){
        fill(dc,{x(l),y(t),x(r),y(b)},c);
    };
    const auto label=[&](double l,double t,const std::wstring& msg,COLORREF c){
        SetTextColor(dc,c); TextOutW(dc,x(l),y(t),msg.data(),static_cast<int>(msg.size()));
    };
    SetBkMode(dc,TRANSPARENT);
    const auto old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
    const COLORREF white=RGB(225,237,248),steel=RGB(85,106,129);
    label(18,9,L"BLACK ENGINE   /   PHYSICS WORKBENCH",white);
    label(18,31,L"[1] Bounce & friction     [2] Mass & momentum     [3] Thin-wall     [4] Crate stack     [5] Rotating crates",white);
    box(18,61,622,373,RGB(22,35,48));
    for(int u=40;u<620;u+=20) box(u,65,u+1,372,RGB(29,46,63));
    for(int v=70;v<374;v+=20) box(18,v,622,v+1,RGB(29,46,63));
    if(st.rigid) {
        const auto& scene=*st.rigid;
        const auto& world=scene.world();
        const auto px=[](double units){ return 320+units*28; };
        const auto py=[](double units){ return 302+units*28; };
        if(world.read(scene.floor())) box(px(-10),py(0),px(10),py(.8),steel);
        const auto old_brush=SelectObject(dc,GetStockObject(DC_BRUSH));
        const auto old_pen=SelectObject(dc,GetStockObject(NULL_PEN));
        const COLORREF palette[]={RGB(76,205,234),RGB(164,160,253),RGB(101,228,190),RGB(123,183,238)};
        std::size_t index=0;
        for(auto id:scene.actors()) {
            const auto body=world.read(id).value();
            const auto poly=[&](double l,double t,double right,double b,COLORREF color){
                const auto local=std::array{r::Vector{l,t},r::Vector{right,t},
                    r::Vector{right,b},r::Vector{l,b}};
                POINT points[4];
                for(std::size_t k=0;k<local.size();++k) {
                    const auto q=black::two_d::angular::world_point(body,local[k]);
                    points[k]={x(px(q.x)),y(py(q.y))};
                }
                SetDCBrushColor(dc,color); Polygon(dc,points,4);
            };
            poly(-body.half.x,-body.half.y,body.half.x,body.half.y,palette[index++%4]);
            poly(-.76*body.half.x,-.74*body.half.y,.76*body.half.x,-.40*body.half.y,white);
            poly(-.12,-.12,.12,.12,RGB(25,49,69));
        }
        SelectObject(dc,old_pen); SelectObject(dc,old_brush);
        if(st.markers)
            for(const auto& contact:world.contacts()) {
                const auto cx0=px(contact.point.x),cy0=py(contact.point.y);
                box(cx0-2,cy0-2,cx0+2,cy0+2,RGB(255,235,118));
            }
        label(18,389,L"ROTATING CRATES   /   Corner landing, warm contacts and a crooked pile",white);
        const auto status=st.failed?L"  /  STEP REJECTED":st.paused?L"  /  PAUSED":L"";
        label(18,409,L"Contact points: "+std::to_wstring(world.contacts().size())+
            L"    Reused this tick: "+std::to_wstring(st.warm)+status,white);
        label(18,430,L"[Enter] Kick   [D] Drop floor   [M] Markers   [Space] Pause   [N] Step   [R] Reset",white);
        SelectObject(dc,old);
        return;
    }
    const auto rect=[&](const p::Body& b,COLORREF color,const bool highlight){
        box(b.center.x-b.half.x,b.center.y-b.half.y+43,b.center.x+b.half.x,b.center.y+b.half.y+43,color);
        if(highlight) box(b.center.x-b.half.x+2,b.center.y-b.half.y+45,
                          b.center.x+b.half.x-2,b.center.y-b.half.y+48,white);
    };
    for(const auto id:st.sandbox.fixtures()) rect(st.sandbox.world().read(id).value(),steel,false);
    const COLORREF colors[]={RGB(76,205,234),RGB(164,160,253),RGB(101,228,190)};
    std::size_t i=0;
    for(const auto id:st.sandbox.actors()) rect(st.sandbox.world().read(id).value(),colors[i++%3],true);
    for(const auto& contact:st.sandbox.world().contacts()) {
        const auto a=st.sandbox.world().read(contact.a).value();
        const auto b=st.sandbox.world().read(contact.b).value();
        const auto& moving=a.mass!=0?a:b;
        const auto n=a.mass!=0?contact.normal:contact.normal*(-1);
        const auto start=moving.center-p::Vector{n.x*moving.half.x,n.y*moving.half.y};
        SetDCPenColor(dc,RGB(248,246,165));
        const auto pen=SelectObject(dc,GetStockObject(DC_PEN));
        MoveToEx(dc,x(start.x),y(start.y+43),nullptr);
        LineTo(dc,x(start.x+n.x*24),y(start.y+43+n.y*24));
        SelectObject(dc,pen);
    }
    std::wstring name;
    switch(st.sandbox.room()) {
        case s::Room::material: name=L"BOUNCE & FRICTION  /  Three materials, same fall"; break;
        case s::Room::impact: name=L"MASS & MOMENTUM  /  1 kg vs 3 kg"; break;
        case s::Room::thin_wall: name=L"THIN-WALL COLLISION  /  150 units per tick vs 2-unit wall"; break;
        case s::Room::stacks: name=L"CRATE STACK  /  The dropped crate settles. Enter kicks the top crate."; break;
    }
    const auto& sandbox=st.sandbox;
    label(18,389,name,white);
    const auto status=sandbox.last()!=p::Status::advanced?L"   /   STEP REJECTED":
        st.paused?L"   /   PAUSED":L"";
        label(18,409,L"Impacts: "+std::to_wstring(sandbox.hits())+
L"    Grounded: "+std::to_wstring(sandbox.held())+status,white);
    label(18,430,L"[Space] Pause     [N] Step     [Enter] Impulse     [R] Reset     [Esc] Exit",white);
    SelectObject(dc,old);
}
static LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM key,LPARAM data) {
    if(message==WM_NCCREATE) {
        const auto create=reinterpret_cast<CREATESTRUCTW*>(data);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    const auto st=reinterpret_cast<State*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    switch(message) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{}; const auto dc=BeginPaint(window,&ps);
            if(st) {
                try { draw(window,dc,*st); } catch(...) { PostQuitMessage(1); }
            }
            EndPaint(window,&ps); return 0;
        }
        case WM_KEYDOWN:
            if(st&&(data&(1L<<30))==0) {
                try {
                    switch(key) {
                        case '1': st->choose(s::Room::material); break;
                        case '2': st->choose(s::Room::impact); break;
                        case '3': st->choose(s::Room::thin_wall); break;
                        case '4': st->choose(s::Room::stacks); break;
                        case '5': st->choose_rigid(); break;
                        case 'R': if(st->rigid) st->choose_rigid(); else st->choose(st->sandbox.room()); break;
                        case 'D': if(st->rigid) (void)st->rigid->remove_floor(); break;
                        case 'M': st->markers=!st->markers; break;
                        case VK_SPACE: st->paused=!st->paused; st->clock.reset(); break;
                        case 'N': if(st->paused) st->tick(); break;
                        case VK_RETURN: if(st->rigid) (void)st->rigid->kick(); else (void)st->sandbox.kick(); break;
                        case VK_ESCAPE: DestroyWindow(window); return 0;
                        default: return DefWindowProcW(window,message,key,data);
                    }
                    InvalidateRect(window,nullptr,FALSE);
                } catch(...) { PostQuitMessage(1); }
            }
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window,message,key,data);
}
int main(int argc,char** argv) try {
    const bool smoke=argc==2&&std::string_view(argv[1])=="--smoke";
    const bool rigid=argc==2&&std::string_view(argv[1])=="--rigid";
    if(argc>1&&!smoke&&!rigid) return 2;
    State st;
    const auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW cls{}; cls.hInstance=instance; cls.lpfnWndProc=procedure;
    cls.lpszClassName=L"BlackPhysicsWorkbench"; cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    if(!RegisterClassW(&cls)) return 1;
    const HWND w=CreateWindowExW(0,cls.lpszClassName,L"Black Engine - Physics Workbench",
        WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,960,730,nullptr,nullptr,instance,&st);
    if(!w) return 1;
    if(smoke) {
        SendMessageW(w,WM_KEYDOWN,'3',0);
        SendMessageW(w,WM_KEYDOWN,VK_SPACE,0);
        SendMessageW(w,WM_KEYDOWN,'N',0);
        const bool ccd=st.sandbox.room()==s::Room::thin_wall&&st.paused&&st.sandbox.hits()==1&&
            st.sandbox.world().read(st.sandbox.actors().front())->velocity.x<0;
        SendMessageW(w,WM_KEYDOWN,'R',0);
        const bool reset=!st.paused&&st.sandbox.hits()==0;
        SendMessageW(w,WM_KEYDOWN,'2',0);
        for(int i=0;i<80;++i) st.sandbox.tick();
        const bool impact=st.sandbox.hits()>0&&st.sandbox.last()==p::Status::advanced;
        SendMessageW(w,WM_KEYDOWN,'4',0);
        for(int i=0;i<180;++i) st.sandbox.tick();
        const bool stacked=st.sandbox.held()==9&&st.sandbox.hits()==1&&
            st.sandbox.last()==p::Status::advanced;
        SendMessageW(w,WM_KEYDOWN,VK_RETURN,0);
        for(int i=0;i<180;++i) st.sandbox.tick();
        const bool woke=st.sandbox.world().read(st.sandbox.actors().back())->center.x>350&&
            st.sandbox.last()==p::Status::advanced;
        SendMessageW(w,WM_KEYDOWN,'5',0);
        SendMessageW(w,WM_KEYDOWN,VK_SPACE,0);
        for(int i=0;i<420;++i) SendMessageW(w,WM_KEYDOWN,'N',0);
        const auto top=st.rigid->actors().back();
        const auto calm=st.rigid->world().read(top).value();
        const bool settled=calm.center.y<-1.5&&std::abs(calm.spin)<.05&&st.warm>0&&!st.failed;
        SendMessageW(w,WM_KEYDOWN,VK_RETURN,0);
        SendMessageW(w,WM_KEYDOWN,'N',0);
        const bool kicked=std::abs(st.rigid->world().read(top)->velocity.x)>1&&!st.failed;
        const auto device=GetDC(w);
        const auto dc=device?CreateCompatibleDC(device):nullptr;
        RECT size{}; GetClientRect(w,&size);
        const auto bmp=dc?CreateCompatibleBitmap(device,size.right,size.bottom):nullptr;
        const auto old=bmp?SelectObject(dc,bmp):nullptr;
        bool blit=false;
        if(old&&old!=HGDI_ERROR) {
            draw(w,dc,st); blit=GetPixel(dc,0,0)==RGB(14,22,32); SelectObject(dc,old);
        }
        if(bmp) DeleteObject(bmp);
        if(dc) DeleteDC(dc);
        if(device) ReleaseDC(w,device);
        SendMessageW(w,WM_KEYDOWN,VK_ESCAPE,0);
        const bool closed=!IsWindow(w);
        std::cout<<"Physics workbench: CCD="<<ccd<<" reset="<<reset<<" impact="<<impact
                 <<" stack="<<stacked<<" wake="<<woke<<" settled="<<settled<<" kicked="<<kicked<<" paint="<<blit<<" close="<<closed<<'\n';
        return ccd&&reset&&impact&&stacked&&woke&&settled&&kicked&&blit&&closed?0:1;
    }
    if(rigid) st.choose_rigid();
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
        if(!st.paused) {
            const auto time=st.clock.advance(std::chrono::duration<double>(now-last).count());
            for(std::uint32_t i=0;i<time.steps;++i) st.tick();
            if(time.steps) InvalidateRect(w,nullptr,FALSE);
        }
        last=now;
        MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
