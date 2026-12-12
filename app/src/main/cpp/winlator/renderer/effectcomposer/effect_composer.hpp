#pragma once

#include <array>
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
        VkCommandPool commandPool;
        VulkanTable dispatchTable;
        DescriptorPoolBuffer poolsBuffer;
        
        static constexpr uint32_t ringSize = 2;
        uint32_t ringPosition = 0;
        std::array<VkCommandBuffer, ringSize> commandBuffers;
        std::array<VkFence, ringSize> fences;
        std::array<VkSemaphore, ringSize> waitSemaphores;
        std::array<VkSemaphore, ringSize> signalSemaphores;
        
        std::vector<std::unique_ptr<Effect>> effects;
        
        bool initialized = false;
        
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
        
        bool isSuitableForColorSwap(Drawable *);
        
        std::unique_ptr<ComposerTexture> createComposerTexture(AHardwareBuffer *, int, int);
        void destroyComposerTexture(std::unique_ptr<ComposerTexture>);
        
        std::pair<VulkanTexture *, int> apply(Drawable *, int);
        void reloadEffects(JNIEnv *env);
        
        EffectComposer(XServer *xserver, JNIEnv *env);
};