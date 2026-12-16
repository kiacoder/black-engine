#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

namespace black::two_d::sample::ui {
struct Bounds {
    int x=0,y=0,w=0,h=0;
    constexpr bool contains(int px,int py) const noexcept {
        return px>=x&&py>=y&&px<x+w&&py<y+h;
    }
};
enum class Screen { courses,race,replay,results };
enum class Action { underpass,switchback,skyline,retry,demo,replay,courses };
struct Button { Action action; Bounds bounds; };
struct Layout {
    std::array<Button,8> buttons{};
    std::size_t count=0;
    Bounds viewport{},panel{},header{},footer{};
    void add(Action action,Bounds rect) {buttons.at(count++)={action,rect};}
    std::optional<std::size_t> hit(int x,int y) const noexcept {
        for(std::size_t i=0;i<count;++i)if(buttons[i].bounds.contains(x,y))return i;
        return std::nullopt;
    }
};
inline Layout layout(int width,int height,Screen screen) {
    Layout out;
    if(width<540||height<350)return out;
    const int w=std::min(width,16384),h=std::min(height,16384);
    if(screen==Screen::courses) {
        const int row_y=128;
        const int card_width=(w-48-28)/3;
        const int card_height=std::min(h-row_y-30,330);
        for(std::size_t i=0;i<3;++i)
            out.add(static_cast<Action>(i),{24+static_cast<int>(i)*(card_width+14),row_y,
                                          card_width,card_height});
        return out;
    }
    out.header={14,10,w-28,67};
    out.footer={14,h-54,w-28,42};
    out.viewport={14,85,w-28,h-147};
    if(screen==Screen::results) {
        const int panel_w=std::min(434,w-56),panel_h=178;
        const int x=(w-panel_w)/2,y=85+(out.viewport.h-panel_h)/2;
        out.panel={x,y,panel_w,panel_h};
        const int left=x+24,button_w=(panel_w-60)/2;
        out.add(Action::retry,{left,y+122,button_w,36});
        out.add(Action::courses,{left+button_w+12,y+122,button_w,36});
    } else {
        out.add(Action::courses,{w-276,22,82,34});
        out.add(Action::retry,{w-186,22,78,34});
        out.add(screen==Screen::replay?Action::replay:Action::demo,{w-100,22,86,34});
    }
    return out;
}
class Focus {
    Screen screen_=Screen::courses;
    std::size_t cursor_=0;
    std::optional<Action> pressed_;
public:
    bool keyboard=false;
    void sync(Screen screen,const Layout& buttons) noexcept {
        if(screen_!=screen){screen_=screen;cursor_=0;pressed_.reset();}
        if(cursor_>=buttons.count)cursor_=0;
    }
    std::size_t selected() const noexcept {return cursor_;}
    void tab(const Layout& buttons,bool reverse) noexcept {
        if(!buttons.count)return;
        if(!keyboard) cursor_=reverse?buttons.count-1:0;
        else cursor_=reverse?(cursor_+buttons.count-1)%buttons.count:(cursor_+1)%buttons.count;
        keyboard=true;
    }
    std::optional<Action> confirm(const Layout& buttons) const noexcept {
        if(cursor_>=buttons.count)return std::nullopt;
        return buttons.buttons[cursor_].action;
    }
    void down(const Layout& buttons,int x,int y) noexcept {
        keyboard=false;
        if(const auto i=buttons.hit(x,y)) {cursor_=*i;pressed_=buttons.buttons[*i].action;}
        else pressed_.reset();
    }
    std::optional<Action> up(const Layout& buttons,int x,int y) noexcept {
        const auto pressed=pressed_;
        pressed_.reset();
        if(const auto i=buttons.hit(x,y);i&&pressed==buttons.buttons[*i].action)return pressed;
        return std::nullopt;
    }
    void cancel() noexcept {pressed_.reset();}
};
} // namespace black::two_d::sample::ui
