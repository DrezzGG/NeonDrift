#include <android/log.h>
#include <android/asset_manager.h>
#include <android/native_window.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include "game-activity/native_app_glue/android_native_app_glue.h"
#include "AssetLoader.h"
#include "AudioEngine.h"
#include "StreamingMp3.h"

#include <array>
#include <chrono>
#include <thread>

#define LOG_TAG "NeonDrift"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {
struct EglState {
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
};

struct EngineState {
    EglState egl;
    bool hasWindow = false;
    bool paused = true;
    ModelAsset playerCar;
    std::array<AudioClip, 6> engineLayers;
    AudioClip tireSkid;
    AudioEngine audio;
    StreamingMp3 menuMusic;
    StreamingMp3 driftMusic;
    std::array<StreamingMp3, 7> raceCues;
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
    state = EglState{};
}

bool createEgl(ANativeWindow* window, EglState& state) {
    if (window == nullptr) {
        LOGE("Cannot create EGL without a native window");
        return false;
    }

    state.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (state.display == EGL_NO_DISPLAY) {
        LOGE("eglGetDisplay failed: 0x%x", eglGetError());
        destroyEgl(state);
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
    LOGI("EGL initialized. OpenGL: %s", version ? version : "unknown");
    return true;
}

void drawFrame(EglState& egl) {
    EGLint width = 0;
    EGLint height = 0;
    eglQuerySurface(egl.display, egl.surface, EGL_WIDTH, &width);
    eglQuerySurface(egl.display, egl.surface, EGL_HEIGHT, &height);
    glViewport(0, 0, width, height);

    // Stage 1 boot screen. Stage 2 replaces this clear with shader geometry.
    glClearColor(0.018f, 0.035f, 0.095f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void handleAppCommand(android_app* app, std::int32_t command) {
    auto* engine = static_cast<EngineState*>(app->userData);
    if (engine == nullptr) {
        return;
    }

    switch (command) {
        case APP_CMD_INIT_WINDOW:
            engine->hasWindow = app->window != nullptr;
            LOGI("GameActivity window initialized");
            break;

        case APP_CMD_TERM_WINDOW:
            engine->hasWindow = false;
            destroyEgl(engine->egl);
            LOGI("GameActivity window terminated; EGL released");
            break;

        case APP_CMD_PAUSE:
            engine->paused = true;
            engine->audio.setPaused(true);
            destroyEgl(engine->egl);
            LOGI("Game paused; EGL released and audio muted");
            break;

        case APP_CMD_RESUME:
            engine->paused = false;
            engine->audio.setPaused(false);
            LOGI("Game resumed; EGL will be recreated if needed");
            break;

        default:
            break;
    }
}
} // namespace

extern "C" void android_main(android_app* app) {
    EngineState engine;
    app->userData = &engine;
    app->onAppCmd = handleAppCommand;

    AAssetManager* assets =
        app->activity != nullptr ? app->activity->assetManager : nullptr;

    const bool modelLoaded =
        loadGlbModel(assets, "models/player_car.glb", engine.playerCar);

    AudioAssetMap audioMap;
    (void)loadAudioAssetMap(assets, "audio/audio_map.json", audioMap);

    std::array<const AudioClip*, 6> engineClipPointers{};
    int loadedEngineLayers = 0;
    for (std::size_t i = 0; i < engine.engineLayers.size(); ++i) {
        if (loadAudioClip(assets, audioMap.engineLayers[i].c_str(),
                          engine.engineLayers[i])) {
            engineClipPointers[i] = &engine.engineLayers[i];
            ++loadedEngineLayers;
        }
    }

    const bool skidLoaded = !audioMap.tireSkidLoop.empty() &&
        loadAudioClip(assets, audioMap.tireSkidLoop.c_str(), engine.tireSkid);
    engine.audio.setEngineLayers(engineClipPointers);
    engine.audio.setSkidClip(skidLoaded ? &engine.tireSkid : nullptr);

    // MP3 music is decoded by background workers into bounded PCM ring buffers.
    // The realtime Oboe callback only consumes ready samples; it never performs
    // file I/O or decodes a whole music track into memory.
    const bool menuMusicStarted =
        engine.menuMusic.start(assets, audioMap.menuMusic.c_str(), true);
    const bool driftMusicStarted =
        engine.driftMusic.start(assets, audioMap.driftMusic.c_str(), true);

    std::array<StreamingMp3*, 7> raceCuePointers{};
    int raceCuesStarted = 0;
    for (std::size_t i = 0; i < engine.raceCues.size(); ++i) {
        if (!audioMap.raceEvents[i].empty() &&
            engine.raceCues[i].start(assets, audioMap.raceEvents[i].c_str(), false)) {
            raceCuePointers[i] = &engine.raceCues[i];
            ++raceCuesStarted;
        }
    }

    engine.audio.setMusicStreams(&engine.menuMusic, &engine.driftMusic);
    engine.audio.setRaceCueStreams(raceCuePointers);
    engine.audio.setMusicVolume(0.72f);
    engine.audio.setSfxVolume(0.88f);
    engine.audio.setMusicScene(AudioMusicScene::Menu);

    bool sfxBankAvailable = false;
    if (!audioMap.unassignedSfx.empty() && assets != nullptr) {
        AAsset* sfxBank = AAssetManager_open(
            assets, audioMap.unassignedSfx.c_str(), AASSET_MODE_STREAMING);
        if (sfxBank != nullptr) {
            sfxBankAvailable = true;
            LOGI("Licensed SuperTuxKart SFX source bank is packaged (%lld bytes); kept whole and not auto-played",
                 static_cast<long long>(AAsset_getLength(sfxBank)));
            AAsset_close(sfxBank);
        }
    }

    // Vehicle physics and race-state transitions will drive these values from
    // the gameplay layer. AudioEngine exposes the scene and race-cue hooks.
    engine.audio.setEngineSpeed(0.0f);
    engine.audio.setSkidAmount(0.0f);
    engine.audio.setPaused(true);
    const bool audioOutputStarted = engine.audio.start();

    LOGI("Asset startup: model=%s, vertices=%zu, parts=%zu, engine_layers=%d/6, skid=%s, menu_music=%s, drift_music=%s, race_cues=%d/6, sfx_bank=%s, oboe=%s",
         modelLoaded ? "GLB" : "primitive fallback",
         engine.playerCar.vertices.size(),
         engine.playerCar.parts.size(),
         loadedEngineLayers,
         skidLoaded ? "ready" : "silent fallback",
         menuMusicStarted ? "streaming" : "silent fallback",
         driftMusicStarted ? "streaming" : "silent fallback",
         raceCuesStarted,
         sfxBankAvailable ? "available" : "missing",
         audioOutputStarted ? "started" : "silent fallback");

    while (app->destroyRequested == 0) {
        int events = 0;
        android_poll_source* source = nullptr;

        const int timeoutMs =
            engine.hasWindow && !engine.paused && engine.egl.context != EGL_NO_CONTEXT
                ? 0 : 100;

        const int result = ALooper_pollOnce(
            timeoutMs, nullptr, &events,
            reinterpret_cast<void**>(&source));

        if (result >= 0 && source != nullptr) {
            source->process(app, source);
        }

        if (!engine.hasWindow || engine.paused || app->window == nullptr) {
            continue;
        }

        if (engine.egl.context == EGL_NO_CONTEXT) {
            if (!createEgl(app->window, engine.egl)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(150));
                continue;
            }
        }

        drawFrame(engine.egl);

        if (!eglSwapBuffers(engine.egl.display, engine.egl.surface)) {
            const EGLint error = eglGetError();
            LOGE("eglSwapBuffers failed: 0x%x; rebuilding EGL", error);
            destroyEgl(engine.egl);

            if (error != EGL_CONTEXT_LOST &&
                error != EGL_BAD_SURFACE &&
                error != EGL_BAD_NATIVE_WINDOW) {
                std::this_thread::sleep_for(std::chrono::milliseconds(150));
            }
        }
    }

    engine.audio.stop();
    engine.menuMusic.stop();
    engine.driftMusic.stop();
    for (auto& cue : engine.raceCues) cue.stop();
    destroyEgl(engine.egl);
    app->userData = nullptr;
    LOGI("NeonDrift native loop stopped");
}
