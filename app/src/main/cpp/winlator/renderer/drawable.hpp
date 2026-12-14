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