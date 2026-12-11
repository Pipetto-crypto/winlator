#include "xserver.hpp"

#include "displayx.hpp"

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
    
    swapchains[id] = std::move(swapchain);
}

void SwapchainManager::destroySwapchain(uint8_t id) {
    auto swapchain = extractSwapchain(id);
    if (!swapchain)
        return;
    
    auto *contextQueue = xserver->displayX->getContextQueue();
    auto *presentQueue = xserver->displayX->getPresentQueue();
    if (!presentQueue || !contextQueue)
        return;
        
    if (!contextQueue->isEmpty())
        contextQueue->waitPending();
        
    if (swapchain->window) {
        auto lock = xserver->windowLock.lock();
        swapchain->window->parent->surface = nullptr;
        swapchain->window->externalContent = nullptr;
        presentQueue->removeRequest(swapchain->window.get());
    }
    
    swapchain->images.clear();
    
    char buf[32];
        
    uint32_t requestCode = DisplayXCodes::DESTROY_SWAPCHAIN_COMPLETE;
    memcpy(buf, &requestCode, 4);
    memcpy(buf + 4, &swapchain->id, 1);
    
    send(swapchain->fd, buf, 5, MSG_NOSIGNAL);
}

void SwapchainManager::destroy() {
    for (const auto& entry : swapchains) {
        epoll_ctl(epollFd, EPOLL_CTL_DEL, entry.second->fd, nullptr);
        close(entry.second->fd);
        destroySwapchain(entry.first);
    }
}

std::unique_ptr<DisplayXSwapchain> SwapchainManager::extractSwapchain(uint8_t id) {
    auto it = swapchains.find(id);
    if (it == swapchains.end())
        return nullptr;
        
    auto swapchain = std::move(it->second);
    swapchains.erase(it);

    return swapchain;
}

DisplayXSwapchain* SwapchainManager::getSwapchain(uint8_t id) {
    auto it = swapchains.find(id);
    if (it == swapchains.end())
        return nullptr;
    
    return it->second.get();
}

std::unordered_map<uint8_t, std::unique_ptr<DisplayXSwapchain>>& SwapchainManager::getSwapchainTree() {
    return swapchains;
}
