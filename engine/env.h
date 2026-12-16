// Black Engine — first-party environment-variable access.
//
// The stable EnvAnsi/EnvAnsiSet API delegates to platform OS helpers.
// Win32 remains the source of UTF-16 environment variables on Windows.
// The wide environment helper is deliberately unavailable off Windows until
// its non-Windows encoding contract is designed.
#pragma once

#include "platform/os.h"

#include <string>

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
