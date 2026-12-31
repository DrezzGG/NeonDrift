#include <jni.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include "AssetLoader.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

#define LOG_TAG "NeonDrift"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {
std::atomic<bool> running{false};
std::thread renderThread;
std::mutex lifecycleMutex;

struct EglState {
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
};

void destroyEgl(EglState& state) {
    if (state.display != EGL_NO_DISPLAY) {
        eglMakeCurrent(state.display, EGL_NO_SURFACE,
                       EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (state.context != EGL_NO_CONTEXT) {
            eglDestroyContext(state.display, state.context);
        }
        if (state.surface != EGL_NO_SURFACE) {
            eglDestroySurface(state.display, state.surface);
        }
        eglTerminate(state.display);
    }
    state = {};
}

bool createEgl(ANativeWindow* window, EglState& state) {
    state.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (state.display == EGL_NO_DISPLAY) {
        LOGE("eglGetDisplay failed: 0x%x", eglGetError());
        return false;
    }

    EGLint major = 0;
    EGLint minor = 0;
    if (!eglInitialize(state.display, &major, &minor)) {
        LOGE("eglInitialize failed: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }

    if (!eglBindAPI(EGL_OPENGL_ES_API)) {
        LOGE("eglBindAPI failed: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }

    const EGLint configAttributes[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_NONE
    };

    EGLConfig config = nullptr;
    EGLint configCount = 0;
    if (!eglChooseConfig(state.display, configAttributes,
                         &config, 1, &configCount) || configCount < 1) {
        LOGE("No EGL ES3 window config: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }

    state.surface = eglCreateWindowSurface(
        state.display, config, window, nullptr);
    if (state.surface == EGL_NO_SURFACE) {
        LOGE("eglCreateWindowSurface failed: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }

    const EGLint context32[] = {
        EGL_CONTEXT_MAJOR_VERSION_KHR, 3,
        EGL_CONTEXT_MINOR_VERSION_KHR, 2,
        EGL_NONE
    };
    state.context = eglCreateContext(
        state.display, config, EGL_NO_CONTEXT, context32);

    if (state.context == EGL_NO_CONTEXT) {
        LOGI("OpenGL ES 3.2 unavailable; trying ES 3.0");
        const EGLint context30[] = {
            EGL_CONTEXT_CLIENT_VERSION, 3,
            EGL_NONE
        };
        state.context = eglCreateContext(
            state.display, config, EGL_NO_CONTEXT, context30);
    }

    if (state.context == EGL_NO_CONTEXT) {
        LOGE("Could not create ES 3.2 or ES 3.0 context: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }

    if (!eglMakeCurrent(state.display, state.surface,
                        state.surface, state.context)) {
        LOGE("eglMakeCurrent failed: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }

    const char* version =
        reinterpret_cast<const char*>(glGetString(GL_VERSION));
    LOGI("Renderer initialized. OpenGL: %s",
         version ? version : "unknown");
    return true;
}

void renderLoop(ANativeWindow* window, AAssetManager* assetManager) {
    // Asset loading is deliberately fault-tolerant. Missing files result in
    // generated vehicle geometry and an empty audio clip, never an abort.
    ModelAsset playerCar;
    const bool modelLoaded =
        loadGlbModel(assetManager, "models/player_car.glb", playerCar);

    AudioClip engineIdle;
    const bool engineAudioLoaded =
        loadOggClip(assetManager, "audio/engine_idle.ogg", engineIdle);

    LOGI("Asset startup: model=%s (%zu vertices), engine_audio=%s",
         modelLoaded ? "GLB" : "primitive fallback",
         playerCar.vertices.size(),
         engineAudioLoaded ? "decoded" : "silent");

    EglState egl;
    bool initialized = false;

    while (running.load()) {
        if (!initialized) {
            initialized = createEgl(window, egl);
            if (!initialized) {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                continue;
            }
        }

        EGLint width = 0;
        EGLint height = 0;
        eglQuerySurface(egl.display, egl.surface, EGL_WIDTH, &width);
        eglQuerySurface(egl.display, egl.surface, EGL_HEIGHT, &height);
        glViewport(0, 0, width, height);

        glClearColor(0.018f, 0.035f, 0.095f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        if (!eglSwapBuffers(egl.display, egl.surface)) {
            const EGLint error = eglGetError();
            LOGE("eglSwapBuffers failed: 0x%x; rebuilding EGL", error);
            destroyEgl(egl);
            initialized = false;

            if (error != EGL_CONTEXT_LOST &&
                error != EGL_BAD_SURFACE &&
                error != EGL_BAD_NATIVE_WINDOW) {
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
            }
        }
    }

    destroyEgl(egl);
    ANativeWindow_release(window);
}
} // namespace

extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeStart(
        JNIEnv* env, jclass, jobject surface, jobject javaAssetManager) {
    std::lock_guard<std::mutex> lock(lifecycleMutex);

    if (running.load()) {
        return;
    }

    ANativeWindow* window = ANativeWindow_fromSurface(env, surface);
    if (window == nullptr) {
        LOGE("ANativeWindow_fromSurface failed");
        return;
    }

    AAssetManager* assetManager =
        AAssetManager_fromJava(env, javaAssetManager);
    if (assetManager == nullptr) {
        LOGE("AAssetManager_fromJava failed; assets will use safe fallbacks");
    }

    running.store(true);
    renderThread = std::thread(renderLoop, window, assetManager);
}

extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeStop(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(lifecycleMutex);

    if (!running.exchange(false)) {
        return;
    }

    if (renderThread.joinable()) {
        renderThread.join();
    }
}
