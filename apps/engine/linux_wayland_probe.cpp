#define VK_USE_PLATFORM_WAYLAND_KHR
#include <vulkan/vulkan.h>
#include <wayland-client.h>
#include "platform/vulkan_loader.h"
#include <cstdio>
#include <cstring>

static void Global(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version) {
    auto& compositor = *static_cast<wl_compositor**>(data);
    if (!compositor && std::strcmp(interface, wl_compositor_interface.name) == 0 && version >= 1)
        compositor = static_cast<wl_compositor*>(wl_registry_bind(registry, name, &wl_compositor_interface, 1));
}
static void Removed(void*, wl_registry*, uint32_t) {}

int main() {
    wl_display* display = wl_display_connect(nullptr);
    if (!display) { std::fprintf(stderr, "Wayland connection failed\n"); return 1; }
    wl_compositor* compositor = nullptr;
    wl_registry* registry = wl_display_get_registry(display);
    const wl_registry_listener listener{Global, Removed};
    if (registry) wl_registry_add_listener(registry, &listener, &compositor);
    wl_surface* window = nullptr;
    if (registry && wl_display_roundtrip(display) >= 0 && compositor)
        window = wl_compositor_create_surface(compositor);
    bool ok = false;
    black::platform::VulkanLoader loader;
    if (window && loader.Open()) {
        const auto get = loader.Symbol<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr");
        const auto create = get ? reinterpret_cast<PFN_vkCreateInstance>(get(nullptr, "vkCreateInstance")) : nullptr;
        const char* extensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME};
        VkInstanceCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        info.enabledExtensionCount = 2;
        info.ppEnabledExtensionNames = extensions;
        VkInstance instance = VK_NULL_HANDLE;
        if (create && create(&info, nullptr, &instance) == VK_SUCCESS) {
            const auto make = reinterpret_cast<PFN_vkCreateWaylandSurfaceKHR>(get(instance, "vkCreateWaylandSurfaceKHR"));
            const auto release = reinterpret_cast<PFN_vkDestroySurfaceKHR>(get(instance, "vkDestroySurfaceKHR"));
            const auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(get(instance, "vkDestroyInstance"));
            VkWaylandSurfaceCreateInfoKHR surfaceInfo{};
            surfaceInfo.sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR;
            surfaceInfo.display = display;
            surfaceInfo.surface = window;
            VkSurfaceKHR surface = VK_NULL_HANDLE;
            if (make && release && destroy && make(instance, &surfaceInfo, nullptr, &surface) == VK_SUCCESS) {
                ok = true;
                release(instance, surface, nullptr);
            }
            if (destroy) destroy(instance, nullptr);
        }
    }
    if (window) wl_surface_destroy(window);
    if (compositor) wl_compositor_destroy(compositor);
    if (registry) wl_registry_destroy(registry);
    wl_display_disconnect(display);
    std::printf("Native Wayland Vulkan surface: %s\n", ok ? "passed" : "failed");
    return ok ? 0 : 1;
}
