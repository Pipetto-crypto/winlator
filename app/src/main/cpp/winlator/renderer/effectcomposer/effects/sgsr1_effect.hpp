#pragma once

#include "effect.hpp"

class EffectComposer;

class SGSR1Effect : public Effect {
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
        
        SGSR1Effect(EffectComposer *effectComposer) {
            this->effectComposer = effectComposer;
        }    
        
        void setSharpness(int sharpness) {
            this->sharpness = sharpness;
        }
        
        ~SGSR1Effect() override; 
};




