
#pragma once
#include "impact_model.h"
#include <algorithm>
#include <cwchar>
#include <string_view>

namespace black::two_d::angular::sample {
inline constexpr COLORREF backdrop=RGB(13,22,34);
inline void paint_impact(HDC dc,RECT client,const Lab& model,bool paused) {
    const auto brush=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,backdrop); FillRect(dc,&client,brush);
    const double scale=std::min(double(client.right-client.left)/640,double(client.bottom-client.top)/384);
    if(!(scale>0)) return;
    const double ox=client.left+(double(client.right-client.left)-640*scale)/2;
    const double oy=client.top+(double(client.bottom-client.top)-384*scale)/2;
    const auto screen=[&](Vector point){
        return POINT{std::lround(ox+point.x*scale),std::lround(oy+point.y*scale)};
    };
    const auto fill=[&](double l,double t,double r,double b,COLORREF color){
        const auto p=screen({l,t}),q=screen({r,b});
        const RECT region{p.x,p.y,q.x,q.y};
        SetDCBrushColor(dc,color); FillRect(dc,&region,brush);
    };
    const auto old_font=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
    const auto old_brush=SelectObject(dc,brush);
    const auto old_pen=SelectObject(dc,GetStockObject(NULL_PEN));
    SetBkMode(dc,TRANSPARENT);
    const auto text=[&](double x,double y,std::wstring_view label,COLORREF c){
        const auto p=screen({x,y}); SetTextColor(dc,c);
        TextOutW(dc,p.x,p.y,label.data(),static_cast<int>(label.size()));
    };
    constexpr COLORREF white=RGB(231,241,250), muted=RGB(154,178,201),accent=RGB(100,233,193);
    text(18,15,L"BLACK ENGINE   /   PHYSICS WORKBENCH",accent);
    text(18,37,L"IMPACT LAB   |   Same crate. Same 200-unit impulse. Different hit point.",white);
    for(const double left:{18.,326.}) {
        fill(left,68,left+296,320,RGB(27,45,63));
        fill(left+1,69,left+295,319,RGB(18,32,47));
        for(int i=1;i<14;++i) {
            const double x=left+20*i;
            fill(x,109,x+1,270,RGB(27,45,63));
        }
        for(int i=0;i<9;++i) {
            const double y=110+20*i;
            fill(left+1,y,left+295,y+1,RGB(27,45,63));
        }
    }
    text(30,81,L"01   CENTER HIT",RGB(98,209,244));
    text(338,81,L"02   CORNER HIT",RGB(177,168,250));
    for(std::size_t n=0;n<2;++n) {
        const auto& b=model.crates()[n];
        const double left=n==0?18:326, origin=n==0?111:419, impact_y=n==0?183:159;
        const auto material=n==0?RGB(62,161,205):RGB(121,113,216);
        const auto stripe=n==0?RGB(139,226,250):RGB(214,204,255);
        const auto local_rect=[&](double l,double t,double r,double bot,COLORREF color){
            const auto v=std::array{Vector{l,t},Vector{r,t},Vector{r,bot},Vector{l,bot}};
            POINT points[4];
            for(std::size_t k=0;k<v.size();++k) points[k]=screen(world_point(b,v[k]));
            SetDCBrushColor(dc,color); Polygon(dc,points,4);
        };
        fill(origin-59,impact_y-1,origin-28,impact_y+1,model.fired()?RGB(61,99,111):accent);
        const POINT arrow[]{screen({origin-35,impact_y-4}),screen({origin-28,impact_y}),
                            screen({origin-35,impact_y+4})};
        SetDCBrushColor(dc,model.fired()?RGB(61,99,111):accent); Polygon(dc,arrow,3);
        local_rect(-28,-24,28,24,RGB(113,131,152));
        local_rect(-25,-21,25,21,material);
        local_rect(-22,-18,22,-12,stripe);
        local_rect(-22,12,22,17,RGB(32,53,75));
        local_rect(-4,-4,4,4,white);
        const auto mark=world_point(b,{-b.half.x,n==0?0:-b.half.y});
        fill(mark.x-2,mark.y-2,mark.x+2,mark.y+2,accent);
        wchar_t readout[110]{};
        std::swprintf(readout,110,L"Linear %.0f u/s   |   Spin %.2f rad/s",
                      b.velocity.x,std::abs(b.spin));
        text(left+12,281,readout,white);
        text(left+12,301,n==0?L"No lever arm. No spin.":L"Off center. The lever arm creates torque.",muted);
    }
    const auto status=paused?L"PAUSED":!model.fired()?L"READY":model.elapsed()==Lab::stop_ticks?L"COMPLETE":L"RUNNING";
    text(18,334,status,accent);
    text(18,356,L"[Enter] Apply both impulses    [Space] Pause    [N] Step    [R] Reset    [Esc] Exit",white);
    SelectObject(dc,old_pen); SelectObject(dc,old_brush); SelectObject(dc,old_font);
}
} // namespace black::two_d::angular::sample
