#include <jni.h>

#include <android/native_window_jni.h>
#include <android/log.h>

#include "xserver.hpp"
#include "window.hpp"
#include "cursor.hpp"
#include "displayx.hpp"
#include "egl.hpp"
#include "drawable.hpp"

#define LOG_TAG "Renderer"
#define printf(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)

XServer *xserver;

extern "C" jint JNI_OnLoad(JavaVM* vm, void*) {
    JNIEnv* env = nullptr;
    jint result = vm->GetEnv((void**)&env, JNI_VERSION_1_6);
    
    xserver = new XServer(vm, env);
    
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeInit(JNIEnv *env, jobject thiz, jobject context, jobject xServer) {
    xserver->init(env, context, xServer);
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeCreateWindow(JNIEnv *env, jobject thiz, jobject windowObj, jint parentId) {
    xserver->windowManager->createWindow(env, windowObj, parentId);
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeMapWindow(JNIEnv *env, jobject thiz, jint id) {
    auto window = xserver->windowManager->getWindow(id);
    if (!window) 
        return;
        
    xserver->windowManager->mapWindow(window.get());
    
    if (xserver->isDisplayX()) {
        xserver->displayX->queueWindowEvent([window] { xserver->displayX->mapWindow(window.get()); });
    }    
    else { 
        xserver->renderer->queueEvent([]{ xserver->renderer->updateScene(); });
        xserver->renderer->requestRenderer();
    }    
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeUnmapWindow(JNIEnv *env, jobject thiz, jint id) {
    auto window = xserver->windowManager->getWindow(id);
    if (!window) 
        return;
        
    xserver->windowManager->unmapWindow(window.get());
    
    if (xserver->isDisplayX()) {
        xserver->displayX->queueWindowEvent([window]{ xserver->displayX->unmapWindow(window.get()); });
    } else {   
        xserver->renderer->queueEvent([]{ xserver->renderer->updateScene(); });
        xserver->renderer->requestRenderer();
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeDestroyWindow(JNIEnv *env, jobject thiz, jint id) {
    auto window = xserver->windowManager->getWindow(id);
    if (!window) 
        return;
    
    xserver->windowManager->destroyWindow(window);
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeCreateCursor(JNIEnv *env, jobject thiz, jobject cursorObj) {
    xserver->cursorManager->createCursor(env, cursorObj);
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeFreeCursor(JNIEnv *env, jobject thiz, jint id) {
    auto cursor = xserver->cursorManager->getCursor(id);
    if (!cursor)
        return;
    
    xserver->cursorManager->removeCursor(env, cursor);
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeBindCursor(JNIEnv *env, jobject thiz, jint windowId, jint cursorId, jboolean visible) {
    auto window = xserver->windowManager->getWindow(windowId);
    if (!window) 
        return;
        
    auto cursor = xserver->cursorManager->getCursor(cursorId);
    if (!cursor) 
        return;
    
    xserver->cursorManager->bindCursor(cursor, window.get(), visible);
    
    if (!xserver->isDisplayX())    
        xserver->renderer->requestRenderer();
    else
        xserver->displayX->queueCursorEvent([cursor] { xserver->displayX->updateCursor(cursor.get()); });
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativePointerMove(jint posX, jint posY) {
    xserver->cursorManager->setPointer(posX, posY);
    
    if (!xserver->isDisplayX())
        xserver->renderer->requestRenderer();
    else 
        xserver->displayX->requestCursorUpdate();
}    


extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeChangeWindowZOrder(JNIEnv *env, jobject thiz, jint stackMode, jint id, jint siblingId) {
    auto window = xserver->windowManager->getWindow(id);
    if (!window) 
        return;
    
    auto sibling = xserver->windowManager->getWindow(siblingId);
    xserver->windowManager->changeZOrder(stackMode, window, sibling.get());
    
    if (!xserver->isDisplayX()) {
        xserver->renderer->queueEvent([]{ xserver->renderer->updateScene(); });
        xserver->renderer->requestRenderer();
    }
    else {
        xserver->displayX->queueWindowEvent([window] { xserver->displayX->changeZOrder(window.get()); });
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeUpdateWindowGeometry(JNIEnv *env, jobject thiz, jint id, jint width, jint height, jint x, jint y, jboolean resized, jobject windowObj) {
    auto window = xserver->windowManager->getWindow(id);
    if (!window)
        return;
    
    xserver->windowManager->changeGeometry(env, window.get(), width, height, x, y, resized, windowObj);
    
    if (xserver->isDisplayX()) {
        xserver->displayX->queueWindowEvent([window, resized] { xserver->displayX->changeGeometry(window.get(), resized); });
    } else {
        if (resized) {
            xserver->renderer->queueEvent([]{ xserver->renderer->updateScene(); });
        } else {
            xserver->renderer->queueEvent([window]{ xserver->renderer->updateWindowPosition(window.get()); });
            xserver->renderer->queueEvent([]{ xserver->renderer->updateScene(); });
        }
        
        xserver->renderer->requestRenderer();
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeUpdateWindowContent(jint id) {
    auto window = xserver->windowManager->getWindowPtr(id);
    if (!window) 
        return;
    
    window->hasContent = true;
    
    if (xserver->isDisplayX())
        xserver->displayX->requestWindowUpdate(window);
    else
        xserver->renderer->requestRenderer();
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeReparentWindow(JNIEnv *env, jobject thiz, jint id, jint parentId, jshort x, jshort y) {
    auto window = xserver->windowManager->getWindow(id);
    auto parent = xserver->windowManager->getWindow(parentId);
    if (!window || !parent) 
        return;
    
    xserver->windowManager->reparentWindow(window, parent, x, y);
    
    if (xserver->isDisplayX()) {
        xserver->displayX->queueWindowEvent([window, parent] {  xserver->displayX->reparentWindow(window.get(), parent.get()); });
    }    
    else {
        xserver->renderer->queueEvent([window]{ xserver->renderer->updateWindowPosition(window.get()); });
        xserver->renderer->queueEvent([]{ xserver->renderer->updateScene(); });
        xserver->renderer->requestRenderer();
    }    
}


extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeToggleFullscreen(JNIEnv *env, jobject thiz) {
    if (xserver->isDisplayX()) {
        xserver->displayX->queueWindowEvent([] { xserver->displayX->toggleFullscreen(); });
    }     
    else {
        xserver->renderer->toggleFullscreen = true;
        xserver->renderer->requestRenderer();
    }    
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeSetCursorVisible(JNIEnv *env, jobject thiz, jboolean visible) {
    if (xserver->isDisplayX()) {
        xserver->displayX->cursorVisible = visible;
        xserver->displayX->queueCursorEvent([] { xserver->displayX->showCursor(); });
    }    
    else {
        xserver->renderer->cursorVisible = visible;
        xserver->renderer->requestRenderer();
    }    
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeSetScreenOffsetYRelativeToCursor(JNIEnv *env, jobject thiz, jboolean cond) {
    if (!xserver->isDisplayX()) {
        xserver->renderer->screenOffsetYRelativeToCursor = cond;
        xserver->renderer->requestRenderer();
    }    
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeSetMagnifierZoom(JNIEnv *env, jobject thiz, float magnifierZoom) {
    if (!xserver->isDisplayX()) {
        xserver->renderer->magnifierZoom = magnifierZoom;
        xserver->renderer->requestRenderer();
    }    
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeSetUnviewableWMClass(JNIEnv *env, jobject thiz, jstring unviewableWMName) {
    const char *chars = env->GetStringUTFChars(unviewableWMName, nullptr);
    std::string str(chars);
    env->ReleaseStringUTFChars(unviewableWMName, chars);
    
    xserver->windowManager->setUnviewableWMClass(str);
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeSetWindowClassName(JNIEnv *env, jobject thiz, jint id, jstring className) {
    auto window = xserver->windowManager->getWindow(id);
    if (!window) 
        return;
    
    const char *chars = env->GetStringUTFChars(className, nullptr);
    std::string str(chars);
    env->ReleaseStringUTFChars(className, chars);
    
    window->className = str;
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeCreateSurface(JNIEnv *env, jobject thiz, jobject surface) {
    ANativeWindow *window = ANativeWindow_fromSurface(env, surface);
    
    if (xserver->isDisplayX())
        xserver->displayX->createSurface(window);
    else      
        xserver->renderer->createSurface(window);
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeDestroySurface(JNIEnv *env, jobject thiz) {
    if (xserver->isDisplayX())
        xserver->displayX->destroySurface();
    else     
        xserver->renderer->destroySurface();
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeChangeSurface(JNIEnv *env, jobject thiz, jint width, jint height) {
    if (xserver->isDisplayX())
        xserver->displayX->changeSurface(width, height);
    else    
        xserver->renderer->changeSurface(width, height);
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativePause(JNIEnv *env, jobject thiz) {
    if (xserver->isDisplayX())
        xserver->displayX->pause();     
    else
        xserver->renderer->pause();
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeResume(JNIEnv *env, jobject thiz) {
    if (xserver->isDisplayX())
        xserver->displayX->resume();       
    else
        xserver->renderer->resume();
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeStop(JNIEnv *env, jobject thiz) {
    xserver->destroy(env);
    delete xserver;
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeAddDirectContent(JNIEnv *env, jobject thiz, jint windowId, jobject drawableObj) {
    auto window = xserver->windowManager->getWindow(windowId);
    if (!window) 
        return;
    
    window->parent->surface = window;
    
    auto drawable = std::make_unique<struct Drawable>();
    drawable->id = env->GetIntField(drawableObj, xserver->jniTable->drawableID);
    drawable->glTexture = nullptr;
    drawable->width = env->GetShortField(drawableObj, xserver->jniTable->drawableWidth);
    drawable->height = env->GetShortField(drawableObj, xserver->jniTable->drawableHeight);
    
    jobject gpuImageObj = env->CallObjectMethod(drawableObj, xserver->jniTable->drawableGetGPUImage);
    drawable->ahb = (AHardwareBuffer *)env->CallLongMethod(gpuImageObj, xserver->jniTable->gpuImageGetAHB);
    drawable->stride = env->CallShortMethod(gpuImageObj, xserver->jniTable->gpuImageGetStride);
    drawable->format = env->GetIntField(gpuImageObj, xserver->jniTable->gpuImageFormat);
    
    drawable->isDirectContent = true;
    drawable->isDisplayX = false;
    
    env->DeleteLocalRef(gpuImageObj);
    
    window->externalContent = nullptr;
    window->directContents[drawable->id] = std::move(drawable);
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeUpdateDirectContent(jint windowId, jint drawableId) {
    auto window = xserver->windowManager->getWindowPtr(windowId);
    if (!window) 
        return;
    
    auto it = window->directContents.find(drawableId);
    if (it == window->directContents.end())
        return;
    
    window->externalContent = it->second.get();
    
    if (xserver->isDisplayX())
        xserver->displayX->requestWindowUpdate(window);
    else
        xserver->renderer->requestRenderer();
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeRemoveDirectContent(JNIEnv *env, jclass obj, jint windowId, jint drawableId) {
    auto window = xserver->windowManager->getWindow(windowId);
    if (!window) 
        return;
    
    auto it = window->directContents.find(drawableId);
    if (it == window->directContents.end())
        return;
    
    if (window->externalContent == it->second.get())    
        window->externalContent = nullptr;
        
    window->directContents.erase(drawableId);
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeSetCompositeRedirected(JNIEnv *env, jclass obj, jint windowId, jboolean redirected) {
    auto window = xserver->windowManager->getWindow(windowId);
    if (!window) 
        return;
    
    window->compositeRedirected = redirected;
    if (!redirected) {
        auto &redirectedWindows = xserver->windowManager->redirectedWindows;
        for (auto it = redirectedWindows.begin(); it != redirectedWindows.end();) {
            if ((*it)->isAncestorOf(window.get()))
                it = redirectedWindows.erase(it);
            else
                it++;
        }
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeCompositeRedirect(jint srcDrawableId, jint dstDrawableId, jshort dstX, jshort dstY) {
    auto srcWindow = xserver->windowManager->getWindowPtr(srcDrawableId);
    if (!srcWindow) 
        return;
    
    auto dstWindow = xserver->windowManager->getWindowPtr(dstDrawableId);
    if (!dstWindow)
        return;
        
    srcWindow->redirectingWindow = dstWindow;   
    xserver->windowManager->redirectedWindows.push_back(srcWindow);
    
    if (!srcWindow->isAncestorOf(dstWindow)) {
        bool positionChanged = false;
        bool zOrderChanged = false;
        
        auto sibling = srcWindow->getWindowSibling(dstWindow);
        if (!sibling) 
            return;
        
        int posX = dstWindow->x + dstX;
        int posY = dstWindow->y + dstY;
        
        if (sibling->x != posX || sibling->y != posY) {
            sibling->x = posX;
            sibling->y = posY;
            positionChanged = true;
        }
        
        if (sibling->z_order <= dstWindow->z_order) {
            xserver->windowManager->changeZOrder(1, sibling->shared_from_this(), dstWindow);
            zOrderChanged = true;
        }    
        
        if (xserver->isDisplayX()) {
            if (positionChanged) 
                xserver->displayX->queueWindowEvent([ptr = sibling->shared_from_this()] { xserver->displayX->changeGeometry(ptr.get(), false); });
                
            if (zOrderChanged) 
                xserver->displayX->queueWindowEvent([ptr = sibling->shared_from_this()] { xserver->displayX->changeZOrder(ptr.get()); });
        }     
        else {
            if (positionChanged || zOrderChanged)  {
                xserver->renderer->queueEvent([ptr = sibling->shared_from_this()]{ xserver->renderer->updateWindowPosition(ptr.get()); });
                xserver->renderer->queueEvent([]{ xserver->renderer->updateScene(); });
            }    
        }
    }
    
    if (srcWindow->hasSiblings() && !srcWindow->isOnTop() && !xserver->isDisplayX()) {
        xserver->windowManager->changeZOrder(1, srcWindow->shared_from_this(), nullptr);
        xserver->renderer->queueEvent([]{ xserver->renderer->updateScene(); });
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeReloadEffects(JNIEnv *env, jclass obj) {
    xserver->effectComposer->reloadEffects(env);
    
    if (xserver->isDisplayX())
        xserver->displayX->refreshScreen();
    else 
        xserver->renderer->requestRenderer();
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeSetWMState(JNIEnv *env, jclass obj, jint id, jobjectArray states) {
    auto window = xserver->windowManager->getWindow(id);
    if (!window)
        return;
    
    window->states.clear();
    
    jsize size = env->GetArrayLength(states);
    window->states.reserve(size);
    
    for (jsize i = 0; i < size; i++) {
        jstring item = static_cast<jstring>(env->GetObjectArrayElement(states, i));
        if (!item)
            continue;
            
        const char* chars = env->GetStringUTFChars(item, nullptr);
        if (chars) {
            window->states.emplace_back(chars);
            env->ReleaseStringUTFChars(item, chars);
        }
        
        env->DeleteLocalRef(item);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_winlator_cmod_widget_XServerView_nativeSetMotifWMHints(JNIEnv *env, jclass obj, jint id, jlongArray hints) {
    auto window = xserver->windowManager->getWindow(id);
    if (!window || !hints)
        return;

    jlong values[5];
    env->GetLongArrayRegion(hints, 0, 5, values);

    window->motifWMHints.flags = static_cast<uint32_t>(values[0]);
    window->motifWMHints.functions = static_cast<uint32_t>(values[1]);
    window->motifWMHints.decorations = static_cast<uint32_t>(values[2]);
    window->motifWMHints.inputMode = static_cast<int32_t>(values[3]);
    window->motifWMHints.status = static_cast<uint32_t>(values[4]);
}
