#pragma once
#include "circuit_art.h"
#include "circuit_ui.h"
#include "sample_frontend.h"
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>
#include <windows.h>

namespace black::two_d::sample {
inline std::wstring time_text(std::uint64_t ticks) {
    std::wostringstream out;
    out<<std::fixed<<std::setprecision(2)<<static_cast<double>(ticks)/60.0<<L"s";
    return out.str();
}
inline std::wstring comparison_text(std::uint64_t live,std::uint64_t ghost) {
    if(live==ghost)return L"TIED";
    return (live<ghost?L"-":L"+")+time_text(live<ghost?ghost-live:live-ghost);
}
namespace paint {
inline constexpr COLORREF bg=RGB(9,15,25),panel=RGB(17,28,44),card=RGB(22,39,58),
    ink=RGB(237,247,255),muted=RGB(160,184,207),accent=RGB(107,244,221),stroke=RGB(49,72,95);
inline RECT bounds(ui::Bounds b) noexcept {return {b.x,b.y,b.x+b.w,b.y+b.h};}
inline void fill(HDC dc,ui::Bounds b,COLORREF color) {
    const auto rect=bounds(b);
    SetDCBrushColor(dc,color);
    FillRect(dc,&rect,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
inline void frame(HDC dc,ui::Bounds b,COLORREF color) {
    const auto rect=bounds(b);
    SetDCBrushColor(dc,color);
    FrameRect(dc,&rect,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
struct Fonts {
    HFONT hero=CreateFontW(-40,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    HFONT title=CreateFontW(-21,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    HFONT body=CreateFontW(-15,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    ~Fonts(){if(hero)DeleteObject(hero);if(title)DeleteObject(title);if(body)DeleteObject(body);}
};
enum class Type { body,title,hero };
inline void line(HDC dc,ui::Bounds box,std::wstring_view text,COLORREF rgb=ink,
                 Type type=Type::body,UINT align=DT_LEFT) {
    static Fonts fonts;
    const auto font=type==Type::hero?fonts.hero:type==Type::title?fonts.title:fonts.body;
    const auto old=SelectObject(dc,font?static_cast<HGDIOBJ>(font):GetStockObject(DEFAULT_GUI_FONT));
    auto rect=bounds(box);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,rgb);
    DrawTextW(dc,text.data(),static_cast<int>(text.size()),&rect,
              align|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    if(old&&old!=HGDI_ERROR)SelectObject(dc,old);
}
inline bool stage(HDC dc,ui::Bounds box,const std::vector<std::uint32_t>& pixels) noexcept {
    const auto fit=fit_viewport(box.w,box.h);
    if(fit.width<=0||fit.height<=0)return true;
    if(pixels.size()!=std::size_t(art::width)*art::height)return false;
    BITMAPINFO bmp{};
    bmp.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bmp.bmiHeader.biWidth=art::width;
    bmp.bmiHeader.biHeight=-art::height;
    bmp.bmiHeader.biPlanes=1;
    bmp.bmiHeader.biBitCount=32;
    bmp.bmiHeader.biCompression=BI_RGB;
    const auto rows=StretchDIBits(dc,box.x+fit.x,box.y+fit.y,fit.width,fit.height,
                                  0,0,art::width,art::height,pixels.data(),&bmp,DIB_RGB_COLORS,SRCCOPY);
    return rows!=0&&rows!=static_cast<int>(GDI_ERROR);
}
inline std::wstring_view button_label(ui::Action action) {
    switch(action) {
    case ui::Action::courses:return L"Courses";
    case ui::Action::retry:return L"Retry";
    case ui::Action::demo:return L"Demo";
    case ui::Action::replay:return L"Live";
    default:return L"Race";
    }
}
inline void button(HDC dc,const ui::Button& item,bool focused,bool hovered,bool primary) {
    const auto b=item.bounds;
    fill(dc,b,primary?RGB(25,75,79):hovered?RGB(32,59,80):card);
    frame(dc,b,focused||hovered?accent:stroke);
    line(dc,{b.x+6,b.y,b.w-12,b.h},button_label(item.action),primary?accent:ink,Type::body,DT_CENTER);
}
inline bool draw(HDC dc,ui::Bounds outer,const ui::Layout& layout,ui::Screen screen,
                 const Frontend& front,const std::vector<std::uint32_t>& pixels,
                 const ui::Focus& input,std::optional<std::size_t> hover,std::wstring_view notice) {
    SetStretchBltMode(dc,COLORONCOLOR);
    fill(dc,outer,bg);
    if(!layout.count) {line(dc,outer,L"Resize to play Ghost Circuit",muted,Type::title,DT_CENTER);return true;}
    fill(dc,{0,0,outer.w,4},accent);
    if(screen==ui::Screen::courses) {
        line(dc,{24,14,outer.w-48,24},L"BLACK ENGINE   /   TIME TRIAL COLLECTION",accent);
        line(dc,{24,39,outer.w-48,53},L"GHOST CIRCUIT",ink,Type::hero);
        line(dc,{26,93,outer.w-52,24},L"Choose a circuit. Chase your record. Race the ghost.",muted);
        static const std::array<std::vector<std::uint32_t>,3> thumbnails{
            bgra_pixels(art::deck(Course2D::classic)),bgra_pixels(art::deck(Course2D::switchback)),
            bgra_pixels(art::deck(Course2D::skyline))};
        for(std::size_t i=0;i<layout.count;++i){
            const auto b=layout.buttons[i].bounds;
            const auto course=courses_2d[i];
            const auto& spec=course_spec_2d(course);
            const bool focus=(input.keyboard&&i==input.selected())||hover==i;
            fill(dc,b,focus?RGB(26,47,63):panel);
            frame(dc,b,focus?accent:stroke);
            const int thumb_h=std::min(b.h-126,(b.w-20)*3/5);
            if(thumb_h>20&&!stage(dc,{b.x+10,b.y+12,b.w-20,thumb_h},thumbnails[i]))return false;
            const int text_y=b.y+18+std::max(0,thumb_h);
            line(dc,{b.x+11,text_y,b.w-22,27},spec.name,ink,Type::title);
            line(dc,{b.x+11,text_y+28,b.w-22,19},spec.description,muted);
            const auto pb=front.best_ticks(course);
            const auto status=pb?L"Personal best  "+time_text(pb):std::wstring(L"No personal best yet");
            line(dc,{b.x+11,b.y+b.h-63,b.w-22,23},status,accent);
            fill(dc,{b.x+10,b.y+b.h-34,b.w-20,24},focus?RGB(25,80,85):card);
            line(dc,{b.x+13,b.y+b.h-34,b.w-26,24},std::to_wstring(i+1)+L"   RACE",focus?accent:ink,Type::body,DT_CENTER);
        }
        line(dc,{23,outer.h-28,outer.w-46,22},L"Mouse or 1–3 to select   /   Tab and Enter work too",muted);
        return true;
    }
    const auto snapshot=front.snapshot();
    fill(dc,layout.header,panel);
    line(dc,{24,12,outer.w-305,25},L"GHOST CIRCUIT   /   "+std::wstring(course_spec_2d(front.course()).name),
         ink,Type::title);
    auto clock=(front.replay_active()?L"REPLAY   ":L"TIME   ")+time_text(snapshot.win_tick.value_or(snapshot.ticks));
    if(const auto pb=front.best_ticks())clock+=L"   |   PB "+time_text(pb);
    line(dc,{25,40,outer.w-308,26},clock,accent);
    fill(dc,layout.viewport,RGB(5,10,16));
    if(!stage(dc,layout.viewport,pixels))return false;
    frame(dc,layout.viewport,stroke);
    fill(dc,layout.footer,panel);
    std::wstring split=L"SPLIT   --";
    if(snapshot.split_tick){
        split=L"SPLIT   "+time_text(*snapshot.split_tick);
        if(const auto ghost=front.ghost_split_tick())split+=L"   "+comparison_text(*snapshot.split_tick,*ghost);
    }
    if(!notice.empty()) {split+=L"   ";split+=notice;}
    line(dc,{layout.footer.x+11,layout.footer.y,325,42},split,accent);
    line(dc,{layout.footer.x+310,layout.footer.y,layout.footer.w-321,42},
         L"Arrows: steer    R: retry    C: courses    T: replay",muted,Type::body,DT_RIGHT);
    if(screen==ui::Screen::results&&front.trial_finish()) {
        const auto& finish=*front.trial_finish();
        const auto b=layout.panel;
        fill(dc,b,panel);frame(dc,b,accent);
        line(dc,{b.x+18,b.y+9,b.w-36,32},finish.new_best?L"NEW PERSONAL BEST":L"COURSE COMPLETE",
             accent,Type::title,DT_CENTER);
        auto result=L"Finish   "+time_text(finish.ticks);
        if(finish.opponent_ticks)result+=L"   /   "+comparison_text(finish.ticks,*finish.opponent_ticks);
        line(dc,{b.x+18,b.y+52,b.w-36,32},result,ink,Type::title,DT_CENTER);
        line(dc,{b.x+18,b.y+91,b.w-36,22},L"Rematch your ghost or try a different circuit",muted,Type::body,DT_CENTER);
    }
    for(std::size_t i=0;i<layout.count;++i)
        button(dc,layout.buttons[i],input.keyboard&&i==input.selected(),hover==i,
               screen==ui::Screen::results&&i==0);
    return true;
}
} // namespace paint
} // namespace black::two_d::sample
