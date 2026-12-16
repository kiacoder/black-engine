#pragma once
#include <vulkan/vulkan.h>
#include <cstdint>
#include <cstdio>
#include "surface_selection.h"

namespace black::platform {
// One coherent 1x1 host-visible transfer destination for smoke-test pixel evidence.
// This is deliberately not a reusable renderer readback allocator.
struct PixelReadbackProbe {
    VkDevice device=VK_NULL_HANDLE;
    VkBuffer buffer=VK_NULL_HANDLE;
    VkDeviceMemory memory=VK_NULL_HANDLE;
    PFN_vkDestroyBuffer destroyBuffer=nullptr;
    PFN_vkFreeMemory freeMemory=nullptr;
    PFN_vkMapMemory mapMemory=nullptr;
    PFN_vkUnmapMemory unmapMemory=nullptr;
    PFN_vkCmdCopyImageToBuffer copyImage=nullptr;
    PFN_vkCmdPipelineBarrier barrier=nullptr;

    bool Create(PFN_vkGetInstanceProcAddr instanceProc, VkInstance instance,
                PFN_vkGetDeviceProcAddr deviceProc, VkPhysicalDevice physical, VkDevice logical) {
        device=logical;
        const auto properties=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
            instanceProc(instance,"vkGetPhysicalDeviceMemoryProperties"));
        const auto createBuffer=reinterpret_cast<PFN_vkCreateBuffer>(deviceProc(device,"vkCreateBuffer"));
        const auto requirements=reinterpret_cast<PFN_vkGetBufferMemoryRequirements>(deviceProc(device,"vkGetBufferMemoryRequirements"));
        const auto allocate=reinterpret_cast<PFN_vkAllocateMemory>(deviceProc(device,"vkAllocateMemory"));
        const auto bind=reinterpret_cast<PFN_vkBindBufferMemory>(deviceProc(device,"vkBindBufferMemory"));
        destroyBuffer=reinterpret_cast<PFN_vkDestroyBuffer>(deviceProc(device,"vkDestroyBuffer"));
        freeMemory=reinterpret_cast<PFN_vkFreeMemory>(deviceProc(device,"vkFreeMemory"));
        mapMemory=reinterpret_cast<PFN_vkMapMemory>(deviceProc(device,"vkMapMemory"));
        unmapMemory=reinterpret_cast<PFN_vkUnmapMemory>(deviceProc(device,"vkUnmapMemory"));
        copyImage=reinterpret_cast<PFN_vkCmdCopyImageToBuffer>(deviceProc(device,"vkCmdCopyImageToBuffer"));
        barrier=reinterpret_cast<PFN_vkCmdPipelineBarrier>(deviceProc(device,"vkCmdPipelineBarrier"));
        if (!properties || !createBuffer || !requirements || !allocate || !bind ||
            !destroyBuffer || !freeMemory || !mapMemory || !unmapMemory || !copyImage || !barrier) return false;
        VkBufferCreateInfo info{};
        info.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size=4;
        info.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        if (createBuffer(device,&info,nullptr,&buffer)!=VK_SUCCESS) return false;
        VkMemoryRequirements req{};
        requirements(device,buffer,&req);
        VkPhysicalDeviceMemoryProperties mem{};
        properties(physical,&mem);
        uint32_t type=mem.memoryTypeCount;
        const VkMemoryPropertyFlags wanted=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for (uint32_t i=0;i<mem.memoryTypeCount;++i)
            if ((req.memoryTypeBits & (1u<<i)) && (mem.memoryTypes[i].propertyFlags & wanted)==wanted) {
                type=i;
                break;
            }
        if (type==mem.memoryTypeCount) return false;
        VkMemoryAllocateInfo alloc{};
        alloc.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc.allocationSize=req.size;
        alloc.memoryTypeIndex=type;
        if (allocate(device,&alloc,nullptr,&memory)!=VK_SUCCESS) return false;
        return bind(device,buffer,memory,0)==VK_SUCCESS;
    }

    void Record(VkCommandBuffer cmd,VkImage image) const {
        VkBufferImageCopy area{};
        area.imageSubresource.aspectMask=VK_IMAGE_ASPECT_COLOR_BIT;
        area.imageSubresource.mipLevel=0;
        area.imageSubresource.baseArrayLayer=0;
        area.imageSubresource.layerCount=1;
        area.imageExtent={1,1,1};
        copyImage(cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buffer,1,&area);
        VkBufferMemoryBarrier memoryBarrier{};
        memoryBarrier.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        memoryBarrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        memoryBarrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        memoryBarrier.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        memoryBarrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        memoryBarrier.buffer=buffer;
        memoryBarrier.offset=0;
        memoryBarrier.size=4;
        barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,
                0,nullptr,1,&memoryBarrier,0,nullptr);
    }

    bool Verify(VkFormat format) const {
        if (format!=VK_FORMAT_R8G8B8A8_UNORM && format!=VK_FORMAT_B8G8R8A8_UNORM) return false;
        void* mapped=nullptr;
        if (mapMemory(device,memory,0,4,0,&mapped)!=VK_SUCCESS || !mapped) return false;
        const auto* pixel=static_cast<const std::uint8_t*>(mapped);
        const uint32_t ri=format==VK_FORMAT_B8G8R8A8_UNORM ? 2u : 0u;
        const uint32_t bi=format==VK_FORMAT_B8G8R8A8_UNORM ? 0u : 2u;
        const int r=pixel[ri],g=pixel[1],b=pixel[bi],a=pixel[3];
        const bool ok=MatchesSmokeClearRGBA(static_cast<std::uint8_t>(r),
                                            static_cast<std::uint8_t>(g),
                                            static_cast<std::uint8_t>(b),
                                            static_cast<std::uint8_t>(a));
        std::printf("Vulkan 1x1 clear pixel readback RGBA=(%d,%d,%d,%d): %s\n",
                    r,g,b,a,ok ? "verified" : "mismatch");
        unmapMemory(device,memory);
        return ok;
    }

    void Destroy() {
        if (buffer!=VK_NULL_HANDLE && destroyBuffer) destroyBuffer(device,buffer,nullptr);
        if (memory!=VK_NULL_HANDLE && freeMemory) freeMemory(device,memory,nullptr);
        buffer=VK_NULL_HANDLE;
        memory=VK_NULL_HANDLE;
    }
};
}
