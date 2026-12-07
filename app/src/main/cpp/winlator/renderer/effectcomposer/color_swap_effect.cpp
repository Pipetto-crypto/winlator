#include "color_swap_effect.hpp"

#include "effect_composer.hpp"
#include "color_swap_spv.h"


VkResult ColorSwapEffect::create() {
    VkShaderModule module;
    VkResult result;
    
    VkDevice device = effectComposer->device;
    
    VkShaderModuleCreateInfo shaderInfo = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .codeSize = color_swap_spv_len,
        .pCode = (const uint32_t *)color_swap_spv
    };
    
    result = vkCreateShaderModule(device, &shaderInfo, nullptr, &module);
    if (result != VK_SUCCESS) {
        printf("Failed to create shader module, result %d", result);
        return result;
    }
    
    VkPipelineShaderStageCreateInfo shaderStageInfos[] = {
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .stage = VK_SHADER_STAGE_COMPUTE_BIT,
            .module = module,
            .pName = "main",
            .pSpecializationInfo = nullptr
        }
    }; 
    
    VkPushConstantRange pushConstants = {
        .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
        .offset = 0,
        .size = sizeof(struct Constants)
    };

    VkPipelineLayoutCreateInfo layoutCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .setLayoutCount = 1,
        .pSetLayouts = &effectComposer->descriptorSetLayout,
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &pushConstants
    };

    result = vkCreatePipelineLayout(device, &layoutCreateInfo, nullptr, &pipelineLayout);
    if (result != VK_SUCCESS) {
        printf("Failed to create pipeline layout, result %d", result);
        return result;
    }
    
    VkComputePipelineCreateInfo pipelineCreateInfos[] = {
        {
            .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .stage = shaderStageInfos[0],
            .layout = pipelineLayout,
            .basePipelineHandle = VK_NULL_HANDLE,
            .basePipelineIndex = -1
        }
    };
    
    VkPipeline pipelines[1];

    result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, pipelineCreateInfos, nullptr, pipelines);
    if (result != VK_SUCCESS) {
        printf("Failed to create compute pipelines, result %d", result);
        return result;
    }

    pipeline = pipelines[0];

    vkDestroyShaderModule(device, module, nullptr);
    return VK_SUCCESS;
}

void ColorSwapEffect::apply(VkCommandBuffer commandBuffer, VulkanTexture *srcTexture, VulkanTexture *dstTexture, VkDescriptorSet descriptorSet) {
    VkImageSubresourceRange subresourceRange = {
        .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = 1
    };
    
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    
    if (srcTexture->pipelineStage != VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT ||
        !(srcTexture->accessFlags & (VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT)) ||
        srcTexture->imageLayout != VK_IMAGE_LAYOUT_GENERAL) {
            
        VkImageMemoryBarrier initialImageBarrier{};
        initialImageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        initialImageBarrier.pNext = nullptr;
        initialImageBarrier.srcAccessMask = srcTexture->accessFlags;
        initialImageBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        initialImageBarrier.oldLayout =  srcTexture->imageLayout;
        initialImageBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        initialImageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initialImageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initialImageBarrier.image = srcTexture->image;
        initialImageBarrier.subresourceRange = subresourceRange;
        
        vkCmdPipelineBarrier(commandBuffer, srcTexture->pipelineStage, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &initialImageBarrier);
            
        srcTexture->imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        srcTexture->pipelineStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        srcTexture->accessFlags = static_cast<VkAccessFlagBits>(VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT);
    }
    
    if (dstTexture->pipelineStage != VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT ||
        !(dstTexture->accessFlags & (VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT)) ||
        dstTexture->imageLayout != VK_IMAGE_LAYOUT_GENERAL) {
            
        VkImageMemoryBarrier initialImageBarrier{};
        initialImageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        initialImageBarrier.pNext = nullptr;
        initialImageBarrier.srcAccessMask = dstTexture->accessFlags;
        initialImageBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        initialImageBarrier.oldLayout = dstTexture->imageLayout;
        initialImageBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        initialImageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initialImageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initialImageBarrier.image = dstTexture->image;
        initialImageBarrier.subresourceRange = subresourceRange;
        
        vkCmdPipelineBarrier(commandBuffer, dstTexture->pipelineStage, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &initialImageBarrier);
            
        dstTexture->imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        dstTexture->pipelineStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        dstTexture->accessFlags = static_cast<VkAccessFlagBits>(VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT);
    }
    
    Constants constants{};
    constants.srcWidth = srcTexture->width;
    constants.srcHeight = srcTexture->height;
    constants.dstWidth = dstTexture->width;
    constants.dstHeight = dstTexture->height;
    
    vkCmdPushConstants(commandBuffer, pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(constants), &constants);
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
    vkCmdDispatch(commandBuffer, (srcTexture->width + 15) / 16, (srcTexture->height + 15) / 16, 1);
}

ColorSwapEffect::~ColorSwapEffect() {
    if (!effectComposer->device) 
        return;
                
    if (pipeline)
        vkDestroyPipeline(effectComposer->device, pipeline, nullptr);
    
    if (pipelineLayout) 
        vkDestroyPipelineLayout(effectComposer->device, pipelineLayout, nullptr);
}    