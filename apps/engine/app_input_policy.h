#pragma once
#include <array>
#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

namespace black::app {
enum class Action : std::size_t { Forward, Back, Left, Right, Rise, Descend, Sprint, LookLeft, LookRight, LookUp, LookDown, Count };
inline constexpr std::size_t kActionCount=static_cast<std::size_t>(Action::Count);
inline constexpr std::array<std::string_view,kActionCount> kActionNames{
    "forward","back","left","right","rise","descend","sprint","look_left","look_right","look_up","look_down"};
inline constexpr std::array<int,kActionCount> kDefaultKeys{'W','S','A','D',0x20,0x11,0x10,0x25,0x27,0x26,0x28};
inline constexpr bool ReservedKey(int key) {
    // Existing app shortcuts must remain reachable.
    return key=='R'||key=='L'||key=='I'||key=='T'||key=='F'||key=='C'||key=='M'||key=='N'||
           key=='1'||key=='2'||key=='3'||key=='V'||key==0x1b;
}
inline int ParseKey(std::string_view name) {
    if(name.size()==1&&name[0]>='A'&&name[0]<='Z'&&!ReservedKey(name[0]))return name[0];
    if(name=="SPACE")return 0x20;
    if(name=="CTRL")return 0x11;
    if(name=="SHIFT")return 0x10;
    if(name=="LEFT")return 0x25;
    if(name=="RIGHT")return 0x27;
    if(name=="UP")return 0x26;
    if(name=="DOWN")return 0x28;
    return 0;
}
inline bool ParseBindings(std::string_view raw,std::array<int,kActionCount>& output) {
    auto next=kDefaultKeys;
    std::array<bool,kActionCount> assigned{};
    while(!raw.empty()){
        const auto sep=raw.find(';');
        const auto token=raw.substr(0,sep);
        const auto equal=token.find('=');
        if(equal==std::string_view::npos)return false;
        const auto action=token.substr(0,equal);
        const auto found=std::find(kActionNames.begin(),kActionNames.end(),action);
        if(found==kActionNames.end())return false;
        const auto index=static_cast<std::size_t>(found-kActionNames.begin());
        std::string key(token.substr(equal+1));
        for(auto& c:key)if(c>='a'&&c<='z')c-=('a'-'A');
        const int parsed=ParseKey(key);
        if(!parsed||assigned[index])return false;
        next[index]=parsed;assigned[index]=true;
        if(sep==std::string_view::npos)break;
        raw.remove_prefix(sep+1);
        if(raw.empty())return false;
    }
    auto ordered=next;
    std::sort(ordered.begin(),ordered.end());
    if(std::adjacent_find(ordered.begin(),ordered.end())!=ordered.end())return false;
    output=next;return true;
}
struct GamepadSnapshot {
    bool connected=false;
    int leftX=0,leftY=0,rightX=0,rightY=0;
    bool rise=false,descend=false,sprint=false;
};
class InputState {
public:
    bool Configure(std::string_view raw){return ParseBindings(raw,bindings_);}
    void Reset(){pressed_.fill(false);pad_={};}
    void Focus(bool focused){Reset();focused_=focused;composing_=false;}
    void Compose(bool active){Reset();composing_=active;}
    bool Handle(int key,bool down){
        if(key<0||key>=static_cast<int>(pressed_.size()))return false;
        const bool bound=std::find(bindings_.begin(),bindings_.end(),key)!=bindings_.end();
        if(bound&&!down)pressed_[static_cast<std::size_t>(key)]=false;
        else if(bound&&focused_&&!composing_)pressed_[static_cast<std::size_t>(key)]=true;
        // Let IME/default processing see keys while composing or unfocused.
        return bound&&focused_&&!composing_;
    }
    void Pad(GamepadSnapshot value){pad_=focused_&&!composing_&&value.connected?value:GamepadSnapshot{};}
    bool Down(Action action)const{
        if(!focused_||composing_)return false;
        if(pressed_[static_cast<std::size_t>(bindings_[static_cast<std::size_t>(action)])])return true;
        constexpr int walkDeadzone=7849,lookDeadzone=8689;
        if(!pad_.connected)return false;
        switch(action){
        case Action::Forward:return pad_.leftY>walkDeadzone;
        case Action::Back:return pad_.leftY<-walkDeadzone;
        case Action::Left:return pad_.leftX<-walkDeadzone;
        case Action::Right:return pad_.leftX>walkDeadzone;
        case Action::Rise:return pad_.rise;
        case Action::Descend:return pad_.descend;
        case Action::Sprint:return pad_.sprint;
        case Action::LookLeft:return pad_.rightX<-lookDeadzone;
        case Action::LookRight:return pad_.rightX>lookDeadzone;
        case Action::LookUp:return pad_.rightY>lookDeadzone;
        case Action::LookDown:return pad_.rightY<-lookDeadzone;
        default:return false;
        }
    }
    bool Any()const{
        for(std::size_t i=0;i<kActionCount;++i)if(Down(static_cast<Action>(i)))return true;
        return false;
    }
    bool AcceptsGameplay()const{return focused_&&!composing_;}
private:
    std::array<int,kActionCount> bindings_=kDefaultKeys;
    std::array<bool,256> pressed_{};
    bool focused_=false,composing_=false;
    GamepadSnapshot pad_{};
};
} // namespace black::app
