#include "displayx.hpp"

#include "xserver.hpp"

#define LOG_TAG "DisplayX"
#define printf(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)

int64_t DisplayX::getCurrentTimeNanos() {
    struct timespec ts{};
    
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

void DisplayX::onFrameCallback64(int64_t frameTimeNanos, void* data) {
    auto *self = reinterpret_cast<DisplayX *>(data);
    if (!self)
        return;
        
    if (self->stopped)
        return;
        
    if (self->cursorUpdate && self->xserver->cursorManager->control && !self->paused) {
        self->xserver->cursorLock.notify();
    }
    
    {
        auto lock = self->xserver->windowLock.lock();
        if (!self->presentQueue->empty() && self->presentRR) {
            self->requestUpdate = true;
            self->xserver->windowLock.notify();
        }
    }
    
    if (self->isPerformanceHintAPIAvailable() && self->perfMode && !self->performanceHintSession) {
        self->performanceHintManager = self->xserver->funcTable->pfnAPerformanceHintGetManager();
        float targetFloat = self->xserver->refreshRate * 100.0f;
        int64_t targetWorkDuration = static_cast<int64_t>(1000000000.0f / targetFloat);
    
        int tid = gettid();
        std::vector<int32_t> tids{tid};
        self->performanceHintSession = self->xserver->funcTable->pfnAPerformanceHintCreateSession(self->performanceHintManager,
            tids.data(), tids.size(), targetWorkDuration);
    }     
    else if (self->isPerformanceHintAPIAvailable() && self->perfMode && self->performanceHintSession && ((self->requestUpdate && self->presentRR) || (!self->presentQueue->empty() && !self->presentRR))) {
        if (self->previousReportedWorkTime == 0) {
            auto currentTime = self->getCurrentTimeNanos();
            self->previousReportedWorkTime = currentTime;
        }     
        else {
            auto currentTime = self->getCurrentTimeNanos();
            auto elapsed = currentTime - self->previousReportedWorkTime;
            self->xserver->funcTable->pfnAPerformanceHintReportActualWorkDuration(self->performanceHintSession, elapsed);
            self->previousReportedWorkTime = currentTime;
        }
    }
    
    self->xserver->funcTable->pfnAChoreographerPostFrameCallback64(self->choreographer, DisplayX::onFrameCallback64, self);
}

void DisplayX::onVsyncCallback(const AChoreographerFrameCallbackData* callbackData, void* data) {
    auto *self = reinterpret_cast<DisplayX *>(data);
    if (!self)
        return;
        
    if (self->stopped)
        return;    
   
    if (self->cursorUpdate && self->xserver->cursorManager->control && !self->paused) {
        self->xserver->cursorLock.notify();
    }
    
    size_t index = self->xserver->funcTable->pfnAChoreographerGetPreferredTimelineIndex(callbackData);
    AVsyncId id = self->xserver->funcTable->pfnAChoreographerGetFrameTimelineVsyncId(callbackData, index);
    
    {
        auto lock = self->xserver->windowLock.lock();
        
        self->presentQueue->setVsyncId(id);
        
        if (!self->presentQueue->empty() && self->presentRR) {
            self->requestUpdate = true;
            self->xserver->windowLock.notify();
        }
    }
    
    if (self->isPerformanceHintAPIAvailable() && self->perfMode && !self->performanceHintSession) {
        self->performanceHintManager = self->xserver->funcTable->pfnAPerformanceHintGetManager();
        float targetFloat = self->xserver->refreshRate * 100.0f;
        int64_t targetWorkDuration = static_cast<int64_t>(1000000000.0f / targetFloat);
    
        int tid = gettid();
        std::vector<int32_t> tids{tid};
        self->performanceHintSession = self->xserver->funcTable->pfnAPerformanceHintCreateSession(self->performanceHintManager,
            tids.data(), tids.size(), targetWorkDuration);
    }     
    else if (self->isPerformanceHintAPIAvailable() && self->perfMode && self->performanceHintSession && ((self->requestUpdate && self->presentRR) || (!self->presentQueue->empty() && !self->presentRR))) {
        if (self->previousReportedWorkTime == 0) {
            auto currentTime = self->getCurrentTimeNanos();
            self->previousReportedWorkTime = currentTime;
        }     
        else {
            auto currentTime = self->getCurrentTimeNanos();
            auto elapsed = currentTime - self->previousReportedWorkTime;
            self->xserver->funcTable->pfnAPerformanceHintReportActualWorkDuration(self->performanceHintSession, elapsed);
            self->previousReportedWorkTime = currentTime;
        }
    }
    
    self->xserver->funcTable->pfnAChoreographerPostVsyncCallback(self->choreographer, DisplayX::onVsyncCallback, self);
}

static int readAncillaryMessage(int socket, void *data, size_t len, int *fd) {
    char *buf = static_cast<char *>(data);
    struct iovec iov{};
    iov.iov_base = buf;
    iov.iov_len = len;
            
    std::vector<char> control_buf(CMSG_SPACE(sizeof(int)));
    struct msghdr msg{};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = control_buf.data();
    msg.msg_controllen = control_buf.size();
            
    ssize_t size = recvmsg(socket, &msg, 0);
    if (size < 0)
        return -1;
        
    struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg);    
    
    if (static_cast<size_t>(size) < len || (msg.msg_flags & (MSG_CTRUNC | MSG_TRUNC))) {
        if (cmsg != nullptr) {
            *fd = *reinterpret_cast<int*>(CMSG_DATA(cmsg));
            close(*fd);
        }
    
        return -1;    
    }
            
    if (cmsg == nullptr) {
        *fd = -1;
    }     
    else {
        *fd = *reinterpret_cast<int*>(CMSG_DATA(cmsg));
    }
            
    return 0;
}

static ADataSpace colorSpaceToADataSpace(uint32_t& colorSpace) {
    switch (colorSpace) {
        case VK_COLOR_SPACE_SRGB_NONLINEAR_KHR:
            return ADATASPACE_SRGB;
        case VK_COLOR_SPACE_HDR10_ST2084_EXT:
            return ADATASPACE_BT2020_PQ;
        case VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT:
            return ADATASPACE_SCRGB_LINEAR;
        default:
            return ADATASPACE_SRGB;
    }
}

void DisplayX::networkThreadLoop() {
    std::array<struct epoll_event, 1024> events;
    int n;
    
    JNIEnv *env = xserver->getEnv();
    ASurfaceTransaction *presentTransaction = xserver->funcTable->pfnASurfaceTransactionCreate();
       
    while ((n = epoll_wait(epollFd, events.data(), events.size(), -1))) {
        if (stopped) {
            printf("Stopping networkThread");
            swapchainManager->destroy();
            delete swapchainManager;
            xserver->detachEnv();
            return;
        }
        
        for (int i = 0; i < n; i++) {
            if (events[i].data.fd == serverFd) {
                if (events[i].events & EPOLLIN) {
                    printf("Received new client connection");
                    int client_fd = accept(serverFd, nullptr, nullptr);
                    struct epoll_event event{};
                    event.data.fd = client_fd;
                    event.events = EPOLLIN;
                    epoll_ctl(epollFd, EPOLL_CTL_ADD, client_fd, &event);
                }
            } 
            else {
                if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                    printf("Client has disconnected");
                    epoll_ctl(epollFd, EPOLL_CTL_DEL, events[i].data.fd, nullptr);
                    close(events[i].data.fd);
                    continue;
                }
                
                if (events[i].events & EPOLLIN) {
                    uint32_t requestCode;
                    char buf[64];
                    
                    struct iovec iov{};
                    iov.iov_base = buf;
                    iov.iov_len = 64;
            
                    std::vector<char> control_buf(CMSG_SPACE(sizeof(int)));
                    
                    struct msghdr msg{};
                    msg.msg_iov = &iov;
                    msg.msg_iovlen = 1;
                    msg.msg_control = control_buf.data();
                    msg.msg_controllen = control_buf.size();
            
                    ssize_t size = recvmsg(events[i].data.fd, &msg, 0);
                    
                    struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg); 
                    
                    if (size < 0) {
                        if (errno == EAGAIN || errno == EINTR)
                            continue;

                        epoll_ctl(epollFd, EPOLL_CTL_DEL, events[i].data.fd, nullptr);
                        close(events[i].data.fd);
                        continue;
                    }
                    
                    if (size == 0 || static_cast<size_t>(size) < 4 || (msg.msg_flags & (MSG_CTRUNC | MSG_TRUNC))) {
                        if (cmsg != nullptr) {
                            int fd = *reinterpret_cast<int*>(CMSG_DATA(cmsg));
                            close(fd);
                        }
                        
                        epoll_ctl(epollFd, EPOLL_CTL_DEL, events[i].data.fd, nullptr);
                        close(events[i].data.fd);
                        continue;
                    }
        
                    memcpy(&requestCode, buf, 4);
                    
                    switch (requestCode) {
                        case DisplayXCodes::CREATE_SWAPCHAIN:
                        {
                            uint8_t id;
                            uint32_t imageCount;
                            uint32_t windowId;
                            uint32_t presentMode;
                            uint32_t format;
                            uint32_t colorSpace;
                            
                            if (static_cast<size_t>(size) < 25)
                                continue;
                            
                            memcpy(&id, buf + 4, 1);
                            memcpy(&imageCount, buf + 5, 4);
                            memcpy(&windowId, buf + 9, 4);
                            memcpy(&presentMode, buf + 13, 4);
                            memcpy(&format, buf + 17, 4);
                            memcpy(&colorSpace, buf + 21, 4);
                            
                            auto window = xserver->windowManager->getWindow(windowId);
                            if (!window) 
                                continue;
                                
                            swapchainManager->createSwapchain(id, window, imageCount, presentMode, format, colorSpace, events[i].data.fd);   
                            
                            {
                                auto lock = xserver->windowLock.lock();
                                
                                ASurfaceTransaction *temp = xserver->funcTable->pfnASurfaceTransactionCreate();
                                if (!temp)
                                    continue;
                                    
                                if (presentMode == VK_PRESENT_MODE_FIFO_KHR) {  
                                    xserver->funcTable->pfnASurfaceTransactionSetEnableBackPressure(temp, window->control.get(), true);
                                    presentRR = false;
                                }
                                else {
                                    xserver->funcTable->pfnASurfaceTransactionSetEnableBackPressure(temp, window->control.get(), false);
                                    presentRR.store(defaultRR.load());
                                }
                            
                                xserver->funcTable->pfnASurfaceTransactionApply(temp);
                                xserver->funcTable->pfnASurfaceTransactionDelete(temp);
                                
                                window->parent->surface = window;
                            }
                            
                            printf("Created client swapchain: id %d, images %d, presentMode %d, format %d, colorSpace %d", id, imageCount, presentMode, format, colorSpace);
                            break;
                        }
                        case DisplayXCodes::PRESENT:
                        {
                            uint8_t id;
                            uint32_t index;
                            uint64_t presentId;
                            int sync_fence = -1;
                            
                            if (cmsg != nullptr)
                                sync_fence = *reinterpret_cast<int*>(CMSG_DATA(cmsg));
                            
                            if (static_cast<size_t>(size) < 17) {
                                if (sync_fence > -1)
                                    close(sync_fence);
                                
                                continue;
                            }    
                                
                            memcpy(&id, buf + 4, 1);
                            memcpy(&index, buf + 5, 4);
                            memcpy(&presentId, buf + 9, 8);
                            
                            auto swapchain = swapchainManager->getSwapchain(id);
                            if (!swapchain)
                                continue;

                            auto drawable = swapchain->images.at(index).get();
                            if (!drawable)
                                continue;
                            
                            //printf("Presenting image %d, swapchain %d, presentId %d, fence %d", index, id, presentId, sync_fence);         
                            
                            swapchain->window->externalContent = drawable;
                            swapchain->fd = events[i].data.fd;
                            
                            auto lock = xserver->windowLock.lock();     
                             
                            if (xserver->isShowFPS) 
                                env->CallVoidMethod(xserver->xserverDisplayActivityObj, xserver->jniTable->updateFrameRating, swapchain->window->id);
                                
                            presentQueue->addRequest(drawable, swapchain, index, presentId, sync_fence, swapchain->presentMode == VK_PRESENT_MODE_MAILBOX_KHR ? true : false);
                            if (!presentRR)
                                xserver->windowLock.notify();
                            
                            break;
                        }    
                        case DisplayXCodes::DESTROY_SWAPCHAIN_NOTIFY: {
                            uint8_t id;
                            
                            if (static_cast<size_t>(size) < 5)
                                continue;
                                
                            memcpy(&id, buf + 4, 1);
                            
                            printf("Queueing client swapchain destruction: id %d", id);
                                
                            queueWindowEvent([id, this] { swapchainManager->destroySwapchain(id); });
                            break;
                        }
                        case DisplayXCodes::HDR_METADATA: {
                            uint8_t id;
                            AHdrMetadata_smpte2086 smpteMetadata{};
                            AHdrMetadata_cta861_3 ctaMetadata{};
                            
                            if (static_cast<size_t>(size) < 53)
                                continue;
                                
                            memcpy(&id, buf + 4, 1);
                            
                            size_t offset = 5;

                            #define UNSERIALIZE_METADATA(param) \
                                memcpy(param, buf + offset, sizeof(float)); \
                                offset += sizeof(float);
                            
                            UNSERIALIZE_METADATA(&smpteMetadata.displayPrimaryRed.x);
                            UNSERIALIZE_METADATA(&smpteMetadata.displayPrimaryRed.y);
                            UNSERIALIZE_METADATA(&smpteMetadata.displayPrimaryGreen.x);
                            UNSERIALIZE_METADATA(&smpteMetadata.displayPrimaryGreen.y);
                            UNSERIALIZE_METADATA(&smpteMetadata.displayPrimaryBlue.x);
                            UNSERIALIZE_METADATA(&smpteMetadata.displayPrimaryBlue.y);
                            UNSERIALIZE_METADATA(&smpteMetadata.whitePoint.x);
                            UNSERIALIZE_METADATA(&smpteMetadata.whitePoint.y);
                            UNSERIALIZE_METADATA(&smpteMetadata.maxLuminance);
                            UNSERIALIZE_METADATA(&smpteMetadata.minLuminance);
                            UNSERIALIZE_METADATA(&ctaMetadata.maxContentLightLevel);
                            UNSERIALIZE_METADATA(&ctaMetadata.maxFrameAverageLightLevel);
                            
                            auto swapchain = swapchainManager->getSwapchain(id);
                            if (!swapchain)
                                continue;
                            
                            printf("Setting HDR metadata for swapchain: id %d", id);
                                     
                            auto lock = xserver->windowLock.lock();
                            
                            ASurfaceTransaction *temp = xserver->funcTable->pfnASurfaceTransactionCreate();
                            if (!temp)
                                continue;
                                
                            xserver->funcTable->pfnASurfaceTransactionSetHdrMetadataSmpte2086(temp, swapchain->window->control.get(), &smpteMetadata);
                            xserver->funcTable->pfnASurfaceTransactionSetHdrMetadataCta8613(temp, swapchain->window->control.get(), &ctaMetadata);
                            xserver->funcTable->pfnASurfaceTransactionApply(temp);
                            xserver->funcTable->pfnASurfaceTransactionDelete(temp);
                            
                            break;
                        }
                        default:
                            break;            
                    }
                }
            }
        }
    }
}

void DisplayX::windowThreadLoop() {
    bool restoreState = false;
    
    while (true) {
        std::function<void()> func = nullptr;
        std::deque<std::unique_ptr<PresentRequest>> requests;
        
        auto lock = xserver->windowLock.lock();
        xserver->windowLock.wait(lock, [&]{ 
            return stopped || state != State::NONE || !windowQueue.empty() || ((requestUpdate && presentRR) || (!presentQueue->empty() && !presentRR));
        });
        
        if (stopped) {
            printf("Stopping windowThread");
            
            for (const auto& entry : xserver->windowManager->getWindowTree()) {
                auto window = entry.second.get();
                if (!window->control)
                    continue;
                    
                window->control.reset();
            }
            
            if (xserver->cursorManager->control)
                destroyRootCursorControl();
            
            auto& rootWindow = xserver->windowManager->getRootWindowRef();
            if (rootWindow && rootWindow->control)
                destroyRootWindowControl();
                
            xserver->detachEnv();    
            return;
        }
        
        auto currState = state;
        state = State::NONE;
        
        if (currState == State::PAUSE) {
            printf("Received state PAUSE");
            paused = true;
            xserver->windowLock.notify();
        }
            
        if (currState == State::RESUME) {
            printf("Received state RESUME");
            paused = false;
            restoreState = true;
            xserver->windowLock.notify();
        }
        
        if (currState == State::CREATE_SURFACE) {
            printf("Received state CREATE_SURFACE");
            createRootWindowControl();
            hasSurface = true;
            xserver->windowLock.notify();
        }
            
        if (currState == State::CHANGE_SURFACE) {
            printf("Received state CHANGE_SURFACE");
            resizeRootWindow();
            surfaceChanged = true;
            xserver->windowLock.notify();
        }
            
        if (hasSurface && restoreState) {
            printf("Restoring state after resume");
            restoreControlState();
            restoreState = false;
        }
            
        if (currState == State::DESTROY_SURFACE) {
            printf("Received state DESTROY_SURFACE");
            hasSurface = false;
            surfaceChanged = false;
            destroyRootWindowControl();
            xserver->windowLock.notify();
        }
        
        if (!windowQueue.empty() && hasSurface && surfaceChanged && !paused) {
            func = windowQueue.front();
            windowQueue.pop();
        }
        
        if (hasSurface && surfaceChanged && !paused) {
            if (!presentRR) {
                requests = presentQueue->getLast();
            }
            else {
                requests = presentQueue->buildWindowTree();
                requestUpdate = false;
            }
            
            if (presentQueue->hasVsyncId())
                xserver->funcTable->pfnASurfaceTransactionSetFrameTimeline(windowTransaction, presentQueue->getVsyncId());
        }
        
        lock.unlock();
        
        if (func) {
            func();
            continue;
        }
        
        auto completeContext = std::make_unique<OnCompleteContext>();
        bool hasRequests = requests.size();
        
        while (!requests.empty()) {
            auto presentRequest = std::move(requests.front());
            requests.pop_front();
                
            auto window = presentRequest->window;
            if (!window || !window->control) 
                continue;
        
            auto drawable = presentRequest->drawable;
            if (!drawable) 
                continue;
        
            if (!window->enabled) {
                xserver->funcTable->pfnASurfaceTransactionSetBuffer(windowTransaction, window->control.get(), nullptr, presentRequest->sync_fence);
            }
            else {
                if (presentRequest->swapchain)
                    xserver->funcTable->pfnASurfaceTransactionSetBufferDataSpace(windowTransaction, window->control.get(), colorSpaceToADataSpace(presentRequest->swapchain->colorSpace));
                
                auto effect = xserver->effectComposer->apply(drawable, presentRequest->sync_fence);
                if (effect.first) {
                    xserver->funcTable->pfnASurfaceTransactionSetBuffer(windowTransaction, window->control.get(), effect.first->buffer, effect.second);
                }
                else {
                    xserver->funcTable->pfnASurfaceTransactionSetBuffer(windowTransaction, window->control.get(), drawable->ahb, presentRequest->sync_fence);
                }
                
                xserver->funcTable->pfnASurfaceTransactionSetBufferTransparency(windowTransaction, window->control.get(), ASURFACE_TRANSACTION_TRANSPARENCY_OPAQUE);
                
                if (drawable->isDisplayX) {
                    if (!presentRequest->swapchain)
                        continue;
                    
                    auto swapchain = presentRequest->swapchain;
                    if (presentRequest->presentId == UINT64_MAX && swapchain->presentMode != VK_PRESENT_MODE_FIFO_KHR)
                        continue;
                        
                    auto it = completeContext->requests.find(swapchain->id);
                    if (it != completeContext->requests.end()) {
                        auto& param = *it->second;
                        
                        if (presentRequest->presentId > param.presentId) {
                            param.presentId = presentRequest->presentId;
                        }
                        param.indexes.push_back(presentRequest->index);
                    }
                    else {
                        auto param = std::make_unique<OnCompleteParams>();
                        param->presentId = presentRequest->presentId;
                        param->indexes.push_back(presentRequest->index);
                        param->clientFd = swapchain->fd;
                        
                        completeContext->requests[swapchain->id] = std::move(param);
                    }
                }    
            }
        }
        
        if (!completeContext->isEmpty()) {
            completeContext->contextQueue = contextQueue;
            contextQueue->insert(completeContext.get());
            xserver->funcTable->pfnASurfaceTransactionSetOnComplete(windowTransaction, completeContext.release(), DisplayX::onCompleteCallback);
        }
       
        if (hasRequests)
            xserver->funcTable->pfnASurfaceTransactionApply(windowTransaction);    
    }
}

void DisplayX::onCompleteCallback(void *context, ASurfaceTransactionStats *stats) {
    std::unique_ptr<OnCompleteContext> completeContext(static_cast<OnCompleteContext *>(context));
    
    for (auto it = completeContext->requests.begin(); it != completeContext->requests.end(); it++) {
        char buf[1024];
        
        uint32_t requestCode = DisplayXCodes::PRESENT_COMPLETE;
        memcpy(buf, &requestCode, 4);
            
        uint32_t start = 4;    
          
        memcpy(buf + start, &it->first, 1);
        start = start + 1;
        
        memcpy(buf + start, &it->second->presentId, 8);
        start = start + 8;
        
        auto count = static_cast<uint32_t>(it->second->indexes.size());
        memcpy(buf + start, &count, 4);
        start = start + 4;
        
        memcpy(buf + start, it->second->indexes.data(), count * sizeof(uint32_t));
        start = start + count * sizeof(uint32_t);
        
        send(it->second->clientFd, buf, start, MSG_NOSIGNAL);
    }
    
    completeContext->contextQueue->remove(completeContext.get());
}

void DisplayX::cursorThreadLoop() {
    JNIEnv *env = xserver->getEnv();
    
    while(true) {
        std::function<void()> func = nullptr;
        bool updateCursor = false;
        
        auto lock = xserver->cursorLock.lock();
        
        xserver->cursorLock.wait(lock, [&]{ 
            return stopped || ((cursorUpdate || !cursorQueue.empty()) && hasSurface && surfaceChanged && xserver->cursorManager->control && !paused);
        });
        
        if (stopped) {
            printf("Stopping cursorThread");
            xserver->detachEnv();
            return;
        }
        
        if (!cursorQueue.empty()) {
            func = cursorQueue.front();
            cursorQueue.pop();
        }
        
        if (cursorUpdate) {
            updateCursor = true;
            cursorUpdate = false;
        }
        
        lock.unlock();
        
        if (func) {
            func();
            continue;
        }
        
        if (updateCursor) {
            auto rootCursor = xserver->cursorManager->getRootCursor();
            auto& rootWindow = xserver->windowManager->getRootWindowRef();
            
            jobject pointWindowObj = env->CallObjectMethod(xserver->inputDeviceManagerObj, xserver->jniTable->getPointWindow);
            jint id = env->GetIntField(pointWindowObj, xserver->jniTable->windowID);
            
            auto pointWindow = xserver->windowManager->getWindowPtr(id);
            auto cursor = (pointWindow != nullptr) ? pointWindow->cursor.get() : nullptr;
            
            int x = std::clamp(xserver->cursorManager->getPointerX(), 0, rootWindow->width - 1);
            int y = std::clamp(xserver->cursorManager->getPointerY(), 0, rootWindow->height - 1);
    
            if (cursorVisible || (cursor && cursor->visible)) {
                if (xserver->funcTable->pfnASurfaceTransactionSetPosition) {
                    xserver->funcTable->pfnASurfaceTransactionSetPosition(cursorTransaction, xserver->cursorManager->control.get(), x, y);
                }
                else {
                    auto& cursorImage = (cursor != nullptr) ? cursor->image : rootCursor->image;
                    ARect src{};
                    ARect dst = {
                        .left = x,
                        .top = y,
                        .right = x + cursorImage->width,
                        .bottom = y + cursorImage->height
                    };
                    xserver->funcTable->pfnASurfaceTransactionSetGeometry(cursorTransaction, xserver->cursorManager->control.get(), src, dst, 0);
                }
            }
            else {
                xserver->funcTable->pfnASurfaceTransactionSetVisibility(cursorTransaction, xserver->cursorManager->control.get(), ASURFACE_TRANSACTION_VISIBILITY_HIDE);
            }
            
            xserver->funcTable->pfnASurfaceTransactionApply(cursorTransaction);
        }
    }
}

DisplayX::DisplayX(XServer *xserver) {
    this->xserver = xserver;
    
    int res;
    
    serverFd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (serverFd < 0) {
        printf("Failed to create native rendering socket");
        return;
    }    
                
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path + 1, "displayx", strlen("displayx"));
    addr.sun_path[0] = '\0';
    socklen_t len = offsetof(struct sockaddr_un, sun_path) + 1 + strlen("displayx");
    res = bind(serverFd, (struct sockaddr *)&addr, len);
    if (res < 0) {
        printf("Failed to bind native rendering socket");
        close(serverFd);
        return;
    }    
               
    res = listen(serverFd, 1);
    if (res < 0) {
        printf("Failed to listent to native rendering socket");
        close(serverFd);
        return;
    }    
                
    epollFd = epoll_create1(0);
    stopFd = eventfd(0, EFD_NONBLOCK);
    
    struct epoll_event event{};
    
    event.data.fd = serverFd;
    event.events = EPOLLIN;
    epoll_ctl(epollFd, EPOLL_CTL_ADD, serverFd, &event);
     
    event.data.fd = stopFd;
    event.events = EPOLLIN;
    epoll_ctl(epollFd, EPOLL_CTL_ADD, stopFd, &event);
    
    windowTransaction = xserver->funcTable->pfnASurfaceTransactionCreate();
    cursorTransaction = xserver->funcTable->pfnASurfaceTransactionCreate();
    
    swapchainManager = new SwapchainManager(xserver, epollFd);
    presentQueue = new PresentQueue();
    contextQueue = new ContextQueue();
        
    windowThread = std::thread(&DisplayX::windowThreadLoop, this);
    networkThread = std::thread(&DisplayX::networkThreadLoop, this);
    cursorThread = std::thread(&DisplayX::cursorThreadLoop, this);
   
    this->choreographer = xserver->funcTable->pfnAChoreographerGetInstance();
    
    if (xserver->funcTable->pfnAChoreographerPostVsyncCallback)
        xserver->funcTable->pfnAChoreographerPostVsyncCallback(this->choreographer, DisplayX::onVsyncCallback, this);
    else     
        xserver->funcTable->pfnAChoreographerPostFrameCallback64(this->choreographer, DisplayX::onFrameCallback64, this);
}

void DisplayX::stop() {
    stopped = true;
    
    if (isPerformanceHintAPIAvailable() && performanceHintSession) {
        xserver->funcTable->pfnAPerformanceHintCloseSession(performanceHintSession);
        performanceHintSession = nullptr;
    }
    
    uint64_t val = 1;
    write(stopFd, &val, sizeof(val));
    
    networkThread.join();
    
    xserver->windowLock.notify();
    windowThread.join();
    
    xserver->cursorLock.notify();
    cursorThread.join();
    
    close(stopFd);   
    close(epollFd);
    close(serverFd);
    
    delete presentQueue;
    
    xserver->funcTable->pfnASurfaceTransactionDelete(windowTransaction);
    xserver->funcTable->pfnASurfaceTransactionDelete(cursorTransaction);
}

void DisplayX::pause() {
    auto lock = xserver->windowLock.lock();
    state = State::PAUSE;
    xserver->windowLock.notify();
    xserver->windowLock.wait(lock, [&]{ return state == State::NONE; });
}

void DisplayX::resume() {
    auto lock = xserver->windowLock.lock();
    state = State::RESUME;
    xserver->windowLock.notify();
    xserver->windowLock.wait(lock, [&]{ return state == State::NONE; });
}

void DisplayX::createSurface(ANativeWindow *window) {
    auto lock = xserver->windowLock.lock();
    
    this->native_window = window;
    state = State::CREATE_SURFACE;
    
    xserver->windowLock.notify();
    xserver->windowLock.wait(lock, [&]{ return state == State::NONE; });
}

void DisplayX::changeSurface(int width, int height) {
    auto lock = xserver->windowLock.lock();
    
    this->surfaceWidth = width;
    this->surfaceHeight = height;
    state = State::CHANGE_SURFACE;
    
    xserver->windowLock.notify();
    xserver->windowLock.wait(lock, [&]{ return state == State::NONE; });
}

void DisplayX::destroySurface() {
    auto lock = xserver->windowLock.lock();
    
    this->native_window = nullptr;
    state = State::DESTROY_SURFACE;
    
    xserver->windowLock.notify();
    xserver->windowLock.wait(lock, [&]{ return state == State::NONE; });
}

void DisplayX::queueWindowEvent(std::function<void()> func) {
    auto lock = xserver->windowLock.lock();
    windowQueue.push(func);
    xserver->windowLock.notify();
}

void DisplayX::requestWindowUpdate(Window *window) {
    auto lock = xserver->windowLock.lock();
    
    if (!window || window->isHidden()) 
        return;
    
    auto drawable = window->hasExternalContents() ? window->externalContent : window->drawable.get();
    if (!drawable)
        return;
        
    presentQueue->addRequest(window, drawable);
    if (!presentRR)
        xserver->windowLock.notify();
}

void DisplayX::queueCursorEvent(std::function<void()> func) {
    auto lock = xserver->cursorLock.lock();
    cursorQueue.push(func);
    xserver->cursorLock.notify();
}

void DisplayX::requestCursorUpdate() {
    if (!cursorVisible) 
        return;
        
    this->cursorUpdate = true;
}

void DisplayX::createWindowControl(std::shared_ptr<Window>& window) {
    ASurfaceTransaction *temp = xserver->funcTable->pfnASurfaceTransactionCreate();
    if (!temp)
        return;
        
    window->control = std::shared_ptr<ASurfaceControl>(xserver->funcTable->pfnASurfaceControlCreate(window->parent->control.get(), "displayx"), xserver->funcTable->pfnASurfaceControlRelease);
    if (!window->control)
        return;
    
    xserver->funcTable->pfnASurfaceTransactionSetZOrder(temp, window->control.get(), window->z_order);
    xserver->funcTable->pfnASurfaceTransactionSetVisibility(temp, window->control.get(), ASURFACE_TRANSACTION_VISIBILITY_HIDE);

    if (xserver->funcTable->pfnASurfaceTransactionSetPosition) {
        xserver->funcTable->pfnASurfaceTransactionSetPosition(temp, window->control.get(), window->x, window->y);
    }
    else {
        ARect src{};
        ARect dst = {
            .left = window->x,
            .top = window->y,
            .right = window->x + window->width,
            .bottom = window->y + window->height
        };
        xserver->funcTable->pfnASurfaceTransactionSetGeometry(temp, window->control.get(), src, dst, 0);
    }

    xserver->funcTable->pfnASurfaceTransactionApply(temp);
    xserver->funcTable->pfnASurfaceTransactionDelete(temp);
}

void DisplayX::destroyWindowHierarchy(std::vector<std::shared_ptr<Window>> hierarchy) {
    for (const auto& window : hierarchy) {
        if (!window || !window->control)
            return;
        
        auto lock = xserver->windowLock.lock();         
        presentQueue->removeRequest(window.get());    
        window->control.reset();
    }
}

void DisplayX::mapWindow(Window *window) {
    if (!window || !window->control) 
        return;
    
    xserver->funcTable->pfnASurfaceTransactionSetVisibility(windowTransaction, window->control.get(), ASURFACE_TRANSACTION_VISIBILITY_SHOW);
    xserver->funcTable->pfnASurfaceTransactionApply(windowTransaction);
}

void DisplayX::unmapWindow(Window *window) {
    if (!window || !window->control) 
        return;
    
    xserver->funcTable->pfnASurfaceTransactionSetBuffer(windowTransaction, window->control.get(), nullptr, -1);
    xserver->funcTable->pfnASurfaceTransactionSetVisibility(windowTransaction, window->control.get(), ASURFACE_TRANSACTION_VISIBILITY_HIDE);
    xserver->funcTable->pfnASurfaceTransactionApply(windowTransaction);
}

void DisplayX::changeGeometry(Window *window, bool resized) {
    if (!window || !window->control)
        return;
    
    if (resized)
        xserver->funcTable->pfnASurfaceTransactionSetBuffer(windowTransaction, window->control.get(), nullptr, -1);
    
    if (xserver->funcTable->pfnASurfaceTransactionSetPosition) {
        xserver->funcTable->pfnASurfaceTransactionSetPosition(windowTransaction, window->control.get(), window->x, window->y);
    }
    else {
        ARect src{};
        ARect dst = {
            .left = window->x,
            .top = window->y,
            .right = window->x + window->width,
            .bottom = window->y + window->height
        };
        xserver->funcTable->pfnASurfaceTransactionSetGeometry(windowTransaction, window->control.get(), src, dst, 0);
    }
    
    xserver->funcTable->pfnASurfaceTransactionApply(windowTransaction);
}

void DisplayX::changeZOrder(Window *window) {
    if (!window || !window->control)
        return;
        
    xserver->funcTable->pfnASurfaceTransactionSetZOrder(windowTransaction, window->control.get(), window->z_order);
    xserver->funcTable->pfnASurfaceTransactionApply(windowTransaction);
}

void DisplayX::updateCursor(Cursor *cursor) {
    if (!cursor || !xserver->cursorManager->control)
        return;
        
    xserver->funcTable->pfnASurfaceTransactionSetBuffer(cursorTransaction, xserver->cursorManager->control.get(), cursor && (cursor->visible && cursorVisible) ? cursor->image->ahb : nullptr, -1);
    xserver->funcTable->pfnASurfaceTransactionApply(cursorTransaction);
}

void DisplayX::createRootCursorControl() {
    auto rootCursor = xserver->cursorManager->getRootCursor();
    auto rootWindow = xserver->windowManager->getRootWindow();
    
    if (!rootCursor || !rootWindow || !rootWindow->control) 
        return;
    
    xserver->cursorManager->control = std::shared_ptr<ASurfaceControl>(xserver->funcTable->pfnASurfaceControlCreate(rootWindow->control.get(), "displayx"), xserver->funcTable->pfnASurfaceControlRelease);
}

void DisplayX::showCursor() {
    auto lock = xserver->cursorLock.lock();
    
    auto rootCursor = xserver->cursorManager->getRootCursor();
    if (!rootCursor || !xserver->cursorManager->control)
        return;
    
    ASurfaceTransaction *temp = xserver->funcTable->pfnASurfaceTransactionCreate();
    if (!temp)  
        return;
    
    xserver->funcTable->pfnASurfaceTransactionSetBuffer(temp, xserver->cursorManager->control.get(), rootCursor->image->ahb, -1);
    xserver->funcTable->pfnASurfaceTransactionSetVisibility(temp, xserver->cursorManager->control.get(), cursorVisible ? ASURFACE_TRANSACTION_VISIBILITY_SHOW : ASURFACE_TRANSACTION_VISIBILITY_HIDE);
    xserver->funcTable->pfnASurfaceTransactionSetZOrder(temp, xserver->cursorManager->control.get(), INT32_MAX);
    xserver->funcTable->pfnASurfaceTransactionApply(temp);
    xserver->funcTable->pfnASurfaceTransactionDelete(temp);
}

void DisplayX::reparentWindow(Window *window, Window *parent) {
    if (!window || !window->control)
        return;
        
    if (!parent || !parent->control)
        return;
        
    xserver->funcTable->pfnASurfaceTransactionReparent(windowTransaction, window->control.get(), parent->control.get());
    
    if (xserver->funcTable->pfnASurfaceTransactionSetPosition) {
        xserver->funcTable->pfnASurfaceTransactionSetPosition(windowTransaction, window->control.get(), window->x, window->y);
    }
    else {
        ARect src{};
        ARect dst = {
            .left = window->x,
            .top = window->y,
            .right = window->x + window->width,
            .bottom = window->y + window->height
        };
        xserver->funcTable->pfnASurfaceTransactionSetGeometry(windowTransaction, window->control.get(), src, dst, 0);
    }
    
    xserver->funcTable->pfnASurfaceTransactionApply(windowTransaction);
}

bool DisplayX::isPerformanceHintAPIAvailable() {
    return xserver->funcTable->pfnAPerformanceHintGetManager &&
           xserver->funcTable->pfnAPerformanceHintCreateSession &&
           xserver->funcTable->pfnAPerformanceHintUpdateTargetWorkDuration &&
           xserver->funcTable->pfnAPerformanceHintReportActualWorkDuration &&
           xserver->funcTable->pfnAPerformanceHintCloseSession;
}

void DisplayX::createRootWindowControl() {
    auto rootWindow = xserver->windowManager->getRootWindow();
    if (!rootWindow) 
        return;
    
    rootWindow->control = std::shared_ptr<ASurfaceControl>(xserver->funcTable->pfnASurfaceControlCreateFromWindow(this->native_window, "displayx"), xserver->funcTable->pfnASurfaceControlRelease);
    
    if (!xserver->cursorManager->control)
        createRootCursorControl();
}

void DisplayX::destroyRootWindowControl() {
    auto rootWindow = xserver->windowManager->getRootWindow();
    if (!rootWindow || !rootWindow->control)
        return;

    rootWindow->control.reset();
    this->native_window = nullptr;
}

void DisplayX::destroyRootCursorControl() {
    if (!xserver->cursorManager->control)
        return;
    
    xserver->cursorManager->control.reset();
}

void DisplayX::resizeRootWindow() {
    auto rootWindow = xserver->windowManager->getRootWindow();
    if (!rootWindow || !rootWindow->control)
        return;
    
    viewTransformation.update(surfaceWidth, surfaceHeight, rootWindow->width, rootWindow->height);
    
    ARect src{};
    ARect dst{};
    
    if (fullscreen) {
        src.left = viewTransformation.viewOffsetX;
        src.top = viewTransformation.viewOffsetY;
        src.right = viewTransformation.viewOffsetX + viewTransformation.viewWidth;
        src.bottom = viewTransformation.viewOffsetY + viewTransformation.viewHeight;
        
        dst.left = 0;
        dst.top = 0;
        dst.right = surfaceWidth;
        dst.bottom = surfaceHeight;
    }
    else {
        src.left = 0;
        src.top = 0;
        src.right = surfaceWidth;
        src.bottom = surfaceHeight;
        
        dst.left = viewTransformation.viewOffsetX;
        dst.top = viewTransformation.viewOffsetY;
        dst.right = viewTransformation.viewOffsetX + viewTransformation.viewWidth;
        dst.bottom = viewTransformation.viewOffsetY + viewTransformation.viewHeight;
    }
    
    xserver->funcTable->pfnASurfaceTransactionSetGeometry(windowTransaction, rootWindow->control.get(), src, dst, 0);
    xserver->funcTable->pfnASurfaceTransactionSetBuffer(windowTransaction, rootWindow->control.get(), rootWindow->drawable->ahb, -1);
    xserver->funcTable->pfnASurfaceTransactionSetZOrder(windowTransaction, rootWindow->control.get(), rootWindow->z_order);
    xserver->funcTable->pfnASurfaceTransactionApply(windowTransaction);
}

void DisplayX::restoreControlState() {
    const auto& windowTree = xserver->windowManager->getWindowTree();
    auto rootWindow = xserver->windowManager->getRootWindow();
    
    if (!rootWindow)
        return;
    
    for (const auto& entry : windowTree) {
        auto window = entry.second;
        if (window == rootWindow)
            continue;
            
        if (!window->control || !window->parent->control)
            continue;
        
        xserver->funcTable->pfnASurfaceTransactionReparent(windowTransaction, window->control.get(), window->parent->control.get());
    }
    
    if (xserver->cursorManager->control && rootWindow->control) {
        xserver->funcTable->pfnASurfaceTransactionReparent(windowTransaction, xserver->cursorManager->control.get(), rootWindow->control.get());
        cursorUpdate = true;
    }
    
    xserver->funcTable->pfnASurfaceTransactionApply(windowTransaction);
    
    for (const auto& entry : swapchainManager->getSwapchainTree()) {
        char buf[32];
        
        uint32_t requestCode = DisplayXCodes::RESET_STATE;
        memcpy(buf, &requestCode, 4);
        
        memcpy(buf + 4, &entry.first, 1);
        send(entry.second->fd, buf, 5, 0);
    }
}

void DisplayX::toggleFullscreen() {
    auto lock = xserver->windowLock.lock();
    
    auto rootWindow = xserver->windowManager->getRootWindow();
    if (!rootWindow || !rootWindow->control)
        return;
        
    ASurfaceTransaction *temp = xserver->funcTable->pfnASurfaceTransactionCreate();
    if (!temp)
        return;
        
    fullscreen = !fullscreen;
    
    ARect src{};
    ARect dst{};
    
    if (fullscreen) {
        src.left = viewTransformation.viewOffsetX;
        src.top = viewTransformation.viewOffsetY;
        src.right = viewTransformation.viewOffsetX + viewTransformation.viewWidth;
        src.bottom = viewTransformation.viewOffsetY + viewTransformation.viewHeight;
        
        dst.left = 0;
        dst.top = 0;
        dst.right = surfaceWidth;
        dst.bottom = surfaceHeight;
    }
    else {
        src.left = 0;
        src.top = 0;
        src.right = surfaceWidth;
        src.bottom = surfaceHeight;
        
        dst.left = viewTransformation.viewOffsetX;
        dst.top = viewTransformation.viewOffsetY;
        dst.right = viewTransformation.viewOffsetX + viewTransformation.viewWidth;
        dst.bottom = viewTransformation.viewOffsetY + viewTransformation.viewHeight;
    }
    
    xserver->funcTable->pfnASurfaceTransactionSetGeometry(temp, rootWindow->control.get(), src, dst, 0);
    xserver->funcTable->pfnASurfaceTransactionApply(temp);
    xserver->funcTable->pfnASurfaceTransactionDelete(temp);
}

void DisplayX::setPerformanceMode(bool perfMode) {
    this->perfMode = perfMode;
}

void DisplayX::setPresentRR(bool presentRR) {
    this->defaultRR = presentRR;
    this->presentRR.store(this->defaultRR.load());
}

PresentQueue *DisplayX::getPresentQueue() {
    return this->presentQueue;
}

ContextQueue *DisplayX::getContextQueue() {
    return this->contextQueue;
}

void DisplayX::refreshScreen() {
    auto lock = xserver->windowLock.lock();
    
    const auto& windowTree = xserver->windowManager->getWindowTree();
    auto& rootWindow = xserver->windowManager->getRootWindowRef();
    
    auto *temp = xserver->funcTable->pfnASurfaceTransactionCreate();
    if (!temp)
        return;
    
    for (const auto& entry : windowTree) {
        auto window = entry.second;
        if (window == rootWindow)
            continue;
            
        if (!window->control)
            continue;
        
        auto drawable = window->externalContent ? window->externalContent : window->drawable.get();
        if (!drawable)
            continue;
            
        auto effect = xserver->effectComposer->apply(drawable, -1);
        if (effect.first)
            xserver->funcTable->pfnASurfaceTransactionSetBuffer(temp, window->control.get(), effect.first->buffer, effect.second);
        else
            xserver->funcTable->pfnASurfaceTransactionSetBuffer(temp, window->control.get(), drawable->ahb, -1);    
    }
    
    xserver->funcTable->pfnASurfaceTransactionApply(temp);
    xserver->funcTable->pfnASurfaceTransactionDelete(temp);
}