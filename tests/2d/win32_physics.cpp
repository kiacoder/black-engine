
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "physics_sandbox.h"
#include "fixed_step2d.h"
#include "rigid_fixture.h"
#include "ccd_fixture.h"
#include <cwchar>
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
    enum class Compare { none,moving,continued,initial };
    Compare comparison=Compare::none;
    std::array<std::optional<r::sample::MovingComparisonState>,2> moving_results{};
    std::array<std::optional<r::sample::InitialContactComparison>,2> initial_results{};
    void choose_comparison(Compare selection) {
        rigid.reset(); ccd.reset(); ccd_result.reset(); comparison=selection;
        moving_results={}; initial_results={}; clock.reset(); paused=false;
    }
    std::unique_ptr<r::sample::Scene> rigid;
    std::optional<r::sample::ThrowCase> ccd;
    std::optional<r::sample::Comparison> ccd_result;
    void choose_ccd(r::sample::ThrowCase scenario) {
        comparison=Compare::none; rigid.reset(); ccd=scenario; ccd_result.reset(); clock.reset(); paused=false;
    }
    std::size_t warm=0;
    bool failed=false, markers=true;
    void choose(s::Room room) { comparison=Compare::none; rigid.reset(); ccd.reset(); ccd_result.reset(); sandbox.reset(room); clock.reset(); paused=false; }
    void choose_rigid() {
        comparison=Compare::none; ccd.reset(); ccd_result.reset(); rigid=std::make_unique<r::sample::Scene>(); clock.reset(); paused=false; failed=false; warm=0;
    }
    void tick() {
        if(ccd||comparison!=Compare::none) return;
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
    label(18,31,L"[1] Friction   [2] Momentum   [3] Thin-wall   [4] Stack   [5] Rotation   [6] Static CCD   [7] Moving CCD   [8] Full Tick   [9] Touching",white);
    box(18,61,622,373,RGB(22,35,48));
    for(int u=40;u<620;u+=20) box(u,65,u+1,372,RGB(29,46,63));
    for(int v=70;v<374;v+=20) box(18,v,622,v+1,RGB(29,46,63));
    if(st.comparison!=State::Compare::none) {
        const bool initial=st.comparison==State::Compare::initial;
        const bool continuing=st.comparison==State::Compare::continued;
        for(unsigned lane=0;lane<2;++lane) {
            const double left=18+306.0*lane,mid=left+148;
            box(left,65,left+296,368,RGB(14,26,38));
            for(int i=1;i<12;++i) box(left+25*i,108,left+25*i+1,315,RGB(29,46,63));
            box(mid,113,mid+1,310,steel);
            const auto title=initial?(lane==0?L"H-019: DRIFT FIRST":L"H-020: SOLVE CONTACT FIRST"):
                continuing?(lane==0?L"H-018: STOP AT CONTACT":L"H-019: FINISH THE TICK"):
                (lane==0?L"BETWEEN-TICK CHECK OFF":L"MOVING-BOX CCD ON");
            label(left+12,78,title,white);
            const auto body=[&](r::Box b,COLORREF tint) {
                const auto px=mid+b.center.x*(initial?51.0:60.0);
                const auto radius=b.half.x*58;
                box(px-radius,210-radius,px+radius,210+radius,tint);
                box(px-.68*radius,212-.73*radius,px+.68*radius,214-.73*radius,white);
                const auto arrow=b.velocity.x<0?L"<":L">";
                label(px-4,201,arrow,RGB(14,22,32));
            };
            if(initial) {
                box(mid-2,129,mid+2,292,steel);
                const auto& result=st.initial_results[lane];
                body(result?result->crate:r::sample::touching_crate(),RGB(164,160,253));
                label(left+12,332,!result?L"Crate starts flush with the thin wall":
                    lane==0?L"Missed contact: crate crossed the wall":L"Contact resolved at start: crate rebounds",white);
                continue;
            }
            const auto& result=st.moving_results[lane];
            body(result?result->left:r::sample::moving_left(),RGB(164,160,253));
            body(result?result->right:r::sample::moving_right(),RGB(89,220,192));
            if(!result) label(left+12,332,L"Both crates approach at 150 units/s",white);
            else if(continuing) label(left+12,332,lane==0?L"Hit at 6.67 ms; 10 ms left unspent":
                               L"Hit at 6.67 ms; rebound for the last 10 ms",white);
            else if(lane==0) label(left+12,332,L"Missed contact: crates swapped sides",white);
            else if(const auto t=result->step.first_impact) {
                wchar_t line[90]{};
                std::swprintf(line,90,L"Contact at %.2f ms: velocities reverse",*t*(1000.0/60));
                label(left+12,332,line,white);
            } else label(left+12,332,L"No certified contact",white);
        }
        label(18,389,initial?L"TOUCHING AT START   /   Identical starting pose and incoming velocity":
            continuing?L"FULL TICK   /   The first impact is the same; only the remaining drift changes":
            L"MOVING CRATES   /   Identical inputs, one 60 Hz tick",white);
        label(18,411,L"[Enter] Simulate one tick    [R] Reset    [Esc] Exit",white);
        SelectObject(dc,old);
        return;
    }
    if(st.ccd) {
        const auto start=r::sample::ccd_actor(*st.ccd);
        const auto wall=r::sample::ccd_wall(*st.ccd);
        const auto brush=SelectObject(dc,GetStockObject(DC_BRUSH));
        const auto null_pen=SelectObject(dc,GetStockObject(NULL_PEN));
        for(unsigned lane=0;lane<2;++lane) {
            const double left=18+306.0*lane, cx0=left+148;
            const auto body=!st.ccd_result?start:lane==0?st.ccd_result->discrete:st.ccd_result->continuous;
            const COLORREF color=lane==0?RGB(169,158,246):RGB(89,220,192);
            const auto paint_box=[&](const r::Box& b,COLORREF tint,bool outline) {
                const auto corners=black::two_d::angular::corners(b);
                POINT points[5];
                for(std::size_t i=0;i<corners.size();++i)
                    points[i]={x(cx0+corners[i].x*25),y(212+corners[i].y*25)};
                points[4]=points[0];
                if(outline) {
                    const auto pen=SelectObject(dc,GetStockObject(DC_PEN));
                    SetDCPenColor(dc,tint); Polyline(dc,points,5); SelectObject(dc,pen);
                } else {
                    SetDCBrushColor(dc,tint); Polygon(dc,points,4);
                }
            };
            box(left,65,left+296,368,RGB(14,26,38));
            for(int i=1;i<12;++i) box(left+25*i,108,left+25*i+1,315,RGB(29,46,63));
            for(int i=0;i<9;++i) box(left+2,112+23*i,left+294,113+23*i,RGB(29,46,63));
            label(left+12,78,lane==0?L"BETWEEN-TICK CHECK OFF":L"CONTINUOUS CHECK ON",color);
            paint_box(wall,RGB(245,219,120),false);
            if(st.ccd_result) {
                paint_box(start,steel,true);
                if(lane==0) {
                    const auto mid=r::pose_at(start,{start.velocity*(1.0/60),start.spin/60},.5);
                    paint_box(mid,RGB(243,220,140),true);
                    label(left+12,309,L"Yellow outline: halfway pose",RGB(243,220,140));
                }
            }
            paint_box(body,color,false);
            const auto mark=black::two_d::angular::world_point(body,{.63*body.half.x,0});
            box(cx0+25*mark.x-2,210+25*mark.y,cx0+25*mark.x+2,214+25*mark.y,white);
            if(st.ccd_result) {
                if(lane==0) label(left+12,333,L"No contact at start or end",white);
                else if(const auto t=st.ccd_result->after.first_impact) {
                    wchar_t line[90]{};
                    std::swprintf(line,90,L"First contact at %.2f ms of 16.67 ms",*t*(1000.0/60));
                    label(left+12,333,line,white);
                } else label(left+12,333,L"No certified contact",white);
            } else label(left+12,333,L"Same start pose and velocities",white);
        }
        SelectObject(dc,null_pen); SelectObject(dc,brush);
        label(18,389,*st.ccd==r::sample::ThrowCase::toss?
            L"FAST TOSS   /   Crosses the thin wall between two sampled poses":
            L"SPIN IN PLACE   /   The center starts still; a corner reaches the wall mid-tick",white);
        label(18,411,L"[Enter] Simulate one tick    [T] Toggle toss / spin    [R] Reset    [Esc] Exit",white);
        SelectObject(dc,old);
        return;
    }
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
                        case '7': st->choose_comparison(State::Compare::moving); break;
                        case '8': st->choose_comparison(State::Compare::continued); break;
                        case '9': st->choose_comparison(State::Compare::initial); break;
                        case '6': st->choose_ccd(r::sample::ThrowCase::toss); break;
                        case 'T': if(st->ccd) st->choose_ccd(*st->ccd==r::sample::ThrowCase::toss?
                            r::sample::ThrowCase::spin:r::sample::ThrowCase::toss); break;
                        case 'R': if(st->comparison!=State::Compare::none) st->choose_comparison(st->comparison); else if(st->ccd) st->choose_ccd(*st->ccd); else if(st->rigid) st->choose_rigid(); else st->choose(st->sandbox.room()); break;
                        case 'D': if(st->rigid) (void)st->rigid->remove_floor(); break;
                        case 'M': st->markers=!st->markers; break;
                        case VK_SPACE: st->paused=!st->paused; st->clock.reset(); break;
                        case 'N': if(st->paused) st->tick(); break;
                        case VK_RETURN:
                            if(st->comparison==State::Compare::initial) {
                                st->initial_results[0]=r::sample::run_initial_contact(false);
                                st->initial_results[1]=r::sample::run_initial_contact(true);
                            } else if(st->comparison!=State::Compare::none) {
                                const bool carry=st->comparison==State::Compare::continued;
                                st->moving_results[0]=r::sample::run_moving_comparison(carry);
                                st->moving_results[1]=r::sample::run_moving_comparison(true,1,false,0,48,carry?3u:0u);
                            } else if(st->ccd) st->ccd_result=r::sample::compare_ccd(*st->ccd);
                            else if(st->rigid) (void)st->rigid->kick();
                            else (void)st->sandbox.kick();
                            break;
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
    const bool ccd_lab=argc==2&&std::string_view(argv[1])=="--ccd";
    const bool moving_lab=argc==2&&std::string_view(argv[1])=="--moving-ccd";
    const bool full_tick_lab=argc==2&&std::string_view(argv[1])=="--full-tick";
    const bool touching_lab=argc==2&&std::string_view(argv[1])=="--touching";
    if(argc>1&&!smoke&&!rigid&&!ccd_lab&&!moving_lab&&!full_tick_lab&&!touching_lab) return 2;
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
        SendMessageW(w,WM_KEYDOWN,'6',0);
        SendMessageW(w,WM_KEYDOWN,VK_RETURN,0);
        const bool toss=st.ccd_result&&st.ccd_result->after.ccd_hits==1&&
            st.ccd_result->continuous.center.x<0&&st.ccd_result->discrete.center.x>0;
        SendMessageW(w,WM_KEYDOWN,'T',0);
        SendMessageW(w,WM_KEYDOWN,VK_RETURN,0);
        const bool spin=st.ccd==r::sample::ThrowCase::spin&&st.ccd_result&&
            st.ccd_result->after.first_impact&&std::abs(st.ccd_result->continuous.angle)<1&&
            std::abs(st.ccd_result->discrete.angle)>3;
        SendMessageW(w,WM_KEYDOWN,'7',0);
        const bool moving_start=st.comparison==State::Compare::moving&&!st.moving_results[0]&&!st.moving_results[1];
        SendMessageW(w,WM_KEYDOWN,VK_RETURN,0);
        const auto& before=st.moving_results[0]; const auto& after=st.moving_results[1];
        const bool moving=moving_start&&before&&after&&before->left.center.x>before->right.center.x&&
            after->left.center.x<after->right.center.x&&after->step.first_impact&&
            after->left.velocity.x<0&&after->right.velocity.x>0;
        SendMessageW(w,WM_KEYDOWN,'8',0);
        SendMessageW(w,WM_KEYDOWN,VK_RETURN,0);
        const auto& clipped=st.moving_results[0]; const auto& continued=st.moving_results[1];
        const bool full_tick=st.comparison==State::Compare::continued&&clipped&&continued&&
            clipped->step.first_impact==continued->step.first_impact&&clipped->step.first_impact&&
            std::abs(clipped->left.center.x+.5)<.001&&std::abs(continued->left.center.x+2)<.001;
        SendMessageW(w,WM_KEYDOWN,'9',0);
        SendMessageW(w,WM_KEYDOWN,VK_RETURN,0);
        const bool touching=st.comparison==State::Compare::initial&&st.initial_results[0]&&st.initial_results[1]&&
            st.initial_results[0]->crate.center.x>0&&st.initial_results[1]->crate.center.x<-2&&
            st.initial_results[1]->step.ccd_initial_pairs==1;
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
                 <<" stack="<<stacked<<" wake="<<woke<<" settled="<<settled<<" kicked="<<kicked<<" toss="<<toss<<" spin="<<spin<<" moving="<<moving<<" full_tick="<<full_tick<<" touching="<<touching<<" paint="<<blit<<" close="<<closed<<'\n';
        return ccd&&reset&&impact&&stacked&&woke&&settled&&kicked&&toss&&spin&&moving&&full_tick&&touching&&blit&&closed?0:1;
    }
    if(rigid) st.choose_rigid();
    if(ccd_lab) st.choose_ccd(r::sample::ThrowCase::toss);
    if(moving_lab||full_tick_lab||touching_lab) st.choose_comparison(touching_lab?State::Compare::initial:
        full_tick_lab?State::Compare::continued:State::Compare::moving);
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
            black::two_d::FixedStepResult2D time;
            if(st.clock.try_advance(std::chrono::duration<double>(now-last).count(),time)) {
                for(std::uint32_t i=0;i<time.steps;++i) st.tick();
                if(time.steps) InvalidateRect(w,nullptr,FALSE);
            } else {
                std::cerr<<"invalid physics frame delta\n";
            }
        }
        last=now;
        MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
