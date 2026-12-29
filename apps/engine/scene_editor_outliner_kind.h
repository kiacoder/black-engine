#pragma once
#include <string_view>
#include <cwctype>
namespace black::app::outliner_kind {
// All Scene objects are meshes; these are authored asset categories, not a
// fabricated engine actor type. Branches and skin streams are structural facts.
enum class Kind { Mesh,Assembly,Skinned,Terrain,Rock,Tree,Foliage };
inline bool Starts(std::wstring_view text,std::wstring_view prefix)noexcept{
    if(text.size()<prefix.size())return false;
    for(std::size_t i=0;i<prefix.size();++i)if(std::towlower(text[i])!=std::towlower(prefix[i]))return false;
    return true;
}
inline Kind Classify(std::wstring_view source,std::wstring_view name,bool branch,bool skinned)noexcept{
    if(branch)return Kind::Assembly;
    if(skinned)return Kind::Skinned;
    // Prefer original asset provenance to mutable display names.
    const auto part=source.find_last_of(L'#');
    if(part!=std::wstring_view::npos)source.remove_prefix(part+1);
    else if(const auto last=source.find_last_of(L"/\\");last!=std::wstring_view::npos)source.remove_prefix(last+1);
    const auto leaf=source.empty()?name:source;
    if(Starts(leaf,L"rock")||Starts(leaf,L"stone")||Starts(leaf,L"boulder"))return Kind::Rock;
    if(Starts(leaf,L"tree")||Starts(leaf,L"pine")||Starts(leaf,L"fir"))return Kind::Tree;
    if(Starts(leaf,L"grass")||Starts(leaf,L"shrub")||Starts(leaf,L"bush")||Starts(leaf,L"foliage"))return Kind::Foliage;
    if(Starts(leaf,L"terrain")||Starts(leaf,L"valley")||Starts(leaf,L"cliff")||Starts(leaf,L"mountain"))return Kind::Terrain;
    return Kind::Mesh;
}
inline constexpr const wchar_t* Label(Kind kind)noexcept{
    switch(kind){
    case Kind::Assembly:return L"Group";case Kind::Skinned:return L"Skinned";
    case Kind::Terrain:return L"Terrain";case Kind::Rock:return L"Rock";
    case Kind::Tree:return L"Tree";case Kind::Foliage:return L"Foliage";default:return L"Mesh";
    }
}
}
