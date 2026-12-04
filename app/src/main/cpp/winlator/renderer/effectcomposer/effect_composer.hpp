#pragma once

#include <vector>
#include <unordered_map>
#include <unordered_set>

#include <android/log.h>
#include <android/hardware_buffer.h>

#include "drawable.hpp"
#include "effect_composer_pool.hpp"
#include "vulkan.hpp"

class EffectComposer {
    private:
        struct PushConstants {
            int srcWidth;
            int srcHeight;
            int dstWidth;
            int dstHeight;
        };
        
        VkInstance instance;
        VkPhysicalDevice physicalDevice;
        VkDevice device;
        VkQueue queue;
        VkFence fence;
        VkCommandPool commandPool;
        VkCommandBuffer commandBuffer;
        VkDescriptorSetLayout descriptorSetLayout;
        VkPipelineLayout pipelineLayout;
        DescriptorPoolBuffer poolsBuffer;
        VkPipeline colorSwapPipeline;
        VulkanTable dispatchTable;
        
        bool colorSwapEnabled = false;
        bool initialized = false;
        
        std::atomic_bool isOperationPending = false;
        
        VkResult createInstance();
        VkResult pickPhysicalDevice();
        VkResult createDevice();
        VkResult createPipelines();
        void swapColors(Drawable *drawable);
        
  public:      
        VkResult createComposerTexture(Drawable *);
        void destroyComposerTexture(std::unique_ptr<ComposerTexture>);
        void apply(Drawable *);
        void setColorSwapEnabled(bool);
        bool isColorSwapEnabled();
        bool isEnabled();
        bool isSuitableForColorSwap(Drawable *);
        bool isPending();
        
        EffectComposer();
};