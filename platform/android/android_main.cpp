// Android entry point: window and EGL, touch and keys, AAudio sound,
// haptics and the bridge to the camera code in WingActivity. The game is in src/.
#include <EGL/egl.h>
#include <aaudio/AAudio.h>
#include <android/asset_manager.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <jni.h>
#include <time.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include "../../src/app.h"
#include "camera_bridge.h"

using namespace ns;

namespace {

class AndroidPlatform : public Platform {
public:
    explicit AndroidPlatform(android_app* a) : app(a) {}
    android_app* app;
    int lastBodies = -1;
    bool lastFaces = false, lastAccurate = false;

    std::vector<uint8_t> loadAsset(const char* path) override {
        std::vector<uint8_t> out;
        AAsset* a = AAssetManager_open(app->activity->assetManager, path, AASSET_MODE_BUFFER);
        if (!a) return out;
        size_t n = size_t(AAsset_getLength(a));
        out.resize(n);
        AAsset_read(a, out.data(), n);
        AAsset_close(a);
        return out;
    }
    std::string dataDir() override { return app->activity->internalDataPath ? app->activity->internalDataPath : "."; }
    std::string platformName() override { return "android"; }

    template <class F>
    void withJava(F f) {
        JNIEnv* env = nullptr;
        JavaVM* vm = app->activity->vm;
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env) return;
        jobject act = app->activity->clazz;
        jclass cls = env->GetObjectClass(act);
        f(env, act, cls);
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(cls);
    }
    void vibrate(int ms, float strength) override {
        withJava([&](JNIEnv* env, jobject act, jclass cls) {
            jmethodID m = env->GetMethodID(cls, "vibrate", "(II)V");
            if (m) env->CallVoidMethod(act, m, jint(ms), jint(std::max(1, std::min(255, int(strength * 255)))));
        });
    }
    void setTracking(int maxBodies, bool wantFaces, bool accurate) override {
        if (maxBodies == lastBodies && wantFaces == lastFaces && accurate == lastAccurate) return;
        lastBodies = maxBodies;
        lastFaces = wantFaces;
        lastAccurate = accurate;
        withJava([&](JNIEnv* env, jobject act, jclass cls) {
            jmethodID m = env->GetMethodID(cls, "setTracking", "(IZZ)V");
            if (m) env->CallVoidMethod(act, m, jint(maxBodies), jboolean(wantFaces), jboolean(accurate));
        });
    }
    bool cameraPermission() override { return gCameraPermission.load(); }
    bool deviceStrained() override { return gDeviceStrained.load(); }
    void requestCameraPermission() override {
        withJava([&](JNIEnv* env, jobject act, jclass cls) {
            jmethodID m = env->GetMethodID(cls, "requestCameraPermission", "()V");
            if (m) env->CallVoidMethod(act, m);
        });
    }
    void quit() override { ANativeActivity_finish(app->activity); }
};

struct Engine {
    android_app* app = nullptr;
    std::unique_ptr<AndroidPlatform> platform;
    std::unique_ptr<App> game;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    EGLConfig config = nullptr;
    int width = 0, height = 0;
    bool focused = false;
    bool resumed = false;
    double lastTime = 0;
    // Audio
    AAudioStream* stream = nullptr;
    std::atomic<bool> audioRestart{false};
};

double now() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

// ---------------- audio
aaudio_data_callback_result_t audioCallback(AAudioStream* s, void* user, void* data, int32_t frames) {
    Engine* e = static_cast<Engine*>(user);
    if (e->game) e->game->audio().render(static_cast<float*>(data), frames, AAudioStream_getSampleRate(s));
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
void startAudio(Engine* e);
void audioError(AAudioStream*, void* user, aaudio_result_t) {
    // Device changed (headphones, Bluetooth): reopen from another thread.
    Engine* e = static_cast<Engine*>(user);
    e->audioRestart = true;
}
void stopAudio(Engine* e) {
    if (!e->stream) return;
    AAudioStream_requestStop(e->stream);
    AAudioStream_close(e->stream);
    e->stream = nullptr;
}
void startAudio(Engine* e) {
    if (e->stream) return;
    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setSampleRate(b, 48000);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(b, audioCallback, e);
    AAudioStreamBuilder_setErrorCallback(b, audioError, e);
    if (AAudioStreamBuilder_openStream(b, &e->stream) == AAUDIO_OK) {
        AAudioStream_setBufferSizeInFrames(e->stream, AAudioStream_getFramesPerBurst(e->stream) * 2);
        AAudioStream_requestStart(e->stream);
    } else {
        e->stream = nullptr;
    }
    AAudioStreamBuilder_delete(b);
}

// ---------------- EGL
bool initDisplay(Engine* e) {
    if (e->display == EGL_NO_DISPLAY) {
        e->display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        eglInitialize(e->display, nullptr, nullptr);
        const EGLint attribs[] = {EGL_RENDERABLE_TYPE, 0x40 /* EGL_OPENGL_ES3_BIT */, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
                                  EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
        EGLint n = 0;
        eglChooseConfig(e->display, attribs, &e->config, 1, &n);
        if (n == 0) {
            const EGLint fallback[] = {EGL_RENDERABLE_TYPE, 0x40, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_DEPTH_SIZE, 16, EGL_NONE};
            eglChooseConfig(e->display, fallback, &e->config, 1, &n);
        }
        if (n == 0) return false;
    }
    if (e->context == EGL_NO_CONTEXT) {
        const EGLint ctx[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        e->context = eglCreateContext(e->display, e->config, EGL_NO_CONTEXT, ctx);
        if (e->context == EGL_NO_CONTEXT) return false;
    }
    e->surface = eglCreateWindowSurface(e->display, e->config, e->app->window, nullptr);
    if (e->surface == EGL_NO_SURFACE) return false;
    if (!eglMakeCurrent(e->display, e->surface, e->surface, e->context)) return false;
    eglQuerySurface(e->display, e->surface, EGL_WIDTH, &e->width);
    eglQuerySurface(e->display, e->surface, EGL_HEIGHT, &e->height);
    eglSwapInterval(e->display, 1);
    return true;
}
void termSurface(Engine* e) {
    if (e->display != EGL_NO_DISPLAY) {
        eglMakeCurrent(e->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (e->surface != EGL_NO_SURFACE) eglDestroySurface(e->display, e->surface);
    }
    e->surface = EGL_NO_SURFACE;
}

void handleCmd(android_app* app, int32_t cmd) {
    Engine* e = static_cast<Engine*>(app->userData);
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (app->window && initDisplay(e)) {
                if (!e->game) {
                    e->game = std::make_unique<App>(e->platform.get());
                    if (!e->game->init(e->width, e->height)) __android_log_print(ANDROID_LOG_ERROR, "wing", "init failed");
                    bool soak = false;
                    e->platform->withJava([&](JNIEnv* env, jobject act, jclass cls) {
                        jmethodID m = env->GetMethodID(cls, "soakMode", "()Z");
                        if (m) soak = env->CallBooleanMethod(act, m) != JNI_FALSE;
                    });
                    if (soak) e->game->setSoak(true);
                } else {
                    e->game->resize(e->width, e->height);
                }
                e->lastTime = now();
            }
            break;
        case APP_CMD_TERM_WINDOW:
            termSurface(e);
            break;
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONFIG_CHANGED:
            if (e->surface != EGL_NO_SURFACE) {
                eglQuerySurface(e->display, e->surface, EGL_WIDTH, &e->width);
                eglQuerySurface(e->display, e->surface, EGL_HEIGHT, &e->height);
                if (e->game) e->game->resize(e->width, e->height);
            }
            break;
        case APP_CMD_GAINED_FOCUS:
            e->focused = true;
            startAudio(e);
            e->lastTime = now();
            break;
        case APP_CMD_LOST_FOCUS:
            e->focused = false;
            if (e->game) e->game->pause();
            break;
        case APP_CMD_RESUME: e->resumed = true; break;
        case APP_CMD_PAUSE:
            e->resumed = false;
            if (e->game) e->game->pause();
            stopAudio(e);
            break;
        case APP_CMD_SAVE_STATE:
            if (e->game) e->game->pause();
            break;
        default: break;
    }
}

int32_t handleInput(android_app* app, AInputEvent* ev) {
    Engine* e = static_cast<Engine*>(app->userData);
    if (!e->game) return 0;
    if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_MOTION) {
        int32_t action = AMotionEvent_getAction(ev);
        int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
        size_t idx = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
        switch (masked) {
            case AMOTION_EVENT_ACTION_DOWN:
            case AMOTION_EVENT_ACTION_POINTER_DOWN:
                e->game->touchDown(AMotionEvent_getPointerId(ev, idx), AMotionEvent_getX(ev, idx), AMotionEvent_getY(ev, idx));
                break;
            case AMOTION_EVENT_ACTION_MOVE:
                for (size_t i = 0; i < AMotionEvent_getPointerCount(ev); ++i)
                    e->game->touchMove(AMotionEvent_getPointerId(ev, i), AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i));
                break;
            case AMOTION_EVENT_ACTION_UP:
            case AMOTION_EVENT_ACTION_POINTER_UP:
                e->game->touchUp(AMotionEvent_getPointerId(ev, idx), AMotionEvent_getX(ev, idx), AMotionEvent_getY(ev, idx));
                break;
            case AMOTION_EVENT_ACTION_CANCEL:
                for (size_t i = 0; i < AMotionEvent_getPointerCount(ev); ++i)
                    e->game->touchUp(AMotionEvent_getPointerId(ev, i), -1e6f, -1e6f);
                break;
            default: break;
        }
        return 1;
    }
    if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_KEY) {
        int32_t code = AKeyEvent_getKeyCode(ev);
        if (code == AKEYCODE_BACK) {
            if (AKeyEvent_getAction(ev) == AKEY_EVENT_ACTION_UP) e->game->back();
            return 1;
        }
    }
    return 0;
}

}  // namespace

void android_main(android_app* app) {
    Engine engine;
    engine.app = app;
    engine.platform = std::make_unique<AndroidPlatform>(app);
    app->userData = &engine;
    app->onAppCmd = handleCmd;
    app->onInputEvent = handleInput;
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);

    while (true) {
        int events;
        android_poll_source* source;
        bool animating = engine.focused && engine.surface != EGL_NO_SURFACE;
        int ident;
        while ((ident = ALooper_pollOnce(animating ? 0 : -1, nullptr, &events, reinterpret_cast<void**>(&source))) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested) {
                stopAudio(&engine);
                if (engine.game) {
                    engine.game->pause();
                    engine.game->shutdown();
                }
                termSurface(&engine);
                if (engine.context != EGL_NO_CONTEXT) eglDestroyContext(engine.display, engine.context);
                if (engine.display != EGL_NO_DISPLAY) eglTerminate(engine.display);
                return;
            }
            animating = engine.focused && engine.surface != EGL_NO_SURFACE;
        }
        if (engine.audioRestart.exchange(false)) {
            stopAudio(&engine);
            if (engine.focused) startAudio(&engine);
        }
        if (animating && engine.game) {
            double t = now();
            float dt = float(t - engine.lastTime);
            engine.lastTime = t;
            engine.game->frame(dt);
            if (!eglSwapBuffers(engine.display, engine.surface)) {
                EGLint err = eglGetError();
                if (err == EGL_BAD_SURFACE || err == EGL_BAD_NATIVE_WINDOW) {
                    termSurface(&engine);
                    if (app->window) initDisplay(&engine);
                }
            }
        }
    }
}
