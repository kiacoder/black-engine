// Black Engine — first-party environment-variable access.
//
// std::getenv/_wgetenv are deprecated (C4996) by MSVC; the Win32 APIs they
// wrap are the supported path. This header is the single sanctioned entry
// point so every host and tool reads configuration the same way.
//
// Article Zero note: the Win32 API and CRT wrappers are the OS surface, so
// this is first-party usage of OS functionality, not third-party code.
#pragma once

#include <string>

#include <windows.h>

namespace black {

// Returns the value of `name`, or an empty string when unset/empty. Callers
// that must distinguish "unset" from "empty" use EnvAnsiSet instead.
inline std::string EnvAnsi(const char* name) {
    DWORD len = GetEnvironmentVariableA(name, nullptr, 0);
    if (len == 0) return {};
    std::string value(len, '\0');
    GetEnvironmentVariableA(name, value.data(), len);
    value.resize(len - 1); // len includes the terminating NUL
    return value;
}

// True when `name` exists in the environment (regardless of value).
inline bool EnvAnsiSet(const char* name) {
    return GetEnvironmentVariableA(name, nullptr, 0) != 0;
}

// Wide-string variant for UTF-16 environment names/values.
inline std::wstring EnvWide(const wchar_t* name) {
    DWORD len = GetEnvironmentVariableW(name, nullptr, 0);
    if (len == 0) return {};
    std::wstring value(len, L'\0');
    GetEnvironmentVariableW(name, value.data(), len);
    value.resize(len - 1);
    return value;
}

} // namespace black
