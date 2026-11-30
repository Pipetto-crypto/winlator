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

#include "displayx_swapchain.hpp"
#include "displayx_present_queue.hpp"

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
        PresentQueue *presentQueue;
        std::thread windowThread;
        
        int stopFd;
        int serverFd;
        int epollFd;
        SwapchainManager *swapchainManager;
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