#include "xserver.hpp"

#include "displayx_swapchain.hpp"

SwapchainManager::SwapchainManager(XServer *xserver, int epollFd) {
    this->xserver = xserver;
    this->epollFd = epollFd;
}

void SwapchainManager::createSwapchain(uint8_t id, std::shared_ptr<Window> window, uint32_t imageCount, uint32_t presentMode, uint32_t format, uint32_t colorSpace, int fd) {
    auto swapchain = std::make_unique<DisplayXSwapchain>();
    swapchain->id = id;
    swapchain->window = window;
    swapchain->width = window->width;
    swapchain->height = window->height;
    swapchain->imageCount = imageCount;
    swapchain->presentMode = presentMode;
    swapchain->format = format;
    swapchain->colorSpace = colorSpace;
    swapchain->fd = fd;
                            
    swapchain->images.resize(imageCount);
    for (uint32_t j = 0; j < imageCount; j++) {
        auto drawable = std::make_unique<Drawable>();
        drawable->id = window->id;
        drawable->width = window->width;
        drawable->height = window->height;
        drawable->data = nullptr;
        AHardwareBuffer_recvHandleFromUnixSocket(fd, &drawable->ahb);
        AHardwareBuffer_Desc outDesc{};
        AHardwareBuffer_describe(drawable->ahb, &outDesc);
        drawable->stride = outDesc.stride;
        drawable->format = outDesc.format;
        drawable->isDirectContent = false;
        drawable->isDisplayX = true;
                                
        swapchain->images[j] = std::move(drawable);
    }
    
    {
        std::lock_guard<std::mutex> lock(swapchainMutex);
        swapchains[id] = std::move(swapchain);
    }
}

void SwapchainManager::destroySwapchain(uint8_t id) {
    auto swapchain = getSwapchain(id);
    if (!swapchain)
        return;
    
    std::lock_guard<std::mutex> lock(swapchainMutex);
    
    if (swapchain->window) {
        auto lock = xserver->windowLock.lock();
        swapchain->window->parent->surface = nullptr;
        swapchain->window->externalContent = nullptr;
    }
    
    swapchain->images.clear();
    swapchains.erase(id);
}

void SwapchainManager::destroy() {
    for (const auto& entry : swapchains) {
        epoll_ctl(epollFd, EPOLL_CTL_DEL, entry.second->fd, nullptr);
        close(entry.second->fd);
        destroySwapchain(entry.first);
    }
}

DisplayXSwapchain* SwapchainManager::getSwapchain(uint8_t id) {
    std::lock_guard<std::mutex> lock(swapchainMutex);
    
    auto it = swapchains.find(id);
    if (it == swapchains.end())
        return nullptr;
        
    return it->second.get();
}

std::unordered_map<uint8_t, std::unique_ptr<DisplayXSwapchain>>& SwapchainManager::getSwapchainTree() {
    return swapchains;
}
