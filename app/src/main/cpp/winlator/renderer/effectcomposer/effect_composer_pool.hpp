#pragma once

#include <vulkan/vulkan.h>

#include <vector>
#include <unordered_map>
#include <unordered_set>

struct DescriptorPool {
    VkDescriptorPool handle;
    uint32_t maxSize;
    std::unordered_set<VkImage> bindedImages;
            
    bool isFull() {
        return bindedImages.size() >= maxSize;
    }
            
    void addBindedImage(VkImage image) {
        bindedImages.insert(image);
    }
            
    void removeBindedImage(VkImage image) {
        bindedImages.erase(image);
    }
};
        
class DescriptorPoolBuffer {
    private: 
        std::vector<std::shared_ptr<DescriptorPool>> pools;
        std::unordered_map<VkDescriptorSet, DescriptorPool *> bindedSets;
            
    public:
        void addNew(VkDevice device); 
        DescriptorPool *findFreePool(VkDevice device); 
        DescriptorPool *getPoolForSet(VkDescriptorSet descriptorSet); 
        void addDescriptorBinding(VkDescriptorSet descriptorSet, DescriptorPool *pool);
        void removeDescriptorBinding(VkDescriptorSet descriptorSet); 
        void removeCurrent(VkDevice device);
};