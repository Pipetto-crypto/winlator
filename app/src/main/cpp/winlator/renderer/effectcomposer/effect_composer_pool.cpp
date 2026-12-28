#include "effect_composer_pool.hpp"

void DescriptorPoolBuffer::addNew(VkDevice device, std::vector<VkDescriptorType>& types) {
    auto descriptorPool = std::make_shared<DescriptorPool>();
    descriptorPool->maxSize = 1024;
    descriptorPool->types = types;
    
    std::vector<VkDescriptorPoolSize> descSizes;
    for (auto& type : types) {
        VkDescriptorPoolSize descSize{};
        descSize.type = type;
        descSize.descriptorCount = descriptorPool->maxSize / types.size();
        descSizes.push_back(descSize);
    }
                
    VkDescriptorPoolCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    createInfo.pNext = nullptr;
    createInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    createInfo.maxSets = descriptorPool->maxSize;
    createInfo.poolSizeCount = static_cast<uint32_t>(descSizes.size());
    createInfo.pPoolSizes = descSizes.data();
                
    vkCreateDescriptorPool(device, &createInfo, nullptr, &descriptorPool->handle);
                
    pools.push_back(descriptorPool);
 }
 
DescriptorPool* DescriptorPoolBuffer::findFreePool(VkDevice device, std::vector<VkDescriptorType> types) {
    for (const auto& pool : pools) {
        if (!pool->hasTypes(types))
            continue;
            
        if (!pool->isFull()) 
            return pool.get();
    }
               
    addNew(device, types);
    return pools.back().get();
}

DescriptorPool* DescriptorPoolBuffer::getPoolForSet(VkDescriptorSet descriptorSet) {
    auto it = bindedSets.find(descriptorSet);
    if (it == bindedSets.end())
        return nullptr;
                        
    return it->second;
}

void DescriptorPoolBuffer::addDescriptorBinding(VkDescriptorSet descriptorSet, DescriptorPool *pool) {
    bindedSets[descriptorSet] = pool;
}
                
void DescriptorPoolBuffer::removeDescriptorBinding(VkDescriptorSet descriptorSet) {
    bindedSets.erase(descriptorSet);
}
            
void DescriptorPoolBuffer::removeCurrent(VkDevice device) {
    auto descriptorPool = pools.back();
    pools.pop_back();
                
    vkDestroyDescriptorPool(device, descriptorPool->handle, nullptr);
}

void DescriptorPoolBuffer::clear(VkDevice device) {
    bindedSets.clear();
    
    for (auto& pool : pools)
        vkDestroyDescriptorPool(device, pool->handle, nullptr);
     
     pools.clear();
}