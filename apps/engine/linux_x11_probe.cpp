#define VK_USE_PLATFORM_XLIB_KHR
#include <vulkan/vulkan.h>
#include "platform/vulkan_loader.h"
#include "platform/vulkan_swapchain_probe.h"
#include <cstdio>

int main() {
    Display* display = XOpenDisplay(nullptr);
    if (!display) { std::fprintf(stderr, "XOpenDisplay failed\n"); return 1; }
    const Window window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 320, 240, 0, 0, 0);
    if (!window) { XCloseDisplay(display); return 1; }
    XStoreName(display, window, "Black Engine X11 probe");
    XMapWindow(display, window);
    XSync(display, False);
    black::platform::VulkanLoader loader;
    bool ok = false;
    if (loader.Open()) {
        const auto get = loader.Symbol<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr");
        const auto create = get ? reinterpret_cast<PFN_vkCreateInstance>(get(nullptr, "vkCreateInstance")) : nullptr;
        const char* extensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_XLIB_SURFACE_EXTENSION_NAME};
        VkInstanceCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        info.enabledExtensionCount = 2;
        info.ppEnabledExtensionNames = extensions;
        VkInstance instance = VK_NULL_HANDLE;
        if (create && create(&info, nullptr, &instance) == VK_SUCCESS) {
            const auto surfaceCreate = reinterpret_cast<PFN_vkCreateXlibSurfaceKHR>(get(instance, "vkCreateXlibSurfaceKHR"));
            const auto surfaceDestroy = reinterpret_cast<PFN_vkDestroySurfaceKHR>(get(instance, "vkDestroySurfaceKHR"));
            const auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(get(instance, "vkDestroyInstance"));
            VkXlibSurfaceCreateInfoKHR surfaceInfo{};
            surfaceInfo.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
            surfaceInfo.dpy = display;
            surfaceInfo.window = window;
            VkSurfaceKHR surface = VK_NULL_HANDLE;
            if (surfaceCreate && surfaceDestroy && destroy && surfaceCreate(instance, &surfaceInfo, nullptr, &surface) == VK_SUCCESS) {
                ok = black::platform::ProbeSwapchain(get, instance, surface, 320, 240);
                surfaceDestroy(instance, surface, nullptr);
            }
            if (destroy) destroy(instance, nullptr);
        }
    }
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    std::printf("X11 window and Vulkan single-frame presentation: %s\n", ok ? "passed" : "failed");
    return ok ? 0 : 1;
}
