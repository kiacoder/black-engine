#include "platform/platform.h"
#include "platform/os.h"
#include "platform/vulkan_loader.h"
#include <cstdio>

int main() {
    using namespace black::platform;
    const auto wayland = Environment("WAYLAND_DISPLAY");
    const auto x11 = Environment("DISPLAY");
    std::printf("Black Engine Linux platform probe\n");
    std::printf("Wayland environment: %s\n", wayland.empty() ? "absent" : "present");
    std::printf("X11 environment: %s\n", x11.empty() ? "absent" : "present");
    VulkanLoader loader;
    const bool available = loader.Open() && loader.Symbol<void*>("vkGetInstanceProcAddr");
    std::printf("Vulkan loader: %s\n", available ? "available" : "unavailable");
    std::printf("Native window and Vulkan rendering: not implemented\n");
    return NativeWindow{}.Valid() ? 0 : 1;
}
