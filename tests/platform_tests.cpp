#include "platform/platform.h"
#include "platform/os.h"
#include "env.h"

#include <cassert>
#include <chrono>
#include <type_traits>

int main() {
    using namespace black::platform;

    static_assert(std::is_trivially_copyable_v<NativeWindow>);
    static_assert(std::is_trivially_copyable_v<Event>);
    assert(NativeWindow{}.Valid());
    assert(!NativeWindow{WindowSystem::Win32, nullptr, nullptr, 0}.Valid());
    assert(NativeWindow{WindowSystem::Win32, nullptr, reinterpret_cast<void*>(1), 0}.Valid());
    assert(!NativeWindow{WindowSystem::X11, nullptr, nullptr, 7}.Valid());
    assert(NativeWindow{WindowSystem::X11, reinterpret_cast<void*>(1), nullptr, 7}.Valid());
    assert(!NativeWindow{WindowSystem::Wayland, reinterpret_cast<void*>(1), nullptr, 0}.Valid());
    assert(NativeWindow{WindowSystem::Wayland, reinterpret_cast<void*>(1), reinterpret_cast<void*>(2), 0}.Valid());

    const auto now = MonotonicNow();
    SleepFor(std::chrono::nanoseconds{1});
    assert(MonotonicNow() >= now);
    assert(!EnvironmentIsSet(nullptr));
    assert(Environment(nullptr).empty());
    assert(black::EnvAnsi(nullptr).empty());
    assert(!black::EnvAnsiSet(nullptr));

    // CI provides this sentinel; the test does not modify global environment.
    assert(EnvironmentIsSet("BLACK_ENGINE_PLATFORM_TEST_SENTINEL"));
    assert(Environment("BLACK_ENGINE_PLATFORM_TEST_SENTINEL") == "portable");
    assert(black::EnvAnsi("BLACK_ENGINE_PLATFORM_TEST_SENTINEL") == "portable");
    assert(black::EnvAnsiSet("BLACK_ENGINE_PLATFORM_TEST_SENTINEL"));
    return 0;
}
