#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace black::app::object_tags {
// Editor-only authored metadata. Keep it with the generation-checked outliner
// Node and scene document Object. It never mutates Scene, meshes or rendering.
enum class CustomIcon : std::uint8_t {
    Automatic=0, Cube, Assembly, Terrain, Rock, Tree, Foliage, Skinned, Folder, Focus
};
inline constexpr std::array<std::wstring_view,10> kIconLabels{
    L"Automatic",L"Cube",L"Assembly",L"Terrain",L"Rock",L"Tree",L"Foliage",
    L"Skinned",L"Folder",L"Focus"};
inline constexpr std::size_t kMaxTags=4,kMaxTagScalars=24,kMaxHiddenTags=4096*kMaxTags;
inline constexpr std::size_t kMaxTokenBytes=4+kMaxTags*(6*kMaxTagScalars+1);
inline constexpr bool ValidIcon(CustomIcon i)noexcept{
    return static_cast<unsigned>(i)<kIconLabels.size();
}
inline constexpr std::wstring_view IconLabel(CustomIcon i)noexcept{
    return ValidIcon(i)?kIconLabels[static_cast<unsigned>(i)]:kIconLabels[0];
}
struct Metadata {
    CustomIcon icon=CustomIcon::Automatic;
    std::vector<std::wstring> tags;
    bool Empty()const noexcept{return icon==CustomIcon::Automatic&&tags.empty();}
    bool operator==(const Metadata&)const=default;
};

// Canonical, locale-independent tag identity: ASCII folds to lower-case;
// other Unicode scalars are preserved, with no claimed Unicode case folding.
inline constexpr wchar_t FoldAscii(wchar_t c)noexcept{
    return c>=L'A'&&c<=L'Z'?static_cast<wchar_t>(c+(L'a'-L'A')):c;
}
inline std::wstring FoldAscii(std::wstring_view text){
    std::wstring value(text);
    for(auto& c:value)c=FoldAscii(c);
    return value;
}
inline bool NextScalar(std::wstring_view text,std::size_t& at,std::uint32_t& cp)noexcept{
    if(at>=text.size())return false;
    cp=static_cast<std::uint32_t>(text[at++]);
    if constexpr(sizeof(wchar_t)==2) {
        cp&=0xffffu;
        if(cp>=0xd800u&&cp<=0xdbffu){
            if(at>=text.size())return false;
            const auto low=static_cast<std::uint32_t>(text[at++])&0xffffu;
            if(low<0xdc00u||low>0xdfffu)return false;
            cp=0x10000u+((cp-0xd800u)<<10)+(low-0xdc00u);
        }
    }
    return cp<=0x10ffffu&&!(cp>=0xd800u&&cp<=0xdfffu);
}
// Compare Unicode scalar sequences, not platform-dependent wchar_t units.
// This keeps encoded tags in the same canonical order on Windows and Linux.
inline bool ScalarLess(std::wstring_view a,std::wstring_view b)noexcept{
    std::size_t x=0,y=0;
    while(x<a.size()&&y<b.size()){
        std::uint32_t p=0,q=0;
        if(!NextScalar(a,x,p)||!NextScalar(b,y,q))return a<b;
        if(p!=q)return p<q;
    }
    return x==a.size()&&y<b.size();
}
inline bool TagScalar(std::uint32_t cp)noexcept{
    // Reject delimiters, C0/C1 controls and common line separators.
    return cp>=0x20u&&!(cp>=0x7fu&&cp<=0x9fu)&&cp!=L','&&cp!=0x2028u&&cp!=0x2029u;
}
inline void AppendScalar(std::wstring& text,std::uint32_t cp){
    if constexpr(sizeof(wchar_t)==2)if(cp>=0x10000u){
        cp-=0x10000u;
        text.push_back(static_cast<wchar_t>(0xd800u+(cp>>10)));
        text.push_back(static_cast<wchar_t>(0xdc00u+(cp&0x3ffu)));
        return;
    }
    text.push_back(static_cast<wchar_t>(cp));
}
inline std::optional<std::wstring> Normalize(std::wstring_view text){
    // Wide inputs can include two code units per Unicode scalar. Bound the
    // raw text before allocating; only ASCII spaces are trimmed/collapsed.
    if(text.size()>4*kMaxTagScalars)return {};
    std::wstring result;
    std::size_t at=0,count=0;
    bool space=false;
    while(at<text.size()){
        std::uint32_t cp=0;
        if(!NextScalar(text,at,cp)||!TagScalar(cp))return {};
        if(cp==L' '){space=!result.empty();continue;}
        if(space){result.push_back(L' ');++count;space=false;}
        if(++count>kMaxTagScalars)return {};
        if(cp>=L'A'&&cp<=L'Z')cp+=L'a'-L'A';
        AppendScalar(result,cp);
    }
    return result.empty()?std::nullopt:std::optional{std::move(result)};
}
inline std::optional<std::vector<std::wstring>> ParseTags(std::wstring_view text){
    if(text.size()>kMaxTags*(4*kMaxTagScalars+1))return {};
    std::vector<std::wstring> result;
    if(text.find_first_not_of(L' ')==std::wstring_view::npos)return result;
    while(true){
        const auto comma=text.find(L',');
        auto tag=Normalize(text.substr(0,comma));
        if(!tag)return {};
        if(std::find(result.begin(),result.end(),*tag)==result.end()){
            if(result.size()==kMaxTags)return {};
            result.push_back(std::move(*tag));
        }
        if(comma==std::wstring_view::npos)break;
        text.remove_prefix(comma+1);
    }
    std::sort(result.begin(),result.end(),ScalarLess);
    return result;
}
inline bool Valid(const Metadata& m){
    if(!ValidIcon(m.icon)||m.tags.size()>kMaxTags)return false;
    for(std::size_t i=0;i<m.tags.size();++i){
        const auto normalized=Normalize(m.tags[i]);
        if(!normalized||*normalized!=m.tags[i]||(i&&!ScalarLess(m.tags[i-1],m.tags[i])))return false;
    }
    return true;
}
inline std::wstring JoinTags(const Metadata& m){
    std::wstring text;
    for(const auto& tag:m.tags){if(!text.empty())text+=L", ";text+=tag;}
    return text;
}

// One bounded, whitespace-free, platform-independent document token.
// "-" is default metadata and avoids bloating existing scenes.
inline std::optional<std::string> Encode(const Metadata& m){
    if(!Valid(m))return {};
    if(m.Empty())return std::string("-");
    static constexpr char hex[]="0123456789abcdef";
    std::string text;
    text.push_back(static_cast<char>('0'+static_cast<unsigned>(m.icon)));text+=':';
    for(std::size_t i=0;i<m.tags.size();++i){
        if(i)text+=',';
        std::size_t at=0;
        while(at<m.tags[i].size()){
            std::uint32_t cp=0;
            if(!NextScalar(m.tags[i],at,cp))return {};
            for(int shift=20;shift>=0;shift-=4)text+=hex[(cp>>shift)&0xfu];
        }
    }
    return text;
}
inline int Hex(char c)noexcept{
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    return -1;
}
inline std::optional<Metadata> Decode(std::string_view text){
    if(text=="-")return Metadata{};
    if(text.size()<2||text.size()>kMaxTokenBytes||text[0]<'0'||text[0]>'9'||text[1]!=':')return {};
    Metadata m;
    m.icon=static_cast<CustomIcon>(text[0]-'0');text.remove_prefix(2);
    while(!text.empty()){
        const auto comma=text.find(',');
        const auto tag=text.substr(0,comma);
        if(tag.empty()||tag.size()%6||tag.size()/6>kMaxTagScalars||m.tags.size()>=kMaxTags)return {};
        std::wstring decoded;
        for(std::size_t i=0;i<tag.size();i+=6){
            std::uint32_t cp=0;
            for(std::size_t j=0;j<6;++j){
                const int v=Hex(tag[i+j]);if(v<0)return {};
                cp=(cp<<4)|static_cast<unsigned>(v);
            }
            if(cp>0x10ffffu||(cp>=0xd800u&&cp<=0xdfffu)||!TagScalar(cp))return {};
            AppendScalar(decoded,cp);
        }
        m.tags.push_back(std::move(decoded));
        if(comma==std::string_view::npos)break;
        text.remove_prefix(comma+1);
        if(text.empty())return {};
    }
    return Valid(m)?std::optional{std::move(m)}:std::nullopt;
}

inline bool Matches(const Metadata& m,std::wstring_view name,std::wstring_view needle,bool enabled){
    if(needle.empty())return true;
    const auto query=FoldAscii(needle);
    if(FoldAscii(name).find(query)!=std::wstring::npos)return true;
    if(!enabled)return false;
    for(const auto& tag:m.tags)if(tag.find(query)!=std::wstring::npos)return true;
    return false;
}
inline bool Less(const Metadata& a,const Metadata& b,std::wstring_view nameA,std::wstring_view nameB){
    // Tagged siblings first by canonical tag list, ties by ASCII-folded name;
    // a stable sort preserves existing scene order for identical keys.
    if(a.tags.empty()!=b.tags.empty())return !a.tags.empty();
    if(a.tags!=b.tags)return std::lexicographical_compare(a.tags.begin(),a.tags.end(),b.tags.begin(),b.tags.end(),ScalarLess);
    return ScalarLess(FoldAscii(nameA),FoldAscii(nameB));
}

// A transient viewport filter (not document authored visibility). Disable
// the optional feature to show every object, even if a hidden tag was set.
class Visibility {
    std::vector<std::wstring> hidden_;
public:
    bool SetHidden(std::wstring_view text,bool hidden){
        auto tag=Normalize(text);if(!tag)return false;
        auto at=std::lower_bound(hidden_.begin(),hidden_.end(),*tag,ScalarLess);
        if(at!=hidden_.end()&&*at==*tag){
            if(!hidden)hidden_.erase(at);
            return true;
        }
        if(!hidden)return true;
        if(hidden_.size()>=kMaxHiddenTags)return false;
        hidden_.insert(at,std::move(*tag));return true;
    }
    bool IsHidden(std::wstring_view text)const{
        const auto tag=Normalize(text);
        return tag&&std::binary_search(hidden_.begin(),hidden_.end(),*tag,ScalarLess);
    }
    bool Visible(const Metadata& m,bool enabled)const noexcept{
        if(!enabled)return true;
        for(const auto& tag:m.tags)
            if(std::binary_search(hidden_.begin(),hidden_.end(),tag,ScalarLess))return false;
        return true;
    }
    void Clear()noexcept{hidden_.clear();}
    const std::vector<std::wstring>& HiddenTags()const noexcept{return hidden_;}
};
} // namespace black::app::object_tags
