#include "displayx_present_queue.hpp"
#include "displayx_swapchain.hpp"

PresentQueue::~PresentQueue() {
    for (const auto& entry : mUpdatableWindows) {
        auto& queue = entry.second;
        
        for (const auto& request : queue) {
            if (request->sync_fence >= 0)
                close(request->sync_fence);
        }
    }
    
    mUpdatedWindows.clear();
    mUpdatableWindows.clear();
}

void PresentQueue::pushInternal(std::unique_ptr<PresentRequest> request, bool singleElement) {
    if (!request || !request->window)
        return;
                        
    auto &queue = mUpdatableWindows[request->window];    
    mUpdatedWindows.push_back(request->window);
                    
    if (queue.empty()) {
        queue.push_back(std::move(request));
        return;
    }
                    
    if (singleElement) {
        auto &item = queue.front();
        if (item->sync_fence >= 0) 
            close(item->sync_fence);
                            
        queue.pop_front();
        queue.push_back(std::move(request));
        return;
    }
                    
    queue.push_back(std::move(request));
}

void PresentQueue::addRequest(Drawable *drawable, VulkanTexture *effect, DisplayXSwapchain *swapchain, uint32_t index, uint64_t presentId, int syncFence, bool singleElement) {
    auto presentRequest = std::make_unique<PresentRequest>();
    presentRequest->drawable = drawable;
    presentRequest->effect = effect;
    presentRequest->sync_fence = syncFence;
    presentRequest->presentId = presentId;
    presentRequest->index = index;
    presentRequest->clientFd = swapchain->fd;
    presentRequest->window = swapchain->window.get();
    presentRequest->swapchainId = swapchain->id;
    presentRequest->colorSpace = swapchain->colorSpace;
    presentRequest->presentMode = swapchain->presentMode;
                            
    pushInternal(std::move(presentRequest), singleElement);
}

void PresentQueue::addRequest(Window *window, VulkanTexture *effect, Drawable *drawable) {
    auto presentRequest = std::make_unique<PresentRequest>();
    presentRequest->drawable = drawable;
    presentRequest->effect = effect;
    presentRequest->sync_fence = -1;
    presentRequest->presentId = UINT64_MAX;
    presentRequest->clientFd = -1;
    presentRequest->window = window;
    presentRequest->swapchainId = -1;
    presentRequest->presentMode = -1;
    presentRequest->colorSpace = UINT32_MAX;
    presentRequest->index = -1;
    
    pushInternal(std::move(presentRequest), true);
}

void PresentQueue::removeRequest(Window *window) {
    if (!window)
        return;
                        
    auto it = mUpdatableWindows.find(window);
    if (it == mUpdatableWindows.end())
        return;
                        
    for (auto& request : it->second) {
        if (request->sync_fence >= 0)
            close(request->sync_fence);
    }
                    
    it->second.clear();
                    
    auto itv = std::find(mUpdatedWindows.begin(), mUpdatedWindows.end(), window);
    if (itv != mUpdatedWindows.end()) 
        mUpdatedWindows.erase(itv);
                        
    mUpdatableWindows.erase(it);    
}

std::deque<std::unique_ptr<PresentRequest>> PresentQueue::getLast() {
    if (mUpdatedWindows.empty())
        return {};
                        
    Window *lastUpdatedWindow = mUpdatedWindows.back();
    mUpdatedWindows.pop_back();
                        
    auto it = mUpdatableWindows.find(lastUpdatedWindow);
    if (it == mUpdatableWindows.end() || it->second.empty())
        return {};
                    
    return std::exchange(it->second, {});
}

std::deque<std::unique_ptr<PresentRequest>> PresentQueue::buildWindowTree() {
    std::deque<std::unique_ptr<PresentRequest>> out;
                    
    for (auto *window : mUpdatedWindows) {
        auto it = mUpdatableWindows.find(window);
        
        if (it == mUpdatableWindows.end() || it->second.empty())
            continue;
                            
        auto &queue = it->second;
        if (out.empty()) {
            out.swap(queue);
        }
        else {
            out.insert(out.end(), std::make_move_iterator(queue.begin()), std::make_move_iterator(queue.end()));
            queue.clear();
        }
    }
                    
    mUpdatedWindows.clear();
    return out;
}