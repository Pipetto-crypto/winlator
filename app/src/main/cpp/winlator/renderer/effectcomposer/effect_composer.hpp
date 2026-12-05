#pragma once

#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <memory>

#include <android/log.h>
#include <android/hardware_buffer.h>

#include "drawable.hpp"
#include "effect.hpp"
#include "effect_composer_pool.hpp"
#include "vulkan.hpp"

class XServer;

class EffectComposer {
    private:
        XServer *xserver;
        
        VkInstance instance;
        VkPhysicalDevice physicalDevice;
        VkQueue queue;
        VkFence fence;
        VkCommandPool commandPool;
        VkCommandBuffer commandBuffer;
        VulkanTable dispatchTable;
        DescriptorPoolBuffer poolsBuffer;
        
        std::vector<std::unique_ptr<Effect>> effects;
        
        bool initialized = false;
        std::atomic_bool isOperationPending = false;
        
        VkResult createInstance();
        VkResult pickPhysicalDevice();
        VkResult createDevice();
        
  public:      
        VkDevice device;
        VkDescriptorSetLayout descriptorSetLayout;
        
        VkResult createComposerTexture(Drawable *);
        void destroyComposerTexture(std::unique_ptr<ComposerTexture>);
        void apply(Drawable *);
        bool isSuitableForColorSwap(Drawable *);
        bool isPending();
        
        EffectComposer(XServer *xserver);
};