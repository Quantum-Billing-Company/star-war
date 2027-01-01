// Quantum Wing for Windows and Linux: SDL3 for the window, sound and webcam,
// OpenGL 3.3, and the tracker in tracker.cpp for the body and face.
//
//   quantum-wing [--windowed] [--demo]
//     --windowed  start in a window instead of full screen (F11 switches)
//     --demo      no webcam: a pretend player whose right hand follows the mouse
//   Developer checks: --shot out.png [--frames n] [--image picture.png]
//     --image feeds one picture to the tracker instead of the webcam.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <glad/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include "../../src/app.h"
#include "../../src/game/demo.h"
#include "tracker.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../third_party/stb/stb_image_write.h"
#define STB_IMAGE_IMPLEMENTATION
#include "../../third_party/stb/stb_image.h"

using namespace ns;

namespace {

std::vector<uint8_t> readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

class PcPlatform : public Platform {
public:
    std::vector<std::string> roots;
    std::string data;
    bool quitRequested = false;
    Tracker* tracker = nullptr;
    int wantBodies = 0;
    bool denied = false;
    bool retry = false;

    std::vector<uint8_t> loadAsset(const char* path) override {
        for (const auto& r : roots) {
            std::vector<uint8_t> b = readFile(r + path);
            if (!b.empty()) return b;
        }
        return {};
    }
    std::string dataDir() override { return data; }
    void quit() override { quitRequested = true; }
    void setTracking(int maxBodies, bool wantFaces, bool accurate) override {
        wantBodies = maxBodies;
        // developer checks: NS_TRACK=bodies,faces overrides what the game asks for
        if (const char* o = SDL_getenv("NS_TRACK")) {
            int b = 1, f = 0;
            std::sscanf(o, "%d,%d", &b, &f);
            maxBodies = b;
            wantFaces = f != 0;
        }
        if (tracker) tracker->setTracking(maxBodies, wantFaces, accurate);
    }
    bool cameraPermission() override { return !denied; }
    void requestCameraPermission() override {
        denied = false;
        retry = true;
    }
    std::string platformName() override { return "pc"; }
};

App* gApp = nullptr;

int gameKey(SDL_Keycode k) {
    switch (k) {
        case SDLK_UP: case SDLK_W: return int(Key::Up);
        case SDLK_DOWN: case SDLK_S: return int(Key::Down);
        case SDLK_LEFT: case SDLK_A: return int(Key::Left);
        case SDLK_RIGHT: case SDLK_D: return int(Key::Right);
        case SDLK_RETURN: return int(Key::Enter);
        case SDLK_SPACE: return int(Key::Fire);
        case SDLK_X: return int(Key::Missiles);
        case SDLK_Z: return int(Key::Sweep);
        case SDLK_C: return int(Key::Shield);
        case SDLK_V: return int(Key::Nova);
        case SDLK_B: return int(Key::Boost);
        case SDLK_Q: return int(Key::RollLeft);
        case SDLK_E: return int(Key::RollRight);
        default: return -1;
    }
}

void SDLCALL audioCallback(void*, SDL_AudioStream* stream, int additional, int) {
    static std::vector<float> buf;
    int frames = additional / int(2 * sizeof(float));
    if (frames <= 0) return;
    buf.resize(size_t(frames) * 2);
    if (gApp) gApp->audio().render(buf.data(), frames, 48000);
    else std::fill(buf.begin(), buf.end(), 0.0f);
    SDL_PutAudioStreamData(stream, buf.data(), int(buf.size() * sizeof(float)));
}

void saveShot(const std::string& path, int w, int h) {
    std::vector<unsigned char> px(size_t(w) * h * 4), out(size_t(w) * h * 3);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int k = 0; k < 3; ++k) out[(size_t(y) * w + x) * 3 + k] = px[(size_t(h - 1 - y) * w + x) * 4 + k];
    stbi_write_png(path.c_str(), w, h, 3, out.data(), w * 3);
    SDL_Log("saved %s", path.c_str());
}

// No webcam (--demo): a pretend player who leans toward the mouse and
// crouches when it goes down; a held mouse button punches.
void pushMouseBody(float mx, float my, int W, int H, float t, bool punch) {
    PoseIntent in;
    in.lean = clampf((mx / std::max(1, W) - 0.5f) * 2.2f, -1, 1);
    in.crouch = clampf((my / std::max(1, H) - 0.45f) * 2.0f, 0, 1);
    in.punch[1] = punch ? 1.0f : 0.0f;
    BodyFrame b = makePose(in, 0.5f, t);
    const float ia = 4.0f / 3.0f;
    VisionFeed& f = visionFeed();
    std::lock_guard<std::mutex> lk(f.m);
    f.bodies = {b};
    f.bodyTime = t;
    f.bodySerial++;
    f.cameraRunning = true;
    f.imageAspect = ia;
}

// The webcam: opened while the game wants bodies, closed a little after.
struct Webcam {
    SDL_Camera* cam = nullptr;
    bool running = false;
    std::vector<uint8_t> frame;
    int w = 0, h = 0;

    bool open() {
        int n = 0;
        SDL_CameraID* ids = SDL_GetCameras(&n);
        if (!ids || n == 0) {
            SDL_free(ids);
            return false;
        }
        // a front camera if there is one, else the first
        SDL_CameraID id = ids[0];
        for (int i = 0; i < n; ++i)
            if (SDL_GetCameraPosition(ids[i]) == SDL_CAMERA_POSITION_FRONT_FACING) id = ids[i];
        SDL_free(ids);
        // a format SDL can convert (not MJPEG), close to 640 x 480 and at least 15 fps
        int nf = 0;
        SDL_CameraSpec** specs = SDL_GetCameraSupportedFormats(id, &nf);
        const SDL_CameraSpec* best = nullptr;
        float bestScore = 1e9f;
        for (int i = 0; i < nf; ++i) {
            const SDL_CameraSpec* s = specs[i];
            if (s->format == SDL_PIXELFORMAT_MJPG || s->format == SDL_PIXELFORMAT_UNKNOWN) continue;
            float fps = s->framerate_denominator ? float(s->framerate_numerator) / float(s->framerate_denominator) : 30.0f;
            float score = std::fabs(float(s->width) - 640.0f) + (fps < 15 ? 1000.0f : 0.0f) + (fps < 24 ? 200.0f : 0.0f);
            if (score < bestScore) { bestScore = score; best = s; }
        }
        SDL_CameraSpec chosen{};
        if (best) chosen = *best;
        SDL_free(specs);
        cam = SDL_OpenCamera(id, best ? &chosen : nullptr);
        return cam != nullptr;
    }
    void close() {
        if (cam) SDL_CloseCamera(cam);
        cam = nullptr;
        running = false;
    }
    // Takes the newest frame, mirrored like a selfie and at most 640 wide.
    bool grab() {
        if (!cam || SDL_GetCameraPermissionState(cam) != SDL_CAMERA_PERMISSION_STATE_APPROVED) return false;
        Uint64 ts = 0;
        SDL_Surface* f = SDL_AcquireCameraFrame(cam, &ts);
        if (!f) return false;
        SDL_Surface* rgba = SDL_ConvertSurface(f, SDL_PIXELFORMAT_RGBA32);
        SDL_ReleaseCameraFrame(cam, f);
        if (!rgba) return false;
        int sw = rgba->w, sh = rgba->h;
        float k = std::min(1.0f, 640.0f / float(sw));
        w = std::max(1, int(sw * k));
        h = std::max(1, int(sh * k));
        frame.resize(size_t(w) * h * 4);
        const uint8_t* src = static_cast<const uint8_t*>(rgba->pixels);
        for (int y = 0; y < h; ++y) {
            const uint8_t* row = src + size_t(std::min(sh - 1, int((y + 0.5f) / k))) * size_t(rgba->pitch);
            uint8_t* o = frame.data() + size_t(y) * w * 4;
            for (int x = 0; x < w; ++x) {
                int sx = std::min(sw - 1, int((w - 1 - x + 0.5f) / k));
                std::memcpy(o + x * 4, row + sx * 4, 4);
                o[x * 4 + 3] = 255;
            }
        }
        SDL_DestroySurface(rgba);
        running = true;
        return true;
    }
};

void publishImage(const std::vector<uint8_t>& px, int w, int h) {
    VisionFeed& f = visionFeed();
    std::lock_guard<std::mutex> lk(f.m);
    f.image.w = w;
    f.image.h = h;
    f.image.rgba = px;
    f.image.serial++;
    f.imageAspect = float(w) / float(h);
    f.cameraRunning = true;
}

void setCameraState(bool running, bool denied) {
    VisionFeed& f = visionFeed();
    std::lock_guard<std::mutex> lk(f.m);
    f.cameraRunning = running;
    f.cameraDenied = denied;
}

}  // namespace

int main(int argc, char** argv) {
    bool windowed = false, demo = false;
    std::string shot, image;
    int shotFrames = 120;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--windowed") windowed = true;
        else if (a == "--demo") demo = true;
        else if (a == "--shot" && i + 1 < argc) { shot = argv[++i]; windowed = true; }
        else if (a == "--frames" && i + 1 < argc) shotFrames = std::atoi(argv[++i]);
        else if (a == "--image" && i + 1 < argc) image = argv[++i];
    }
    SDL_SetAppMetadata("Quantum Wing", "1.0.1", "com.quantumbilling.wing");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_CAMERA)) {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Quantum Wing", SDL_GetError(), nullptr);
            return 1;
        }
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (!windowed) flags |= SDL_WINDOW_FULLSCREEN;
    int startW = shot.empty() ? 1280 : 1600, startH = shot.empty() ? 720 : 900;
    SDL_Window* win = SDL_CreateWindow("Quantum Wing", startW, startH, flags);
    if (!win) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Quantum Wing", SDL_GetError(), nullptr);
        return 1;
    }
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx || !gladLoadGL(reinterpret_cast<GLADloadfunc>(SDL_GL_GetProcAddress))) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Quantum Wing",
                                 "This computer's graphics driver does not support OpenGL 3.3. Please update the graphics driver.", win);
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    // one vertex array for the whole game: OpenGL core needs one bound
    GLuint vao = 0;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    PcPlatform platform;
    if (const char* a = SDL_getenv("NS_ASSETS")) platform.roots.push_back(std::string(a) + "/");
    std::string base = SDL_GetBasePath() ? SDL_GetBasePath() : "";
    for (const char* up : {"", "../", "../../", "../share/quantum-wing/"})
        for (const char* dir : {"assets/", "assets-pc/"}) platform.roots.push_back(base + up + dir);
    platform.roots.push_back("assets/");
    platform.roots.push_back("assets-pc/");
    if (char* pref = SDL_GetPrefPath("Quantum Billing", "Quantum Wing")) {
        platform.data = pref;
        SDL_free(pref);
        if (!platform.data.empty() && (platform.data.back() == '/' || platform.data.back() == '\\')) platform.data.pop_back();
    } else {
        platform.data = ".";
    }

    Tracker tracker;
    bool tracking = !demo && tracker.init(platform.loadAsset("models/pose_lite.onnx"), platform.loadAsset("models/pose_full.onnx"),
                                          platform.loadAsset("models/face_mesh.onnx"));
    if (tracking) platform.tracker = &tracker;
    else if (!demo) SDL_Log("the body tracker could not start; is the models folder next to the game?");

    int W = 0, H = 0;
    SDL_GetWindowSizeInPixels(win, &W, &H);
    App app(&platform);
    if (!app.init(W, H)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Quantum Wing", "The game files are missing. Please install the game again.", win);
        return 1;
    }
    gApp = &app;

    SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 48000};
    SDL_AudioStream* audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audioCallback, nullptr);
    if (audio) SDL_ResumeAudioStreamDevice(audio);

    // a still picture in place of the webcam (developer check)
    std::vector<uint8_t> still;
    int stillW = 0, stillH = 0;
    if (!image.empty()) {
        int n = 0;
        std::vector<uint8_t> bytes = readFile(image);
        unsigned char* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), int(bytes.size()), &stillW, &stillH, &n, 4);
        if (px) {
            still.assign(px, px + size_t(stillW) * stillH * 4);
            stbi_image_free(px);
        }
    }

    Webcam webcam;
    float idle = 0, retryTimer = 0;
    Uint64 last = SDL_GetPerformanceCounter();
    float mx = W * 0.6f, my = H * 0.4f, t = 0, bodyTimer = 0;
    int shotIndex = 0, frameCount = 0;
    bool running = true;
    bool mouseDown = false;
    auto density = [&]() { return SDL_GetWindowPixelDensity(win); };
    while (running && !platform.quitRequested) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_EVENT_QUIT: running = false; break;
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                    W = e.window.data1;
                    H = e.window.data2;
                    app.resize(W, H);
                    break;
                case SDL_EVENT_WINDOW_FOCUS_LOST: app.pause(); break;
                case SDL_EVENT_KEY_DOWN:
                    if (e.key.repeat) break;
                    if (e.key.key == SDLK_ESCAPE || e.key.key == SDLK_AC_BACK) app.back();
                    else if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT)))
                        SDL_SetWindowFullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN));
                    else if (e.key.key == SDLK_F12) saveShot("quantum-wing-" + std::to_string(shotIndex++) + ".png", W, H);
                    else if (int k = gameKey(e.key.key); k >= 0) app.key(Key(k), true);
                    break;
                case SDL_EVENT_KEY_UP:
                    if (int k = gameKey(e.key.key); k >= 0) app.key(Key(k), false);
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    mouseDown = true;
                    app.touchDown(0, e.button.x * density(), e.button.y * density());
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                    mx = e.motion.x * density();
                    my = e.motion.y * density();
                    if (e.motion.state) app.touchMove(0, mx, my);
                    break;
                case SDL_EVENT_MOUSE_BUTTON_UP: mouseDown = false; app.touchUp(0, e.button.x * density(), e.button.y * density()); break;
                case SDL_EVENT_FINGER_DOWN: app.touchDown(int(e.tfinger.fingerID % 1000) + 1, e.tfinger.x * W, e.tfinger.y * H); break;
                case SDL_EVENT_FINGER_MOTION: app.touchMove(int(e.tfinger.fingerID % 1000) + 1, e.tfinger.x * W, e.tfinger.y * H); break;
                case SDL_EVENT_FINGER_UP: app.touchUp(int(e.tfinger.fingerID % 1000) + 1, e.tfinger.x * W, e.tfinger.y * H); break;
                case SDL_EVENT_CAMERA_DEVICE_DENIED:
                    platform.denied = true;
                    webcam.close();
                    setCameraState(false, true);
                    break;
                case SDL_EVENT_CAMERA_DEVICE_REMOVED:
                    if (webcam.cam && SDL_GetCameraID(webcam.cam) == e.cdevice.which) {
                        webcam.close();
                        setCameraState(false, false);
                    }
                    break;
                default: break;
            }
        }
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = float(double(now - last) / double(SDL_GetPerformanceFrequency()));
        last = now;
        t += dt;

        if (demo) {
            bodyTimer += dt;
            if (bodyTimer > 1.0f / 30) {
                bodyTimer = 0;
                pushMouseBody(mx, my, W, H, t, mouseDown);
            }
        } else if (!still.empty()) {
            bodyTimer += dt;
            if (bodyTimer > 1.0f / 15) {
                bodyTimer = 0;
                publishImage(still, stillW, stillH);
                if (tracking) tracker.submit(still.data(), stillW, stillH, double(t));
            }
        } else {
            bool want = platform.wantBodies > 0;
            if (want) idle = 0;
            else idle += dt;
            retryTimer = std::max(0.0f, retryTimer - dt);
            if (want && !webcam.cam && !platform.denied && (retryTimer <= 0 || platform.retry)) {
                platform.retry = false;
                retryTimer = 2.0f;
                if (!webcam.open()) {
                    // no webcam, or another app holds it: the game says so and lets the player try again
                    platform.denied = true;
                    setCameraState(false, true);
                }
            }
            if (webcam.cam && idle > 3.0f) {
                webcam.close();
                setCameraState(false, false);
            }
            if (webcam.grab()) {
                publishImage(webcam.frame, webcam.w, webcam.h);
                if (tracking) tracker.submit(webcam.frame.data(), webcam.w, webcam.h, double(SDL_GetTicksNS()) * 1e-9);
            }
        }
        app.frame(dt);
        if (!shot.empty() && ++frameCount >= shotFrames) {
            if (!still.empty()) {
                // report what the tracker found in the picture, in shot.txt
                VisionFeed& f = visionFeed();
                std::lock_guard<std::mutex> lk(f.m);
                std::string rep = "bodies " + std::to_string(f.bodies.size()) + " faces " + std::to_string(f.faces.size()) + "\n";
                char line[256];
                for (const auto& b : f.bodies) {
                    std::snprintf(line, sizeof(line), "nose %.3f %.3f wrists %.3f %.3f / %.3f %.3f ankles %.3f %.3f / %.3f %.3f\n", b.lm[Nose].x,
                                  b.lm[Nose].y, b.lm[LeftWrist].x, b.lm[LeftWrist].y, b.lm[RightWrist].x, b.lm[RightWrist].y,
                                  b.lm[LeftAnkle].x, b.lm[LeftAnkle].y, b.lm[RightAnkle].x, b.lm[RightAnkle].y);
                    rep += line;
                }
                for (const auto& fc : f.faces)
                    if (fc.pts.size() > 263) {
                        std::snprintf(line, sizeof(line), "face nose %.3f %.3f eyes %.3f %.3f / %.3f %.3f\n", fc.pts[1].x, fc.pts[1].y, fc.pts[33].x,
                                      fc.pts[33].y, fc.pts[263].x, fc.pts[263].y);
                        rep += line;
                    }
                SDL_Log("%s", rep.c_str());
                std::ofstream(shot + ".txt") << rep;
            }
            saveShot(shot, W, H);
            running = false;
        }
        SDL_GL_SwapWindow(win);
    }
    if (audio) SDL_DestroyAudioStream(audio);
    gApp = nullptr;
    tracker.shutdown();
    webcam.close();
    app.shutdown();
    glDeleteVertexArrays(1, &vao);
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
