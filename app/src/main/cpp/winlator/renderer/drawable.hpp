#pragma once

#include <mutex>
#include <vector>
#include <array>
#include <unordered_map>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_android.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>

struct GLTexture {
    int width;
    int height;
    AHardwareBuffer *buffer;
    int id;
    EGLImageKHR eglImage;
    bool sizeChanged;
};

struct VulkanTexture {
    int width;
    int height;
    AHardwareBuffer *buffer;
    VkImage image;
    VkImageView imageView;
    VkDeviceMemory memory;
    VkSampler sampler;
    VkImageLayout imageLayout;
    VkPipelineStageFlagBits pipelineStage;
    VkAccessFlagBits accessFlags;
    
    void transition(VkCommandBuffer commandBuffer, VkImageLayout layout, VkPipelineStageFlagBits stage, VkAccessFlagBits access) {
        bool needTransition = (imageLayout != layout) || (pipelineStage != stage) || (accessFlags != access);
        if (needTransition) {
            VkImageMemoryBarrier imageBarrier{};
            imageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            imageBarrier.pNext = nullptr;
            imageBarrier.srcAccessMask = accessFlags;
            imageBarrier.dstAccessMask = access;
            imageBarrier.oldLayout =  imageLayout;
            imageBarrier.newLayout = layout;
            imageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            imageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            imageBarrier.image = image;
            imageBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            imageBarrier.subresourceRange.baseMipLevel = 0;
            imageBarrier.subresourceRange.levelCount = 1;
            imageBarrier.subresourceRange.baseArrayLayer = 0;
            imageBarrier.subresourceRange.layerCount = 1;
        
            vkCmdPipelineBarrier(commandBuffer, pipelineStage, stage, 0, 0, nullptr, 0, nullptr, 1, &imageBarrier);
        }
        
        pipelineStage = stage;
        imageLayout = layout;
        accessFlags = access;
    }
};

struct SyncRing {
    uint32_t ringPosition = 0;
    std::array<VkCommandBuffer, 4> commandBuffers;
    std::array<VkFence, 4> fences;
    std::array<VkSemaphore, 4> waitSemaphores;
    VkSemaphore signalSemaphore;
    
    VkCommandBuffer getCommandBuffer() {
        return commandBuffers[ringPosition];
    }
    
    VkFence getFence() {
        return fences[ringPosition];
    }
    
    VkSemaphore getWaitSemaphore() {
        return waitSemaphores[ringPosition];
    }
    
    VkSemaphore getSignalSemaphore() {
        return signalSemaphore;
    }
    
    void next() {
        ringPosition = (ringPosition + 1) % 4;
    }
    
    VkResult waitPending(VkDevice device) {
        return vkWaitForFences(device, fences.size(), fences.data(), VK_TRUE, UINT64_MAX);
    }
    
    VkResult init(VkDevice device, VkCommandPool commandPool) {
        VkResult result;
        
        for (size_t i = 0; i < fences.size(); i++) {
            VkFenceCreateInfo fenceCreateInfo{};
            fenceCreateInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
            fenceCreateInfo.pNext = nullptr;
            fenceCreateInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

            result = vkCreateFence(device, &fenceCreateInfo, nullptr, &fences[i]);
            if (result != VK_SUCCESS)
                return result;
        }
    
        for (size_t i = 0; i < waitSemaphores.size(); i++) {
            VkExportSemaphoreCreateInfo externalSemaphoreCreateInfo{};
            externalSemaphoreCreateInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
            externalSemaphoreCreateInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;
    
            VkSemaphoreCreateInfo semaphoreCreateInfo{};
            semaphoreCreateInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
            semaphoreCreateInfo.pNext = &externalSemaphoreCreateInfo;
            semaphoreCreateInfo.flags = 0;
    
            result = vkCreateSemaphore(device, &semaphoreCreateInfo, nullptr, &waitSemaphores[i]);
            if (result != VK_SUCCESS)
                return result;
        }
    
        VkExportSemaphoreCreateInfo externalSemaphoreCreateInfo{};
        externalSemaphoreCreateInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
        externalSemaphoreCreateInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;
    
        VkSemaphoreCreateInfo semaphoreCreateInfo{};
        semaphoreCreateInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        semaphoreCreateInfo.pNext = &externalSemaphoreCreateInfo;
        semaphoreCreateInfo.flags = 0;
        
        result = vkCreateSemaphore(device, &semaphoreCreateInfo, nullptr, &signalSemaphore);
        if (result != VK_SUCCESS) 
            return result;
            
        VkCommandBufferAllocateInfo allocateInfo{};
        allocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocateInfo.commandPool = commandPool;
        allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocateInfo.commandBufferCount = commandBuffers.size();

        result = vkAllocateCommandBuffers(device, &allocateInfo, commandBuffers.data());
        if (result != VK_SUCCESS)
            return result;
        
        return VK_SUCCESS;    
    }
    
    void destroy(VkDevice device, VkCommandPool commandPool) {
        vkFreeCommandBuffers(device, commandPool, commandBuffers.size(), commandBuffers.data());
        
        for (size_t i = 0; i < fences.size(); i++)
            vkDestroyFence(device, fences[i], nullptr);
           
        for (size_t i = 0; i < waitSemaphores.size(); i++)
            vkDestroySemaphore(device, waitSemaphores[i], nullptr);
        
        vkDestroySemaphore(device, signalSemaphore, nullptr);            
    }
};

struct ComposerTexture {
    bool sizeChanged;
    std::unique_ptr<VulkanTexture> base;
    
    uint32_t currentStaging = 0;
    std::array<std::unique_ptr<VulkanTexture>, 2> staging;
    std::array<VkDescriptorSet, 4> stagingSets;
    
    uint32_t currentOutput = 0;
    std::array<std::unique_ptr<VulkanTexture>, 2> output;
    std::array<VkDescriptorSet, 6> outputSets;
    
    std::unordered_map<VulkanTexture *, std::unique_ptr<GLTexture>> glTextureMap;
    
    VulkanTexture* getStaging() {
        auto *texture = staging[currentStaging].get();
        currentStaging ^= 1;
        return texture;
    }
    
    VkDescriptorSet getStagingSet(VulkanTexture *src) {
        if (src == base.get())
            return stagingSets[currentStaging];
        else if (src == staging[0].get())
            return stagingSets[3];
        else    
            return stagingSets[4];        
    }
    
    VulkanTexture* getOutput() {
        auto *texture = output[currentOutput].get();
        currentOutput ^= 1;
        return texture;
    }
    
    VkDescriptorSet getOutputSet(VulkanTexture *src) {
        if (src == base.get())
            return outputSets[currentOutput];
        else if (src == staging[0].get())
            return outputSets[currentOutput + 2];
        else
            return outputSets[currentOutput + 4];                
    }
    
    SyncRing ring;
};

struct Drawable { 
    int id;
    int width;
    int format;
    int height;
    int stride;
    std::unique_ptr<GLTexture> glTexture;
    std::unique_ptr<ComposerTexture> composerTexture;
    bool isDirectContent;
    bool isDisplayX;
    AHardwareBuffer *ahb;
};