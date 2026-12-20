#include "window.hpp"

#include "cursor.hpp"
#include "egl.hpp"
#include "displayx.hpp"
#include "xserver.hpp"

WindowManager::WindowManager(XServer *xserver, JNIEnv *env, jobject rootWindowObj) {
    this->xserver = xserver;
    
    auto rootWindow = std::make_shared<struct Window>();
    rootWindow->id = env->GetIntField(rootWindowObj, xserver->jniTable->windowID);
    rootWindow->width = env->CallShortMethod(rootWindowObj, xserver->jniTable->windowGetWidth);
    rootWindow->height = env->CallShortMethod(rootWindowObj, xserver->jniTable->windowGetHeight);
    rootWindow->x = env->CallShortMethod(rootWindowObj, xserver->jniTable->windowGetX);
    rootWindow->y = env->CallShortMethod(rootWindowObj, xserver->jniTable->windowGetY);
    rootWindow->z_order = INT32_MIN;
    rootWindow->motifWMHints = {};
    rootWindow->className = "";
    
    jobject drawableObj = env->CallObjectMethod(rootWindowObj, xserver->jniTable->windowGetContent);
    jobject gpuImageObj = env->CallObjectMethod(drawableObj, xserver->jniTable->drawableGetGPUImage);
    
    auto drawable = std::make_unique<struct Drawable>();
    drawable->id = env->GetIntField(drawableObj, xserver->jniTable->drawableID);
    drawable->glTexture = nullptr;
    drawable->width = env->GetShortField(drawableObj, xserver->jniTable->drawableWidth);
    drawable->height = env->GetShortField(drawableObj, xserver->jniTable->drawableHeight);
    drawable->ahb = (AHardwareBuffer *)env->CallLongMethod(gpuImageObj, xserver->jniTable->gpuImageGetAHB);
    drawable->stride = env->CallShortMethod(gpuImageObj, xserver->jniTable->gpuImageGetStride);
    drawable->format = env->GetIntField(gpuImageObj, xserver->jniTable->gpuImageFormat);
    drawable->isDirectContent = false;
    drawable->isDisplayX = false;
    
    rootWindow->drawable = std::move(drawable);
    
    rootWindow->cursor = nullptr;
    rootWindow->parent = nullptr;
    rootWindow->mapped = true;
    rootWindow->control = nullptr;
    rootWindow->enabled = true;
    rootWindow->inputOutput = true;
    rootWindow->externalContent = nullptr;
            
    this->rootWindow = rootWindow;
    this->windows[rootWindow->id] = rootWindow;
    
    env->DeleteLocalRef(drawableObj);
    env->DeleteLocalRef(gpuImageObj);
}

WindowManager::~WindowManager() {
    while (!windows.empty())
        destroyWindow(windows.begin()->second);
    
    this->windows.clear();
}

void WindowManager::createWindow(JNIEnv *env, jobject windowObj, jint parentId) {
    auto window = std::make_shared<struct Window>();
    window->id = env->GetIntField(windowObj, xserver->jniTable->windowID);
    window->width = env->CallShortMethod(windowObj, xserver->jniTable->windowGetWidth);
    window->height = env->CallShortMethod(windowObj, xserver->jniTable->windowGetHeight);
    window->x = env->CallShortMethod(windowObj, xserver->jniTable->windowGetX);
    window->y = env->CallShortMethod(windowObj, xserver->jniTable->windowGetY);
    window->z_order = 100;
    window->motifWMHints = {};
    window->className = "";
    
    bool isInputOutput = env->CallBooleanMethod(windowObj, xserver->jniTable->windowIsInputOutput);
    window->inputOutput = isInputOutput;
    window->drawable = nullptr;
    
    if (isInputOutput) {
        auto drawable = std::make_unique<struct Drawable>();
        jobject drawableObj = env->CallObjectMethod(windowObj, xserver->jniTable->windowGetContent);
        jobject gpuImageObj = env->CallObjectMethod(drawableObj, xserver->jniTable->drawableGetGPUImage);
        
        drawable->id = env->GetIntField(drawableObj, xserver->jniTable->drawableID);
        drawable->glTexture = nullptr;
        drawable->width = env->GetShortField(drawableObj, xserver->jniTable->drawableWidth);
        drawable->height = env->GetShortField(drawableObj, xserver->jniTable->drawableHeight);
        
        drawable->ahb = (AHardwareBuffer *)env->CallLongMethod(gpuImageObj, xserver->jniTable->gpuImageGetAHB);
        drawable->stride = env->CallShortMethod(gpuImageObj, xserver->jniTable->gpuImageGetStride);
        drawable->format = env->GetIntField(gpuImageObj, xserver->jniTable->gpuImageFormat);
        
        drawable->isDirectContent = false;
        drawable->isDisplayX = false;
        window->drawable = std::move(drawable);
        
        
        env->DeleteLocalRef(drawableObj);
        env->DeleteLocalRef(gpuImageObj);
    }
    
    window->cursor = nullptr;
    window->mapped = false;
    window->parent = nullptr;
    window->compositeRedirected = false;
    window->control = nullptr;
    window->externalContent = nullptr;
    window->enabled = true;
    
    if (parentId > -1) {
        auto parent = getWindow(parentId);
        window->parent = parent;
        parent->children.push_back(window);
    }
    
    auto lock = xserver->windowLock.lock();
    
    if (xserver->isDisplayX() && isInputOutput && window->parent && window->parent->control)
        xserver->displayX->createWindowControl(window);
    
    this->windows[window->id] = window;
}

void WindowManager::mapWindow(Window *window) {
    if (!getUnviewableWMClass().empty() && !strcmp(window->className.c_str(), getUnviewableWMClass().c_str()))
        window->enabled = false;
    
    window->mapped = true;
}

void WindowManager::unmapWindow(Window *window) {
    window->mapped = false;
}

void WindowManager::changeGeometry(JNIEnv *env, Window *window, int width, int height, int x, int y, bool resized, jobject windowObj) {
    window->width = width;
    window->height = height;
    window->x = x;
    window->y = y;
    
    if (resized && window->inputOutput) {
        jobject drawableObj = env->CallObjectMethod(windowObj, xserver->jniTable->windowGetContent);
        jobject gpuImageObj = env->CallObjectMethod(drawableObj, xserver->jniTable->drawableGetGPUImage);
        
        window->drawable->width = width;
        window->drawable->height = height;
        window->drawable->ahb = (AHardwareBuffer *)env->CallLongMethod(gpuImageObj, xserver->jniTable->gpuImageGetAHB);
        window->drawable->stride = env->CallShortMethod(gpuImageObj, xserver->jniTable->gpuImageGetStride);
        
        env->DeleteLocalRef(drawableObj);
        env->DeleteLocalRef(gpuImageObj);
        
        if (window->drawable->glTexture != nullptr) 
            window->drawable->glTexture->sizeChanged = true;
            
        if (window->drawable->composerTexture != nullptr)
            window->drawable->composerTexture->sizeChanged = true;
    }
    
}

void WindowManager::changeZOrder(int stackMode, const std::shared_ptr<Window>& window, Window *sibling) {
    auto parent = window->parent;
    if (!parent)
        return;
        
    parent->children.erase(std::remove(parent->children.begin(), parent->children.end(), window), parent->children.end());
    
    if (sibling) {
        auto it = std::find_if(parent->children.begin(), parent->children.end(), [sibling](const std::shared_ptr<Window>& child){ return child.get() == sibling; });
        
        if (it != parent->children.end()) {
            if (stackMode == 1) {
                parent->children.insert(it + 1, window);
                window->z_order = sibling->z_order + 1;
            }
            else {
                parent->children.insert(it, window);
                window->z_order = sibling->z_order - 1;
            }
            return;
        }
    }
    
    if (stackMode == 1) {
        parent->children.push_back(window);
        int max = 0;
        for (auto& child : window->parent->children) {
            if (child->z_order > max)
                max = child->z_order;
        }
        window->z_order = max + 1;
    }    
    else {
        parent->children.insert(parent->children.begin(), window);
        int min = 0;
        for (auto& child : window->parent->children) {
            if (child->z_order < min)
                min = child->z_order;
        }
        window->z_order = min - 1;
    }    
}

void WindowManager::reparentWindow(const std::shared_ptr<Window>& window, const std::shared_ptr<Window>& parent, int x, int y) {
    window->x = x;
    window->y = y;
    
    auto oldParent = window->parent;
    
    if (oldParent != nullptr) {
        oldParent->children.erase(std::remove(oldParent->children.begin(),
            oldParent->children.end(), window), oldParent->children.end());
    }
    
    window->parent = parent;
    parent->children.push_back(window);
}

void WindowManager::destroyWindowHierarchy(const std::shared_ptr<Window>& window, std::vector<std::shared_ptr<Window>>& destroyedWindows) {
    for (auto childCopy = window->children; auto& child : childCopy)
        destroyWindowHierarchy(child, destroyedWindows);
        
    auto parent = window->parent;
    
    if (parent) {
        parent->children.erase(std::remove(parent->children.begin(), 
            parent->children.end(), window), parent->children.end());
            
        if (window->isSurface() && parent->surface == window)
            parent->surface = nullptr;
    }
    
    if (window->redirectingWindow) {
        window->redirectingWindow = nullptr;
        redirectedWindows.erase(std::remove(redirectedWindows.begin(), redirectedWindows.end(), window.get()), redirectedWindows.end());
    }    
    
    this->windows.erase(window->id);
    destroyedWindows.push_back(window);
}

void WindowManager::destroyWindow(std::shared_ptr<Window> window) {
    std::vector<std::shared_ptr<Window>> destroyedWindows;
    
    {
        auto lock = xserver->windowLock.lock();
        destroyWindowHierarchy(window, destroyedWindows);
    }
    
    if (xserver->isDisplayX()) {
        xserver->displayX->queueWindowEvent([this, destroyedWindows] { 
            for (const auto& window : destroyedWindows) {
                if (window->drawable && window->drawable->composerTexture)
                    xserver->effectComposer->destroyComposerTexture(std::move(window->drawable->composerTexture));
            }
                
            xserver->displayX->destroyWindowHierarchy(destroyedWindows);
        });
    }    
    else {
        xserver->renderer->queueEvent([this, destroyedWindows] { 
            for (const auto& window : destroyedWindows) {
                if (window->drawable && window->drawable->composerTexture)
                    xserver->effectComposer->destroyComposerTexture(std::move(window->drawable->composerTexture), xserver->renderer);
                    
                if (window->drawable && window->drawable->glTexture)
                    xserver->renderer->destroyTexture(std::move(window->drawable->glTexture));
            }    
                
            xserver->renderer->updateScene(); 
        });
    }    
}

std::shared_ptr<Window> WindowManager::getWindow(int id) {
    auto lock = xserver->windowLock.lock();
    
    auto it = windows.find(id);
    if (it == windows.end())
        return nullptr;
    
    return it->second;
}

Window* WindowManager::getWindowPtr(int id) {
    auto lock = xserver->windowLock.lock();
    
    auto it = windows.find(id);
    if (it == windows.end())
        return nullptr;
    
    return it->second.get();
}

std::shared_ptr<Window> WindowManager::getRootWindow() {
    return this->rootWindow;
}

std::shared_ptr<Window>& WindowManager::getRootWindowRef() {
    return this->rootWindow;
}

Window* WindowManager::getRootWindowPtr() {
    return this->rootWindow.get();
}

std::unordered_map<int, std::shared_ptr<Window>>& WindowManager::getWindowTree() {
    return this->windows;
}

void WindowManager::setUnviewableWMClass(std::string className) {
    this->unviewableWMClass = className;
}

std::string WindowManager::getUnviewableWMClass() {
    return this->unviewableWMClass;
}