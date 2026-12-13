#pragma once

#include <android/native_window.h>
#include <android/hardware_buffer.h>
#include <android/log.h>

#include <string>
#include <algorithm>
#include <thread>
#include <functional>
#include <queue>
#include <cmath>
#include <condition_variable>

#define EGL_EGLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#include "shader.hpp"
#include "view_transformation.hpp"
#include "xform.hpp"
#include "cursor.hpp"
#include "window.hpp"
#include "drawable.hpp"

class XServer;

class EGLRenderer {
    private:
        struct RenderableWindow {
            int rootX;
            int rootY;
            std::shared_ptr<Window> window;
        };
        
        enum class State {
            NONE,
            PAUSE,
            RESUME,
            CREATE_SURFACE,
            DESTROY_SURFACE,
            CHANGE_SURFACE
        };
        
        enum class TextureFilter {
            Nearest = 0,
            Linear = 1
        };
        
        XServer *xserver;
        
        EGLDisplay display;
        EGLConfig config;
        EGLSurface surface = EGL_NO_SURFACE;
        EGLContext context = EGL_NO_CONTEXT;
        
        DrawableShader *drawableShader;
        ANativeWindow *window;
        ViewTransformation viewTransformation;
        int surfaceWidth;
        int surfaceHeight;
        bool fullscreen = false;
        bool viewportNeedsUpdate = true;
        float tmpXForm1[6] = {1, 0, 0, 1, 0, 0};
        float tmpXForm2[6] = {1, 0, 0, 1, 0, 0};
        TextureFilter textureFilter;
        
        std::vector<std::unique_ptr<RenderableWindow>> renderableWindows;
        
        State state = State::NONE;
        std::queue<std::function<void()>> eventQueue;
        std::atomic_bool stopped{false};
        std::atomic_bool requestUpdate{false};
        std::thread renderingThread;
        
        void renderingThreadLoop();
        
        void collectRenderableWindows(const std::shared_ptr<Window>&, int, int);
        EGLBoolean drawFrame();
        void renderWindows();
        void renderCursor();
        void renderDrawable(Drawable *, int, int, bool);
        void renderDrawable(GLTexture *, int, float[], bool, bool);
        
        void updateTextureDrawable(GLTexture *, int, int, void *);
        std::unique_ptr<GLTexture> allocateTexture(int, int);
        void reallocateTexture(GLTexture *, int, int);
        void destroyTexture(GLTexture *);
        
        void init();
        void createEGLSurface(ANativeWindow *);
        void destroyEGLSurface();
        void destroyEGLContext();
        
    
    public:
        bool screenOffsetYRelativeToCursor = false;
        bool toggleFullscreen = false;
        bool magnifierEnabled = true;
        float magnifierZoom = 1.0f;
        bool cursorVisible = true;
        
        void updateScene();
        void stop();
        void pause();
        void resume();
        void updateWindowPosition(Window *);
        void queueEvent(std::function<void()> func);
        void requestRenderer();
        void destroySurface();
        void createSurface(ANativeWindow *);
        void changeSurface(int, int);
        void setTextureFilter(int);
        
        std::unique_ptr<GLTexture> allocateTextureDirect(AHardwareBuffer *);
        void reallocateTextureDirect(GLTexture *, AHardwareBuffer *);
        void destroyTexture(std::unique_ptr<GLTexture>);
        
        EGLRenderer(XServer *xserver) {
            this->xserver = xserver;
            renderingThread = std::thread(&EGLRenderer::renderingThreadLoop, this);
        }
};