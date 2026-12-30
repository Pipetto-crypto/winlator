#pragma once

#include <array>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <optional>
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
        
        bool initialized = false;
        
        std::vector<std::unique_ptr<Effect>> effects;
        
        bool isAnyEffectEnabled();
        bool isSuitableForColorSwap(Drawable *);
        
        std::vector<char *> parseScreenConfig(const char *);
        void initializeEffects(std::vector<char *>&);
        void initializeFilters(std::vector<char *>&);
        
        VkResult createInstance();
        VkResult pickPhysicalDevice();
        VkResult createDevice();
        
  public:      
        VkDevice device;
        VkSampler sampler;
        VkDescriptorSetLayout descriptorLayout;
        DescriptorPoolBuffer poolsBuffer;
        
        std::unique_ptr<VulkanTexture> createVulkanTexture(AHardwareBuffer *, int, int, int, VkImageUsageFlags);
        void destroyVulkanTexture(std::unique_ptr<VulkanTexture>, bool);
        
        std::unique_ptr<ComposerTexture> createComposerTexture(AHardwareBuffer *, int, int);
        std::unique_ptr<ComposerTexture> createComposerTexture(AHardwareBuffer *, int, int, EGLRenderer *);
        
        void destroyComposerTexture(std::unique_ptr<ComposerTexture>);
        void destroyComposerTexture(std::unique_ptr<ComposerTexture>, EGLRenderer *);
        
        std::pair<VulkanTexture *, int> apply(Drawable *, int);
        std::pair<GLTexture *, int> apply(Drawable *, EGLRenderer *);
        
        void reloadEffects(JNIEnv *env);
        
        EffectComposer(XServer *xserver, JNIEnv *env);
        ~EffectComposer();
};