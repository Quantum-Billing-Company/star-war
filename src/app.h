// The whole application: menus worked by hand pointers, ship choice,
// calibration, the game screens, settings and records.
#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "audio/audio.h"
#include "core/body.h"
#include "core/platform.h"
#include "game/demo.h"
#include "game/pilot.h"
#include "game/space.h"
#include "game/tracking.h"
#include "render/renderer.h"
#include "ui/strings.h"
#include "ui/ui.h"

namespace ns {

enum class Screen : int { Loading = 0, Title, Camera, HowTo, Select, Calibrate, Play, Pause, Results, Settings };

struct Settings {
    Lang lang = Lang::English;
    float volume = 0.8f;
    bool music = true;
    bool vibration = true;
    bool accurate = false;
    Quality quality = Quality::Auto;
};

struct Records {
    int solo = 0, team = 0;
};

class App {
public:
    explicit App(Platform* p) : platform_(p) {}
    bool init(int w, int h);
    void shutdown();
    void resize(int w, int h);
    void frame(float dt);
    void pause();
    Audio& audio() { return audio_; }

    void touchDown(int id, float x, float y);
    void touchMove(int id, float x, float y);
    void touchUp(int id, float x, float y);
    void key(Key k, bool down);
    void back();

    // Desktop and screenshot helpers.
    void debugPlay(int players, bool demoBodies);  // straight into a game
    void debugSelect(int players);
    void debugCalibrate(int players);
    void debugScreen(Screen s) { screen_ = s; }
    // Test runs: switch between the menu and two-player demo games by itself.
    void setSoak(bool on) { soak_ = on; soakT_ = 0; }
    void debugAdvance(float seconds, float step = 1.0f / 60);
    void debugSetDemoBodies(bool on) { demoBodies_ = on; }
    void debugEndGame() { endGame(); }
    void debugCursor(vec2 screenPos) { debugCursor_ = true; debugCursorPos_ = screenPos; }
    void debugShips(ShipKind a, ShipKind b) { kinds_[0] = a; kinds_[1] = b; }
    Space& space() { return space_; }
    Screen screen() const { return screen_; }
    Settings& settings() { return settings_; }

private:
    struct Touch { int id; vec2 start, pos; float time; };
    struct HandCursor {
        bool active = false;
        int owner = 0;
        vec2 pos;
        float progress = 0;
        float since = 0;
        float trailT[12] = {0}, trailX[12] = {0};
        int trailN = 0;
        OneEuro fx, fy;   // steadies the pointer; the game's own body input is not filtered here
    };
    // Slowly followed shoulder and hip reference for one player's pointer box, so
    // small shoulder jitter doesn't shake the whole box.
    struct CursorFrame {
        bool init = false;
        float sw = 0, midX = 0, shY = 0, hipY = 0, lsx = 0, rsx = 0;
    };

    void loadSettings();
    void saveSettings();
    void pumpVision(float dt);
    void demoBodies(float dt, int players, bool title);
    void mergeInput(int i, const PilotInput& in);
    PilotInput keyboardInput(float dt);
    void startSelect(int players);
    void startCalibrate();
    void beginGame();
    void endGame();
    void handleEvents();
    void updateCursors(float dt);
    int takeSwipe(int owner);
    void click();
    vec3 accent(int player) const;

    // drawing
    void drawScene();
    void drawTitle();
    void drawCameraNeeded();
    void drawHowTo();
    void drawSelect();
    void drawCalibrate();
    void drawHud();
    void drawPause();
    void drawResults();
    void drawSettings();
    void drawCursors();
    void drawHandIcon(float x, float y, float size, vec4 c);
    void drawFigure(const BodyFrame& b, float x, float y, float w, float h, vec4 c, float width);
    void drawStageFigure(const StageBody& b, float x, float y, float w, float h, vec4 c, float width);
    void drawBar(float x, float y, float w, float h, float frac, vec4 c, const std::string& label);
    bool button(const std::string& label, float x, float y, float w, float h, bool primary = false);
    bool tapped(float x, float y, float w, float h);

    Platform* platform_;
    Renderer renderer_;
    Ui ui_;
    Audio audio_;
    Space space_;
    BodyTracker tracker_, demoTracker_;
    Pilot pilots_[kMaxPlayers], demoPilots_[kMaxPlayers];
    DemoBrain brains_[kMaxPlayers];
    PilotInput pending_[kMaxPlayers];
    Settings settings_;
    Records records_;
    Screen screen_ = Screen::Loading;
    Screen afterSettings_ = Screen::Title;
    int players_ = 1;
    ShipKind kinds_[kMaxPlayers] = {ShipKind::Saqr, ShipKind::Noor};
    bool ready_[kMaxPlayers] = {false, false};
    float calibDone_ = 0;
    int w_ = 1, h_ = 1;
    float time_ = 0;
    int loadStep_ = 0;
    bool pc_ = false;
    bool demoBodies_ = false;
    float demoTime_ = 0, demoFeed_ = 0;
    std::vector<BodyFrame> lastDemo_;
    uint32_t lastBodySerial_ = 0;
    std::vector<BodyFrame> bodies_;
    double bodyTime_ = 0;
    float cameraAspect_ = 4.0f / 3.0f;
    bool cameraRunning_ = false, cameraDenied_ = false;
    float bodyAge_ = 10;
    std::vector<Touch> touches_;
    std::vector<vec2> taps_;
    bool keyPressed_[int(Key::Count)] = {false};
    bool keyDown_[int(Key::Count)] = {false};
    float keyIdle_ = 99;
    vec2 keySteer_;
    HandCursor cursors_[kMaxPlayers * 2];
    CursorFrame cursorFrames_[kMaxPlayers];
    std::unordered_map<uint32_t, float> hover_;
    std::unordered_map<uint32_t, bool> hoverSeen_;
    float pressCooldown_ = 0;
    int buttonOwner_ = -1;
    int swipe_[kMaxPlayers] = {0, 0};
    float swipeCooldown_[kMaxPlayers] = {0, 0};
    bool soak_ = false;
    float soakT_ = 0;
    bool debugCursor_ = false;
    vec2 debugCursorPos_;
    float pauseHold_ = 0;
    float resultsTime_ = 0, handsUpAll_ = 0;
    bool newRecord_ = false;
    float camX_ = 0, camY_ = 0, camRoll_ = 0;
    float bannerWave_ = 0;
};

}  // namespace ns
