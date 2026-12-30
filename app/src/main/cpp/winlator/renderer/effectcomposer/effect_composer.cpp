#include "effect_composer.hpp"

#include "xserver.hpp"
#include "egl.hpp"

#include "color_swap_effect.hpp"
#include "hdr_effect.hpp"
#include "crt_effect.hpp"
#include "anime_effect.hpp"
#include "gameclarity_effect.hpp"
#include "filmic_effect.hpp"
#include "vivid_effect.hpp"
#include "fsr1_effect.hpp"
#include "sgsr1_effect.hpp"

#define LOG_TAG "EffectComposer"
#define printf(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)

static bool enable_validation = false;

static const std::vector<const char *> layerNames = {
    "VK_LAYER_KHRONOS_validation"
};

static const std::vector<const char *> deviceExtensions = {
    VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME,
    VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME,
    VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME,
    VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME
};

static bool areLayersPresent() {
    std::vector<VkLayerProperties> layerProps;
    uint32_t layerCount;
    VkResult result;
    
    result = vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
    if (result != VK_SUCCESS) 
        return false;
    
    layerProps.resize(layerCount);
    result = vkEnumerateInstanceLayerProperties(&layerCount, layerProps.data());
    if (result != VK_SUCCESS) 
        return false;
    
    for (const auto& name : layerNames) {
        bool layerFound = false;
        for (const auto& layerProp : layerProps) {
            if (!strcmp(layerProp.layerName, name)) {
                layerFound = true;
                break;
            }
        }
        
        if (!layerFound) {
            printf("Layer %s not found", name);
            return false;
        }
    }
    
    return true;
}

VkResult EffectComposer::createInstance() {
    VkResult result;
    
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "EffectComposer";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "EffectComposer";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_1;
    
    if (enable_validation) {
        if (!areLayersPresent()) return VK_ERROR_INITIALIZATION_FAILED;
    }

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = 0;
    createInfo.ppEnabledExtensionNames = nullptr;
    createInfo.enabledLayerCount = enable_validation ? static_cast<uint32_t>(layerNames.size()) : 0;
    createInfo.ppEnabledLayerNames = enable_validation ? layerNames.data() : nullptr;

    result = vkCreateInstance(&createInfo, nullptr, &instance);
    if (result != VK_SUCCESS) {
        printf("Failed to create instance, result %d", result);
        return result;
    }
    
    return VK_SUCCESS;
}

VkResult EffectComposer::pickPhysicalDevice() {
    std::vector<VkPhysicalDevice> physicalDevices;
    uint32_t deviceCount;
    VkResult result;

    result = vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
    if (result != VK_SUCCESS) {
        printf("Failed to enumarate physical devices, result %d", result);
        return result;
    }
    
    physicalDevices.resize(deviceCount);
    vkEnumeratePhysicalDevices(instance, &deviceCount, physicalDevices.data());
    
    physicalDevice = physicalDevices[0];
    return VK_SUCCESS;
}

static uint32_t findQueueIndex(VkPhysicalDevice physicalDevice) {
    uint32_t queueFamilyCount;
    std::vector<VkQueueFamilyProperties> queueFamilyProps;

    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
    if (queueFamilyCount == 0) {
        printf("Failed to query queue family properties");
        return UINT32_MAX;
    }
    
    queueFamilyProps.resize(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilyProps.data());
    
    uint32_t index = 0;
    for (const auto& prop : queueFamilyProps) {
        if (prop.queueFlags & VK_QUEUE_COMPUTE_BIT) {
            return index;
        }
        
        index++;
    }
    
    return UINT32_MAX;
}

VkResult EffectComposer::createDevice() {
    uint32_t queueIndex;
    VkPhysicalDeviceFeatures enabledFeatures{};
    VkResult result;
    
    queueIndex = findQueueIndex(physicalDevice);
    if (queueIndex == UINT32_MAX) {
        printf("Failed to find suitable queue index");
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    VkDeviceQueueCreateInfo queueCreateInfo{};
    queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueCreateInfo.queueFamilyIndex = queueIndex;
    queueCreateInfo.queueCount = 1;
    
    float queuePriority = 1.0f;
    queueCreateInfo.pQueuePriorities = &queuePriority;
    
    enabledFeatures.shaderStorageImageWriteWithoutFormat = true;
    
    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount = 1;
    createInfo.pQueueCreateInfos = &queueCreateInfo;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
    createInfo.ppEnabledExtensionNames = deviceExtensions.data();
    createInfo.enabledLayerCount = 0;
    createInfo.pEnabledFeatures = &enabledFeatures;
    
    result = vkCreateDevice(physicalDevice, &createInfo, nullptr, &device);
    if (result != VK_SUCCESS) {
        printf("Failed to create device, result %d", result);
        return result;
    }
    
    dispatchTable.GetFenceFdKHR = (PFN_vkGetFenceFdKHR)vkGetDeviceProcAddr(device, "vkGetFenceFdKHR");
    dispatchTable.GetSemaphoreFdKHR = (PFN_vkGetSemaphoreFdKHR)vkGetDeviceProcAddr(device, "vkGetSemaphoreFdKHR");
    dispatchTable.ImportSemaphoreFdKHR = (PFN_vkImportSemaphoreFdKHR)vkGetDeviceProcAddr(device, "vkImportSemaphoreFdKHR");
     
    vkGetDeviceQueue(device, queueIndex, 0, &queue);
    
    VkCommandPoolCreateInfo poolCreateInfo{};
    poolCreateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolCreateInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolCreateInfo.queueFamilyIndex = queueIndex;

    result = vkCreateCommandPool(device, &poolCreateInfo, nullptr, &commandPool);
    if (result != VK_SUCCESS) {
        printf("Failed to create command pool, result %d", result);
        return result;
    }
    
    VkDescriptorSetLayoutBinding bindings[] = {
        {
            .binding = 0,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .descriptorCount = 1,
            .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
            .pImmutableSamplers = nullptr
        },
        {
            .binding = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
            .descriptorCount = 1,
            .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
            .pImmutableSamplers = nullptr
        }
    };  
    
    VkDescriptorSetLayoutCreateInfo descriptorSetCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .bindingCount = 2,
        .pBindings = bindings
    }; 
    
    result = vkCreateDescriptorSetLayout(device, &descriptorSetCreateInfo, nullptr, &descriptorLayout);
    if (result != VK_SUCCESS) {
        printf("Failed to create descriptor set layout, result %d", result);
        return result;
    }
    
    VkSamplerCreateInfo samplerCreateInfo{};
    samplerCreateInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerCreateInfo.pNext = nullptr;
    samplerCreateInfo.flags = 0;
    samplerCreateInfo.magFilter = VK_FILTER_LINEAR;
    samplerCreateInfo.minFilter = VK_FILTER_LINEAR;
    samplerCreateInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerCreateInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerCreateInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerCreateInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerCreateInfo.mipLodBias = 0;
    samplerCreateInfo.anisotropyEnable = VK_FALSE;
    samplerCreateInfo.compareEnable = VK_FALSE;
    samplerCreateInfo.minLod = 0;
    samplerCreateInfo.maxLod = 1;
    samplerCreateInfo.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    samplerCreateInfo.unnormalizedCoordinates = VK_FALSE;
    
    result = vkCreateSampler(device, &samplerCreateInfo, nullptr, &sampler);
    if (result != VK_SUCCESS) {
        printf("Failed to create texture sampler, result %d", result);
        return result;
    }
    
    return VK_SUCCESS;
}

static uint32_t pick_memory_index(VkPhysicalDevice physicalDevice, uint32_t memoryBits) {
    VkPhysicalDeviceMemoryProperties memoryProps{};
    uint32_t idx;

    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProps);

    for (idx = 0; idx < memoryProps.memoryTypeCount; idx++) {
        if (memoryBits & (1u << idx))
            return idx;
    }

    return UINT32_MAX;
}

std::unique_ptr<VulkanTexture> EffectComposer::createVulkanTexture(AHardwareBuffer *buffer, int width, int height, int format, VkImageUsageFlags usage) {
    VkResult result;
    
    VkComponentMapping componentsMapping{
        VK_COMPONENT_SWIZZLE_IDENTITY,
        VK_COMPONENT_SWIZZLE_IDENTITY,
        VK_COMPONENT_SWIZZLE_IDENTITY,
        VK_COMPONENT_SWIZZLE_IDENTITY
    };

    VkImageSubresourceRange subresourceRange{
        VK_IMAGE_ASPECT_COLOR_BIT,
        0,
        1,
        0,
        1
    };
    
    std::unique_ptr<VulkanTexture> texture = std::make_unique<VulkanTexture>();
    
    VkAndroidHardwareBufferPropertiesANDROID ahbProps{};
    ahbProps.sType = VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID;
    ahbProps.pNext = nullptr;
    
    if (buffer) {
        result = vkGetAndroidHardwareBufferPropertiesANDROID(device, buffer, &ahbProps);
        if (result != VK_SUCCESS) {
            printf("Failed to query source AHardwareBuffer properties, result %d", result);
            return nullptr;
        }
    }    
    
    VkExternalMemoryImageCreateInfo externalCreateInfo{};
    externalCreateInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalCreateInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;

    VkImageCreateInfo imageCreateInfo{};
    imageCreateInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageCreateInfo.pNext = buffer ? &externalCreateInfo : nullptr;
    imageCreateInfo.imageType = VK_IMAGE_TYPE_2D;
    imageCreateInfo.format = from_ahardwarebuffer_format(format);
    imageCreateInfo.extent = { static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1 };
    imageCreateInfo.mipLevels = 1;
    imageCreateInfo.arrayLayers = 1;
    imageCreateInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageCreateInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageCreateInfo.usage = usage;
    imageCreateInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageCreateInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    result = vkCreateImage(device, &imageCreateInfo, nullptr, &texture->image);
    if (result != VK_SUCCESS) {
        printf("Failed to create src texture image, result %d\n", result);
        return nullptr;
    }
    
    VkMemoryRequirements imageMemoryReqs{};
    
    VkImportAndroidHardwareBufferInfoANDROID importAHB{};
    importAHB.sType = VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID;
    importAHB.buffer = buffer;
    
    VkMemoryDedicatedAllocateInfo dedicatedInfo{};
    dedicatedInfo.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    dedicatedInfo.pNext = buffer ? &importAHB : nullptr;
    dedicatedInfo.image = texture->image;
    dedicatedInfo.buffer = nullptr;
    
    if (!buffer)
        vkGetImageMemoryRequirements(device, texture->image, &imageMemoryReqs);
    
    VkMemoryAllocateInfo allocateInfo{};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.pNext = &dedicatedInfo;
    allocateInfo.allocationSize = buffer ? ahbProps.allocationSize : imageMemoryReqs.size;
    allocateInfo.memoryTypeIndex = pick_memory_index(physicalDevice, buffer ? ahbProps.memoryTypeBits : imageMemoryReqs.memoryTypeBits);

    result = vkAllocateMemory(device, &allocateInfo, nullptr, &texture->memory);
    if (result != VK_SUCCESS) {
        printf("Failed to allocate src texture memory, result %d\n", result);
        vkDestroyImage(device, texture->image, nullptr);
        return nullptr;
    }

    result = vkBindImageMemory(device, texture->image, texture->memory, 0);
    if (result != VK_SUCCESS) {
        printf("Failed to bind src texture image memory, result %d\n", result);
        vkFreeMemory(device, texture->memory, nullptr);
        vkDestroyImage(device, texture->image, nullptr);
        return nullptr;
    };
    
    VkImageViewCreateInfo imageViewCreateInfo{};
    imageViewCreateInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    imageViewCreateInfo.image = texture->image;
    imageViewCreateInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    imageViewCreateInfo.format = from_ahardwarebuffer_format(format);
    imageViewCreateInfo.components = componentsMapping;
    imageViewCreateInfo.subresourceRange = subresourceRange;

    result = vkCreateImageView(device, &imageViewCreateInfo, nullptr, &texture->imageView);
    if (result != VK_SUCCESS) {
        printf("Failed to create src texture image view, result %d\n", result);
        vkFreeMemory(device, texture->memory, nullptr);
        vkDestroyImageView(device, texture->imageView, nullptr);
        vkDestroyImage(device, texture->image, nullptr);
        return nullptr;
    }
    
    texture->imageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    texture->pipelineStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    texture->accessFlags = static_cast<VkAccessFlagBits>(0);
    texture->buffer = buffer;
    texture->width = width;
    texture->height = height;
    
    return texture;
}

void EffectComposer::destroyVulkanTexture(std::unique_ptr<VulkanTexture> texture, bool release) {
    if (!texture)
        return;
    
    if (texture->memory != VK_NULL_HANDLE) 
        vkFreeMemory(device, texture->memory, nullptr);
        
    if (texture->imageView != VK_NULL_HANDLE)
        vkDestroyImageView(device, texture->imageView, nullptr);
        
    if (texture->image != VK_NULL_HANDLE)    
        vkDestroyImage(device, texture->image, nullptr);
    
    if (texture->buffer && release)
        AHardwareBuffer_release(texture->buffer);
}

std::unique_ptr<ComposerTexture> EffectComposer::createComposerTexture(AHardwareBuffer *buffer, int width, int height) {
    VkResult result;
    int res;

    std::unique_ptr<ComposerTexture> texture = std::make_unique<ComposerTexture>();
    
    AHardwareBuffer_Desc outDesc{};
    AHardwareBuffer_describe(buffer, &outDesc);
    
    texture->base = createVulkanTexture(buffer, width, height, outDesc.format, VK_IMAGE_USAGE_SAMPLED_BIT);
    if (!texture->base)
        return nullptr;
    
    for (size_t i = 0; i < texture->staging.size(); i++) {
        texture->staging[i] = createVulkanTexture(nullptr, width, height, outDesc.format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
        if (!texture->staging[i]) {
            destroyComposerTexture(std::move(texture));
            return nullptr;
        }    
    }
    
    for (size_t i = 0; i < texture->output.size(); i++) {
        AHardwareBuffer *hardwareBuffer;
        
        res = AHardwareBuffer_allocate(&outDesc, &hardwareBuffer);
        if (res != 0) {
            printf("Failed to allocate destination AHardwareBuffer, result %d", res);
            destroyComposerTexture(std::move(texture));
            return nullptr;
        }
    
        texture->output[i] = createVulkanTexture(hardwareBuffer, width, height, outDesc.format, VK_IMAGE_USAGE_STORAGE_BIT);
        if (!texture->output[i]) {
            destroyComposerTexture(std::move(texture));
            return nullptr;
        }    
    }
    
    for (size_t i = 0; i < texture->stagingSets.size(); i++) {
        auto descriptorPool = poolsBuffer.findFreePool(device, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});

        VkDescriptorSetAllocateInfo descriptorSetAllocateInfo{};
        descriptorSetAllocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        descriptorSetAllocateInfo.descriptorPool = descriptorPool->handle;
        descriptorSetAllocateInfo.descriptorSetCount = 1;
        descriptorSetAllocateInfo.pSetLayouts = &descriptorLayout;

        result = vkAllocateDescriptorSets(device, &descriptorSetAllocateInfo, &texture->stagingSets[i]);
        if (result != VK_SUCCESS) {
            printf("Failed to allocate descriptor sets, result %d", result);
            destroyComposerTexture(std::move(texture));
            return nullptr;
        }
        
        poolsBuffer.addDescriptorBinding(texture->stagingSets[i], descriptorPool);
    }
    
    for (size_t i = 0; i < texture->outputSets.size(); i++) {
        auto descriptorPool = poolsBuffer.findFreePool(device, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});

        VkDescriptorSetAllocateInfo descriptorSetAllocateInfo{};
        descriptorSetAllocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        descriptorSetAllocateInfo.descriptorPool = descriptorPool->handle;
        descriptorSetAllocateInfo.descriptorSetCount = 1;
        descriptorSetAllocateInfo.pSetLayouts = &descriptorLayout;

        result = vkAllocateDescriptorSets(device, &descriptorSetAllocateInfo, &texture->outputSets[i]);
        if (result != VK_SUCCESS) {
            printf("Failed to allocate descriptor sets, result %d", result);
            destroyComposerTexture(std::move(texture));
            return nullptr;
        }
        
        poolsBuffer.addDescriptorBinding(texture->outputSets[i], descriptorPool);
    }
    
    std::array<std::pair<VulkanTexture *, VulkanTexture *>, 4> stagingPairs = {{
        {texture->base.get(), texture->staging[0].get()},
        {texture->base.get(), texture->staging[1].get()},
        {texture->staging[0].get(), texture->staging[1].get()},
        {texture->staging[1].get(), texture->staging[0].get()}
    }};
    
    int index = 0;
    
    for (auto &pair : stagingPairs) {
        auto src = pair.first;
        auto dst = pair.second;
        auto descriptorSet = texture->stagingSets[index];
        
        VkDescriptorImageInfo srcImageInfo{};
        srcImageInfo.sampler = sampler;
        srcImageInfo.imageView = src->imageView;
        srcImageInfo.imageLayout = src == texture->base.get() ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;

        VkDescriptorImageInfo dstImageInfo{};
        dstImageInfo.sampler = nullptr;
        dstImageInfo.imageView = dst->imageView;
        dstImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

        VkWriteDescriptorSet descWrites[2]{};

        descWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descWrites[0].dstSet = descriptorSet;
        descWrites[0].dstBinding = 0;
        descWrites[0].descriptorCount = 1;
        descWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descWrites[0].pImageInfo = &srcImageInfo;

        descWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descWrites[1].dstSet = descriptorSet;
        descWrites[1].dstBinding = 1;
        descWrites[1].descriptorCount = 1;
        descWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        descWrites[1].pImageInfo = &dstImageInfo;

        vkUpdateDescriptorSets(device, 2, descWrites, 0, nullptr);
        
        auto pool = poolsBuffer.getPoolForSet(descriptorSet);
        pool->addImageBind(descriptorSet, src->image);
        pool->addImageBind(descriptorSet, dst->image);
    
        index++;
    }
    
    std::array<std::pair<VulkanTexture *, VulkanTexture *>, 6> outputPairs = {{
        {texture->base.get(), texture->output[0].get()},
        {texture->base.get(), texture->output[1].get()},
        {texture->staging[0].get(), texture->output[0].get()},
        {texture->staging[0].get(), texture->output[1].get()},
        {texture->staging[1].get(), texture->output[0].get()},     
        {texture->staging[1].get(), texture->output[1].get()},         
    }};
    
    index = 0;
    
    for (auto &pair : outputPairs) {
        auto src = pair.first;
        auto dst = pair.second;
        auto descriptorSet = texture->outputSets[index];
        
        VkDescriptorImageInfo srcImageInfo{};
        srcImageInfo.sampler = sampler;
        srcImageInfo.imageView = src->imageView;
        srcImageInfo.imageLayout = src == texture->base.get() ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;

        VkDescriptorImageInfo dstImageInfo{};
        dstImageInfo.sampler = nullptr;
        dstImageInfo.imageView = dst->imageView;
        dstImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

        VkWriteDescriptorSet descWrites[2]{};

        descWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descWrites[0].dstSet = descriptorSet;
        descWrites[0].dstBinding = 0;
        descWrites[0].descriptorCount = 1;
        descWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descWrites[0].pImageInfo = &srcImageInfo;

        descWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descWrites[1].dstSet = descriptorSet;
        descWrites[1].dstBinding = 1;
        descWrites[1].descriptorCount = 1;
        descWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        descWrites[1].pImageInfo = &dstImageInfo;

        vkUpdateDescriptorSets(device, 2, descWrites, 0, nullptr);
        
        auto pool = poolsBuffer.getPoolForSet(descriptorSet);
        pool->addImageBind(descriptorSet, src->image);
        pool->addImageBind(descriptorSet, dst->image);
    
        index++;
    }
    
    result = texture->ring.init(device, commandPool);
    if (result != VK_SUCCESS) {
        printf("Failed to create sync objects, result %d", result);
        return nullptr;
    }
    
    return texture;
}

std::unique_ptr<ComposerTexture> EffectComposer::createComposerTexture(AHardwareBuffer *buffer, int width, int height, EGLRenderer *renderer) {
    auto composerTexture = createComposerTexture(buffer, width, height);
    if (!composerTexture)
        return nullptr;
        
    for (size_t i = 0; i < composerTexture->output.size(); i++) {
        auto *vulkanTexture = composerTexture->output[i].get();
        
        auto glTexture = renderer->allocateTextureDirect(vulkanTexture->buffer);
        if (!glTexture)
            return nullptr;
            
        composerTexture->glTextureMap[vulkanTexture] = std::move(glTexture);
    }
    
    return composerTexture;
}

void EffectComposer::destroyComposerTexture(std::unique_ptr<ComposerTexture> composerTexture) {
    if (!composerTexture) 
        return;
    
    composerTexture->ring.waitPending(device);
    
    for (size_t i = 0; i < composerTexture->outputSets.size(); i++) {
        auto descriptorSet = composerTexture->outputSets[i];
        if (!descriptorSet)
            continue;
        
        auto descriptorPool = poolsBuffer.getPoolForSet(descriptorSet);
        if (!descriptorPool)
            continue;
            
        descriptorPool->removeBindings(descriptorSet);
        
        poolsBuffer.removeDescriptorBinding(descriptorSet);
        vkFreeDescriptorSets(device, descriptorPool->handle, 1, &descriptorSet);
    }
    
    for (size_t i = 0; i < composerTexture->output.size(); i++)
        destroyVulkanTexture(std::move(composerTexture->output[i]), true);
    
    for (size_t i = 0; i < composerTexture->stagingSets.size(); i++) {
        auto descriptorSet = composerTexture->stagingSets[i];
        if (!descriptorSet)
            continue;
        
        auto descriptorPool = poolsBuffer.getPoolForSet(descriptorSet);
        if (!descriptorPool)
            continue;
            
        descriptorPool->removeBindings(descriptorSet);
        
        poolsBuffer.removeDescriptorBinding(descriptorSet);
        vkFreeDescriptorSets(device, descriptorPool->handle, 1, &descriptorSet);
    }
    
    for (size_t i = 0; i < composerTexture->staging.size(); i++)
        destroyVulkanTexture(std::move(composerTexture->staging[i]), false);
    
    destroyVulkanTexture(std::move(composerTexture->base), false);
    
    composerTexture->ring.destroy(device, commandPool);
}    

void EffectComposer::destroyComposerTexture(std::unique_ptr<ComposerTexture> composerTexture, EGLRenderer *renderer) {
    for (size_t i = 0; i < composerTexture->output.size(); i++) {
        auto *vulkanTexture = composerTexture->output[i].get();
        
        auto it = composerTexture->glTextureMap.find(vulkanTexture);
        if (it == composerTexture->glTextureMap.end())
            continue;
        
        renderer->destroyTexture(std::move(it->second));
    }
    
    destroyComposerTexture(std::move(composerTexture));
}

bool EffectComposer::isSuitableForColorSwap(Drawable *drawable) {
    if (!initialized)
        return false;
        
    return (xserver->isDisplayX() && xserver->surfaceFormat == AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM && !drawable->isDirectContent && !drawable->isDisplayX) ||
           (xserver->isDisplayX() && xserver->surfaceFormat != drawable->format);
}

bool EffectComposer::isAnyEffectEnabled() {
    if (!initialized)
        return false;
    
    return effects.size() > 1;
}

std::pair<VulkanTexture *, int> EffectComposer::apply(Drawable *drawable, int syncFd) {
    bool isColorSwap = isSuitableForColorSwap(drawable);
    bool isAnyEffect = isAnyEffectEnabled();
    
    if (!isColorSwap && !isAnyEffect)
        return {nullptr, -1};
        
    if (!drawable->composerTexture) {
        drawable->composerTexture = createComposerTexture(drawable->ahb, drawable->width, drawable->height);
        if (!drawable->composerTexture) {
            printf("Failed to create composer texture");
            return {nullptr, -1};
        }
        
        drawable->composerTexture->sizeChanged = false;
    }
    else if (drawable->composerTexture->sizeChanged) {
        destroyComposerTexture(std::move(drawable->composerTexture));
        
        drawable->composerTexture = createComposerTexture(drawable->ahb, drawable->width, drawable->height);
        if (!drawable->composerTexture) {
            printf("Failed to resize composer texture");
            return {nullptr, -1};
        }
        
        drawable->composerTexture->sizeChanged = false;
    }
    
    auto &composerTexture = drawable->composerTexture;
    
    VkFence fence = composerTexture->ring.getFence();
    VkCommandBuffer commandBuffer = composerTexture->ring.getCommandBuffer();
    VkSemaphore waitSemaphore = composerTexture->ring.getWaitSemaphore();
    VkSemaphore signalSemaphore = composerTexture->ring.getSignalSemaphore();
    
    vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    vkResetFences(device, 1, &fence);
    
    vkResetCommandBuffer(commandBuffer, 0);
    
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.pNext = nullptr;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    beginInfo.pInheritanceInfo = nullptr;
    
    vkBeginCommandBuffer(commandBuffer, &beginInfo);
    
    VulkanTexture *srcTexture = composerTexture->base.get();
    VulkanTexture *dstTexture = nullptr;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    
    for (size_t i = isColorSwap ? 0 : 1; i < effects.size(); i++) {
        auto& effect = effects[i];
        
        if (i == (effects.size() - 1)) {
            descriptorSet = composerTexture->getOutputSet(srcTexture);
            dstTexture = composerTexture->getOutput();
            
            srcTexture->transition(commandBuffer, srcTexture == composerTexture->base.get() ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
            dstTexture->transition(commandBuffer, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);
    
            effect->apply(commandBuffer, srcTexture, dstTexture, descriptorSet);
            
            srcTexture = dstTexture;
            break;
        }
        
        descriptorSet = composerTexture->getStagingSet(srcTexture);
        dstTexture = composerTexture->getStaging();
        
        srcTexture->transition(commandBuffer, srcTexture == composerTexture->base.get() ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        dstTexture->transition(commandBuffer, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);
        
        effect->apply(commandBuffer, srcTexture, dstTexture, descriptorSet);
            
        srcTexture = dstTexture;
    }

    vkEndCommandBuffer(commandBuffer);
    
    if (syncFd > -1) {
        VkImportSemaphoreFdInfoKHR importInfo{};
        importInfo.sType = VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_FD_INFO_KHR;
        importInfo.semaphore = waitSemaphore;
        importInfo.flags = VK_SEMAPHORE_IMPORT_TEMPORARY_BIT;
        importInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;
        importInfo.fd = syncFd;

        dispatchTable.ImportSemaphoreFdKHR(device, &importInfo);
    }
    
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = nullptr;
    submitInfo.waitSemaphoreCount = (syncFd > -1) ? 1 : 0;
    submitInfo.pWaitSemaphores = (syncFd > -1) ? &waitSemaphore : nullptr;
    submitInfo.pWaitDstStageMask = (syncFd > -1) ? &waitStage : nullptr;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &signalSemaphore;
    
    vkQueueSubmit(queue, 1, &submitInfo, fence);
    
    VkSemaphoreGetFdInfoKHR fdInfo{};
    fdInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR;
    fdInfo.semaphore = signalSemaphore;
    fdInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;

    int outFd = -1;
    dispatchTable.GetSemaphoreFdKHR(device, &fdInfo, &outFd);
    
    composerTexture->ring.next();
    
    return {dstTexture, outFd};
}

std::pair<GLTexture *, int> EffectComposer::apply(Drawable *drawable, EGLRenderer *renderer) {
    bool isColorSwap = isSuitableForColorSwap(drawable);
    bool isAnyEffect = isAnyEffectEnabled();
    
    if (!isColorSwap && !isAnyEffect)
        return {nullptr, -1};
        
    if (!drawable->composerTexture) {
        drawable->composerTexture = createComposerTexture(drawable->ahb, drawable->width, drawable->height, renderer);
        if (!drawable->composerTexture) {
            printf("Failed to create composer texture");
            return {nullptr, -1};
        }
        
        drawable->composerTexture->sizeChanged = false;
    }
    else if (drawable->composerTexture->sizeChanged) {
        destroyComposerTexture(std::move(drawable->composerTexture), renderer);
        
        drawable->composerTexture = createComposerTexture(drawable->ahb, drawable->width, drawable->height, renderer);
        if (!drawable->composerTexture) {
            printf("Failed to resize composer texture");
            return {nullptr, -1};
        }
        
        drawable->composerTexture->sizeChanged = false;
    }
    
    auto &composerTexture = drawable->composerTexture;
    
    VkFence fence = composerTexture->ring.getFence();
    VkCommandBuffer commandBuffer = composerTexture->ring.getCommandBuffer();
    VkSemaphore signalSemaphore = composerTexture->ring.getSignalSemaphore();
    
    vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    vkResetFences(device, 1, &fence);
    
    vkResetCommandBuffer(commandBuffer, 0);
    
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.pNext = nullptr;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    beginInfo.pInheritanceInfo = nullptr;
    
    vkBeginCommandBuffer(commandBuffer, &beginInfo);
    
    VulkanTexture *srcTexture = composerTexture->base.get();
    VulkanTexture *dstTexture = nullptr;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    
    for (size_t i = isColorSwap ? 0 : 1; i < effects.size(); i++) {
        auto& effect = effects[i];
        
        if (i == (effects.size() - 1)) {
            descriptorSet = composerTexture->getOutputSet(srcTexture);
            dstTexture = composerTexture->getOutput();
            
            srcTexture->transition(commandBuffer, srcTexture == composerTexture->base.get() ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
            dstTexture->transition(commandBuffer, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);
            
            effect->apply(commandBuffer, srcTexture, dstTexture, descriptorSet);
            break;
        }
        
        descriptorSet = composerTexture->getStagingSet(srcTexture);
        dstTexture = composerTexture->getStaging();
        
        srcTexture->transition(commandBuffer, srcTexture == composerTexture->base.get() ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        dstTexture->transition(commandBuffer, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);
            
        effect->apply(commandBuffer, srcTexture, dstTexture, descriptorSet);
            
        srcTexture = dstTexture;
    }
    
    vkEndCommandBuffer(commandBuffer);
    
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = nullptr;
    submitInfo.waitSemaphoreCount = 0;
    submitInfo.pWaitSemaphores = nullptr;
    submitInfo.pWaitDstStageMask = nullptr;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &signalSemaphore;
    
    vkQueueSubmit(queue, 1, &submitInfo, fence);
    
    VkSemaphoreGetFdInfoKHR fdInfo{};
    fdInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR;
    fdInfo.semaphore = signalSemaphore;
    fdInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;

    int outFd = -1;
    dispatchTable.GetSemaphoreFdKHR(device, &fdInfo, &outFd);
    
    composerTexture->ring.next();
    
    auto& glTexture = composerTexture->glTextureMap[dstTexture];
    return {glTexture.get(), outFd};
}

std::vector<char *> EffectComposer::parseScreenConfig(const char *conf) {
    std::vector<char *> config;
    
    char *p = strtok((char *)conf, ";");
    while (p != nullptr) {
        config.push_back(p);
        p = strtok(nullptr, ";");
    }
    
    return config;
}

void EffectComposer::initializeEffects(std::vector<char *>& effects) {
    VkResult result;
    
    for (auto& effect : effects) {
        if (!strcmp(effect, "crt")) {
            std::unique_ptr<Effect> crtEffect = std::make_unique<CRTEffect>(this);
            result = crtEffect->create();
            if (result == VK_SUCCESS) {
                printf("Adding CRTEffect pipeline");
                this->effects.push_back(std::move(crtEffect));
            }
        }
        else if(!strcmp(effect, "anime")) {
            std::unique_ptr<Effect> animeEffect = std::make_unique<AnimeEffect>(this);
            result = animeEffect->create();
            if (result == VK_SUCCESS) {
                printf("Adding AnimeEffect pipeline");
                this->effects.push_back(std::move(animeEffect));
            }
        }
        else if (!strcmp(effect, "hdr")) {
            std::unique_ptr<Effect> hdrEffect = std::make_unique<HDREffect>(this);
            result = hdrEffect->create();
            if (result == VK_SUCCESS) {
                printf("Adding HDREffect pipeline");
                this->effects.push_back(std::move(hdrEffect));
            }
        }
        else if (!strcmp(effect, "vivid")) {
            std::unique_ptr<Effect> vividEffect = std::make_unique<VividEffect>(this);
            result = vividEffect->create();
            if (result == VK_SUCCESS) {
                printf("Adding VividEffect pipeline");
                this->effects.push_back(std::move(vividEffect));
            }
        }
        else if (!strcmp(effect, "filmic")) {
            std::unique_ptr<Effect> filmicEffect = std::make_unique<FilmicEffect>(this);
            result = filmicEffect->create();
            if (result == VK_SUCCESS) {
                printf("Adding FilmicEffect pipeline");
                this->effects.push_back(std::move(filmicEffect));
            }
        }
        else if (!strcmp(effect, "gameclarity")) {
            std::unique_ptr<Effect> gameClarityEffect = std::make_unique<GameClarityEffect>(this);
            result = gameClarityEffect->create();
            if (result == VK_SUCCESS) {
                printf("Adding GameClarityEffect pipeline");
                this->effects.push_back(std::move(gameClarityEffect));
            }
        }
    }
}

void EffectComposer::initializeFilters(std::vector<char *>& filters) {
    VkResult result;
    
    if (!strcmp(filters[0], "fsr")) {
        auto fsr1Effect = std::make_unique<FSR1Effect>(this);
        result = fsr1Effect->create();
        if (result == VK_SUCCESS) {
            printf("Adding FSR upscaler to pipeline");
            fsr1Effect->setSharpness(atoi(filters[1]));
            this->effects.push_back(std::move(fsr1Effect));
        }
    }
    else if (!strcmp(filters[0], "sgsr1")) {
        auto sgsr1Effect = std::make_unique<SGSR1Effect>(this);
        result = sgsr1Effect->create();
        if (result == VK_SUCCESS) {
            printf("Adding SGSR1 upscaler to pipeline");
            sgsr1Effect->setSharpness(atoi(filters[1]));
            this->effects.push_back(std::move(sgsr1Effect));
        }
    }
}

void EffectComposer::reloadEffects(JNIEnv *env) {
    auto lock = xserver->windowLock.lock();
    
    vkDeviceWaitIdle(device);
    
    if (effects.size() > 1)
        effects.erase(effects.begin() + 1, effects.end());
        
    jstring key = env->NewStringUTF("effect");
    jstring effectsObj = static_cast<jstring>(env->CallObjectMethod(xserver->screenConfigObj, xserver->jniTable->getValue, key));
    const char *effects = env->GetStringUTFChars(effectsObj, 0);
    
    std::vector<char *> effectsList = parseScreenConfig(effects);
    initializeEffects(effectsList);
    env->ReleaseStringUTFChars(effectsObj, effects);
    env->DeleteLocalRef(effectsObj);
    
    key = env->NewStringUTF("filter");
    jstring filtersObj = static_cast<jstring>(env->CallObjectMethod(xserver->screenConfigObj, xserver->jniTable->getValue, key));
    const char *filters = env->GetStringUTFChars(filtersObj, 0);
    
    std::vector<char *> filtersList = parseScreenConfig(filters);
    initializeFilters(filtersList);
    env->ReleaseStringUTFChars(filtersObj, filters);
    env->DeleteLocalRef(filtersObj);
    
    env->DeleteLocalRef(key);    
}

EffectComposer::EffectComposer(XServer *xserver, JNIEnv *env) {
    this->xserver = xserver;
    
    VkResult result;
    
    result = createInstance();
    if (result != VK_SUCCESS) {
        printf("Failed to create instance, result %d", result);
        return;
    }
    
    result = pickPhysicalDevice();
    if (result != VK_SUCCESS) {
        printf("Failed to find a suitable physical device, result %d", result);
        return;
    }
    
    result = createDevice();
    if (result != VK_SUCCESS) {
        printf("Failed to create device, result %d", result);
        return;
    }
    
    std::unique_ptr<Effect> colorSwapEffect = std::make_unique<ColorSwapEffect>(this);
    result = colorSwapEffect->create();
    if (result != VK_SUCCESS) {
        printf("Failed to create pipelines, result %d", result);
        return;
    }
    
    effects.push_back(std::move(colorSwapEffect));
    
    jstring key = env->NewStringUTF("effect");
    jstring effectsObj = static_cast<jstring>(env->CallObjectMethod(xserver->screenConfigObj, xserver->jniTable->getValue, key));
    const char *effects = env->GetStringUTFChars(effectsObj, 0);
    
    std::vector<char *> effectsList = parseScreenConfig(effects);
    initializeEffects(effectsList);
    env->ReleaseStringUTFChars(effectsObj, effects);
    env->DeleteLocalRef(effectsObj);
    
    key = env->NewStringUTF("filter");
    jstring filtersObj = static_cast<jstring>(env->CallObjectMethod(xserver->screenConfigObj, xserver->jniTable->getValue, key));
    const char *filters = env->GetStringUTFChars(filtersObj, 0);
    
    std::vector<char *> filtersList = parseScreenConfig(filters);
    initializeFilters(filtersList);
    env->ReleaseStringUTFChars(filtersObj, filters);
    env->DeleteLocalRef(filtersObj);
    
    env->DeleteLocalRef(key);
    
    initialized = true;
}

EffectComposer::~EffectComposer() {
    vkDeviceWaitIdle(device);
    
    effects.clear();
    poolsBuffer.clear(device);
    
    vkDestroyCommandPool(device, commandPool, nullptr);
    vkDestroyDevice(device, nullptr);
    vkDestroyInstance(instance, nullptr);
}


