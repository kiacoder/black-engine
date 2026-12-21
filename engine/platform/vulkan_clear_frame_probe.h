#pragma once
#include <vulkan/vulkan.h>
#include <vector>
#include "vulkan_pixel_readback_probe.h"

namespace black::platform {
// Bounded sequential transfer clears; per-image present semaphores are reused only after reacquisition.
inline bool ProbeClearFrame(PFN_vkGetInstanceProcAddr getInstance, VkInstance instance,
                            PFN_vkGetDeviceProcAddr get, VkPhysicalDevice physical, VkDevice device,
                            VkQueue graphicsQueue, VkQueue presentQueue,
                            uint32_t family, VkSwapchainKHR swapchain, VkFormat format, bool verifyPixel, uint32_t frameCount=3) {
    if (!frameCount || frameCount>8) return false;
#define BLACK_LOAD(name) auto name = reinterpret_cast<PFN_##name>(get(device,#name)); if (!name) return false
    BLACK_LOAD(vkGetSwapchainImagesKHR);
    BLACK_LOAD(vkCreateSemaphore);
    BLACK_LOAD(vkDestroySemaphore);
    BLACK_LOAD(vkCreateCommandPool);
    BLACK_LOAD(vkDestroyCommandPool);
    BLACK_LOAD(vkAllocateCommandBuffers);
    BLACK_LOAD(vkAcquireNextImageKHR);
    BLACK_LOAD(vkCreateFence);
    BLACK_LOAD(vkDestroyFence);
    BLACK_LOAD(vkWaitForFences);
    BLACK_LOAD(vkResetFences);
    BLACK_LOAD(vkResetCommandPool);
    BLACK_LOAD(vkBeginCommandBuffer);
    BLACK_LOAD(vkCmdPipelineBarrier);
    BLACK_LOAD(vkCmdClearColorImage);
    BLACK_LOAD(vkEndCommandBuffer);
    BLACK_LOAD(vkQueueSubmit);
    BLACK_LOAD(vkQueuePresentKHR);
    BLACK_LOAD(vkDeviceWaitIdle);
#undef BLACK_LOAD
    uint32_t count=0;
    if (vkGetSwapchainImagesKHR(device,swapchain,&count,nullptr)!=VK_SUCCESS || !count) return false;
    if (count > 64) return false;
    std::vector<VkImage> images(count);
    if (vkGetSwapchainImagesKHR(device,swapchain,&count,images.data())!=VK_SUCCESS || !count || count>images.size()) return false;
    PixelReadbackProbe pixel{};
    if (verifyPixel && !pixel.Create(getInstance,instance,get,physical,device)) {
        pixel.Destroy();
        return false;
    }
    if (!verifyPixel) std::puts("Vulkan one-pixel readback: skipped (format or transfer-src unsupported)");
    VkSemaphore acquired=VK_NULL_HANDLE;
    std::vector<VkSemaphore> rendered(count,VK_NULL_HANDLE);
    VkFence acquireFence=VK_NULL_HANDLE, frameFence=VK_NULL_HANDLE;
    VkCommandPool pool=VK_NULL_HANDLE;
    VkSemaphoreCreateInfo sem{};
    sem.sType=VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex=family;
    bool ok=false;
    do {
        if (vkCreateSemaphore(device,&sem,nullptr,&acquired)!=VK_SUCCESS ||
            vkCreateFence(device,&fenceInfo,nullptr,&acquireFence)!=VK_SUCCESS ||
            vkCreateFence(device,&fenceInfo,nullptr,&frameFence)!=VK_SUCCESS ||
            vkCreateCommandPool(device,&poolInfo,nullptr,&pool)!=VK_SUCCESS) break;
        VkCommandBufferAllocateInfo alloc{};
        alloc.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        alloc.commandPool=pool;
        alloc.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount=1;
        VkCommandBuffer cmd=VK_NULL_HANDLE;
        if (vkAllocateCommandBuffers(device,&alloc,&cmd)!=VK_SUCCESS) break;
        bool semaphoresReady=true;
        for (auto& signal: rendered) {
            if (vkCreateSemaphore(device,&sem,nullptr,&signal)!=VK_SUCCESS) { semaphoresReady=false; break; }
        }
        if (!semaphoresReady) break;
        uint32_t completed=0;
        for (uint32_t frame=0; frame<frameCount; ++frame) {
        if (frame && (vkResetFences(device,1,&acquireFence)!=VK_SUCCESS ||
                      vkResetFences(device,1,&frameFence)!=VK_SUCCESS ||
                      vkResetCommandPool(device,pool,0)!=VK_SUCCESS)) break;
            uint32_t index=0;
            auto result=vkAcquireNextImageKHR(device,swapchain,2000000000ULL,acquired,acquireFence,&index);
            if (result!=VK_SUCCESS && result!=VK_SUBOPTIMAL_KHR) break;
            // Fence completes acquisition before any later early-exit resource teardown.
            if (vkWaitForFences(device,1,&acquireFence,VK_TRUE,2000000000ULL)!=VK_SUCCESS || index>=count) break;
            VkCommandBufferBeginInfo begin{};
            begin.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            if (vkBeginCommandBuffer(cmd,&begin)!=VK_SUCCESS) break;
            VkImageMemoryBarrier barrier{};
            barrier.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
            barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            barrier.image=images[index];
            barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
            VkClearColorValue color{};
            color.float32[0]=SmokeClearRed; color.float32[1]=SmokeClearGreen;
            color.float32[2]=SmokeClearBlue; color.float32[3]=SmokeClearAlpha;
            vkCmdClearColorImage(cmd,images[index],VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&color,1,&barrier.subresourceRange);
            barrier.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout=verifyPixel ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask=verifyPixel ? VK_ACCESS_TRANSFER_READ_BIT : 0;
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                verifyPixel ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                0,0,nullptr,0,nullptr,1,&barrier);
            if (verifyPixel) {
                pixel.Record(cmd,images[index]);
                barrier.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                barrier.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
                barrier.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
                barrier.dstAccessMask=0;
                vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                                     0,0,nullptr,0,nullptr,1,&barrier);
            }
            if (vkEndCommandBuffer(cmd)!=VK_SUCCESS) break;
            const VkPipelineStageFlags stage=VK_PIPELINE_STAGE_TRANSFER_BIT;
            VkSubmitInfo submit{};
            submit.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO;
            submit.waitSemaphoreCount=1; submit.pWaitSemaphores=&acquired; submit.pWaitDstStageMask=&stage;
            submit.commandBufferCount=1; submit.pCommandBuffers=&cmd;
            submit.signalSemaphoreCount=1; submit.pSignalSemaphores=&rendered[index];
            if (vkQueueSubmit(graphicsQueue,1,&submit,frameFence)!=VK_SUCCESS) break;
            VkPresentInfoKHR present{};
            present.sType=VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
            present.waitSemaphoreCount=1; present.pWaitSemaphores=&rendered[index];
            present.swapchainCount=1; present.pSwapchains=&swapchain; present.pImageIndices=&index;
            result=vkQueuePresentKHR(presentQueue,&present);
            const bool presented=result==VK_SUCCESS || result==VK_SUBOPTIMAL_KHR;
            if (vkWaitForFences(device,1,&frameFence,VK_TRUE,5000000000ULL)!=VK_SUCCESS) break;
            if (!presented || (verifyPixel && !pixel.Verify(format))) break;
            ++completed;
        }
        ok=completed==frameCount;
        std::printf("Vulkan bounded frames: %u/%u\n",completed,frameCount);
    } while(false);
    // Smoke-test teardown only; validate presentation semaphore lifetime on real WSI.
    if (vkDeviceWaitIdle(device)!=VK_SUCCESS) ok=false;
    if (pool) vkDestroyCommandPool(device,pool,nullptr);
    if (frameFence) vkDestroyFence(device,frameFence,nullptr);
    if (acquireFence) vkDestroyFence(device,acquireFence,nullptr);
    for (auto signal: rendered) if (signal) vkDestroySemaphore(device,signal,nullptr);
    if (acquired) vkDestroySemaphore(device,acquired,nullptr);
    pixel.Destroy();
    return ok;
}
}
