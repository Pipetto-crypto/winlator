#pragma once

#include "effect.hpp"

class EffectComposer;

class FSR1Effect : public Effect {
    private:
        struct Constants {
            int srcWidth;
            int srcHeight;
            int dstWidth;
            int dstHeight;
            float sharpness;
        };
        
        EffectComposer *effectComposer;
        int sharpness;
    
    public:
        VkResult create() override;
        void apply(VkCommandBuffer, VulkanTexture *, VulkanTexture *, VkDescriptorSet) override;
        Constants constants;
        
        FSR1Effect(EffectComposer *effectComposer) {
            this->effectComposer = effectComposer;
        }    
        
        void setSharpness(int sharpness) {
            this->sharpness = sharpness;
        }
        
        ~FSR1Effect() override; 
};



