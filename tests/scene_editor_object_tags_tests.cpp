#include "apps/engine/scene_editor_object_tags.h"
#include <cstdlib>
#include <iostream>
#include <string>

namespace tags=black::app::object_tags;
static unsigned checks=0;
static void check(bool passed,const char* expr){
    ++checks;if(!passed){std::cerr<<"FAIL "<<expr<<'\n';std::exit(1);}
}
#define CHECK(...) check(bool((__VA_ARGS__)),#__VA_ARGS__)

int main(){
    using tags::Metadata;using tags::CustomIcon;
    CHECK(Metadata{}.Empty());
    CHECK(tags::Encode(Metadata{})=="-");
    CHECK(tags::Decode("-")==Metadata{});
    auto parsed=tags::ParseTags(L" Props,  LEVEL   One ,props, outdoor");
    CHECK(parsed);
    CHECK(*parsed==std::vector<std::wstring>{L"level one",L"outdoor",L"props"});
    CHECK(tags::ParseTags(L"").value().empty());
    CHECK(tags::ParseTags(L"   ").value().empty());
    CHECK(!tags::ParseTags(L","));
    CHECK(!tags::ParseTags(L"one,"));
    CHECK(!tags::ParseTags(L"one,,two"));
    CHECK(!tags::ParseTags(L"a,b,c,d,e"));
    CHECK(!tags::ParseTags(L"bad\nlabel"));
    CHECK(!tags::ParseTags(std::wstring(25,L'x')));
    CHECK(tags::ParseTags(std::wstring(24,L'x')));
    CHECK(!tags::Normalize(std::wstring(97,L' ')));
    CHECK(!tags::Normalize(std::wstring(1,static_cast<wchar_t>(0xd800))));
    CHECK(!tags::Normalize(std::wstring(1,static_cast<wchar_t>(0xdc00))));
    CHECK(!tags::Normalize(std::wstring(1,static_cast<wchar_t>(0x85))));
    CHECK(!tags::Normalize(std::wstring(1,static_cast<wchar_t>(0x2028))));
    CHECK(!tags::Normalize(L"one,two"));
    CHECK(tags::Normalize(L" \U0001F680 ")==L"\U0001F680");
    CHECK(tags::Normalize(L"\u0645\u062D\u06CC\u0637")==L"\u0645\u062D\u06CC\u0637");

    Metadata m{CustomIcon::Rock,*parsed};
    CHECK(tags::Valid(m));CHECK(!m.Empty());
    CHECK(tags::JoinTags(m)==L"level one, outdoor, props");
    CHECK(tags::Decode(*tags::Encode(m))==m);
    CHECK(tags::Matches(m,L"Box [13]",L"box",false));
    CHECK(!tags::Matches(m,L"Box [13]",L"props",false));
    CHECK(tags::Matches(m,L"Box [13]",L"PROPS",true));
    CHECK(tags::Matches(m,L"Box [13]",L"level",true));
    CHECK(!tags::Matches(m,L"Box [13]",L"missing",true));
    CHECK(tags::Matches(m,L"Box",L"",false));
    CHECK(tags::Less(m,Metadata{},L"Z",L"A"));
    CHECK(!tags::Less(Metadata{},m,L"A",L"Z"));
    CHECK(tags::Less(m,m,L"Alpha",L"zulu"));
    CHECK(!tags::Less(m,m,L"alpha",L"ALPHA"));

    CHECK(!tags::Valid(Metadata{static_cast<CustomIcon>(255),{}}));
    CHECK(!tags::Valid(Metadata{CustomIcon::Automatic,{L"A"}}));
    CHECK(!tags::Valid(Metadata{CustomIcon::Automatic,{L"z",L"a"}}));
    CHECK(!tags::Valid(Metadata{CustomIcon::Automatic,{L"a",L"a"}}));
    CHECK(!tags::Encode(Metadata{CustomIcon::Automatic,{L" a"}}));
    CHECK(!tags::Decode("x:"));
    CHECK(!tags::Decode("0"));
    CHECK(!tags::Decode("0:000041"));
    CHECK(!tags::Decode("0:000061,000061"));
    CHECK(!tags::Decode("0:00007a,000061"));
    CHECK(!tags::Decode("0:000061,"));
    CHECK(!tags::Decode("0:0000"));
    CHECK(!tags::Decode("0:0000zz"));
    CHECK(!tags::Decode("0:00d800"));
    CHECK(!tags::Decode("0:110000"));
    CHECK(!tags::Decode("0:00000a"));
    CHECK(!tags::Decode("0:00002c"));
    CHECK(!tags::Decode("0:"+std::string(tags::kMaxTokenBytes,'0')));

    tags::Visibility visibility;
    CHECK(visibility.Visible(m,true));
    CHECK(!visibility.SetHidden(L"",true));
    CHECK(visibility.SetHidden(L"PROPS",true));
    CHECK(visibility.IsHidden(L" props "));
    CHECK(!visibility.Visible(m,true));
    CHECK(visibility.Visible(m,false)); // default disabled has no hidden group side effect
    CHECK(visibility.Visible(Metadata{},true));
    CHECK(visibility.SetHidden(L"props",true));
    CHECK(visibility.HiddenTags().size()==1);
    CHECK(visibility.SetHidden(L"level one",true));
    CHECK(visibility.SetHidden(L"props",false));
    CHECK(!visibility.Visible(m,true)); // any hidden tag wins
    CHECK(visibility.SetHidden(L"level one",false));
    CHECK(visibility.Visible(m,true));
    CHECK(visibility.SetHidden(L"outdoor",true));
    visibility.Clear();
    CHECK(visibility.Visible(m,true));

    // Copy/duplicate metadata is independently authored; changing a duplicate
    // must not change its source object. Persistence is locale/word-size neutral.
    auto copy=m;
    copy.tags=*tags::ParseTags(L"indoor");
    CHECK(copy!=m);CHECK(m.tags.size()==3);
    for(unsigned icon=0;icon<tags::kIconLabels.size();++icon){
        const auto choice=static_cast<CustomIcon>(icon);
        CHECK(tags::ValidIcon(choice));CHECK(!tags::IconLabel(choice).empty());
        for(const auto input:{L"",L"a",L"\u65E5\u672C\u8A9E",L"\U0001F680",L"A, B, D, c"}){
            auto list=tags::ParseTags(input);
            CHECK(list);
            const Metadata data{choice,*list};
            CHECK(tags::Valid(data));
            auto token=tags::Encode(data);
            CHECK(token);
            CHECK(token->size()<=tags::kMaxTokenBytes);
            CHECK(tags::Decode(*token)==data);
        }
    }
    const auto cross=tags::ParseTags(L"\U0001F680,\uFFFD");
    CHECK(cross);
    CHECK((*cross)[0]==L"\uFFFD"&&(*cross)[1]==L"\U0001F680");
    CHECK(tags::Encode(Metadata{CustomIcon::Cube,*cross})=="1:00fffd,01f680");
    CHECK(tags::Decode("1:00fffd,01f680")==Metadata{CustomIcon::Cube,*cross});
    CHECK(!tags::Decode("1:01f680,00fffd"));
    CHECK(visibility.SetHidden(L"\U0001F680",true));
    CHECK(visibility.SetHidden(L"\uFFFD",true));
    CHECK(visibility.HiddenTags()==*cross);
    CHECK(!visibility.Visible(Metadata{CustomIcon::Cube,*cross},true));
    const auto full=tags::ParseTags(std::wstring(24,L'a')+L","+std::wstring(24,L'b')+L","+std::wstring(24,L'c')+L","+std::wstring(24,L'd'));
    CHECK(full);
    CHECK(tags::Decode(*tags::Encode(Metadata{CustomIcon::Focus,*full}))==Metadata{CustomIcon::Focus,*full});
    std::cout<<"PASS editor object tags: "<<checks<<" checks\n";
}
