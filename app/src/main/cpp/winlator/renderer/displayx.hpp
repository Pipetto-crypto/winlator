#pragma once

#include <string>
#include <algorithm>
#include <thread>
#include <mutex>
#include <functional>
#include <queue>
#include <cmath>
#include <unordered_set>
#include <condition_variable>

#include <android/choreographer.h>
#include <android/performance_hint.h>
#include <android/hdr_metadata.h>
#include <android/data_space.h>
#include <android/api-level.h>
#include <android/log.h>
#include <android/hardware_buffer.h>
#include <android/surface_control.h>
#include <android/native_window_jni.h>
#include <android/native_window.h>

#include <sys/socket.h>
#include <unistd.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/un.h>
#include <string.h>
#include <sys/eventfd.h>

#include "window.hpp"
#include "cursor.hpp"
#include "drawable.hpp"
#include "effect_composer.hpp"
#include "view_transformation.hpp"

#define VK_COLOR_SPACE_SRGB_NONLINEAR_KHR 0
#define VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT 1000104002
#define VK_COLOR_SPACE_HDR10_ST2084_EXT 1000104008

#define VK_PRESENT_MODE_MAILBOX_KHR 1
#define VK_PRESENT_MODE_FIFO_KHR 2

namespace DisplayXCodes {
    static constexpr int CREATE_SWAPCHAIN = 1;
    static constexpr int DESTROY_SWAPCHAIN = 2;
    static constexpr int PRESENT = 3;
    static constexpr int PRESENT_COMPLETE = 4;
    static constexpr int RESET_STATE = 5;
    static constexpr int HDR_METADATA = 6;
}

class XServer;

class DisplayX {
    private:
        enum class State {
            NONE,
            PAUSE,
            RESUME,
            CREATE_SURFACE,
            DESTROY_SURFACE,
            CHANGE_SURFACE
        };
        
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
        
        struct PresentRequest {
            Drawable *drawable;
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
                
                AVsyncId vsyncId = -1;

            public:
                void push(std::unique_ptr<PresentRequest> request, bool singleElement) {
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
                
                void removeWindow(Window *window) {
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

                std::deque<std::unique_ptr<PresentRequest>> getLast() {
                    if (mUpdatedWindows.empty())
                        return {};
                        
                    Window *lastUpdatedWindow = mUpdatedWindows.back();
                    mUpdatedWindows.pop_back();
                        
                    auto it = mUpdatableWindows.find(lastUpdatedWindow);
                    if (it == mUpdatableWindows.end() || it->second.empty())
                        return {};
                    
                    return std::exchange(it->second, {});
                }
                
                std::deque<std::unique_ptr<PresentRequest>> buildWindowTree() {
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
        };
        
        struct OnCompleteParams {
            uint64_t presentId;
            std::vector<uint32_t> indexes;
            int clientFd;
        };
        
        struct OnCompleteContext {
            std::unordered_map<uint8_t, std::unique_ptr<OnCompleteParams>> requests;
            uint32_t clientFd;
            
            bool isEmpty() {
                return requests.empty();
            }
        };
        
        XServer *xserver;
        int surfaceWidth;
        int surfaceHeight;
        AChoreographer *choreographer;
        ViewTransformation viewTransformation;
        ANativeWindow *native_window;
        APerformanceHintManager *performanceHintManager = nullptr;
        APerformanceHintSession *performanceHintSession = nullptr;
        ASurfaceTransaction *windowTransaction;
        ASurfaceTransaction *cursorTransaction;
        
        std::queue<std::function<void()>> windowQueue;
        PresentQueue presentRequests;
        std::thread windowThread;
        
        int stopFd;
        int serverFd;
        int epollFd;
        std::unordered_map<uint8_t, std::unique_ptr<DisplayXSwapchain>> clientSwapchains;
        std::thread networkThread;
        
        std::queue<std::function<void()>> cursorQueue;
        std::thread cursorThread;
        
        State state = State::NONE;
        std::atomic_bool paused{false};
        std::atomic_bool stopped{false};
        std::atomic_bool hasSurface{false};
        std::atomic_bool cursorUpdate{false};
        std::atomic_bool surfaceChanged{false};
        std::atomic_bool perfMode{true};
        std::atomic_bool presentRR{false};
        std::atomic_bool defaultRR{false};
        
        bool requestUpdate = false;
        
        bool fullscreen = false;
        int64_t previousReportedWorkTime = 0;
        
        void windowThreadLoop();
        void networkThreadLoop();
        void cursorThreadLoop();
        
        static void onFrameCallback64(int64_t, void *);
        static void onVsyncCallback(const AChoreographerFrameCallbackData *, void *);
        static void onCompleteCallback(void *, ASurfaceTransactionStats *);
        int64_t getCurrentTimeNanos();
        bool isPerformanceHintAPIAvailable();
        
        void createRootWindowControl();
        void createRootCursorControl();
        void resizeRootWindow();
        void destroyRootWindowControl();
        void destroyRootCursorControl();
        void restoreControlState();
        
    public:
        bool cursorVisible = false;
        
        void createSurface(ANativeWindow *);
        void changeSurface(int, int);
        void destroySurface();
        void stop();
        void pause();
        void resume();
        
        void queueWindowEvent(std::function<void()>);
        void queueCursorEvent(std::function<void()>);
        void requestCursorUpdate();
        
        void createWindowControl(std::shared_ptr<Window>&);
        void destroyWindowHierarchy(std::vector<std::shared_ptr<Window>>);
        
        void mapWindow(Window *);
        void unmapWindow(Window *);
        void changeGeometry(Window *, bool resized);
        void changeZOrder(Window *);
        void reparentWindow(Window *, Window *);
        void requestWindowUpdate(Window *);
        
        void updateCursor(Cursor *cursor);
        void showCursor();
        
        void toggleFullscreen();
        void setPerformanceMode(bool perfMode);
        void setPresentRR(bool presentRR);
        
        DisplayX(XServer *xserver);
};