#pragma once
#include <vulkan/vulkan.h>
#include <vector>
#include <algorithm>
#include <limits>
#include <string_view>

namespace black::platform {
// Probe only: require a graphics queue that can present to this exact surface.
// Separate graphics/present queue support remains future work.
struct PresentationPlan {
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkSurfaceFormatKHR format{};
    VkSurfaceCapabilitiesKHR caps{};
};
inline bool ProbePresentation(PFN_vkGetInstanceProcAddr get, VkInstance instance,
                              VkSurfaceKHR surface, PresentationPlan* plan = nullptr) {
    auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(get(instance,"vkEnumeratePhysicalDevices"));
    auto queues = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(get(instance,"vkGetPhysicalDeviceQueueFamilyProperties"));
    auto support = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>(get(instance,"vkGetPhysicalDeviceSurfaceSupportKHR"));
    auto formats = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceFormatsKHR>(get(instance,"vkGetPhysicalDeviceSurfaceFormatsKHR"));
    auto modes = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfacePresentModesKHR>(get(instance,"vkGetPhysicalDeviceSurfacePresentModesKHR"));
    auto caps = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>(get(instance,"vkGetPhysicalDeviceSurfaceCapabilitiesKHR"));
    auto extensions = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(get(instance,"vkEnumerateDeviceExtensionProperties"));
    if (!enumerate || !queues || !support || !formats || !modes || !caps || !extensions) return false;
    uint32_t count=0;
    if (enumerate(instance,&count,nullptr)!=VK_SUCCESS || !count) return false;
    std::vector<VkPhysicalDevice> devices(count);
    if (enumerate(instance,&count,devices.data())!=VK_SUCCESS) return false;
    devices.resize(count);
    for (auto device: devices) {
        uint32_t n=0;
        queues(device,&n,nullptr);
        std::vector<VkQueueFamilyProperties> families(n);
        queues(device,&n,families.data());
        bool present=false;
        uint32_t family=0;
        for (uint32_t i=0;i<n;++i) {
            VkBool32 supported=VK_FALSE;
            if (families[i].queueCount && (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
                support(device,i,surface,&supported)==VK_SUCCESS && supported) { present=true; family=i; break; }
        }
        if (!present) continue;
        uint32_t f=0,m=0,e=0;
        VkSurfaceCapabilitiesKHR capabilities{};
        if (formats(device,surface,&f,nullptr)!=VK_SUCCESS || !f ||
            modes(device,surface,&m,nullptr)!=VK_SUCCESS || !m ||
            caps(device,surface,&capabilities)!=VK_SUCCESS ||
            !(capabilities.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) ||
            extensions(device,nullptr,&e,nullptr)!=VK_SUCCESS || !e) continue;
        std::vector<VkExtensionProperties> available(e);
        if (extensions(device,nullptr,&e,available.data())!=VK_SUCCESS) continue;
        bool swapchain=false;
        for (uint32_t i=0;i<e;++i)
            if (std::string_view(available[i].extensionName)==VK_KHR_SWAPCHAIN_EXTENSION_NAME) swapchain=true;
        if (!swapchain) continue;
        std::vector<VkSurfaceFormatKHR> choices(f);
        std::vector<VkPresentModeKHR> presentModes(m);
        if (formats(device,surface,&f,choices.data())!=VK_SUCCESS || !f ||
            modes(device,surface,&m,presentModes.data())!=VK_SUCCESS || !m) continue;
        choices.resize(f);
        presentModes.resize(m);
        if (std::find(presentModes.begin(),presentModes.end(),VK_PRESENT_MODE_FIFO_KHR)==presentModes.end()) continue;
        VkSurfaceFormatKHR chosen=choices.front();
        if (f==1 && chosen.format==VK_FORMAT_UNDEFINED) chosen.format=VK_FORMAT_B8G8R8A8_UNORM;
        else {
            for (const auto& candidate: choices)
                if (candidate.format==VK_FORMAT_B8G8R8A8_UNORM || candidate.format==VK_FORMAT_R8G8B8A8_UNORM) {
                    chosen=candidate; break;
                }
        }
        if (chosen.format==VK_FORMAT_UNDEFINED) continue;
        if (plan) *plan={device,family,chosen,capabilities};
        return true;
    }
    return false;
}
}
