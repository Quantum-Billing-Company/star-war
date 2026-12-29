// Desktop build (Linux/Windows) with SDL2 and OpenGL ES 3, for development,
// tests and the store and website screenshots. There is no camera here:
// keyboard play (arrows, Space, X, Z, C, V, B, Q, E) or pretend players.
//
// Screenshot mode:
//   wing_desktop --shot out.png [--size 1920x1080]
//                [--scene title|howto|select|select2|calibrate|play|versus|results|results2|pause|settings]
//                [--advance seconds] [--lang ar] [--ship saqr|noor|raad] [--ship2 ...]
#include <SDL2/SDL.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include "../../src/app.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../third_party/stb/stb_image_write.h"

using namespace ns;

class DesktopPlatform : public Platform {
public:
    std::string assets = "assets";
    std::string data = ".";
    bool quitRequested = false;
    std::vector<uint8_t> loadAsset(const char* path) override {
        std::ifstream f(assets + "/" + path, std::ios::binary);
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    std::string dataDir() override { return data; }
    void quit() override { quitRequested = true; }
};

static App* gApp = nullptr;
static void audioCallback(void*, Uint8* stream, int len) {
    int frames = len / int(2 * sizeof(float));
    if (gApp) gApp->audio().render(reinterpret_cast<float*>(stream), frames, 48000);
    else std::memset(stream, 0, size_t(len));
}

static void saveShot(const char* path, int w, int h) {
    std::vector<unsigned char> px(size_t(w) * h * 4), out(size_t(w) * h * 3);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int k = 0; k < 3; ++k) out[(size_t(y) * w + x) * 3 + k] = px[(size_t(h - 1 - y) * w + x) * 4 + k];
    std::string p(path);
    if (p.size() > 4 && p.substr(p.size() - 4) == ".jpg") stbi_write_jpg(path, w, h, 3, out.data(), 92);
    else stbi_write_png(path, w, h, 3, out.data(), w * 3);
    std::printf("saved %s\n", path);
}

static ShipKind parseShip(const std::string& s, ShipKind def) {
    if (s == "saqr") return ShipKind::Saqr;
    if (s == "noor") return ShipKind::Noor;
    if (s == "raad") return ShipKind::Raad;
    return def;
}

static int gameKey(SDL_Keycode k) {
    switch (k) {
        case SDLK_UP: return int(Key::Up);
        case SDLK_DOWN: return int(Key::Down);
        case SDLK_LEFT: return int(Key::Left);
        case SDLK_RIGHT: return int(Key::Right);
        case SDLK_RETURN: return int(Key::Enter);
        case SDLK_SPACE: return int(Key::Fire);
        case SDLK_x: return int(Key::Missiles);
        case SDLK_z: return int(Key::Sweep);
        case SDLK_c: return int(Key::Shield);
        case SDLK_v: return int(Key::Nova);
        case SDLK_b: return int(Key::Boost);
        case SDLK_q: return int(Key::RollLeft);
        case SDLK_e: return int(Key::RollRight);
        default: return -1;
    }
}

int main(int argc, char** argv) {
    int W = 1600, H = 900;
    const char* shot = nullptr;
    std::string scene = "title", lang, ship = "saqr", ship2 = "raad";
    float advance = 0;
    bool demo = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--shot") shot = argv[++i];
        else if (a == "--size") { std::string s = next(); std::sscanf(s.c_str(), "%dx%d", &W, &H); }
        else if (a == "--scene") scene = next();
        else if (a == "--advance") advance = float(std::atof(next().c_str()));
        else if (a == "--lang") lang = next();
        else if (a == "--ship") ship = next();
        else if (a == "--ship2") ship2 = next();
        else if (a == "--demo") demo = true;
    }
    if (SDL_Init(SDL_INIT_VIDEO | (shot ? 0 : SDL_INIT_AUDIO)) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    Uint32 flags = SDL_WINDOW_OPENGL | (shot ? 0 : SDL_WINDOW_RESIZABLE);
    SDL_Window* win = SDL_CreateWindow("Quantum Wing", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, flags);
    if (!win) { std::fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) { std::fprintf(stderr, "GL context: %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetSwapInterval(1);

    DesktopPlatform platform;
    if (const char* a = std::getenv("NS_ASSETS")) platform.assets = a;
    if (const char* d = std::getenv("NS_DATA")) platform.data = d;
    else if (const char* home = std::getenv("HOME")) {
        platform.data = std::string(home) + "/.quantum-wing";
        mkdir(platform.data.c_str(), 0755);
    }
    App app(&platform);
    if (!app.init(W, H)) { std::fprintf(stderr, "init failed\n"); return 1; }
    gApp = &app;
    if (const char* q = std::getenv("NS_QUALITY")) app.settings().quality = Quality(std::atoi(q));
    if (const char* c = std::getenv("NS_CURSOR")) {
        float x = 0, y = 0;
        std::sscanf(c, "%f,%f", &x, &y);
        app.debugCursor({x, y});
    }
    if (lang == "ar") app.settings().lang = Lang::Arabic;
    else if (!lang.empty()) app.settings().lang = Lang::English;
    setLanguage(app.settings().lang);
    app.debugShips(parseShip(ship, ShipKind::Saqr), parseShip(ship2, ShipKind::Raad));

    if (shot) {
        for (int i = 0; i < 4; ++i) app.frame(1.0f / 60);
        app.debugSetDemoBodies(true);
        if (scene == "title") {
            app.debugSetDemoBodies(false);
            app.debugAdvance(advance > 0 ? advance : 6.0f);
        } else if (scene == "howto") {
            app.debugScreen(Screen::HowTo);
            app.debugAdvance(advance > 0 ? advance : 1.3f);
        } else if (scene == "settings") {
            app.debugScreen(Screen::Settings);
            app.debugAdvance(2.0f);
        } else if (scene == "select" || scene == "select2") {
            app.debugSelect(scene == "select2" ? 2 : 1);
            app.debugAdvance(advance > 0 ? advance : 1.0f);
        } else if (scene == "calibrate") {
            app.debugCalibrate(1);
            app.debugAdvance(advance > 0 ? advance : 0.6f);
        } else {
            int players = (scene == "versus" || scene == "results2") ? 2 : 1;
            app.debugPlay(players, true);
            app.debugAdvance(advance > 0 ? advance : 20.0f);
            if (scene == "results" || scene == "results2") {
                app.debugEndGame();
                app.debugAdvance(1.5f);
            }
            if (scene == "pause") app.debugScreen(Screen::Pause);
        }
        int frames = std::getenv("NS_FRAMES") ? std::atoi(std::getenv("NS_FRAMES")) : 2;
        for (int i = 0; i < frames; ++i) app.frame(1.0f / 60);
        saveShot(shot, W, H);
        app.shutdown();
        SDL_Quit();
        return 0;
    }

    SDL_AudioSpec want{}, have{};
    want.freq = 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 512;
    want.callback = audioCallback;
    SDL_AudioDeviceID dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (dev) SDL_PauseAudioDevice(dev, 0);
    if (demo) app.debugSetDemoBodies(true);

    Uint64 last = SDL_GetPerformanceCounter();
    bool running = true;
    int shotIndex = 0;
    while (running && !platform.quitRequested) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_QUIT: running = false; break;
                case SDL_WINDOWEVENT:
                    if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) { W = e.window.data1; H = e.window.data2; app.resize(W, H); }
                    break;
                case SDL_KEYDOWN:
                    if (e.key.repeat) break;
                    if (e.key.keysym.sym == SDLK_ESCAPE) app.back();
                    else if (e.key.keysym.sym == SDLK_F12) {
                        std::string p = "screenshot" + std::to_string(shotIndex++) + ".png";
                        saveShot(p.c_str(), W, H);
                    } else if (int k = gameKey(e.key.keysym.sym); k >= 0) app.key(Key(k), true);
                    break;
                case SDL_KEYUP:
                    if (int k = gameKey(e.key.keysym.sym); k >= 0) app.key(Key(k), false);
                    break;
                case SDL_MOUSEBUTTONDOWN: app.touchDown(0, float(e.button.x), float(e.button.y)); break;
                case SDL_MOUSEMOTION:
                    if (e.motion.state) app.touchMove(0, float(e.motion.x), float(e.motion.y));
                    break;
                case SDL_MOUSEBUTTONUP: app.touchUp(0, float(e.button.x), float(e.button.y)); break;
                default: break;
            }
        }
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = float(double(now - last) / double(SDL_GetPerformanceFrequency()));
        last = now;
        app.frame(dt);
        SDL_GL_SwapWindow(win);
    }
    if (dev) SDL_CloseAudioDevice(dev);
    gApp = nullptr;
    app.shutdown();
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
