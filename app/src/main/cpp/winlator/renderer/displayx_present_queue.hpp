#pragma once

#include "displayx_swapchain.hpp"

#include "drawable.hpp"
#include "window.hpp"

#include <unistd.h>

#include <unordered_map>
#include <vector>
#include <memory>
#include <deque>

 struct PresentRequest {
    Drawable *drawable;
    VulkanTexture *effect;
    int sync_fence;
    uint64_t presentId;
    uint8_t swapchainId;
    uint32_t presentMode;
    uint32_t colorSpace;
    uint32_t index;
    int clientFd;
    Window *window;
};
        
class PresentQueue {
    private:
        std::unordered_map<Window *, std::deque<std::unique_ptr<PresentRequest>>> mUpdatableWindows;
        std::vector<Window *> mUpdatedWindows;
        void pushInternal(std::unique_ptr<PresentRequest>, bool);
                
        AVsyncId vsyncId = -1;

    public:
        void addRequest(Drawable *, VulkanTexture *, DisplayXSwapchain *, uint32_t, uint64_t, int, bool);
        void addRequest(Window *, VulkanTexture *, Drawable *);
        void removeRequest(Window *);
        std::deque<std::unique_ptr<PresentRequest>> getLast();
        std::deque<std::unique_ptr<PresentRequest>> buildWindowTree();

        bool empty() const {
            return mUpdatedWindows.empty();
        }
                
        bool hasVsyncId() {
            return vsyncId != -1;
        }
                
        AVsyncId getVsyncId() {
            return vsyncId;
        }
                
        void setVsyncId(AVsyncId id) {
            vsyncId = id;
        }
        
        PresentQueue() = default;
        ~PresentQueue();
};