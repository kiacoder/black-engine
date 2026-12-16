#include "platform/platform.h"
#include "platform/os.h"
#include "env.h"

#include <cstdio>
#include <chrono>
#include <type_traits>

#define CHECK(...) do { if (!(__VA_ARGS__)) { std::fprintf(stderr, "check failed at line %d\n", __LINE__); return 1; } } while (false)

int main() {
    using namespace black::platform;

    static_assert(std::is_trivially_copyable_v<NativeWindow>);
    static_assert(std::is_trivially_copyable_v<Event>);
    CHECK(NativeWindow{}.Valid());
    CHECK(!NativeWindow{WindowSystem::Win32, nullptr, nullptr, 0}.Valid());
    CHECK(NativeWindow{WindowSystem::Win32, nullptr, reinterpret_cast<void*>(1), 0}.Valid());
    CHECK(!NativeWindow{WindowSystem::X11, nullptr, nullptr, 7}.Valid());
    CHECK(NativeWindow{WindowSystem::X11, reinterpret_cast<void*>(1), nullptr, 7}.Valid());
    CHECK(!NativeWindow{WindowSystem::Wayland, reinterpret_cast<void*>(1), nullptr, 0}.Valid());
    CHECK(NativeWindow{WindowSystem::Wayland, reinterpret_cast<void*>(1), reinterpret_cast<void*>(2), 0}.Valid());

    const auto now = MonotonicNow();
    SleepFor(std::chrono::nanoseconds{1});
    CHECK(MonotonicNow() >= now);
    CHECK(!EnvironmentIsSet(nullptr));
    CHECK(Environment(nullptr).empty());
    CHECK(black::EnvAnsi(nullptr).empty());
    CHECK(!black::EnvAnsiSet(nullptr));

    // CI provides this sentinel; the test does not modify global environment.
    CHECK(EnvironmentIsSet("BLACK_ENGINE_PLATFORM_TEST_SENTINEL"));
    CHECK(Environment("BLACK_ENGINE_PLATFORM_TEST_SENTINEL") == "portable");
    CHECK(black::EnvAnsi("BLACK_ENGINE_PLATFORM_TEST_SENTINEL") == "portable");
    CHECK(black::EnvAnsiSet("BLACK_ENGINE_PLATFORM_TEST_SENTINEL"));
    return 0;
}
