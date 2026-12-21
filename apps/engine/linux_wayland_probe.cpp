#define VK_USE_PLATFORM_WAYLAND_KHR
#include <vulkan/vulkan.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "platform/vulkan_loader.h"
#include "platform/vulkan_swapchain_probe.h"
#include <cstdio>
#include <cstring>

struct ShellState {
    wl_compositor* compositor = nullptr;
    xdg_wm_base* shell = nullptr;
    bool configured = false;
    bool closed = false;
    int32_t width = 320, height = 240;
};
static void Ping(void*, xdg_wm_base* shell, uint32_t serial) { xdg_wm_base_pong(shell, serial); }
static const xdg_wm_base_listener shellListener{Ping};
static void Global(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version) {
    auto& state = *static_cast<ShellState*>(data);
    if (!state.compositor && std::strcmp(interface, wl_compositor_interface.name) == 0 && version >= 1)
        state.compositor = static_cast<wl_compositor*>(wl_registry_bind(registry, name, &wl_compositor_interface, 1));
    if (!state.shell && std::strcmp(interface, xdg_wm_base_interface.name) == 0 && version >= 1) {
        state.shell = static_cast<xdg_wm_base*>(wl_registry_bind(registry, name, &xdg_wm_base_interface, 1));
        if (state.shell) xdg_wm_base_add_listener(state.shell, &shellListener, &state);
    }
}
static void Removed(void*, wl_registry*, uint32_t) {}
static void Configure(void* data, xdg_surface* surface, uint32_t serial) {
    xdg_surface_ack_configure(surface, serial);
    static_cast<ShellState*>(data)->configured = true;
}
static void Resize(void* data, xdg_toplevel*, int32_t width, int32_t height, wl_array*) {
    auto& state = *static_cast<ShellState*>(data);
    if (width > 0) state.width = width;
    if (height > 0) state.height = height;
}
static void Close(void* data, xdg_toplevel*) { static_cast<ShellState*>(data)->closed = true; }

int main() {
    wl_display* display = wl_display_connect(nullptr);
    if (!display) { std::fprintf(stderr, "Wayland connection failed\n"); return 1; }
    ShellState state;
    wl_registry* registry = wl_display_get_registry(display);
    const wl_registry_listener listener{Global, Removed};
    if (registry) wl_registry_add_listener(registry, &listener, &state);
    wl_surface* window = nullptr;
    xdg_surface* role = nullptr;
    xdg_toplevel* toplevel = nullptr;
    const xdg_surface_listener surfaceListener{Configure};
    xdg_toplevel_listener topListener{};
    topListener.configure = Resize;
    topListener.close = Close;
    if (registry && wl_display_roundtrip(display) >= 0 && state.compositor && state.shell) {
        window = wl_compositor_create_surface(state.compositor);
        if (window) role = xdg_wm_base_get_xdg_surface(state.shell, window);
        if (role) {
            xdg_surface_add_listener(role, &surfaceListener, &state);
            toplevel = xdg_surface_get_toplevel(role);
        }
        if (toplevel) {
            xdg_toplevel_add_listener(toplevel, &topListener, &state);
            xdg_toplevel_set_title(toplevel, "Black Engine Wayland probe");
            xdg_toplevel_set_app_id(toplevel, "org.blackengine.probe");
            wl_surface_commit(window);
            for (int i = 0; i < 8 && !state.configured && !state.closed; ++i)
                if (wl_display_roundtrip(display) < 0) break;
        }
    }
    bool ok = false;
    black::platform::VulkanLoader loader;
    if (window && state.configured && !state.closed && loader.Open()) {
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
                ok = black::platform::ProbeSwapchain(get, instance, surface, static_cast<uint32_t>(state.width), static_cast<uint32_t>(state.height));
                release(instance, surface, nullptr);
            }
            if (destroy) destroy(instance, nullptr);
        }
    }
    if (toplevel) xdg_toplevel_destroy(toplevel);
    if (role) xdg_surface_destroy(role);
    if (window) wl_surface_destroy(window);
    if (state.shell) xdg_wm_base_destroy(state.shell);
    if (state.compositor) wl_compositor_destroy(state.compositor);
    if (registry) wl_registry_destroy(registry);
    wl_display_disconnect(display);
    std::printf("Native Wayland xdg-shell configure and Vulkan single-frame presentation: %s\n", ok ? "passed" : "failed");
    return ok ? 0 : 1;
}
