#include "platform/platform.h"
#include "platform/os.h"
#include "platform/vulkan_loader.h"
#include <cstdio>
#ifdef BLACK_PROBE_VULKAN
#include <vulkan/vulkan_core.h>
#endif

int main(int argc, char** argv) {
    using namespace black::platform;
    const bool required = argc == 2 && std::string_view(argv[1]) == "--require-vulkan";
    std::printf("Black Engine Linux platform probe\n");
    std::printf("Wayland environment: %s\n", Environment("WAYLAND_DISPLAY").empty() ? "absent" : "present");
    std::printf("X11 environment: %s\n", Environment("DISPLAY").empty() ? "absent" : "present");
    VulkanLoader loader;
    const bool available = loader.Open() && loader.Symbol<void*>("vkGetInstanceProcAddr");
    std::printf("Vulkan loader: %s\n", available ? "available" : "unavailable");
    bool ready = false;
#ifdef BLACK_PROBE_VULKAN
    if (available) {
        const auto get = loader.Symbol<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr");
        const auto create = reinterpret_cast<PFN_vkCreateInstance>(get(nullptr, "vkCreateInstance"));
        VkApplicationInfo app{};
        app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app.pApplicationName = "Black Engine probe";
        app.apiVersion = VK_API_VERSION_1_0;
        VkInstanceCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        info.pApplicationInfo = &app;
        VkInstance instance = VK_NULL_HANDLE;
        if (create && create(&info, nullptr, &instance) == VK_SUCCESS) {
            const auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(get(instance, "vkDestroyInstance"));
            const auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(get(instance, "vkEnumeratePhysicalDevices"));
            uint32_t count = 0;
            ready = enumerate && enumerate(instance, &count, nullptr) == VK_SUCCESS && count > 0;
            std::printf("Vulkan physical devices: %u\n", count);
            if (destroy) destroy(instance, nullptr);
            else ready = false;
        }
    }
#endif
    std::printf("Vulkan instance/device discovery: %s\n", ready ? "passed" : "unavailable or failed");
    std::printf("Native window and Vulkan rendering: not implemented\n");
    return NativeWindow{}.Valid() && (!required || ready) ? 0 : 1;
}
