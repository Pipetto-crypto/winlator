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
class EGLRenderer;

class EffectComposer {
    private:
        XServer *xserver;
        
        VkInstance instance;
        VkPhysicalDevice physicalDevice;
        VkQueue queue;
        VkCommandPool commandPool;
        VulkanTable dispatchTable;
        DescriptorPoolBuffer poolsBuffer;
        
        bool initialized = false;
        
        static constexpr uint32_t ringSize = 2;
        uint32_t ringPosition = 0;
        std::array<VkCommandBuffer, ringSize> commandBuffers;
        std::array<VkFence, ringSize> fences;
        std::array<VkSemaphore, ringSize> waitSemaphores;
        std::array<VkSemaphore, ringSize> signalSemaphores;
        
        std::vector<std::unique_ptr<Effect>> effects;
        bool isAnyEffectEnabled();
        bool isSuitableForColorSwap(Drawable *);
        
        void initializeEffects(std::vector<char *>&);
        std::vector<char *> parseScreenEffects(const char *);
        
        VkResult createInstance();
        VkResult pickPhysicalDevice();
        VkResult createDevice();
        
        std::unique_ptr<VulkanTexture> createVulkanTexture(AHardwareBuffer *, int, int, int, VkImageUsageFlags);
        void destroyVulkanTexture(std::unique_ptr<VulkanTexture>, bool);
        
  public:      
        VkDevice device;
        VkDescriptorSetLayout descriptorSetLayout;
        
        std::unique_ptr<ComposerTexture> createComposerTexture(AHardwareBuffer *, int, int);
        std::unique_ptr<ComposerTexture> createComposerTexture(AHardwareBuffer *, int, int, EGLRenderer *);
        
        void destroyComposerTexture(std::unique_ptr<ComposerTexture>);
        void destroyComposerTexture(std::unique_ptr<ComposerTexture>, EGLRenderer *);
        
        std::pair<VulkanTexture *, int> apply(Drawable *, int);
        std::pair<GLTexture *, int> apply(Drawable *, EGLRenderer *);
        
        void reloadEffects(JNIEnv *env);
        
        EffectComposer(XServer *xserver, JNIEnv *env);
};