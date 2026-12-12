#pragma once

#include <vulkan/vulkan.h>

struct VulkanTable {
    PFN_vkGetFenceFdKHR GetFenceFdKHR;
    PFN_vkImportSemaphoreFdKHR ImportSemaphoreFdKHR;
    PFN_vkGetSemaphoreFdKHR GetSemaphoreFdKHR;
};