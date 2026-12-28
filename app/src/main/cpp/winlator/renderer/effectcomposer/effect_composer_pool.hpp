#pragma once

#include <vulkan/vulkan.h>

#include <vector>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

struct DescriptorPool {
    VkDescriptorPool handle;
    uint32_t maxSize;
    uint32_t size = 0;
    std::vector<VkDescriptorType> types;
    std::unordered_map<VkDescriptorSet, std::vector<VkImage>> imageBinds;
    
    bool hasTypes(std::vector<VkDescriptorType>& types) {
        return std::all_of(types.begin(), types.end(), [&](const auto& x) { return std::find(this->types.begin(), this->types.end(), x) != this->types.end(); });
    }
            
    bool isFull() {
        return size >= maxSize;
    }
            
    void addImageBind(VkDescriptorSet set, VkImage image) {
        imageBinds[set].push_back(image);
        size++;
    }
            
    void removeImageBind(VkDescriptorSet set, VkImage image) {
        auto it = imageBinds.find(set);
        if (it == imageBinds.end())
            return;
            
        it->second.erase(std::remove(it->second.begin(), it->second.end(), image), it->second.end());
        
        if (it->second.empty())
            imageBinds.erase(set);
            
        size--;
    }
    
    void removeBindings(VkDescriptorSet set) {
        auto it = imageBinds.find(set);
        if (it == imageBinds.end())
            return;
        
        auto bindings = it->second.size();
            
        it->second.clear();
        imageBinds.erase(set);
            
        size = size - bindings;
    }
};
        
class DescriptorPoolBuffer {
    private: 
        std::vector<std::shared_ptr<DescriptorPool>> pools;
        std::unordered_map<VkDescriptorSet, DescriptorPool *> bindedSets;
            
    public:
        void addNew(VkDevice, std::vector<VkDescriptorType>&); 
        DescriptorPool *findFreePool(VkDevice, std::vector<VkDescriptorType>); 
        DescriptorPool *getPoolForSet(VkDescriptorSet); 
        void addDescriptorBinding(VkDescriptorSet, DescriptorPool *);
        void removeDescriptorBinding(VkDescriptorSet); 
        void removeCurrent(VkDevice);
        void clear(VkDevice);
};