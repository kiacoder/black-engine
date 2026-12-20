#pragma once

// Black Engine first-party OS/platform contract (LNX-009).
//
// This is a platform-neutral description, not a Linux renderer or WSI
// implementation. Backend implementations must fail explicitly on unsupported
// protocols; never reinterpret an X11/Wayland handle as an HWND.

#include <cstdint>

namespace black::platform {

enum class WindowSystem : std::uint8_t {
    None,    // Headless: no native display connection.
    Win32,
    X11,
    Wayland,
};

struct NativeWindow {
    WindowSystem system = WindowSystem::None;
    void* display = nullptr;  // X11 Display* or Wayland wl_display*; null for Win32.
    void* surface = nullptr;  // HWND or Wayland wl_surface*; null for X11.
    std::uint64_t windowId = 0; // X11 Window XID; zero for other systems.

    [[nodiscard]] constexpr bool Valid() const noexcept {
        switch (system) {
        case WindowSystem::None: return !display && !surface && windowId == 0;
        case WindowSystem::Win32: return !display && surface && windowId == 0;
        case WindowSystem::X11: return display && !surface && windowId != 0;
        case WindowSystem::Wayland: return display && surface && windowId == 0;
        }
        return false;
    }
};

enum class EventType : std::uint8_t {
    None, CloseRequested, Resized, FocusChanged, Key, Text, PointerMove,
    PointerButton, PointerWheel,
};

struct Event {
    EventType type = EventType::None;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t key = 0;
    char32_t codepoint = 0;
    double x = 0.0, y = 0.0;
    bool pressed = false;
};

struct WindowMetrics {
    std::uint32_t logicalWidth = 0, logicalHeight = 0;
    std::uint32_t framebufferWidth = 0, framebufferHeight = 0;
    float scale = 1.0f;
    bool focused = false;
    bool visible = false;
};

} // namespace black::platform
