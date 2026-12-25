// Black Engine — first-party environment-variable access.
//
// The stable EnvAnsi/EnvAnsiSet API delegates to platform OS helpers.
// Win32 remains the source of UTF-16 environment variables on Windows.
// The wide environment helper is deliberately unavailable off Windows until
// its non-Windows encoding contract is designed.
#pragma once

#include "platform/os.h"

#include <string>
#include <string_view>
#include <optional>
#include <cmath>
#include <cstdlib>
#include <cerrno>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace black {

inline std::string EnvAnsi(const char* name) {
    return platform::Environment(name);
}

inline bool EnvAnsiSet(const char* name) {
    return platform::EnvironmentIsSet(name);
}

// Public typed option helpers. Missing is distinct from invalid; experimental
// renderer options can keep their existing raw contract until migrated.
inline std::optional<bool> ParseEnvFlag(std::string_view value) {
    if(value=="1")return true;
    if(value=="0")return false;
    return std::nullopt;
}
inline bool EnvFlag(const char* name,bool fallback=false) {
    return ParseEnvFlag(EnvAnsi(name)).value_or(fallback);
}
inline std::optional<float> ParseEnvFloat(std::string_view value,float minimum,float maximum) {
    if(value.empty()||value.size()>128||value.find_first_of(" \t\n\r")!=std::string_view::npos||
       value.find('\0')!=std::string_view::npos)return std::nullopt;
    std::string text(value);char* end=nullptr;errno=0;
    const float result=std::strtof(text.c_str(),&end);
    if(errno==ERANGE||end==text.c_str()||*end||!std::isfinite(result)||result<minimum||result>maximum)
        return std::nullopt;
    return result;
}


#ifdef _WIN32
inline std::wstring EnvWide(const wchar_t* name) {
    if (!name || !*name) return {};
    const DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (!needed) return {};
    std::wstring value(needed, L'\0');
    const DWORD copied = GetEnvironmentVariableW(name, value.data(), needed);
    if (!copied || copied >= needed) return {};
    value.resize(copied);
    return value;
}
#endif

} // namespace black
