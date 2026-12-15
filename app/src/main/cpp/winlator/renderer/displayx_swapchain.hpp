#pragma once

#include <unordered_map>
#include <vector>
#include <mutex>
#include <memory>

#include <android/hardware_buffer.h>

#include <sys/epoll.h>

#include "window.hpp"
#include "drawable.hpp"

class XServer;

struct DisplayXSwapchain {
    uint8_t id;
    std::shared_ptr<Window> window;
    uint32_t imageCount;
    uint32_t presentMode;
    uint32_t format;
    uint32_t colorSpace;
    uint32_t width;
    uint32_t height;
    int fd;
    std::vector<std::unique_ptr<Drawable>> images;
};

class SwapchainManager {
    private:
        std::unordered_map<uint8_t, std::unique_ptr<DisplayXSwapchain>> swapchains;
        XServer *xserver;
        int epollFd;
        
    public:
        void createSwapchain(uint8_t, std::shared_ptr<Window>, uint32_t, uint32_t, uint32_t, uint32_t, int);
        void destroySwapchain(uint8_t);
        void destroy();
        
        DisplayXSwapchain* getSwapchain(uint8_t);
        std::unique_ptr<DisplayXSwapchain> extractSwapchain(uint8_t);
        
        SwapchainManager(XServer *, int);
        std::unordered_map<uint8_t, std::unique_ptr<DisplayXSwapchain>>& getSwapchainTree();
};