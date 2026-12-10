#pragma once

#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <memory>

#include <android/log.h>
#include <android/hardware_buffer.h>

#include <jni.h>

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
        
        bool isAnyEffectEnabled(Drawable *drawable);
        void initializeEffects(std::vector<char *>&);
        std::vector<char *> parseScreenEffects(const char *);
        
        VkResult createInstance();
        VkResult pickPhysicalDevice();
        VkResult createDevice();
        
        std::unique_ptr<VulkanTexture> createVulkanTexture(AHardwareBuffer *, int, int, bool);
        void destroyVulkanTexture(std::unique_ptr<VulkanTexture>, bool);
        
  public:      
        VkDevice device;
        VkDescriptorSetLayout descriptorSetLayout;
        
        std::unique_ptr<ComposerTexture> createComposerTexture(AHardwareBuffer *, int, int);
        void destroyComposerTexture(std::unique_ptr<ComposerTexture>);
        VulkanTexture* apply(Drawable *);
        bool isSuitableForColorSwap(Drawable *);
        bool isPending();
        
        EffectComposer(XServer *xserver, JNIEnv *env);
};