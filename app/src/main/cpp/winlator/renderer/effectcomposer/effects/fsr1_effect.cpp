#include "fsr1_effect.hpp"

#include "effect_composer.hpp"
#include "fsr1_rcas_spv.h"

#define LOG_TAG "EffectComposer"
#define printf(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)

VkResult FSR1Effect::create() {
    VkShaderModule module;
    VkResult result;
    
    VkDevice device = effectComposer->device;
    
    VkShaderModuleCreateInfo shaderInfo = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .codeSize = fsr1_rcas_spv_len,
        .pCode = (const uint32_t *)fsr1_rcas_spv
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
        .setLayoutCount = static_cast<uint32_t>(effectComposer->descriptorLayouts.size()),
        .pSetLayouts = effectComposer->descriptorLayouts.data(),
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

void FSR1Effect::apply(VkCommandBuffer commandBuffer, VulkanTexture *srcTexture, VulkanTexture *dstTexture, VkDescriptorSet descriptorSet) {
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    
    Constants constants{};
    constants.srcWidth = srcTexture->width;
    constants.srcHeight = srcTexture->height;
    constants.dstWidth = dstTexture->width;
    constants.dstHeight = dstTexture->height;
    
    float sharpnessStop = static_cast<float>(5.0f - sharpness);
    constants.sharpness = sharpnessStop;
    
    vkCmdPushConstants(commandBuffer, pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(constants), &constants);
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
    vkCmdDispatch(commandBuffer, (dstTexture->width + 15) / 16, (dstTexture->height + 15) / 16, 1);
}

FSR1Effect::~FSR1Effect() {
    if (!effectComposer->device) 
        return;
                
    if (pipeline)
        vkDestroyPipeline(effectComposer->device, pipeline, nullptr);
    
    if (pipelineLayout) 
        vkDestroyPipelineLayout(effectComposer->device, pipelineLayout, nullptr);
}    