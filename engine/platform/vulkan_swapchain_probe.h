#pragma once
#include "vulkan_presentation_probe.h"
#include "vulkan_clear_frame_probe.h"

namespace black::platform {
// Single-frame presentation smoke test; requires transfer destination support.
inline bool ProbeSwapchain(PFN_vkGetInstanceProcAddr get, VkInstance instance,
                           VkSurfaceKHR surface, uint32_t width, uint32_t height) {
    PresentationPlan plan{};
    if (!ProbePresentation(get,instance,surface,&plan)) return false;
    auto create = reinterpret_cast<PFN_vkCreateDevice>(get(instance,"vkCreateDevice"));
    auto getDevice = reinterpret_cast<PFN_vkGetDeviceProcAddr>(get(instance,"vkGetDeviceProcAddr"));
    auto destroyDevice = reinterpret_cast<PFN_vkDestroyDevice>(get(instance,"vkDestroyDevice"));
    if (!create || !getDevice || !destroyDevice) return false;
    const float priority=1.0f;
    VkDeviceQueueCreateInfo queue{};
    queue.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue.queueFamilyIndex=plan.queueFamily;
    queue.queueCount=1;
    queue.pQueuePriorities=&priority;
    const char* extension=VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    VkDeviceCreateInfo info{};
    info.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.queueCreateInfoCount=1;
    info.pQueueCreateInfos=&queue;
    info.enabledExtensionCount=1;
    info.ppEnabledExtensionNames=&extension;
    VkDevice device=VK_NULL_HANDLE;
    if (create(plan.physical,&info,nullptr,&device)!=VK_SUCCESS) return false;
    auto make = reinterpret_cast<PFN_vkCreateSwapchainKHR>(getDevice(device,"vkCreateSwapchainKHR"));
    auto release = reinterpret_cast<PFN_vkDestroySwapchainKHR>(getDevice(device,"vkDestroySwapchainKHR"));
    auto images = reinterpret_cast<PFN_vkGetSwapchainImagesKHR>(getDevice(device,"vkGetSwapchainImagesKHR"));
    auto getQueue = reinterpret_cast<PFN_vkGetDeviceQueue>(getDevice(device,"vkGetDeviceQueue"));
    VkQueue presentQueue=VK_NULL_HANDLE;
    if (getQueue) getQueue(device,plan.queueFamily,0,&presentQueue);
    const auto& caps=plan.caps;
    VkExtent2D extent=caps.currentExtent;
    if (extent.width==std::numeric_limits<uint32_t>::max()) {
        extent.width=std::clamp(width,caps.minImageExtent.width,caps.maxImageExtent.width);
        extent.height=std::clamp(height,caps.minImageExtent.height,caps.maxImageExtent.height);
    }
    uint32_t count=caps.minImageCount;
    if (count<std::numeric_limits<uint32_t>::max() && (!caps.maxImageCount || count<caps.maxImageCount)) ++count;
    VkCompositeAlphaFlagBitsKHR alpha=VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    for (auto candidate: {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                         VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR})
        if (caps.supportedCompositeAlpha & candidate) { alpha=candidate; break; }
    VkSwapchainCreateInfoKHR desc{};
    desc.sType=VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    desc.surface=surface;
    desc.minImageCount=count;
    desc.imageFormat=plan.format.format;
    desc.imageColorSpace=plan.format.colorSpace;
    desc.imageExtent=extent;
    desc.imageArrayLayers=1;
    desc.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    desc.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;
    desc.preTransform=caps.currentTransform;
    desc.compositeAlpha=alpha;
    desc.presentMode=VK_PRESENT_MODE_FIFO_KHR;
    desc.clipped=VK_TRUE;
    VkSwapchainKHR swapchain=VK_NULL_HANDLE;
    bool ok=false;
    if (make && release && images && presentQueue && extent.width && extent.height &&
        (caps.supportedCompositeAlpha & alpha) &&
        (caps.supportedUsageFlags & desc.imageUsage)==desc.imageUsage &&
        make(device,&desc,nullptr,&swapchain)==VK_SUCCESS) {
        uint32_t n=0;
        ok=images(device,swapchain,&n,nullptr)==VK_SUCCESS && n>=count &&
            ProbeClearFrame(getDevice,device,presentQueue,plan.queueFamily,swapchain);
        release(device,swapchain,nullptr);
    }
    destroyDevice(device,nullptr);
    return ok;
}
}
