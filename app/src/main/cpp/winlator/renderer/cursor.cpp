#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "cursor.hpp"
#include "window.hpp"
#include "egl.hpp"
#include "displayx.hpp"
#include "xserver.hpp"

CursorManager::CursorManager(XServer *xserver, JNIEnv *env, jobject context) {
    this->xserver = xserver;
    this->control = nullptr;
            
    jclass contextClass = env->GetObjectClass(context);
    jmethodID getAssets = env->GetMethodID(contextClass, "getAssets", "()Landroid/content/res/AssetManager;");
    jobject assetManagerObject = env->CallObjectMethod(context, getAssets);
    AAssetManager *assetManager = AAssetManager_fromJava(env, assetManagerObject);
    
    AAsset *cursorAsset = AAssetManager_open(assetManager, "cursor.png", AASSET_MODE_BUFFER);
    off_t len = AAsset_getLength(cursorAsset);
    const unsigned char *data = static_cast<const unsigned char *>(AAsset_getBuffer(cursorAsset));
    
    int w, h, c, ret;
    unsigned char *cursorData = stbi_load_from_memory(data, len, &w, &h, &c, 4);
    
    AAsset_close(cursorAsset);
    
    auto cursorDrawable = std::make_unique<struct Drawable>();
    cursorDrawable->id = -1;
    cursorDrawable->glTexture = nullptr;
    cursorDrawable->isDirectContent = false;
    cursorDrawable->format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
    cursorDrawable->width = w;
    cursorDrawable->height = h;
    cursorDrawable->isDirectContent = false;
    cursorDrawable->isDisplayX = false;
            
    AHardwareBuffer_Desc desc{};
    desc.width = w;
    desc.height = h;
    desc.format = cursorDrawable->format;
    desc.layers = 1;
    desc.usage = AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN |
                 AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN |
                 AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
                 
    ret = AHardwareBuffer_allocate(&desc, &cursorDrawable->ahb);
    if (ret != 0)
        return; 
        
    AHardwareBuffer_Desc outDesc{};
    AHardwareBuffer_describe(cursorDrawable->ahb, &outDesc);
    cursorDrawable->stride = outDesc.stride;
        
    uint8_t *dst, *src;
        
    ret = AHardwareBuffer_lock(cursorDrawable->ahb, AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN, -1, nullptr, reinterpret_cast<void **>(&dst));
    if (ret != 0)    
        return;
        
    src = reinterpret_cast<uint8_t *>(cursorData);
    
    for (int y = 0; y < h; ++y) {
        memcpy(dst + y * cursorDrawable->stride * 4, src + y * cursorDrawable->width * 4, cursorDrawable->width * 4);
    }
    
    AHardwareBuffer_unlock(cursorDrawable->ahb, nullptr);
    
    auto rootCursor = std::make_shared<struct Cursor>();
    rootCursor->id = cursorDrawable->id;
    rootCursor->image = std::move(cursorDrawable);
    rootCursor->hotspotX = 0;
    rootCursor->hotspotY = 0;
    rootCursor->visible = true;
    
    this->pointer = std::make_unique<Pointer>(0, 0);
    
    this->rootCursor = rootCursor;
    this->cursors[rootCursor->id] = rootCursor;
}

CursorManager::~CursorManager() {
    while (!cursors.empty())
        removeCursor(cursors.begin()->second);
    
    AHardwareBuffer_release(rootCursor->image->ahb);
}

void CursorManager::createCursor(JNIEnv *env, jobject cursorObj) {
    auto drawable = std::make_unique<struct Drawable>();
    
    jobject drawableObj = env->GetObjectField(cursorObj, xserver->jniTable->cursorImage);
    jobject gpuImageObj = env->CallObjectMethod(drawableObj, xserver->jniTable->drawableGetGPUImage);
    
    drawable->id = env->GetIntField(drawableObj, xserver->jniTable->drawableID);
    drawable->width = env->GetShortField(drawableObj, xserver->jniTable->drawableWidth);
    drawable->height = env->GetShortField(drawableObj, xserver->jniTable->drawableHeight);
    
    drawable->ahb = (AHardwareBuffer *)env->CallLongMethod(gpuImageObj, xserver->jniTable->gpuImageGetAHB);
    drawable->stride = env->CallShortMethod(gpuImageObj, xserver->jniTable->gpuImageGetStride);
    drawable->format = env->GetIntField(gpuImageObj, xserver->jniTable->gpuImageFormat);
    
    drawable->isDirectContent = false;
    drawable->isDisplayX = false;
    drawable->glTexture = nullptr;
    
    env->DeleteLocalRef(drawableObj);
    env->DeleteLocalRef(gpuImageObj);
    
    auto cursor = std::make_shared<struct Cursor>();
    cursor->id = env->GetIntField(cursorObj, xserver->jniTable->cursorID);
    cursor->image = std::move(drawable);
    cursor->hotspotX = env->GetIntField(cursorObj, xserver->jniTable->cursorHotspotX);
    cursor->hotspotY = env->GetIntField(cursorObj, xserver->jniTable->cursorHotspotY);
    cursor->visible = env->CallBooleanMethod(cursorObj, xserver->jniTable->cursorIsVisible);
    
    auto lock = xserver->cursorLock.lock();
    this->cursors[cursor->id] = cursor;
}

void CursorManager::bindCursor(std::shared_ptr<Cursor> cursor, Window *window, bool visible) {
    cursor->visible = visible;
    
    window->cursor = cursor;
    for (auto &child : window->children)
        child->cursor = cursor;
}

void CursorManager::removeCursor(JNIEnv *env, std::shared_ptr<Cursor> cursor) {
    auto lock = xserver->cursorLock.lock();
    
    jobject pointWindowObj = env->CallObjectMethod(xserver->inputDeviceManagerObj, xserver->jniTable->getPointWindow);
    jint id = env->GetIntField(pointWindowObj, xserver->jniTable->windowID);
    
    auto pointWindow = xserver->windowManager->getWindow(id);
    if (pointWindow && pointWindow->cursor == cursor) {
        pointWindow->cursor = nullptr;    
        for (auto &child : pointWindow->children)
            child->cursor = nullptr;
    }
            
    this->cursors.erase(cursor->id);
    
    lock.unlock();
    
    if (!xserver->isDisplayX()) {
        xserver->renderer->queueEvent([this, cursor] { 
            if (cursor->image->glTexture)
                xserver->renderer->destroyTexture(std::move(cursor->image->glTexture)); 
        });
    }
    else {
        xserver->displayX->queueCursorEvent([this, cursor] {
            xserver->displayX->updateCursor(nullptr);
        });
    }
}

void CursorManager::removeCursor(std::shared_ptr<Cursor> cursor) {
    {
        auto lock = xserver->cursorLock.lock();
        this->cursors.erase(cursor->id);
    }
    
    if (!xserver->isDisplayX()) {
        xserver->renderer->queueEvent([this, cursor] { 
            if (cursor->image->glTexture)
                xserver->renderer->destroyTexture(std::move(cursor->image->glTexture)); 
        });
    }
    else {
        xserver->displayX->queueCursorEvent([this, cursor] {
            xserver->displayX->updateCursor(nullptr);
        });
    }
}

std::shared_ptr<Cursor> CursorManager::getCursor(int id) {
    auto lock = xserver->cursorLock.lock();
    
    auto it = this->cursors.find(id);
    if (it == this->cursors.end())
        return nullptr;
        
    return it->second;
}

Cursor* CursorManager::getRootCursor() {
    return this->rootCursor.get();
}

void CursorManager::setPointer(int x, int y) {
    this->pointer->set(x, y);
}

int CursorManager::getPointerX() {
    return this->pointer->x;
}

int CursorManager::getPointerY() {
    return this->pointer->y;
}

std::unordered_map<int, std::shared_ptr<Cursor>>& CursorManager::getCursorTree() {
    return this->cursors;
}
