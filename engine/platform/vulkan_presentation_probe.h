#pragma once
#include <vulkan/vulkan.h>
#include <vector>
#include <algorithm>
#include <limits>
#include <string_view>

namespace black::platform {
// Prefer a combined queue, but allow separate graphics and present families.
struct PresentationPlan {
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    uint32_t presentFamily = 0;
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
    if (count > 64) return false;
    std::vector<VkPhysicalDevice> devices(count);
    if (enumerate(instance,&count,devices.data())!=VK_SUCCESS || count>devices.size()) return false;
    devices.resize(count);
    for (auto device: devices) {
        uint32_t n=0;
        queues(device,&n,nullptr);
        if (!n || n>64) continue;
        std::vector<VkQueueFamilyProperties> families(n);
        queues(device,&n,families.data());
        if (n>families.size()) continue;
        families.resize(n);
        constexpr uint32_t invalid=std::numeric_limits<uint32_t>::max();
        uint32_t family=invalid, presentFamily=invalid;
        for (uint32_t i=0;i<n;++i) {
            if (!families[i].queueCount) continue;
            const bool graphics=(families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)!=0;
            VkBool32 supported=VK_FALSE;
            const bool present=support(device,i,surface,&supported)==VK_SUCCESS && supported;
            if (graphics && family==invalid) family=i;
            if (present && presentFamily==invalid) presentFamily=i;
            if (graphics && present) { family=presentFamily=i; break; }
        }
        if (family==invalid || presentFamily==invalid) continue;
        uint32_t f=0,m=0,e=0;
        VkSurfaceCapabilitiesKHR capabilities{};
        if (formats(device,surface,&f,nullptr)!=VK_SUCCESS || !f ||
            modes(device,surface,&m,nullptr)!=VK_SUCCESS || !m ||
            caps(device,surface,&capabilities)!=VK_SUCCESS ||
            (capabilities.supportedUsageFlags & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)) !=
                (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT) ||
            extensions(device,nullptr,&e,nullptr)!=VK_SUCCESS || !e || f>256 || m>256 || e>1024) continue;
        std::vector<VkExtensionProperties> available(e);
        if (extensions(device,nullptr,&e,available.data())!=VK_SUCCESS || e>available.size()) continue;
        bool swapchain=false;
        for (uint32_t i=0;i<e;++i)
            if (std::string_view(available[i].extensionName)==VK_KHR_SWAPCHAIN_EXTENSION_NAME) swapchain=true;
        if (!swapchain) continue;
        std::vector<VkSurfaceFormatKHR> choices(f);
        std::vector<VkPresentModeKHR> presentModes(m);
        if (formats(device,surface,&f,choices.data())!=VK_SUCCESS || !f ||
            modes(device,surface,&m,presentModes.data())!=VK_SUCCESS || !m ||
            f>choices.size() || m>presentModes.size()) continue;
        choices.resize(f);
        presentModes.resize(m);
        if (std::find(presentModes.begin(),presentModes.end(),VK_PRESENT_MODE_FIFO_KHR)==presentModes.end()) continue;
        VkSurfaceFormatKHR chosen=choices.front();
        if (f==1 && chosen.format==VK_FORMAT_UNDEFINED) chosen.format=VK_FORMAT_B8G8R8A8_UNORM;
        else {
            // Preserve a compositor-supported fallback if neither preferred UNORM format exists.
            for (const auto& candidate: choices)
                if (candidate.format==VK_FORMAT_B8G8R8A8_UNORM || candidate.format==VK_FORMAT_R8G8B8A8_UNORM) {
                    chosen=candidate; break;
                }
        }
        if (chosen.format==VK_FORMAT_UNDEFINED) continue;
        if (plan) *plan={device,family,presentFamily,chosen,capabilities};
        return true;
    }
    return false;
}
}
