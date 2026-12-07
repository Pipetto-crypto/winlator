#pragma once

#include <mutex>
#include <vector>
#include <array>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_android.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>

struct GLTexture {
    int id;
    bool isDirty;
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
};

struct ComposerTexture {
    bool sizeChanged;
    std::unique_ptr<VulkanTexture> base;
    std::array<std::unique_ptr<VulkanTexture>, 2> staging;
    std::array<VkDescriptorSet, 3> descriptorSets;
    std::array<std::pair<VulkanTexture *, VulkanTexture *>, 3> pairings;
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
    void *data;
    AHardwareBuffer *ahb;
    int sync_fence;
};