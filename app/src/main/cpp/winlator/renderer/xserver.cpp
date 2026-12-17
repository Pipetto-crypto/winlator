#include "xserver.hpp"

#include "egl.hpp"
#include "displayx.hpp"
#include "cursor.hpp"
#include "window.hpp"
#include "effect_composer.hpp"

JNIEnv* XServer::getEnv() {
    int tid = gettid();
   
    {
        auto lock = envLock.lock();
                
        auto it = envMap.find(tid);
        if (it != envMap.end())
            return it->second;
    }    
   
    JNIEnv *env = nullptr;
    jint result = vm->GetEnv((void**)&env, JNI_VERSION_1_6);
    if (result == JNI_EDETACHED)
        vm->AttachCurrentThread(&env, nullptr);
            
    {
        auto lock = envLock.lock();
        envMap[tid] = env;
    }
            
    return env;
}

void XServer::detachEnv() {
    auto lock = envLock.lock();
    
    int tid = gettid();
    
    auto it = envMap.find(tid);
    if (it == envMap.end())
        return;
    
    envMap.erase(it);
    lock.unlock();
    
    vm->DetachCurrentThread();
}

XServer::XServer(JavaVM *vm, JNIEnv *env) {
    this->vm = vm;
            
    jniTable = new JNITable(env);
    funcTable = new FuncTable();
}

void XServer::init(JNIEnv *env, jobject context, jobject xServer) {    
    jobject screenConfigObj = env->CallObjectMethod(xServer, jniTable->getScreenConfig);
    jobject windowManagerObj = env->GetObjectField(xServer, jniTable->windowManager);
    jobject inputDeviceManagerObj = env->GetObjectField(xServer, jniTable->inputDeviceManager);
    jobject rootWindowObj = env->GetObjectField(windowManagerObj, jniTable->rootWindow);
    
    this->surfaceFormat = env->CallIntMethod(xServer, jniTable->getSurfaceFormat);
            
    jstring displayDriver = (jstring)env->CallObjectMethod(xServer, jniTable->getDisplayDriver);
    const char *p = env->GetStringUTFChars(displayDriver, nullptr);
    std::string dispDriver(p);
    env->ReleaseStringUTFChars(displayDriver, p);
            
    this->displayDriver = dispDriver;
    this->refreshRate = env->CallFloatMethod(context, jniTable->getRefreshRate);
    this->isShowFPS = env->CallBooleanMethod(context, jniTable->isShowFPS);
    
    this->screenConfigObj = env->NewGlobalRef(screenConfigObj);
    this->windowManagerObj = env->NewGlobalRef(windowManagerObj);
    this->inputDeviceManagerObj = env->NewGlobalRef(inputDeviceManagerObj);
    this->xserverDisplayActivityObj = env->NewGlobalRef(context);
            
    windowManager = new WindowManager(this, env, rootWindowObj);
    cursorManager = new CursorManager(this, env, context);
            
    effectComposer = new EffectComposer(this, env);
            
    if (isDisplayX())
        displayX = new DisplayX(this);
    else    
        renderer = new EGLRenderer(this);
            
    if (isDisplayX()) {
        displayX->setPerformanceMode(env->GetBooleanField(context, jniTable->performanceMode));
        displayX->setPresentRR(env->GetBooleanField(context, jniTable->presentRR));
    }
    else {
        renderer->setTextureFilter(env->GetIntField(context, jniTable->textureFilter));
    }     
            
    env->DeleteLocalRef(rootWindowObj);
    env->DeleteLocalRef(windowManagerObj);
    env->DeleteLocalRef(inputDeviceManagerObj);
 }
 
 void XServer::destroy(JNIEnv *env) {
    if (cursorManager)    
        delete cursorManager;
        
    if (windowManager)    
        delete windowManager;
     
    if (effectComposer)     
        delete effectComposer;
        
    if (isDisplayX()) {
        displayX->stop();
        delete displayX;
    }    
    else {
        renderer->stop();    
        delete renderer;
    }    
        
    if (jniTable) {
        jniTable->destroy(env);
        delete jniTable;
    }
    
    if (funcTable)
        delete funcTable;
        
    if (screenConfigObj)    
        env->DeleteGlobalRef(screenConfigObj);
        
    if (windowManagerObj)     
        env->DeleteGlobalRef(windowManagerObj);
        
    if (inputDeviceManagerObj)    
        env->DeleteGlobalRef(inputDeviceManagerObj);
    
    if (xserverDisplayActivityObj)    
        env->DeleteGlobalRef(xserverDisplayActivityObj);
}