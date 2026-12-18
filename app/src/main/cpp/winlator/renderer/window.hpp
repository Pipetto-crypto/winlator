#pragma once

#include <jni.h> 

#include <android/surface_control.h>

#include <string>
#include <unordered_map>
#include <vector>

#include "drawable.hpp"

struct Cursor;

struct Window : std::enable_shared_from_this<Window> {
    int id;
    int width;
    int height;
    int x;
    int y;
    int z_order;
    std::string className;
    bool mapped;
    bool inputOutput;
    bool compositeRedirected;
    bool hasContent;
    bool enabled;
    std::vector<std::string> states;
    
    std::shared_ptr<Window> parent;
    std::vector<std::shared_ptr<Window>> children;
    
    std::unique_ptr<Drawable> drawable;
    std::shared_ptr<Window> surface;
    std::shared_ptr<Cursor> cursor;
    std::shared_ptr<ASurfaceControl> control;
    
    std::unordered_map<int, std::unique_ptr<struct Drawable>> directContents;
    Drawable *externalContent;
        
    bool hasExternalContents() {
        return externalContent != nullptr;
    }
    
    bool isRenderable() {
        return width > 1 && height > 1;
    }
    
    bool isSurface() {
        return hasExternalContents() && isRenderable();
    }
    
    bool hasSurface() {
        return surface != nullptr;
    }
    
    bool isHidden() {
        return hasSurface() && this->width == surface->width && this->height == surface->height;
    }
    
    bool canPresent() {
        return mapped && inputOutput && enabled && isRenderable() && !isHidden() && (hasContent || hasExternalContents());
    }
    
    int getRootX() {
        int rootX = x;
        auto window = parent;
        while (window != nullptr) {
            rootX += window->x;
            window = window->parent;
        }
        return rootX;
    }
    
    int getRootY() {
        int rootY = y;
        auto window = parent;
        while (window != nullptr) {
            rootY += window->y;
            window = window->parent;
        }
        return rootY;
    }
    
    bool isAncestorOf(Window *w) {
        auto window = this;
        
        while (window != nullptr) {
            if (window == w)
                return true;
            
            window = window->parent.get();    
        }
        
        return false;
    }
    
    bool isSibling(Window *w) {
        return this->parent == w->parent;
    }
    
    Window *getWindowSibling(Window *w) {
        auto window = this;
        
        while (window != nullptr) {
            if (window->isSibling(w))
                return window;
                
            window = window->parent.get();
        }
        
        return nullptr;
    }
    
    bool hasSiblings() {
        return this->parent->children.size() > 1;
    }
    
    bool isOnTop() {
        return this->parent->children.back().get() == this;
    }
    
    bool isFullScreen() {
        return std::find(states.begin(), states.end(), "_NET_WM_STATE_FULLSCREEN") != states.end();
    }
};

class XServer;

class WindowManager {
    private:
        std::unordered_map<int, std::shared_ptr<Window>> windows;
        std::shared_ptr<Window> rootWindow;
        std::string unviewableWMClass;
        XServer *xserver;
        
        void destroyWindowHierarchy(const std::shared_ptr<Window>&, std::vector<std::shared_ptr<Window>>&);
    
    public:
        void createWindow(JNIEnv *, jobject, int);
        void mapWindow(Window *);
        void unmapWindow(Window *);
        void changeGeometry(JNIEnv *, Window *, int, int, int, int, bool, jobject);
        void changeZOrder(int, const std::shared_ptr<Window>&, Window *);
        void reparentWindow(const std::shared_ptr<Window>&, const std::shared_ptr<Window>&, int, int);
        void destroyWindow(std::shared_ptr<Window>);
        
        void setUnviewableWMClass(std::string className);
        std::string getUnviewableWMClass();
        
        std::unordered_map<int, std::shared_ptr<Window>>& getWindowTree();
        
        std::shared_ptr<Window> getRootWindow();
        std::shared_ptr<Window>& getRootWindowRef();
        Window* getRootWindowPtr();
        
        std::shared_ptr<Window> getWindow(int);
        Window* getWindowPtr(int);
        
        WindowManager(XServer *xserver, JNIEnv *env, jobject rootWindowObj);
        ~WindowManager();
};