#pragma once

#include <vulkan/vulkan.h>

#define AHARDWAREBUFFER_FORMAT_B8G8R8A8_UNORM 5

struct VulkanTable {
    PFN_vkGetFenceFdKHR GetFenceFdKHR;
    PFN_vkImportSemaphoreFdKHR ImportSemaphoreFdKHR;
    PFN_vkGetSemaphoreFdKHR GetSemaphoreFdKHR;
};

inline VkFormat from_ahardwarebuffer_format(int format) {
    switch(format) {
        case AHARDWAREBUFFER_FORMAT_B8G8R8A8_UNORM:
            return VK_FORMAT_B8G8R8A8_UNORM;
        case AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM:
            return VK_FORMAT_R8G8B8A8_UNORM;
        default:
            return VK_FORMAT_R8G8B8A8_UNORM;            
    }
}