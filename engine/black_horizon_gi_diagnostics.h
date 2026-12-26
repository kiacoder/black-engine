#pragma once
#include <cstdio>
#include <exception>

namespace black::horizon {
// Call only inside a catch handler. Do not construct strings or allocate C++
// objects here: these noexcept recovery paths can be handling bad_alloc.
// One stderr record per failure; ordinary invalid-input returns stay silent.
inline void ReportGiCaughtExceptionV1(const char* component, const char* operation) noexcept {
    try {
        throw;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "[Black-Horizon GI] %s::%s: %s\n", component, operation, e.what());
    } catch (...) {
        std::fprintf(stderr, "[Black-Horizon GI] %s::%s: unknown exception\n", component, operation);
    }
}
}
