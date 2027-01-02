#include "app.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace ns {

namespace {
const vec4 kWhite(1, 1, 1, 1);
const vec4 kSoft(0.82f, 0.88f, 1.0f, 0.85f);
const vec4 kGold(1.0f, 0.72f, 0.2f, 1);
const vec4 kCyan(0.35f, 0.8f, 1.0f, 1);
const vec4 kPink(1.0f, 0.3f, 0.6f, 1);
const vec4 kGreen(0.4f, 0.9f, 0.5f, 1);
const vec4 kPanel(0.03f, 0.05f, 0.11f, 0.74f);
const vec4 kEdge(0.35f, 0.75f, 1.0f, 0.45f);

}  // namespace

// ---------------------------------------------------------------- lifecycle
bool App::init(int w, int h) {
    pc_ = platform_->platformName() == "pc";
    w_ = std::max(1, w);
    h_ = std::max(1, h);
    if (!renderer_.init()) { logInfo("renderer init failed"); return false; }
    loadSettings();
    renderer_.resize(w_, h_);
    renderer_.setQuality(settings_.quality);
    if (!ui_.init(platform_->loadAsset("fonts/GameFont.ttf"))) { logInfo("ui init failed"); return false; }
    setLanguage(settings_.lang);
    audio_.setMasterVolume(settings_.volume);
    tracker_.setStage(float(w_) / h_, cameraAspect_);
    demoTracker_.setStage(float(w_) / h_, 4.0f / 3.0f);
    return true;
}

void App::shutdown() {
    renderer_.shutdown();
    ui_.shutdown();
}

void App::resize(int w, int h) {
    w_ = std::max(1, w);
    h_ = std::max(1, h);
    renderer_.resize(w_, h_);
    tracker_.setStage(float(w_) / h_, cameraAspect_);
    demoTracker_.setStage(float(w_) / h_, 4.0f / 3.0f);
}

void App::pause() {
    if (screen_ == Screen::Play) screen_ = Screen::Pause;
    audio_.setMusic(false);
}

void App::loadSettings() {
    std::ifstream f(platform_->dataDir() + "/wing-settings.txt");
    std::string k;
    float v;
    while (f >> k >> v) {
        if (k == "lang") settings_.lang = Lang(int(v));
        else if (k == "volume") settings_.volume = v;
        else if (k == "music") settings_.music = v != 0;
        else if (k == "vibration") settings_.vibration = v != 0;
        else if (k == "accurate") settings_.accurate = v != 0;
        else if (k == "quality") settings_.quality = Quality(int(v));
        else if (k == "bestSolo") records_.solo = int(v);
        else if (k == "bestTeam") records_.team = int(v);
    }
}

void App::saveSettings() {
    std::ofstream f(platform_->dataDir() + "/wing-settings.txt");
    f << "lang " << int(settings_.lang) << "\nvolume " << settings_.volume << "\nmusic " << int(settings_.music) << "\nvibration "
      << int(settings_.vibration) << "\naccurate " << int(settings_.accurate) << "\nquality " << int(settings_.quality) << "\nbestSolo "
      << records_.solo << "\nbestTeam " << records_.team << "\n";
}

void App::click() { audio_.play(Sfx::Click, 0.6f); }

vec3 App::accent(int player) const { return player == 0 ? vec3(1.0f, 0.62f, 0.12f) : vec3(0.15f, 0.7f, 0.95f); }

// ---------------------------------------------------------------- input
void App::touchDown(int id, float x, float y) { touches_.push_back({id, {x, y}, {x, y}, time_}); }
void App::touchMove(int id, float x, float y) {
    for (auto& t : touches_)
        if (t.id == id) t.pos = {x, y};
}
void App::touchUp(int id, float x, float y) {
    for (size_t i = 0; i < touches_.size(); ++i) {
        if (touches_[i].id != id) continue;
        Touch t = touches_[i];
        touches_.erase(touches_.begin() + long(i));
        if (x > -1e5f && length(t.start - vec2(x, y)) < 40 * ui_.unit() + 20 && time_ - t.time < 1.2f) taps_.push_back({x, y});
        return;
    }
}
void App::key(Key k, bool down) {
    if (down && !keyDown_[int(k)]) keyPressed_[int(k)] = true;
    keyDown_[int(k)] = down;
    if (k >= Key::Fire || k <= Key::Right) keyIdle_ = 0;
}
void App::back() {
    click();
    switch (screen_) {
        case Screen::Play: screen_ = Screen::Pause; audio_.setMusic(false); break;
        case Screen::Pause: screen_ = Screen::Play; audio_.setMusic(settings_.music); break;
        case Screen::Settings: saveSettings(); screen_ = afterSettings_; break;
        case Screen::Title: platform_->quit(); break;
        default: screen_ = Screen::Title; space_.stop(); break;
    }
}

bool App::tapped(float x, float y, float w, float h) {
    for (auto it = taps_.begin(); it != taps_.end(); ++it) {
        if (it->x >= x && it->x <= x + w && it->y >= y && it->y <= y + h) {
            taps_.erase(it);
            return true;
        }
    }
    return false;
}

// A button that reacts to a tap, a click or a hand held over it for a second.
bool App::button(const std::string& label, float x, float y, float w, float h, bool primary) {
    float u = ui_.unit();
    uint32_t id = 2166136261u;
    for (char c : label) id = (id ^ uint8_t(c)) * 16777619u;
    id ^= uint32_t(int(x / 4)) * 73856093u ^ uint32_t(int(y / 4)) * 19349663u ^ uint32_t(screen_) * 83492791u;
    bool hovered = false;
    float prog = 0;
    auto it = hover_.find(id);
    if (it != hover_.end()) prog = it->second;
    // Once a hand is holding a button, let the pointer wander a little outside it
    // without losing the hold, so a slightly shaky hand still gets there.
    float m = prog > 0 ? std::min(18 * u, h * 0.35f) : 0.0f;
    for (auto& c : cursors_) {
        if (!c.active || (buttonOwner_ >= 0 && c.owner != buttonOwner_)) continue;
        if (c.pos.x >= x - m && c.pos.x <= x + w + m && c.pos.y >= y - m && c.pos.y <= y + h + m) {
            hovered = true;
            c.progress = std::max(c.progress, prog);
        }
    }
    if (hovered) hoverSeen_[id] = true;
    vec4 fill = primary ? vec4(0.85f, 0.5f, 0.1f, 0.92f) : vec4(0.08f, 0.12f, 0.22f, 0.85f);
    if (hovered) fill = primary ? vec4(1.0f, 0.62f, 0.18f, 0.96f) : vec4(0.14f, 0.22f, 0.36f, 0.92f);
    ui_.panel(x, y, w, h, h * 0.3f, fill);
    ui_.panel(x + 1.5f * u, y + 1.5f * u, w - 3 * u, h * 0.45f, h * 0.28f, vec4(1, 1, 1, primary ? 0.12f : 0.05f));
    if (hovered && prog > 0) ui_.panel(x, y + h - 5 * u, w * prog, 5 * u, 2.5f * u, kCyan);
    ui_.text(label, x + w * 0.5f, y + h * 0.5f, std::min(h * 0.42f, 28 * u), kWhite, Align::Center);
    if (hovered && prog >= 1.0f && pressCooldown_ <= 0) {
        hover_.clear();
        hoverSeen_.clear();
        pressCooldown_ = 0.8f;
        click();
        if (settings_.vibration) platform_->vibrate(20, 0.4f);
        return true;
    }
    if (tapped(x, y, w, h)) {
        click();
        return true;
    }
    return false;
}

// Each raised hand moves a pointer inside a box beside its shoulder that maps
// to the whole screen, so every button can be reached without walking.
void App::updateCursors(float dt) {
    pressCooldown_ = std::max(0.0f, pressCooldown_ - dt);
    for (float& c : swipeCooldown_) c = std::max(0.0f, c - dt);
    bool menu = screen_ != Screen::Play && screen_ != Screen::Loading && screen_ != Screen::Calibrate;
    bool live = menu && !demoBodies_ && bodyAge_ < 0.6f && (cameraRunning_ || !bodies_.empty());
    bool seen[kMaxPlayers * 2] = {false};
    if (live) {
        float ia = cameraAspect_;
        int want = (screen_ == Screen::Select || screen_ == Screen::Pause || screen_ == Screen::Results) ? players_ : 1;
        std::vector<int> order;
        for (size_t i = 0; i < bodies_.size(); ++i) order.push_back(int(i));
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            auto sw = [&](int k) { return std::fabs(bodies_[size_t(k)].lm[LeftShoulder].x - bodies_[size_t(k)].lm[RightShoulder].x); };
            return sw(a) > sw(b);
        });
        if (int(order.size()) > want) order.resize(size_t(want));
        std::vector<std::pair<int, int>> use;
        auto hipX = [&](int k) { return (bodies_[size_t(k)].lm[LeftHip].x + bodies_[size_t(k)].lm[RightHip].x) * 0.5f; };
        if (want == 2 && order.size() == 2) {
            if (hipX(order[0]) > hipX(order[1])) std::swap(order[0], order[1]);
            use = {{order[0], 0}, {order[1], 1}};
        } else if (want == 2 && order.size() == 1) {
            use = {{order[0], hipX(order[0]) < 0.5f ? 0 : 1}};
        } else if (!order.empty()) {
            use = {{order[0], 0}};
        }
        for (auto [bi, owner] : use) {
            const BodyFrame& b = bodies_[size_t(bi)];
            const Landmark &ls = b.lm[LeftShoulder], &rs = b.lm[RightShoulder];
            // The pointer box hangs off the shoulders. Follow them slowly: the
            // shoulders wobble a little every frame, and without this the whole
            // box (and so the pointer) shakes up and down with them.
            CursorFrame& fr = cursorFrames_[owner];
            float rawSw = std::max(0.04f, std::fabs(ls.x - rs.x) * ia);
            float rawHipY = (b.lm[LeftHip].y + b.lm[RightHip].y) * 0.5f, rawShY = (ls.y + rs.y) * 0.5f;
            if (!fr.init) {
                fr = {true, rawSw, (ls.x + rs.x) * 0.5f, rawShY, rawHipY, ls.x, rs.x};
            } else {
                float a = 1.0f - std::exp(-dt / 0.45f);
                fr.sw += (rawSw - fr.sw) * a;
                fr.midX += ((ls.x + rs.x) * 0.5f - fr.midX) * a;
                fr.shY += (rawShY - fr.shY) * a;
                fr.hipY += (rawHipY - fr.hipY) * a;
                fr.lsx += (ls.x - fr.lsx) * a;
                fr.rsx += (rs.x - fr.rsx) * a;
            }
            float sw = fr.sw, midX = fr.midX, shY = fr.shY, hipY = fr.hipY;
            for (int hnd = 0; hnd < 2; ++hnd) {
                float shx = hnd == 0 ? fr.lsx : fr.rsx;
                const Landmark& wr = b.lm[hnd == 0 ? LeftWrist : RightWrist];
                const Landmark& ix = b.lm[hnd == 0 ? LeftIndex : RightIndex];
                if (wr.vis < 0.5f) continue;
                if (wr.y > shY + (hipY - shY) * 0.8f) continue;
                // Point between wrist and index finger: steadier than the finger
                // alone, and no jump when the finger's visibility comes and goes.
                vec2 pt(wr.x, wr.y);
                if (ix.vis > 0.3f) pt = pt + (vec2(ix.x, ix.y) - pt) * 0.5f;
                float out = shx >= midX ? 1.0f : -1.0f;
                float zw = 1.9f * sw / ia, zh = 1.5f * sw;
                float cx = shx + out * 0.5f * sw / ia, cy = shY + 0.2f * sw;
                float uu = (pt.x - (cx - zw * 0.5f)) / zw, vv = (pt.y - (cy - zh * 0.5f)) / zh;
                vec2 target(clampf(uu, 0, 1) * float(w_), clampf(vv, 0, 1) * float(h_));
                int k = owner * 2 + (out > 0 ? 1 : 0);
                HandCursor& c = cursors_[k];
                if (!c.active) { c.pos = target; c.since = 0; c.trailN = 0; c.fx.reset(); c.fy.reset(); }
                c.active = true;
                c.owner = owner;
                // One Euro filter in screen-height units: holds still when the hand
                // is still, follows quickly when the hand really moves.
                float sc = float(h_);
                c.pos = vec2(c.fx.filter(target.x / sc, dt, 0.9f, 1.2f), c.fy.filter(target.y / sc, dt, 0.9f, 1.2f)) * sc;
                c.since += dt;
                if (c.trailN == 12) {
                    for (int q = 1; q < 12; ++q) { c.trailT[q - 1] = c.trailT[q]; c.trailX[q - 1] = c.trailX[q]; }
                    c.trailN = 11;
                }
                c.trailT[c.trailN] = time_;
                c.trailX[c.trailN] = c.pos.x;
                c.trailN++;
                for (int q = 0; q < c.trailN; ++q) {
                    if (time_ - c.trailT[q] > 0.4f) continue;
                    float dx = c.pos.x - c.trailX[q];
                    if (std::fabs(dx) > 0.28f * float(w_) && swipeCooldown_[owner] <= 0) {
                        swipe_[owner] = dx > 0 ? 1 : -1;
                        swipeCooldown_[owner] = 0.7f;
                        c.trailN = 0;
                    }
                    break;
                }
                seen[k] = true;
            }
        }
    }
    for (int o = 0; o < kMaxPlayers; ++o)
        if (!seen[o * 2] && !seen[o * 2 + 1]) cursorFrames_[o].init = false;
    if (debugCursor_ && menu) {
        cursors_[0].active = seen[0] = true;
        cursors_[0].owner = 0;
        cursors_[0].pos = debugCursorPos_;
    }
    for (int k = 0; k < kMaxPlayers * 2; ++k) {
        if (!seen[k]) cursors_[k].active = false;
        cursors_[k].progress = 0;
    }
}

int App::takeSwipe(int owner) {
    int s = swipe_[owner];
    swipe_[owner] = 0;
    return s;
}

// ---------------------------------------------------------------- vision
void App::mergeInput(int i, const PilotInput& in) {
    PilotInput& p = pending_[i];
    int lasers = p.lasers + in.lasers;
    bool missiles = p.missiles || in.missiles, nova = p.nova || in.nova;
    int sweep = in.sweep ? in.sweep : p.sweep, roll = in.roll ? in.roll : p.roll;
    p = in;
    p.lasers = lasers;
    p.missiles = missiles;
    p.nova = nova;
    p.sweep = sweep;
    p.roll = roll;
}

void App::pumpVision(float dt) {
    bool fresh = false;
    bodyAge_ += dt;
    {
        VisionFeed& f = visionFeed();
        std::lock_guard<std::mutex> lk(f.m);
        cameraRunning_ = f.cameraRunning;
        cameraDenied_ = f.cameraDenied;
        if (f.imageAspect > 0.5f) cameraAspect_ = f.imageAspect;
        if (f.bodySerial != lastBodySerial_) {
            lastBodySerial_ = f.bodySerial;
            bodies_ = f.bodies;
            bodyTime_ = f.bodyTime;
            fresh = true;
            bodyAge_ = 0;
        }
    }
    tracker_.setStage(float(w_) / h_, cameraAspect_);
    tracker_.tick(dt);
    if (demoBodies_ || screen_ == Screen::Title) return;
    if (!fresh) return;
    double prev = tracker_.lastTime();
    tracker_.feed(bodies_, bodyTime_, players_);
    float bdt = prev < 0 ? 1.0f / 30 : clampf(float(bodyTime_ - prev), 1.0f / 120, 0.2f);
    for (int i = 0; i < players_; ++i) {
        if (screen_ == Screen::Calibrate) {
            if (tracker_.tracked(i) && !pilots_[i].calibrated()) pilots_[i].calibrate(tracker_.body(i), bdt);
        } else if (screen_ == Screen::Play || screen_ == Screen::Pause || screen_ == Screen::Results) {
            mergeInput(i, pilots_[i].update(tracker_.body(i), tracker_.tracked(i), bdt));
        }
    }
}

// Pretend players at 30 bodies a second, through the same tracker and move reader.
void App::demoBodies(float dt, int players, bool title) {
    demoTime_ += dt;
    demoFeed_ += dt;
    if (demoFeed_ < 1.0f / 30) return;
    float bdt = demoFeed_;
    demoFeed_ = 0;
    lastDemo_.clear();
    for (int i = 0; i < players; ++i) {
        PoseIntent in = brains_[i].think(space_, i, bdt);
        float cx = players == 1 ? 0.5f : (i == 0 ? 0.3f : 0.7f);
        lastDemo_.push_back(makePose(in, cx, demoTime_ + i * 0.7f, players == 1 ? 1.0f : 0.8f));
    }
    BodyTracker& tr = title ? demoTracker_ : tracker_;
    Pilot* pl = title ? demoPilots_ : pilots_;
    tr.feed(lastDemo_, double(demoTime_), players);
    for (int i = 0; i < players; ++i) {
        if (screen_ == Screen::Calibrate) pl[i].calibrate(tr.body(i), bdt);
        else mergeInput(i, pl[i].update(tr.body(i), tr.tracked(i), bdt));
    }
}

PilotInput App::keyboardInput(float dt) {
    PilotInput in;
    float sx = (keyDown_[int(Key::Right)] ? 1.0f : 0.0f) - (keyDown_[int(Key::Left)] ? 1.0f : 0.0f);
    float sy = (keyDown_[int(Key::Up)] ? 1.0f : 0.0f) - (keyDown_[int(Key::Down)] ? 1.0f : 0.0f);
    keySteer_.x = clampf(keySteer_.x + sx * dt * 2.2f, -1, 1);
    keySteer_.y = clampf(keySteer_.y + sy * dt * 2.2f, -1, 1);
    if (sx == 0) keySteer_.x = approach(keySteer_.x, 0, 1.5f, dt);
    in.steerX = keySteer_.x;
    in.steerY = keySteer_.y;
    in.lasers = keyPressed_[int(Key::Fire)] ? 1 : 0;
    in.laserHold = keyDown_[int(Key::Fire)];
    in.missiles = keyPressed_[int(Key::Missiles)];
    in.sweep = keyPressed_[int(Key::Sweep)] ? (keySteer_.x >= 0 ? -1 : 1) : 0;
    in.shield = keyDown_[int(Key::Shield)];
    in.nova = keyPressed_[int(Key::Nova)];
    in.boost = keyDown_[int(Key::Boost)];
    in.roll = keyPressed_[int(Key::RollLeft)] ? -1 : (keyPressed_[int(Key::RollRight)] ? 1 : 0);
    return in;
}

// ---------------------------------------------------------------- flow
void App::startSelect(int players) {
    players_ = players;
    ready_[0] = ready_[1] = false;
    if (players == 2 && kinds_[1] == kinds_[0]) kinds_[1] = ShipKind((int(kinds_[0]) + 1) % kShipKinds);
    screen_ = Screen::Select;
    hover_.clear();
    hoverSeen_.clear();
}

void App::startCalibrate() {
    screen_ = Screen::Calibrate;
    for (auto& p : pilots_) p.reset();
    tracker_.reset();
    calibDone_ = 0;
    if (demoBodies_)
        for (int i = 0; i < kMaxPlayers; ++i) brains_[i].reset(uint32_t(i + 3));
}

void App::beginGame() {
    for (auto& p : pending_) p = PilotInput();
    space_.start(players_, kinds_, false);
    screen_ = Screen::Play;
    pauseHold_ = 0;
    handsUpAll_ = 0;
    audio_.setMusic(settings_.music);
}

void App::endGame() {
    screen_ = Screen::Results;
    resultsTime_ = 0;
    audio_.setMusic(false);
    audio_.play(Sfx::Win, 0.8f);
    int sc = players_ == 1 ? space_.ship(0).score : space_.teamScore();
    int& best = players_ == 1 ? records_.solo : records_.team;
    newRecord_ = sc > best && sc > 0;
    if (newRecord_) best = sc;
    saveSettings();
}

void App::debugPlay(int players, bool demo) {
    demoBodies_ = demo;
    players_ = players;
    for (int i = 0; i < kMaxPlayers; ++i) {
        brains_[i].reset(uint32_t(i + 3));
        pilots_[i].reset();
    }
    tracker_.reset();
    beginGame();
}

void App::debugSelect(int players) { startSelect(players); }
void App::debugCalibrate(int players) {
    players_ = players;
    startCalibrate();
}

void App::debugAdvance(float seconds, float step) {
    for (float t = 0; t < seconds; t += step) {
        bool keep = debugCursor_;
        frame(step);
        debugCursor_ = keep;
    }
}

void App::handleEvents() {
    for (const auto& e : space_.takeEvents()) {
        float v = 1.0f;
        switch (e.e) {
            case GameEvent::Laser: audio_.play(Sfx::Laser, 0.45f * v, e.player == 0 ? 1.0f : 1.15f); break;
            case GameEvent::MissileLaunch: audio_.play(Sfx::Missile, 0.8f); break;
            case GameEvent::Explosion: audio_.play(Sfx::Explosion, 0.75f, 0.9f + 0.05f * float(e.value)); break;
            case GameEvent::BigExplosion:
            case GameEvent::CarrierDown:
                audio_.play(Sfx::BigBoom, 1.0f);
                if (settings_.vibration) platform_->vibrate(300, 1.0f);
                break;
            case GameEvent::Hit:
                audio_.play(Sfx::Hit, 0.9f);
                if (settings_.vibration) platform_->vibrate(80, 0.8f);
                break;
            case GameEvent::ShieldHit: audio_.play(Sfx::ShieldHit, 0.6f); break;
            case GameEvent::ShieldOn: audio_.play(Sfx::ShieldUp, 0.5f); break;
            case GameEvent::Sweep: audio_.play(Sfx::Sweep, 0.8f); break;
            case GameEvent::Nova:
                audio_.play(Sfx::Nova, 1.0f);
                if (settings_.vibration) platform_->vibrate(200, 1.0f);
                break;
            case GameEvent::Roll: audio_.play(Sfx::Roll, 0.6f); break;
            case GameEvent::WaveStart: audio_.play(Sfx::Combo, 0.5f); break;
            case GameEvent::CarrierWarn: audio_.play(Sfx::Warn, 0.7f); break;
            case GameEvent::ShipDown:
                audio_.play(Sfx::BigBoom, 0.9f, 1.2f);
                if (settings_.vibration) platform_->vibrate(250, 1.0f);
                break;
            case GameEvent::Combo: audio_.play(Sfx::Combo, 0.7f, 1.0f + 0.03f * e.value); break;
            case GameEvent::CountdownTick: audio_.play(Sfx::Tick, 0.8f); break;
            case GameEvent::Go: audio_.play(Sfx::Go, 0.9f); break;
            default: break;
        }
    }
}

void App::frame(float dt) {
    dt = std::min(dt, 0.1f);
    time_ += dt;
    keyIdle_ += dt;
    if (screen_ == Screen::Loading && ++loadStep_ > 2) {
        screen_ = Screen::Title;
        space_.start(1, kinds_, true);
        demoPilots_[0].reset();
        brains_[0].reset(1);
    }
    bool menuScreen = screen_ == Screen::Title || screen_ == Screen::Settings || screen_ == Screen::HowTo || screen_ == Screen::Camera;
    if (menuScreen) platform_->setTracking(platform_->cameraPermission() ? 1 : 0, false, false);
    else if (screen_ != Screen::Loading) platform_->setTracking(players_, false, settings_.accurate);
    pumpVision(dt);
    if (platform_->deviceStrained()) renderer_.setStrained(true);
    if (soak_) {
        soakT_ += dt;
        if (screen_ == Screen::Title && soakT_ > 20) {
            debugPlay(2, true);
            soakT_ = 0;
        } else if (screen_ != Screen::Title && soakT_ > 60) {
            space_.stop();
            demoBodies_ = false;
            screen_ = Screen::Title;
            soakT_ = 0;
        }
    }

    switch (screen_) {
        case Screen::Title:
        case Screen::HowTo:
        case Screen::Settings:
        case Screen::Camera:
            if (!space_.running() || !space_.demo() || space_.players() != 1) {
                space_.start(1, kinds_, true);
                demoPilots_[0].reset();
                brains_[0].reset(1);
                demoTracker_.reset();
            }
            demoBodies(dt, 1, true);
            space_.update(dt, pending_);
            for (auto& p : pending_) { p.lasers = 0; p.missiles = p.nova = false; p.sweep = p.roll = 0; }
            space_.takeEvents();
            break;
        case Screen::Select: {
            for (int i = 0; i < players_; ++i) {
                int sw = takeSwipe(i);
                if (sw && !ready_[i]) {
                    kinds_[i] = ShipKind((int(kinds_[i]) + sw + kShipKinds) % kShipKinds);
                    audio_.play(Sfx::Swoosh, 0.5f);
                }
            }
            if (keyPressed_[int(Key::Left)]) kinds_[0] = ShipKind((int(kinds_[0]) + kShipKinds - 1) % kShipKinds);
            if (keyPressed_[int(Key::Right)]) kinds_[0] = ShipKind((int(kinds_[0]) + 1) % kShipKinds);
            if (keyPressed_[int(Key::Enter)] || keyPressed_[int(Key::Fire)]) {
                for (int i = 0; i < players_; ++i) ready_[i] = true;
            }
            bool all = true;
            for (int i = 0; i < players_; ++i) all &= ready_[i];
            if (all) startCalibrate();
            break;
        }
        case Screen::Calibrate: {
            if (demoBodies_) demoBodies(dt, players_, false);
            bool all = true;
            for (int i = 0; i < players_; ++i) all &= pilots_[i].calibrated();
            if (keyPressed_[int(Key::Enter)] || keyPressed_[int(Key::Fire)] || keyIdle_ < 0.5f) all = true;
            calibDone_ = all ? calibDone_ + dt : 0;
            if (calibDone_ > 0.6f) beginGame();
            break;
        }
        case Screen::Play: {
            if (demoBodies_) demoBodies(dt, players_, false);
            if (keyIdle_ < 4.0f) {
                PilotInput k = keyboardInput(dt);
                // keyboard flies player 1 when there's no body, or adds to it
                if (!tracker_.tracked(0) || demoBodies_) mergeInput(0, k);
                else {
                    pending_[0].lasers += k.lasers;
                    pending_[0].laserHold |= k.laserHold;
                    pending_[0].missiles |= k.missiles;
                    pending_[0].shield |= k.shield;
                    pending_[0].nova |= k.nova;
                    if (k.sweep) pending_[0].sweep = k.sweep;
                    if (k.roll) pending_[0].roll = k.roll;
                }
            }
            space_.update(dt, pending_);
            // both hands up for 2.5 seconds pauses (a quick raise is the nova)
            bool up = false;
            for (int i = 0; i < players_; ++i) up |= pending_[i].handsUpTime > 0.8f;
            pauseHold_ = up && !demoBodies_ ? pauseHold_ + dt : 0;
            for (auto& p : pending_) { p.lasers = 0; p.missiles = p.nova = false; p.sweep = p.roll = 0; }
            handleEvents();
            if (pauseHold_ > 1.7f) {
                pauseHold_ = 0;
                click();
                screen_ = Screen::Pause;
                audio_.setMusic(false);
            }
            if (space_.over()) endGame();
            break;
        }
        case Screen::Results: {
            resultsTime_ += dt;
            space_.update(dt, nullptr);
            space_.takeEvents();
            bool up = false;
            for (int i = 0; i < players_; ++i) up |= pending_[i].handsUp;
            handsUpAll_ = up ? handsUpAll_ + dt : 0;
            if (handsUpAll_ > 1.2f && resultsTime_ > 2.5f) beginGame();
            break;
        }
        default: break;
    }
    updateCursors(dt);
    drawScene();
    for (auto it = hover_.begin(); it != hover_.end();) {
        // a hand that slips off a button for a moment loses its hold slowly, not all at once
        if (!hoverSeen_.count(it->first)) it->second -= dt * 2.5f;
        if (it->second <= 0 && !hoverSeen_.count(it->first)) it = hover_.erase(it);
        else ++it;
    }
    for (auto& kv : hoverSeen_) hover_[kv.first] = std::min(1.0f, hover_[kv.first] + dt);
    hoverSeen_.clear();
    taps_.clear();
    for (bool& k : keyPressed_) k = false;
}

}  // namespace ns
