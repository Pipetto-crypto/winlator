#pragma once

#include <condition_variable>
#include <mutex>
#include <unordered_map>

#include "jni_table.hpp"
#include "func_table.hpp"

#define HAL_PIXEL_FORMAT_BGRA_8888 5

struct XLock {
    std::condition_variable cv;
    std::mutex mutex;
           
    std::unique_lock<std::mutex> lock() {
        return std::unique_lock<std::mutex>(mutex);
    }
           
    template<typename Predicate>
    void wait(std::unique_lock<std::mutex>& lock, Predicate pred) {
        cv.wait(lock, pred);
    }
           
    void notify() {
        cv.notify_all();
    }
};

class WindowManager;
class CursorManager;
class EffectComposer;
class EGLRenderer;
class DisplayX;

class XServer {
    private:
        JavaVM *vm;
        
    public:
        jobject screenConfigObj;
        jobject windowManagerObj;
        jobject inputDeviceManagerObj;
        jobject xserverObj;
        jobject xserverDisplayActivityObj;
        
        std::string displayDriver;
        float refreshRate;
        bool isShowFPS;
        int surfaceFormat;
        
        JNITable *jniTable = nullptr;
        FuncTable *funcTable = nullptr;
        EGLRenderer *renderer = nullptr;
        EffectComposer *effectComposer = nullptr;
        DisplayX *displayX = nullptr;
        WindowManager *windowManager = nullptr;
        CursorManager *cursorManager = nullptr;
        
        XLock windowLock;
        XLock cursorLock;
        
        XLock envLock;
        std::unordered_map<int, JNIEnv *> envMap;
        
        JNIEnv *getEnv();
        void detachEnv();
        
        void init(JNIEnv *env, jobject context, jobject xServer);
        void destroy(JNIEnv *env);
        
        XServer(JavaVM *vm, JNIEnv *env);
        
        bool isDisplayX() {
            return this->displayDriver == "displayx";
        }
};
