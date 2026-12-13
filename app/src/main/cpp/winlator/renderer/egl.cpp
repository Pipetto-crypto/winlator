#include "egl.hpp"

#include "xserver.hpp"
#include "effect_composer.hpp"

#define LOG_TAG "EGLRenderer"
#define printf(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)

void EGLRenderer::queueEvent(std::function<void()> func) {
    auto lock = xserver->windowLock.lock();
    eventQueue.push(func);
    xserver->windowLock.notify();
}

void EGLRenderer::requestRenderer() {
    auto lock = xserver->windowLock.lock();
    requestUpdate = true;
    xserver->windowLock.notify();
}

void EGLRenderer::createSurface(ANativeWindow *window) {
    auto lock = xserver->windowLock.lock();
    this->window = window;
    state = State::CREATE_SURFACE;
    xserver->windowLock.notify();
    xserver->windowLock.wait(lock, [&]{ return state == State::NONE; });
}

void EGLRenderer::destroySurface() {
    auto lock = xserver->windowLock.lock();
    this->window = nullptr;
    state = State::DESTROY_SURFACE;
    xserver->windowLock.notify();
    xserver->windowLock.wait(lock, [&]{ return state == State::NONE; });
}

void EGLRenderer::changeSurface(int width, int height) {
    auto lock = xserver->windowLock.lock();
    this->surfaceWidth = width;
    this->surfaceHeight = height;
    state = State::CHANGE_SURFACE;
    xserver->windowLock.notify();
    xserver->windowLock.wait(lock, [&]{ return state == State::NONE; });
}

void EGLRenderer::stop() {
    stopped = true;
    xserver->windowLock.notify();
    
    renderingThread.join();
}

void EGLRenderer::pause() {
    auto lock = xserver->windowLock.lock();
    state = State::PAUSE;
    xserver->windowLock.notify();
    xserver->windowLock.wait(lock, [&]{ return state == State::NONE; });
}

void EGLRenderer::resume() {
    auto lock = xserver->windowLock.lock();
    state = State::RESUME;
    xserver->windowLock.notify();
    xserver->windowLock.wait(lock, [&]{ return state == State::NONE; });
}

void EGLRenderer::renderingThreadLoop() {
    bool createEGLSurface = false;
    bool surfaceChanged = false;
    bool hasSurface = false;
    bool paused = false;
    bool badSurface = false;
    bool badContext = false;
    int w = 0;
    int h = 0;
    
    while (true) {
        std::function<void()> func = nullptr;
        bool requestRender = false;
        bool sizeChanged = false;
        
        auto lock = xserver->windowLock.lock();
        xserver->windowLock.wait(lock, [&]{ 
            if (paused) {
                return stopped || state != State::NONE || !eventQueue.empty();
            } else {
                return stopped || state != State::NONE || !eventQueue.empty() || requestUpdate;
            } 
        });
        
        State currState = state;
        state = State::NONE;
        
        if (stopped) {
            printf("Stopping renderingThread");
            
            for (const auto& entry : xserver->windowManager->getWindowTree()) {
                auto window = entry.second.get();
                destroyTexture(std::move(window->drawable->glTexture));
            }
            
            for (const auto& entry : xserver->cursorManager->getCursorTree()) {
                auto cursor = entry.second.get();
                destroyTexture(std::move(cursor->image->glTexture));
            }
            
            auto rootCursor = xserver->cursorManager->getRootCursor();
            if (rootCursor && rootCursor->image && rootCursor->image->glTexture)
                destroyTexture(std::move(rootCursor->image->glTexture));
            
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            destroyEGLSurface();
            destroyEGLContext();
            
            xserver->detachEnv();
            return;
        }
        
        if (!eventQueue.empty()) {
            func = eventQueue.front();
            eventQueue.pop();
            lock.unlock();
            func();
            continue;
        }    
        
        if (currState == State::PAUSE) {
            printf("Received state PAUSE");
            paused = true;
            xserver->windowLock.notify();
        }
            
        if (currState == State::RESUME) {
            printf("Received state RESUME");
            paused = false;
            xserver->windowLock.notify();
        }
        
        if (badSurface || badContext) {
            printf("Invalidating current context and surface");
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        }
        
        if (badContext) {
            printf("Destroying invalid context");
            destroyEGLContext();
            badContext = false;
        }
        
        if (badSurface) {
            printf("Destroying invalid surface");
            destroyEGLSurface();
            badSurface = false;
        }
        
        if (currState == State::CREATE_SURFACE) {
            printf("Received state CREATE_SURFACE");
            hasSurface = true;
            xserver->windowLock.notify();
        }
            
        if (currState == State::CHANGE_SURFACE) {
            printf("Received state CHANGE_SURFACE");
            auto &rootWindow = xserver->windowManager->getRootWindowRef();
            viewTransformation.update(surfaceWidth, surfaceHeight, rootWindow->width, rootWindow->height);    
            viewportNeedsUpdate = true;
            surfaceChanged = true;
            sizeChanged = true;
            requestUpdate = true;
            xserver->windowLock.notify();
        }
            
        if (currState == State::DESTROY_SURFACE) {
            printf("Received state DESTROY_SURFACE");
            hasSurface = false;
            surfaceChanged = false;
            badSurface = true;
            xserver->windowLock.notify();
        }
            
        if (requestUpdate && hasSurface && surfaceChanged && !badSurface && !badContext && !paused) {
            if (context == EGL_NO_CONTEXT) 
                init();
                
            if (surface == EGL_NO_SURFACE) 
                createEGLSurface = true;
                
            requestRender = requestUpdate;
            requestUpdate = false;
        }
        
        lock.unlock();
        
        if (createEGLSurface) {
            this->createEGLSurface(this->window);
            createEGLSurface = false;
        }
        
        if (sizeChanged) {
            printf("Redrawing screen after surface changed");
            EGLBoolean ret = drawFrame();
            if (ret == EGL_FALSE) {
                printf("Failed to redraw screen");
                requestRender = false;
                
                int error = eglGetError();
                if (error == EGL_BAD_SURFACE) 
                    badSurface = true;
                else if (error == EGL_CONTEXT_LOST) 
                    badContext = true;
            }
        }
        
        if (requestRender) {
            EGLBoolean ret = drawFrame();
            if (ret == EGL_FALSE) {
                printf("Failed to draw frame");
                
                int error = eglGetError();
                if (error == EGL_BAD_SURFACE) 
                    badSurface = true;
                else if (error == EGL_CONTEXT_LOST)
                    badContext = true;
            }
        }
    }
}

EGLBoolean EGLRenderer::drawFrame() {
    auto& rootWindow = xserver->windowManager->getRootWindowRef();
    
    if (toggleFullscreen) {
        fullscreen = !fullscreen;
        toggleFullscreen = false;
        viewportNeedsUpdate = true;
    }
        
    if (viewportNeedsUpdate && magnifierEnabled) {
        if (fullscreen) {
            glViewport(0, 0, surfaceWidth, surfaceHeight);
        }
        else {
            glViewport(viewTransformation.viewOffsetX, viewTransformation.viewOffsetY, viewTransformation.viewWidth, viewTransformation.viewHeight);
        }
            
        viewportNeedsUpdate = false;
    }
    
    glClear(GL_COLOR_BUFFER_BIT);
        
    if (magnifierEnabled) {
        float pointerX = 0;
        float pointerY = 0;
        float magnifierZoom = !screenOffsetYRelativeToCursor ? this->magnifierZoom : 1.0f;

        if (magnifierZoom != 1.0f) {
            pointerX = std::clamp(xserver->cursorManager->getPointerX() * magnifierZoom - rootWindow->width * 0.5f, 0.0f, rootWindow->width * std::abs(1.0f - magnifierZoom));
        }

        if (screenOffsetYRelativeToCursor || magnifierZoom != 1.0f) {
            float scaleY = magnifierZoom != 1.0f ? std::abs(1.0f - magnifierZoom) : 0.5f;
            float offsetY = rootWindow->height * (screenOffsetYRelativeToCursor ? 0.25f : 0.5f);
            pointerY = std::clamp(xserver->cursorManager->getPointerY() * magnifierZoom - offsetY, 0.0f, rootWindow->height * scaleY);
        }
        
        XForm::makeTransform(tmpXForm2, -pointerX, -pointerY, magnifierZoom, magnifierZoom, 0.0f);
    } else {
        if (!fullscreen) {
            int pointerY = 0;
            if (screenOffsetYRelativeToCursor) {
                uint16_t halfScreenHeight = (uint16_t)(rootWindow->height / 2);
                pointerY = std::clamp<int>(xserver->cursorManager->getPointerY() - halfScreenHeight / 2, 0, halfScreenHeight);
            }
            
            XForm::makeTransform(tmpXForm2, viewTransformation.sceneOffsetX, viewTransformation.sceneOffsetY - pointerY, viewTransformation.sceneScaleX, viewTransformation.sceneScaleY, 0.0f);
            glEnable(GL_SCISSOR_TEST);
            glScissor(viewTransformation.viewOffsetX, viewTransformation.viewOffsetY, viewTransformation.viewWidth, viewTransformation.viewHeight);
            
        } else {
            XForm::identity(tmpXForm2);
        }
    }
    
    drawableShader->use();
    glUniform2f(drawableShader->getUniformLoc("viewSize"), rootWindow->width, rootWindow->height);
        
    renderWindows();
    if (cursorVisible) 
        renderCursor();
    
    drawableShader->disable();
        
    if (!magnifierEnabled && !fullscreen) {
        glDisable(GL_SCISSOR_TEST);
    }
    
    return eglSwapBuffers(display, surface);
}
    
void EGLRenderer::renderWindows() {
    for (const auto& renderableWindow : renderableWindows) {
        if (renderableWindow == nullptr)
            continue;
        
        auto &window = renderableWindow->window;
        if (!window) 
            continue;
            
        if (!window->hasContent && !window->hasExternalContents()) 
            continue;
            
        if (window->isHidden()) 
            continue;
        
        if (window->hasExternalContents())
            renderDrawable(window->externalContent, renderableWindow->rootX, renderableWindow->rootY, true);
        else
            renderDrawable(window->drawable.get(), renderableWindow->rootX, renderableWindow->rootY, true);
    }
}

void EGLRenderer::renderCursor() {
    JNIEnv *env = xserver->getEnv();
    auto& rootWindow = xserver->windowManager->getRootWindowRef();
    auto rootCursor = xserver->cursorManager->getRootCursor();
    
    jobject pointWindowObj = env->CallObjectMethod(xserver->inputDeviceManagerObj, xserver->jniTable->getPointWindow);
    jint id = env->GetIntField(pointWindowObj, xserver->jniTable->windowID);
    
    auto pointWindow = xserver->windowManager->getWindowPtr(id);
    auto cursor = (pointWindow != nullptr) ? pointWindow->cursor.get() : nullptr;
    
    int x = std::clamp(xserver->cursorManager->getPointerX(), 0, rootWindow->width - 1);
    int y = std::clamp(xserver->cursorManager->getPointerY(), 0, rootWindow->height - 1);

    if (cursor != nullptr) {
        if (cursor->visible)
            renderDrawable(cursor->image.get(), x - cursor->hotspotX, y - cursor->hotspotY, false);
    }    
    else {
        renderDrawable(rootCursor->image.get(), x, y, false);
    }        
}

void EGLRenderer::renderDrawable(Drawable *drawable, int x, int y, bool isWindow) {
    if (!drawable)
        return;
    
    if (drawable->glTexture == nullptr) {
        if (drawable->ahb != nullptr) 
            drawable->glTexture = allocateTextureDirect(drawable->ahb);
        else if (drawable->data != nullptr)
            drawable->glTexture = allocateTexture(drawable->width, drawable->height);
    }    
    else if (drawable->glTexture->sizeChanged) {
        if (drawable->ahb != nullptr) 
            reallocateTextureDirect(drawable->glTexture.get(), drawable->ahb);
        else    
            reallocateTexture(drawable->glTexture.get(), drawable->width, drawable->height);
            
        drawable->glTexture->sizeChanged = false;
    }
        
    if (drawable->glTexture->isDirty) {
        updateTextureDrawable(drawable->glTexture.get(), drawable->width, drawable->height, drawable->data);
        drawable->glTexture->isDirty = false;
    }    
    
    auto *glTexture = drawable->glTexture.get();
    bool swapColors = !drawable->isDirectContent && drawable->format == AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
    int syncFd = -1;
    
    if (isWindow) {
        auto effect = xserver->effectComposer->apply(drawable, this);
        if (effect.first) {
            glTexture = effect.first;
            syncFd = effect.second;
            swapColors = false;
        }
    }    
        
    if (glTexture) {
        XForm::set(tmpXForm1, x, y, glTexture->width, glTexture->height);
        XForm::multiply(tmpXForm1, tmpXForm1, tmpXForm2);
        
        if (syncFd > -1) {
            EGLint attribs[] = { EGL_SYNC_NATIVE_FENCE_FD_ANDROID, syncFd, EGL_NONE };
            EGLSyncKHR sync = eglCreateSyncKHR(display, EGL_SYNC_NATIVE_FENCE_ANDROID, attribs);
            eglWaitSyncKHR(display, sync, 0);
            eglDestroySyncKHR(display, sync);
        }
        
        renderDrawable(glTexture, 6, tmpXForm1, isWindow, swapColors);
    }
}

void EGLRenderer::updateScene() {
    renderableWindows.clear();
    
    auto &rootWindow = xserver->windowManager->getRootWindowRef();
    collectRenderableWindows(rootWindow, rootWindow->x, rootWindow->y);
}

void EGLRenderer::collectRenderableWindows(const std::shared_ptr<Window>& window, int x, int y) {
    if (!window->mapped || !window->inputOutput) 
        return;
    
    if (window != xserver->windowManager->getRootWindowRef()) {
        bool viewable = window->enabled;
        bool renderable = window->width > 1 && window->height > 1;

        if (viewable && renderable) {
            auto renderableWindow = std::make_unique<struct RenderableWindow>();
            renderableWindow->rootX = x;
            renderableWindow->rootY = y;
            renderableWindow->window = window;
            renderableWindows.push_back(std::move(renderableWindow));
        }    
    }

    for (const auto& child : window->children) {
        collectRenderableWindows(child, child->x + x, child->y + y);
    }
}

void EGLRenderer::updateWindowPosition(Window *window) {
    for (const auto& renderableWindow : renderableWindows) {
        if (renderableWindow->window.get() == window) {
            renderableWindow->rootX = window->getRootX();
            renderableWindow->rootY = window->getRootY();
            break;
        }
    }
}

void EGLRenderer::init() {
    EGLBoolean result;
    
    display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY) {
        printf("Failed to get default display");
        return;
    }    
        
    EGLint major, minor;
    result = eglInitialize(display, &major, &minor);
    if (result != EGL_TRUE) {
        printf("Failed to initialize egl");
        return;
    }
    
    printf("Initialized egl major %d minor %d", major, minor);
    
    int num_configs;
    
    const EGLint attrib_list[] = {
        EGL_RED_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 0,
        EGL_STENCIL_SIZE, 0,
        EGL_NONE
    };
    
    result = eglChooseConfig(display, attrib_list, &config, 1, &num_configs);
    if (result != EGL_TRUE || num_configs < 0) {
        printf("Failed to find suitable egl config");
        return;
    }
    
    const EGLint ctx_attrib_list[] = {
        EGL_CONTEXT_CLIENT_VERSION, 2,
        EGL_NONE
    };
    
    eglBindAPI(EGL_OPENGL_ES_API);
    
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctx_attrib_list);
    if (context == EGL_NO_CONTEXT) {
        printf("Failed to create egl context");
        return;
    }
    
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context);
    
    drawableShader = new DrawableShader();
}

void EGLRenderer::createEGLSurface(ANativeWindow *window) {
    EGLBoolean result;
    
    surface = eglCreateWindowSurface(display, config, window, nullptr);
    if (surface == EGL_NO_SURFACE) {
        printf("Failed to create window surface");
        return;
    }
    
    result = eglMakeCurrent(display, surface, surface, context);
    if (result != EGL_TRUE) {
        printf("Failed to make context current");
        return;
    }

    glFrontFace(GL_CCW);
    glDisable(GL_CULL_FACE);

    glDisable(GL_DEPTH_TEST);
    glDepthMask(false);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
}

void EGLRenderer::renderDrawable(GLTexture *texture, int length, float xform[], bool isFromWindow, bool swapColors) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture->id);
    glUniform1i(drawableShader->getUniformLoc("texture"), 0);
    glUniform1fv(drawableShader->getUniformLoc("xform"), length, xform);
    glUniform1i(drawableShader->getUniformLoc("is_cursor"), isFromWindow ? 0 : 1);
    glUniform1i(drawableShader->getUniformLoc("swap_colors"), swapColors ? 1 : 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindTexture(GL_TEXTURE_2D, 0);
}

std::unique_ptr<GLTexture> EGLRenderer::allocateTextureDirect(AHardwareBuffer* hardwareBuffer) {
    if (!hardwareBuffer || !display)
        return nullptr;
    
    std::unique_ptr<GLTexture> texture = std::make_unique<GLTexture>();
    
    const EGLint attribList[] = {EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};

    EGLClientBuffer clientBuffer = eglGetNativeClientBufferANDROID(hardwareBuffer);
    if (!clientBuffer) 
        return nullptr;

    texture->eglImage = eglCreateImageKHR(display, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, clientBuffer, attribList);
    if (!texture->eglImage)
        return nullptr;
    
    glGenTextures(1, (GLuint *)&texture->id);
    glActiveTexture(GL_TEXTURE0);

    glBindTexture(GL_TEXTURE_2D, texture->id);
    if (glGetError() != GL_NO_ERROR) {
        eglDestroyImageKHR(display, texture->eglImage);
        return nullptr;
    }
    
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, textureFilter == TextureFilter::Nearest ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, textureFilter == TextureFilter::Nearest ? GL_NEAREST : GL_LINEAR);

    glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, texture->eglImage);
    if (glGetError() != GL_NO_ERROR) {
        eglDestroyImageKHR(display, texture->eglImage);
        return nullptr;
    }
    
    AHardwareBuffer_Desc outDesc{};
    AHardwareBuffer_describe(hardwareBuffer, &outDesc);
    
    texture->width = outDesc.width;
    texture->height = outDesc.height;

    glBindTexture(GL_TEXTURE_2D, 0);
    
    return texture;
}

std::unique_ptr<GLTexture> EGLRenderer::allocateTexture(int width, int height) {
    std::unique_ptr<GLTexture> texture = std::make_unique<GLTexture>();
    
    glGenTextures(1, (GLuint *)&texture->id);
    
    glActiveTexture(GL_TEXTURE0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, texture->id);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_BGRA_EXT, width, height, 0, GL_BGRA_EXT, GL_UNSIGNED_BYTE, nullptr);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, textureFilter == TextureFilter::Nearest ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, textureFilter == TextureFilter::Nearest ? GL_NEAREST : GL_LINEAR);

    glBindTexture(GL_TEXTURE_2D, 0);
    
    texture->width = width;
    texture->height = height;
    
    return texture;
}

void EGLRenderer::reallocateTexture(GLTexture *texture, int width, int height) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture->id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_BGRA_EXT, width, height, 0, GL_BGRA_EXT, GL_UNSIGNED_BYTE, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);
    
    texture->width = width;
    texture->height = height;
}

void EGLRenderer::reallocateTextureDirect(GLTexture *texture, AHardwareBuffer* hardwareBuffer) {
    if (!hardwareBuffer || !display) {
        destroyTexture(texture);
        return;
    }
    
    const EGLint attribList[] = {EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};

    EGLClientBuffer clientBuffer = eglGetNativeClientBufferANDROID(hardwareBuffer);
    if (!clientBuffer) {
        destroyTexture(texture);
        return;
    }
    
    eglDestroyImageKHR(display, texture->eglImage);
    
    texture->eglImage = eglCreateImageKHR(display, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, clientBuffer, attribList);
    if (!texture->eglImage) {
        destroyTexture(texture);
        return;
    }
    
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture->id);

    glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, texture->eglImage);
    if (glGetError() != GL_NO_ERROR) {
        destroyTexture(texture);
        return;
    }
    
    AHardwareBuffer_Desc outDesc{};
    AHardwareBuffer_describe(hardwareBuffer, &outDesc);
    
    texture->width = outDesc.width;
    texture->height = outDesc.height;

    glBindTexture(GL_TEXTURE_2D, 0);
}

void EGLRenderer::destroyTexture(std::unique_ptr<GLTexture> texture) {
    if (!texture) 
        return;
    
    glDeleteTextures(1, (GLuint *)&texture->id);
    eglDestroyImageKHR(display, texture->eglImage);
}

void EGLRenderer::destroyTexture(GLTexture *texture) {
    if (!texture) 
        return;
    
    glDeleteTextures(1, (GLuint *)&texture->id);
    eglDestroyImageKHR(display, texture->eglImage);
}

void EGLRenderer::updateTextureDrawable(GLTexture *texture, int width, int height, void *data) {
    glBindTexture(GL_TEXTURE_2D, texture->id);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA_EXT, GL_UNSIGNED_BYTE, data);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void EGLRenderer::destroyEGLSurface() {
    eglDestroySurface(display, surface);
    surface = EGL_NO_SURFACE;
}

void EGLRenderer::destroyEGLContext() {
    eglDestroyContext(display, context);
    context = EGL_NO_CONTEXT;
}

void EGLRenderer::setTextureFilter(int textureFilter) {
    this->textureFilter = static_cast<TextureFilter>(textureFilter);
}