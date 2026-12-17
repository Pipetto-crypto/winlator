#pragma once

#include <unordered_map>

#include <android/asset_manager_jni.h>

#include "window.hpp"
#include "drawable.hpp"
#include "func_table.hpp"

struct Cursor {
    int id;
    std::unique_ptr<struct Drawable> image;
    int hotspotX;
    int hotspotY;
    bool visible;
};

struct Pointer {
    int x;
    int y;
    
    Pointer (int x, int y) {
        this->x = x;
        this->y = y;
    }
    
    void set(int x, int y) {
        this->x = x;
        this->y = y;
    }
};

class XServer;
struct Window;

class CursorManager {
    private:
        std::unordered_map<int, std::shared_ptr<Cursor>> cursors;
        std::shared_ptr<Cursor> rootCursor;
        XServer *xserver;
        
    public: 
        std::shared_ptr<ASurfaceControl> control;
        std::unique_ptr<Pointer> pointer;
        
        void createCursor(JNIEnv *, jobject);
        void bindCursor(std::shared_ptr<Cursor>, Window *, bool);
        void removeCursor(JNIEnv *env, std::shared_ptr<Cursor>);
        void removeCursor(std::shared_ptr<Cursor>);
        
        Cursor *getRootCursor();
        std::shared_ptr<Cursor> getCursor(int);
        
        void setPointer(int, int);
        int getPointerX();
        int getPointerY();
        
        std::unordered_map<int, std::shared_ptr<Cursor>>& getCursorTree();
        
        CursorManager(XServer *, JNIEnv *, jobject);
        ~CursorManager();
};