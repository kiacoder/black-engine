#pragma once
#include <array>
#include <charconv>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

namespace black::app::editor_preferences {
// Global workspace settings, deliberately separate from scene documents.
struct Settings {
    float moveGain=.5f,rotateGain=1,scaleGain=1,fineGain=.1f;
    float moveSnap=.01f,angleSnap=1,scaleSnap=.01f,gizmoSize=72;
    float flySpeed=8,sprint=3,lookGain=1,navigationGain=1,wheelGain=1;
    bool snapEnabled=true,invertLookY=false,wrapCursor=true,centerPivot=true;
    bool outline=true,xray=false,grid=false,orientation=true;
    bool objectTags=false,autosave=true;
    unsigned chromeArt=0;
    static Settings Legacy() noexcept {
        Settings s;s.moveGain=1;s.flySpeed=3;s.snapEnabled=false;s.centerPivot=false;return s;
    }
    bool operator==(const Settings&)const=default;
};
struct Numeric {const char* name;float Settings::*value;float minimum,maximum;};
inline constexpr std::array numbers{
    Numeric{"move_gain",&Settings::moveGain,.001f,10},
    Numeric{"rotate_gain",&Settings::rotateGain,.001f,10},
    Numeric{"scale_gain",&Settings::scaleGain,.001f,10},
    Numeric{"fine_gain",&Settings::fineGain,.001f,1},
    Numeric{"move_snap",&Settings::moveSnap,0,10000},
    Numeric{"angle_snap",&Settings::angleSnap,0,360},
    Numeric{"scale_snap",&Settings::scaleSnap,0,1},
    Numeric{"gizmo_size",&Settings::gizmoSize,32,144},
    Numeric{"fly_speed",&Settings::flySpeed,.01f,200},
    Numeric{"sprint",&Settings::sprint,1,20},
    Numeric{"look_gain",&Settings::lookGain,.01f,10},
    Numeric{"navigation_gain",&Settings::navigationGain,.01f,10},
    Numeric{"wheel_gain",&Settings::wheelGain,.01f,10}};
struct Flag {const char* name;bool Settings::*value;};
inline constexpr std::array flags{
    Flag{"snap_enabled",&Settings::snapEnabled},Flag{"invert_look_y",&Settings::invertLookY},
    Flag{"wrap_cursor",&Settings::wrapCursor},Flag{"center_pivot",&Settings::centerPivot},
    Flag{"outline",&Settings::outline},Flag{"xray",&Settings::xray},
    Flag{"grid",&Settings::grid},Flag{"orientation",&Settings::orientation}};
inline bool Valid(const Settings& s)noexcept{
    for(const auto& f:numbers){const float v=s.*f.value;if(!std::isfinite(v)||v<f.minimum||v>f.maximum)return false;}
    return s.chromeArt<=5;
}
inline constexpr std::string_view header="BLACK_EDITOR_PREFERENCES_V1\n";
inline constexpr std::size_t maxBytes=4096;
inline std::optional<std::string> Encode(const Settings& s){
    if(!Valid(s))return {};
    std::string text(header);
    for(const auto& f:numbers){
        char b[48]{};auto r=std::to_chars(b,b+sizeof(b),s.*f.value,std::chars_format::general);
        if(r.ec!=std::errc{})return {};
        text+=f.name;text+='=';text.append(b,r.ptr);text+='\n';
    }
    for(const auto& f:flags){text+=f.name;text+='=';text+=(s.*f.value?'1':'0');text+='\n';}
    text+="object_tags=";text+=(s.objectTags?'1':'0');text+='\n';
    text+="chrome_art=";text+=char('0'+s.chromeArt);text+='\n';
    text+="autosave=";text+=(s.autosave?'1':'0');text+='\n';
    return text;
}
inline std::optional<Settings> Decode(std::string_view text)noexcept{
    if(text.size()>maxBytes||!text.starts_with(header))return {};
    text.remove_prefix(header.size());
    Settings s;
    auto value=[&](std::string_view key)->std::optional<std::string_view>{
        const auto e=text.find('\n');if(e==std::string_view::npos)return {};
        const auto line=text.substr(0,e);text.remove_prefix(e+1);
        if(!line.starts_with(key)||line.size()<=key.size()+1||line[key.size()]!='=')return {};
        return line.substr(key.size()+1);
    };
    for(const auto& f:numbers){
        const auto v=value(f.name);if(!v)return {};
        float n=0;const auto r=std::from_chars(v->data(),v->data()+v->size(),n,std::chars_format::general);
        if(r.ec!=std::errc{}||r.ptr!=v->data()+v->size())return {};
        s.*f.value=n;
    }
    for(const auto& f:flags){const auto v=value(f.name);if(!v||(*v!="0"&&*v!="1"))return {};s.*f.value=*v=="1";}
    if(!text.empty()){
        const auto tags=value("object_tags"),art=value("chrome_art");
        if(!tags||(*tags!="0"&&*tags!="1")||!art||art->size()!=1||art->front()<'0'||art->front()>'5')return {};
        s.objectTags=*tags=="1";s.chromeArt=unsigned(art->front()-'0');
        if(!text.empty()){const auto enabled=value("autosave");if(!enabled||(*enabled!="0"&&*enabled!="1"))return {};s.autosave=*enabled=="1";}
    }
    if(!text.empty()||!Valid(s))return {};
    return s;
}
}
