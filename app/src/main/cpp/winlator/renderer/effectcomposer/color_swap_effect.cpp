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

void ColorSwapEffect::apply(VkCommandBuffer commandBuffer, Drawable *drawable) {
    VkImageSubresourceRange subresourceRange = {
        .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = 1
    };
    
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    
    if (drawable->composerTexture->srcPipelineStage != VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT ||
        !(drawable->composerTexture->srcAccessFlags & (VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT)) ||
        drawable->composerTexture->srcImageLayout != VK_IMAGE_LAYOUT_GENERAL) {
            
        VkImageMemoryBarrier initialImageBarrier{};
        initialImageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        initialImageBarrier.pNext = nullptr;
        initialImageBarrier.srcAccessMask = drawable->composerTexture->srcAccessFlags;
        initialImageBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        initialImageBarrier.oldLayout =  drawable->composerTexture->srcImageLayout;
        initialImageBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        initialImageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initialImageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initialImageBarrier.image = drawable->composerTexture->srcImage;
        initialImageBarrier.subresourceRange = subresourceRange;
        
        vkCmdPipelineBarrier(commandBuffer, drawable->composerTexture->srcPipelineStage, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &initialImageBarrier);
            
        drawable->composerTexture->srcImageLayout = VK_IMAGE_LAYOUT_GENERAL;
        drawable->composerTexture->srcPipelineStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        drawable->composerTexture->srcAccessFlags = static_cast<VkAccessFlagBits>(VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT);
    }
    
    if (drawable->composerTexture->dstPipelineStage != VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT ||
        !(drawable->composerTexture->dstAccessFlags & (VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT)) ||
        drawable->composerTexture->dstImageLayout != VK_IMAGE_LAYOUT_GENERAL) {
            
        VkImageMemoryBarrier initialImageBarrier{};
        initialImageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        initialImageBarrier.pNext = nullptr;
        initialImageBarrier.srcAccessMask = drawable->composerTexture->dstAccessFlags;
        initialImageBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        initialImageBarrier.oldLayout = drawable->composerTexture->dstImageLayout;
        initialImageBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        initialImageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initialImageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initialImageBarrier.image = drawable->composerTexture->dstImage;
        initialImageBarrier.subresourceRange = subresourceRange;
        
        vkCmdPipelineBarrier(commandBuffer, drawable->composerTexture->dstPipelineStage, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &initialImageBarrier);
            
        drawable->composerTexture->dstImageLayout = VK_IMAGE_LAYOUT_GENERAL;
        drawable->composerTexture->dstPipelineStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        drawable->composerTexture->dstAccessFlags = static_cast<VkAccessFlagBits>(VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT);
    }
    
    Constants constants{};
    constants.srcWidth = drawable->width;
    constants.srcHeight = drawable->height;
    constants.dstWidth = drawable->width;
    constants.dstHeight = drawable->height;
    
    vkCmdPushConstants(commandBuffer, pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(constants), &constants);
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &drawable->composerTexture->vkDescriptorSet, 0, nullptr);
    vkCmdDispatch(commandBuffer, (drawable->width + 15) / 16, (drawable->height + 15) / 16, 1);
}

ColorSwapEffect::~ColorSwapEffect() {
    if (!effectComposer->device) 
        return;
                
    if (pipeline)
        vkDestroyPipeline(effectComposer->device, pipeline, nullptr);
    
    if (pipelineLayout) 
        vkDestroyPipelineLayout(effectComposer->device, pipelineLayout, nullptr);
}    