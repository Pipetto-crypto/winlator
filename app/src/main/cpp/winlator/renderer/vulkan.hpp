#pragma once

#include <vulkan/vulkan.h>

struct VulkanTable {
    PFN_vkGetFenceFdKHR GetFenceFdKHR;
};