#pragma once
#include "collision2d.h"
#include <array>
#include <string_view>

namespace black::two_d {
enum class Course2D : std::size_t { classic, switchback, skyline };
inline constexpr std::array courses_2d{Course2D::classic,Course2D::switchback,Course2D::skyline};
struct CourseSpec2D {
    std::wstring_view name,description;
    const char* record_file;
    const wchar_t* lock_file;
    std::array<std::string_view,6> tiles;
    Bounds2D goal,split;
    std::uint32_t floor,wall;
};
inline const CourseSpec2D& course_spec_2d(Course2D course) {
    // Shared by rendering, collision, replay, and saved-record verification.
    static constexpr std::array<CourseSpec2D,3> specs{{
        {L"Underpass",L"Swing low around one wall.",
         "course-v1.trace",L"course-v1.lock",
         {"##########","#...#....#","#...#....#","#...#....#","#........#","##########"},
         {{116,68},{124,76}},{{80,64},{96,80}},0xff332820u,0xff947659u},
        {L"Switchback",L"Go low, swing high, then dive to the goal.",
         "switchback-v1.trace",L"switchback-v1.lock",
         {"##########","#..#.....#","#..#..#..#","#..#..#..#","#.....#..#","##########"},
         {{116,68},{124,76}},{{64,16},{96,32}},0xff30223au,0xff9666a0u},
        {L"Skyline Sprint",L"Long top lane, hard right-side descent.",
         "skyline-v1.trace",L"skyline-v1.lock",
         {"##########","#........#","#..####..#","#........#","#.###....#","##########"},
         {{132,52},{140,60}},{{80,16},{96,32}},0xff273428u,0xff6ba579u}
    }};
    return specs.at(static_cast<std::size_t>(course));
}
} // namespace black::two_d
