#pragma once

// First-party OS environment and scheduling helpers.
// Any OS-wide environment mutation requires external synchronization.
// Do not cache values: callers may configure flags between invocations.

#include <chrono>
#include <cstdlib>
#include <string>
#include <string_view>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace black::platform {

[[nodiscard]] inline std::string Environment(const char* name) {
    if (!name || !*name) return {};
#ifdef _WIN32
    const DWORD needed = GetEnvironmentVariableA(name, nullptr, 0);
    if (!needed) return {};
    std::string value(needed, '\0');
    const DWORD copied = GetEnvironmentVariableA(name, value.data(), needed);
    if (!copied || copied >= needed) return {};
    value.resize(copied);
    return value;
#else
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string{};
#endif
}

[[nodiscard]] inline bool EnvironmentIsSet(const char* name) {
    if (!name || !*name) return false;
#ifdef _WIN32
    SetLastError(ERROR_SUCCESS);
    const DWORD len = GetEnvironmentVariableA(name, nullptr, 0);
    return len != 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND;
#else
    return std::getenv(name) != nullptr;
#endif
}

[[nodiscard]] inline std::chrono::steady_clock::time_point MonotonicNow() noexcept {
    return std::chrono::steady_clock::now();
}

inline void SleepFor(std::chrono::nanoseconds duration) {
    if (duration > std::chrono::nanoseconds::zero()) std::this_thread::sleep_for(duration);
}

} // namespace black::platform
