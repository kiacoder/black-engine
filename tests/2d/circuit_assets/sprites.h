#pragma once
#include <array>
#include <cstdint>
#include <string_view>

// Original, hand-authored indexed pixel sprites. Symbols are mapped by the
// presentation palette, so every theme uses the same editable silhouettes.
namespace black::two_d::sample::assets {
inline constexpr std::array<std::string_view,20> pilot{{
    "....................",
    "....................",
    ".....SSSS..SSSS.....",
    "....SLLLLSSLLLLS....",
    "...SGLLLSSSSLLLGS...",
    "...SGLLSHHHHSLLGS...",
    "..SSLLSHHHHHHSLLSS..",
    ".SSLLLLHHHHHHLLLLSS.",
    ".SBLLLSHCCCCHSLLLBS.",
    ".SBLLLSHCCCCHSLLLBS.",
    ".SBLLLSHCCCCHSLLLBS.",
    ".SSLLLLHHHHHHLLLLSS.",
    "..SSLLLHHHHHHLLLSS..",
    "...SSLSHHHHHSLOSS...",
    "....SSLLSSSSLLSS....",
    ".....SBBSSSSBBS.....",
    "......B....B........",
    "......B....B........",
    "....................",
    "...................."
}};
inline constexpr std::array<std::string_view,20> portal{{
    "....................",
    ".......OOOOOO.......",
    "....OOOLLLLLLOOO....",
    "...OLLL......LLLO...",
    "..OL............LO..",
    "..OL...CCCCCC...LO..",
    ".OL...CCBBBBCC...LO.",
    ".OL..CCBBCCBBCC..LO.",
    ".OL..CBCCBBCCBC..LO.",
    ".OL..CBBCCCCBBC..LO.",
    ".OL..CBCBBBBCBC..LO.",
    ".OL..CCBBCCBBCC..LO.",
    ".OL...CCBBBBCC...LO.",
    "..OL...CCCCCC...LO..",
    "..OL............LO..",
    "...OLLL......LLLO...",
    "....OOOLLLLLLOOO....",
    ".......OOOOOO.......",
    "....................",
    "...................."
}};
constexpr bool valid(const std::array<std::string_view,20>& sprite) {
    for(auto line:sprite) {
        if(line.size()!=20)return false;
        for(auto c:line)if(std::string_view(".SLHCBGO").find(c)==std::string_view::npos)return false;
    }
    return true;
}
static_assert(valid(pilot)&&valid(portal));
} // namespace black::two_d::sample::assets
